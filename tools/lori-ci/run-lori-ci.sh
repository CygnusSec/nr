#!/usr/bin/env bash
# Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
#
# SPDX-License-Identifier: GPL-2.0-only

# Builds ns-3 with nr and LORI and runs the LORI examples and tests, first
# without and then with the O-RAN SC Near-RT RIC.
#
# It is meant for the daily-lori-e2e CI job (.gitlab-ci-lori.yml), but it only needs
# a Docker daemon, so it can also be run by hand. Docker-in-Docker is assumed:
# the RIC containers and the "lori-ns3" container, which builds ns-3 and runs
# the simulations, are created in the daemon of DOCKER_HOST. The simulations
# reach the E2 termination of the RIC (10.0.2.10, SCTP port 36421) because the
# lori-ns3 container joins the RIC network. SCTP sockets are created by the
# kernel of the runner host, so its sctp module must be available.
#
# Usage: run-lori-ci.sh <command>
#   cleanup   stop and remove the RIC and lori-ns3 containers, then check that
#             no RIC container is left (used before and after the job)
#   run       build and run everything; needs ns-3-dev with contrib/nr and
#             contrib/lori in the working directory (the configure step
#             downloads e2sim and the RIC into contrib/lori)
#
# The logs are written to ns-3-dev/lori-ci-logs. If CCACHE_DIR is set, ccache
# uses it, so that it can be kept between jobs.

set -euo pipefail

WORK_DIR="${PWD}"
NS3_DIR="${WORK_DIR}/ns-3-dev"
RIC_DIR="${NS3_DIR}/contrib/lori/ric"
# Inside ns-3-dev, which the xApp container mounts at /ns3dev
LOGS="${NS3_DIR}/lori-ci-logs"
NS3_IMAGE="ubuntu:24.04"
NS3_CONTAINER="lori-ns3"
# Name of the network created by "docker compose" for the RIC (project "ric")
RIC_PROJECT="ric"
RIC_NETWORK="${RIC_PROJECT}_ric_network"
NS3_IP="10.0.2.30"
E2MGR_STATES="http://10.0.2.11:3800/v1/nodeb/states"

log()
{
    echo "=== [$(date +%H:%M:%S)] $*"
}

fail()
{
    echo "ERROR: $*" >&2
    exit 1
}

ric_containers()
{
    docker ps -a --format '{{.Names}}' | grep -E '^(ric_|python_xapp_runner$)' || true
}

# Stop the RIC whatever state it is in. Works even if the RIC directory does
# not exist (e.g. the job failed before cloning LORI).
ric_down()
{
    # Otherwise the RIC network cannot be removed
    docker network disconnect --force "${RIC_NETWORK}" "${NS3_CONTAINER}" > /dev/null 2>&1 || true
    if [ -f "${RIC_DIR}/docker-compose.yml" ]; then
        docker compose -p "${RIC_PROJECT}" --project-directory "${RIC_DIR}" \
            -f "${RIC_DIR}/docker-compose.yml" down --volumes --remove-orphans --timeout 10 ||
            true
    fi
    local left
    left=$(ric_containers)
    if [ -n "${left}" ]; then
        # shellcheck disable=SC2086
        docker rm -f ${left} > /dev/null || true
    fi
    docker network rm "${RIC_NETWORK}" > /dev/null 2>&1 || true
}

assert_no_ric()
{
    local left
    left=$(ric_containers)
    if [ -n "${left}" ]; then
        fail "Near-RT RIC containers still present: ${left}"
    fi
    if docker network inspect "${RIC_NETWORK}" > /dev/null 2>&1; then
        fail "Near-RT RIC network ${RIC_NETWORK} still present"
    fi
    log "No Near-RT RIC running"
}

cleanup()
{
    docker rm -f "${NS3_CONTAINER}" > /dev/null 2>&1 || true
    ric_down
    assert_no_ric
}

# Run a command in the lori-ns3 container, from the ns-3-dev directory
ns3_exec()
{
    local env=()
    [ -n "${CCACHE_DIR:-}" ] && env=(-e "CCACHE_DIR=${CCACHE_DIR}")
    docker exec "${env[@]}" -w "${NS3_DIR}" "${NS3_CONTAINER}" bash -c "$1"
}

