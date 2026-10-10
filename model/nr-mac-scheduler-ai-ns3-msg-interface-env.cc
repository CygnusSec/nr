// Copyright (c) 2026 University of Peradeniya (UoP)
// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "nr-mac-scheduler-ai-ns3-msg-interface-env.h"

#ifdef HAVE_NS3_AI

#include "nr-mac-scheduler-lcg.h"

#include "ns3/abort.h"
#include "ns3/log.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrMacSchedulerAiNs3MsgInterfaceEnv");
NS_OBJECT_ENSURE_REGISTERED(NrMacSchedulerAiNs3MsgInterfaceEnv);

namespace
{
/// Guards against more than one env per process.
/// A second env would share the same shared-memory channel and corrupt the handshake.
bool g_envInstanceExists = false;

/// Sort key for ordering bearers by 3GPP Priority Level (TS 23.501 section
/// 5.7.3.3): the lowest value is the highest priority, so smaller sorts first.
/// A priority of 0 (unset) is mapped to the maximum so it ranks last.
uint16_t
PriorityKey(const NrMacSchedulerLC* lc)
{
    return (lc->m_priority == 0) ? std::numeric_limits<uint16_t>::max() : lc->m_priority;
}

/// Deadline-proximity tie-break for bearers of equal Priority Level: how close
/// the head-of-line packet is to its Packet Delay Budget (TS 23.501 section
/// 5.7.3.4), as holDelay / delayBudget. Larger is more urgent. The inputs are
/// standardized; only their combination is implementation-defined. The delay
/// budget is always set from the 5QI table (NrQosFlow).
double
DeadlineProximity(const NrMacSchedulerLC* lc)
{
    NS_ASSERT_MSG(lc->m_delayBudget > Time(0), "LC " << lc->m_id << " has no packet delay budget");
    return static_cast<double>(lc->m_rlcTransmissionQueueHolDelay) /
           static_cast<double>(lc->m_delayBudget.GetMilliSeconds());
}

/// Order two bearers most-urgent-first: ascending Priority Level (TS 23.501
/// section 5.7.3.3), ties broken by descending deadline proximity.
bool
MoreUrgent(const NrMacSchedulerLC* a, const NrMacSchedulerLC* b)
{
    const uint16_t pa = PriorityKey(a);
    const uint16_t pb = PriorityKey(b);
    if (pa != pb)
    {
        return pa < pb;
    }
    return DeadlineProximity(a) > DeadlineProximity(b);
}

/// Clamp a delay budget (Time) to the uint16_t milliseconds field of the struct.
/// The delay budget is always set from the 5QI table (NrQosFlow).
uint16_t
DelayBudgetMs(const Time& delayBudget)
{
    NS_ASSERT_MSG(delayBudget > Time(0), "LC has no packet delay budget");
    const int64_t ms = delayBudget.GetMilliSeconds();
    return static_cast<uint16_t>(std::min<int64_t>(ms, std::numeric_limits<uint16_t>::max()));
}

} // namespace

NrMacSchedulerAiNs3MsgInterfaceEnv::NrMacSchedulerAiNs3MsgInterfaceEnv()
{
    NS_LOG_FUNCTION(this);
    NS_ABORT_MSG_IF(g_envInstanceExists,
                    "Only one NrMacSchedulerAiNs3MsgInterfaceEnv may exist per process: the "
                    "ns3-ai message interface is a process-wide singleton.");
    g_envInstanceExists = true;

    // The shared-memory segment is created and sized by the Python side. Here we
    // join as a non-creator (SetMemorySize would be ignored, so it is not set).
    auto interface = Ns3AiMsgInterface::Get();
    interface->SetIsMemoryCreator(false);
    interface->SetUseVector(true);
    interface->SetHandleFinish(true);
    m_msgInterface = interface->GetInterface<NrSchedulerObservation, NrSchedulerAction>();
}

NrMacSchedulerAiNs3MsgInterfaceEnv::~NrMacSchedulerAiNs3MsgInterfaceEnv()
{
    NS_LOG_FUNCTION(this);
    g_envInstanceExists = false;
}

