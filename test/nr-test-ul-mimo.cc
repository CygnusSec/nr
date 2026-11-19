// Copyright (c) 2024 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-ul-mimo.cc
 *
 * @brief System/e2e test suite (nr-ul-mimo) for uplink SU-MIMO (rank > 1 PUSCH).
 *
 * A single gNB/UE pair with phased-array (dual-polarized) antennas runs saturating
 * uplink UDP traffic. The gNB derives an uplink rank and precoding matrix from the
 * PUSCH channel estimate (NrGnbPhy::PuschMimoReceived) and signals it to the UE via
 * the UL DCI, which then transmits multiple precoded layers. The achieved UL rank is
 * observed on the gNB RxPacketTrace (the m_rank column reflects the rank of the
 * received transport blocks). The test asserts:
 *
 *  - With UL MIMO enabled and phased arrays, the achieved UL rank exceeds 1 and the
 *    uplink throughput exceeds the rank-1 baseline.
 *  - With UL MIMO disabled (same phased arrays), the UL stays at rank 1 (baseline).
 *  - With UL MIMO enabled but single-port phased antennas, it degrades
 *    gracefully to rank 1 without crashing (the codebook caps the rank at the UE's
 *    uplink antenna port count).
 *  - Every multi-layer UL grant indicates its precoder with a TPMI (m_ulTpmi), and no
 *    grant carries a TPMI when UL MIMO is disabled.
 *  - With two UEs, a per-UE override (NrHelper::SetupUeMimoPmi) limiting the second UE
 *    to rank 1 is honored, while the first UE keeps the cell-wide rank limit of 2.
 */

#include "ns3/antenna-module.h"
#include "ns3/applications-module.h"
#include "ns3/boolean.h"
#include "ns3/config.h"
#include "ns3/core-module.h"
#include "ns3/enum.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/nr-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/test.h"

#include <map>
#include <vector>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("NrTestUlMimo");

namespace ns3
{

/**
 * @ingroup tests
 * @brief Runs an uplink scenario and measures the achieved UL rank and throughput.
 */
class NrUlMimoTestCase : public TestCase
{
  public:
    NrUlMimoTestCase();
    ~NrUlMimoTestCase() override;

  private:
    void DoRun() override;

    /// @brief The result of a single scenario run
    struct Result
    {
        uint8_t maxRank{1};    ///< Highest UL rank observed on the gNB RxPacketTrace
        uint64_t rxPackets{0}; ///< UDP packets delivered on the uplink (throughput proxy)
        uint32_t rxUlTbs{0};   ///< Number of non-corrupt UL transport blocks received
        std::vector<uint8_t> maxRankPerUe;  ///< Highest UL rank of each UE (by UE index)
        uint32_t ulDcisMultiLayer{0};       ///< UL DCIs with rank > 1 received by the UEs
        uint32_t ulDcisMultiLayerNoTpmi{0}; ///< UL DCIs with rank > 1 and no TPMI
        uint32_t ulDcisWithTpmi{0};         ///< UL DCIs carrying a TPMI
    };

    /// @brief Run one uplink scenario.
    /// @param enableUlMimo whether to enable uplink SU-MIMO
    /// @param phasedMimo   true for 2-port dual-polarized phased arrays, false for a
    ///                     single-port phased array (graceful-degradation case)
    /// @param numUes       number of UEs
    /// @param limitLastUe  if true, limit the last UE to rank 1 with SetupUeMimoPmi()
    /// @return the measured rank/throughput result
    Result RunScenario(bool enableUlMimo,
                       bool phasedMimo,
                       uint32_t numUes = 1,
                       bool limitLastUe = false);

    /// @brief gNB RxPacketTrace callback: track max UL rank and non-corrupt TB count.
    void GnbReception(RxPacketTraceParams params);

    /// @brief UE PHY trace of the received CTRL messages: check the TPMI of the UL DCIs
    /// @param sfn the slot
    /// @param nodeId the node ID
    /// @param rnti the RNTI
    /// @param bwpId the BWP ID
    /// @param msg the received message
    void UeRxCtrlMsg(SfnSf sfn,
                     uint16_t nodeId,
                     uint16_t rnti,
                     uint8_t bwpId,
                     Ptr<const NrControlMessage> msg);

