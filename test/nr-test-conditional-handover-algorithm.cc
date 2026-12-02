// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-conditional-handover-algorithm.cc
 *
 * @brief Test suite `nr-conditional-handover-algorithm`: the source gNB algorithm that selects
 * the conditional handover (CHO) candidates and their execution condition
 * (NrConditionalHandoverAlgorithm).
 *
 * Covered: the preparation measurement report and the conditional events (reportType
 * condTriggerConfig) it configures, and the candidates it requests from the measurement
 * reports, with their execution condition.
 *
 * Reference documents: 3GPP TS 38.300 clause 9.2.3.4 and TS 38.331 clause 5.3.5.13
 * (Rel-16 conditional handover, work item NR_Mob_enh), with the events of TS 38.331 clauses
 * 5.5.4.4 to 5.5.4.6. condEventA3 and condEventA5 are Rel-16, condEventA4 is Rel-17
 * (CondTriggerConfig, TS 38.331 clause 6.3.2).
 *
 * @note The suite `nr-conditional-handover-preparation` runs the preparation over Xn and the
 * conditional reconfiguration of the UE in live multi-cell simulations.
 */

#include "ns3/boolean.h"
#include "ns3/double.h"
#include "ns3/enum.h"
#include "ns3/nr-conditional-handover-algorithm.h"
#include "ns3/nr-handover-management-sap.h"
#include "ns3/nr-rrc-sap.h"
#include "ns3/nstime.h"
#include "ns3/simulator.h"
#include "ns3/test.h"
#include "ns3/uinteger.h"

#include <vector>

namespace ns3
{

/**
 * @ingroup tests
 *
 * @brief A handover-management SAP user that records the measurement reporting requests, the
 * TriggerHandover calls and the TriggerConditionalHandover calls of a handover algorithm.
 */
class HandoverTriggerRecorder : public NrHandoverManagementSapUser
{
  public:
    std::vector<uint8_t> AddUeMeasReportConfigForHandover(
        NrRrcSap::ReportConfigEutra reportConfig) override
    {
        m_reportConfigs.push_back(reportConfig);
        return {static_cast<uint8_t>(m_reportConfigs.size())};
    }

    void TriggerHandover(uint16_t rnti, uint16_t targetCellId) override
    {
        m_triggers.push_back({rnti, targetCellId});
    }

    bool IsHandoverRestricted(uint16_t rnti, uint16_t targetCellId) override
    {
        return false;
    }

    void TriggerConditionalHandover(uint16_t rnti,
                                    uint16_t candidateCellId,
                                    std::vector<std::vector<uint8_t>> condMeasIds,
                                    bool attemptCondReconfig,
                                    uint8_t maxCandidates) override
    {
        m_choRequests.push_back(
            {rnti, candidateCellId, condMeasIds, attemptCondReconfig, maxCandidates});
    }

    /// A TriggerConditionalHandover call
    struct ChoRequest
    {
        uint16_t rnti;                                 ///< the UE
        uint16_t candidateCellId;                      ///< the candidate cell
        std::vector<std::vector<uint8_t>> condMeasIds; ///< the execution condition
        bool attemptCondReconfig;                      ///< attemptCondReconfig
        uint8_t maxCandidates;                         ///< largest number of candidates
    };

    /// The measurement identity given for the n-th requested report configuration is n + 1
    static constexpr uint8_t MEAS_ID = 1;

