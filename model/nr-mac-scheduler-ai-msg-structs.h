// Copyright (c) 2026 University of Peradeniya (UoP)
// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#pragma once

#include <cstdint>

namespace ns3
{

/**
 * @file nr-mac-scheduler-ai-msg-structs.h
 * @ingroup scheduler
 * @brief Plain-old-data message structs exchanged between the NR MAC scheduler
 *        (C++) and a Python agent through the ns3-ai message interface.
 *
 * These structs are placed byte-for-byte in shared memory (ns3-ai vector-based
 * message interface, one element per UE), so their layout is a binary contract
 * between C++ and Python: every field offset and size is verified by the
 * nr-mac-scheduler-ai-msg-structs test suite and mirrored by the pybind11
 * bindings. Do not reorder or resize fields without updating both.
 *
 * Exchange flow : one observation/action exchange happens per scheduler
 * assignment iteration (inside the resource-assignment loop, possibly many
 * times per slot), not once per slot. The Python side must simply loop
 * receive/send until the ns3-ai finish flag is set, and must not assume any
 * fixed time flow. An empty observation vector is a valid exchange (no
 * active UE in that iteration).
 *
 * Reward and episode termination are intentionally not part of these structs:
 * the reward is computed on the Python side from the observations, and
 * termination uses the native ns3-ai finish handling.
 *
 * The number of UEs per exchange is dynamic (the vector length), so no fixed
 * maximum UE count is needed. Only the per-UE bearer list is bounded.
 */

/// Maximum number of logical channels (LCs) reported per UE.
///
/// This bounds LCs, not logical channel groups (LCGs): the environment walks
/// every LCG of the UE and collects each of its active LCs. The value is not
/// related to the number of LCGs.
///
/// The observation is a fixed-layout struct placed in shared memory, so the
/// per-UE LC list needs a compile-time bound. When a UE has more active LCs
/// than this, only the MAX_LCS_PER_UE most urgent ones are reported (see
/// NrSchedulerObservation::lc). Changing the value changes the struct layout,
/// so the pybind11 bindings and the layout tests must be updated with it.
static constexpr uint32_t MAX_LCS_PER_UE = 4;

/**
 * @brief Per-bearer (logical channel) observation for one UE.
 *
 * Holds the Quality-of-Service fields that are inherently per-bearer, so the
 * Python agent can see how each of a UE's traffic streams is doing rather
 * than only an aggregate. One of these is filled per active bearer of the UE.
 *
 * All fields come from the gNB-side downlink RLC buffer reports. The
 * message-interface environment is downlink-only (see
 * NrMacSchedulerAiNs3MsgInterfaceEnv), so no uplink state is reported here.
 *
 */
struct NrSchedulerLcObservation
{
    uint16_t holDelay;      //!< Head-of-line delay of the bearer in ms
    uint16_t delayBudgetMs; //!< Packet delay budget of the bearer's 5QI in ms
    uint8_t lcId;           //!< Logical Channel identifier
    uint8_t fiveQI;         //!< 5G QoS Identifier (QoS class) of this bearer
    uint8_t priority;       //!< QoS priority level associated with the 5QI
    uint8_t resourceType;   //!< Resource type of the 5QI (non-GBR, GBR or DC-GBR)
    float bsr;              //!< Bytes waiting in this bearer
};

/**
 * @brief Per-UE observation written by C++ for the Python agent (C++ -> Python).
 *
 * One of these is pushed per active UE into the ns3-ai message-interface
 * vector each assignment iteration, so the number of UEs is dynamic (the
 * vector length).
 *
 * The lc array holds up to MAX_LCS_PER_UE of the UE's active bearers, sorted
 * most-urgent-first: GBR/DC-GBR bearers first, then non-GBR bearers, each group
 * ranked by ascending 3GPP Priority Level (TS 23.501 section 5.7.3.3), ties
 * broken by deadline proximity (holDelay / delayBudget). Bearers beyond
 * MAX_LCS_PER_UE are dropped, and only the first numLcs entries are valid. The agent still emits
 * a single scheduling weight per UE, because the NR scheduler allocates
 * resources per UE, distributing an assigned transport block among the UE's
 * bearers remains the job of the configured LC algorithm.
 *
 */
struct NrSchedulerObservation
{
    float cqi;              //!< Wideband Channel Quality Indicator of the UE
    float avgTput;          //!< Historical average throughput of the UE, in bytes per OFDM
                            //!< symbol (exponential average of TB size / assigned symbols)
    float potentialTput;    //!< Instantaneous achievable throughput of the UE, in bytes per
                            //!< OFDM symbol (TB size at the current MCS and rank / symbols)
    uint32_t assignedBytes; //!< TB size, in bytes, of the resources assigned to the UE so
                            //!< far in the slot being scheduled (0 before its first assignment)
    uint16_t rnti;          //!< Radio Network Temporary Identifier
    uint8_t numLcs;         //!< Number of valid entries in lc
    NrSchedulerLcObservation lc[MAX_LCS_PER_UE]; //!< Per-bearer QoS, most urgent first
};

/**
 * @brief Per-UE action sent from the Python agent back to C++ (Python -> C++).
 *
 * One of these is pushed per active UE into the ns3-ai message-interface
 * vector. Actions are matched to UEs by rnti, so the agent
 * may return them in any order. A higher weight means the scheduler gives
 * that UE more resources.
 *
 */
struct NrSchedulerAction
{
    uint16_t rnti; //!< Radio Network Temporary Identifier of the UE this weight applies to
    float weight;  //!< Scheduling weight assigned by the agent
};

} // namespace ns3