    uint8_t m_maxRank{1};  ///< Max UL rank seen during the current run
    uint32_t m_rxUlTbs{0}; ///< Non-corrupt UL TBs received during the current run
    std::map<uint16_t, uint8_t> m_maxRankPerRnti; ///< Max UL rank of each RNTI
    Result m_dciStats; ///< UL DCI counters of the current run (only the DCI fields are used)
};

NrUlMimoTestCase::NrUlMimoTestCase()
    : TestCase("NR uplink SU-MIMO (rank > 1 PUSCH) system test")
{
}

NrUlMimoTestCase::~NrUlMimoTestCase()
{
}

void
NrUlMimoTestCase::GnbReception(RxPacketTraceParams params)
{
    // The gNB only receives uplink data, so every reported transport block is a PUSCH.
    m_maxRank = std::max(m_maxRank, params.m_rank);
    auto& rntiRank = m_maxRankPerRnti[params.m_rnti];
    rntiRank = std::max(rntiRank, params.m_rank);
    if (!params.m_corrupt)
    {
        m_rxUlTbs++;
    }
}

void
NrUlMimoTestCase::UeRxCtrlMsg([[maybe_unused]] SfnSf sfn,
                              [[maybe_unused]] uint16_t nodeId,
                              [[maybe_unused]] uint16_t rnti,
                              [[maybe_unused]] uint8_t bwpId,
                              Ptr<const NrControlMessage> msg)
{
    if (msg->GetMessageType() != NrControlMessage::UL_DCI)
    {
        return;
    }
    // GetDciInfoElement() is not const: the message is only read here
    auto dci = DynamicCast<NrUlDciMessage>(ConstCast<NrControlMessage>(msg))->GetDciInfoElement();
    if (dci->m_ulTpmi)
    {
        m_dciStats.ulDcisWithTpmi++;
    }
    if (dci->m_rank > 1)
    {
        m_dciStats.ulDcisMultiLayer++;
        if (!dci->m_ulTpmi)
        {
            m_dciStats.ulDcisMultiLayerNoTpmi++;
        }
    }
}

NrUlMimoTestCase::Result
NrUlMimoTestCase::RunScenario(bool enableUlMimo, bool phasedMimo, uint32_t numUes, bool limitLastUe)
{
    m_maxRank = 1;
    m_rxUlTbs = 0;
    m_maxRankPerRnti.clear();
    m_dciStats = Result();

    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    // Freeze the channel so the closed-loop UL rank/precoder converges to a stable value.
    Config::SetDefault("ns3::ThreeGppChannelModel::UpdatePeriod", TimeValue(MilliSeconds(0)));
    Config::SetDefault("ns3::NrRlcUm::MaxTxBufferSize", UintegerValue(999999999));

    // Antenna configuration.
    NrHelper::AntennaParams apUe;
    NrHelper::AntennaParams apGnb;
    if (phasedMimo)
    {
        // Dual-polarized 1x1-port arrays => 2 ports each => rank up to 2 on both ends.
        apUe.antennaElem = "ns3::ThreeGppAntennaModel";
        apUe.nAntCols = 2;
        apUe.nAntRows = 2;
        apUe.nHorizPorts = 1;
        apUe.nVertPorts = 1;
        apUe.isDualPolarized = true;
        apGnb.antennaElem = "ns3::ThreeGppAntennaModel";
        apGnb.nAntCols = 2;
        apGnb.nAntRows = 2;
        apGnb.nHorizPorts = 1;
        apGnb.nVertPorts = 1;
        apGnb.isDualPolarized = true;
    }
    else
    {
        // Single phased-array port => the codebook caps the UL rank at 1.
        apUe.antennaElem = "ns3::ThreeGppAntennaModel";
        apUe.nAntCols = 1;
        apUe.nAntRows = 1;
        apUe.nHorizPorts = 1;
        apUe.nVertPorts = 1;
        apUe.isDualPolarized = false;
        apGnb.antennaElem = "ns3::ThreeGppAntennaModel";
        apGnb.nAntCols = 1;
        apGnb.nAntRows = 1;
        apGnb.nHorizPorts = 1;
        apGnb.nVertPorts = 1;
        apGnb.isDualPolarized = false;
    }
    apUe.bearingAngle = 0.0;
    apUe.polSlantAngle = 0.0;
    apGnb.bearingAngle = M_PI;
    apGnb.polSlantAngle = 0.0;

    // Scenario parameters.
    const Time udpAppStartTime = MilliSeconds(100);
    const Time simTime = MilliSeconds(600);
    const uint16_t numerology = 0;
    const double centralFrequency = 3.5e9;
    const double bandwidth = 20e6;
    const double txPowerGnb = 30; // dBm
    const double txPowerUe = 23;  // dBm
    const uint16_t gnbUeDistance = 15;
    const std::string errorModel = "ns3::NrEesmIrT2";
    const std::string scheduler = "ns3::NrMacSchedulerTdmaRR";

    NodeContainer gnbContainer;
    gnbContainer.Create(1);
    NodeContainer ueContainer;
    ueContainer.Create(numUes);

    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    Ptr<ListPositionAllocator> positionAlloc = CreateObject<ListPositionAllocator>();
    positionAlloc->Add(Vector(0.0, 0.0, 10.0)); // gNB
    for (uint32_t u = 0; u < numUes; ++u)
    {
        positionAlloc->Add(Vector(gnbUeDistance, 2.0 * u, 1.5)); // UEs
    }
    mobility.SetPositionAllocator(positionAlloc);
    mobility.Install(gnbContainer);
    mobility.Install(ueContainer);

    Ptr<NrPointToPointEpcHelper> nrEpcHelper = CreateObject<NrPointToPointEpcHelper>();
    Ptr<IdealBeamformingHelper> idealBeamformingHelper = CreateObject<IdealBeamformingHelper>();
    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    nrHelper->SetBeamformingHelper(idealBeamformingHelper);
    nrHelper->SetEpcHelper(nrEpcHelper);

    CcBwpCreator ccBwpCreator;
    const uint8_t numCcPerBand = 1;
    CcBwpCreator::SimpleOperationBandConf bandConf(centralFrequency, bandwidth, numCcPerBand);
    OperationBandInfo band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);

    Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>();
    channelHelper->ConfigureFactories("UMi", "LOS", "ThreeGpp");
    channelHelper->SetPathlossAttribute("ShadowingEnabled", BooleanValue(false));
    channelHelper->AssignChannelsToBands({band});
    auto allBwps = CcBwpCreator::GetAllBwps({band});

