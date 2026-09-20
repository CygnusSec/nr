// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "ns3/log.h"
#include "ns3/nr-mac-scheduler-lc-qos.h"
#include "ns3/nr-mac-scheduler-lcg.h"
#include "ns3/nr-qos-flow.h"
#include "ns3/test.h"

/**
 * @file nr-lc-qos-grant-cap-test.cc
 * @ingroup tests
 * @brief Unit test for the byte distribution of NrMacSchedulerLcQos.
 *
 * The bytes assigned to a logical channel beyond the size of its RLC queue
 * cannot be used by RLC and become padding. This test checks that no LC is
 * given more than it can use, and that the bytes an LC cannot use are offered
 * to the LCs that still have data to send, in each of the three branches of
 * the algorithm: the GBR-only split, the guaranteed bit rate assignment, and
 * the distribution of the remaining bytes.
 */
namespace ns3
{

/**
 * @ingroup tests
 * @brief Test that NrMacSchedulerLcQos does not assign unusable bytes
 */
class NrLcQosGrantCapTestCase : public TestCase
{
  public:
    /// Description of one logical channel of the test
    struct LcConf
    {
        uint8_t lcId;             ///< LC identifier
        uint8_t lcgId;            ///< LCG identifier
        NrQosFlow::FiveQi fiveQi; ///< 5QI, which sets the resource type
        uint64_t gbrBps;          ///< Guaranteed DL bit rate, UINT64_MAX when not GBR
        uint32_t queueBytes;      ///< RLC transmission queue size, in bytes
    };

    /**
     * @brief Constructor
     * @param name Name of the test
     * @param lcs Logical channels of the UE
     * @param tbs Transport block size to distribute
     */
    NrLcQosGrantCapTestCase(const std::string& name, const std::vector<LcConf>& lcs, uint32_t tbs)
        : TestCase(name),
          m_lcs(lcs),
          m_tbs(tbs)
    {
    }

  private:
    void DoRun() override;

