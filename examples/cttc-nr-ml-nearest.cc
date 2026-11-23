
// Copyright (c) 2019 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup examples
 * @file cttc-nr-ml-nearest.cc
 * @brief An ML-assisted NR nearest-gNB demo with handover-aware beamforming
 *
 * Notice: this entire program uses technical terms defined by the 3GPP TS 38.300 [1].
 *
 * This example describes how to setup a simulation using the 3GPP channel model from TR 38.901 [2].
 * This example consists of a simple grid topology, in which you
 * can choose the number of gNbs and UEs. Have a look at the possible parameters
 * to know what you can configure through the command line.
 *
 * With the default configuration, the example will create two flows that will
 * go through two different subband numerologies (or bandwidth parts). For that,
 * specifically, two bands are created, each with a single CC, and each CC containing
 * one bandwidth part.
 *
 * The example will print on-screen the end-to-end result of one (or two) flows,
 * as well as writing them on a file.
 *
 * \code{.unparsed}
$ ./ns3 run "cttc-nr-ml-nearest --PrintHelp"
    \endcode
 *
 */

// NOLINTBEGIN
// clang-format off

/**
 * Useful references that will be used for this tutorial:
 * [1] <a href="https://portal.3gpp.org/desktopmodules/Specifications/SpecificationDetails.aspx?specificationId=3191">3GPP TS 38.300</a>
 * [2] <a href="https://portal.3gpp.org/desktopmodules/Specifications/SpecificationDetails.aspx?specificationId=3173">3GPP channel model from TR 38.901</a>
 * [3] <a href="https://www.nsnam.org/docs/release/3.38/tutorial/html/tweaking.html#using-the-logging-module">ns-3 documentation</a>
 */

// clang-format on
// NOLINTEND

/*
 * Include part. Often, you will have to include the headers for an entire module;
 * do that by including the name of the module you need with the suffix "-module.h".
 */

#include "ns3/antenna-module.h"
#include "ns3/applications-module.h"
#include "ns3/buildings-module.h"
#include "ns3/config-store-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-apps-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/nr-module.h"
#include "ns3/ideal-beamforming-helper.h"
#include "ns3/nr-device-registry.h"
#include "ns3/point-to-point-module.h"
#include <cmath>
#include <limits>
#include <fstream>
/*
 * Use, always, the namespace ns3. All the NR classes are inside such namespace.
 */
using namespace ns3;
static std::ofstream schedulingTraceFile;
static std::ofstream ueMappingTraceFile;
static std::ofstream handoverTraceFile;
static std::ofstream rsrpTraceFile;
static Ptr<IdealBeamformingHelper> g_idealBeamformingHelper;

/*
 * With this line, we will be able to see the logs of the file by enabling the
 * component "CttcNrMlNearest".
 * Further information on how logging works can be found in the ns-3 documentation [3].
 */
NS_LOG_COMPONENT_DEFINE("CttcNrMlNearest");
static void
RecordScheduling(uint32_t gnbId,
                 uint8_t direction,
                 NrSchedulingCallbackInfo info)
{
    schedulingTraceFile
        << gnbId << ","
        << (direction == 0 ? "DL" : "UL") << ","
        << static_cast<uint32_t>(info.m_bwpId) << ","
        << info.m_frameNum << ","
        << static_cast<uint32_t>(info.m_subframeNum) << ","
        << info.m_slotNum << ","
        << info.m_rnti << ","
        << static_cast<uint32_t>(info.m_mcs) << ","
        << info.m_tbSize << ","
        << static_cast<uint32_t>(info.m_numSym) << ","
        << static_cast<uint32_t>(info.m_symStart) << ","
        << static_cast<uint32_t>(info.m_ndi) << ","
        << static_cast<uint32_t>(info.m_rv) << ","
        << static_cast<uint32_t>(info.m_harqId) << "\n";
    schedulingTraceFile.flush();
}
static void
RecordUeConnection(uint32_t nodeId,
                   uint64_t imsi,
                   uint16_t cellId,
                   uint16_t rnti)
{
    ueMappingTraceFile << nodeId << ","
                       << imsi << ","
                       << cellId << ","
                       << rnti << "\n";
    ueMappingTraceFile.flush();
}

static void
RecordHandoverStart(uint64_t imsi,
                    uint16_t sourceCellId,
                    uint16_t rnti,
                    uint16_t targetCellId)
{
    handoverTraceFile << Simulator::Now().GetMilliSeconds()
                      << ",START," << imsi << ","
                      << sourceCellId << "," << rnti << ","
                      << targetCellId << "\n";
}

static void
RecordHandoverEndOk(uint64_t imsi, uint16_t cellId, uint16_t rnti)
{
    handoverTraceFile << Simulator::Now().GetMilliSeconds()
                      << ",END_OK," << imsi << ","
                      << cellId << "," << rnti << ",\n";

    NS_ABORT_MSG_IF(!g_idealBeamformingHelper,
                    "IdealBeamformingHelper is not initialized");

    Ptr<NrUeNetDevice> ueDev =
        NrDeviceRegistry::GetUeNetDevFromImsi(imsi);

    Ptr<NrGnbNetDevice> targetGnb =
        NrDeviceRegistry::GetGnbNetDevFromCellId(cellId);

    NS_ABORT_MSG_IF(!ueDev || !targetGnb,
                    "Could not find UE or target gNB after handover");

    g_idealBeamformingHelper->RemoveBeamformingTask(ueDev);
    g_idealBeamformingHelper->AddBeamformingTask(targetGnb, ueDev);

    NS_LOG_INFO("[HANDOVER-BF] IMSI=" << imsi
                                     << " targetCell=" << cellId
                                     << " targetGnbNode="
                                     << targetGnb->GetNode()->GetId());
}

static void
RecordHandoverEndError(uint64_t imsi, uint16_t cellId, uint16_t rnti)
{
    handoverTraceFile << Simulator::Now().GetMilliSeconds()
                      << ",END_ERROR," << imsi << ","
                      << cellId << "," << rnti << ",\n";
}

