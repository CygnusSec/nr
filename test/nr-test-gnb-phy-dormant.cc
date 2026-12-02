// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-gnb-phy-dormant.cc
 *
 * @brief Test suite `nr-gnb-phy-dormant`: a gNB PHY put to sleep with NrGnbPhy::SetDormant()
 * transmits no slot while dormant, keeps counting slots, and transmits again once woken up. A
 * UE connected to a gNB put to sleep and woken up several times stays connected and receives
 * its downlink data whenever the gNB is awake.
 */

#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/isotropic-antenna-model.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/nr-module.h"
#include "ns3/packet-sink-helper.h"
#include "ns3/packet-sink.h"
#include "ns3/point-to-point-module.h"
#include "ns3/udp-client-server-helper.h"

using namespace ns3;

/**
 * @ingroup nr-test
 *
 * @brief A gNB PHY awake for 100 ms, dormant for 100 ms and awake again for 100 ms.
 */
class NrGnbPhyDormantTestCase : public TestCase
{
  public:
    NrGnbPhyDormantTestCase();

  private:
    void DoRun() override;

    /**
     * Count a slot with a control transmission (trace sink of NrGnbPhy::SlotCtrlStats).
     *
     * @param sfnSf the slot
     * @param scheduledUe the number of scheduled UEs
     * @param usedReg the number of used resource element groups
     * @param usedSym the number of used symbols
     * @param availableRb the number of available resource blocks
     * @param availableSym the number of available symbols
     * @param bwpId the bandwidth part ID
     * @param cellId the cell ID
     */
    void SlotCtrlStats(const SfnSf& sfnSf,
                       uint32_t scheduledUe,
                       uint32_t usedReg,
                       uint32_t usedSym,
                       uint32_t availableRb,
                       uint32_t availableSym,
                       uint16_t bwpId,
                       uint16_t cellId);

    uint32_t m_slots{0}; ///< number of slots with a control transmission
};

NrGnbPhyDormantTestCase::NrGnbPhyDormantTestCase()
    : TestCase("gNB PHY awake, dormant and awake again")
{
}

void
NrGnbPhyDormantTestCase::SlotCtrlStats(const SfnSf& /* sfnSf */,
                                       uint32_t /* scheduledUe */,
                                       uint32_t /* usedReg */,
                                       uint32_t /* usedSym */,
                                       uint32_t /* availableRb */,
                                       uint32_t /* availableSym */,
                                       uint16_t /* bwpId */,
                                       uint16_t /* cellId */)
{
    ++m_slots;
}

void
NrGnbPhyDormantTestCase::DoRun()
{
    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>();
    channelHelper->ConfigurePropagationFactory(FriisPropagationLossModel::GetTypeId());

    NodeContainer gnbNodes;
    gnbNodes.Create(1);
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(gnbNodes);

    CcBwpCreator ccBwpCreator;
    CcBwpCreator::SimpleOperationBandConf bandConf(2.8e9, 10e6, static_cast<uint8_t>(1));
    OperationBandInfo band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);
    channelHelper->AssignChannelsToBands({band});
    NetDeviceContainer gnbDevices =
        nrHelper->InstallGnbDevice(gnbNodes, CcBwpCreator::GetAllBwps({band}));

    Ptr<NrGnbPhy> gnbPhy = NrHelper::GetGnbPhy(gnbDevices.Get(0), 0);
    gnbPhy->SetAttribute("Numerology", UintegerValue(0));
    gnbPhy->TraceConnectWithoutContext("SlotCtrlStats",
                                       MakeCallback(&NrGnbPhyDormantTestCase::SlotCtrlStats, this));

    uint32_t slotsAwake = 0;
    uint64_t slotNumberAtSleep = 0;
    Simulator::Schedule(MilliSeconds(100), [&]() {
        slotsAwake = m_slots;
        slotNumberAtSleep = gnbPhy->GetCurrentSfnSf().Normalize();
        NS_TEST_ASSERT_MSG_GT(slotsAwake, 0, "no slot transmitted by the PHY before it sleeps");
        gnbPhy->SetDormant(true);
    });
    Simulator::Schedule(MilliSeconds(200), [&]() {
        NS_TEST_ASSERT_MSG_EQ(gnbPhy->IsDormant(), true, "the PHY is not dormant");
        NS_TEST_ASSERT_MSG_EQ(m_slots, slotsAwake, "slots transmitted by a dormant PHY");
        // Slots of 1 ms
        NS_TEST_ASSERT_MSG_EQ(gnbPhy->GetCurrentSfnSf().Normalize() - slotNumberAtSleep,
                              100,
                              "a dormant PHY does not count every slot");
        gnbPhy->SetDormant(false);
    });

    Simulator::Stop(MilliSeconds(300));
    Simulator::Run();
    NS_TEST_ASSERT_MSG_EQ(gnbPhy->IsDormant(), false, "the PHY is still dormant");
    // The slots of the first and last 100 ms, but for the ones at their edges
    NS_TEST_ASSERT_MSG_GT_OR_EQ(m_slots, 2 * slotsAwake - 2, "no slot after waking up");
    NS_TEST_ASSERT_MSG_LT_OR_EQ(m_slots, 2 * slotsAwake + 2, "more slots than awake time");
    Simulator::Destroy();
}

