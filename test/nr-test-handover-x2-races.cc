// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-handover-x2-races.cc
 *
 * @brief Test suite `nr-handover-x2-races`: X2 handovers whose messages race against another
 * event of the same UE. Two gNBs on one carrier, one UE with a downlink UDP flow, and handovers
 * requested explicitly (no handover algorithm):
 *
 * - quick return: the UE is handed back and forth, each handover requested as soon as the
 *   previous one ends, so a cell prepares a context for a UE it has just served;
 * - unanswered preparation: the answer of the target to the HANDOVER REQUEST is lost, or
 *   arrives after `HandoverPreparationTimeoutDuration` (TRELOCprep).
 */

#include "ns3/core-module.h"
#include "ns3/error-model.h"
#include "ns3/internet-module.h"
#include "ns3/isotropic-antenna-model.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/nr-module.h"
#include "ns3/packet-sink-helper.h"
#include "ns3/packet-sink.h"
#include "ns3/point-to-point-module.h"
#include "ns3/ppp-header.h"
#include "ns3/udp-client-server-helper.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("NrHandoverX2RacesTest");

/**
 * @ingroup nr-test
 *
 * @brief Scenario shared by the test cases: two gNBs 6 km apart on one carrier, connected by
 * X2, and one UE with a downlink UDP flow, attached to the first gNB.
 */
class NrHandoverX2RacesTestCase : public TestCase
{
  public:
    /**
     * Constructor.
     *
     * @param name the test case name
     * @param useIdealRrc whether to use the ideal RRC protocol
     */
    NrHandoverX2RacesTestCase(const std::string& name, bool useIdealRrc);

  protected:
    /**
     * Build the scenario.
     *
     * @param x2LinkDelay the delay of the X2 link
     */
    void CreateScenario(Time x2LinkDelay);

    /**
     * Run the simulation and restore the global state.
     *
     * @param stopTime the simulation stop time
     */
    void RunScenario(Time stopTime);

    /**
     * Move the UE next to a gNB.
     *
     * @param gnbIndex the index of the gNB
     */
    void MoveUeTo(uint32_t gnbIndex);

    /**
     * Request the handover of the UE from one gNB to the other.
     *
     * @param sourceIndex the index of the source gNB
     */
    void RequestHandover(uint32_t sourceIndex);

    /**
     * Install an error model on what a gNB receives from the other over X2.
     *
     * @param gnbIndex the index of the receiving gNB
     * @param errorModel the error model
     */
    void InstallX2ErrorModel(uint32_t gnbIndex, Ptr<ErrorModel> errorModel);

    /**
     * Check that the UE and its serving gNB are both connected normally.
     *
     * @param gnbIndex the index of the gNB expected to serve the UE
     */
    void CheckConnected(uint32_t gnbIndex);

    /**
     * Check the number of UE contexts of a gNB.
     *
     * @param gnbIndex the index of the gNB
     * @param expected the expected number of contexts
     */
    void CheckContextCount(uint32_t gnbIndex, std::size_t expected);

    /**
     * Check that downlink data reached the UE since the previous call (or the start).
     */
    void CheckDataFlowing();

    /**
     * @param gnbIndex the index of a gNB
     * @return the RRC of the gNB
     */
    Ptr<NrGnbRrc> GetGnbRrc(uint32_t gnbIndex) const;

    /**
     * @return the RRC of the UE
     */
    Ptr<NrUeRrc> GetUeRrc() const;

    /**
     * Count a successful handover (trace sink of NrGnbRrc::HandoverEndOk).
     *
     * @param context the trace context
     * @param imsi the IMSI of the UE
     * @param cellId the target cell
     * @param rnti the RNTI of the UE in the target cell
     */
    virtual void HandoverEndOk(std::string context, uint64_t imsi, uint16_t cellId, uint16_t rnti);

