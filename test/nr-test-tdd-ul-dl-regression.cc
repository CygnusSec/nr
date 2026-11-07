// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "ns3/antenna-module.h"
#include "ns3/applications-module.h"
#include "ns3/config.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-helper.h"
#include "ns3/nr-mac-scheduler-tdd-direction.h"
#include "ns3/nr-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/propagation-delay-model.h"
#include "ns3/rng-seed-manager.h"
#include "ns3/simulator.h"
#include "ns3/test.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>
#include <vector>

/**
 * @file nr-test-tdd-ul-dl-regression.cc
 * @ingroup test
 *
 * @brief Regression tests of the UL and DL service of a cell with an all-flexible TDD
 * pattern, for issue #298.
 */
namespace ns3
{

namespace
{

/// Scenario of a run
struct Scenario
{
    double bandwidth{20e6};                              ///< Bandwidth, in Hz
    uint16_t numerology{1};                              ///< Numerology
    uint32_t numUes{1};                                  ///< Number of UEs
    std::string scheduler{"ns3::NrMacSchedulerOfdmaRR"}; ///< Scheduler
    uint32_t ulPacketSize{0};         ///< UL packet size, in bytes; 0 for no UL flow
    Time ulInterval{MilliSeconds(1)}; ///< UL packet interval
    uint32_t dlPacketSize{0};         ///< DL packet size, in bytes; 0 for no DL flow
    Time dlInterval{MilliSeconds(1)}; ///< DL packet interval
    Time bsrTimer{MilliSeconds(10)};  ///< RLC UM BufferStatusReportTimer
    Time duration{Seconds(1)};        ///< Duration of the traffic
    double distance{15};              ///< Distance of the UEs to the gNB, in meters
    bool propagationDelay{false};     ///< Whether the channel has a propagation delay
    uint8_t switchingGapSymbols{0};   ///< Scheduler attribute SwitchingGapSymbols
    int fixedDlMcs{-1};               ///< Fixed DL MCS, if not negative
    bool shrinkUlSymbols{true};       ///< Scheduler attribute ShrinkUlSymbols
    bool discountUlGrants{true};      ///< Scheduler attribute DiscountUlGrantsFromBsr
    std::string tddDirection{};       ///< Scheduler attribute TddDirectionType, if not empty
};

/// Observations of a run
struct Result
{
    std::vector<double> ulDelaysMs; ///< Delay of the received UL packets
    std::vector<double> dlDelaysMs; ///< Delay of the received DL packets
    uint64_t dlSent{0};             ///< DL packets expected from the flow
    uint64_t dlTbs{0};              ///< DL TBs scheduled, including retransmissions
    uint64_t dlAcks{0};             ///< DL HARQ ACKs
    uint64_t dlNacks{0};            ///< DL HARQ NACKs
    uint64_t dlLostRetx{0};         ///< DL NACKs whose process moved on without a retransmission
    uint64_t ulGrants{0};           ///< UL grants of new data and retransmissions
    uint64_t ulGrantedSymbols{0};   ///< Symbols of those grants
    uint64_t ulGrantedBytes{0};     ///< Bytes of those grants
    uint64_t dlInSrsSlot{0};        ///< DL data allocations in a slot with SRS of the same UE
    uint64_t dlOverlappingSrs{0};   ///< Those allocations overlapping the SRS symbols
};

/// Traffic start, leaving time for the UEs to connect
const Time TRAFFIC_START = MilliSeconds(400);

/**
 * @param values Samples, which get sorted.
 * @param quantile Quantile, between 0 and 1.
 * @return the quantile of the samples, or 0 without samples
 */
double
Quantile(std::vector<double> values, double quantile)
{
    if (values.empty())
    {
        return 0;
    }
    std::sort(values.begin(), values.end());
    return values[static_cast<std::size_t>(quantile * (values.size() - 1))];
}

/**
 * Create the devices of a cell with UEs close to the gNB, so that the link has no errors
 * of its own.
 *
 * @param scenario Scenario of the run.
 * @param nrHelper NR helper.
 * @param gnbNodes Output gNB node.
 * @param ueNodes Output UE nodes.
 * @param gnbDevs Output gNB device.
 * @param ueDevs Output UE devices.
 */
void
InstallCell(const Scenario& scenario,
            Ptr<NrHelper> nrHelper,
            NodeContainer& gnbNodes,
            NodeContainer& ueNodes,
            NetDeviceContainer& gnbDevs,
            NetDeviceContainer& ueDevs)
{
    // A single-beam, deterministic link
    auto beamformingHelper = CreateObject<IdealBeamformingHelper>();
    beamformingHelper->SetAttribute("BeamformingMethod",
                                    TypeIdValue(DirectPathBeamforming::GetTypeId()));
    nrHelper->SetBeamformingHelper(beamformingHelper);

    auto channelHelper = CreateObject<NrChannelHelper>();
    channelHelper->ConfigureFactories("UMa", "LOS", "ThreeGpp");
    channelHelper->SetPathlossAttribute("ShadowingEnabled", BooleanValue(false));
    CcBwpCreator ccBwpCreator;
    CcBwpCreator::SimpleOperationBandConf bandConf(3.5e9, scenario.bandwidth, 1);
    auto band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);
    channelHelper->AssignChannelsToBands({band});
    auto allBwps = CcBwpCreator::GetAllBwps({band});
    if (scenario.propagationDelay)
    {
        allBwps[0].get()->GetChannel()->SetPropagationDelayModel(
            CreateObject<ConstantSpeedPropagationDelayModel>());
    }

