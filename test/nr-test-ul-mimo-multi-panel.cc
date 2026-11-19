// Copyright (c) 2024 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-ul-mimo-multi-panel.cc
 *
 * @brief System/e2e test suite (nr-ul-mimo-multi-panel) for multi-panel uplink MIMO
 * with multiple SRS resources per UE.
 *
 * A single gNB/UE pair runs saturating uplink UDP traffic. The UE has two antenna
 * panels pointing in opposite directions, so that only one of them faces the gNB.
 * The scheduler configures two SRS resources per UE ("4:0|1:1"): resource 0 is sounded
 * by panel 0 at symbol 9 and resource 1 by panel 1 at symbol 12 of the same slot. The
 * gNB computes the UL rank and precoder on the channel of each resource, selects the
 * best resource, and indicates it with the SRI of the UL grants, so that the UE
 * transmits the PUSCH with the corresponding panel. The test asserts:
 *
 *  - Both SRS resources are transmitted, in the same slots, at the symbols given by
 *    their startPosition (l0 = 13 - startPosition).
 *  - The gNB selects the resource of the panel facing it, also when the UE is rotated
 *    so that the other panel faces the gNB.
 *  - The uplink throughput exceeds the one obtained with a single SRS resource, where
 *    the UE keeps transmitting with its active panel (facing away from the gNB).
 *  - Separate DL and UL panels: with a single SRS resource and the UL panel set to the
 *    panel facing the gNB (NrSpectrumPhy::SetActiveUlPanel), the uplink improves while
 *    the DL panel does not change. By default (UlPanelSwitchSriCount = 1) the UL panel
 *    follows the SRI selected by the gNB, and the DL panel does not change. With
 *    UlPanelSwitchSriCount = 0, the UL panel stays the active panel. A PHY reset (as on handover or
 * radio link failure) makes DL and UL use the same panel again.
 *
 * A unit test checks that a UL panel set to an index stays there when the DL panel
 * changes, and that std::nullopt makes the UL panel follow the DL panel again.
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

#include <cmath>
#include <map>
#include <optional>
#include <set>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("NrTestUlMimoMultiPanel");

namespace ns3
{

/**
 * @ingroup tests
 * @brief Runs an uplink scenario with a two-panel UE and checks the SRS resources and
 * the SRI selected by the gNB.
 */
class NrUlMimoMultiPanelTestCase : public TestCase
{
  public:
    NrUlMimoMultiPanelTestCase();
    ~NrUlMimoMultiPanelTestCase() override;

  private:
    void DoRun() override;

    /// @brief The result of a single scenario run
    struct Result
    {
        std::map<uint8_t, uint32_t> srsTxPerResource; ///< SRS transmissions per resource ID
        std::map<uint8_t, std::set<uint32_t>> srsSymbolsPerResource; ///< Symbols per resource
        std::map<uint8_t, std::set<uint64_t>> srsSlotsPerResource;   ///< Slots per resource
        std::map<uint8_t, uint32_t> sriSelections; ///< Number of selections per SRI
        int lastSri{-1};                           ///< Last SRI selected by the gNB
        uint64_t rxPackets{0};         ///< UDP packets delivered on the uplink (throughput proxy)
        uint8_t dlPanel{0};            ///< UE active (DL) panel at the end of the run
        uint8_t ulPanel{0};            ///< UE UL panel at the end of the run
        uint8_t ulPanelBeforeReset{0}; ///< UE UL panel just before the PHY reset, if any
    };

    /// @brief Run one uplink scenario.
    /// @param srsResources SRS resources of the UE (MimoPmiParams::srsResources)
    /// @param ueBearingAngle bearing angle of the first UE panel; the second panel points
    ///                       in the opposite direction
    /// @param ulPanel separate UL panel of the UE, if any
    /// @param ulPanelSwitchSriCount NrUePhy::UlPanelSwitchSriCount
    /// @param resetPhyAtEnd reset the UE PHY 1 ms before the end of the run, as RRC does
    ///                      on handover or radio link failure
    /// @return the measured result
    Result RunScenario(const std::string& srsResources,
                       double ueBearingAngle,
                       std::optional<uint8_t> ulPanel = std::nullopt,
                       uint32_t ulPanelSwitchSriCount = 1,
                       bool resetPhyAtEnd = false);

