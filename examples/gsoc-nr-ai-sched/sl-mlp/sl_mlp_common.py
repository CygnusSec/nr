# Copyright (c) 2026 University of Peradeniya (UoP)
# Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
#
# SPDX-License-Identifier: GPL-2.0-only

"""Shared pieces of the per-UE MLP (SL-MLP) scheduler driver.

- the stored feature map: the fixed-length vector a single UE's observation is
  turned into before it is recorded or scored;
- the dataset loader for the recorded .npz files;
- the ns3-ai session helpers: launching gsoc-nr-ai-sched, the watchdog that
  stops a driver stuck after ns-3 dies, and the receive/send loop.
"""

import glob
import os
import subprocess
import sys
import time

import numpy as np

# This file sits one level below the gsoc-nr-ai-sched example directory, which
# holds the ns3ai_nr_sched_py binding, and so five levels below the ns-3 root.
# nr and ns3-ai can each be installed under contrib/ or src/, so ns3ai_utils is
# looked up in both - a path that does not exist is harmless on sys.path.
HERE = os.path.dirname(os.path.abspath(__file__))
EXAMPLE_DIR = os.path.dirname(HERE)
NS3_ROOT = os.path.abspath(os.path.join(EXAMPLE_DIR, "..", "..", "..", ".."))
MODULE_ROOTS = ("contrib", "src")
sys.path[:0] = [EXAMPLE_DIR] + [
    os.path.join(NS3_ROOT, root, "ai", "python_utils") for root in MODULE_ROOTS
]

import ns3ai_nr_sched_py as py_binding  # noqa: E402
from ns3ai_utils import Experiment  # noqa: E402

#: Upper bound on the bearers reported per UE (MAX_LCS_PER_UE in
#: nr-mac-scheduler-ai-msg-structs.h). The feature map has one block per slot.
MAX_LCS_PER_UE = 4

#: Stand-in for a priority level of 0 (unset), so it never divides or logs zero.
UNSET_PRIORITY = 100


def _priority(lc):
    return lc.priority if lc.priority > 0 else UNSET_PRIORITY


# ---------------------------------------------------------------------------
# Features
# ---------------------------------------------------------------------------

#: Names of the stored per-UE features, in order. Everything is read from the
#: NrSchedulerObservation; rnti is deliberately left out (an identifier, not
#: state), as are lcId and fiveQI (labels already summarised by priority,
#: delay budget and resource type).
UE_FEATURES = ["cqi", "log_avgTput", "log_potentialTput", "log_assignedBytes", "numLcs"]
LC_FEATURES = [
    "valid",
    "log1p_holDelay",
    "log_delayBudgetMs",
    "log_priority",
    "is_nonGbr",
    "is_gbr",
    "is_dcGbr",
    "log1p_bsr",
]
FEATURE_NAMES = UE_FEATURES + [
    f"lc{k}_{name}" for k in range(MAX_LCS_PER_UE) for name in LC_FEATURES
]
NUM_FEATURES = len(FEATURE_NAMES)


def features(o):
    """Map one UE observation to a fixed-length float32 vector.

    Quantities that act multiplicatively in scheduling metrics (throughputs,
    delays, budgets, priorities, buffer sizes) are stored as logarithms;
    make_ue_dataset.per_ue_features() decodes them again.
    """
    x = np.zeros(NUM_FEATURES, dtype=np.float32)
    x[0] = o.cqi
    x[1] = np.log1p(max(o.avgTput, 0.0))
    x[2] = np.log1p(max(o.potentialTput, 0.0))
    x[3] = np.log1p(o.assignedBytes)
    x[4] = o.numLcs
    base = len(UE_FEATURES)
    for k in range(min(o.numLcs, MAX_LCS_PER_UE)):
        lc = o.get_lc(k)
        j = base + k * len(LC_FEATURES)
        x[j + 0] = 1.0
        x[j + 1] = np.log1p(lc.holDelay)
        x[j + 2] = np.log(max(1, lc.delayBudgetMs))
        x[j + 3] = np.log(_priority(lc))
        x[j + 4 + min(lc.resourceType, 2)] = 1.0
        x[j + 7] = np.log1p(max(lc.bsr, 0.0))
    return x