    // All UEs at the same distance of the gNB
    gnbNodes.Create(1);
    ueNodes.Create(scenario.numUes);
    MobilityHelper mobility;
    auto positions = CreateObject<ListPositionAllocator>();
    positions->Add(Vector(0, 0, 10));
    for (uint32_t i = 0; i < scenario.numUes; ++i)
    {
        const double angle = 2 * M_PI * i / scenario.numUes;
        positions->Add(
            Vector(scenario.distance * std::cos(angle), scenario.distance * std::sin(angle), 1.5));
    }
    mobility.SetPositionAllocator(positions);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(gnbNodes);
    mobility.Install(ueNodes);

    nrHelper->SetGnbAntennaAttribute("NumRows", UintegerValue(4));
    nrHelper->SetGnbAntennaAttribute("NumColumns", UintegerValue(4));
    nrHelper->SetGnbAntennaAttribute("AntennaElement",
                                     PointerValue(CreateObject<IsotropicAntennaModel>()));
    nrHelper->SetUeAntennaAttribute("NumRows", UintegerValue(1));
    nrHelper->SetUeAntennaAttribute("NumColumns", UintegerValue(1));
    nrHelper->SetUeAntennaAttribute("AntennaElement",
                                    PointerValue(CreateObject<IsotropicAntennaModel>()));
    nrHelper->SetGnbPhyAttribute("Numerology", UintegerValue(scenario.numerology));
    nrHelper->SetSchedulerTypeId(TypeId::LookupByName(scenario.scheduler));
    nrHelper->SetSchedulerAttribute("SwitchingGapSymbols",
                                    UintegerValue(scenario.switchingGapSymbols));
    if (scenario.fixedDlMcs >= 0)
    {
        nrHelper->SetSchedulerAttribute("FixedMcsDl", BooleanValue(true));
        nrHelper->SetSchedulerAttribute("StartingMcsDl", UintegerValue(scenario.fixedDlMcs));
    }