static void
RecordRsrp(uint64_t imsi,
           uint16_t rnti,
           uint16_t measuredCellId,
           double rsrpDbm,
           double rsrqDb,
           bool isServingCell,
           uint8_t bwpId)
{
    rsrpTraceFile << Simulator::Now().GetMilliSeconds() << ","
                  << imsi << ","
                  << rnti << ","
                  << measuredCellId << ","
                  << rsrpDbm << ","
                  << rsrqDb << ","
                  << (isServingCell ? 1 : 0) << ","
                  << static_cast<uint32_t>(bwpId) << "\n";

    rsrpTraceFile.flush();
}
int
main(int argc, char* argv[])
{
    /*
     * Variables that represent the parameters we will accept as input by the
     * command line. Each of them is initialized with a default value, and
     * possibly overridden below when command-line arguments are parsed.
     */
    // Scenario parameters (that we will use inside this script):
    uint16_t gNbNum = 1;
    uint16_t ueNumPergNb = 2;
    bool logging = false;
    bool doubleOperationalBand = true;
    std::string associationMode = "nearest";
    // Traffic parameters (that we will use inside this script):
    uint32_t udpPacketSizeULL = 100;
    uint32_t udpPacketSizeBe = 1252;
    uint32_t lambdaULL = 10000;
    uint32_t lambdaBe = 10000;

    // Simulation parameters. Please don't use double to indicate seconds; use
    // ns-3 Time values which use integers to avoid portability issues.
    Time simTime = MilliSeconds(1000);
    Time udpAppStartTime = MilliSeconds(400);
    double channelUpdatePeriodMs = 500.0;

    // NR parameters (Reference: 3GPP TR 38.901 V17.0.0 (Release 17)
    // Table 7.8-1 for the power and BW).
    // In this example the BW has been split into two BWPs
    // We will take the input from the command line, and then we
    // will pass them inside the NR module.
    uint16_t numerologyBwp1 = 4;
    double centralFrequencyBand1 = 28e9;
    double bandwidthBand1 = 50e6;
    uint16_t numerologyBwp2 = 2;
    double centralFrequencyBand2 = 28.2e9;
    double bandwidthBand2 = 50e6;
    double totalTxPower = 35;

    // Where we will store the output files.
    std::string simTag = "default";
    std::string outputDir = "./";

    /*
     * From here, we instruct the ns3::CommandLine class of all the input parameters
     * that we may accept as input, as well as their description, and the storage
     * variable.
     */
    CommandLine cmd(__FILE__);
cmd.AddValue("associationMode",
             "UE association strategy: nearest, roundrobin, or ml",
             associationMode);
    cmd.AddValue("gNbNum", "The number of gNbs in multiple-ue topology", gNbNum);
    cmd.AddValue("ueNumPergNb", "The number of UE per gNb in multiple-ue topology", ueNumPergNb);
    cmd.AddValue("logging", "Enable logging", logging);
    cmd.AddValue("doubleOperationalBand",
                 "If true, simulate two operational bands with one CC for each band,"
                 "and each CC will have 1 BWP that spans the entire CC.",
                 doubleOperationalBand);
    cmd.AddValue("packetSizeUll",
                 "packet size in bytes to be used by ultra low latency traffic",
                 udpPacketSizeULL);
    cmd.AddValue("packetSizeBe",
                 "packet size in bytes to be used by best effort traffic",
                 udpPacketSizeBe);
    cmd.AddValue("lambdaUll",
                 "Number of UDP packets in one second for ultra low latency traffic",
                 lambdaULL);
    cmd.AddValue("lambdaBe",
                 "Number of UDP packets in one second for best effort traffic",
                 lambdaBe);
    cmd.AddValue("simTime", "Simulation time", simTime);
    cmd.AddValue("numerologyBwp1", "The numerology to be used in bandwidth part 1", numerologyBwp1);
    cmd.AddValue("centralFrequencyBand1",
                 "The system frequency to be used in band 1",
                 centralFrequencyBand1);
    cmd.AddValue("bandwidthBand1", "The system bandwidth to be used in band 1", bandwidthBand1);
    cmd.AddValue("numerologyBwp2", "The numerology to be used in bandwidth part 2", numerologyBwp2);
    cmd.AddValue("centralFrequencyBand2",
                 "The system frequency to be used in band 2",
                 centralFrequencyBand2);
    cmd.AddValue("bandwidthBand2", "The system bandwidth to be used in band 2", bandwidthBand2);
    cmd.AddValue("totalTxPower",
                 "total tx power that will be proportionally assigned to"
                 " bands, CCs and bandwidth parts depending on each BWP bandwidth ",
                 totalTxPower);
    cmd.AddValue("simTag",
                 "tag to be appended to output filenames to distinguish simulation campaigns",
                 simTag);
    cmd.AddValue("outputDir", "directory where to store simulation results", outputDir);
    cmd.AddValue("channelUpdatePeriodMs",
             "ThreeGppChannelModel spatial update period in milliseconds",
             channelUpdatePeriodMs);

    // Parse the command line
    cmd.Parse(argc, argv);

    /*
     * Check if the frequency is in the allowed range.
     * If you need to add other checks, here is the best position to put them.
     */
    NS_ABORT_IF(centralFrequencyBand1 < 0.5e9 && centralFrequencyBand1 > 100e9);
    NS_ABORT_IF(centralFrequencyBand2 < 0.5e9 && centralFrequencyBand2 > 100e9);

    /*
     * If the logging variable is set to true, enable the log of some components
     * through the code. The same effect can be obtained through the use
     * of the NS_LOG environment variable:
     *
     * export NS_LOG="UdpClient=level_info|prefix_time|prefix_func|prefix_node:UdpServer=..."
     *
     * Usually, the environment variable way is preferred, as it is more customizable,
     * and more expressive.
     */
    if (logging)
    {
        LogComponentEnable("UdpClient", LOG_LEVEL_INFO);
        LogComponentEnable("UdpServer", LOG_LEVEL_INFO);
        LogComponentEnable("NrPdcp", LOG_LEVEL_INFO);
    }

    /*
     * In general, attributes for the NR module are typically configured in NrHelper.  However, some
     * attributes need to be configured globally through the Config::SetDefault() method. Below is
     * an example: if you want to make the RLC buffer very large, you can pass a very large integer
     * here.
     */
    Config::SetDefault("ns3::NrRlcUm::MaxTxBufferSize", UintegerValue(999999999));

    /*
     * Create the scenario. In our examples, we heavily use helpers that setup
     * the gnbs and ue following a pre-defined pattern. Please have a look at the
     * GridScenarioHelper documentation to see how the nodes will be distributed.
     */
    GridScenarioHelper gridScenario;
    gridScenario.SetRows(1);
    gridScenario.SetColumns(gNbNum);
    // All units below are in meters
    gridScenario.SetHorizontalBsDistance(10.0);
    gridScenario.SetVerticalBsDistance(10.0);
    gridScenario.SetBsHeight(10);
    gridScenario.SetUtHeight(1.5);
    // must be set before BS number
    gridScenario.SetSectorization(GridScenarioHelper::SINGLE);
    gridScenario.SetBsNumber(gNbNum);
    gridScenario.SetUtNumber(ueNumPergNb * gNbNum);
    gridScenario.SetScenarioHeight(3); // Create a 3x3 scenario where the UE will
    gridScenario.SetScenarioLength(3); // be distributed.
    gridScenario.CreateScenario();

    /*
     * Create two different NodeContainer for the different traffic type.
     * In ueLowLat we will put the UEs that will receive low-latency traffic,
     * while in ueVoice we will put the UEs that will receive the voice traffic.
     */
    NodeContainer ueLowLatContainer;
    NodeContainer ueVoiceContainer;

    for (uint32_t j = 0; j < gridScenario.GetUserTerminals().GetN(); ++j)
    {
        Ptr<Node> ue = gridScenario.GetUserTerminals().Get(j);
        if (j % 2 == 0)
        {
            ueLowLatContainer.Add(ue);
        }
        else
        {
            ueVoiceContainer.Add(ue);
        }
    }

    /*
     * TODO: Add a print, or a plot, that shows the scenario.
     */
    NS_LOG_INFO("Creating " << gridScenario.GetUserTerminals().GetN() << " user terminals and "
                            << gridScenario.GetBaseStations().GetN() << " gNBs");

    /*
     * Setup the NR module. We create the various helpers needed for the
     * NR simulation:
     * - nrEpcHelper, which will setup the core network
     * - IdealBeamformingHelper, which takes care of the beamforming part
     * - NrHelper, which takes care of creating and connecting the various
     * part of the NR stack
     * - NrChannelHelper, which takes care of the spectrum channel
     */
    Ptr<NrPointToPointEpcHelper> nrEpcHelper = CreateObject<NrPointToPointEpcHelper>();
    Ptr<IdealBeamformingHelper> idealBeamformingHelper = CreateObject<IdealBeamformingHelper>();
    g_idealBeamformingHelper = idealBeamformingHelper;
    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();

    // Put the pointers inside nrHelper
    nrHelper->SetBeamformingHelper(idealBeamformingHelper);
    nrHelper->SetEpcHelper(nrEpcHelper);

    /*
     * Spectrum division. We create two operational bands, each of them containing
     * one component carrier, and each CC containing a single bandwidth part
     * centered at the frequency specified by the input parameters.
     * Each spectrum part length is, as well, specified by the input parameters.
     * Both operational bands will use the StreetCanyon channel modeling.
     */
    BandwidthPartInfoPtrVector allBwps;
    CcBwpCreator ccBwpCreator;
    const uint8_t numCcPerBand = 1; // in this example, both bands have a single CC

    // Create the configuration for the CcBwpHelper. SimpleOperationBandConf creates
    // a single BWP per CC
    CcBwpCreator::SimpleOperationBandConf bandConf1(centralFrequencyBand1,
                                                    bandwidthBand1,
                                                    numCcPerBand);

    // Create the band and install the channel into it
    OperationBandInfo band1 = ccBwpCreator.CreateOperationBandContiguousCc(bandConf1);
    // Set the channel for the band
    CcBwpCreator::SimpleOperationBandConf bandConf2(centralFrequencyBand2,
                                                    bandwidthBand2,
                                                    numCcPerBand);
    OperationBandInfo band2 = ccBwpCreator.CreateOperationBandContiguousCc(bandConf2);

    /*
     * The configured spectrum division is:
     * ------------Band1--------------|--------------Band2-----------------
     * ------------CC1----------------|--------------CC2-------------------
     * ------------BWP1---------------|--------------BWP2------------------
     */

    /*
     * Start to account for the bandwidth used by the example, as well as
     * the total power that has to be divided among the BWPs.
     */
    double x = pow(10, totalTxPower / 10);
    double totalBandwidth = bandwidthBand1;
    /**
     * The channel is configured by this helper using a combination of the scenario, the channel
     * condition model, and the fading model.
     */

    Config::SetDefault("ns3::ThreeGppChannelModel::UpdatePeriod",
                   TimeValue(MilliSeconds(channelUpdatePeriodMs)));
    Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>();
    channelHelper->ConfigureFactories("UMi", "Default", "ThreeGpp");
    /**
     * Use channelHelper API to define the attributes for the channel model (condition, pathloss and
     * spectrum)
     */
    channelHelper->SetChannelConditionModelAttribute("UpdatePeriod", TimeValue(MilliSeconds(500)));
    channelHelper->SetPathlossAttribute("ShadowingEnabled", BooleanValue(false));
    /*
     * if not single band simulation, initialize and setup power in the second band.
     * Install channel and pathloss, plus other things inside single or both bands.
     */
    if (doubleOperationalBand)
    {
        channelHelper->AssignChannelsToBands({band1, band2});
        totalBandwidth += bandwidthBand2;
        allBwps = CcBwpCreator::GetAllBwps({band1, band2});
    }
    else
    {
        channelHelper->AssignChannelsToBands({band1});
        allBwps = CcBwpCreator::GetAllBwps({band1});
    }

    /*
     * allBwps contains all the spectrum configuration needed for the nrHelper.
     *
     * Now, we can setup the attributes. We can have three kind of attributes:
     * (i) parameters that are valid for all the bandwidth parts and applies to
     * all nodes, (ii) parameters that are valid for all the bandwidth parts
     * and applies to some node only, and (iii) parameters that are different for
     * every bandwidth parts. The approach is:
     *
     * - for (i): Configure the attribute through the helper, and then install;
     * - for (ii): Configure the attribute through the helper, and then install
     * for the first set of nodes. Then, change the attribute through the helper,
     * and install again;
     * - for (iii): Install, and then configure the attributes by retrieving
     * the pointer needed, and calling "SetAttribute" on top of such pointer.
     *
     */

    Packet::EnableChecking();
    Packet::EnablePrinting();

    /*
     *  Case (i): Attributes valid for all the nodes
     */
    // Beamforming method
    idealBeamformingHelper->SetAttribute("BeamformingMethod",
                                         TypeIdValue(DirectPathBeamforming::GetTypeId()));

    // Core latency
    nrEpcHelper->SetAttribute("S1uLinkDelay", TimeValue(MilliSeconds(500)));

    // Configure baseline A3-RSRP handover algorithm.
    nrHelper->SetHandoverAlgorithmType("ns3::NrA3RsrpHandoverAlgorithm");

    nrHelper->SetHandoverAlgorithmAttribute(
        "Hysteresis", DoubleValue(3.0));

    nrHelper->SetHandoverAlgorithmAttribute(
        "TimeToTrigger", TimeValue(MilliSeconds(256)));

    // Antennas for all the UEs
    nrHelper->SetUeAntennaAttribute("NumRows", UintegerValue(2));
    nrHelper->SetUeAntennaAttribute("NumColumns", UintegerValue(4));
    nrHelper->SetUeAntennaAttribute("AntennaElement",
                                    PointerValue(CreateObject<IsotropicAntennaModel>()));

    // Antennas for all the gNbs
    nrHelper->SetGnbAntennaAttribute("NumRows", UintegerValue(4));
    nrHelper->SetGnbAntennaAttribute("NumColumns", UintegerValue(8));
    nrHelper->SetGnbAntennaAttribute("AntennaElement",
                                     PointerValue(CreateObject<IsotropicAntennaModel>()));

    uint32_t bwpIdForLowLat = 0;
    uint32_t bwpIdForVoice = 0;
    if (doubleOperationalBand)
    {
        bwpIdForVoice = 1;
        bwpIdForLowLat = 0;
    }

    // gNb routing between Bearer and bandwidh part
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("NGBR_LOW_LAT_EMBB",
                                                 UintegerValue(bwpIdForLowLat));
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("GBR_CONV_VOICE", UintegerValue(bwpIdForVoice));

    /*
     * We miss many other parameters. By default, not configuring them is equivalent
     * to use the default values. Please, have a look at the documentation to see
     * what are the default values for all the attributes you are not seeing here.
     */

    /*
     * Case (ii): Attributes valid for a subset of the nodes
     */

    // NOT PRESENT IN THIS SIMPLE EXAMPLE

    /*
     * We have configured the attributes we needed. Now, install and get the pointers
     * to the NetDevices, which contains all the NR stack:
     */

    NetDeviceContainer gnbNetDev =
        nrHelper->InstallGnbDevice(gridScenario.GetBaseStations(), allBwps);
    // Enable X2 connectivity between all gNBs for handover.
    nrHelper->AddX2Interface(gridScenario.GetBaseStations());
    NetDeviceContainer ueLowLatNetDev = nrHelper->InstallUeDevice(ueLowLatContainer, allBwps);
    NetDeviceContainer ueVoiceNetDev = nrHelper->InstallUeDevice(ueVoiceContainer, allBwps);

    NetDeviceContainer ueNetDevs;
    ueNetDevs.Add(ueLowLatNetDev);
    ueNetDevs.Add(ueVoiceNetDev);
    nrHelper->AssignStreams({.scenario = &gridScenario, .gnbDevs = gnbNetDev, .ueDevs = ueNetDevs});

    // Diagnostic: map each gNB node ID to its NR cell ID.
    for (uint32_t i = 0; i < gnbNetDev.GetN(); ++i)
{
    Ptr<NrGnbNetDevice> gnbDevice =
        DynamicCast<NrGnbNetDevice>(gnbNetDev.Get(i));

    for (uint16_t bwpId : gnbDevice->GetBwpIds())
    {
        Ptr<NrGnbMac> gnbMac =
            NrHelper::GetGnbMac(gnbNetDev.Get(i), bwpId);

        bool dlConnected = gnbMac->TraceConnectWithoutContext(
            "DlScheduling",
            MakeBoundCallback(&RecordScheduling, i, static_cast<uint8_t>(0)));

        bool ulConnected = gnbMac->TraceConnectWithoutContext(
            "UlScheduling",
            MakeBoundCallback(&RecordScheduling, i, static_cast<uint8_t>(1)));

        std::cout << "Scheduling traces: gNB " << i
                  << ", BWP " << bwpId
                  << ", DL=" << dlConnected
                  << ", UL=" << ulConnected << std::endl;

        if (!dlConnected || !ulConnected)
        {
            std::cerr << "ERROR: DL/UL scheduling trace connection failed "
                      << "for gNB " << i << ", BWP " << bwpId << std::endl;
            return 1;
        }
    }
}

    /*
     * Case (iii): Go node for node and change the attributes we have to setup
     * per-node.
     */

    // Get the first netdevice (gnbNetDev.Get (0)) and the first bandwidth part (0)
    // and set the attribute.
    for (uint32_t i = 0; i < gnbNetDev.GetN(); ++i)
{
    NrHelper::GetGnbPhy(gnbNetDev.Get(i), 0)
        ->SetAttribute("Numerology", UintegerValue(numerologyBwp1));

    NrHelper::GetGnbPhy(gnbNetDev.Get(i), 0)
        ->SetAttribute(
            "TxPower",
            DoubleValue(10 * log10((bandwidthBand1 / totalBandwidth) * x)));

    if (doubleOperationalBand)
    {
        NrHelper::GetGnbPhy(gnbNetDev.Get(i), 1)
            ->SetAttribute("Numerology", UintegerValue(numerologyBwp2));

        NrHelper::GetGnbPhy(gnbNetDev.Get(i), 1)
            ->SetTxPower(
                10 * log10((bandwidthBand2 / totalBandwidth) * x));
    }
}

    // From here, it is standard NS3. In the future, we will create helpers
    // for this part as well.

    auto [remoteHost, remoteHostIpv4Address] =
        nrEpcHelper->SetupRemoteHost("100Gb/s", 2500, Seconds(0.000));

    InternetStackHelper internet;

    internet.Install(gridScenario.GetUserTerminals());

    Ipv4InterfaceContainer ueLowLatIpIface =
        nrEpcHelper->AssignUeIpv4Address(NetDeviceContainer(ueLowLatNetDev));
    Ipv4InterfaceContainer ueVoiceIpIface =
        nrEpcHelper->AssignUeIpv4Address(NetDeviceContainer(ueVoiceNetDev));
// Log the exact mapping between UE node IDs and assigned IPv4 addresses.
for (uint32_t i = 0; i < ueLowLatContainer.GetN(); ++i)
{
    std::cout << "UE-IP-MAP group=lowlat"
              << " node=" << ueLowLatContainer.Get(i)->GetId()
              << " ip=" << ueLowLatIpIface.GetAddress(i)
              << std::endl;
}

for (uint32_t i = 0; i < ueVoiceContainer.GetN(); ++i)
{
    std::cout << "UE-IP-MAP group=voice"
              << " node=" << ueVoiceContainer.Get(i)->GetId()
              << " ip=" << ueVoiceIpIface.GetAddress(i)
              << std::endl;
}

    // Log gNB positions for ML dataset generation.
std::cout << "\n=== GNB POSITIONS ===" << std::endl;

for (uint32_t i = 0; i < gridScenario.GetBaseStations().GetN(); ++i)
{
    Ptr<Node> gnb = gridScenario.GetBaseStations().Get(i);
    Vector pos = gnb->GetObject<MobilityModel>()->GetPosition();

    std::cout << "GNB-POSITION node=" << gnb->GetId()
              << " x=" << pos.x
              << " y=" << pos.y
              << " z=" << pos.z
              << std::endl;
}

// Log UE positions for ML dataset generation.
std::cout << "\n=== UE POSITIONS ===" << std::endl;

for (uint32_t i = 0; i < gridScenario.GetUserTerminals().GetN(); ++i)
{
    Ptr<Node> ue = gridScenario.GetUserTerminals().Get(i);
    Vector pos = ue->GetObject<MobilityModel>()->GetPosition();

    std::cout << "UE-POSITION node=" << ue->GetId()
              << " x=" << pos.x
              << " y=" << pos.y
              << " z=" << pos.z
              << std::endl;
}
// Experimental baseline: round-robin UE-to-gNB assignment.
    // UE-to-gNB association strategy.
if (associationMode != "nearest" && associationMode != "roundrobin")
{
    NS_FATAL_ERROR("Unsupported associationMode: "
                   << associationMode
                   << ". Supported modes: nearest, roundrobin.");
}

if (gnbNetDev.GetN() == 0)
{
    NS_FATAL_ERROR("Cannot associate UEs: no gNB devices exist.");
}

if (associationMode == "nearest")
{
    auto attachToNearestGnb = [&](Ptr<NetDevice> ueDevice)
    {
        Ptr<Node> ueNode = ueDevice->GetNode();
        Vector uePosition =
            ueNode->GetObject<MobilityModel>()->GetPosition();

        uint32_t nearestGnbIndex = 0;
        double minimumDistance = std::numeric_limits<double>::max();

        for (uint32_t j = 0; j < gnbNetDev.GetN(); ++j)
        {
            Ptr<Node> gnbNode = gnbNetDev.Get(j)->GetNode();
            Vector gnbPosition =
                gnbNode->GetObject<MobilityModel>()->GetPosition();

            double dx = uePosition.x - gnbPosition.x;
            double dy = uePosition.y - gnbPosition.y;
            double distance = std::sqrt(dx * dx + dy * dy);

            if (distance < minimumDistance)
            {
                minimumDistance = distance;
                nearestGnbIndex = j;
            }
        }

        nrHelper->AttachToGnb(ueDevice, gnbNetDev.Get(nearestGnbIndex));

        std::cout << "Nearest-gNB assignment: UE node "
                  << ueNode->GetId()
                  << " -> gNB node "
                  << gnbNetDev.Get(nearestGnbIndex)->GetNode()->GetId()
                  << " distance_2d_m=" << minimumDistance
                  << std::endl;
    };

    for (uint32_t i = 0; i < ueLowLatNetDev.GetN(); ++i)
    {
        attachToNearestGnb(ueLowLatNetDev.Get(i));
    }

    for (uint32_t i = 0; i < ueVoiceNetDev.GetN(); ++i)
    {
        attachToNearestGnb(ueVoiceNetDev.Get(i));
    }
}
else if (associationMode == "roundrobin")
{
    uint32_t nextGnb = 0;

    auto attachRoundRobin = [&](Ptr<NetDevice> ueDevice)
    {
        uint32_t gnbIndex = nextGnb % gnbNetDev.GetN();

        nrHelper->AttachToGnb(ueDevice, gnbNetDev.Get(gnbIndex));

        std::cout << "Round-robin assignment: UE node "
                  << ueDevice->GetNode()->GetId()
                  << " -> gNB node "
                  << gnbNetDev.Get(gnbIndex)->GetNode()->GetId()
                  << std::endl;

        ++nextGnb;
    };

    for (uint32_t i = 0; i < ueLowLatNetDev.GetN(); ++i)
    {
        attachRoundRobin(ueLowLatNetDev.Get(i));
    }

    for (uint32_t i = 0; i < ueVoiceNetDev.GetN(); ++i)
    {
        attachRoundRobin(ueVoiceNetDev.Get(i));
    }
}
    /*
     * Traffic part. Install two kind of traffic: low-latency and voice, each
     * identified by a particular source port.
     */
    uint16_t dlPortLowLat = 1234;
    uint16_t dlPortVoice = 1235;

    ApplicationContainer serverApps;

    // The sink will always listen to the specified ports
    UdpServerHelper dlPacketSinkLowLat(dlPortLowLat);
    UdpServerHelper dlPacketSinkVoice(dlPortVoice);

    // The server, that is the application which is listening, is installed in the UE
    serverApps.Add(dlPacketSinkLowLat.Install(ueLowLatContainer));
    serverApps.Add(dlPacketSinkVoice.Install(ueVoiceContainer));

    /*
     * Configure attributes for the different generators, using user-provided
     * parameters for generating a CBR traffic
     *
     * Low-Latency configuration and object creation:
     */
    UdpClientHelper dlClientLowLat;
    dlClientLowLat.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF));
    dlClientLowLat.SetAttribute("PacketSize", UintegerValue(udpPacketSizeULL));
    dlClientLowLat.SetAttribute("Interval", TimeValue(Seconds(1.0 / lambdaULL)));

    // The bearer that will carry low latency traffic
    NrQosFlow lowLatFlow(NrQosFlow::NGBR_LOW_LAT_EMBB);

    // The filter for the low-latency traffic
    Ptr<NrQosRule> lowLatRule = Create<NrQosRule>();
    NrQosRule::PacketFilter dlpfLowLat;
    dlpfLowLat.localPortStart = dlPortLowLat;
    dlpfLowLat.localPortEnd = dlPortLowLat;
    lowLatRule->Add(dlpfLowLat);

    // Voice configuration and object creation:
    UdpClientHelper dlClientVoice;
    dlClientVoice.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF));
    dlClientVoice.SetAttribute("PacketSize", UintegerValue(udpPacketSizeBe));
    dlClientVoice.SetAttribute("Interval", TimeValue(Seconds(1.0 / lambdaBe)));

    // The bearer that will carry voice traffic
    NrQosFlow voiceFlow(NrQosFlow::GBR_CONV_VOICE);

    // The filter for the voice traffic
    Ptr<NrQosRule> voiceRule = Create<NrQosRule>();
    NrQosRule::PacketFilter dlpfVoice;
    dlpfVoice.localPortStart = dlPortVoice;
    dlpfVoice.localPortEnd = dlPortVoice;
    voiceRule->Add(dlpfVoice);

    // Uplink traffic configuration.
    const uint16_t ulPort = 2000;
    const uint32_t ulPacketSize = 1000;
    const uint32_t ulPacketsPerSecond = 1000;

    UdpServerHelper ulServer(ulPort);
    ApplicationContainer ulServerApps;
    ulServerApps.Add(ulServer.Install(remoteHost));

    UdpClientHelper ulClient;
    ulClient.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF));
    ulClient.SetAttribute("PacketSize", UintegerValue(ulPacketSize));
    ulClient.SetAttribute(
        "Interval",
        TimeValue(Seconds(1.0 / ulPacketsPerSecond)));
    ulClient.SetAttribute(
        "Remote",
        AddressValue(addressUtils::ConvertToSocketAddress(
            remoteHostIpv4Address, ulPort)));

    NrQosFlow ulFlow(NrQosFlow::NGBR_LOW_LAT_EMBB);

    Ptr<NrQosRule> ulRule = Create<NrQosRule>();
    NrQosRule::PacketFilter ulFilter;
    ulFilter.direction = NrQosRule::UPLINK;
    ulFilter.remotePortStart = ulPort;
    ulFilter.remotePortEnd = ulPort;
    ulRule->Add(ulFilter);

    /*
     * Let's install the applications!
     */
    ApplicationContainer clientApps;
    ApplicationContainer ulClientApps;

    for (uint32_t i = 0; i < ueLowLatContainer.GetN(); ++i)
    {
        Ptr<Node> ue = ueLowLatContainer.Get(i);
        Ptr<NetDevice> ueDevice = ueLowLatNetDev.Get(i);
        Address ueAddress = ueLowLatIpIface.GetAddress(i);

        // The client, who is transmitting, is installed in the remote host,
        // with destination address set to the address of the UE
        dlClientLowLat.SetAttribute(
            "Remote",
            AddressValue(addressUtils::ConvertToSocketAddress(ueAddress, dlPortLowLat)));
        clientApps.Add(dlClientLowLat.Install(remoteHost));

        // Activate a dedicated bearer for the traffic type
        nrHelper->ActivateDedicatedQosFlow(ueDevice, lowLatFlow, lowLatRule);

        // Install uplink client on this UE.
        ulClientApps.Add(ulClient.Install(ue));
        nrHelper->ActivateDedicatedQosFlow(ueDevice, ulFlow, ulRule);
    }

    for (uint32_t i = 0; i < ueVoiceContainer.GetN(); ++i)
    {
        Ptr<Node> ue = ueVoiceContainer.Get(i);
        Ptr<NetDevice> ueDevice = ueVoiceNetDev.Get(i);
        Address ueAddress = ueVoiceIpIface.GetAddress(i);

        // The client, who is transmitting, is installed in the remote host,
        // with destination address set to the address of the UE
        dlClientVoice.SetAttribute(
            "Remote",
            AddressValue(addressUtils::ConvertToSocketAddress(ueAddress, dlPortVoice)));
        clientApps.Add(dlClientVoice.Install(remoteHost));

        // Activate a dedicated bearer for the traffic type
        nrHelper->ActivateDedicatedQosFlow(ueDevice, voiceFlow, voiceRule);

        // Install uplink client on this UE.
        ulClientApps.Add(ulClient.Install(ue));
        nrHelper->ActivateDedicatedQosFlow(ueDevice, ulFlow, ulRule);
    }

        // Connect handover traces for all UEs.
    for (uint32_t i = 0; i < ueNetDevs.GetN(); ++i)
    {
        Ptr<NrUeNetDevice> ueDevice =
            DynamicCast<NrUeNetDevice>(ueNetDevs.Get(i));

        NS_ABORT_MSG_IF(!ueDevice, "Invalid UE NetDevice");

        bool hoStartConnected =
            ueDevice->GetRrc()->TraceConnectWithoutContext(
                "HandoverStart",
                MakeCallback(&RecordHandoverStart));

        bool hoEndOkConnected =
            ueDevice->GetRrc()->TraceConnectWithoutContext(
                "HandoverEndOk",
                MakeCallback(&RecordHandoverEndOk));

        NS_ABORT_MSG_IF(!hoStartConnected || !hoEndOkConnected,
                        "Failed to connect UE handover traces");

        std::cout << "[HANDOVER-TRACE] Connected for UE node "
                  << ueDevice->GetNode()->GetId()
                  << std::endl;
    }
    // Start downlink and uplink applications.
    serverApps.Start(udpAppStartTime);
    clientApps.Start(udpAppStartTime);
    ulServerApps.Start(udpAppStartTime);
    ulClientApps.Start(udpAppStartTime);

    serverApps.Stop(simTime);
    clientApps.Stop(simTime);
    ulServerApps.Stop(simTime);
    ulClientApps.Stop(simTime);

    // enable the traces provided by the nr module
    // nrHelper->EnableTraces();

    FlowMonitorHelper flowmonHelper;
    NodeContainer endpointNodes;
    endpointNodes.Add(remoteHost);
    endpointNodes.Add(gridScenario.GetUserTerminals());

    Ptr<ns3::FlowMonitor> monitor = flowmonHelper.Install(endpointNodes);
    monitor->SetAttribute("DelayBinWidth", DoubleValue(0.001));
    monitor->SetAttribute("JitterBinWidth", DoubleValue(0.001));
    monitor->SetAttribute("PacketSizeBinWidth", DoubleValue(20));

    std::string schedulingTracePath =
        outputDir + "/" + simTag + "_scheduling.csv";

    schedulingTraceFile.open(schedulingTracePath);

    if (!schedulingTraceFile.is_open())
    {
        std::cerr << "ERROR: Could not open scheduling trace file: "
                  << schedulingTracePath << std::endl;
        return 1;
    }

    schedulingTraceFile
        << "gnb_id,direction,bwp_id,frame,subframe,slot,rnti,mcs,tb_size,"
        << "num_symbols,sym_start,ndi,rv,harq_id\n";

    ueMappingTraceFile.open(outputDir + "/" + simTag + "_ue_rnti_mapping.csv");

    if (!ueMappingTraceFile.is_open())
    {
        std::cerr << "ERROR: Could not open UE mapping CSV" << std::endl;
        return 1;
    }

    ueMappingTraceFile << "UE_Node_ID,IMSI,Cell_ID,RNTI\n";

    std::string handoverTracePath =
        outputDir + "/" + simTag + "_handover.csv";

    handoverTraceFile.open(handoverTracePath);

    if (!handoverTraceFile.is_open())
    {
        std::cerr << "ERROR: Could not open handover CSV: "
                  << handoverTracePath << std::endl;
        return 1;
    }

    handoverTraceFile
        << "Time_ms,Event,IMSI,Cell_ID,RNTI,Target_Cell_ID\n";

        std::string rsrpTracePath =
        outputDir + "/" + simTag + "_rsrp.csv";

    rsrpTraceFile.open(rsrpTracePath);

    if (!rsrpTraceFile.is_open())
    {
        std::cerr << "ERROR: Could not open RSRP CSV: "
                  << rsrpTracePath << std::endl;
        return 1;
    }

    rsrpTraceFile
        << "Time_ms,IMSI,RNTI,Measured_Cell_ID,RSRP_dBm,"
        << "RSRQ_dB,Serving_Cell,BWP_ID\n";

    std::cout << "RSRP trace file: "
              << rsrpTracePath << std::endl;

    std::cout << "Handover trace file: "
              << handoverTracePath << std::endl;