# ---------------------------------------------------------------------------
# Dataset
# ---------------------------------------------------------------------------

#: Recordings made by run_live.py --collect: every UE count on every seed.
#: ue_mlp.py trains on TRAIN_SEEDS and tests on TEST_SEEDS by default, so the
#: test recordings never share a seed (UE layout, channel) with training.
COLLECT_UE_NUMS = (2, 4, 8)
TRAIN_SEEDS = (1, 2)
TEST_SEEDS = (3,)
DATA_DIR = os.path.join(HERE, "out", "data")


def dataset_path(ue_num, sim_seed):
    """Path of the --collect recording for ue_num UEs on seed sim_seed."""
    return os.path.join(DATA_DIR, f"u{ue_num}-s{sim_seed}.npz")


def load_datasets(paths):
    """Concatenate recorded .npz datasets, keeping exchanges (groups) apart.

    Returns (X, y, group, source) where group numbers exchanges globally and
    source is the index of the file each row came from.
    """
    xs, ys, gs, ss = [], [], [], []
    offset = 0
    for i, path in enumerate(paths):
        d = np.load(path)
        xs.append(d["X"])
        ys.append(d["y"])
        gs.append(d["group"] + offset)
        ss.append(np.full(len(d["y"]), i, dtype=np.int32))
        if len(d["group"]):
            offset += int(d["group"].max()) + 1
    if not xs:
        raise ValueError("no datasets given")
    return np.concatenate(xs), np.concatenate(ys), np.concatenate(gs), np.concatenate(ss)


# ---------------------------------------------------------------------------
# ns3-ai session
# ---------------------------------------------------------------------------

# If ns-3 dies without raising the finish flag - any
# NS_ABORT_MSG/NS_FATAL_ERROR, which ends in std::terminate() and therefore
# never unwinds the stack to run ~Ns3AiMsgInterfaceImpl(), or a hard crash -
# the driver spins forever in PyRecvBegin() and no Python thread, signal
# handler or timeout can run to notice. Only a separate process can end it.
_WATCHDOG = """
import os
import sys
import time

import psutil

ns3, driver = int(sys.argv[1]), int(sys.argv[2])
while psutil.pid_exists(driver):
    time.sleep(0.5)
    try:
        # A dead child of a blocked parent is never reaped, and a zombie still
        # answers pid_exists(), so the status has to be checked explicitly.
        alive = psutil.Process(ns3).status() != psutil.STATUS_ZOMBIE
    except psutil.NoSuchProcess:
        alive = False
    if alive:
        continue
    # ns-3 also exits before the driver on a normal shutdown, so give the
    # driver a moment to finish on its own before assuming it is stuck.
    time.sleep(5)
    if psutil.pid_exists(driver):
        print(
            "sl_mlp_common.py: ns-3 exited without raising the finish flag; "
            "the driver is blocked in PyRecvBegin(). Killing it.",
            file=sys.stderr,
        )
        # SIGKILL, not SIGTERM: Python's SIGTERM handling also needs the
        # interpreter to run bytecode, which the held GIL prevents.
        os.kill(driver, 9)
    break
"""


def _target():
    # Launch the already-built executable directly: "./ns3 run" would rebuild
    # the tree first. build/ mirrors the source tree, so the binary follows nr
    # into either build/contrib/nr or build/src/nr. NR_AI_SCHED_TARGET
    # overrides it (e.g. a timing wrapper).
    exe = [
        path
        for root in MODULE_ROOTS
        for path in glob.glob(
            os.path.join(NS3_ROOT, "build", root, "nr", "examples", "ns3*-gsoc-nr-ai-sched-*")
        )
    ]
    return os.environ.get("NR_AI_SCHED_TARGET") or (exe[0] if exe else "gsoc-nr-ai-sched")