    gnbDevs = nrHelper->InstallGnbDevice(gnbNodes, allBwps);
    ueDevs = nrHelper->InstallUeDevice(ueNodes, allBwps);
}

/**
 * Run UDP flows between a remote host and the UEs of a cell.
 *
 * @param scenario Scenario of the run.
 * @return the observations of the run
 */
Result
RunUdpScenario(const Scenario& scenario)
{
    Config::Reset();
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    Config::SetDefault("ns3::NrGnbRrc::QosFlowToRlcMapping", EnumValue(NrGnbRrc::RLC_UM_ALWAYS));
    Config::SetDefault("ns3::NrRlcUm::BufferStatusReportTimer", TimeValue(scenario.bsrTimer));
    Config::SetDefault("ns3::NrMacSchedulerOfdma::ShrinkUlSymbols",
                       BooleanValue(scenario.shrinkUlSymbols));
    Config::SetDefault("ns3::NrMacSchedulerNs3::DiscountUlGrantsFromBsr",
                       BooleanValue(scenario.discountUlGrants));
    if (!scenario.tddDirection.empty())
    {
        Config::SetDefault("ns3::NrMacSchedulerNs3::TddDirectionType",
                           TypeIdValue(TypeId::LookupByName(scenario.tddDirection)));
    }

    auto epcHelper = CreateObject<NrPointToPointEpcHelper>();
    epcHelper->SetAttribute("S1uLinkDelay", TimeValue(MilliSeconds(0)));
    auto nrHelper = CreateObject<NrHelper>();
    nrHelper->SetEpcHelper(epcHelper);

    NodeContainer gnbNodes;
    NodeContainer ueNodes;
    NetDeviceContainer gnbDevs;
    NetDeviceContainer ueDevs;
    InstallCell(scenario, nrHelper, gnbNodes, ueNodes, gnbDevs, ueDevs);

    // Core network with a remote host behind an ideal link
    NodeContainer remoteHostContainer;
    remoteHostContainer.Create(1);
    auto remoteHost = remoteHostContainer.Get(0);
    InternetStackHelper internet;
    internet.Install(remoteHostContainer);
    internet.Install(ueNodes);
    PointToPointHelper p2ph;
    p2ph.SetDeviceAttribute("DataRate", DataRateValue(DataRate("100Gb/s")));
    p2ph.SetDeviceAttribute("Mtu", UintegerValue(2500));
    p2ph.SetChannelAttribute("Delay", TimeValue(Seconds(0)));
    auto internetDevices = p2ph.Install(epcHelper->GetPgwNode(), remoteHost);
    Ipv4AddressHelper ipv4h;
    ipv4h.SetBase("1.0.0.0", "255.0.0.0");
    auto internetIfaces = ipv4h.Assign(internetDevices);
    Ipv4StaticRoutingHelper routingHelper;
    routingHelper.GetStaticRouting(remoteHost->GetObject<Ipv4>())
        ->AddNetworkRouteTo(Ipv4Address("7.0.0.0"), Ipv4Mask("255.0.0.0"), 1);
    auto ueIfaces = epcHelper->AssignUeIpv4Address(ueDevs);
    nrHelper->AttachToClosestGnb(ueDevs, gnbDevs);

    Result result;
    const auto recordDelay = [](std::vector<double>& delays) {
        return Callback<void, Ptr<const Packet>, const Address&, const Address&>(
            [&delays](Ptr<const Packet> packet, const Address&, const Address&) {
                SeqTsHeader header;
                packet->Copy()->RemoveHeader(header);
                delays.push_back((Simulator::Now() - header.GetTs()).GetSeconds() * 1e3);
            });
    };

    // Each flow stops before the end of the simulation, so that its last packets arrive
    const Time stop = TRAFFIC_START + scenario.duration;
    uint16_t port = 1000;
    if (scenario.ulPacketSize > 0)
    {
        UdpServerHelper server(port);
        auto serverApps = server.Install(remoteHost);
        serverApps.Get(0)->TraceConnectWithoutContext("RxWithAddresses",
                                                      recordDelay(result.ulDelaysMs));
        UdpClientHelper client(internetIfaces.GetAddress(1), port);
        client.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF));
        client.SetAttribute("PacketSize", UintegerValue(scenario.ulPacketSize));
        client.SetAttribute("Interval", TimeValue(scenario.ulInterval));
        auto clientApps = client.Install(ueNodes);
        clientApps.Start(TRAFFIC_START);
        clientApps.Stop(stop);
    }
    if (scenario.dlPacketSize > 0)
    {
        for (uint32_t i = 0; i < ueNodes.GetN(); ++i)
        {
            ++port;
            UdpServerHelper server(port);
            auto serverApps = server.Install(ueNodes.Get(i));
            serverApps.Get(0)->TraceConnectWithoutContext("RxWithAddresses",
                                                          recordDelay(result.dlDelaysMs));
            UdpClientHelper client(ueIfaces.GetAddress(i), port);
            client.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF));
            client.SetAttribute("PacketSize", UintegerValue(scenario.dlPacketSize));
            client.SetAttribute("Interval", TimeValue(scenario.dlInterval));
            auto clientApps = client.Install(remoteHost);
            clientApps.Start(TRAFFIC_START);
            clientApps.Stop(stop);
        }
        result.dlSent = ueNodes.GetN() * (scenario.duration / scenario.dlInterval).GetHigh();
    }

    // DCIs arrive ahead of their slot, and a slot may get its DL DCI after its UL DCIs
    using SlotOfUe = std::pair<uint16_t, uint64_t>;
    using SymbolRange = std::pair<uint8_t, uint8_t>;
    std::map<SlotOfUe, SymbolRange> srsSymbols;
    std::map<SlotOfUe, std::vector<SymbolRange>> dlSymbols;
    for (uint32_t i = 0; i < ueDevs.GetN(); ++i)
    {
        NrHelper::GetUePhy(ueDevs.Get(i), 0)
            ->TraceConnectWithoutContext(
                "UePhyRxedCtrlMsgsTrace",
                Callback<void, SfnSf, uint16_t, uint16_t, uint8_t, Ptr<const NrControlMessage>>(
                    [&srsSymbols, &dlSymbols](SfnSf slot,
                                              uint16_t,
                                              uint16_t rnti,
                                              uint8_t,
                                              Ptr<const NrControlMessage> msg) {
                        auto dlMsg = DynamicCast<NrDlDciMessage>(ConstCast<NrControlMessage>(msg));
                        auto ulMsg = DynamicCast<NrUlDciMessage>(ConstCast<NrControlMessage>(msg));
                        if (dlMsg && dlMsg->GetDciInfoElement()->m_rnti == rnti)
                        {
                            const auto dci = dlMsg->GetDciInfoElement();
                            const auto target = slot.GetFutureSfnSf(dlMsg->GetKDelay());
                            dlSymbols[{rnti, target.GetEncoding()}].emplace_back(dci->m_symStart,
                                                                                 dci->m_symStart +
                                                                                     dci->m_numSym);
                        }
                        else if (ulMsg && ulMsg->GetDciInfoElement()->m_rnti == rnti &&
                                 ulMsg->GetDciInfoElement()->m_type == DciInfoElementTdma::SRS)
                        {
                            const auto dci = ulMsg->GetDciInfoElement();
                            const auto target = slot.GetFutureSfnSf(ulMsg->GetKDelay());
                            srsSymbols[{rnti, target.GetEncoding()}] = {dci->m_symStart,
                                                                        dci->m_symStart +
                                                                            dci->m_numSym};
                        }
                    }));
    }

    NrHelper::GetGnbMac(gnbDevs.Get(0), 0)
        ->TraceConnectWithoutContext(
            "UlScheduling",
            Callback<void, NrSchedulingCallbackInfo>([&result, stop](NrSchedulingCallbackInfo i) {
                if (Simulator::Now() >= TRAFFIC_START && Simulator::Now() < stop)
                {
                    result.ulGrants++;
                    result.ulGrantedSymbols += i.m_numSym;
                    result.ulGrantedBytes += i.m_tbSize;
                }
            }));
    NrHelper::GetGnbMac(gnbDevs.Get(0), 0)
        ->TraceConnectWithoutContext("DlScheduling",
                                     Callback<void, NrSchedulingCallbackInfo>(
                                         [&result](NrSchedulingCallbackInfo) { result.dlTbs++; }));
    std::set<std::pair<uint16_t, uint8_t>> pendingNacks;
    NrHelper::GetGnbMac(gnbDevs.Get(0), 0)
        ->TraceConnectWithoutContext(
            "DlHarqFeedback",
            Callback<void, const DlHarqInfo&>([&result, &pendingNacks](const DlHarqInfo& info) {
                info.IsReceivedOk() ? result.dlAcks++ : result.dlNacks++;
                // A process with a NACK must retransmit before reporting a new TB
                const auto key = std::make_pair(info.m_rnti, info.m_harqProcessId);
                const auto nack = pendingNacks.find(key);
                if (nack != pendingNacks.end())
                {
                    result.dlLostRetx += info.m_numRetx == 0 ? 1 : 0;
                    pendingNacks.erase(nack);
                }
                if (!info.IsReceivedOk())
                {
                    pendingNacks.insert(key);
                }
            }));

    nrHelper->AssignStreams({.assignEpc = true,
                             .remoteHostNodes = remoteHostContainer,
                             .ueNodes = ueNodes,
                             .gnbDevs = gnbDevs,
                             .ueDevs = ueDevs});

    Simulator::Stop(stop + MilliSeconds(200));
    Simulator::Run();
    Simulator::Destroy();

    for (const auto& [slotOfUe, srs] : srsSymbols)
    {
        const auto dl = dlSymbols.find(slotOfUe);
        if (dl == dlSymbols.end())
        {
            continue;
        }
        for (const auto& [start, end] : dl->second)
        {
            result.dlInSrsSlot++;
            result.dlOverlappingSrs += start < srs.second && srs.first < end;
        }
    }
    return result;
}

} // namespace