    /**
     * Count a handover preparation timeout (trace sink of
     * NrGnbRrc::HandoverFailurePreparation).
     *
     * @param context the trace context
     * @param imsi the IMSI of the UE
     * @param rnti the RNTI of the UE in the source cell
     * @param cellId the source cell
     */
    void HandoverFailurePreparation(std::string context,
                                    uint64_t imsi,
                                    uint16_t rnti,
                                    uint16_t cellId);

    /**
     * Count a handover joining timeout (trace sink of NrGnbRrc::HandoverFailureJoining).
     *
     * @param context the trace context
     * @param imsi the IMSI of the UE
     * @param rnti the RNTI of the UE in the target cell
     * @param cellId the target cell
     */
    void HandoverFailureJoining(std::string context, uint64_t imsi, uint16_t rnti, uint16_t cellId);

    bool m_useIdealRrc;                   ///< whether to use the ideal RRC protocol
    Ptr<NrHelper> m_nrHelper;             ///< the NR helper
    NodeContainer m_gnbNodes;             ///< the gNB nodes
    NetDeviceContainer m_gnbDevices;      ///< the gNB devices
    Ptr<NetDevice> m_ueDevice;            ///< the UE device
    Ptr<PacketSink> m_dlSink;             ///< the downlink sink of the UE
    uint64_t m_lastRx{0};                 ///< downlink bytes at the last CheckDataFlowing()
    uint32_t m_handoverEndOk{0};          ///< number of successful handovers
    uint32_t m_preparationFailures{0};    ///< number of handover preparation timeouts
    uint32_t m_joiningFailures{0};        ///< number of handover joining timeouts
    uint16_t m_preparationFailureCell{0}; ///< source cell of the last preparation timeout
    uint32_t m_previousSeed{1};           ///< RNG seed to restore
    uint64_t m_previousRun{1};            ///< RNG run to restore
};

NrHandoverX2RacesTestCase::NrHandoverX2RacesTestCase(const std::string& name, bool useIdealRrc)
    : TestCase(name + (useIdealRrc ? ", ideal RRC" : ", real RRC")),
      m_useIdealRrc(useIdealRrc)
{
}

Ptr<NrGnbRrc>
NrHandoverX2RacesTestCase::GetGnbRrc(uint32_t gnbIndex) const
{
    return m_gnbDevices.Get(gnbIndex)->GetObject<NrGnbNetDevice>()->GetRrc();
}

Ptr<NrUeRrc>
NrHandoverX2RacesTestCase::GetUeRrc() const
{
    return m_ueDevice->GetObject<NrUeNetDevice>()->GetRrc();
}

