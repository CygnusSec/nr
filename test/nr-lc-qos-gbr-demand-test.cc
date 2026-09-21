// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "ns3/log.h"
#include "ns3/nr-mac-scheduler-lc-qos.h"
#include "ns3/nr-mac-scheduler-lcg.h"
#include "ns3/nr-qos-flow.h"
#include "ns3/test.h"

/**
 * @file nr-lc-qos-gbr-demand-test.cc
 * @ingroup tests
 * @brief Unit test for the GBR-only branch of NrMacSchedulerLcQos.
 *
 * NrMacSchedulerLcQos gives the whole transport block to the GBR LCs when
 * their guaranteed bit rates cannot be served within the slot. The demand and
 * the TBS must be compared in the same unit: bytes of one slot. This test
 * covers both outcomes of that comparison with two GBR LCs and one Non-GBR LC:
 *
 * - guaranteed bit rates that fit in the slot: the Non-GBR LC must be served;
 * - guaranteed bit rates that do not fit: the GBR LCs take the whole TBS.
 */
namespace ns3
{

/**
 * @ingroup tests
 * @brief Test the GBR demand comparison of NrMacSchedulerLcQos
 */
class NrLcQosGbrDemandTestCase : public TestCase
{
  public:
    /**
     * @brief Constructor
     * @param name Name of the test
     * @param gbrBpsLc5 Guaranteed DL bit rate of the first GBR LC, in bit/s
     * @param gbrBpsLc6 Guaranteed DL bit rate of the second GBR LC, in bit/s
     * @param gbrQueueBytes RLC queue size of each GBR LC, in bytes
     * @param expectNonGbrServed Whether the Non-GBR LC is expected to get bytes
     */
    NrLcQosGbrDemandTestCase(const std::string& name,
                             uint64_t gbrBpsLc5,
                             uint64_t gbrBpsLc6,
                             uint32_t gbrQueueBytes,
                             bool expectNonGbrServed)
        : TestCase(name),
          m_gbrBpsLc5(gbrBpsLc5),
          m_gbrBpsLc6(gbrBpsLc6),
          m_gbrQueueBytes(gbrQueueBytes),
          m_expectNonGbrServed(expectNonGbrServed)
    {
    }

  private:
    void DoRun() override;

    /**
     * @brief Create one LC and place it in the given LCG
     * @param lcg LCG that takes the LC
     * @param lcId LC identifier
     * @param lcgId LCG identifier
     * @param fiveQi 5QI of the LC, which sets its resource type
     * @param gbrBps Guaranteed DL bit rate in bit/s, UINT64_MAX when not GBR
     * @param queueBytes RLC transmission queue size, in bytes
     */
    static void AddLc(const std::unique_ptr<NrMacSchedulerLCG>& lcg,
                      uint8_t lcId,
                      uint8_t lcgId,
                      NrQosFlow::FiveQi fiveQi,
                      uint64_t gbrBps,
                      uint32_t queueBytes);