/**
 * @ingroup test
 * @brief Issue #298: the RLC bytes of a segmented UL SDU must not wait for the BSR timer.
 *
 * Each isolated SDU starts from an empty buffer and spans several grants. If the MAC drains
 * the RLC, the BSR timer never matters, so the UL delay must not depend on it.
 */
class NrUlStrandedRlcBytesTestCase : public TestCase
{
  public:
    NrUlStrandedRlcBytesTestCase()
        : TestCase("#298: UL delay of segmented SDUs does not follow the RLC BSR timer")
    {
    }

  private:
    void DoRun() override
    {
        // Isolated packets, on a timer short and another one long enough to tell them apart
        Scenario scenario;
        scenario.ulPacketSize = 1700;
        scenario.ulInterval = MilliSeconds(100);
        scenario.duration = Seconds(2);
        scenario.bsrTimer = MilliSeconds(10);
        const auto shortTimer = RunUdpScenario(scenario);
        scenario.bsrTimer = MilliSeconds(40);
        const auto longTimer = RunUdpScenario(scenario);

        // All packets must arrive, with a median delay independent of the timer
        NS_TEST_ASSERT_MSG_EQ(shortTimer.ulDelaysMs.size(), 20, "UL packets lost");
        NS_TEST_ASSERT_MSG_EQ(longTimer.ulDelaysMs.size(), 20, "UL packets lost");
        const double shortDelay = Quantile(shortTimer.ulDelaysMs, 0.5);
        const double longDelay = Quantile(longTimer.ulDelaysMs, 0.5);
        NS_TEST_EXPECT_MSG_LT(std::abs(longDelay - shortDelay),
                              3.0,
                              "The UL delay follows the RLC BSR timer: stranded bytes");
    }
};