void
NrHandoverX2RacesTestCase::CreateScenario(Time x2LinkDelay)
{
    m_previousSeed = RngSeedManager::GetSeed();
    m_previousRun = RngSeedManager::GetRun();
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    Config::SetDefault("ns3::NrGnbPhy::TxPower", DoubleValue(30));
    Config::SetDefault("ns3::NrUePhy::TxPower", DoubleValue(23));
    Config::SetDefault("ns3::NrUePhy::EnableUplinkPowerControl", BooleanValue(false));

    m_nrHelper = CreateObject<NrHelper>();
    Ptr<NrPointToPointEpcHelper> epcHelper = CreateObject<NrPointToPointEpcHelper>();
    epcHelper->SetAttribute("X2LinkDelay", TimeValue(x2LinkDelay));
    m_nrHelper->SetEpcHelper(epcHelper);
    m_nrHelper->SetAttribute("UseIdealRrc", BooleanValue(m_useIdealRrc));
    m_nrHelper->SetHandoverAlgorithmType("ns3::NrNoOpHandoverAlgorithm");

    m_gnbNodes.Create(2);
    NodeContainer ueNodes;
    ueNodes.Create(1);

    // The gNBs are far apart and the UE is moved next to the one it is handed
    // over to, so that neither cell interferes with the other.
    Ptr<ListPositionAllocator> positionAlloc = CreateObject<ListPositionAllocator>();
    positionAlloc->Add(Vector(0, 0, 0));
    positionAlloc->Add(Vector(6000, 0, 0));
    positionAlloc->Add(Vector(0, 100, 0));
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.SetPositionAllocator(positionAlloc);
    mobility.Install(m_gnbNodes);
    mobility.Install(ueNodes);

    m_nrHelper->SetUeAntennaTypeId(IsotropicAntennaModel::GetTypeId().GetName());
    m_nrHelper->SetGnbAntennaTypeId(IsotropicAntennaModel::GetTypeId().GetName());

    Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>();
    channelHelper->ConfigurePropagationFactory(FriisPropagationLossModel::GetTypeId());
    CcBwpCreator ccBwpCreator;
    CcBwpCreator::SimpleOperationBandConf bandConf(2.8e9, 10e6, static_cast<uint8_t>(1));
    OperationBandInfo band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);
    channelHelper->AssignChannelsToBands({band});
    BandwidthPartInfoPtrVector allBwps = CcBwpCreator::GetAllBwps({band});

    m_gnbDevices = m_nrHelper->InstallGnbDevice(m_gnbNodes, allBwps);
    NetDeviceContainer ueDevices = m_nrHelper->InstallUeDevice(ueNodes, allBwps);
    m_ueDevice = ueDevices.Get(0);
    m_nrHelper->AssignStreams({.gnbDevs = m_gnbDevices, .ueDevs = ueDevices});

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

    m_nrHelper->AttachToGnb(m_ueDevice, m_gnbDevices.Get(0));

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

    // A dedicated flow, so that each handover moves a bearer with an X2-U
    // tunnel besides the default one.
    NrQosFlow flow(NrQosFlow::NGBR_VIDEO_TCP_DEFAULT);
    Ptr<NrQosRule> rule = Create<NrQosRule>();
    NrQosRule::PacketFilter dlpf;
    dlpf.localPortStart = dlPort;
    dlpf.localPortEnd = dlPort;
    rule->Add(dlpf);
    m_nrHelper->ActivateDedicatedQosFlow(m_ueDevice, flow, rule);

    m_nrHelper->AddX2Interface(m_gnbNodes);

    Config::Connect("/NodeList/*/DeviceList/*/$ns3::NrGnbNetDevice/NrGnbRrc/HandoverEndOk",
                    MakeCallback(&NrHandoverX2RacesTestCase::HandoverEndOk, this));
    Config::Connect(
        "/NodeList/*/DeviceList/*/$ns3::NrGnbNetDevice/NrGnbRrc/HandoverFailurePreparation",
        MakeCallback(&NrHandoverX2RacesTestCase::HandoverFailurePreparation, this));
    Config::Connect("/NodeList/*/DeviceList/*/$ns3::NrGnbNetDevice/NrGnbRrc/HandoverFailureJoining",
                    MakeCallback(&NrHandoverX2RacesTestCase::HandoverFailureJoining, this));
}

void
NrHandoverX2RacesTestCase::RunScenario(Time stopTime)
{
    Simulator::Stop(stopTime);
    Simulator::Run();
    Simulator::Destroy();

    m_nrHelper = nullptr;
    m_ueDevice = nullptr;
    m_dlSink = nullptr;
    m_gnbDevices = NetDeviceContainer();
    m_gnbNodes = NodeContainer();
    Config::Reset();
    RngSeedManager::SetSeed(m_previousSeed);
    RngSeedManager::SetRun(m_previousRun);
}

void
NrHandoverX2RacesTestCase::MoveUeTo(uint32_t gnbIndex)
{
    Vector position = m_gnbNodes.Get(gnbIndex)->GetObject<MobilityModel>()->GetPosition();
    position.y += 100;
    m_ueDevice->GetNode()->GetObject<MobilityModel>()->SetPosition(position);
}

void
NrHandoverX2RacesTestCase::RequestHandover(uint32_t sourceIndex)
{
    m_nrHelper->HandoverRequest(Seconds(0),
                                m_ueDevice,
                                m_gnbDevices.Get(sourceIndex),
                                m_gnbDevices.Get(1 - sourceIndex));
}

