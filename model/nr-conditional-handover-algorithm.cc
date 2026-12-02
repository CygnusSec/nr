// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "nr-conditional-handover-algorithm.h"

#include "nr-common.h"

#include "ns3/boolean.h"
#include "ns3/double.h"
#include "ns3/enum.h"
#include "ns3/log.h"
#include "ns3/uinteger.h"

#include <algorithm>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrConditionalHandoverAlgorithm");
NS_OBJECT_ENSURE_REGISTERED(NrConditionalHandoverAlgorithm);

NrConditionalHandoverAlgorithm::NrConditionalHandoverAlgorithm()
    : m_condEvent(COND_EVENT_A3),
      m_secondCondEvent(NONE),
      m_a3OffsetDb(3.0),
      m_a4ThresholdDbm(-80.0),
      m_a5Threshold1Dbm(-100.0),
      m_a5Threshold2Dbm(-100.0),
      m_hysteresisDb(0.0),
      m_preparationThresholdDbm(-157.0),
      m_maxCandidates(2),
      m_attemptCondReconfig(true),
      m_handoverManagementSapUser(nullptr)
{
    NS_LOG_FUNCTION(this);
    m_handoverManagementSapProvider =
        new MemberNrHandoverManagementSapProvider<NrConditionalHandoverAlgorithm>(this);
}

NrConditionalHandoverAlgorithm::~NrConditionalHandoverAlgorithm()
{
    NS_LOG_FUNCTION(this);
}

void
NrConditionalHandoverAlgorithm::DoDispose()
{
    NS_LOG_FUNCTION(this);
    delete m_handoverManagementSapProvider;
}

