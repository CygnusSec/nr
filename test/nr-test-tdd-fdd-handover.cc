// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only and NIST-Software

/**
 * @ingroup test
 * @file nr-test-tdd-fdd-handover.cc
 *
 * @brief Test suite `nr-tdd-fdd-handover`: X2 handover of a UE from a TDD cell to an FDD cell on
 * another band, and back. gNB 1 has one TDD bandwidth part; gNB 2 has a DL and a UL bandwidth
 * part (an FDD pair) and serves a DL and a UL QoS flow on different bandwidth parts. The UE has a
 * bandwidth part on each of the three carriers. The test checks that both handovers complete and
 * that DL and UL packets are delivered in each of the three phases (before the first handover,
 * on the FDD cell, and back on the TDD cell).
 */

#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/isotropic-antenna-model.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/nr-module.h"
#include "ns3/packet-sink-helper.h"
#include "ns3/udp-client-server-helper.h"

#include <array>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("NrTddFddHandoverTest");

/**
 * @ingroup nr-test
 *
 * @brief Handover from a TDD cell to an FDD cell and back, with DL and UL traffic.
 *
 * The UE bandwidth parts are, in order: the TDD carrier of gNB 1, the DL
 * carrier of gNB 2 and the UL carrier of gNB 2, so the UE's bandwidth part
 * indices follow neither gNB's carrier numbering. gNB 2 maps the DL flow's
 * 5QI to its DL bandwidth part and the UL flow's 5QI to its UL bandwidth
 * part; gNB 1 maps neither. The DL flow is dense enough that DL HARQ
 * feedback is pending at the UE when the handover back is commanded.
 */
class NrTddFddHandoverTestCase : public TestCase
{
  public:
    /**
     * @brief Constructor.
     * @param useIdealRrc whether to use the ideal RRC protocol
     */
    explicit NrTddFddHandoverTestCase(bool useIdealRrc);

  private:
    void DoRun() override;

    /**
     * @brief Record a handover completed at the UE.
     * @param imsi the UE IMSI
     * @param cellId the cell the UE handed over to
     * @param rnti the UE RNTI in the target cell
     */
    void HandoverEndOk(uint64_t imsi, uint16_t cellId, uint16_t rnti);

    /**
     * @brief Record a handover failed at the UE.
     * @param imsi the UE IMSI
     * @param cellId the cell ID
     * @param rnti the UE RNTI
     */
    void HandoverEndError(uint64_t imsi, uint16_t cellId, uint16_t rnti);

    /**
     * @brief Get the phase of the run at the current time.
     * @return 0 before the first handover completes, 1 until the second
     *         completes, 2 afterwards
     */
    uint32_t GetPhase() const;

    /**
     * @brief Count a packet sent by a client application.
     * @param direction 0 for DL, 1 for UL
     * @param packet the packet
     */
    void Sent(uint32_t direction, Ptr<const Packet> packet);

    /**
     * @brief Count a packet received by a sink application.
     * @param direction 0 for DL, 1 for UL
     * @param packet the packet
     * @param from the sender address
     */
    void Received(uint32_t direction, Ptr<const Packet> packet, const Address& from);

    bool m_useIdealRrc;                   ///< whether to use the ideal RRC protocol
    std::vector<uint16_t> m_handoverCell; ///< target cell of each completed handover
    uint32_t m_handoverErrors{0};         ///< number of failed handovers
    /// Packets sent per direction (DL, UL) and phase
    std::array<std::array<uint32_t, 3>, 2> m_sent{};
    /// Packets received per direction (DL, UL) and phase
    std::array<std::array<uint32_t, 3>, 2> m_received{};
};

NrTddFddHandoverTestCase::NrTddFddHandoverTestCase(bool useIdealRrc)
    : TestCase(std::string("TDD to FDD handover and back, ") +
               (useIdealRrc ? "ideal RRC" : "real RRC")),
      m_useIdealRrc(useIdealRrc)
{
}

void
NrTddFddHandoverTestCase::HandoverEndOk(uint64_t imsi, uint16_t cellId, uint16_t rnti)
{
    NS_LOG_INFO("HandoverEndOk: IMSI " << imsi << " cell " << cellId << " RNTI " << rnti);
    m_handoverCell.push_back(cellId);
}