void
NrHandoverX2RacesTestCase::InstallX2ErrorModel(uint32_t gnbIndex, Ptr<ErrorModel> errorModel)
{
    // The X2 device of the gNB is its point-to-point device to the other gNB
    Ptr<Node> receiver = m_gnbNodes.Get(gnbIndex);
    bool found = false;
    for (uint32_t i = 0; i < receiver->GetNDevices(); ++i)
    {
        auto p2pDevice = DynamicCast<PointToPointNetDevice>(receiver->GetDevice(i));
        if (!p2pDevice)
        {
            continue;
        }
        Ptr<Channel> channel = p2pDevice->GetChannel();
        for (std::size_t j = 0; j < channel->GetNDevices(); ++j)
        {
            if (channel->GetDevice(j)->GetNode() == m_gnbNodes.Get(1 - gnbIndex))
            {
                p2pDevice->SetReceiveErrorModel(errorModel);
                found = true;
            }
        }
    }
    NS_TEST_ASSERT_MSG_EQ(found, true, "X2 device of gNB " << gnbIndex << " not found");
}

void
NrHandoverX2RacesTestCase::CheckConnected(uint32_t gnbIndex)
{
    Ptr<NrUeRrc> ueRrc = GetUeRrc();
    Ptr<NrGnbRrc> gnbRrc = GetGnbRrc(gnbIndex);
    uint16_t cellId = m_gnbDevices.Get(gnbIndex)->GetObject<NrGnbNetDevice>()->GetCellId();
    NS_TEST_ASSERT_MSG_EQ(ueRrc->GetState(),
                          NrUeRrc::CONNECTED_NORMALLY,
                          "UE not connected at " << Simulator::Now().As(Time::MS));
    NS_TEST_ASSERT_MSG_EQ(ueRrc->GetCellId(),
                          cellId,
                          "UE in an unexpected cell at " << Simulator::Now().As(Time::MS));
    NS_TEST_ASSERT_MSG_EQ(gnbRrc->HasUeManager(ueRrc->GetRnti()),
                          true,
                          "no UE context at gNB " << gnbIndex << " at "
                                                  << Simulator::Now().As(Time::MS));
    if (!gnbRrc->HasUeManager(ueRrc->GetRnti()))
    {
        return;
    }
    NS_TEST_ASSERT_MSG_EQ(gnbRrc->GetUeManager(ueRrc->GetRnti())->GetState(),
                          NrUeManager::CONNECTED_NORMALLY,
                          "UE context not connected normally at " << Simulator::Now().As(Time::MS));
}

void
NrHandoverX2RacesTestCase::CheckContextCount(uint32_t gnbIndex, std::size_t expected)
{
    NS_TEST_ASSERT_MSG_EQ(GetGnbRrc(gnbIndex)->GetUeMap().size(),
                          expected,
                          "unexpected number of UE contexts at gNB "
                              << gnbIndex << " at " << Simulator::Now().As(Time::MS));
}

void
NrHandoverX2RacesTestCase::CheckDataFlowing()
{
    uint64_t rx = m_dlSink->GetTotalRx();
    // Half of what a flow of 100 bytes per 5 ms delivers in 100 ms
    NS_TEST_ASSERT_MSG_GT_OR_EQ(rx - m_lastRx,
                                1000,
                                "downlink data not flowing before "
                                    << Simulator::Now().As(Time::MS));
    m_lastRx = rx;
}

void
NrHandoverX2RacesTestCase::HandoverEndOk(std::string /* context */,
                                         uint64_t /* imsi */,
                                         uint16_t /* cellId */,
                                         uint16_t /* rnti */)
{
    ++m_handoverEndOk;
}