/**
 * @ingroup test
 * @brief A DL HARQ retransmission must survive a slot without DL symbols.
 *
 * A heavy UL takes every symbol of many slots, so the NACKs of a high MCS, which fails now and
 * then, reach the scheduler in such slots, and can wait for symbols for several slots. The
 * retransmission must wait for a later slot instead of being forgotten or expiring.
 */
class NrDlHarqRetxNoSymbolsTestCase : public TestCase
{
  public:
    NrDlHarqRetxNoSymbolsTestCase()
        : TestCase("DL HARQ retransmissions survive slots without DL symbols")
    {
    }

  private:
    void DoRun() override
    {
        Scenario scenario;
        scenario.bandwidth = 100e6;
        scenario.numerology = 2;
        scenario.numUes = 4;
        scenario.ulPacketSize = 1250;
        scenario.ulInterval = MicroSeconds(350);
        scenario.dlPacketSize = 1250;
        scenario.dlInterval = MilliSeconds(1);
        scenario.fixedDlMcs = 28;
        const auto result = RunUdpScenario(scenario);

        NS_TEST_ASSERT_MSG_GT(result.dlNacks, 0, "The scenario must have DL NACKs");
        NS_TEST_EXPECT_MSG_EQ(result.dlLostRetx, 0, "DL HARQ retransmissions were forgotten");
    }
};

/**
 * @ingroup test
 * @brief UL and DL must work on a channel with a propagation delay.
 *
 * With a gap between DL and UL, the timing advance must align the UL at the gNB, and the UE must
 * stop receiving before it transmits. Otherwise, the PHYs abort for transmitting while receiving.
 */
class NrPropagationDelayTddTestCase : public TestCase
{
  public:
    NrPropagationDelayTddTestCase()
        : TestCase("UL and DL work with a propagation delay and a switching gap")
    {
    }

  private:
    void DoRun() override
    {
        // 500 m is a delay of about 1.7 us each way, within a symbol of 36 us
        Scenario scenario;
        scenario.distance = 500;
        scenario.propagationDelay = true;
        scenario.switchingGapSymbols = 1;
        scenario.ulPacketSize = 500;
        scenario.ulInterval = MilliSeconds(5);
        scenario.dlPacketSize = 500;
        scenario.dlInterval = MilliSeconds(5);
        const auto result = RunUdpScenario(scenario);

        NS_TEST_EXPECT_MSG_GT(result.dlDelaysMs.size(), 190, "DL packets were lost");
        NS_TEST_EXPECT_MSG_GT(result.ulDelaysMs.size(), 190, "UL packets were lost");
    }
};

/**
 * @ingroup test
 * @brief Issue #286: DL data must not be lost in the SRS slots of the UE.
 *
 * With a very good link and a low MCS, no DL TB should fail. SRS is on by default, so a TB
 * granted while the half-duplex UE transmits would show up as a NACK. The DCIs tell that the DL
 * data shares slots with the SRS of its UE, but not their symbols.
 */
class NrDlDataInSrsSlotTestCase : public TestCase
{
  public:
    NrDlDataInSrsSlotTestCase()
        : TestCase("#286: DL data is not lost in the SRS slots of the UE")
    {
    }

  private:
    void DoRun() override
    {
        // Saturated DL over more than ten SRS periods
        Scenario scenario;
        scenario.dlPacketSize = 1000;
        scenario.dlInterval = MicroSeconds(200);
        scenario.fixedDlMcs = 2;
        const auto result = RunUdpScenario(scenario);

        NS_TEST_ASSERT_MSG_GT(result.dlAcks, 0, "No DL TB was received");
        NS_TEST_EXPECT_MSG_EQ(result.dlNacks, 0, "DL TBs were lost on a very good link");
        // About one TB per slot: SRS slots are covered, and a lost TB would have no feedback
        NS_TEST_EXPECT_MSG_GT(result.dlTbs, 1900, "The DL is not using every slot");
        NS_TEST_EXPECT_MSG_EQ(result.dlAcks, result.dlTbs, "A DL TB got no HARQ feedback");

        // A UE gets DL data in the slots of its SRS, as long as it ends before the SRS
        NS_TEST_EXPECT_MSG_GT(result.dlInSrsSlot, 0, "No DL data in the SRS slots of the UE");
        NS_TEST_EXPECT_MSG_EQ(result.dlOverlappingSrs, 0, "DL data overlaps the SRS of the UE");
    }
};

/**
 * @ingroup test
 * @brief Issue #285: RLC SM at both ends of a bearer must not take all symbols for the UL.
 *
 * Without EPC, NrHelper installs RLC SM at both ends, so both directions always have a
 * backlog. On an all-flexible pattern, the DL must keep getting symbols.
 */