void
NrTddFddHandoverTestCase::HandoverEndError(uint64_t imsi, uint16_t cellId, uint16_t rnti)
{
    NS_LOG_INFO("HandoverEndError: IMSI " << imsi << " cell " << cellId << " RNTI " << rnti);
    ++m_handoverErrors;
}

uint32_t
NrTddFddHandoverTestCase::GetPhase() const
{
    return std::min<uint32_t>(m_handoverCell.size(), 2);
}

void
NrTddFddHandoverTestCase::Sent(uint32_t direction, Ptr<const Packet> packet)
{
    ++m_sent.at(direction).at(GetPhase());
}

void
NrTddFddHandoverTestCase::Received(uint32_t direction,
                                   Ptr<const Packet> packet,
                                   const Address& from)
{
    ++m_received.at(direction).at(GetPhase());
}

void
NrTddFddHandoverTestCase::DoRun()
{
    uint32_t previousSeed = RngSeedManager::GetSeed();
    uint64_t previousRun = RngSeedManager::GetRun();
    Config::Reset();
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    Config::SetDefault("ns3::NrGnbPhy::TxPower", DoubleValue(30));
    Config::SetDefault("ns3::NrUePhy::TxPower", DoubleValue(23));
    Config::SetDefault("ns3::NrUePhy::EnableUplinkPowerControl", BooleanValue(false));
    Config::SetDefault("ns3::NrGnbRrc::QosFlowToRlcMapping", EnumValue(NrGnbRrc::RLC_UM_ALWAYS));

    NodeContainer gnbNodes;
    gnbNodes.Create(2);
    NodeContainer ueNodes;
    ueNodes.Create(1);

    auto gnbPositions = CreateObject<ListPositionAllocator>();
    gnbPositions->Add(Vector(0, 0, 10));
    gnbPositions->Add(Vector(200, 0, 10));
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.SetPositionAllocator(gnbPositions);
    mobility.Install(gnbNodes);
    auto uePositions = CreateObject<ListPositionAllocator>();
    uePositions->Add(Vector(100, 0, 1.5));
    mobility.SetPositionAllocator(uePositions);
    mobility.Install(ueNodes);

    auto epcHelper = CreateObject<NrPointToPointEpcHelper>();
    auto nrHelper = CreateObject<NrHelper>();
    nrHelper->SetEpcHelper(epcHelper);
    nrHelper->SetAttribute("UseIdealRrc", BooleanValue(m_useIdealRrc));
    nrHelper->SetHandoverAlgorithmType("ns3::NrNoOpHandoverAlgorithm");
    nrHelper->SetUeAntennaTypeId(IsotropicAntennaModel::GetTypeId().GetName());
    nrHelper->SetGnbAntennaTypeId(IsotropicAntennaModel::GetTypeId().GetName());

    // gNB 1: one TDD bandwidth part
    CcBwpCreator ccBwpCreator;
    auto tddChannelHelper = CreateObject<NrChannelHelper>();
    tddChannelHelper->ConfigurePropagationFactory(FriisPropagationLossModel::GetTypeId());
    CcBwpCreator::SimpleOperationBandConf tddBandConf(3.5e9, 20e6, 1);
    OperationBandInfo tddBand = ccBwpCreator.CreateOperationBandContiguousCc(tddBandConf);
    tddChannelHelper->AssignChannelsToBands({tddBand});
    BandwidthPartInfoPtrVector tddBwps = CcBwpCreator::GetAllBwps({tddBand});

    // gNB 2: a DL and a UL bandwidth part on another band
    auto fddChannelHelper = CreateObject<NrChannelHelper>();
    fddChannelHelper->ConfigurePropagationFactory(FriisPropagationLossModel::GetTypeId());
    CcBwpCreator::SimpleOperationBandConf fddBandConf(2.0e9, 20e6, 1);
    fddBandConf.m_numBwp = 2;
    OperationBandInfo fddBand = ccBwpCreator.CreateOperationBandContiguousCc(fddBandConf);
    fddChannelHelper->AssignChannelsToBands({fddBand});
    BandwidthPartInfoPtrVector fddBwps = CcBwpCreator::GetAllBwps({fddBand});

    NetDeviceContainer gnbDevs = nrHelper->InstallGnbDevice(gnbNodes.Get(0), tddBwps);
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("NGBR_LOW_LAT_EMBB", UintegerValue(0));
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("NGBR_VIDEO_TCP_DEFAULT", UintegerValue(1));
    gnbDevs.Add(nrHelper->InstallGnbDevice(gnbNodes.Get(1), fddBwps));
    Ptr<NetDevice> tddGnbDev = gnbDevs.Get(0);
    Ptr<NetDevice> fddGnbDev = gnbDevs.Get(1);

    NrHelper::GetGnbPhy(tddGnbDev, 0)->SetAttribute("Numerology", UintegerValue(1));
    auto fddDlPhy = NrHelper::GetGnbPhy(fddGnbDev, 0);
    auto fddUlPhy = NrHelper::GetGnbPhy(fddGnbDev, 1);
    for (auto phy : {fddDlPhy, fddUlPhy})
    {
        phy->SetAttribute("Numerology", UintegerValue(0));
    }
    fddDlPhy->SetAttribute("Pattern", StringValue("DL|DL|DL|DL|DL|DL|DL|DL|DL|DL|"));
    fddUlPhy->SetAttribute("Pattern", StringValue("UL|UL|UL|UL|UL|UL|UL|UL|UL|UL|"));

    NetDeviceContainer ueDevs =
        nrHelper->InstallUeDevice(ueNodes.Get(0), {tddBwps.front(), fddBwps.at(0), fddBwps.at(1)});

    auto [remoteHost, remoteHostAddr] = epcHelper->SetupRemoteHost("100Gb/s", 2500, Seconds(0));
    InternetStackHelper internet;
    internet.Install(ueNodes);
    Ipv4InterfaceContainer ueIpIfaces = epcHelper->AssignUeIpv4Address(ueDevs);

    nrHelper->AddX2Interface(gnbNodes);
    nrHelper->AttachToGnb(ueDevs.Get(0), tddGnbDev);
    nrHelper->HandoverRequest(Seconds(1), ueDevs.Get(0), tddGnbDev, fddGnbDev);
    nrHelper->HandoverRequest(Seconds(2), ueDevs.Get(0), fddGnbDev, tddGnbDev);

    auto ueRrc = ueDevs.Get(0)->GetObject<NrUeNetDevice>()->GetRrc();
    ueRrc->TraceConnectWithoutContext("HandoverEndOk",
                                      MakeCallback(&NrTddFddHandoverTestCase::HandoverEndOk, this));
    ueRrc->TraceConnectWithoutContext(
        "HandoverEndError",
        MakeCallback(&NrTddFddHandoverTestCase::HandoverEndError, this));

    // A DL packet every slot of gNB 2, so that DL HARQ feedback is pending at
    // the UE whenever the handover back is commanded
    const uint16_t dlPort = 1000;
    const uint16_t ulPort = 2000;
    UdpClientHelper dlClient(ueIpIfaces.GetAddress(0), dlPort);
    dlClient.SetAttribute("Interval", TimeValue(MilliSeconds(1)));
    dlClient.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF));
    dlClient.SetAttribute("PacketSize", UintegerValue(100));
    ApplicationContainer clientApps = dlClient.Install(remoteHost);
    UdpClientHelper ulClient(remoteHostAddr, ulPort);
    ulClient.SetAttribute("Interval", TimeValue(MilliSeconds(10)));
    ulClient.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF));
    ulClient.SetAttribute("PacketSize", UintegerValue(100));
    clientApps.Add(ulClient.Install(ueNodes.Get(0)));

    PacketSinkHelper dlSink("ns3::UdpSocketFactory",
                            InetSocketAddress(Ipv4Address::GetAny(), dlPort));
    ApplicationContainer sinkApps = dlSink.Install(ueNodes.Get(0));
    PacketSinkHelper ulSink("ns3::UdpSocketFactory",
                            InetSocketAddress(Ipv4Address::GetAny(), ulPort));
    sinkApps.Add(ulSink.Install(remoteHost));

    for (uint32_t direction = 0; direction < 2; ++direction)
    {
        clientApps.Get(direction)->TraceConnectWithoutContext(
            "Tx",
            MakeCallback(&NrTddFddHandoverTestCase::Sent, this).Bind(direction));
        sinkApps.Get(direction)->TraceConnectWithoutContext(
            "Rx",
            MakeCallback(&NrTddFddHandoverTestCase::Received, this).Bind(direction));
    }

    NrQosFlow dlQosFlow(NrQosFlow::NGBR_LOW_LAT_EMBB);
    auto dlRule = Create<NrQosRule>();
    NrQosRule::PacketFilter dlFilter;
    dlFilter.localPortStart = dlPort;
    dlFilter.localPortEnd = dlPort;
    dlRule->Add(dlFilter);
    nrHelper->ActivateDedicatedQosFlow(ueDevs.Get(0), dlQosFlow, dlRule);

    NrQosFlow ulQosFlow(NrQosFlow::NGBR_VIDEO_TCP_DEFAULT);
    auto ulRule = Create<NrQosRule>();
    NrQosRule::PacketFilter ulFilter;
    ulFilter.remotePortStart = ulPort;
    ulFilter.remotePortEnd = ulPort;
    ulFilter.direction = NrQosRule::UPLINK;
    ulRule->Add(ulFilter);
    nrHelper->ActivateDedicatedQosFlow(ueDevs.Get(0), ulQosFlow, ulRule);

    sinkApps.Start(Seconds(0));
    clientApps.Start(MilliSeconds(300));
    clientApps.Stop(MilliSeconds(2800));

    nrHelper->AssignStreams({.assignEpc = true,
                             .remoteHostNodes = NodeContainer(remoteHost),
                             .ueNodes = ueNodes,
                             .gnbNodes = gnbNodes,
                             .gnbDevs = gnbDevs,
                             .ueDevs = ueDevs});

    const uint16_t tddCellId = tddGnbDev->GetObject<NrGnbNetDevice>()->GetCellId();
    const uint16_t fddCellId = fddGnbDev->GetObject<NrGnbNetDevice>()->GetCellId();

    Simulator::Stop(Seconds(3));
    Simulator::Run();
    Simulator::Destroy();
    Config::Reset();
    RngSeedManager::SetSeed(previousSeed);
    RngSeedManager::SetRun(previousRun);

    NS_TEST_EXPECT_MSG_EQ(m_handoverErrors, 0, "A handover failed");
    NS_TEST_ASSERT_MSG_EQ(m_handoverCell.size(), 2, "Not both handovers completed");
    NS_TEST_EXPECT_MSG_EQ(m_handoverCell.at(0), fddCellId, "Wrong target of the first handover");
    NS_TEST_EXPECT_MSG_EQ(m_handoverCell.at(1), tddCellId, "Wrong target of the second handover");

    // Losses are expected only around a handover, so each phase delivers
    // at least half of what was sent in it
    const std::array<std::string, 2> directionName{"DL", "UL"};
    const std::array<std::string, 3> phaseName{"before the first handover",
                                               "on the FDD cell",
                                               "after the handover back"};
    for (uint32_t direction = 0; direction < 2; ++direction)
    {
        for (uint32_t phase = 0; phase < 3; ++phase)
        {
            NS_LOG_INFO(directionName[direction] << " " << phaseName[phase] << ": received "
                                                 << m_received[direction][phase] << ", sent "
                                                 << m_sent[direction][phase]);
            NS_TEST_EXPECT_MSG_GT(m_sent[direction][phase], 0, "No traffic sent in the phase");
            NS_TEST_EXPECT_MSG_GT_OR_EQ(2 * m_received[direction][phase],
                                        m_sent[direction][phase],
                                        directionName[direction]
                                            << " packets lost " << phaseName[phase] << ": "
                                            << m_received[direction][phase] << " received of "
                                            << m_sent[direction][phase] << " sent");
        }
    }
}

/**
 * @ingroup nr-test
 *
 * @brief Test suite for handover between a TDD cell and an FDD cell.
 */
class NrTddFddHandoverTestSuite : public TestSuite
{
  public:
    NrTddFddHandoverTestSuite();
};

NrTddFddHandoverTestSuite::NrTddFddHandoverTestSuite()
    : TestSuite("nr-tdd-fdd-handover", Type::SYSTEM)
{
    AddTestCase(new NrTddFddHandoverTestCase(true), Duration::QUICK);
    AddTestCase(new NrTddFddHandoverTestCase(false), Duration::QUICK);
}

/**
 * @ingroup nr-test
 * Static variable for test initialization.
 */
static NrTddFddHandoverTestSuite g_nrTddFddHandoverTestSuite;
