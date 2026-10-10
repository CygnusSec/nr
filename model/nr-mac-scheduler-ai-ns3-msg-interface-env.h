// Copyright (c) 2026 University of Peradeniya (UoP)
// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#pragma once

#if __has_include("ns3/ai-module.h")
#define HAVE_NS3_AI

#include "nr-mac-scheduler-ai-msg-structs.h"
#include "nr-mac-scheduler-ue-info-ai.h"

#include "ns3/ai-module.h"
#include "ns3/nr-export.h"
#include "ns3/object.h"

#include <string>
#include <vector>

namespace ns3
{

/**
 * @ingroup scheduler
 * @brief ns3-ai message-interface environment for the RL-based NR scheduler.
 *
 * Shared-memory counterpart of NrMacSchedulerAiNs3GymEnv. Instead of ns3-gym
 * it exchanges observations and actions with a Python agent
 * through the ns3-ai Message Interface (vector mode). It
 * implements the NrMacSchedulerUeInfoAi::NotifyCbMsg callback and is bound to a
 * NrMacSchedulerTdmaAi / NrMacSchedulerOfdmaAi through the NotifyCbDlMsg
 * attribute (or SetNotifyCbDlMsg()).
 *
 * Downlink only: NotifyCurrentIteration() reads the UE's downlink scheduler
 * state (m_dlCqi, m_avgTputDl, m_potentialTputDl, m_dlTbSize, m_dlLCG).
 * Binding it to the uplink (the NotifyCbUlMsg attribute or
 * SetNotifyCbUlMsg()) is not supported: the agent would receive downlink
 * observations for an uplink decision. Bind through NotifyCbDlMsg /
 * SetNotifyCbDlMsg() only.
 *
 * Single instance per process: the ns3-ai message interface is a process-wide
 * singleton, so creating a second env would share the same shared-memory
 * channel and corrupt the handshake (the constructor aborts if one already
 * exists).
 *
 * The per-bearer QoS fields exposed in each observation (fiveQI, priority,
 * resourceType, delayBudgetMs) are the standardized 5QI QoS characteristics of
 * 3GPP TS 23.501 section 5.7 (Table 5.7.4-1): see section 5.7.2.1 (5QI),
 * 5.7.3.2 (Resource Type: Non-GBR / GBR / Delay-critical GBR), 5.7.3.3
 * (Priority Level) and 5.7.3.4 (Packet Delay Budget). The CQI is the wideband
 * Channel Quality Indicator of 3GPP TS 38.214 section 5.2.2.1.
 *
 * Per assignment iteration the scheduler calls NotifyCurrentIteration(). This
 * class fills one NrSchedulerObservation per active UE (CQI, throughput, last
 * TB size and a per-bearer lc[] array sorted most-urgent-first), performs one
 * C++->Python / Python->C++ handshake, then applies the per-UE weight returned
 * by the agent as that UE's scheduling weight. The reward is
 * computed on the Python side from the observations; termination uses the
 * native ns3-ai finish flag (NotifySimulationEnd()).
 *
 * Process model: the Python side is the shared-memory creator and launches the
 * ns-3 program; this class joins the segment as a non-creator.
 *
 * @see NrMacSchedulerAiNs3GymEnv
 * @see NrSchedulerObservation
 */
class NR_EXPORT NrMacSchedulerAiNs3MsgInterfaceEnv : public Object
{
  public:
    /**
     * @brief Constructor.
     * Configures the ns3-ai vector message interface and
     * joins the shared-memory segment created by the Python side.
     */
    NrMacSchedulerAiNs3MsgInterfaceEnv();

    /**
     * @brief Destructor.
     */
    ~NrMacSchedulerAiNs3MsgInterfaceEnv() override;

    /**
     * @brief GetTypeId
     * @return The TypeId of the class
     */
    static TypeId GetTypeId();

    /**
     * @brief Notify the environment about the current iteration (bound to the NotifyCbMsg
     * callback).
     *
     * Performs one observation/action exchange with the Python agent.
     *
     * @see NrMacSchedulerUeInfoAi::NotifyCbMsg
     *
     * @param observations the compact per-UE observations (unused, the full state is read from
     * ueVector instead)
     * @param isGameOver unused (termination via the ns3-ai finish flag)
     * @param reward unused (the reward is computed on the Python side)
     * @param extraInfo unused
     * @param updateAllUeWeightsFn callback that applies the per-UE weights
     * @param ueVector the active UEs of the current assignment iteration
     */
    void NotifyCurrentIteration(
        const std::vector<NrMacSchedulerUeInfoAi::UeObservation>& observations,
        bool isGameOver,
        float reward,
        const std::string& extraInfo,
        const NrMacSchedulerUeInfoAi::UpdateAllUeWeightsFn& updateAllUeWeightsFn,
        const std::vector<NrMacSchedulerNs3::UePtrAndBufferReq>& ueVector);

    /**
     * @brief Signal the end of the simulation to the Python agent.
     *
     * Sets the native ns3-ai finish flag so the Python loop can break.
     */
    void NotifySimulationEnd();

    /**
     * @brief Order the active LCs of a UE from the most to the least urgent.
     *
     * This is the order of NrSchedulerObservation::lc: GBR and DC-GBR LCs before
     * non-GBR LCs (3GPP TS 23.501 section 5.7.3.2), each group by ascending
     * priority level (section 5.7.3.3), and LCs of equal priority level by
     * descending ratio of the head-of-line delay to the packet delay budget
     * (section 5.7.3.4). The sort is stable, so LCs that tie on all three keep
     * their input order. The caller reports the first MAX_LCS_PER_UE of them.
     *
     * @param lcs the active LCs of a UE, in any order
     * @return the same LCs, most urgent first
     */
    static std::vector<const NrMacSchedulerLC*> OrderLcsMostUrgentFirst(
        const std::vector<const NrMacSchedulerLC*>& lcs);

  private:
    /// The ns3-ai vector-mode message interface (process-wide singleton).
    Ns3AiMsgInterfaceImpl<NrSchedulerObservation, NrSchedulerAction>* m_msgInterface{nullptr};
};

} // namespace ns3

#endif // HAVE_NS3_AI
