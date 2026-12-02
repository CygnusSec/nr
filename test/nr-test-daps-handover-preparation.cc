// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-daps-handover-preparation.cc
 *
 * @brief Test suite `nr-daps-handover-preparation`: the negotiation of a DAPS handover between
 * the source and the target gNB, and its signalling to the UE, in a live two-cell simulation
 * with the ideal and with the real RRC protocol.
 *
 * A UE with one data radio bearer on RLC UM is handed over from one gNB to another. The
 * source requests DAPS for the DRB (DAPS Request Information of the HANDOVER REQUEST, TS 38.423
 * clause 9.2.1.33), the target accepts it or not (DAPS Response Information, clause 9.2.1.34)
 * and signals daps-Config for the accepted DRB in the handover command (TS 38.331 clause
 * 6.3.2). Three cases are run: both gNBs support DAPS; the target does not; the source
 * excludes the DRB from DAPS. In every case the handover itself must complete.
 *
 * Reference documents: 3GPP TS 38.300 clause 9.2.3.2.1 (steps 3 to 6), TS 38.423 clauses
 * 8.2.1.2, 9.2.1.33 and 9.2.1.34, TS 38.331 clause 6.3.2.
 */

#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/isotropic-antenna-model.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/nr-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/rng-seed-manager.h"

#include <set>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("NrDapsHandoverPreparationTest");

/**
 * @ingroup nr-test
 *
 * @brief Negotiation of a DAPS handover over Xn and its signalling to the UE.
 */
class NrDapsHandoverPreparationTestCase : public TestCase
{
  public:
    /// The scenario of the test case
    enum Scenario
    {
        ACCEPTED,     ///< both gNBs support DAPS
        NOT_ACCEPTED, ///< the target gNB does not support DAPS
        EXCLUDED      ///< the source gNB requests no DAPS for the DRB
    };

    /**
     * Constructor.
     *
     * @param scenario the scenario
     * @param useIdealRrc whether to use the ideal RRC protocol
     */
    NrDapsHandoverPreparationTestCase(Scenario scenario, bool useIdealRrc);

  private:
    void DoRun() override;

    /**
     * @brief Sink of NrGnbRrc/HandoverEndOk
     * @param imsi the IMSI
     * @param cellId the target cell
     * @param rnti the RNTI in the target cell
     */
    void HandoverEndOk(uint64_t imsi, uint16_t cellId, uint16_t rnti);

    Scenario m_scenario; ///< the scenario
    bool m_useIdealRrc;  ///< whether to use the ideal RRC protocol

    Ptr<NrGnbRrc> m_targetRrc;          ///< the RRC of the target gNB
    Ptr<NrUeRrc> m_ueRrc;               ///< the UE RRC
    uint32_t m_handoverEndOk{0};        ///< handovers completed at the target
    std::set<uint8_t> m_targetDapsDrbs; ///< DRBs the target accepted DAPS for
    std::set<uint8_t> m_ueDapsDrbs;     ///< DRBs with daps-Config in the handover command
    std::size_t m_targetDrbs{0};        ///< DRBs of the UE in the target cell
};

NrDapsHandoverPreparationTestCase::NrDapsHandoverPreparationTestCase(Scenario scenario,
                                                                     bool useIdealRrc)
    : TestCase(std::string("NR DAPS handover preparation, ") +
               (scenario == ACCEPTED ? "accepted by the target"
                                     : (scenario == NOT_ACCEPTED ? "not supported by the target"
                                                                 : "DRB excluded by the source")) +
               ", " + (useIdealRrc ? "ideal RRC" : "real RRC")),
      m_scenario(scenario),
      m_useIdealRrc(useIdealRrc)
{
}