    std::vector<LcConf> m_lcs; ///< Logical channels of the UE
    uint32_t m_tbs;            ///< Transport block size to distribute
};

void
NrLcQosGrantCapTestCase::DoRun()
{
    const Time slotPeriod = MilliSeconds(1);

    std::unordered_map<uint8_t, std::unique_ptr<NrMacSchedulerLCG>> ueLCG;
    for (const auto& lc : m_lcs)
    {
        if (ueLCG.find(lc.lcgId) == ueLCG.end())
        {
            ueLCG.emplace(lc.lcgId, std::make_unique<NrMacSchedulerLCG>(lc.lcgId));
        }

        nr::LogicalChannelConfigListElement_s conf;
        conf.m_logicalChannelIdentity = lc.lcId;
        conf.m_logicalChannelGroup = lc.lcgId;
        conf.m_direction = nr::LogicalChannelConfigListElement_s::DIR_DL;
        conf.m_fiveQi = lc.fiveQi;
        conf.m_eRabGuaranteedBitrateDl = lc.gbrBps;
        ueLCG.at(lc.lcgId)->Insert(std::make_unique<NrMacSchedulerLC>(conf));

        // The struct has no default member initializers, so zero it first:
        // a stale retransmission queue or STATUS PDU size would change the
        // size of the LC as seen by the scheduler.
        NrMacSchedSapProvider::SchedDlRlcBufferReqParameters params{};
        params.m_rnti = 1;
        params.m_logicalChannelIdentity = lc.lcId;
        params.m_rlcTransmissionQueueSize = lc.queueBytes;
        params.m_rlcTransmissionQueueHolDelay = 0;
        params.m_rlcRetransmissionQueueSize = 0;
        params.m_rlcRetransmissionHolDelay = 0;
        params.m_rlcStatusPduSize = 0;
        ueLCG.at(lc.lcgId)->UpdateInfo(params);
    }

    // What each LC can use of this transport block, overheads included
    std::map<uint8_t, uint32_t> need;
    uint32_t totalNeed = 0;
    for (const auto& lc : m_lcs)
    {
        need[lc.lcId] = ueLCG.at(lc.lcgId)->GetTotalSizeOfLCPlusOverheads(lc.lcId, true);
        totalNeed += need.at(lc.lcId);
    }

    Ptr<NrMacSchedulerLcQos> lcQos = CreateObject<NrMacSchedulerLcQos>();
    auto assignations = lcQos->AssignBytesToDlLC(ueLCG, m_tbs, slotPeriod);

    std::map<uint8_t, uint32_t> assigned;
    uint32_t totalAssigned = 0;
    for (const auto& a : assignations)
    {
        assigned[a.m_lcId] += a.m_bytes;
        totalAssigned += a.m_bytes;
    }

    NS_TEST_ASSERT_MSG_LT_OR_EQ(totalAssigned,
                                m_tbs,
                                "The assigned bytes exceed the transport block size");

    for (const auto& lc : m_lcs)
    {
        NS_TEST_ASSERT_MSG_LT_OR_EQ(assigned[lc.lcId],
                                    need.at(lc.lcId),
                                    "LCID " << +lc.lcId << " was assigned more bytes than it can "
                                            << "use, the surplus would be padding");
    }

    // The transport block must be filled while any LC still has data to send,
    // save for a remainder too small to carry a sub-PDU.
    const uint32_t expected = std::min(m_tbs, totalNeed);
    NS_TEST_ASSERT_MSG_GT_OR_EQ(totalAssigned + 10,
                                expected,
                                "The transport block was left unused while logical channels "
                                "still had data to send");
}

/**
 * @ingroup tests
 * @brief Test suite for the byte distribution of NrMacSchedulerLcQos
 */
class NrLcQosGrantCapTestSuite : public TestSuite
{
  public:
    NrLcQosGrantCapTestSuite()
        : TestSuite("nr-lc-qos-grant-cap", Type::UNIT)
    {
        const uint32_t tbs = 6455;

        // One GBR LC with little to send next to a backlogged Non-GBR LC. The
        // GBR LC used to receive its guaranteed bit rate share plus half of
        // the remaining bytes, which it could not use.
        AddTestCase(new NrLcQosGrantCapTestCase(
                        "One GBR LC and one backlogged Non-GBR LC",
                        {{5, 1, NrQosFlow::DGBR_INTER_SERV_87, 2000000, 208},
                         {6, 2, NrQosFlow::NGBR_VIDEO_TCP_DEFAULT, UINT64_MAX, 100000}},
                        tbs),
                    Duration::QUICK);

        // Two GBR LCs, so the whole transport block is reserved for them, with
        // little queued. The bytes they cannot use must reach the Non-GBR LC.
        AddTestCase(new NrLcQosGrantCapTestCase(
                        "Two GBR LCs with small queues and one backlogged Non-GBR LC",
                        {{5, 1, NrQosFlow::DGBR_INTER_SERV_87, 2000000, 208},
                         {6, 1, NrQosFlow::DGBR_INTER_SERV_88, 1000000, 208},
                         {7, 2, NrQosFlow::NGBR_VIDEO_TCP_DEFAULT, UINT64_MAX, 100000}},
                        tbs),
                    Duration::QUICK);

        // No GBR LC at all: a lightly loaded Non-GBR LC next to a backlogged
        // one. The even split used to leave the share of the light LC unused.
        AddTestCase(new NrLcQosGrantCapTestCase(
                        "One light and one backlogged Non-GBR LC",
                        {{5, 2, NrQosFlow::NGBR_VIDEO_TCP_DEFAULT, UINT64_MAX, 300},
                         {6, 2, NrQosFlow::NGBR_VIDEO_TCP_PREMIUM, UINT64_MAX, 100000}},
                        tbs),
                    Duration::QUICK);

        // Every LC fits in the transport block: nothing is left over and no LC
        // may be given more than it has queued.
        AddTestCase(new NrLcQosGrantCapTestCase(
                        "All logical channels fit in the transport block",
                        {{5, 1, NrQosFlow::DGBR_INTER_SERV_87, 2000000, 208},
                         {6, 2, NrQosFlow::NGBR_VIDEO_TCP_DEFAULT, UINT64_MAX, 500}},
                        tbs),
                    Duration::QUICK);
    }
};

static NrLcQosGrantCapTestSuite g_nrLcQosGrantCapTestSuite; //!< nr-lc-qos-grant-cap test suite

} // namespace ns3