/**
 * @ingroup nr-test
 *
 * @brief A UE with a downlink UDP flow, connected to a gNB that sleeps for 100 ms three times.
 *
 * While the gNB PHY is dormant the UE receives nothing. Each time the PHY is woken up, the UE
 * is still connected, with the same RNTI and without a radio link failure, and its data
 * flows again, including the packets that waited at the gNB.
 */
class NrGnbPhyDormantServingTestCase : public TestCase
{
  public:
    /**
     * Constructor.
     *
     * @param useIdealRrc whether to use the ideal RRC protocol
     */
    NrGnbPhyDormantServingTestCase(bool useIdealRrc);

  private:
    void DoRun() override;

    /**
     * Put the gNB PHY to sleep or wake it up, and note the bytes received so far.
     *
     * @param dormant whether the PHY is dormant
     */
    void SetDormant(bool dormant);

    /**
     * Check that the UE received nothing since the PHY, now dormant, finished the slots it
     * had started.
     */
    void CheckSilent();

    /**
     * Check that the UE is connected as before the gNB slept and received data since the
     * PHY was last woken up (or since 100 ms, before it first sleeps).
     *
     * @param minBytes the least number of bytes the UE must have received
     */
    void CheckServed(uint64_t minBytes);

    /**
     * Count a radio link failure (trace sink of NrUeRrc::RadioLinkFailure).
     *
     * @param imsi the IMSI of the UE
     * @param cellId the cell of the UE
     * @param rnti the RNTI of the UE
     */
    void RadioLinkFailure(uint64_t imsi, uint16_t cellId, uint16_t rnti);

    bool m_useIdealRrc;              ///< whether to use the ideal RRC protocol
    Ptr<NrGnbPhy> m_gnbPhy;          ///< the gNB PHY
    Ptr<NrUeRrc> m_ueRrc;            ///< the RRC of the UE
    Ptr<PacketSink> m_dlSink;        ///< the downlink sink of the UE
    uint64_t m_rxAtChange{0};        ///< bytes received when the PHY last slept or woke up
    uint64_t m_rxAtSilence{0};       ///< bytes received once the dormant PHY finished its slots
    uint16_t m_rnti{0};              ///< RNTI of the UE before the gNB first sleeps
    uint32_t m_radioLinkFailures{0}; ///< number of radio link failures of the UE
};

NrGnbPhyDormantServingTestCase::NrGnbPhyDormantServingTestCase(bool useIdealRrc)
    : TestCase(std::string("UE served by a gNB that sleeps and wakes up, ") +
               (useIdealRrc ? "ideal RRC" : "real RRC")),
      m_useIdealRrc(useIdealRrc)
{
}

void
NrGnbPhyDormantServingTestCase::RadioLinkFailure(uint64_t /* imsi */,
                                                 uint16_t /* cellId */,
                                                 uint16_t /* rnti */)
{
    ++m_radioLinkFailures;
}

void
NrGnbPhyDormantServingTestCase::SetDormant(bool dormant)
{
    m_gnbPhy->SetDormant(dormant);
    m_rxAtChange = m_dlSink->GetTotalRx();
    if (dormant)
    {
        // The slots the PHY had started end within 20 ms
        Simulator::Schedule(MilliSeconds(20), [this]() { m_rxAtSilence = m_dlSink->GetTotalRx(); });
    }
}

