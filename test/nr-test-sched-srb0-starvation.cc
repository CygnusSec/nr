// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only and NIST-Software

#include "ns3/boolean.h"
#include "ns3/nr-amc.h"
#include "ns3/nr-mac-sched-sap.h"
#include "ns3/nr-mac-scheduler-lcg.h"
#include "ns3/nr-mac-scheduler-ns3.h"
#include "ns3/nr-phy-mac-common.h"
#include "ns3/object-factory.h"
#include "ns3/simulator.h"
#include "ns3/test.h"
#include "ns3/uinteger.h"

#include <algorithm>
#include <map>

/**
 * @file nr-test-sched-srb0-starvation.cc
 * @ingroup test
 *
 * @brief Tests that DL allocations to UEs with pending SRB0 data can carry
 *        the whole SRB0 data.
 *
 * SRB0 uses RLC TM, which cannot segment: a TB that cannot hold the whole
 * SRB0 PDU (e.g., an RRC Connection Setup) carries nothing. When many UEs
 * have SRB0 data pending on a narrow BWP, an even split of the resources can
 * give every UE a TB that is above the minimum TBS for a DCI but too small
 * for its SRB0 PDU. The split then repeats every slot, and no UE is ever
 * served.
 *
 * The test drives the scheduler SAPs directly (no PHY). It picks the MCS and
 * the SRB0 PDU size so that an even split of the slot among the UEs gives each
 * UE a TBS between the minimum TBS for a DCI and the SRB0 requirement. The
 * RLC buffer status of the UEs that have not been served is reported again
 * every slot, as RLC TM keeps the PDU. All UEs must be served within one slot
 * per UE.
 */
namespace ns3
{

/**
 * @ingroup test
 * @brief Minimal CSCHED SAP user for the SRB0 starvation test.
 */
class TestCschedSapUserSrb0 : public NrMacCschedSapUser
{
  public:
    void CschedCellConfigCnf(const struct CschedCellConfigCnfParameters&) override
    {
    }

    void CschedUeConfigCnf(const struct CschedUeConfigCnfParameters&) override
    {
    }

    void CschedLcConfigCnf(const struct CschedLcConfigCnfParameters&) override
    {
    }

    void CschedLcReleaseCnf(const struct CschedLcReleaseCnfParameters&) override
    {
    }

    void CschedUeReleaseCnf(const struct CschedUeReleaseCnfParameters&) override
    {
    }

    void CschedUeConfigUpdateInd(const struct CschedUeConfigUpdateIndParameters&) override
    {
    }

    void CschedCellConfigUpdateInd(const struct CschedCellConfigUpdateIndParameters&) override
    {
    }
};

/**
 * @ingroup test
 * @brief SCHED SAP user forwarding the scheduling decisions to a callback.
 */
class TestSchedSapUserSrb0 : public NrMacSchedSapUser
{
  public:
    /**
     * @brief Constructor
     * @param schedConfigIndCallback Callback invoked for each scheduling decision.
     */
    TestSchedSapUserSrb0(
        std::function<void(const struct SchedConfigIndParameters&)> schedConfigIndCallback)
        : NrMacSchedSapUser(),
          m_schedConfigIndCallback(std::move(schedConfigIndCallback))
    {
    }

    void SchedConfigInd(const struct SchedConfigIndParameters& params) override
    {
        m_schedConfigIndCallback(params);
    }

    // For the rest, hard-coded values; there is no need for real ones here.
    Ptr<const SpectrumModel> GetSpectrumModel() const override
    {
        return nullptr;
    }

    uint32_t GetNumRbPerRbg() const override
    {
        return 1;
    }

    uint8_t GetNumHarqProcess() const override
    {
        return 20;
    }

    uint16_t GetBwpId() const override
    {
        return 0;
    }

    uint16_t GetCellId() const override
    {
        return 0;
    }

    uint32_t GetSymbolsPerSlot() const override
    {
        return 14;
    }