class NrRlcSmTddTestCase : public TestCase
{
  public:
    NrRlcSmTddTestCase()
        : TestCase("#285: RLC SM does not block the DL on an all-flexible pattern")
    {
    }

  private:
    void DoRun() override
    {
        Config::Reset();
        RngSeedManager::SetSeed(1);
        RngSeedManager::SetRun(1);

        // No EPC helper: the bearer uses RLC SM
        Scenario scenario;
        auto nrHelper = CreateObject<NrHelper>();
        NodeContainer gnbNodes;
        NodeContainer ueNodes;
        NetDeviceContainer gnbDevs;
        NetDeviceContainer ueDevs;
        InstallCell(scenario, nrHelper, gnbNodes, ueNodes, gnbDevs, ueDevs);
        nrHelper->AttachToGnb(ueDevs.Get(0), gnbDevs.Get(0));
        nrHelper->ActivateDataRadioBearer(ueDevs, NrQosFlow(NrQosFlow::NGBR_VIDEO_TCP_DEFAULT));
        nrHelper->AssignStreams({.gnbDevs = gnbDevs, .ueDevs = ueDevs});

        // Count the symbols of each direction once the UL backlog is known to the gNB
        const Time measureStart = MilliSeconds(300);
        uint64_t dlSymbols = 0;
        uint64_t ulSymbols = 0;
        const auto counter = [measureStart](uint64_t& symbols) {
            return Callback<void, NrSchedulingCallbackInfo>(
                [measureStart, &symbols](NrSchedulingCallbackInfo info) {
                    if (Simulator::Now() >= measureStart)
                    {
                        symbols += info.m_numSym;
                    }
                });
        };
        auto mac = NrHelper::GetGnbMac(gnbDevs.Get(0), 0);
        mac->TraceConnectWithoutContext("DlScheduling", counter(dlSymbols));
        mac->TraceConnectWithoutContext("UlScheduling", counter(ulSymbols));

        Simulator::Stop(MilliSeconds(800));
        Simulator::Run();
        Simulator::Destroy();

        // Both directions are saturated, so neither should get a negligible share
        NS_TEST_ASSERT_MSG_GT(dlSymbols + ulSymbols, 0, "No data was scheduled");
        NS_TEST_EXPECT_MSG_GT(static_cast<double>(dlSymbols) / (dlSymbols + ulSymbols),
                              0.1,
                              "The saturated UL starves the saturated DL");
    }
};

/**
 * @ingroup test
 * @brief Issue #288: a saturated UL must not starve a low-rate DL flow.
 *
 * Four UEs have 1 Mbit/s of DL each, with a delay budget of 5 ms, while their UL is close to
 * the capacity of the cell, as in the reported scenario. The DL flows barely need any symbols.
 */
class NrDlStarvedByUlTestCase : public TestCase
{
  public:
    NrDlStarvedByUlTestCase()
        : TestCase("#288: A saturated UL does not starve a low-rate DL")
    {
    }

  private:
    void DoRun() override
    {
        // 1250-byte packets every 200 us and 10 ms give 50 Mbit/s and 1 Mbit/s per UE
        Scenario scenario;
        scenario.bandwidth = 100e6;
        scenario.numerology = 2;
        scenario.numUes = 4;
        scenario.scheduler = "ns3::NrMacSchedulerOfdmaPF";
        scenario.ulPacketSize = 1250;
        scenario.ulInterval = MicroSeconds(200);
        scenario.dlPacketSize = 1250;
        scenario.dlInterval = MilliSeconds(10);
        const auto result = RunUdpScenario(scenario);

        const double delivered =
            result.dlSent ? static_cast<double>(result.dlDelaysMs.size()) / result.dlSent : 0;
        const double p95 = Quantile(result.dlDelaysMs, 0.95);
        NS_TEST_EXPECT_MSG_GT(delivered, 0.99, "DL packets were lost");
        NS_TEST_EXPECT_MSG_LT(p95, 5.0, "DL packets exceeded the delay budget");
    }
};

/**
 * @ingroup test
 * @brief A UE with several UL retransmissions in a slot must keep sending within the slot.
 *
 * Eight UEs overload the UL, with enough NACKs for a UE to retransmit two processes at once. If
 * both shared their symbols, the UE would send them one after the other, overrun the slot, and
 * the PHY of the UE would abort for transmitting while receiving.
 */
class NrUlRetxOfOneUeTestCase : public TestCase
{
  public:
    NrUlRetxOfOneUeTestCase()
        : TestCase("Several UL retransmissions of a UE do not overrun the slot")
    {
    }

