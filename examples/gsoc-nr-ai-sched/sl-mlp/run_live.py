# Copyright (c) 2026 University of Peradeniya (UoP)
# Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
#
# SPDX-License-Identifier: GPL-2.0-only

"""Drive gsoc-nr-ai-sched with the per-UE MLP (or its label formula) in the loop.

At every exchange each UE observation is turned into the per-UE features of
make_ue_dataset.py and scored; the scores go back as the UE weights (the
scheduler sorts UEs by weight). Agreement with the label formula is measured
live on the states the policy itself visits.

  --policy mlp   the pipeline saved by ue_mlp.py (--model)
  --policy rule  the label formula itself (the MLP's training target)

With --dataset the run is also recorded (X: the stored features per UE, y:
the label, group: exchange), so ue_mlp.py can train on it. With --epsilon,
that share of exchanges is answered with random weights instead, to visit
states the policy alone would not; the label is always the formula's,
whatever was sent. --collect is the recording setup of the training data:
--policy rule, --epsilon 0.1, --behaviourSeed equal to --simSeed and
--dataset out/data/u<ueNum>-s<simSeed>.npz. Without --ueNum and --simSeed it
records the whole dataset: 2, 4 and 8 UEs, each on seeds 1 and 2 (training)
and 3 (test), as set in sl_mlp_common.py.

Every output goes under out/ next to this script unless given explicitly:
the FlowMonitor summary to out/flowmon/<simTag> and the summary line below to
out/logs/<simTag>.log, with simTag eval-u<ueNum>-uemlp-s<simSeed> (uerule for
--policy rule, collect-u<ueNum>-s<simSeed> with --collect, and a -lcqos
suffix with --enableLcLevelQos 1).

Usage (from sl-mlp; needs scikit-learn for --policy mlp):
  python3 run_live.py --collect                          # all 9 recordings
  python3 run_live.py --collect --ueNum 4 --simSeed 1    # one recording
  python3 run_live.py --ueNum 4 --simSeed 101            # run the trained MLP
"""

import argparse
import copy
import json
import os
import pickle
import sys
import time

import numpy as np
from make_ue_dataset import common, per_ue_features, ue_label

#: (ueNum, simSeed) of the recordings a bare --collect makes.
COLLECT_RUNS = [
    (ue_num, sim_seed)
    for ue_num in common.COLLECT_UE_NUMS
    for sim_seed in common.TRAIN_SEEDS + common.TEST_SEEDS
]


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("--policy", choices=["mlp", "rule"], default="mlp")
    p.add_argument("--model", default=os.path.join(here, "out", "ue-mlp.pkl"))
    p.add_argument("--urgencyWeight", type=float, default=None, help="default: the model's, else 1")
    p.add_argument("--tputFloor", type=float, default=None, help="default: the model's, else 1")
    p.add_argument("--dataset", help="record the run to this .npz")
    p.add_argument(
        "--epsilon", type=float, default=None, help="share of random-weight exchanges (default 0)"
    )
    p.add_argument(
        "--behaviourSeed", type=int, default=None, help="seed of the random actions (default 0)"
    )
    p.add_argument(
        "--collect",
        action="store_true",
        help="record training data: --policy rule --epsilon 0.1 --behaviourSeed <simSeed> "
        "--dataset out/data/u<ueNum>-s<simSeed>.npz; without --ueNum and --simSeed, "
        "records all of them (2, 4 and 8 UEs on seeds 1-3)",
    )
    common.add_scenario_args(p)
    # ueNum and simSeed default to None so that a bare --collect can tell they were not given.
    p.set_defaults(
        outputDir=os.path.join(here, "out", "flowmon"), simTag=None, ueNum=None, simSeed=None
    )
    args = p.parse_args()

    runs = [(args.ueNum, args.simSeed)]
    if args.collect and args.ueNum is None and args.simSeed is None:
        if args.dataset or args.simTag:
            p.error("--dataset and --simTag name a single run: give --ueNum and --simSeed too")
        runs = COLLECT_RUNS
    for ue_num, sim_seed in runs:
        run_args = copy.copy(args)
        run_args.ueNum = 2 if ue_num is None else ue_num
        run_args.simSeed = 1 if sim_seed is None else sim_seed
        run(run_args, here)