void
NrHandoverX2RacesTestCase::HandoverFailurePreparation(std::string /* context */,
                                                      uint64_t /* imsi */,
                                                      uint16_t /* rnti */,
                                                      uint16_t cellId)
{
    ++m_preparationFailures;
    m_preparationFailureCell = cellId;
}

void
NrHandoverX2RacesTestCase::HandoverFailureJoining(std::string /* context */,
                                                  uint64_t /* imsi */,
                                                  uint16_t /* rnti */,
                                                  uint16_t /* cellId */)
{
    ++m_joiningFailures;
}

/**
 * @ingroup nr-test
 *
 * @brief Error model that drops one X2 UE CONTEXT RELEASE message, and nothing else.
 */
class NrX2UeContextReleaseDropModel : public ErrorModel
{
  public:
    /**
     * Drop the n-th UE CONTEXT RELEASE received from now on.
     *
     * @param n the number of the message to drop, from 1
     */
    void DropNth(uint32_t n);

  private:
    bool DoCorrupt(Ptr<Packet> p) override;
    void DoReset() override;

    uint32_t m_countdown{0}; ///< UE CONTEXT RELEASE messages until the one to drop
};

void
NrX2UeContextReleaseDropModel::DropNth(uint32_t n)
{
    m_countdown = n;
}

bool
NrX2UeContextReleaseDropModel::DoCorrupt(Ptr<Packet> p)
{
    const uint16_t x2cUdpPort = 4444;
    Ptr<Packet> packet = p->Copy();
    PppHeader pppHeader;
    Ipv4Header ipv4Header;
    UdpHeader udpHeader;
    packet->RemoveHeader(pppHeader);
    packet->RemoveHeader(ipv4Header);
    if (ipv4Header.GetProtocol() != UdpL4Protocol::PROT_NUMBER)
    {
        return false;
    }
    packet->RemoveHeader(udpHeader);
    if (udpHeader.GetDestinationPort() != x2cUdpPort)
    {
        return false;
    }
    NrEpcX2Header x2Header;
    packet->RemoveHeader(x2Header);
    if (x2Header.GetProcedureCode() != NrEpcX2Header::UeContextRelease || m_countdown == 0)
    {
        return false;
    }
    return --m_countdown == 0;
}

void
NrX2UeContextReleaseDropModel::DoReset()
{
    m_countdown = 0;
}

/**
 * @ingroup nr-test
 *
 * @brief A UE handed back to the cell it has just left.
 *
 * Each handover is requested as soon as the previous one ends, so the cell the UE returns to
 * sets up the bearers of a UE whose previous context (and X2-U tunnel mapping, which the
 * returning bearers reuse) it has only just released, or not yet. The handovers must all
 * complete, each cell must end with the contexts of the UEs it serves only, and data must
 * flow after the last one.
 *
 * With a lost release, the UE CONTEXT RELEASE that ends the third handover (out of the first
 * gNB, which the UE had entered by the second handover) does not arrive: the context the UE
 * left there, with its X2-U tunnel mapping, lasts until the handover leaving timeout, and
 * the UE is handed back before that.
 */
class NrHandoverQuickReturnTestCase : public NrHandoverX2RacesTestCase
{
  public:
    /**
     * Constructor.
     *
     * @param useIdealRrc whether to use the ideal RRC protocol
     * @param x2LinkDelay the delay of the X2 link
     * @param lostRelease whether the UE CONTEXT RELEASE of the third handover is lost
     */
    NrHandoverQuickReturnTestCase(bool useIdealRrc, Time x2LinkDelay, bool lostRelease);

  private:
    void DoRun() override;
    void HandoverEndOk(std::string context, uint64_t imsi, uint16_t cellId, uint16_t rnti) override;

    /**
     * Request the handover of the UE back to the gNB it came from, as soon as its serving
     * gNB accepts one.
     */
    void HandBack();

    static constexpr uint32_t N_HANDOVERS = 6; ///< number of handovers of the UE
    Time m_x2LinkDelay;                        ///< the delay of the X2 link
    bool m_lostRelease;                        ///< whether a UE CONTEXT RELEASE is lost
};