  private:
    void DoRun() override
    {
        // 100 Mbit/s of UL per UE. The two retransmissions show up about 360 ms into the traffic
        Scenario scenario;
        scenario.bandwidth = 100e6;
        scenario.numerology = 2;
        scenario.numUes = 8;
        scenario.scheduler = "ns3::NrMacSchedulerOfdmaPF";
        scenario.ulPacketSize = 1250;
        scenario.ulInterval = MicroSeconds(100);
        scenario.dlPacketSize = 125;
        scenario.dlInterval = MilliSeconds(10);
        scenario.switchingGapSymbols = 1;
        scenario.tddDirection = "ns3::NrMacSchedulerTddDirectionUlFirst";
        scenario.duration = MilliSeconds(500);
        const auto result = RunUdpScenario(scenario);

        NS_TEST_EXPECT_MSG_GT(result.ulDelaysMs.size(), 0, "No UL packet was received");
    }
};

/**
 * @ingroup test
 * @brief Issue #288: UL grants must not use more symbols and bytes than the UL data needs.
 *
 * Four UEs send 20 Mbit/s each, far from the capacity of the cell. New UL data must only take
 * the symbols it needs, and the BSR discount must remove the bytes granted twice, without
 * losing packets in any case.
 */
class NrUlGrantFootprintTestCase : public TestCase
{
  public:
    NrUlGrantFootprintTestCase()
        : TestCase("UL grants only take the symbols and bytes they need")
    {
    }

  private:
    void DoRun() override
    {
        const auto run = [](bool shrink, bool discount) {
            Scenario scenario;
            scenario.bandwidth = 100e6;
            scenario.numerology = 2;
            scenario.numUes = 4;
            scenario.scheduler = "ns3::NrMacSchedulerOfdmaPF";
            scenario.ulPacketSize = 1250;
            scenario.ulInterval = MicroSeconds(500);
            scenario.dlPacketSize = 1250;
            scenario.dlInterval = MilliSeconds(10);
            scenario.shrinkUlSymbols = shrink;
            scenario.discountUlGrants = discount;
            return RunUdpScenario(scenario);
        };
        const auto meanSymbols = [](const auto& r) {
            return static_cast<double>(r.ulGrantedSymbols) / r.ulGrants;
        };
        const auto grantedRatio = [](const auto& r) {
            return r.ulGrantedBytes / (r.ulDelaysMs.size() * 1250.0);
        };

        const auto full = run(false, false);
        const auto shrunk = run(true, false);
        const auto discounted = run(true, true);

        NS_TEST_EXPECT_MSG_GT(meanSymbols(full), 10, "Grants should span the slot without shrink");
        NS_TEST_EXPECT_MSG_LT(meanSymbols(shrunk), 10, "Grants took more symbols than needed");
        NS_TEST_EXPECT_MSG_GT(grantedRatio(shrunk), 1.1, "Expected bytes granted twice");
        NS_TEST_EXPECT_MSG_LT(grantedRatio(discounted),
                              grantedRatio(shrunk),
                              "The BSR discount did not remove bytes granted twice");
        for (const auto* r : {&full, &shrunk, &discounted})
        {
            NS_TEST_EXPECT_MSG_EQ(r->ulDelaysMs.size(), 8000, "UL packets were lost");
        }
    }
};

/**
 * @ingroup test
 * @brief The policies of the F slots reserve the symbols they document.
 */
class NrTddDirectionPolicyTestCase : public TestCase
{
  public:
    NrTddDirectionPolicyTestCase()
        : TestCase("The F slot policies reserve the expected DL symbols")
    {
    }