def run(args, here):
    """One simulation with the per-run defaults of the module docstring filled in."""
    if args.collect:
        args.policy = "rule"
        args.epsilon = 0.1 if args.epsilon is None else args.epsilon
        args.behaviourSeed = args.simSeed if args.behaviourSeed is None else args.behaviourSeed
        if args.dataset is None:
            args.dataset = common.dataset_path(args.ueNum, args.simSeed)
    args.epsilon = 0.0 if args.epsilon is None else args.epsilon
    args.behaviourSeed = 0 if args.behaviourSeed is None else args.behaviourSeed
    if args.simTag is None:
        if args.collect:
            args.simTag = f"collect-u{args.ueNum}-s{args.simSeed}"
        else:
            args.simTag = f"eval-u{args.ueNum}-ue{args.policy}-s{args.simSeed}"
        if args.enableLcLevelQos:
            args.simTag += "-lcqos"
    log_path = os.path.join(here, "out", "logs", f"{args.simTag}.log")

    saved = {"urgencyWeight": 1.0, "tputFloor": 1.0}
    # The formula needs no model (and so no scikit-learn to unpickle one).
    if args.policy == "mlp":
        with open(args.model, "rb") as f:
            saved = pickle.load(f)
    uw = saved["urgencyWeight"] if args.urgencyWeight is None else args.urgencyWeight
    floor = saved["tputFloor"] if args.tputFloor is None else args.tputFloor

    stats = {"rankable": 0, "top1": 0, "value": 0.0, "infer_s": 0.0, "random": 0}
    rng = np.random.default_rng(args.behaviourSeed)
    rows_x, rows_y, rows_g = [], [], []

    def policy(obs_list):
        t = time.perf_counter()
        X = np.stack([common.features(o) for o in obs_list])
        f = per_ue_features(X)
        label = ue_label(f, uw, floor).to_numpy()
        if args.policy == "mlp":
            scores = saved["pipeline"].predict(f[saved["features"]])
        else:
            scores = label
        stats["infer_s"] += time.perf_counter() - t
        if args.dataset:
            rows_x.append(X)
            rows_y.append(label)
            rows_g.append(np.full(len(obs_list), len(rows_g), dtype=np.int64))
        if args.epsilon > 0 and rng.random() < args.epsilon:
            stats["random"] += 1
            return rng.random(len(obs_list))
        if len(obs_list) >= 2:
            pick = int(np.argmax(scores))
            stats["rankable"] += 1
            stats["top1"] += int(pick == np.argmax(label))
            stats["value"] += float(np.exp(label[pick] - label.max()))
        return scores

    # run_session() chdir()s to the ns-3 root, so resolve the path first.
    path = os.path.abspath(args.dataset) if args.dataset else None
    exchanges, per_us = common.run_session(args, policy)
    summary = []
    if args.dataset:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        meta = {
            "scenario": common.scenario_setting(args),
            "behaviour": args.policy,
            "epsilon": args.epsilon,
            "features": common.FEATURE_NAMES,
            "rule": {"name": "ue-label", "urgencyWeight": uw, "tputFloor": floor},
        }
        np.savez_compressed(
            path,
            X=np.concatenate(rows_x).astype(np.float32),
            y=np.concatenate(rows_y).astype(np.float32),
            group=np.concatenate(rows_g),
            meta=np.array(json.dumps(meta)),
        )
        summary.append(
            f"run_live.py: recorded {len(rows_g)} exchanges ({stats['random']} random) -> {path}"
        )
    n = stats["rankable"]
    summary.append(
        f"run_live.py: policy={args.policy}: {exchanges} exchanges, {n} with >= 2 UEs | "
        f"live vs label: top1 {stats['top1'] / max(n, 1):.4f} "
        f"value {stats['value'] / max(n, 1):.5f} | per_exchange_us={per_us:.1f} "
        f"policy_us={stats['infer_s'] / max(exchanges, 1) * 1e6:.1f}"
    )
    summary.append(
        f"run_live.py: FlowMonitor -> {os.path.join(args.outputDir, args.simTag)}, log -> {log_path}"
    )
    os.makedirs(os.path.dirname(log_path), exist_ok=True)
    with open(log_path, "w") as f:
        f.write("\n".join(summary) + "\n")
    print("\n".join(summary), file=sys.stderr)


if __name__ == "__main__":
    main()