NrHandoverQuickReturnTestCase::NrHandoverQuickReturnTestCase(bool useIdealRrc,
                                                             Time x2LinkDelay,
                                                             bool lostRelease)
    : NrHandoverX2RacesTestCase("UE handed back as soon as a handover ends, X2 delay " +
                                    std::to_string(x2LinkDelay.GetMilliSeconds()) + " ms" +
                                    (lostRelease ? ", lost UE context release" : ""),
                                useIdealRrc),
      m_x2LinkDelay(x2LinkDelay),
      m_lostRelease(lostRelease)
{
}

void
NrHandoverQuickReturnTestCase::HandoverEndOk(std::string context,
                                             uint64_t imsi,
                                             uint16_t cellId,
                                             uint16_t rnti)
{
    NrHandoverX2RacesTestCase::HandoverEndOk(context, imsi, cellId, rnti);
    if (m_handoverEndOk < N_HANDOVERS)
    {
        HandBack();
    }
}

void
NrHandoverQuickReturnTestCase::HandBack()
{
    // Odd handovers end in the second gNB, even ones in the first
    uint32_t servingIndex = m_handoverEndOk % 2;
    uint16_t rnti = GetUeRrc()->GetRnti();
    Ptr<NrGnbRrc> gnbRrc = GetGnbRrc(servingIndex);
    // A handover is only accepted once the reconfiguration that follows the
    // previous one is over.
    if (GetUeRrc()->GetState() != NrUeRrc::CONNECTED_NORMALLY || !gnbRrc->HasUeManager(rnti) ||
        gnbRrc->GetUeManager(rnti)->GetState() != NrUeManager::CONNECTED_NORMALLY)
    {
        Simulator::Schedule(MicroSeconds(100), &NrHandoverQuickReturnTestCase::HandBack, this);
        return;
    }
    MoveUeTo(1 - servingIndex);
    RequestHandover(servingIndex);
}

void
NrHandoverQuickReturnTestCase::DoRun()
{
    // Longer than the six handovers take: a context whose release is lost
    // is still there when the UE returns, and gone at the end.
    Config::SetDefault("ns3::NrGnbRrc::HandoverLeavingTimeoutDuration",
                       TimeValue(MilliSeconds(1000)));
    CreateScenario(m_x2LinkDelay);
    if (m_lostRelease)
    {
        // The first gNB receives the UE CONTEXT RELEASE of the handovers out
        // of it: the first and the third.
        Ptr<NrX2UeContextReleaseDropModel> dropRelease =
            CreateObject<NrX2UeContextReleaseDropModel>();
        dropRelease->DropNth(2);
        InstallX2ErrorModel(0, dropRelease);
    }

    Simulator::Schedule(MilliSeconds(290), &NrHandoverQuickReturnTestCase::CheckConnected, this, 0);
    Simulator::Schedule(MilliSeconds(290), &NrHandoverQuickReturnTestCase::CheckDataFlowing, this);
    Simulator::Schedule(MilliSeconds(300), [this]() {
        MoveUeTo(1);
        RequestHandover(0);
    });

    // An even number of handovers: the UE ends where it started
    Simulator::Schedule(MilliSeconds(1900), [this]() { m_lastRx = m_dlSink->GetTotalRx(); });
    Simulator::Schedule(MilliSeconds(2000), [this]() {
        NS_TEST_ASSERT_MSG_EQ(m_handoverEndOk, N_HANDOVERS, "not all handovers completed");
        CheckConnected(0);
        CheckContextCount(0, 1);
        CheckContextCount(1, 0);
        CheckDataFlowing();
    });

    RunScenario(MilliSeconds(2010));
    NS_TEST_ASSERT_MSG_EQ(m_joiningFailures, 0, "unexpected handover joining timeout");
}