for (uint32_t i = 0; i < ueNetDevs.GetN(); ++i)
{
    Ptr<NetDevice> device = ueNetDevs.Get(i);
    Ptr<Node> ue = device->GetNode();

    if (ue->GetId() == 4)
    {
        Ptr<MobilityModel> mobility =
            ue->GetObject<MobilityModel>();

        Vector initialPosition = mobility->GetPosition();

        const double destinationX = 8.5;
        const uint32_t steps = 117;

        // First journey: UE4 moves towards gNB1.
        for (uint32_t step = 1; step <= steps; ++step)
        {
            Simulator::Schedule(
                MilliSeconds(100 + (step - 1) * 10),
                [mobility, initialPosition, destinationX, step, steps]()
                {
                    double fraction = static_cast<double>(step) / steps;

                    double newX =
                        initialPosition.x +
                        fraction * (destinationX - initialPosition.x);

                    mobility->SetPosition(
                        Vector(newX, initialPosition.y, initialPosition.z));

                    if (step == 1 || step % 10 == 0 || step == steps)
                    {
                        Vector current = mobility->GetPosition();

                        std::cout << "[UE-GRADUAL-MOVEMENT] time_ms="
                                  << Simulator::Now().GetMilliSeconds()
                                  << " step=" << step
                                  << " position=("
                                  << current.x << ","
                                  << current.y << ","
                                  << current.z << ")"
                                  << std::endl;
                    }
                });
        }

        // Second journey: UE4 returns towards gNB0.
        const double returnDestinationX = initialPosition.x;

        for (uint32_t step = 1; step <= steps; ++step)
        {
            Simulator::Schedule(
                MilliSeconds(2000 + (step - 1) * 10),
                [mobility, initialPosition, returnDestinationX, step, steps]()
                {
                    double fraction = static_cast<double>(step) / steps;

                    double newX =
                        8.5 +
                        fraction * (returnDestinationX - 8.5);

                    mobility->SetPosition(
                        Vector(newX, initialPosition.y, initialPosition.z));

                    if (step == 1 || step % 10 == 0 || step == steps)
                    {
                        Vector current = mobility->GetPosition();

                        std::cout << "[UE-RETURN-MOVEMENT] time_ms="
                                  << Simulator::Now().GetMilliSeconds()
                                  << " step=" << step
                                  << " position=("
                                  << current.x << ","
                                  << current.y << ","
                                  << current.z << ")"
                                  << std::endl;
                    }
                });
        }

        break;
    }
}
    Simulator::Stop(simTime);
    Simulator::Run();

    /*
     * To check what was installed in the memory, i.e., BWPs of gNB Device, and its configuration.
     * Example is: Node 1 -> Device 0 -> BandwidthPartMap -> {0,1} BWPs -> NrGnbPhy -> Numerology,
    GtkConfigStore config;
    config.ConfigureAttributes ();
    */

    // Print per-flow statistics
    monitor->CheckForLostPackets();
    Ptr<Ipv4FlowClassifier> classifier =
        DynamicCast<Ipv4FlowClassifier>(flowmonHelper.GetClassifier());
    FlowMonitor::FlowStatsContainer stats = monitor->GetFlowStats();

    double averageFlowThroughput = 0.0;
    double averageFlowDelay = 0.0;

    std::ofstream outFile;
    std::string filename = outputDir + "/" + simTag;
    outFile.open(filename.c_str(), std::ofstream::out | std::ofstream::trunc);
    if (!outFile.is_open())
    {
        std::cerr << "Can't open file " << filename << std::endl;
        return 1;
    }

    outFile.setf(std::ios_base::fixed);

    double flowDuration = (simTime - udpAppStartTime).GetSeconds();
    for (auto i = stats.begin(); i != stats.end(); ++i)
    {
        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(i->first);
        std::stringstream protoStream;
        protoStream << (uint16_t)t.protocol;
        if (t.protocol == 6)
        {
            protoStream.str("TCP");
        }
        if (t.protocol == 17)
        {
            protoStream.str("UDP");
        }
        outFile << "Flow " << i->first << " (" << t.sourceAddress << ":" << t.sourcePort << " -> "
                << t.destinationAddress << ":" << t.destinationPort << ") proto "
                << protoStream.str() << "\n";
        outFile << "  Tx Packets: " << i->second.txPackets << "\n";
        outFile << "  Tx Bytes:   " << i->second.txBytes << "\n";
        outFile << "  TxOffered:  " << i->second.txBytes * 8.0 / flowDuration / 1000.0 / 1000.0
                << " Mbps\n";
        outFile << "  Rx Bytes:   " << i->second.rxBytes << "\n";
        if (i->second.rxPackets > 0)
        {
            // Measure the duration of the flow from receiver's perspective
            averageFlowThroughput += i->second.rxBytes * 8.0 / flowDuration / 1000 / 1000;
            averageFlowDelay += 1000 * i->second.delaySum.GetSeconds() / i->second.rxPackets;

            outFile << "  Throughput: " << i->second.rxBytes * 8.0 / flowDuration / 1000 / 1000
                    << " Mbps\n";
            outFile << "  Mean delay:  "
                    << 1000 * i->second.delaySum.GetSeconds() / i->second.rxPackets << " ms\n";
            // outFile << "  Mean upt:  " << i->second.uptSum / i->second.rxPackets / 1000/1000 << "
            // Mbps \n";
            outFile << "  Mean jitter:  "
                    << 1000 * i->second.jitterSum.GetSeconds() / i->second.rxPackets << " ms\n";
        }
        else
        {
            outFile << "  Throughput:  0 Mbps\n";
            outFile << "  Mean delay:  0 ms\n";
            outFile << "  Mean jitter: 0 ms\n";
        }
        outFile << "  Rx Packets: " << i->second.rxPackets << "\n";
    }

    double meanFlowThroughput = averageFlowThroughput / stats.size();
    double meanFlowDelay = averageFlowDelay / stats.size();

    outFile << "\n\n  Mean flow throughput: " << meanFlowThroughput << "\n";
    outFile << "  Mean flow delay: " << meanFlowDelay << "\n";

    outFile.close();

    std::ifstream f(filename.c_str());

    if (f.is_open())
    {
        std::cout << f.rdbuf();
    }

    handoverTraceFile.close();

    Simulator::Destroy();

    if (argc == 0)
    {
        double toleranceMeanFlowThroughput = 0.0001 * 56.258560;
        double toleranceMeanFlowDelay = 0.0001 * 0.553292;

        if (meanFlowThroughput >= 56.258560 - toleranceMeanFlowThroughput &&
            meanFlowThroughput <= 56.258560 + toleranceMeanFlowThroughput &&
            meanFlowDelay >= 0.553292 - toleranceMeanFlowDelay &&
            meanFlowDelay <= 0.553292 + toleranceMeanFlowDelay)
        {
            return EXIT_SUCCESS;
        }
        else
        {
            return EXIT_FAILURE;
        }
    }
    else if (argc == 1 and ueNumPergNb == 9) // called from examples-to-run.py with these parameters
    {
        double toleranceMeanFlowThroughput = 0.0001 * 47.858536;
        double toleranceMeanFlowDelay = 0.0001 * 10.504189;

        if (meanFlowThroughput >= 47.858536 - toleranceMeanFlowThroughput &&
            meanFlowThroughput <= 47.858536 + toleranceMeanFlowThroughput &&
            meanFlowDelay >= 10.504189 - toleranceMeanFlowDelay &&
            meanFlowDelay <= 10.504189 + toleranceMeanFlowDelay)
        {
            return EXIT_SUCCESS;
        }
        else
        {
            return EXIT_FAILURE;
        }
    }
    else
    {
        return EXIT_SUCCESS; // we dont check other parameters configurations at the moment
    }
}