    Time GetSlotPeriod() const override
    {
        return MilliSeconds(1);
    }

    void BuildRarList(SlotAllocInfo&) override
    {
    }

  private:
    std::function<void(const struct SchedConfigIndParameters&)>
        m_schedConfigIndCallback; //!< Decision callback
};

/**
 * @ingroup test
 * @brief Many UEs with pending SRB0 data on a narrow DL BWP must all be served.
 */
class NrSchedSrb0StarvationTestCase : public TestCase
{
  public:
    /**
     * @brief Constructor
     * @param schedType TypeId name of the scheduler under test
     */
    NrSchedSrb0StarvationTestCase(const std::string& schedType)
        : TestCase("SRB0 data of many UEs on a narrow BWP is served, scheduler=" + schedType),
          m_schedType(schedType)
    {
    }

  private:
    void DoRun() override;

    /**
     * @brief Check the DL DCIs of a scheduling decision and record the served UEs
     * @param params The scheduling decision
     */
    void OnSchedConfigInd(const NrMacSchedSapUser::SchedConfigIndParameters& params);

    /// Number of UEs; with one RB per RBG, also the number of RBGs, so that
    /// both TDMA and OFDMA give each UE about one symbol-wide share of the slot
    static constexpr uint16_t NUM_UES = 13;