    /// @brief UE PHY trace of the transmitted CTRL messages, used to observe the SRS
    /// @param sfn the slot
    /// @param cellId the cell ID
    /// @param rnti the RNTI
    /// @param bwpId the BWP ID
    /// @param msg the transmitted message
    void UeTxCtrlMsg(SfnSf sfn,
                     uint16_t cellId,
                     uint16_t rnti,
                     uint8_t bwpId,
                     Ptr<const NrControlMessage> msg);

    /// @brief gNB PHY trace of the SRS resource selection
    /// @param cellId the cell ID
    /// @param rnti the RNTI
    /// @param sri the selected SRS resource
    /// @param rank the selected rank
    /// @param tbSize the expected TB size
    void SriSelected(uint16_t cellId, uint16_t rnti, uint8_t sri, uint8_t rank, uint32_t tbSize);

    Result m_result;   ///< Result of the current run
    Time m_slotPeriod; ///< Slot period of the current run
};

NrUlMimoMultiPanelTestCase::NrUlMimoMultiPanelTestCase()
    : TestCase("NR multi-panel uplink MIMO with multiple SRS resources")
{
}

NrUlMimoMultiPanelTestCase::~NrUlMimoMultiPanelTestCase()
{
}

void
NrUlMimoMultiPanelTestCase::UeTxCtrlMsg(SfnSf sfn,
                                        [[maybe_unused]] uint16_t cellId,
                                        [[maybe_unused]] uint16_t rnti,
                                        [[maybe_unused]] uint8_t bwpId,
                                        Ptr<const NrControlMessage> msg)
{
    if (msg->GetMessageType() != NrControlMessage::SRS)
    {
        return;
    }
    auto srs = DynamicCast<const NrSrsMessage>(msg);
    auto resourceId = srs->GetSrsResourceId();
    m_result.srsTxPerResource[resourceId]++;
    m_result.srsSlotsPerResource[resourceId].insert(sfn.GetEncoding());
    // The SRS is transmitted at the beginning of its symbol
    auto slotNs = m_slotPeriod.GetNanoSeconds();
    auto timeInSlotNs = Simulator::Now().GetNanoSeconds() % slotNs;
    m_result.srsSymbolsPerResource[resourceId].insert(
        static_cast<uint32_t>(std::lround(timeInSlotNs * 14.0 / slotNs)));
}

void
NrUlMimoMultiPanelTestCase::SriSelected([[maybe_unused]] uint16_t cellId,
                                        [[maybe_unused]] uint16_t rnti,
                                        uint8_t sri,
                                        [[maybe_unused]] uint8_t rank,
                                        [[maybe_unused]] uint32_t tbSize)
{
    m_result.sriSelections[sri]++;
    m_result.lastSri = sri;
}

NrUlMimoMultiPanelTestCase::Result
NrUlMimoMultiPanelTestCase::RunScenario(const std::string& srsResources,
                                        double ueBearingAngle,
                                        std::optional<uint8_t> ulPanel,
                                        uint32_t ulPanelSwitchSriCount,
                                        bool resetPhyAtEnd)
{
    m_result = Result();

    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    // Freeze the channel so the closed-loop UL rank/precoder converges to a stable value.
    Config::SetDefault("ns3::ThreeGppChannelModel::UpdatePeriod", TimeValue(MilliSeconds(0)));
    Config::SetDefault("ns3::NrRlcUm::MaxTxBufferSize", UintegerValue(999999999));
    // Sound the panels often enough for the selection to settle during the run
    Config::SetDefault("ns3::NrMacSchedulerSrsDefault::StartingPeriodicity", UintegerValue(20));

    // Dual-polarized 2x2 arrays with directional elements => 2 ports each => rank up to 2.
    NrHelper::AntennaParams apUe;
    apUe.antennaElem = "ns3::ThreeGppAntennaModel";
    apUe.nAntCols = 2;
    apUe.nAntRows = 2;
    apUe.nHorizPorts = 1;
    apUe.nVertPorts = 1;
    apUe.isDualPolarized = true;
    apUe.bearingAngle = ueBearingAngle;
    apUe.polSlantAngle = 0.0;
    NrHelper::AntennaParams apGnb = apUe;
    apGnb.bearingAngle = 0.0;

    const Time udpAppStartTime = MilliSeconds(100);
    const Time simTime = MilliSeconds(600);
    const uint16_t numerology = 0;
    const double centralFrequency = 3.5e9;
    const double bandwidth = 20e6;
    // Far enough for the link to be limited by the panel orientation
    const uint16_t gnbUeDistance = 150;

    NodeContainer gnbContainer;
    gnbContainer.Create(1);
    NodeContainer ueContainer;
    ueContainer.Create(1);

    // The gNB faces the UE (+x). The UE panels point towards ueBearingAngle and
    // ueBearingAngle + pi: the panel pointing towards pi faces the gNB.
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    Ptr<ListPositionAllocator> positionAlloc = CreateObject<ListPositionAllocator>();
    positionAlloc->Add(Vector(0.0, 0.0, 10.0));
    positionAlloc->Add(Vector(gnbUeDistance, 0.0, 1.5));
    mobility.SetPositionAllocator(positionAlloc);
    mobility.Install(gnbContainer.Get(0));
    mobility.Install(ueContainer.Get(0));

    Ptr<NrPointToPointEpcHelper> nrEpcHelper = CreateObject<NrPointToPointEpcHelper>();
    Ptr<IdealBeamformingHelper> idealBeamformingHelper = CreateObject<IdealBeamformingHelper>();
    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    nrHelper->SetBeamformingHelper(idealBeamformingHelper);
    nrHelper->SetEpcHelper(nrEpcHelper);

    CcBwpCreator ccBwpCreator;
    CcBwpCreator::SimpleOperationBandConf bandConf(centralFrequency, bandwidth, 1);
    OperationBandInfo band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);

    Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>();
    channelHelper->ConfigureFactories("UMi", "LOS", "ThreeGpp");
    channelHelper->SetPathlossAttribute("ShadowingEnabled", BooleanValue(false));
    channelHelper->AssignChannelsToBands({band});
    auto allBwps = CcBwpCreator::GetAllBwps({band});