  private:
    void DoRun() override
    {
        NrMacSchedulerTddDirection::Context context;
        context.symAvail = 12;
        context.dlBytes = 100;
        context.ulBytes = 900;
        context.dlSymbols = 3;
        context.dlSymbolsKnown = true;

        // UL takes everything, whatever waits for DL
        auto ulFirst = CreateObject<NrMacSchedulerTddDirectionUlFirst>();
        NS_TEST_EXPECT_MSG_EQ(+ulFirst->GetDlSymbolsToReserve(context), 0, "UlFirst reserved");

        // 10% of 12 symbols, rounded up; a share over half is capped; no DL data, no reservation
        auto ratio = CreateObject<NrMacSchedulerTddDirectionBacklogRatio>();
        NS_TEST_EXPECT_MSG_EQ(+ratio->GetDlSymbolsToReserve(context), 2, "Wrong DL share");
        context.dlBytes = 9000;
        NS_TEST_EXPECT_MSG_EQ(+ratio->GetDlSymbolsToReserve(context), 6, "Share not capped");
        context.dlBytes = 0;
        NS_TEST_EXPECT_MSG_EQ(+ratio->GetDlSymbolsToReserve(context), 0, "Reserved without data");
        context.dlBytes = 100;

        // A DL share of 10% gets a turn every ten slots at most, of the estimated symbols
        auto hybrid = CreateObject<NrMacSchedulerTddDirectionSlotSwitching>();
        hybrid->SetAttribute("MaxDlWait", TimeValue(Seconds(1)));
        uint32_t turns = 0;
        for (uint32_t slot = 0; slot < 100; ++slot)
        {
            context.now = MilliSeconds(slot);
            const auto reserved = hybrid->GetDlSymbolsToReserve(context);
            NS_TEST_EXPECT_MSG_EQ((reserved == 0 || reserved == 3), true, "Not the DL estimate");
            turns += reserved > 0;
        }
        NS_TEST_EXPECT_MSG_EQ((turns >= 9 && turns <= 10), true, "Turns do not follow the share");

        // An unknown estimate takes the whole slot, and the wait limit gives a turn on its own
        context.dlSymbolsKnown = false;
        context.dlBytes = 1;
        context.ulBytes = 1000000;
        hybrid = CreateObject<NrMacSchedulerTddDirectionSlotSwitching>();
        hybrid->SetAttribute("MaxDlWait", TimeValue(MilliSeconds(1)));
        context.now = MilliSeconds(1);
        NS_TEST_EXPECT_MSG_EQ(+hybrid->GetDlSymbolsToReserve(context), 12, "Wait limit ignored");
        // Never two DL turns in a row, so that a UE waiting for a grant gets one
        context.now = MilliSeconds(3);
        NS_TEST_EXPECT_MSG_EQ(+hybrid->GetDlSymbolsToReserve(context), 0, "Two DL turns in a row");

        // The direction closer to its delay budget gets the slot
        auto qos = CreateObject<NrMacSchedulerTddDirectionQos>();
        qos->SetAttribute("MaxDlWait", TimeValue(Seconds(1)));
        context.now = MilliSeconds(10);
        context.dlUrgency = 0.2;
        context.ulUrgency = 0.8;
        NS_TEST_EXPECT_MSG_EQ(+qos->GetDlSymbolsToReserve(context), 0, "UL was more urgent");
        context.dlUrgency = 0.9;
        NS_TEST_EXPECT_MSG_EQ(+qos->GetDlSymbolsToReserve(context), 12, "DL was more urgent");
    }
};

/**
 * @ingroup test
 * @brief Test suite for an issue of the UL and DL service on an all-flexible TDD pattern.
 *
 * There is a suite per issue, since a suite stops at its first failing test case.
 */
class NrTddUlDlRegressionTestSuite : public TestSuite
{
  public:
    /**
     * Constructor.
     *
     * @param name Name of the suite.
     * @param testCase Test case of the suite.
     */
    NrTddUlDlRegressionTestSuite(const std::string& name, TestCase* testCase)
        : TestSuite(name, Type::SYSTEM)
    {
        AddTestCase(testCase, Duration::QUICK);
    }
};

/// Test suite of the DL HARQ retransmissions in slots without DL symbols
static NrTddUlDlRegressionTestSuite g_nrDlHarqRetxNoSymbolsTestSuite(
    "nr-dl-harq-retx-no-symbols",
    new NrDlHarqRetxNoSymbolsTestCase());
/// Test suite of issue #286
static NrTddUlDlRegressionTestSuite g_nrDlDataInSrsSlotTestSuite("nr-dl-data-in-srs-slot",
                                                                 new NrDlDataInSrsSlotTestCase());
/// Test suite of issue #285
static NrTddUlDlRegressionTestSuite g_nrRlcSmTddTestSuite("nr-rlc-sm-tdd",
                                                          new NrRlcSmTddTestCase());
/// Test suite of issue #288
static NrTddUlDlRegressionTestSuite g_nrDlStarvedByUlTestSuite("nr-dl-starved-by-ul",
                                                               new NrDlStarvedByUlTestCase());
/// Test suite of the UL retransmissions of a UE
static NrTddUlDlRegressionTestSuite g_nrUlRetxOfOneUeTestSuite("nr-ul-retx-of-one-ue",
                                                               new NrUlRetxOfOneUeTestCase());
/// Test suite of the footprint of UL grants, from issue #288
static NrTddUlDlRegressionTestSuite g_nrUlGrantFootprintTestSuite("nr-ul-grant-footprint",
                                                                  new NrUlGrantFootprintTestCase());
/// Test suite of the F slot policies
static NrTddUlDlRegressionTestSuite g_nrTddDirectionPolicyTestSuite(
    "nr-tdd-direction-policy",
    new NrTddDirectionPolicyTestCase());
/// Test suite of the propagation delay
static NrTddUlDlRegressionTestSuite g_nrPropagationDelayTddTestSuite(
    "nr-propagation-delay-tdd",
    new NrPropagationDelayTddTestCase());
/// Test suite of issue #298
static NrTddUlDlRegressionTestSuite g_nrUlStrandedRlcBytesTestSuite(
    "nr-ul-stranded-rlc-bytes",
    new NrUlStrandedRlcBytesTestCase());

} // namespace ns3
