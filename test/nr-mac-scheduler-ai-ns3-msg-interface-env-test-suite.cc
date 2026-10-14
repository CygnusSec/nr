// Copyright (c) 2026 University of Peradeniya (UoP)
// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "ns3/nr-mac-scheduler-ai-ns3-msg-interface-env.h"
#include "ns3/nr-mac-scheduler-lcg.h"
#include "ns3/nr-phy-mac-common.h"
#include "ns3/nr-qos-flow.h"
#include "ns3/nstime.h"
#include "ns3/test.h"

#include <memory>
#include <string>
#include <vector>

using namespace ns3;

namespace
{

/**
 * @brief An LC built from a 5QI, as the scheduler builds it, with a given HOL delay.
 * @param lcId the LC identifier
 * @param fiveQi the 5QI, which sets the resource type, priority level and PDB
 * @param holDelayMs the head-of-line delay in ms
 * @return the LC
 */
std::unique_ptr<NrMacSchedulerLC>
MakeLc(uint8_t lcId, NrQosFlow::FiveQi fiveQi, uint16_t holDelayMs)
{
    nr::LogicalChannelConfigListElement_s conf;
    conf.m_logicalChannelIdentity = lcId;
    conf.m_fiveQi = fiveQi;
    auto lc = std::make_unique<NrMacSchedulerLC>(conf);
    lc->m_rlcTransmissionQueueHolDelay = holDelayMs;
    return lc;
}

/**
 * @brief The LC identifiers of OrderLcsMostUrgentFirst() for the given LCs, comma-separated.
 * @param lcs the LCs, in input order
 * @return the identifiers of the ordered LCs, e.g. "4,2,1,3"
 */
std::string
OrderedIds(const std::vector<const NrMacSchedulerLC*>& lcs)
{
    std::string ids;
    for (const auto* lc : NrMacSchedulerAiNs3MsgInterfaceEnv::OrderLcsMostUrgentFirst(lcs))
    {
        ids += (ids.empty() ? "" : ",") + std::to_string(lc->m_id);
    }
    return ids;
}

} // namespace

/**
 * @ingroup tests
 * @brief GBR and DC-GBR LCs come before non-GBR LCs, whatever their priority level.
 */
class NrSchedLcOrderResourceTypeTestCase : public TestCase
{
  public:
    NrSchedLcOrderResourceTypeTestCase()
        : TestCase("GBR and DC-GBR LCs are ordered before non-GBR LCs")
    {
    }

  private:
    void DoRun() override
    {
        // Priority levels: 5 and 10 (non-GBR), 24 (DC-GBR), 20 (GBR). The non-GBR
        // LCs have the lowest priority values, yet still come after both GBR LCs.
        auto nonGbr5 = MakeLc(1, NrQosFlow::NGBR_MC_DELAY_SIGNAL, 0);
        auto dcGbr24 = MakeLc(2, NrQosFlow::DGBR_ITS, 0);
        auto nonGbr10 = MakeLc(3, NrQosFlow::NGBR_IMS, 0);
        auto gbr20 = MakeLc(4, NrQosFlow::GBR_CONV_VOICE, 0);
        NS_TEST_ASSERT_MSG_EQ(
            OrderedIds({nonGbr5.get(), dcGbr24.get(), nonGbr10.get(), gbr20.get()}),
            "4,2,1,3",
            "GBR/DC-GBR first, then non-GBR, each by ascending priority level");
    }
};

/**
 * @ingroup tests
 * @brief Within a resource-type group, LCs are ordered by ascending priority level.
 */
class NrSchedLcOrderPriorityTestCase : public TestCase
{
  public:
    NrSchedLcOrderPriorityTestCase()
        : TestCase("LCs of the same group are ordered by ascending priority level")
    {
    }