    std::string m_schedType;           //!< TypeId name of the scheduler under test
    uint32_t m_srb0Bytes{0};           //!< Size of the SRB0 PDU of each UE
    std::map<uint16_t, bool> m_served; //!< Whether each UE got its SRB0 PDU through
};

void
NrSchedSrb0StarvationTestCase::OnSchedConfigInd(
    const NrMacSchedSapUser::SchedConfigIndParameters& params)
{
    for (const auto& alloc : params.m_slotAllocInfo.m_varTtiAllocInfo)
    {
        const auto& dci = alloc.m_dci;
        if (dci->m_format != DciInfoElementTdma::DL || dci->m_type != DciInfoElementTdma::DATA ||
            dci->m_rnti == 0)
        {
            continue;
        }
        // RLC TM sends the whole PDU or nothing
        if (dci->m_tbSize >= m_srb0Bytes + MAC_SUBHEADER_SIZE)
        {
            m_served[dci->m_rnti] = true;
        }
    }
}

void
NrSchedSrb0StarvationTestCase::DoRun()
{
    // Pick the lowest MCS for which a share of NUM_UES RB-symbols is a valid
    // DCI (at least 10 bytes), and an SRB0 PDU one byte too large for it
    auto amc = CreateObject<NrAmc>();
    uint8_t mcs = 0;
    while (amc->CalculateTbSize(mcs, 1, NUM_UES) < 10)
    {
        mcs++;
        NS_TEST_ASSERT_MSG_LT_OR_EQ(static_cast<uint32_t>(mcs),
                                    amc->GetMaxMcs(),
                                    "No MCS gives a valid DCI");
    }
    const uint32_t shareTbs = amc->CalculateTbSize(mcs, 1, NUM_UES);
    m_srb0Bytes = shareTbs + 1 - MAC_SUBHEADER_SIZE;
    // Two shares (minus the symbol that may be lost to UL control) must fit it
    NS_TEST_ASSERT_MSG_GT_OR_EQ(amc->CalculateTbSize(mcs, 1, 2 * (NUM_UES - 1)),
                                m_srb0Bytes + MAC_SUBHEADER_SIZE,
                                "Two shares of the slot should fit the SRB0 PDU");

    auto* cschedSapUser = new TestCschedSapUserSrb0();
    auto* schedSapUser =
        new TestSchedSapUserSrb0([this](const auto& params) { OnSchedConfigInd(params); });

    ObjectFactory factory;
    factory.SetTypeId(m_schedType);
    factory.Set("FixedMcsDl", BooleanValue(true));
    factory.Set("StartingMcsDl", UintegerValue(mcs));
    auto sched = factory.Create<NrMacSchedulerNs3>();
    sched->SetMacCschedSapUser(cschedSapUser);
    sched->SetMacSchedSapUser(schedSapUser);

    NrMacCschedSapProvider::CschedCellConfigReqParameters cellConfig{};
    cellConfig.m_dlBandwidth = NUM_UES; // RBGs
    cellConfig.m_ulBandwidth = NUM_UES;
    sched->DoCschedCellConfigReq(cellConfig);
    sched->InstallDlAmc(amc);
    sched->InstallUlAmc(CreateObject<NrAmc>());
    sched->SetDlCtrlSyms(1);
    sched->SetUlCtrlSyms(1);

    for (uint16_t rnti = 1; rnti <= NUM_UES; rnti++)
    {
        NrMacCschedSapProvider::CschedUeConfigReqParameters ueConfig;
        ueConfig.m_rnti = rnti;
        ueConfig.m_beamId = BeamId(0, 120.0);
        sched->DoCschedUeConfigReq(ueConfig);

        NrMacCschedSapProvider::CschedLcConfigReqParameters lcParams;
        lcParams.m_rnti = rnti;
        lcParams.m_reconfigureFlag = false;
        nr::LogicalChannelConfigListElement_s lc;
        lc.m_direction = nr::LogicalChannelConfigListElement_s::Direction_e::DIR_BOTH;
        lc.m_qosBearerType = nr::LogicalChannelConfigListElement_s::QosBearerType_e::QBT_NON_GBR;
        lc.m_fiveQi = 9;
        for (uint8_t i = 0; i < 4; i++)
        {
            lc.m_logicalChannelGroup = i;
            lc.m_logicalChannelIdentity = i;
            lcParams.m_logicalChannelConfigList.emplace_back(lc);
        }
        sched->DoCschedLcConfigReq(lcParams);
        m_served[rnti] = false;
    }

    SfnSf sfn(0, 0, 0, 0);
    for (uint16_t slot = 0; slot < NUM_UES; slot++)
    {
        for (const auto& [rnti, served] : m_served)
        {
            if (!served)
            {
                NrMacSchedSapProvider::SchedDlRlcBufferReqParameters rlcParams{};
                rlcParams.m_rnti = rnti;
                rlcParams.m_logicalChannelIdentity = 0;
                rlcParams.m_rlcTransmissionQueueSize = m_srb0Bytes;
                sched->DoSchedDlRlcBufferReq(rlcParams);
            }
        }

        NrMacSchedSapProvider::SchedDlTriggerReqParameters dlTrigger;
        dlTrigger.m_snfSf = sfn;
        dlTrigger.m_slotType = LteNrTddSlotType::DL;
        sched->DoSchedDlTriggerReq(dlTrigger);
        sfn.Add(1);

        if (std::ranges::all_of(m_served, [](const auto& entry) { return entry.second; }))
        {
            break;
        }
    }

    for (const auto& [rnti, served] : m_served)
    {
        NS_TEST_EXPECT_MSG_EQ(served, true, "The SRB0 PDU of RNTI " << rnti << " was not sent");
    }

    delete schedSapUser;
    delete cschedSapUser;
    Simulator::Destroy();
}

/**
 * @ingroup test
 * @brief Test suite for the DL scheduling of SRB0 data of many UEs
 */
class NrTestSchedSrb0StarvationSuite : public TestSuite
{
  public:
    NrTestSchedSrb0StarvationSuite()
        : TestSuite("nr-test-sched-srb0-starvation", Type::UNIT)
    {
        for (const auto& schedType : {"ns3::NrMacSchedulerTdmaRR", "ns3::NrMacSchedulerOfdmaRR"})
        {
            AddTestCase(new NrSchedSrb0StarvationTestCase(schedType), Duration::QUICK);
        }
    }
};

/// Test suite instance
static NrTestSchedSrb0StarvationSuite nrTestSchedSrb0StarvationSuite;

} // namespace ns3