void
NrGnbPhyDormantServingTestCase::CheckSilent()
{
    NS_TEST_ASSERT_MSG_EQ(m_gnbPhy->IsDormant(), true, "the PHY is not dormant");
    NS_TEST_ASSERT_MSG_EQ(m_dlSink->GetTotalRx(),
                          m_rxAtSilence,
                          "data received from a dormant gNB before "
                              << Simulator::Now().As(Time::MS));
}

void
NrGnbPhyDormantServingTestCase::CheckServed(uint64_t minBytes)
{
    NS_TEST_ASSERT_MSG_EQ(m_ueRrc->GetState(),
                          NrUeRrc::CONNECTED_NORMALLY,
                          "UE not connected at " << Simulator::Now().As(Time::MS));
    NS_TEST_ASSERT_MSG_EQ(m_ueRrc->GetRnti(),
                          m_rnti,
                          "UE connected again at " << Simulator::Now().As(Time::MS));
    NS_TEST_ASSERT_MSG_EQ(m_radioLinkFailures,
                          0,
                          "radio link failure before " << Simulator::Now().As(Time::MS));
    NS_TEST_ASSERT_MSG_GT_OR_EQ(m_dlSink->GetTotalRx() - m_rxAtChange,
                                minBytes,
                                "downlink data not flowing before "
                                    << Simulator::Now().As(Time::MS));
}