    std::vector<NrRrcSap::ReportConfigEutra> m_reportConfigs; ///< requested report configurations
    std::vector<std::pair<uint16_t, uint16_t>> m_triggers;    ///< (rnti, targetCellId) triggers
    std::vector<ChoRequest> m_choRequests;                    ///< conditional handover requests
};

/**
 * @ingroup tests
 *
 * @brief The conditional handover algorithm of the source gNB (NrConditionalHandoverAlgorithm)
 * configures the preparation measurement report and the conditional events, and requests the
 * candidates from the measurement reports fed through its handover-management SAP. It never
 * commands a handover itself.
 *
 * @see 3GPP TS 38.300 clause 9.2.3.4.2 (steps 2 and 3: the source decides to use CHO and
 * requests it for one or more candidate cells) and TS 38.331 clauses 5.3.5.13.4 and 6.3.2
 * (condExecutionCond of one or two MeasId whose reportConfig is a CondTriggerConfig: condEventA3,
 * condEventA4, condEventA5 with a3-Offset, thresholds, hysteresis and timeToTrigger).
 */
class NrConditionalHandoverAlgorithmTestCase : public TestCase
{
  public:
    NrConditionalHandoverAlgorithmTestCase()
        : TestCase("NR CHO algorithm: conditional events and candidate requests via the SAP")
    {
    }

  private:
    /**
     * @param measId the measurement identity of the report
     * @param servingRange the serving-cell RSRP range level
     * @param neighbours the (cell identity, RSRP range level) of the reported neighbours
     * @return a measurement report
     */
    static NrRrcSap::MeasResults MakeReport(
        uint8_t measId,
        uint8_t servingRange,
        const std::vector<std::pair<uint16_t, uint8_t>>& neighbours)
    {
        NrRrcSap::MeasResults m;
        m.measId = measId;
        m.measResultPCell.rsrpResult = servingRange;
        m.haveMeasResultNeighCells = !neighbours.empty();
        for (const auto& [cellId, range] : neighbours)
        {
            NrRrcSap::MeasResultEutra neigh;
            neigh.physCellId = cellId;
            neigh.haveRsrpResult = true;
            neigh.rsrpResult = range;
            m.measResultListEutra.push_back(neigh);
        }
        return m;
    }