void
NrDapsHandoverPreparationTestCase::HandoverEndOk(uint64_t /* imsi */,
                                                 uint16_t /* cellId */,
                                                 uint16_t rnti)
{
    m_handoverEndOk++;
    Ptr<NrUeManager> ueManager = m_targetRrc->GetUeManager(rnti);
    m_targetDapsDrbs = ueManager->GetDapsBearers();
    m_ueDapsDrbs = m_ueRrc->GetDapsConfiguredDrbs();
    ObjectMapValue drbMap;
    ueManager->GetAttribute("DataRadioBearerMap", drbMap);
    m_targetDrbs = drbMap.GetN();
}

void
NrDapsHandoverPreparationTestCase::DoRun()
{
    const uint32_t previousSeed = RngSeedManager::GetSeed();
    const uint64_t previousRun = RngSeedManager::GetRun();
    Config::Reset();
    Config::SetDefault("ns3::NrGnbPhy::TxPower", DoubleValue(20));
    Config::SetDefault("ns3::NrUePhy::EnableUplinkPowerControl", BooleanValue(false));
    // A data radio bearer with a PDCP entity: DAPS applies to it
    Config::SetDefault("ns3::NrGnbRrc::QosFlowToRlcMapping", EnumValue(NrGnbRrc::RLC_UM_ALWAYS));

    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    nrHelper->SetAttribute("UseIdealRrc", BooleanValue(m_useIdealRrc));
    nrHelper->SetSchedulerTypeId(TypeId::LookupByName("ns3::NrMacSchedulerTdmaRR"));
    nrHelper->SetHandoverAlgorithmType("ns3::NrNoOpHandoverAlgorithm");

    NodeContainer gnbNodes;
    gnbNodes.Create(2);
    NodeContainer ueNodes;
    ueNodes.Create(1);

    Ptr<NrPointToPointEpcHelper> epcHelper = CreateObject<NrPointToPointEpcHelper>();
    nrHelper->SetEpcHelper(epcHelper);

    // The gNBs are 400 m apart and the UE is halfway
    Ptr<ListPositionAllocator> positionAlloc = CreateObject<ListPositionAllocator>();
    positionAlloc->Add(Vector(0, 0, 0));
    positionAlloc->Add(Vector(400, 0, 0));
    positionAlloc->Add(Vector(200, 10, 0));
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.SetPositionAllocator(positionAlloc);
    mobility.Install(gnbNodes);
    mobility.Install(ueNodes);

    nrHelper->SetUeAntennaTypeId(IsotropicAntennaModel::GetTypeId().GetName());
    nrHelper->SetGnbAntennaTypeId(IsotropicAntennaModel::GetTypeId().GetName());

    Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>();
    channelHelper->ConfigurePropagationFactory(FriisPropagationLossModel::GetTypeId());

    CcBwpCreator ccBwpCreator;
    CcBwpCreator::SimpleOperationBandConf bandConf(2.8e9, 10e6, static_cast<uint8_t>(1));
    OperationBandInfo band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);
    channelHelper->AssignChannelsToBands({band});

    BandwidthPartInfoPtrVector allBwps = CcBwpCreator::GetAllBwps({band});

    NetDeviceContainer gnbDevices = nrHelper->InstallGnbDevice(gnbNodes, allBwps);
    nrHelper->AssignStreams({.gnbDevs = gnbDevices});
    Ptr<NrGnbRrc> sourceRrc = gnbDevices.Get(0)->GetObject<NrGnbNetDevice>()->GetRrc();
    m_targetRrc = gnbDevices.Get(1)->GetObject<NrGnbNetDevice>()->GetRrc();
    sourceRrc->SetAttribute("DapsHandover", BooleanValue(true));
    m_targetRrc->SetAttribute("DapsHandover", BooleanValue(m_scenario != NOT_ACCEPTED));
    m_targetRrc->SetAttribute("AdmitHandoverRequest", BooleanValue(true));
    if (m_scenario == EXCLUDED)
    {
        // Every DRB identity: the source requests DAPS for none
        std::set<uint8_t> drbIds;
        for (uint8_t drbId = 1; drbId <= 32; drbId++)
        {
            drbIds.insert(drbId);
        }
        sourceRrc->SetDapsExcludedDrbs(drbIds);
    }

    NetDeviceContainer ueDevices = nrHelper->InstallUeDevice(ueNodes, allBwps);
    nrHelper->AssignStreams({.ueDevs = ueDevices});

    InternetStackHelper internet;
    internet.Install(ueNodes);
    epcHelper->AssignUeIpv4Address(NetDeviceContainer(ueDevices));

    nrHelper->AssignStreams({.assignEpc = true,
                             .ueNodes = ueNodes,
                             .gnbNodes = gnbNodes,
                             .ueNodeStream = 3000,
                             .gnbNodeStream = 2000});

    nrHelper->AttachToGnb(ueDevices.Get(0), gnbDevices.Get(0));
    nrHelper->AddXnInterface(gnbNodes);

    m_ueRrc = ueDevices.Get(0)->GetObject<NrUeNetDevice>()->GetRrc();
    m_targetRrc->TraceConnectWithoutContext(
        "HandoverEndOk",
        MakeCallback(&NrDapsHandoverPreparationTestCase::HandoverEndOk, this));

    nrHelper->HandoverRequest(Seconds(1.0), ueDevices.Get(0), gnbDevices.Get(0), gnbDevices.Get(1));

    Simulator::Stop(Seconds(1.5));
    Simulator::Run();

    const uint16_t ueCellId = m_ueRrc->GetCellId();
    const uint16_t targetCellId = gnbDevices.Get(1)->GetObject<NrGnbNetDevice>()->GetCellId();

    m_ueRrc = nullptr;
    m_targetRrc = nullptr;
    Simulator::Destroy();
    RngSeedManager::SetSeed(previousSeed);
    RngSeedManager::SetRun(previousRun);

    NS_TEST_ASSERT_MSG_EQ(m_handoverEndOk, 1, "the handover did not complete at the target");
    NS_TEST_ASSERT_MSG_EQ(ueCellId, targetCellId, "the UE is not served by the target cell");
    NS_TEST_ASSERT_MSG_GT_OR_EQ(m_targetDrbs, 1, "the UE has no data radio bearer");

    if (m_scenario == ACCEPTED)
    {
        // TS 38.423 clause 9.2.1.34 and TS 38.331 clause 6.3.2: the target accepts the request
        // of every DRB and signals daps-Config for it
        NS_TEST_ASSERT_MSG_EQ(m_targetDapsDrbs.size(),
                              m_targetDrbs,
                              "the target did not accept DAPS for every DRB");
        NS_TEST_ASSERT_MSG_EQ((m_ueDapsDrbs == m_targetDapsDrbs),
                              true,
                              "the handover command did not carry daps-Config for the DRBs "
                              "that the target accepted");
    }
    else
    {
        NS_TEST_ASSERT_MSG_EQ(m_targetDapsDrbs.size(), 0, "the target accepted DAPS for a DRB");
        NS_TEST_ASSERT_MSG_EQ(m_ueDapsDrbs.size(),
                              0,
                              "the handover command carried daps-Config for a DRB");
    }
}

/**
 * @ingroup nr-test
 *
 * @brief The `nr-daps-handover-preparation` test suite.
 */
class NrDapsHandoverPreparationTestSuite : public TestSuite
{
  public:
    NrDapsHandoverPreparationTestSuite()
        : TestSuite("nr-daps-handover-preparation", Type::SYSTEM)
    {
        using Case = NrDapsHandoverPreparationTestCase;
        for (bool useIdealRrc : {true, false})
        {
            AddTestCase(new Case(Case::ACCEPTED, useIdealRrc), Duration::QUICK);
            AddTestCase(new Case(Case::NOT_ACCEPTED, useIdealRrc), Duration::QUICK);
            AddTestCase(new Case(Case::EXCLUDED, useIdealRrc), Duration::QUICK);
        }
    }
};

/// Static instance of the test suite
static NrDapsHandoverPreparationTestSuite g_nrDapsHandoverPreparationTestSuite;