    nrHelper->SetDlErrorModel(errorModel);
    nrHelper->SetUlErrorModel(errorModel);
    nrHelper->SetGnbDlAmcAttribute("AmcModel", EnumValue(NrAmc::ErrorModel));
    nrHelper->SetGnbUlAmcAttribute("AmcModel", EnumValue(NrAmc::ErrorModel));
    nrHelper->SetSchedulerTypeId(TypeId::LookupByName(scheduler));
    idealBeamformingHelper->SetAttribute(
        "BeamformingMethod",
        TypeIdValue(TypeId::LookupByName("ns3::DirectPathBeamforming")));
    nrEpcHelper->SetAttribute("S1uLinkDelay", TimeValue(MilliSeconds(0)));

    // UL MIMO is independent of the downlink CSI-feedback mode.
    if (enableUlMimo)
    {
        NrHelper::MimoPmiParams ulMimo;
        ulMimo.direction = NrHelper::MimoPmiParams::Direction::UL;
        ulMimo.rankLimit = 2;
        nrHelper->SetupMimoPmi(ulMimo);
    }

    nrHelper->SetupGnbAntennas(apGnb);
    nrHelper->SetupUeAntennas(apUe);
    nrHelper->SetGnbPhyAttribute("Numerology", UintegerValue(numerology));
    nrHelper->SetGnbPhyAttribute("TxPower", DoubleValue(txPowerGnb));
    nrHelper->SetUePhyAttribute("TxPower", DoubleValue(txPowerUe));

    const uint32_t bwpId = 0;
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("NGBR_LOW_LAT_EMBB", UintegerValue(bwpId));
    nrHelper->SetUeBwpManagerAlgorithmAttribute("NGBR_LOW_LAT_EMBB", UintegerValue(bwpId));

    NetDeviceContainer gnbNetDev = nrHelper->InstallGnbDevice(gnbContainer, allBwps);
    NetDeviceContainer ueNetDev = nrHelper->InstallUeDevice(ueContainer, allBwps);

    if (limitLastUe)
    {
        // Per-UE capability: the last UE only supports one UL layer (PUSCH-Config maxRank)
        NrHelper::MimoPmiParams ulMimoLastUe;
        ulMimoLastUe.direction = NrHelper::MimoPmiParams::Direction::UL;
        ulMimoLastUe.rankLimit = 1;
        nrHelper->SetupUeMimoPmi(NetDeviceContainer(ueNetDev.Get(numUes - 1)), ulMimoLastUe);
    }