    nrHelper->SetDlErrorModel("ns3::NrEesmIrT2");
    nrHelper->SetUlErrorModel("ns3::NrEesmIrT2");
    nrHelper->SetGnbDlAmcAttribute("AmcModel", EnumValue(NrAmc::ErrorModel));
    nrHelper->SetGnbUlAmcAttribute("AmcModel", EnumValue(NrAmc::ErrorModel));
    nrHelper->SetSchedulerTypeId(TypeId::LookupByName("ns3::NrMacSchedulerTdmaRR"));
    idealBeamformingHelper->SetAttribute(
        "BeamformingMethod",
        TypeIdValue(TypeId::LookupByName("ns3::DirectPathBeamforming")));
    nrEpcHelper->SetAttribute("S1uLinkDelay", TimeValue(MilliSeconds(0)));

    NrHelper::MimoPmiParams ulMimo;
    ulMimo.direction = NrHelper::MimoPmiParams::Direction::UL;
    ulMimo.rankLimit = 2;
    ulMimo.srsResources = srsResources;
    nrHelper->SetupMimoPmi(ulMimo);
    nrHelper->SetupGnbAntennas(apGnb);
    nrHelper->SetupUeAntennas(apUe);
    nrHelper->SetUeSpectrumAttribute("NumAntennaPanel", UintegerValue(2));
    nrHelper->SetGnbPhyAttribute("Numerology", UintegerValue(numerology));
    nrHelper->SetGnbPhyAttribute("TxPower", DoubleValue(30));
    nrHelper->SetUePhyAttribute("TxPower", DoubleValue(23));
    nrHelper->SetUePhyAttribute("UlPanelSwitchSriCount", UintegerValue(ulPanelSwitchSriCount));

    NetDeviceContainer gnbNetDev = nrHelper->InstallGnbDevice(gnbContainer, allBwps);
    NetDeviceContainer ueNetDev = nrHelper->InstallUeDevice(ueContainer, allBwps);

    nrHelper->AssignStreams({.assignEpc = true, .gnbDevs = gnbNetDev, .ueDevs = ueNetDev});