start_ns3_container()
{
    # The working directory is shared with the Docker daemon (GitLab shares the
    # builds directory with the dind service), so it is mounted at the same path.
    docker run -d --name "${NS3_CONTAINER}" -v "${WORK_DIR}:${WORK_DIR}" "${NS3_IMAGE}" \
        sleep infinity > /dev/null
    docker exec "${NS3_CONTAINER}" test -d "${NS3_DIR}/contrib/lori" ||
        fail "${WORK_DIR} is not visible inside the containers; the Docker daemon must share it"

    log "Installing the build dependencies in ${NS3_CONTAINER}"
    docker exec -e DEBIAN_FRONTEND=noninteractive "${NS3_CONTAINER}" bash -c "
        apt-get update -qq &&
        apt-get install -qq --no-install-recommends --yes \
            ca-certificates g++ cmake ninja-build ccache git curl python3 \
            libc6-dev libsqlite3-dev libeigen3-dev \
            build-essential libsctp-dev autoconf automake libtool bison flex \
            libboost-all-dev > /dev/null"

    # Fail early, with a clear message, if the runner host has no SCTP
    docker exec "${NS3_CONTAINER}" python3 -c \
        "import socket; socket.socket(socket.AF_INET, socket.SOCK_STREAM, socket.IPPROTO_SCTP)" ||
        fail "SCTP is not available on the runner host (load the sctp kernel module)"
}

build()
{
    log "Configuring and building ns-3 with LORI"
    ns3_exec "./ns3 configure -d default -GNinja --enable-examples --enable-tests \
        --enable-modules=lori --filter-module-examples-and-tests=lori"
    ns3_exec "./ns3 build"
}

# Start a simulation in the background. Its output goes to <name>.sim.log and
# its exit code to <name>.sim.exit.
# $1 name, $2 timeout (as accepted by timeout(1)), $3 program and arguments
start_sim()
{
    local name=$1 duration=$2 program=$3
    rm -f "${LOGS}/${name}.sim.exit"
    log "Starting ${program}"
    docker exec -d -w "${NS3_DIR}" "${NS3_CONTAINER}" bash -c \
        "./ns3 run --no-build --command-template='timeout ${duration} %s' '${program}' \
         > '${LOGS}/${name}.sim.log' 2>&1; echo \$? > '${LOGS}/${name}.sim.exit'"
}

# Wait for a simulation started with start_sim and print its exit code
# $1 name, $2 maximum wait in seconds
wait_sim()
{
    local name=$1 max=$2 waited=0
    while [ ! -s "${LOGS}/${name}.sim.exit" ]; do
        [ "${waited}" -ge "${max}" ] && fail "${name}: the simulation did not finish in ${max} s"
        sleep 5
        waited=$((waited + 5))
    done
    cat "${LOGS}/${name}.sim.exit"
}

# Check that a simulation ended normally. A simulation that runs until its
# timeout (exit code 124) is accepted only when $3 is "timeout-ok".
# $1 name, $2 exit code, $3 "timeout-ok" or empty
check_exit()
{
    local name=$1 code=$2 mode=${3:-}
    if [ "${code}" = "0" ] || { [ "${code}" = "124" ] && [ "${mode}" = "timeout-ok" ]; }; then
        log "${name}: simulation ended normally (exit ${code})"
        return
    fi
    tail -n 50 "${LOGS}/${name}.sim.log" | tr -d '\0'
    fail "${name}: simulation failed (exit ${code})"
}

# Check that a log has at least $3 lines matching the extended regex $2
# $1 log file, $2 regex, $3 minimum count, $4 description
expect_lines()
{
    local file=$1 regex=$2 min=$3 what=$4 count
    # The simulation logs can contain NUL bytes, hence -a
    count=$(grep -a -c -E "${regex}" "${file}" || true)
    if [ "${count}" -lt "${min}" ]; then
        fail "$(basename "${file}"): expected at least ${min} '${what}', found ${count}"
    fi
    log "$(basename "${file}"): ${count} x '${what}'"
}

ric_up()
{
    log "Starting the Near-RT RIC"
    docker compose -p "${RIC_PROJECT}" --project-directory "${RIC_DIR}" \
        -f "${RIC_DIR}/docker-compose.yml" up -d --build --quiet-pull
    docker network connect --ip "${NS3_IP}" "${RIC_NETWORK}" "${NS3_CONTAINER}"
    local start=${SECONDS}
    until ns3_exec "curl -sf -m 5 ${E2MGR_STATES} > /dev/null"; do
        if [ $((SECONDS - start)) -ge 300 ]; then
            ric_diagnostics
            fail "the E2 manager of the RIC did not answer in 300 s"
        fi
        sleep 5
    done
    log "Near-RT RIC ready after $((SECONDS - start)) s"
}

# Print what is needed to find out why the RIC is not reachable
ric_diagnostics()
{
    docker ps -a --format '{{.Names}} {{.Status}}'
    docker logs --tail 20 ric_e2mgr 2>&1 | cut -c1-300 || true
    ns3_exec "ip -4 addr 2> /dev/null; curl -sv -m 5 ${E2MGR_STATES}" || true
}