TypeId
NrConditionalHandoverAlgorithm::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::NrConditionalHandoverAlgorithm")
            .SetParent<NrHandoverAlgorithm>()
            .SetGroupName("Nr")
            .AddConstructor<NrConditionalHandoverAlgorithm>()
            .AddAttribute(
                "CondEvent",
                "The conditional event of the execution condition of every candidate "
                "(condEventId of CondTriggerConfig, TS 38.331 clause 6.3.2).",
                EnumValue(COND_EVENT_A3),
                MakeEnumAccessor<CondEvent>(&NrConditionalHandoverAlgorithm::m_condEvent),
                MakeEnumChecker(COND_EVENT_A3, "A3", COND_EVENT_A4, "A4", COND_EVENT_A5, "A5"))
            .AddAttribute(
                "SecondCondEvent",
                "An optional second conditional event that must be fulfilled together with "
                "CondEvent (condExecutionCond holds up to two events, TS 38.331 clause "
                "5.3.5.13.4).",
                EnumValue(NONE),
                MakeEnumAccessor<CondEvent>(&NrConditionalHandoverAlgorithm::m_secondCondEvent),
                MakeEnumChecker(NONE,
                                "None",
                                COND_EVENT_A3,
                                "A3",
                                COND_EVENT_A4,
                                "A4",
                                COND_EVENT_A5,
                                "A5"))
            .AddAttribute("A3Offset",
                          "a3-Offset of condEventA3 in dB (TS 38.331 clause 5.5.4.4): the "
                          "candidate must be more than this better than the serving cell. "
                          "Signalled in steps of 0.5 dB.",
                          DoubleValue(3.0),
                          MakeDoubleAccessor(&NrConditionalHandoverAlgorithm::m_a3OffsetDb),
                          MakeDoubleChecker<double>(-15.0, 15.0))
            .AddAttribute("A4Threshold",
                          "a4-Threshold of condEventA4 in dBm (TS 38.331 clause 5.5.4.5): the "
                          "candidate must be better than this absolute RSRP. Signalled in steps "
                          "of 1 dB.",
                          DoubleValue(-80.0),
                          MakeDoubleAccessor(&NrConditionalHandoverAlgorithm::m_a4ThresholdDbm),
                          MakeDoubleChecker<double>())
            .AddAttribute("A5Threshold1",
                          "a5-Threshold1 of condEventA5 in dBm (TS 38.331 clause 5.5.4.6): the "
                          "serving cell must be worse than this absolute RSRP. Signalled in "
                          "steps of 1 dB.",
                          DoubleValue(-100.0),
                          MakeDoubleAccessor(&NrConditionalHandoverAlgorithm::m_a5Threshold1Dbm),
                          MakeDoubleChecker<double>())
            .AddAttribute("A5Threshold2",
                          "a5-Threshold2 of condEventA5 in dBm (TS 38.331 clause 5.5.4.6): the "
                          "candidate must be better than this absolute RSRP. Signalled in steps "
                          "of 1 dB.",
                          DoubleValue(-100.0),
                          MakeDoubleAccessor(&NrConditionalHandoverAlgorithm::m_a5Threshold2Dbm),
                          MakeDoubleChecker<double>())
            .AddAttribute("Hysteresis",
                          "Hysteresis of the conditional events in dB (TS 38.331 clauses 5.5.4.4 "
                          "to 5.5.4.6). Signalled in steps of 0.5 dB.",
                          DoubleValue(0.0),
                          MakeDoubleAccessor(&NrConditionalHandoverAlgorithm::m_hysteresisDb),
                          MakeDoubleChecker<double>(0.0, 15.0))
            .AddAttribute("TimeToTrigger",
                          "timeToTrigger of the conditional events: how long the entering "
                          "condition must hold for an event to be fulfilled, and the leaving "
                          "condition for it to stop being fulfilled (TS 38.331 clause "
                          "5.3.5.13.4). Rounded up to the next value of the TimeToTrigger "
                          "information element.",
                          TimeValue(MilliSeconds(0)),
                          MakeTimeAccessor(&NrConditionalHandoverAlgorithm::m_timeToTrigger),
                          MakeTimeChecker(MilliSeconds(0), MilliSeconds(5120)))
            .AddAttribute(
                "PreparationThreshold",
                "RSRP in dBm above which a reported neighbour cell is prepared as a "
                "conditional handover candidate (the a4-Threshold of the Event A4 "
                "measurement report that drives the preparation, TS 38.331 clause "
                "5.5.4.5). The default prepares every detected neighbour.",
                DoubleValue(-157.0),
                MakeDoubleAccessor(&NrConditionalHandoverAlgorithm::m_preparationThresholdDbm),
                MakeDoubleChecker<double>())
            .AddAttribute("MaxCandidates",
                          "Largest number of candidate cells prepared for a UE, at most the 8 "
                          "of maxNrofCondCells (TS 38.331 clause 6.4).",
                          UintegerValue(2),
                          MakeUintegerAccessor(&NrConditionalHandoverAlgorithm::m_maxCandidates),
                          MakeUintegerChecker<uint8_t>(1, NrRrcSap::MAX_NROF_COND_CELLS))
            .AddAttribute(
                "AttemptCondReconfig",
                "Whether the UE is configured with attemptCondReconfig: after a radio "
                "link failure or a handover failure it executes the conditional "
                "reconfiguration of the selected cell if that cell is a candidate, "
                "instead of leaving the connection (TS 38.331 clause 5.3.7.3).",
                BooleanValue(true),
                MakeBooleanAccessor(&NrConditionalHandoverAlgorithm::m_attemptCondReconfig),
                MakeBooleanChecker());
    return tid;
}

void
NrConditionalHandoverAlgorithm::SetNrHandoverManagementSapUser(NrHandoverManagementSapUser* s)
{
    NS_LOG_FUNCTION(this << s);
    m_handoverManagementSapUser = s;
}

NrHandoverManagementSapProvider*
NrConditionalHandoverAlgorithm::GetNrHandoverManagementSapProvider()
{
    NS_LOG_FUNCTION(this);
    return m_handoverManagementSapProvider;
}

uint16_t
NrConditionalHandoverAlgorithm::QuantizeTimeToTrigger(Time timeToTrigger)
{
    static const uint16_t values[] =
        {0, 40, 64, 80, 100, 128, 160, 256, 320, 480, 512, 640, 1024, 1280, 2560, 5120};
    for (uint16_t value : values)
    {
        if (MilliSeconds(value) >= timeToTrigger)
        {
            return value;
        }
    }
    return 5120;
}