TypeId
NrMacSchedulerAiNs3MsgInterfaceEnv::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrMacSchedulerAiNs3MsgInterfaceEnv")
                            .SetParent<Object>()
                            .AddConstructor<NrMacSchedulerAiNs3MsgInterfaceEnv>();
    return tid;
}

std::vector<const NrMacSchedulerLC*>
NrMacSchedulerAiNs3MsgInterfaceEnv::OrderLcsMostUrgentFirst(
    const std::vector<const NrMacSchedulerLC*>& lcs)
{
    // Split GBR/DC-GBR from non-GBR: GBR and DC-GBR bearers rank ahead of
    // non-GBR by their Resource Type (3GPP TS 23.501 section 5.7.3.2).
    std::vector<const NrMacSchedulerLC*> gbrLcs;
    std::vector<const NrMacSchedulerLC*> nonGbrLcs;
    for (const auto* lc : lcs)
    {
        if (lc->m_resourceType > 0) // 1 = GBR, 2 = DC-GBR
        {
            gbrLcs.push_back(lc);
        }
        else
        {
            nonGbrLcs.push_back(lc);
        }
    }

    // Within each group the sort is ascending Priority Level because, per 3GPP
    // TS 23.501 section 5.7.3.3, the lowest Priority Level value corresponds to
    // the highest priority. This matches the NR QoS scheduler, which ranks
    // non-GBR by Priority Level. Bearers of equal priority are tie-broken by
    // deadline proximity (head-of-line delay over Packet Delay Budget, 3GPP TS
    // 23.501 section 5.7.3.4) so that, when more than MAX_LCS_PER_UE bearers are
    // active, truncation keeps the most deadline-critical of the tied bearers.
    // The sort is stable for reproducibility.
    std::stable_sort(gbrLcs.begin(), gbrLcs.end(), MoreUrgent);
    std::stable_sort(nonGbrLcs.begin(), nonGbrLcs.end(), MoreUrgent);

    std::vector<const NrMacSchedulerLC*> ordered;
    ordered.reserve(gbrLcs.size() + nonGbrLcs.size());
    ordered.insert(ordered.end(), gbrLcs.begin(), gbrLcs.end());
    ordered.insert(ordered.end(), nonGbrLcs.begin(), nonGbrLcs.end());
    return ordered;
}