    uint64_t m_gbrBpsLc5;      ///< Guaranteed DL bit rate of LCID 5
    uint64_t m_gbrBpsLc6;      ///< Guaranteed DL bit rate of LCID 6
    uint32_t m_gbrQueueBytes;  ///< RLC queue size of each GBR LC
    bool m_expectNonGbrServed; ///< Expected outcome for the Non-GBR LC
};

void
NrLcQosGbrDemandTestCase::AddLc(const std::unique_ptr<NrMacSchedulerLCG>& lcg,
                                uint8_t lcId,
                                uint8_t lcgId,
                                NrQosFlow::FiveQi fiveQi,
                                uint64_t gbrBps,
                                uint32_t queueBytes)
{
    nr::LogicalChannelConfigListElement_s conf;
    conf.m_logicalChannelIdentity = lcId;
    conf.m_logicalChannelGroup = lcgId;
    conf.m_direction = nr::LogicalChannelConfigListElement_s::DIR_DL;
    conf.m_fiveQi = fiveQi;
    conf.m_eRabGuaranteedBitrateDl = gbrBps;
    lcg->Insert(std::make_unique<NrMacSchedulerLC>(conf));

    // The struct has no default member initializers, so zero it first: a
    // stale retransmission queue or STATUS PDU size would change the size of
    // the LC as seen by the scheduler.
    NrMacSchedSapProvider::SchedDlRlcBufferReqParameters params{};
    params.m_rnti = 1;
    params.m_logicalChannelIdentity = lcId;
    params.m_rlcTransmissionQueueSize = queueBytes;
    params.m_rlcTransmissionQueueHolDelay = 0;
    params.m_rlcRetransmissionQueueSize = 0;
    params.m_rlcRetransmissionHolDelay = 0;
    params.m_rlcStatusPduSize = 0;
    lcg->UpdateInfo(params);
}

void
NrLcQosGbrDemandTestCase::DoRun()
{
    // One slot of numerology 0, so the per-slot share of a 2 Mbps GBR LC is
    // 250 bytes, while its bit rate expressed in bytes per second is 250000.
    const Time slotPeriod = MilliSeconds(1);
    const uint32_t tbs = 6455;
    const uint32_t gbrQueue = m_gbrQueueBytes;
    const uint32_t nonGbrQueue = 100000; // the Non-GBR LC is backlogged

    std::unordered_map<uint8_t, std::unique_ptr<NrMacSchedulerLCG>> ueLCG;
    ueLCG.emplace(1, std::make_unique<NrMacSchedulerLCG>(1));
    ueLCG.emplace(2, std::make_unique<NrMacSchedulerLCG>(2));

    // LCG 1 carries the two DC-GBR LCs, LCG 2 the Non-GBR one
    AddLc(ueLCG.at(1), 5, 1, NrQosFlow::DGBR_INTER_SERV_87, m_gbrBpsLc5, gbrQueue);
    AddLc(ueLCG.at(1), 6, 1, NrQosFlow::DGBR_INTER_SERV_88, m_gbrBpsLc6, gbrQueue);
    AddLc(ueLCG.at(2), 7, 2, NrQosFlow::NGBR_VIDEO_TCP_DEFAULT, UINT64_MAX, nonGbrQueue);

    Ptr<NrMacSchedulerLcQos> lcQos = CreateObject<NrMacSchedulerLcQos>();
    auto assignations = lcQos->AssignBytesToDlLC(ueLCG, tbs, slotPeriod);

    uint32_t assignedToGbr = 0;
    uint32_t assignedToNonGbr = 0;
    for (const auto& a : assignations)
    {
        if (a.m_lcId == 7)
        {
            assignedToNonGbr += a.m_bytes;
        }
        else
        {
            assignedToGbr += a.m_bytes;
        }
    }

    NS_TEST_ASSERT_MSG_LT_OR_EQ(assignedToGbr + assignedToNonGbr,
                                tbs,
                                "The assigned bytes exceed the transport block size");

    if (m_expectNonGbrServed)
    {
        NS_TEST_ASSERT_MSG_GT(assignedToNonGbr,
                              0,
                              "The Non-GBR LC got no bytes although the guaranteed bit rates "
                              "of the GBR LCs fit within the slot");
    }
    else
    {
        NS_TEST_ASSERT_MSG_EQ(assignedToNonGbr,
                              0,
                              "The Non-GBR LC got bytes although the guaranteed bit rates of "
                              "the GBR LCs exceed the transport block size");
        NS_TEST_ASSERT_MSG_GT(assignedToGbr, 0, "The GBR LCs got no bytes");
    }
}

/**
 * @ingroup tests
 * @brief Test suite for the GBR demand comparison of NrMacSchedulerLcQos
 */
class NrLcQosGbrDemandTestSuite : public TestSuite
{
  public:
    NrLcQosGbrDemandTestSuite()
        : TestSuite("nr-lc-qos-gbr-demand", Type::UNIT)
    {
        // 2 Mbps and 1 Mbps need 250 + 125 bytes of the 6455-byte TBS, so the
        // Non-GBR LC must be served. Before the per-slot comparison was
        // introduced, the two bit rates were summed as 375000 bytes per second
        // and the Non-GBR LC was starved in every slot.
        AddTestCase(new NrLcQosGbrDemandTestCase("GBR bit rates that fit in the slot",
                                                 2000000,
                                                 1000000,
                                                 208,
                                                 true),
                    Duration::QUICK);
        // 40 Mbps and 20 Mbps need 5000 + 2500 bytes, more than the TBS, so the
        // GBR LCs are entitled to the whole transport block. Their queues are
        // deep enough to use it, so the whole block goes to them.
        AddTestCase(new NrLcQosGbrDemandTestCase("GBR bit rates larger than the TBS",
                                                 40000000,
                                                 20000000,
                                                 100000,
                                                 false),
                    Duration::QUICK);
    }
};

static NrLcQosGbrDemandTestSuite g_nrLcQosGbrDemandTestSuite; //!< nr-lc-qos-gbr-demand test suite

} // namespace ns3