    nrHelper->AssignStreams({.assignEpc = true, .gnbDevs = gnbNetDev, .ueDevs = ueNetDev});

    // Hook the gNB uplink transport-block reception trace (carries the UL rank).
    Ptr<NrSpectrumPhy> gnbSpectrumPhy = NrHelper::GetGnbPhy(gnbNetDev.Get(0), 0)->GetSpectrumPhy();
    gnbSpectrumPhy->TraceConnectWithoutContext("RxPacketTraceGnb",
                                               MakeCallback(&NrUlMimoTestCase::GnbReception, this));
    Simulator::ScheduleDestroy([gnbSpectrumPhy, testCase = this]() {
        gnbSpectrumPhy->TraceDisconnectWithoutContext(
            "RxPacketTraceGnb",
            MakeCallback(&NrUlMimoTestCase::GnbReception, testCase));
    });

    // Hook the UE reception of control messages, to inspect the UL DCIs.
    for (uint32_t u = 0; u < numUes; ++u)
    {
        NrHelper::GetUePhy(ueNetDev.Get(u), 0)
            ->TraceConnectWithoutContext("UePhyRxedCtrlMsgsTrace",
                                         MakeCallback(&NrUlMimoTestCase::UeRxCtrlMsg, this));
    }

    // Internet + remote host + attach.
    auto [remoteHost, remoteHostIpv4Address] =
        nrEpcHelper->SetupRemoteHost("100Gb/s", 2500, Seconds(0.0));
    InternetStackHelper internet;
    internet.Install(ueContainer);
    nrHelper->AssignStreams({.ueNodes = ueContainer, .ueNodeStream = 1000});
    Ipv4InterfaceContainer ueIpIface =
        nrEpcHelper->AssignUeIpv4Address(NetDeviceContainer(ueNetDev));
    for (uint32_t u = 0; u < numUes; ++u)
    {
        nrHelper->AttachToGnb(ueNetDev.Get(u), gnbNetDev.Get(0));
    }

    // Uplink traffic: UE (client) -> remote host (server), saturating the link.
    const uint16_t ulPort = 1234;
    UdpServerHelper ulPacketSink(ulPort);
    ApplicationContainer serverApps = ulPacketSink.Install(remoteHost);

    UdpClientHelper ulClient(remoteHostIpv4Address, ulPort);
    ulClient.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF));
    ulClient.SetAttribute("PacketSize", UintegerValue(1000));
    // ~150 Mbps offered load, well above the rank-1 UL capacity of a 20 MHz carrier.
    ulClient.SetAttribute("Interval", TimeValue(MicroSeconds(53)));
    ApplicationContainer clientApps = ulClient.Install(ueContainer);

    serverApps.Start(udpAppStartTime);
    clientApps.Start(udpAppStartTime);
    serverApps.Stop(simTime);
    clientApps.Stop(simTime);

    Simulator::Stop(simTime);
    Simulator::Run();

    Result result;
    result.maxRank = m_maxRank;
    result.rxUlTbs = m_rxUlTbs;
    result.rxPackets = DynamicCast<UdpServer>(serverApps.Get(0))->GetReceived();
    result.ulDcisMultiLayer = m_dciStats.ulDcisMultiLayer;
    result.ulDcisMultiLayerNoTpmi = m_dciStats.ulDcisMultiLayerNoTpmi;
    result.ulDcisWithTpmi = m_dciStats.ulDcisWithTpmi;
    for (uint32_t u = 0; u < numUes; ++u)
    {
        auto rnti = DynamicCast<NrUeNetDevice>(ueNetDev.Get(u))->GetRrc()->GetRnti();
        auto it = m_maxRankPerRnti.find(rnti);
        result.maxRankPerUe.push_back(it != m_maxRankPerRnti.end() ? it->second : 0);
    }

    Simulator::Destroy();
    return result;
}