void
NrMacSchedulerAiNs3MsgInterfaceEnv::NotifyCurrentIteration(
    const std::vector<NrMacSchedulerUeInfoAi::UeObservation>&,
    bool,
    float,
    const std::string&,
    const NrMacSchedulerUeInfoAi::UpdateAllUeWeightsFn& updateAllUeWeightsFn,
    const std::vector<NrMacSchedulerNs3::UePtrAndBufferReq>& ueVector)
{
    NS_LOG_FUNCTION(this << ueVector.size());

    // 1. Build and send the per-UE observations (C++ -> Python).
    m_msgInterface->CppSendBegin();
    auto* obsVec = m_msgInterface->GetCpp2PyVector();
    obsVec->resize(ueVector.size());

    for (std::size_t i = 0; i < ueVector.size(); ++i)
    {
        auto uePtr = std::dynamic_pointer_cast<NrMacSchedulerUeInfoAi>(ueVector[i].first);
        NS_ASSERT_MSG(uePtr, "UE is not a NrMacSchedulerUeInfoAi");

        NrSchedulerObservation& obs = obsVec->at(i);
        obs = NrSchedulerObservation{};
        obs.cqi = static_cast<float>(uePtr->m_dlCqi.m_wbCqi);
        obs.avgTput = static_cast<float>(uePtr->m_avgTputDl);
        obs.potentialTput = static_cast<float>(uePtr->m_potentialTputDl);
        obs.assignedBytes = uePtr->m_dlTbSize;
        obs.rnti = uePtr->m_rnti;

        // Collect the UE's active bearers and order them most urgent first
        // (lc[] ordering, see OrderLcsMostUrgentFirst).
        std::vector<const NrMacSchedulerLC*> activeLcs;
        for (const auto& lcg : uePtr->m_dlLCG)
        {
            for (const auto lcId : lcg.second->GetActiveLCIds())
            {
                activeLcs.push_back(lcg.second->GetLC(lcId).get());
            }
        }
        const auto ordered = OrderLcsMostUrgentFirst(activeLcs);

        const uint8_t n =
            static_cast<uint8_t>(std::min<std::size_t>(ordered.size(), MAX_LCS_PER_UE));
        obs.numLcs = n;
        for (uint8_t k = 0; k < n; ++k)
        {
            const NrMacSchedulerLC* lc = ordered[k];
            NrSchedulerLcObservation& lo = obs.lc[k];
            lo.holDelay = lc->m_rlcTransmissionQueueHolDelay;
            lo.delayBudgetMs = DelayBudgetMs(lc->m_delayBudget);
            lo.lcId = static_cast<uint8_t>(lc->m_id);
            lo.fiveQI = lc->m_fiveQi;
            lo.priority = lc->m_priority;
            lo.resourceType = lc->m_resourceType;
            lo.bsr = static_cast<float>(lc->m_rlcTransmissionQueueSize);
        }
    }
    m_msgInterface->CppSendEnd();

    // 2. Receive the per-UE actions (Python -> C++). The agent may only answer
    // for the UEs of this exchange, once each, with a finite weight. Anything
    // else means that the two sides are out of step, so the simulation aborts.
    // Negative weights are valid: the scheduler only compares them.
    std::unordered_set<uint16_t> exchangeRntis;
    for (const auto& ue : ueVector)
    {
        exchangeRntis.insert(ue.first->m_rnti);
    }
    m_msgInterface->CppRecvBegin();
    std::unordered_map<uint16_t, float> rntiToWeight;
    for (const auto& act : *m_msgInterface->GetPy2CppVector())
    {
        NS_ABORT_MSG_IF(exchangeRntis.count(act.rnti) == 0,
                        "The agent returned a weight for RNTI "
                            << act.rnti << ", which is not in this exchange");
        NS_ABORT_MSG_IF(!std::isfinite(act.weight),
                        "The agent returned a non-finite weight for RNTI " << act.rnti);
        NS_ABORT_MSG_IF(!rntiToWeight.emplace(act.rnti, act.weight).second,
                        "The agent returned more than one weight for RNTI " << act.rnti);
    }
    m_msgInterface->CppRecvEnd();

    // 3. Apply the per-UE weights. Every UE in ueVector gets an entry
    // (UpdateAllUeWeights* looks up all of them); UEs the agent did not return
    // default to weight 1.0, with a warning.
    NrMacSchedulerUeInfoAi::Weights ueWeights;
    for (const auto& ue : ueVector)
    {
        const uint16_t rnti = ue.first->m_rnti;

        float weight = 1.0f;
        if (const auto it = rntiToWeight.find(rnti); it != rntiToWeight.end())
        {
            weight = it->second;
        }
        else
        {
            NS_LOG_WARN("The agent returned no weight for RNTI " << rnti
                                                                 << ", using the default 1.0");
        }

        // NB: Weights is keyed by uint8_t, so this truncates the RNTI to 8
        // bits and assumes RNTIs < 256. This is a deliberate deviation from the
        // standard, where the (C-)RNTI is 16-bit (3GPP TS 38.321 section 7.1,
        // range 0x0001-0xFFEF), and it matches the existing UpdateAllUeWeights*
        // lookup, which truncates likewise. The gNB allocates RNTIs sequentially,
        // one per random access attempt, so heavy RACH contention can exceed 255
        // with fewer than 256 UEs. A larger RNTI would silently share the
        // weight of another UE, so it aborts instead.
        NS_ABORT_MSG_IF(rnti > std::numeric_limits<uint8_t>::max(),
                        "RNTI " << rnti << " does not fit the 8-bit key of Weights");
        ueWeights[static_cast<uint8_t>(rnti)] = weight;
    }
    updateAllUeWeightsFn(ueWeights);
}

void
NrMacSchedulerAiNs3MsgInterfaceEnv::NotifySimulationEnd()
{
    NS_LOG_FUNCTION(this);
    if (m_msgInterface)
    {
        m_msgInterface->CppSetFinished();
    }
}

} // namespace ns3

#endif // HAVE_NS3_AI