    auto gnbPhy = NrHelper::GetGnbPhy(gnbNetDev.Get(0), 0);
    auto uePhy = NrHelper::GetUePhy(ueNetDev.Get(0), 0);
    m_slotPeriod = gnbPhy->GetSlotPeriod();
    auto ueSpectrumPhy = uePhy->GetSpectrumPhy();
    ueSpectrumPhy->SetActiveUlPanel(ulPanel);
    gnbPhy->TraceConnectWithoutContext(
        "UlSriSelected",
        MakeCallback(&NrUlMimoMultiPanelTestCase::SriSelected, this));
    uePhy->TraceConnectWithoutContext("UePhyTxedCtrlMsgsTrace",
                                      MakeCallback(&NrUlMimoMultiPanelTestCase::UeTxCtrlMsg, this));
    Simulator::ScheduleDestroy([gnbPhy, uePhy, testCase = this]() {
        gnbPhy->TraceDisconnectWithoutContext(
            "UlSriSelected",
            MakeCallback(&NrUlMimoMultiPanelTestCase::SriSelected, testCase));
        uePhy->TraceDisconnectWithoutContext(
            "UePhyTxedCtrlMsgsTrace",
            MakeCallback(&NrUlMimoMultiPanelTestCase::UeTxCtrlMsg, testCase));
    });

    auto [remoteHost, remoteHostIpv4Address] =
        nrEpcHelper->SetupRemoteHost("100Gb/s", 2500, Seconds(0.0));
    InternetStackHelper internet;
    internet.Install(ueContainer);
    nrHelper->AssignStreams({.ueNodes = ueContainer, .ueNodeStream = 1000});
    nrEpcHelper->AssignUeIpv4Address(NetDeviceContainer(ueNetDev));
    nrHelper->AttachToGnb(ueNetDev.Get(0), gnbNetDev.Get(0));

    const uint16_t ulPort = 1234;
    UdpServerHelper ulPacketSink(ulPort);
    ApplicationContainer serverApps = ulPacketSink.Install(remoteHost);

    UdpClientHelper ulClient(remoteHostIpv4Address, ulPort);
    ulClient.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF));
    ulClient.SetAttribute("PacketSize", UintegerValue(1000));
    ulClient.SetAttribute("Interval", TimeValue(MicroSeconds(53)));
    ApplicationContainer clientApps = ulClient.Install(ueContainer.Get(0));

    serverApps.Start(udpAppStartTime);
    clientApps.Start(udpAppStartTime);
    serverApps.Stop(simTime);
    clientApps.Stop(simTime);

    if (resetPhyAtEnd)
    {
        Simulator::Schedule(simTime - MilliSeconds(1), [this, uePhy, ueSpectrumPhy]() {
            m_result.ulPanelBeforeReset = ueSpectrumPhy->GetActiveUlPanel();
            uePhy->GetUeCphySapProvider()->Reset();
        });
    }

    Simulator::Stop(simTime);
    Simulator::Run();

    m_result.rxPackets = DynamicCast<UdpServer>(serverApps.Get(0))->GetReceived();
    m_result.dlPanel = ueSpectrumPhy->GetActivePanel();
    m_result.ulPanel = ueSpectrumPhy->GetActiveUlPanel();
    Simulator::Destroy();
    return m_result;
}

