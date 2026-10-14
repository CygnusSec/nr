# Copyright (c) 2026 University of Peradeniya (UoP)
# Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
#
# SPDX-License-Identifier: GPL-2.0-only

"""Per-UE features and label, and a CSV export of recorded .npz files.

The per-LC observation fields are aggregated into per-UE features, and every
row is labelled with a UE-level QoS-aware PF score computed from those same
features:

    w_UE  = sum_importance * potentialTput / max(avgTput, floor) * (1 + urgency_max)^u
    label = log(w_UE)

- sum_importance = sum over the UE's LCs of (100 - priority) / 100: the
  priority term of the stock QoS weight, summed over bearers as QoS does;
- potentialTput / avgTput: the proportional-fair term (channel over history);
- (1 + urgency_max)^u, urgency_max = max over LCs of holDelay / delayBudget:
  a smooth delay term, 1 for a fresh queue, 2^u when the most urgent head-of-
  line packet reaches its budget, and growing further past it. It covers
  every LC of the UE whatever its resource type, non-GBR included, each
  against the delay budget of its own 5QI. It replaces the stock QoS
  delay-budget factor budget / (budget - hol), which the QoS scheduler applies
  to DC-GBR LCs only (GBR and non-GBR LCs get a factor of 1) and which
  diverges as the head-of-line delay approaches the budget.

per_ue_features() and ue_label() are what ue_mlp.py trains on and what
run_live.py scores with. Run as a script, this file writes one CSV row per UE
per exchange, for inspection outside ns-3; the scheduler only uses the order
of the weights within an exchange, so label_rank and label_pick are added too.

Usage (from sl-mlp):
  python3 make_ue_dataset.py out/data/u4-s1.npz out/u4-s1-ue.csv
  python3 make_ue_dataset.py out/data/u2-s1.npz out/data/u4-s1.npz -o out/train-ue.csv
"""

import argparse

import numpy as np
import pandas as pd
import sl_mlp_common as common

UE_FEATURES = [
    "avgTput_Mbps",
    "potentialTput_bytesPerSym",
    "ue_hol_delay",
    "assign_bytes",
    "num_lcs",
    "urgency_max",
    "ue_priority",
    "ue_bsr_bytes",
    "sum_importance",
]


def per_ue_features(X):
    """Decode the stored feature vectors and aggregate the LC slots per UE."""
    col = {n: i for i, n in enumerate(common.FEATURE_NAMES)}
    X = np.asarray(X, dtype=np.float64)
    lc = lambda name: np.stack(  # noqa: E731
        [X[:, col[f"lc{k}_{name}"]] for k in range(common.MAX_LCS_PER_UE)], axis=1
    )
    valid = lc("valid") > 0.5
    # Empty slots store zeros; NaN makes the nan-aggregates skip them.
    hol = np.where(valid, np.rint(np.expm1(lc("log1p_holDelay"))), np.nan)
    budget = np.where(valid, np.rint(np.exp(lc("log_delayBudgetMs"))), np.nan)
    prio = np.where(valid, np.rint(np.exp(lc("log_priority"))), np.nan)
    bsr = np.where(valid, np.rint(np.expm1(lc("log1p_bsr"))), np.nan)
    num_lcs = np.rint(X[:, col["numLcs"]]).astype(int)
    assert (valid.sum(axis=1) == num_lcs).all(), "numLcs does not match the filled LC slots"
    return pd.DataFrame(
        {
            "avgTput_Mbps": np.expm1(X[:, col["log_avgTput"]]),
            "potentialTput_bytesPerSym": np.rint(np.expm1(X[:, col["log_potentialTput"]])),
            "ue_hol_delay": np.nansum(hol, axis=1),
            "assign_bytes": np.rint(np.expm1(X[:, col["log_assignedBytes"]])),
            "num_lcs": num_lcs,
            "urgency_max": np.nanmax(hol / budget, axis=1),
            "ue_priority": np.nanmin(prio, axis=1),
            "ue_bsr_bytes": np.nansum(bsr, axis=1),
            "sum_importance": np.nansum((100.0 - prio) / 100.0, axis=1),
        }
    )


def ue_label(f, urgency_weight, tput_floor):
    """log of the UE-level QoS-aware PF weight (see the module docstring)."""
    return (
        np.log(f["sum_importance"])
        + np.log(np.maximum(f["potentialTput_bytesPerSym"], 1.0))
        - np.log(np.maximum(f["avgTput_Mbps"], tput_floor))
        + urgency_weight * np.log1p(f["urgency_max"])
    )


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("dataset", nargs="+", help=".npz files recorded by run_live.py --dataset")
    p.add_argument("-o", "--csv", help="output CSV (default: the last positional argument)")
    p.add_argument(
        "--urgencyWeight", type=float, default=1.0, help="exponent u of (1 + urgency_max)"
    )
    p.add_argument(
        "--tputFloor",
        type=float,
        default=1.0,
        help="floor on avgTput in Mbps; avgTput is 0 until a UE is first served",
    )
    args = p.parse_args()
    paths = args.dataset
    if args.csv is None:
        if len(paths) < 2 or not paths[-1].endswith(".csv"):
            p.error("give the output CSV with -o or as the last argument")
        paths, args.csv = paths[:-1], paths[-1]

    X, _, group, source = common.load_datasets(paths)
    df = per_ue_features(X)
    df.insert(0, "file", [paths[s].rsplit("/", 1)[-1] for s in source])
    df.insert(1, "exchange", group)
    df.insert(2, "ue_in_exchange", df.groupby("exchange").cumcount() + 1)
    df["label"] = ue_label(df, args.urgencyWeight, args.tputFloor)
    by_ex = df.groupby("exchange")["label"]
    df["label_rank"] = by_ex.rank(ascending=False, method="first").astype(int)
    df["label_pick"] = (df["label_rank"] == 1).astype(int)
    df.to_csv(args.csv, index=False, float_format="%.6g")
    print(
        f"{args.csv}: {len(df)} rows, {df['exchange'].nunique()} exchanges "
        f"from {len(paths)} file(s)"
    )


if __name__ == "__main__":
    main()
