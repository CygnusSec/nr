# Copyright (c) 2026 University of Peradeniya (UoP)
# Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
#
# SPDX-License-Identifier: GPL-2.0-only

"""Per-UE MLP regressor on the aggregated per-UE features of make_ue_dataset.py.

Rows are UEs at one exchange; features are the per-LC observations aggregated
per UE; the target is the UE-level QoS-aware PF label of make_ue_dataset.py,
a function of the UE's own features only.

The split is by recording, never by rows or by time inside one recording:
consecutive exchanges are near-copies, so any split inside a file leaks.

- train: the --train recordings (default 2, 4 and 8 UEs on seeds 1 and 2);
- hyperparameter search (--nIter > 0): leave-one-recording-out CV over the
  train files; by default the fixed PARAMS below are used instead;
- test: the --test recordings (default 2, 4 and 8 UEs on seed 3), used once
  at the end.

Ranking metrics are reported next to the regression ones:

- top1:  share of exchanges where the predicted best UE is the label's best UE;
- pair:  share of UE pairs (with distinct labels) ordered like the label;
- value: mean of w_chosen / w_best, the share of the best UE weight the
         prediction's pick gets (the label is log w, so exp(y_pick - y_max)).

The full pipeline, from sl-mlp (needs scikit-learn in the ns-3 .venv Python):

  1. record: python3 run_live.py --collect
     (the label formula drives, with 10% random-weight exchanges)
  2. train:    python3 ue_mlp.py
  3. evaluate: python3 run_live.py --ueNum 4 --simSeed 101
"""

import argparse
import json
import os
import pickle
import time

import numpy as np
import pandas as pd
from make_ue_dataset import common, per_ue_features, ue_label
from scipy.stats import loguniform
from sklearn.metrics import mean_absolute_error, r2_score
from sklearn.model_selection import RandomizedSearchCV
from sklearn.neural_network import MLPRegressor
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler

FEATURES = [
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

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_TRAIN = [
    common.dataset_path(u, s) for u in common.COLLECT_UE_NUMS for s in common.TRAIN_SEEDS
]
DEFAULT_TEST = [
    common.dataset_path(u, s) for u in common.COLLECT_UE_NUMS for s in common.TEST_SEEDS
]

#: MLPRegressor parameters used when no search is run (--nIter 0).
PARAMS = {
    "hidden_layer_sizes": [128, 64, 32],
    "activation": "tanh",
    "alpha": 1e-5,
    "batch_size": 256,
    "learning_rate_init": 1e-3,
}

PARAM_DISTRIBUTIONS = {
    "mlpregressor__hidden_layer_sizes": [(32,), (64,), (128,), (64, 32), (128, 64), (128, 64, 32)],
    "mlpregressor__activation": ["relu", "tanh"],
    "mlpregressor__alpha": loguniform(1e-6, 1e-1),
    "mlpregressor__learning_rate_init": loguniform(1e-4, 1e-2),
    "mlpregressor__batch_size": [64, 128, 256, 512],
}


def load(paths, urgency_weight, tput_floor):
    """Per-UE frame for the given recordings; exchanges with one UE are dropped."""
    X, _, group, source = common.load_datasets(paths)
    df = per_ue_features(X)
    df.insert(0, "file", [paths[s] for s in source])
    df.insert(1, "exchange", group)
    df.insert(2, "ue_in_exchange", df.groupby("exchange").cumcount() + 1)
    df["label"] = ue_label(df, urgency_weight, tput_floor)
    return df[df.groupby("exchange")["label"].transform("size") > 1].reset_index(drop=True)


def ranking_metrics(df, score):
    """top1, pairwise agreement and value of `score` against the label, per exchange."""
    d = df[["exchange", "label"]].assign(score=np.asarray(score))
    g = d.groupby("exchange")
    y_max = g["label"].transform("max")
    pick = d.loc[g["score"].idxmax()]
    top1 = (pick["label"].to_numpy() == y_max[pick.index].to_numpy()).mean()
    value = np.exp(pick["label"].to_numpy() - y_max[pick.index].to_numpy()).mean()
    agree = total = 0
    for _, e in g:
        y, s = e["label"].to_numpy(), e["score"].to_numpy()
        dy, ds = np.sign(y[:, None] - y[None, :]), np.sign(s[:, None] - s[None, :])
        mask = np.triu(dy != 0, 1)
        agree += (dy[mask] == ds[mask]).sum()
        total += mask.sum()
    return {"top1": top1, "pair": agree / max(total, 1), "value": value}


def chance(df):
    """Expected top1 and value of a uniformly random pick."""
    g = df.groupby("exchange")["label"]
    top1 = (1.0 / g.size()).mean()
    value = np.exp(df["label"] - g.transform("max")).groupby(df["exchange"]).mean().mean()
    return {"top1": top1, "pair": 0.5, "value": value}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("--train", nargs="+", default=DEFAULT_TRAIN, help="training recordings (.npz)")
    p.add_argument(
        "--test", nargs="+", default=DEFAULT_TEST, help="test recordings (.npz), other seeds"
    )
    p.add_argument("--urgencyWeight", type=float, default=1.0, help="see make_ue_dataset.py")
    p.add_argument("--tputFloor", type=float, default=1.0, help="see make_ue_dataset.py")
    p.add_argument("--nIter", type=int, default=0, help="random-search candidates (0: no search)")
    p.add_argument(
        "--params",
        default=json.dumps(PARAMS),
        help="JSON of fixed MLPRegressor parameters (with --nIter 0)",
    )
    p.add_argument("--seed", type=int, default=42)
    p.add_argument(
        "--model",
        default=os.path.join(HERE, "out", "ue-mlp.pkl"),
        help="where to save the fitted pipeline",
    )
    p.add_argument("--predictions", help="optional CSV of test rows with the predictions")
    args = p.parse_args()

    overlap = set(args.train) & set(args.test)
    if overlap:
        p.error(f"recordings in both train and test: {sorted(overlap)}")

    train = load(args.train, args.urgencyWeight, args.tputFloor)
    test = load(args.test, args.urgencyWeight, args.tputFloor)
    print(
        f"train: {len(train)} rows, {train['exchange'].nunique()} exchanges "
        f"from {[os.path.basename(f) for f in args.train]}"
    )
    print(
        f"test:  {len(test)} rows, {test['exchange'].nunique()} exchanges "
        f"from {[os.path.basename(f) for f in args.test]}"
    )
    print(f"features: {FEATURES}")

    def pipeline():
        return make_pipeline(
            StandardScaler(),
            MLPRegressor(
                max_iter=500, early_stopping=True, n_iter_no_change=20, random_state=args.seed
            ),
        )

    X_train, y_train = train[FEATURES], train["label"]
    params = {
        f"mlpregressor__{k}": tuple(v) if isinstance(v, list) else v
        for k, v in json.loads(args.params).items()
    }
    if args.nIter > 0:
        files = train["file"].to_numpy()
        if len(args.train) > 1:
            # Leave one recording out: every fold validates on a seed / UE count it did not train on.
            folds = [(np.where(files != f)[0], np.where(files == f)[0]) for f in args.train]
        else:
            # One recording only: contiguous blocks of exchanges (weaker, neighbours leak).
            blocks = np.array_split(np.sort(train["exchange"].unique()), 5)
            ex = train["exchange"].to_numpy()
            folds = [(np.where(~np.isin(ex, b))[0], np.where(np.isin(ex, b))[0]) for b in blocks]
            print("warning: one training recording, CV falls back to contiguous exchange blocks")
        search = RandomizedSearchCV(
            pipeline(),
            PARAM_DISTRIBUTIONS,
            n_iter=args.nIter,
            scoring="neg_mean_absolute_error",
            cv=folds,
            refit=False,
            random_state=args.seed,
            n_jobs=-1,
        )
        t0 = time.time()
        search.fit(X_train, y_train)
        params = search.best_params_
        fold_mae = [
            -search.cv_results_[f"split{k}_test_score"][search.best_index_]
            for k in range(len(folds))
        ]
        print(
            f"search: {args.nIter} candidates in {time.time() - t0:.0f} s, "
            f"best CV MAE {-search.best_score_:.5f}"
        )
        for k, v in params.items():
            print(f"  {k.split('__')[1]:20s} {v}")
        print("  CV MAE per held-out fold: " + ", ".join(f"{m:.5f}" for m in fold_mae))

    model = pipeline().set_params(**params)
    t0 = time.time()
    model.fit(X_train, y_train)
    print(
        f"final fit: {model.named_steps['mlpregressor'].n_iter_} epochs "
        f"in {time.time() - t0:.1f} s"
    )

    rows = []
    for name, d in (("train", train), ("test", test)):
        pred = model.predict(d[FEATURES])
        y = d["label"]
        rows.append(
            {
                "set": name,
                "policy": "MLP",
                "R2": r2_score(y, pred),
                "MAE": mean_absolute_error(y, pred),
                **ranking_metrics(d, pred),
            }
        )
    rows.append(
        {
            "set": "test",
            "policy": "lowest avgTput",
            **ranking_metrics(test, -test["avgTput_Mbps"]),
        }
    )
    rows.append({"set": "test", "policy": "random (expected)", **chance(test)})
    print()
    print(pd.DataFrame(rows).set_index(["set", "policy"]).round(5).to_string())

    os.makedirs(os.path.dirname(os.path.abspath(args.model)), exist_ok=True)
    with open(args.model, "wb") as f:
        pickle.dump(
            {
                "pipeline": model,
                "features": FEATURES,
                "urgencyWeight": args.urgencyWeight,
                "tputFloor": args.tputFloor,
                "train": args.train,
            },
            f,
        )
    print(f"\nmodel -> {args.model}")
    if args.predictions:
        test.assign(pred=model.predict(test[FEATURES])).to_csv(
            args.predictions, index=False, float_format="%.6g"
        )
        print(f"test predictions -> {args.predictions}")


if __name__ == "__main__":
    main()