/**
 * @ingroup nr-test
 *
 * @brief A handover request the target does not answer in time (TRELOCprep).
 *
 * The answer of the target is either lost (everything the source receives over X2 is dropped)
 * or late (an X2 link slower than `HandoverPreparationTimeoutDuration`). In both cases the
 * source must cancel the handover after the timeout, fire `HandoverFailurePreparation` once,
 * and keep serving the UE; the answers that arrive late (the ACK, then the preparation failure
 * the target sends when its joining timeout releases the context it prepared) must be ignored.
 * With the lost answer, a second handover requested afterwards must succeed (the context is
 * not stuck in preparation).
 */
class NrHandoverPreparationTimeoutTestCase : public NrHandoverX2RacesTestCase
{
  public:
    /**
     * Constructor.
     *
     * @param useIdealRrc whether to use the ideal RRC protocol
     * @param lateAnswer whether the answer is late (true) or lost (false)
     */
    NrHandoverPreparationTimeoutTestCase(bool useIdealRrc, bool lateAnswer);

  private:
    void DoRun() override;

    /**
     * Check the state of the context of the UE at the source gNB.
     *
     * @param expected the expected state
     */
    void CheckSourceContextState(NrUeManager::State expected);

    /**
     * Check that the handover was cancelled and the UE is still served by the source. With a
     * lost answer, stop dropping the X2 messages and request the handover again.
     */
    void CheckCancelled();

    /**
     * Check that the UE is served by the target (lost answer, second handover) or still by
     * the source (late answer).
     */
    void CheckEnd();

    bool m_lateAnswer;             ///< whether the answer of the target is late (true) or lost
    Ptr<RateErrorModel> m_dropAll; ///< drops all that the source receives over X2
};

NrHandoverPreparationTimeoutTestCase::NrHandoverPreparationTimeoutTestCase(bool useIdealRrc,
                                                                           bool lateAnswer)
    : NrHandoverX2RacesTestCase(std::string("Handover request with a ") +
                                    (lateAnswer ? "late" : "lost") + " answer",
                                useIdealRrc),
      m_lateAnswer(lateAnswer)
{
}

void
NrHandoverPreparationTimeoutTestCase::CheckSourceContextState(NrUeManager::State expected)
{
    uint16_t rnti = GetUeRrc()->GetRnti();
    NS_TEST_ASSERT_MSG_EQ(GetGnbRrc(0)->HasUeManager(rnti), true, "no UE context at the source");
    if (!GetGnbRrc(0)->HasUeManager(rnti))
    {
        return;
    }
    NS_TEST_ASSERT_MSG_EQ(GetGnbRrc(0)->GetUeManager(rnti)->GetState(),
                          expected,
                          "unexpected state of the source UE context at "
                              << Simulator::Now().As(Time::MS));
}

void
NrHandoverPreparationTimeoutTestCase::CheckCancelled()
{
    CheckConnected(0);
    CheckContextCount(0, 1);
    CheckContextCount(1, 0);
    CheckDataFlowing();
    NS_TEST_ASSERT_MSG_EQ(m_handoverEndOk, 0, "the cancelled handover was executed");
    if (!m_lateAnswer)
    {
        m_dropAll->Disable();
        MoveUeTo(1);
        RequestHandover(0);
    }
}

void
NrHandoverPreparationTimeoutTestCase::CheckEnd()
{
    if (!m_lateAnswer)
    {
        NS_TEST_ASSERT_MSG_EQ(m_handoverEndOk, 1, "handover after a cancelled one failed");
        CheckConnected(1);
        CheckContextCount(0, 0);
        CheckContextCount(1, 1);
    }
    else
    {
        CheckConnected(0);
    }
    CheckDataFlowing();
}