  private:
    void DoRun() override
    {
        // Priority levels 90, 10 and 68: the lowest value is the highest priority.
        // The HOL delays favour the opposite order, so they must not decide it.
        auto prio90 = MakeLc(1, NrQosFlow::NGBR_VIDEO_TCP_DEFAULT, 250);
        auto prio10 = MakeLc(2, NrQosFlow::NGBR_IMS, 0);
        auto prio68 = MakeLc(3, NrQosFlow::NGBR_LOW_LAT_EMBB, 9);
        NS_TEST_ASSERT_MSG_EQ(OrderedIds({prio90.get(), prio10.get(), prio68.get()}),
                              "2,3,1",
                              "ascending priority level, regardless of the HOL delay");
    }
};

/**
 * @ingroup tests
 * @brief LCs of equal priority level are ordered by descending HOL delay over PDB.
 */
class NrSchedLcOrderDeadlineTestCase : public TestCase
{
  public:
    NrSchedLcOrderDeadlineTestCase()
        : TestCase("LCs of equal priority level are ordered by HOL delay over PDB")
    {
    }

  private:
    void DoRun() override
    {
        // Same 5QI (same PDB): the largest HOL delay is the most urgent.
        auto hol2 = MakeLc(1, NrQosFlow::NGBR_LOW_LAT_EMBB, 2);
        auto hol9 = MakeLc(2, NrQosFlow::NGBR_LOW_LAT_EMBB, 9);
        auto hol5 = MakeLc(3, NrQosFlow::NGBR_LOW_LAT_EMBB, 5);
        NS_TEST_ASSERT_MSG_EQ(OrderedIds({hol2.get(), hol9.get(), hol5.get()}),
                              "2,3,1",
                              "equal priority level: descending HOL delay");

        // Equal priority level, different PDB: the ratio decides, not the raw HOL
        // delay. LC 1 is at 5 / 10 = 0.5 of its budget, LC 2 at 20 / 100 = 0.2.
        auto shortBudget = MakeLc(1, NrQosFlow::NGBR_IMS, 5);
        shortBudget->m_delayBudget = MilliSeconds(10);
        auto longBudget = MakeLc(2, NrQosFlow::NGBR_IMS, 20);
        NS_TEST_ASSERT_MSG_EQ(OrderedIds({longBudget.get(), shortBudget.get()}),
                              "1,2",
                              "equal priority level: HOL delay over PDB, not the raw HOL delay");
    }
};

/**
 * @ingroup tests
 * @brief LCs that tie on resource type, priority level and HOL delay over PDB keep their order.
 */
class NrSchedLcOrderStableTestCase : public TestCase
{
  public:
    NrSchedLcOrderStableTestCase()
        : TestCase("LCs that tie on every key keep their input order")
    {
    }

  private:
    void DoRun() override
    {
        auto first = MakeLc(1, NrQosFlow::NGBR_IMS, 3);
        auto second = MakeLc(2, NrQosFlow::NGBR_IMS, 3);
        NS_TEST_ASSERT_MSG_EQ(OrderedIds({first.get(), second.get()}),
                              "1,2",
                              "tied LCs keep their input order");
        NS_TEST_ASSERT_MSG_EQ(OrderedIds({second.get(), first.get()}),
                              "2,1",
                              "tied LCs keep their input order");
        NS_TEST_ASSERT_MSG_EQ(OrderedIds({}), "", "no LCs, nothing to order");
    }
};

/**
 * @ingroup tests
 * @brief Test suite for the LC ordering of the ns3-ai message-interface environment.
 */
class NrSchedMsgInterfaceEnvTestSuite : public TestSuite
{
  public:
    NrSchedMsgInterfaceEnvTestSuite()
        : TestSuite("nr-mac-scheduler-ai-msg-interface-env", Type::UNIT)
    {
        AddTestCase(new NrSchedLcOrderResourceTypeTestCase(), TestCase::Duration::QUICK);
        AddTestCase(new NrSchedLcOrderPriorityTestCase(), TestCase::Duration::QUICK);
        AddTestCase(new NrSchedLcOrderDeadlineTestCase(), TestCase::Duration::QUICK);
        AddTestCase(new NrSchedLcOrderStableTestCase(), TestCase::Duration::QUICK);
    }
};

/// Static instance of the test suite.
static NrSchedMsgInterfaceEnvTestSuite g_nrSchedMsgInterfaceEnvTestSuite;