void
NrUlMimoTestCase::DoRun()
{
    // Scenario A: UL MIMO enabled with phased (dual-pol) arrays => rank > 1 expected.
    Result mimo = RunScenario(true, true);
    // Scenario B: UL MIMO disabled, same phased arrays => rank 1 baseline.
    Result baseline = RunScenario(false, true);
    // Scenario C: UL MIMO enabled but a single phased-array port => rank-one fallback.
    Result iso = RunScenario(true, false);
    // Scenario D: two UEs, the second one limited to rank 1 by a per-UE override.
    Result perUe = RunScenario(true, true, 2, true);

    NS_LOG_INFO("UL MIMO   : maxRank=" << +mimo.maxRank << " rxPackets=" << mimo.rxPackets
                                       << " ulTbs=" << mimo.rxUlTbs);
    NS_LOG_INFO("Baseline  : maxRank=" << +baseline.maxRank << " rxPackets=" << baseline.rxPackets
                                       << " ulTbs=" << baseline.rxUlTbs);
    NS_LOG_INFO("Isotropic : maxRank=" << +iso.maxRank << " rxPackets=" << iso.rxPackets);

    NS_TEST_ASSERT_MSG_GT(mimo.rxPackets,
                          0,
                          "UL MIMO scenario delivered no uplink packets; scenario is broken");
    NS_TEST_ASSERT_MSG_GT(baseline.rxPackets,
                          0,
                          "Baseline scenario delivered no uplink packets; scenario is broken");

    // UL MIMO must reach rank > 1.
    NS_TEST_ASSERT_MSG_GT(static_cast<uint32_t>(mimo.maxRank),
                          1u,
                          "Uplink SU-MIMO did not achieve rank > 1 with phased arrays");

    // The rank-1 baseline must stay at rank 1.
    NS_TEST_ASSERT_MSG_EQ(static_cast<uint32_t>(baseline.maxRank),
                          1u,
                          "Uplink rank should be 1 when UL MIMO is disabled (golden baseline)");

    // Graceful degradation: a single phased-array port must remain at rank 1.
    NS_TEST_ASSERT_MSG_EQ(static_cast<uint32_t>(iso.maxRank),
                          1u,
                          "Uplink should remain rank 1 with single-port phased arrays");

    // The UL grants indicate the precoder with a TPMI
    NS_LOG_INFO("UL DCIs   : multi-layer=" << mimo.ulDcisMultiLayer
                                           << " without TPMI=" << mimo.ulDcisMultiLayerNoTpmi
                                           << " with TPMI=" << mimo.ulDcisWithTpmi);
    NS_TEST_ASSERT_MSG_GT(mimo.ulDcisMultiLayer, 0u, "No multi-layer UL grant was received");
    NS_TEST_ASSERT_MSG_EQ(mimo.ulDcisMultiLayerNoTpmi,
                          0u,
                          "Every multi-layer UL grant must indicate its precoder (TPMI)");
    NS_TEST_ASSERT_MSG_EQ(baseline.ulDcisWithTpmi,
                          0u,
                          "No UL grant should carry a TPMI when UL MIMO is disabled");

    // Per-UE PMI search parameters: the override applies to the second UE only.
    NS_TEST_ASSERT_MSG_EQ(perUe.maxRankPerUe.size(), size_t{2}, "Expected two UEs");
    NS_LOG_INFO("Per-UE    : maxRank UE0=" << +perUe.maxRankPerUe[0]
                                           << " UE1=" << +perUe.maxRankPerUe[1]);
    NS_TEST_ASSERT_MSG_EQ(static_cast<uint32_t>(perUe.maxRankPerUe[0]),
                          2u,
                          "UE 0 should use the cell-wide UL rank limit (2)");
    NS_TEST_ASSERT_MSG_EQ(static_cast<uint32_t>(perUe.maxRankPerUe[1]),
                          1u,
                          "UE 1 should be limited to rank 1 by SetupUeMimoPmi()");

    // Multi-layer uplink must deliver more than the rank-1 baseline.
    NS_TEST_ASSERT_MSG_GT(mimo.rxPackets,
                          baseline.rxPackets,
                          "Uplink SU-MIMO throughput did not exceed the rank-1 baseline");
}

/**
 * @ingroup tests
 * @brief Test suite for uplink SU-MIMO.
 */
class NrUlMimoTestSuite : public TestSuite
{
  public:
    NrUlMimoTestSuite()
        : TestSuite("nr-ul-mimo", Type::SYSTEM)
    {
        AddTestCase(new NrUlMimoTestCase(), Duration::QUICK);
    }
};

static NrUlMimoTestSuite g_nrUlMimoTestSuite; //!< UL MIMO test suite instance

} // namespace ns3