# Wait until $2 E2 nodes of simulation $1 are connected to the RIC
wait_e2_nodes()
{
    local name=$1 nodes=$2 start=${SECONDS} connected
    while true; do
        connected=$(ns3_exec "curl -sf -m 5 ${E2MGR_STATES}" | grep -o '"CONNECTED"' | wc -l || true)
        [ "${connected}" -ge "${nodes}" ] && break
        if [ -s "${LOGS}/${name}.sim.exit" ]; then
            tail -n 50 "${LOGS}/${name}.sim.log" | tr -d '\0'
            fail "${name}: the simulation ended before its E2 nodes connected to the RIC"
        fi
        if [ $((SECONDS - start)) -ge 600 ]; then
            ric_diagnostics
            fail "only ${connected} of ${nodes} E2 nodes connected to the RIC after 600 s"
        fi
        sleep 5
    done
    log "${connected} E2 nodes connected to the RIC"
}

# Start an xApp in the python_xapp_runner container. The container mounts
# ns-3-dev at /ns3dev, so the log ends up in ${LOGS}.
# $1 name, $2 xApp command line
start_xapp()
{
    local name=$1 xapp=$2
    log "Starting the xApp: ${xapp}"
    docker exec -d python_xapp_runner sh -c \
        "cd /opt/xApps && ${xapp} > /ns3dev/lori-ci-logs/${name}.xapp.log 2>&1"
}

# Run one example with the RIC: start the RIC, start the simulation, wait for
# its E2 nodes, start the xApp, wait for the simulation, then stop the RIC.
# $1 name, $2 number of gNBs, $3 timeout, $4 max wait, $5 program, $6 xApp,
# $7 "timeout-ok" or empty
run_with_ric()
{
    local name=$1 nodes=$2 duration=$3 max=$4 program=$5 xapp=$6 mode=${7:-}
    ric_up
    start_sim "${name}" "${duration}" "${program} --ipE2TermRic=10.0.2.10"
    wait_e2_nodes "${name}" "${nodes}"
    start_xapp "${name}" "${xapp}"
    check_exit "${name}" "$(wait_sim "${name}" "${max}")" "${mode}"
    ric_down
}

run()
{
    mkdir -p "${LOGS}"
    start_ns3_container
    build

    log "Part 1: without the Near-RT RIC"
    ns3_exec "./test.py --no-build --verbose-failed -s lori-prb-usage"
    # lori-sample and lori-mimo-demo always connect to a RIC, so only
    # lori-ho-restriction runs here, as a plain discrete-event simulation
    start_sim ho-restriction-no-ric 30m "lori-ho-restriction --disableE2=true --simDuration=2"
    check_exit ho-restriction-no-ric "$(wait_sim ho-restriction-no-ric 1900)"

    log "Part 2: with the Near-RT RIC"
    # lori-sample has no end, so it runs until its timeout. The xApp sends
    # E2SM-RC Style 2/Action 6 and Style 3/Action 1 and 4 every 5 s.
    run_with_ric sample 1 60 300 "lori-sample" "./kpm_rc_xapp.py --std_rc" timeout-ok
    expect_lines "${LOGS}/sample.sim.log" "E2-SETUP-REQUEST" 1 "E2 setup request sent"
    expect_lines "${LOGS}/sample.sim.log" "subscription callback" 1 "KPM subscription received"
    expect_lines "${LOGS}/sample.xapp.log" "RIC Indication Content" 1 "KPM indication at the xApp"
    expect_lines "${LOGS}/sample.sim.log" "Style2/Action6" 1 "Style 2/Action 6 control"
    expect_lines "${LOGS}/sample.sim.log" "Style3/Action4" 1 "Style 3/Action 4 control"

    run_with_ric mimo-demo 1 20m 1300 "lori-mimo-demo --simTime=20s" "./kpm_rc_xapp.py --std_rc"
    expect_lines "${LOGS}/mimo-demo.sim.log" "subscription callback" 1 "KPM subscription received"
    expect_lines "${LOGS}/mimo-demo.xapp.log" "RIC Indication Content" 1 "KPM indication at the xApp"
    expect_lines "${LOGS}/mimo-demo.sim.log" "Getting control callback" 1 "RC control received"

    # 3 macro + 3 micro gNBs, each its own E2 node
    run_with_ric ho-restriction 6 60m 3700 "lori-ho-restriction --simDuration=10" \
        "./ho_restriction_xapp.py"
    expect_lines "${LOGS}/ho-restriction.sim.log" "subscription callback" 6 "KPM subscription received"
    expect_lines "${LOGS}/ho-restriction.xapp.log" "\[KPM\]" 6 "KPM report at the xApp"

    log "All LORI examples and tests passed"
}

case "${1:-}" in
cleanup) cleanup ;;
run) run ;;
*)
    echo "Usage: $0 cleanup|run" >&2
    exit 2
    ;;
esac