def scenario_setting(args):
    """gsoc-nr-ai-sched.cc arguments. Defaults match gsoc-nr-rl-based-sched."""
    return {
        "ueNum": args.ueNum,
        "priorityTrafficScenario": args.priorityTrafficScenario,
        "simTime": args.simTime,
        "numerology": args.numerology,
        "centralFrequency": args.centralFrequency,
        "bandwidth": args.bandwidth,
        "totalTxPower": args.totalTxPower,
        "simTag": args.simTag,
        "outputDir": args.outputDir,
        "enableOfdma": args.enableOfdma,
        "enableLcLevelQos": args.enableLcLevelQos,
        "simSeed": args.simSeed,
        "ueLevelSchedulerType": "Ai",
    }


def add_scenario_args(parser):
    parser.add_argument("--ueNum", type=int, default=2, help="Number of UEs")
    parser.add_argument(
        "--priorityTrafficScenario", type=int, default=0, help="0: saturation, 1: medium-load"
    )
    parser.add_argument("--simTime", type=str, default="1000ms", help="Simulation time (ns-3 Time)")
    parser.add_argument("--numerology", type=int, default=0, help="NR numerology")
    parser.add_argument("--centralFrequency", type=float, default=4e9, help="Frequency [Hz]")
    parser.add_argument("--bandwidth", type=float, default=10e6, help="Bandwidth [Hz]")
    parser.add_argument("--totalTxPower", type=float, default=43, help="Total TX power [dBm]")
    parser.add_argument("--simTag", type=str, default="sl-mlp", help="Output filename tag")
    parser.add_argument(
        "--outputDir", type=str, default=".", help="Directory for the FlowMonitor output"
    )
    parser.add_argument("--enableOfdma", type=int, default=0, help="1: Ofdma, 0: Tdma")
    parser.add_argument(
        "--enableLcLevelQos",
        type=int,
        default=0,
        help="1: QoS LC scheduler, 0: Round-Robin LC scheduler",
    )
    parser.add_argument("--simSeed", type=int, default=1, help="RngSeedManager run number")


def run_session(args, policy):
    """Run one simulation, answering every exchange with policy(obs_list).

    policy receives the list of NrSchedulerObservation of the exchange and
    returns one float weight per entry, in the same order. Returns
    (exchanges, per_exchange_us) - the latter measured between the first and
    last exchange, so scenario build-up and FlowMonitor output are excluded.
    """
    # ns3ai_utils.Experiment chdir()s to the ns-3 root, so every path the
    # caller gave relative to its own working directory must be made absolute
    # first.
    args.outputDir = os.path.abspath(args.outputDir)
    os.makedirs(args.outputDir, exist_ok=True)

    exp = Experiment(
        _target(),
        NS3_ROOT,
        py_binding,
        handleFinish=True,
        useVector=True,
        # One element per UE is the largest an exchange can get.
        vectorSize=args.ueNum,
        # 76 bytes per UE; 512 KiB leaves ample headroom (see
        # gsoc-nr-ai-sched.py for the sizing measurements).
        shmSize=512 * 1024,
        # Must match Ns3AiMsgInterface::BuildSegmentName() with the default
        # trial name.
        segName="ns3-ai_single_trial",
    )
    msg = exp.run(setting=scenario_setting(args), show_output=True)
    watchdog = subprocess.Popen(
        [sys.executable, "-c", _WATCHDOG, str(exp.proc.pid), str(os.getpid())]
    )

    exchanges = 0
    first_done = last_done = None
    try:
        while True:
            msg.PyRecvBegin()
            if msg.PyGetFinished():
                break
            msg.PySendBegin()
            obs = msg.GetCpp2PyVector()
            act = msg.GetPy2CppVector()
            obs_list = [obs[i] for i in range(len(obs))]
            weights = policy(obs_list) if obs_list else []
            act.resize(len(obs_list))
            for i, (o, w) in enumerate(zip(obs_list, weights)):
                act[i].rnti = o.rnti
                act[i].weight = float(w)
            exchanges += 1
            msg.PyRecvEnd()
            msg.PySendEnd()
            last_done = time.perf_counter()
            if first_done is None:
                first_done = last_done
    finally:
        watchdog.terminate()
        del exp

    timed = max(exchanges - 1, 0)
    per_us = (last_done - first_done) / timed * 1e6 if timed else 0.0
    return exchanges, per_us