void
NrUlMimoMultiPanelTestCase::DoRun()
{
    // Panel 0 points away from the gNB, panel 1 faces it
    Result multiPanel = RunScenario("4:0|1:1", 0.0);
    // Same UE, but a single SRS resource: the UE keeps transmitting with panel 0
    Result singleResource = RunScenario("", 0.0);
    // UE rotated by pi: panel 0 faces the gNB
    Result rotated = RunScenario("4:0|1:1", M_PI);
    // Single SRS resource, UL on panel 1 (facing the gNB), DL on the active panel 0
    // At the end, a PHY reset makes the UE use the active panel for UL again
    Result separateUlPanel = RunScenario("", 0.0, 1, 1, true);
    // The switch disabled: the SRI only selects the panel of each PUSCH
    Result noSriSwitch = RunScenario("4:0|1:1", 0.0, std::nullopt, 0);

    NS_LOG_INFO("Multi-panel     : lastSri=" << multiPanel.lastSri
                                             << " rxPackets=" << multiPanel.rxPackets);
    NS_LOG_INFO("Single resource : rxPackets=" << singleResource.rxPackets);
    NS_LOG_INFO("Rotated         : lastSri=" << rotated.lastSri
                                             << " rxPackets=" << rotated.rxPackets);
    NS_LOG_INFO("Separate UL     : dlPanel=" << +separateUlPanel.dlPanel
                                             << " ulPanel=" << +separateUlPanel.ulPanel
                                             << " rxPackets=" << separateUlPanel.rxPackets);
    NS_LOG_INFO("Multi-panel     : dlPanel=" << +multiPanel.dlPanel
                                             << " ulPanel=" << +multiPanel.ulPanel);
    NS_LOG_INFO("No SRI switch   : dlPanel="
                << +noSriSwitch.dlPanel << " ulPanel=" << +noSriSwitch.ulPanel
                << " lastSri=" << noSriSwitch.lastSri << " rxPackets=" << noSriSwitch.rxPackets);

    // Both resources are sounded, in the same slots (same periodicity and offset)
    NS_TEST_ASSERT_MSG_EQ(multiPanel.srsTxPerResource.size(),
                          size_t{2},
                          "Expected two SRS resources");
    NS_TEST_ASSERT_MSG_GT(multiPanel.srsTxPerResource[0], 0u, "SRS resource 0 never transmitted");
    NS_TEST_ASSERT_MSG_EQ(multiPanel.srsTxPerResource[0],
                          multiPanel.srsTxPerResource[1],
                          "SRS resources should be transmitted the same number of times");
    NS_TEST_ASSERT_MSG_EQ((multiPanel.srsSlotsPerResource[0] == multiPanel.srsSlotsPerResource[1]),
                          true,
                          "SRS resources should be transmitted in the same slots");

    // Each resource is placed at l0 = 13 - startPosition
    NS_TEST_ASSERT_MSG_EQ(multiPanel.srsSymbolsPerResource[0].size(),
                          size_t{1},
                          "Resource 0 moved");
    NS_TEST_ASSERT_MSG_EQ(*multiPanel.srsSymbolsPerResource[0].begin(),
                          9u,
                          "Resource 0 (startPosition 4) should be at symbol 9");
    NS_TEST_ASSERT_MSG_EQ(multiPanel.srsSymbolsPerResource[1].size(),
                          size_t{1},
                          "Resource 1 moved");
    NS_TEST_ASSERT_MSG_EQ(*multiPanel.srsSymbolsPerResource[1].begin(),
                          12u,
                          "Resource 1 (startPosition 1) should be at symbol 12");

    // The default configuration has a single resource, so there is nothing to select
    NS_TEST_ASSERT_MSG_EQ(singleResource.srsTxPerResource.size(),
                          size_t{1},
                          "Expected one resource");
    NS_TEST_ASSERT_MSG_EQ(singleResource.sriSelections.empty(),
                          true,
                          "No SRI should be selected with a single SRS resource");

    // The gNB selects the panel facing it
    NS_TEST_ASSERT_MSG_EQ(multiPanel.lastSri, 1, "The resource of panel 1 should be selected");
    NS_TEST_ASSERT_MSG_EQ(rotated.lastSri, 0, "The resource of panel 0 should be selected");

    // Transmitting with the panel facing the gNB increases the throughput
    NS_TEST_ASSERT_MSG_GT(singleResource.rxPackets,
                          uint64_t{0},
                          "Single-resource scenario is broken");
    NS_TEST_ASSERT_MSG_GT(multiPanel.rxPackets,
                          singleResource.rxPackets,
                          "Multi-panel UL MIMO did not improve the uplink throughput");

    // By default the UL panel follows the SRI; the DL panel is unchanged
    NS_TEST_ASSERT_MSG_EQ(+multiPanel.ulPanel, 1, "The UL panel should follow the SRI");
    NS_TEST_ASSERT_MSG_EQ(+multiPanel.dlPanel, 0, "The SRI should not change the DL panel");
    // The SRI selects the DL panel: DL and UL stay on the same panel
    NS_TEST_ASSERT_MSG_EQ(+rotated.ulPanel,
                          +rotated.dlPanel,
                          "UL should stay on the DL panel indicated by the SRI");

    // A separate UL panel facing the gNB improves the uplink; the DL panel is unchanged
    NS_TEST_ASSERT_MSG_EQ(+separateUlPanel.dlPanel, 0, "The DL panel should not change");
    NS_TEST_ASSERT_MSG_EQ(+separateUlPanel.ulPanelBeforeReset, 1, "The UL panel should be panel 1");
    NS_TEST_ASSERT_MSG_EQ(+separateUlPanel.ulPanel,
                          +separateUlPanel.dlPanel,
                          "After a PHY reset DL and UL should use the same panel");
    NS_TEST_ASSERT_MSG_GT(separateUlPanel.rxPackets,
                          singleResource.rxPackets,
                          "Transmitting with the UL panel facing the gNB should improve the UL");

    // With the switch disabled the SRI does not move the UL panel
    NS_TEST_ASSERT_MSG_EQ(noSriSwitch.lastSri, 1, "The resource of panel 1 should be selected");
    NS_TEST_ASSERT_MSG_EQ(+noSriSwitch.ulPanel,
                          +noSriSwitch.dlPanel,
                          "With UlPanelSwitchSriCount = 0 the UL panel should be the active one");
}