NrRrcSap::ReportConfigEutra
NrConditionalHandoverAlgorithm::MakeCondTriggerConfig(CondEvent event) const
{
    NrRrcSap::ReportConfigEutra config;
    config.condTriggerConfig = true;
    config.triggerQuantity = NrRrcSap::ReportConfigEutra::RSRP;
    config.hysteresis = nr::EutranMeasurementMapping::ActualHysteresis2IeValue(m_hysteresisDb);
    config.timeToTrigger = QuantizeTimeToTrigger(m_timeToTrigger);
    switch (event)
    {
    case COND_EVENT_A4:
        config.eventId = NrRrcSap::ReportConfigEutra::EVENT_A4;
        config.threshold1.range = nr::EutranMeasurementMapping::Dbm2RsrpRange(m_a4ThresholdDbm);
        break;
    case COND_EVENT_A5:
        config.eventId = NrRrcSap::ReportConfigEutra::EVENT_A5;
        config.threshold1.range = nr::EutranMeasurementMapping::Dbm2RsrpRange(m_a5Threshold1Dbm);
        config.threshold2.range = nr::EutranMeasurementMapping::Dbm2RsrpRange(m_a5Threshold2Dbm);
        break;
    case COND_EVENT_A3:
    default:
        config.eventId = NrRrcSap::ReportConfigEutra::EVENT_A3;
        config.a3Offset = nr::EutranMeasurementMapping::ActualA3Offset2IeValue(m_a3OffsetDb);
        break;
    }
    return config;
}

void
NrConditionalHandoverAlgorithm::DoInitialize()
{
    NS_LOG_FUNCTION(this);

    // The measurement report that drives the preparation of the candidates
    NrRrcSap::ReportConfigEutra reportConfig;
    reportConfig.eventId = NrRrcSap::ReportConfigEutra::EVENT_A4;
    reportConfig.threshold1.choice = NrRrcSap::ThresholdEutra::THRESHOLD_RSRP;
    reportConfig.threshold1.range =
        nr::EutranMeasurementMapping::Dbm2RsrpRange(m_preparationThresholdDbm);
    reportConfig.triggerQuantity = NrRrcSap::ReportConfigEutra::RSRP;
    reportConfig.reportInterval = NrRrcSap::ReportConfigEutra::MS120;
    m_measIds = m_handoverManagementSapUser->AddUeMeasReportConfigForHandover(reportConfig);

    // The conditional events of the execution condition (TS 38.331 clause 5.3.5.13.4)
    m_condMeasIds.clear();
    m_condMeasIds.push_back(m_handoverManagementSapUser->AddUeMeasReportConfigForHandover(
        MakeCondTriggerConfig(m_condEvent)));
    if (m_secondCondEvent != NONE)
    {
        m_condMeasIds.push_back(m_handoverManagementSapUser->AddUeMeasReportConfigForHandover(
            MakeCondTriggerConfig(m_secondCondEvent)));
    }

    NrHandoverAlgorithm::DoInitialize();
}

void
NrConditionalHandoverAlgorithm::DoReportUeMeas(uint16_t rnti, NrRrcSap::MeasResults measResults)
{
    NS_LOG_FUNCTION(this << rnti << (uint16_t)measResults.measId);

    if (std::find(m_measIds.begin(), m_measIds.end(), measResults.measId) == m_measIds.end())
    {
        NS_LOG_WARN("Ignoring measId " << (uint16_t)measResults.measId);
        return;
    }
    if (!measResults.haveMeasResultNeighCells || measResults.measResultListEutra.empty())
    {
        return;
    }

    // TS 38.300 clause 9.2.3.4.2, steps 2 and 3: the strongest reported neighbours become the
    // candidates. The gNB RRC ignores a cell that already is one and enforces MaxCandidates.
    std::vector<NrRrcSap::MeasResultEutra> neighbours;
    for (const auto& neigh : measResults.measResultListEutra)
    {
        if (neigh.haveRsrpResult)
        {
            neighbours.push_back(neigh);
        }
    }
    std::stable_sort(neighbours.begin(), neighbours.end(), [](const auto& a, const auto& b) {
        return a.rsrpResult > b.rsrpResult;
    });
    if (neighbours.size() > m_maxCandidates)
    {
        neighbours.resize(m_maxCandidates);
    }
    for (const auto& neigh : neighbours)
    {
        NS_LOG_LOGIC("Requesting conditional handover of RNTI " << rnti << " to candidate cell "
                                                                << neigh.physCellId);
        m_handoverManagementSapUser->TriggerConditionalHandover(rnti,
                                                                neigh.physCellId,
                                                                m_condMeasIds,
                                                                m_attemptCondReconfig,
                                                                m_maxCandidates);
    }
}

} // namespace ns3