void
NrGnbPhyDormantServingTestCase::DoRun()
{
    Config::SetDefault("ns3::NrUePhy::EnableUplinkPowerControl", BooleanValue(false));

    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    Ptr<NrPointToPointEpcHelper> epcHelper = CreateObject<NrPointToPointEpcHelper>();
    nrHelper->SetEpcHelper(epcHelper);
    nrHelper->SetAttribute("UseIdealRrc", BooleanValue(m_useIdealRrc));
    nrHelper->SetUeAntennaTypeId(IsotropicAntennaModel::GetTypeId().GetName());
    nrHelper->SetGnbAntennaTypeId(IsotropicAntennaModel::GetTypeId().GetName());
    Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>();
    channelHelper->ConfigurePropagationFactory(FriisPropagationLossModel::GetTypeId());

    NodeContainer gnbNodes;
    gnbNodes.Create(1);
    NodeContainer ueNodes;
    ueNodes.Create(1);
    Ptr<ListPositionAllocator> positionAlloc = CreateObject<ListPositionAllocator>();
    positionAlloc->Add(Vector(0, 0, 0));
    positionAlloc->Add(Vector(100, 0, 0));
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.SetPositionAllocator(positionAlloc);
    mobility.Install(gnbNodes);
    mobility.Install(ueNodes);

    CcBwpCreator ccBwpCreator;
    CcBwpCreator::SimpleOperationBandConf bandConf(2.8e9, 10e6, static_cast<uint8_t>(1));
    OperationBandInfo band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);
    channelHelper->AssignChannelsToBands({band});
    BandwidthPartInfoPtrVector allBwps = CcBwpCreator::GetAllBwps({band});
    NetDeviceContainer gnbDevices = nrHelper->InstallGnbDevice(gnbNodes, allBwps);
    NetDeviceContainer ueDevices = nrHelper->InstallUeDevice(ueNodes, allBwps);
    nrHelper->AssignStreams({.gnbDevs = gnbDevices, .ueDevs = ueDevices});
    m_gnbPhy = NrHelper::GetGnbPhy(gnbDevices.Get(0), 0);
    m_ueRrc = ueDevices.Get(0)->GetObject<NrUeNetDevice>()->GetRrc();
    m_ueRrc->TraceConnectWithoutContext(
        "RadioLinkFailure",
        MakeCallback(&NrGnbPhyDormantServingTestCase::RadioLinkFailure, this));

    NodeContainer remoteHostContainer;
    remoteHostContainer.Create(1);
    Ptr<Node> remoteHost = remoteHostContainer.Get(0);
    InternetStackHelper internet;
    internet.Install(remoteHostContainer);
    PointToPointHelper p2ph;
    p2ph.SetDeviceAttribute("DataRate", DataRateValue(DataRate("100Gb/s")));
    p2ph.SetChannelAttribute("Delay", TimeValue(MilliSeconds(1)));
    NetDeviceContainer internetDevices = p2ph.Install(epcHelper->GetPgwNode(), remoteHost);
    Ipv4AddressHelper ipv4h;
    ipv4h.SetBase("1.0.0.0", "255.0.0.0");
    ipv4h.Assign(internetDevices);
    Ipv4StaticRoutingHelper ipv4RoutingHelper;
    ipv4RoutingHelper.GetStaticRouting(remoteHost->GetObject<Ipv4>())
        ->AddNetworkRouteTo(Ipv4Address("7.0.0.0"), Ipv4Mask("255.0.0.0"), 1);
    internet.Install(ueNodes);
    Ipv4InterfaceContainer ueIpIfaces = epcHelper->AssignUeIpv4Address(ueDevices);
    nrHelper->AttachToGnb(ueDevices.Get(0), gnbDevices.Get(0));

    uint16_t dlPort = 10000;
    UdpClientHelper dlClientHelper(ueIpIfaces.GetAddress(0), dlPort);
    dlClientHelper.SetAttribute("Interval", TimeValue(MilliSeconds(5)));
    dlClientHelper.SetAttribute("MaxPackets", UintegerValue(1000000));
    dlClientHelper.SetAttribute("PacketSize", UintegerValue(100));
    ApplicationContainer clientApps = dlClientHelper.Install(remoteHost);
    PacketSinkHelper dlPacketSinkHelper("ns3::UdpSocketFactory",
                                        InetSocketAddress(Ipv4Address::GetAny(), dlPort));
    ApplicationContainer sinkApps = dlPacketSinkHelper.Install(ueNodes.Get(0));
    m_dlSink = sinkApps.Get(0)->GetObject<PacketSink>();
    clientApps.Start(MilliSeconds(50));
    sinkApps.Start(MilliSeconds(40));

    // Awake until 300 ms, then three times dormant for 100 ms and awake for 200 ms
    Simulator::Schedule(MilliSeconds(100), [this]() { m_rxAtChange = m_dlSink->GetTotalRx(); });
    // The flow is of 100 bytes every 5 ms: 4000 bytes in 200 ms
    Simulator::Schedule(MilliSeconds(299), [this]() {
        m_rnti = m_ueRrc->GetRnti();
        CheckServed(3500);
    });
    for (uint32_t cycle = 0; cycle < 3; ++cycle)
    {
        Time start = MilliSeconds(300 + 300 * cycle);
        Simulator::Schedule(start, &NrGnbPhyDormantServingTestCase::SetDormant, this, true);
        Simulator::Schedule(start + MilliSeconds(99),
                            &NrGnbPhyDormantServingTestCase::CheckSilent,
                            this);
        Simulator::Schedule(start + MilliSeconds(100),
                            &NrGnbPhyDormantServingTestCase::SetDormant,
                            this,
                            false);
        // The packets of 200 ms and the ones that waited at the gNB for
        // the 100 ms before: 6000 bytes, but for a few packets
        Simulator::Schedule(start + MilliSeconds(299),
                            &NrGnbPhyDormantServingTestCase::CheckServed,
                            this,
                            5500);
    }

    Simulator::Stop(MilliSeconds(1200));
    Simulator::Run();
    Simulator::Destroy();
    m_gnbPhy = nullptr;
    m_ueRrc = nullptr;
    m_dlSink = nullptr;
    Config::Reset();
}

/**
 * @ingroup nr-test
 *
 * @brief Test suite of the dormant mode of the gNB PHY.
 */
class NrGnbPhyDormantTestSuite : public TestSuite
{
  public:
    NrGnbPhyDormantTestSuite();
};

NrGnbPhyDormantTestSuite::NrGnbPhyDormantTestSuite()
    : TestSuite("nr-gnb-phy-dormant", Type::UNIT)
{
    AddTestCase(new NrGnbPhyDormantTestCase(), Duration::QUICK);
    AddTestCase(new NrGnbPhyDormantServingTestCase(true), Duration::QUICK);
    AddTestCase(new NrGnbPhyDormantServingTestCase(false), Duration::QUICK);
}

/**
 * @ingroup nr-test
 * Static variable for test initialization.
 */
static NrGnbPhyDormantTestSuite g_nrGnbPhyDormantTestSuiteInstance;