/**
 * @ingroup tests
 * @brief Checks the separate UL panel of NrSpectrumPhy: an index pins the UL panel,
 * std::nullopt makes it follow the active (DL) panel.
 */
class NrUlDlPanelTestCase : public TestCase
{
  public:
    NrUlDlPanelTestCase()
        : TestCase("NR separate DL and UL panels of a UE")
    {
    }

  private:
    void DoRun() override
    {
        auto spectrumPhy = CreateObject<NrSpectrumPhy>();
        spectrumPhy->AddPanel(CreateObject<UniformPlanarArray>());
        spectrumPhy->AddPanel(CreateObject<UniformPlanarArray>());
        spectrumPhy->SetNumPanels(2);

        NS_TEST_ASSERT_MSG_EQ(+spectrumPhy->GetActiveUlPanel(),
                              +spectrumPhy->GetActivePanel(),
                              "By default UL should use the active panel");
        spectrumPhy->SetActivePanel(1);
        NS_TEST_ASSERT_MSG_EQ(+spectrumPhy->GetActiveUlPanel(),
                              1,
                              "By default UL should follow the active panel");

        // An index pins the UL panel, also when it equals the DL panel
        spectrumPhy->SetActiveUlPanel(1);
        spectrumPhy->SetActivePanel(0);
        NS_TEST_ASSERT_MSG_EQ(+spectrumPhy->GetActivePanel(), 0, "DL panel should change");
        NS_TEST_ASSERT_MSG_EQ(+spectrumPhy->GetActiveUlPanel(),
                              1,
                              "A UL panel set to an index should not follow the DL panel");

        // std::nullopt links the UL panel to the DL panel again
        spectrumPhy->SetActiveUlPanel(std::nullopt);
        NS_TEST_ASSERT_MSG_EQ(+spectrumPhy->GetActiveUlPanel(), 0, "UL should use the DL panel");
        spectrumPhy->SetActivePanel(1);
        NS_TEST_ASSERT_MSG_EQ(+spectrumPhy->GetActiveUlPanel(),
                              1,
                              "UL should follow the DL panel again");

        spectrumPhy->Dispose();
    }
};

/**
 * @ingroup tests
 * @brief Test suite for multi-panel uplink MIMO with multiple SRS resources.
 */
class NrUlMimoMultiPanelTestSuite : public TestSuite
{
  public:
    NrUlMimoMultiPanelTestSuite()
        : TestSuite("nr-ul-mimo-multi-panel", Type::SYSTEM)
    {
        AddTestCase(new NrUlDlPanelTestCase(), Duration::QUICK);
        AddTestCase(new NrUlMimoMultiPanelTestCase(), Duration::QUICK);
    }
};

static NrUlMimoMultiPanelTestSuite g_nrUlMimoMultiPanelTestSuite; //!< Test suite instance

} // namespace ns3