void
NrHandoverPreparationTimeoutTestCase::DoRun()
{
    Config::SetDefault("ns3::NrGnbRrc::HandoverPreparationTimeoutDuration",
                       TimeValue(MilliSeconds(1000)));
    // The source never learns the identity of the context prepared by the
    // target (it comes in the ACK), so its HANDOVER CANCEL names none: the
    // target releases that context at its joining timeout.
    Config::SetDefault("ns3::NrGnbRrc::HandoverJoiningTimeoutDuration",
                       TimeValue(MilliSeconds(200)));

    // Late answer: the request takes 600 ms to the target and its ACK reaches
    // the source 200 ms after the timeout, followed 200 ms later by the
    // preparation failure the target sends at its joining timeout.
    CreateScenario(m_lateAnswer ? MilliSeconds(600) : MilliSeconds(0));

    m_dropAll = CreateObject<RateErrorModel>();
    m_dropAll->SetUnit(RateErrorModel::ERROR_UNIT_PACKET);
    m_dropAll->SetRate(1.0);
    m_dropAll->Disable();
    InstallX2ErrorModel(0, m_dropAll);

    // The UE stays next to the source: the handover is only prepared.
    Simulator::Schedule(MilliSeconds(300), [this]() {
        CheckConnected(0);
        CheckDataFlowing();
        if (!m_lateAnswer)
        {
            m_dropAll->Enable();
        }
        RequestHandover(0);
    });
    Simulator::Schedule(MilliSeconds(1290),
                        &NrHandoverPreparationTimeoutTestCase::CheckSourceContextState,
                        this,
                        NrUeManager::HANDOVER_PREPARATION);
    Simulator::Schedule(MilliSeconds(1310), [this]() {
        NS_TEST_ASSERT_MSG_EQ(m_preparationFailures, 1, "no handover preparation timeout");
        NS_TEST_ASSERT_MSG_EQ(m_preparationFailureCell,
                              GetUeRrc()->GetCellId(),
                              "preparation timeout reported for another cell");
        CheckConnected(0);
        m_lastRx = m_dlSink->GetTotalRx();
    });
    // After the late answers of the target (1500 and 1700 ms)
    Simulator::Schedule(MilliSeconds(2500),
                        &NrHandoverPreparationTimeoutTestCase::CheckCancelled,
                        this);
    Simulator::Schedule(MilliSeconds(3400), [this]() { m_lastRx = m_dlSink->GetTotalRx(); });
    Simulator::Schedule(MilliSeconds(3500), &NrHandoverPreparationTimeoutTestCase::CheckEnd, this);

    RunScenario(MilliSeconds(3510));
    m_dropAll = nullptr;
    NS_TEST_ASSERT_MSG_EQ(m_preparationFailures, 1, "expected one handover preparation timeout");
    NS_TEST_ASSERT_MSG_EQ(m_joiningFailures, 1, "expected one handover joining timeout");
}

/**
 * @ingroup nr-test
 *
 * @brief Test suite of X2 handovers racing against other events of the UE.
 */
class NrHandoverX2RacesTestSuite : public TestSuite
{
  public:
    NrHandoverX2RacesTestSuite();
};

NrHandoverX2RacesTestSuite::NrHandoverX2RacesTestSuite()
    : TestSuite("nr-handover-x2-races", Type::SYSTEM)
{
    for (bool useIdealRrc : {true, false})
    {
        AddTestCase(new NrHandoverQuickReturnTestCase(useIdealRrc, MilliSeconds(0), false),
                    Duration::QUICK);
        AddTestCase(new NrHandoverQuickReturnTestCase(useIdealRrc, MilliSeconds(5), false),
                    Duration::QUICK);
        AddTestCase(new NrHandoverQuickReturnTestCase(useIdealRrc, MilliSeconds(5), true),
                    Duration::QUICK);
        AddTestCase(new NrHandoverPreparationTimeoutTestCase(useIdealRrc, false), Duration::QUICK);
        AddTestCase(new NrHandoverPreparationTimeoutTestCase(useIdealRrc, true), Duration::QUICK);
    }
}

/**
 * @ingroup nr-test
 * Static variable for test initialization.
 */
static NrHandoverX2RacesTestSuite g_nrHandoverX2RacesTestSuiteInstance;