    void DoRun() override
    {
        // CondEvent A3 (the default) with a 3 dB offset, 1.5 dB hysteresis and a
        // time-to-trigger of 150 ms; neighbours above -100 dBm are prepared, two at most
        Ptr<NrConditionalHandoverAlgorithm> algo = CreateObject<NrConditionalHandoverAlgorithm>();
        algo->SetAttribute("A3Offset", DoubleValue(3.0));
        algo->SetAttribute("Hysteresis", DoubleValue(1.5));
        algo->SetAttribute("TimeToTrigger", TimeValue(MilliSeconds(150)));
        algo->SetAttribute("PreparationThreshold", DoubleValue(-100.0));
        algo->SetAttribute("MaxCandidates", UintegerValue(2));
        HandoverTriggerRecorder recorder;
        algo->SetNrHandoverManagementSapUser(&recorder);
        algo->Initialize();
        NrHandoverManagementSapProvider* sap = algo->GetNrHandoverManagementSapProvider();

        NS_TEST_ASSERT_MSG_EQ(recorder.m_reportConfigs.size(),
                              2,
                              "one preparation report and one conditional event are configured");
        // The preparation measurement report: Event A4 with the preparation threshold.
        // RsrpRange2Dbm(range) = range - 157, so -100 dBm is range 57.
        const NrRrcSap::ReportConfigEutra& preparation = recorder.m_reportConfigs.at(0);
        NS_TEST_ASSERT_MSG_EQ(preparation.condTriggerConfig,
                              false,
                              "the preparation event triggers measurement reports");
        NS_TEST_ASSERT_MSG_EQ(preparation.eventId,
                              NrRrcSap::ReportConfigEutra::EVENT_A4,
                              "neighbours above a threshold are reported");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)preparation.threshold1.range,
                              57,
                              "the preparation threshold");
        NS_TEST_ASSERT_MSG_EQ(preparation.triggerQuantity,
                              NrRrcSap::ReportConfigEutra::RSRP,
                              "by RSRP");
        // The conditional event: reportType condTriggerConfig (TS 38.331 clause 6.3.2)
        const NrRrcSap::ReportConfigEutra& condEvent = recorder.m_reportConfigs.at(1);
        NS_TEST_ASSERT_MSG_EQ(condEvent.condTriggerConfig,
                              true,
                              "the execution condition is a condTriggerConfig");
        NS_TEST_ASSERT_MSG_EQ(condEvent.eventId,
                              NrRrcSap::ReportConfigEutra::EVENT_A3,
                              "condEventA3");
        NS_TEST_ASSERT_MSG_EQ((int)condEvent.a3Offset, 6, "a3-Offset of 3 dB in steps of 0.5 dB");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)condEvent.hysteresis,
                              3,
                              "hysteresis of 1.5 dB in steps of 0.5 dB");
        NS_TEST_ASSERT_MSG_EQ(condEvent.timeToTrigger,
                              160,
                              "150 ms rounded up to the next TimeToTrigger value");

        // A report with another measurement identity is not for this algorithm
        sap->ReportUeMeas(11, MakeReport(9, 50, {{22, 70}}));
        NS_TEST_ASSERT_MSG_EQ(recorder.m_choRequests.empty(), true, "foreign measId is ignored");

        // A report of the preparation event: the neighbour becomes a candidate
        sap->ReportUeMeas(11, MakeReport(HandoverTriggerRecorder::MEAS_ID, 50, {{22, 70}}));
        NS_TEST_ASSERT_MSG_EQ(recorder.m_choRequests.size(), 1, "one candidate is requested");
        NS_TEST_ASSERT_MSG_EQ(recorder.m_choRequests.at(0).rnti, 11, "for the reporting UE");
        NS_TEST_ASSERT_MSG_EQ(recorder.m_choRequests.at(0).candidateCellId,
                              22,
                              "the reported neighbour");
        NS_TEST_ASSERT_MSG_EQ(recorder.m_choRequests.at(0).condMeasIds.size(),
                              1,
                              "an execution condition of one event");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)recorder.m_choRequests.at(0).condMeasIds.at(0).at(0),
                              2,
                              "which is the measurement identity of the conditional event");
        NS_TEST_ASSERT_MSG_EQ(recorder.m_choRequests.at(0).attemptCondReconfig,
                              true,
                              "attemptCondReconfig is configured by default");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)recorder.m_choRequests.at(0).maxCandidates,
                              2,
                              "the configured number of candidates");
        NS_TEST_ASSERT_MSG_EQ(recorder.m_triggers.empty(),
                              true,
                              "the algorithm never commands a handover: the UE executes it");

        // Three reported neighbours, two candidates at most: the two strongest, strongest first
        recorder.m_choRequests.clear();
        sap->ReportUeMeas(
            12,
            MakeReport(HandoverTriggerRecorder::MEAS_ID, 50, {{31, 60}, {32, 80}, {0, 70}}));
        NS_TEST_ASSERT_MSG_EQ(recorder.m_choRequests.size(), 2, "MaxCandidates candidates");
        NS_TEST_ASSERT_MSG_EQ(recorder.m_choRequests.at(0).candidateCellId, 32, "the strongest");
        NS_TEST_ASSERT_MSG_EQ(recorder.m_choRequests.at(1).candidateCellId,
                              0,
                              "then the second strongest, a cell with identity 0");
        NS_TEST_ASSERT_MSG_EQ(recorder.m_triggers.empty(), true, "no handover command");

        // An execution condition of two events (A5 and A4), without attemptCondReconfig
        Ptr<NrConditionalHandoverAlgorithm> algo2 = CreateObject<NrConditionalHandoverAlgorithm>();
        algo2->SetAttribute("CondEvent", EnumValue(NrConditionalHandoverAlgorithm::COND_EVENT_A5));
        algo2->SetAttribute("SecondCondEvent",
                            EnumValue(NrConditionalHandoverAlgorithm::COND_EVENT_A4));
        algo2->SetAttribute("A5Threshold1", DoubleValue(-100.0));
        algo2->SetAttribute("A5Threshold2", DoubleValue(-95.0));
        algo2->SetAttribute("A4Threshold", DoubleValue(-80.0));
        algo2->SetAttribute("AttemptCondReconfig", BooleanValue(false));
        HandoverTriggerRecorder recorder2;
        algo2->SetNrHandoverManagementSapUser(&recorder2);
        algo2->Initialize();
        NS_TEST_ASSERT_MSG_EQ(recorder2.m_reportConfigs.size(),
                              3,
                              "one preparation report and two conditional events");
        const NrRrcSap::ReportConfigEutra& condA5 = recorder2.m_reportConfigs.at(1);
        NS_TEST_ASSERT_MSG_EQ(condA5.condTriggerConfig, true, "condTriggerConfig");
        NS_TEST_ASSERT_MSG_EQ(condA5.eventId, NrRrcSap::ReportConfigEutra::EVENT_A5, "condEventA5");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)condA5.threshold1.range, 57, "a5-Threshold1 of -100 dBm");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)condA5.threshold2.range, 62, "a5-Threshold2 of -95 dBm");
        const NrRrcSap::ReportConfigEutra& condA4 = recorder2.m_reportConfigs.at(2);
        NS_TEST_ASSERT_MSG_EQ(condA4.condTriggerConfig, true, "condTriggerConfig");
        NS_TEST_ASSERT_MSG_EQ(condA4.eventId, NrRrcSap::ReportConfigEutra::EVENT_A4, "condEventA4");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)condA4.threshold1.range, 77, "a4-Threshold of -80 dBm");
        NS_TEST_ASSERT_MSG_EQ(condA4.timeToTrigger, 0, "no time-to-trigger by default");
        algo2->GetNrHandoverManagementSapProvider()->ReportUeMeas(
            13,
            MakeReport(HandoverTriggerRecorder::MEAS_ID, 55, {{44, 65}}));
        NS_TEST_ASSERT_MSG_EQ(recorder2.m_choRequests.size(), 1, "one candidate is requested");
        NS_TEST_ASSERT_MSG_EQ(recorder2.m_choRequests.at(0).condMeasIds.size(),
                              2,
                              "an execution condition of two events");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)recorder2.m_choRequests.at(0).condMeasIds.at(0).at(0),
                              2,
                              "the measurement identity of condEventA5");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)recorder2.m_choRequests.at(0).condMeasIds.at(1).at(0),
                              3,
                              "the measurement identity of condEventA4");
        NS_TEST_ASSERT_MSG_EQ(recorder2.m_choRequests.at(0).attemptCondReconfig,
                              false,
                              "attemptCondReconfig is not configured");

        // The enumerated values of TimeToTrigger (TS 38.331 clause 6.3.2)
        NS_TEST_ASSERT_MSG_EQ(
            NrConditionalHandoverAlgorithm::QuantizeTimeToTrigger(MilliSeconds(0)),
            0,
            "0 ms is a value of TimeToTrigger");
        NS_TEST_ASSERT_MSG_EQ(
            NrConditionalHandoverAlgorithm::QuantizeTimeToTrigger(MilliSeconds(100)),
            100,
            "100 ms is a value of TimeToTrigger");
        NS_TEST_ASSERT_MSG_EQ(
            NrConditionalHandoverAlgorithm::QuantizeTimeToTrigger(MilliSeconds(120)),
            128,
            "120 ms is rounded up to 128 ms");
        NS_TEST_ASSERT_MSG_EQ(
            NrConditionalHandoverAlgorithm::QuantizeTimeToTrigger(MilliSeconds(5120)),
            5120,
            "5120 ms is the largest value");

        Simulator::Destroy();
    }
};

/**
 * @ingroup tests
 *
 * @brief The `nr-conditional-handover-algorithm` test suite (Rel-16 conditional handover of
 * 3GPP TS 38.300 clause 9.2.3.4 and TS 38.331 clause 5.3.5.13).
 */
class NrConditionalHandoverAlgorithmTestSuite : public TestSuite
{
  public:
    NrConditionalHandoverAlgorithmTestSuite()
        : TestSuite("nr-conditional-handover-algorithm", Type::UNIT)
    {
        AddTestCase(new NrConditionalHandoverAlgorithmTestCase(), Duration::QUICK);
    }
};

static NrConditionalHandoverAlgorithmTestSuite g_nrConditionalHandoverAlgorithmTestSuite;

} // namespace ns3
