// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-trace-results-folder-test.cc
 *
 * @brief Verify that NrHelper redirects trace output files to a configured results folder.
 */

#include "ns3/application-container.h"
#include "ns3/boolean.h"
#include "ns3/config.h"
#include "ns3/double.h"
#include "ns3/internet-stack-helper.h"
#include "ns3/ipv4-interface-container.h"
#include "ns3/mobility-helper.h"
#include "ns3/mobility-model.h"
#include "ns3/net-device-container.h"
#include "ns3/node-container.h"
#include "ns3/nr-bearer-stats-calculator.h"
#include "ns3/nr-helper.h"
#include "ns3/nr-point-to-point-epc-helper.h"
#include "ns3/nstime.h"
#include "ns3/simulator.h"
#include "ns3/test.h"
#include "ns3/udp-client-server-helper.h"
#include "ns3/uinteger.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace ns3;

/**
 * @ingroup nr-test
 *
 * @brief Run a small NR data flow and verify representative trace files are redirected.
 */
class NrTraceResultsFolderTestCase : public TestCase
{
  public:
    NrTraceResultsFolderTestCase();

  private:
    void DoRun() override;
    void DoTeardown() override;

    std::filesystem::path m_resultsDirectory; //!< Temporary directory for trace output files
};

NrTraceResultsFolderTestCase::NrTraceResultsFolderTestCase()
    : TestCase("NrHelper redirects trace output files to the configured results folder")
{
}

void
NrTraceResultsFolderTestCase::DoRun()
{
    namespace fs = std::filesystem;

    Config::Reset();
    Config::SetDefault("ns3::NrSpectrumPhy::DataErrorModelEnabled", BooleanValue(false));
    Config::SetDefault("ns3::NrHelper::UseIdealRrc", BooleanValue(true));
    Config::SetDefault("ns3::NrGnbPhy::TxPower", DoubleValue(30.0));
    Config::SetDefault("ns3::NrUePhy::TxPower", DoubleValue(23.0));

    m_resultsDirectory = CreateTempDirFilename("nr-trace-results");
    fs::create_directories(m_resultsDirectory);
    const std::string resultsFolder = m_resultsDirectory.string() + fs::path::preferred_separator;

    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    Ptr<NrPointToPointEpcHelper> nrEpcHelper = CreateObject<NrPointToPointEpcHelper>();
    nrHelper->SetEpcHelper(nrEpcHelper);
    nrHelper->SetResultsFolder(resultsFolder);

    auto bandwidthAndBwps = nrHelper->CreateBandwidthParts({{2.8e9, 5e6, 1}}, "UMa");

    NodeContainer gnbNodes;
    gnbNodes.Create(1);
    NodeContainer ueNodes;
    ueNodes.Create(1);

    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(gnbNodes);
    mobility.Install(ueNodes);
    gnbNodes.Get(0)->GetObject<MobilityModel>()->SetPosition({0.0, 0.0, 0.0});
    ueNodes.Get(0)->GetObject<MobilityModel>()->SetPosition({1.0, 0.0, 0.0});

    NetDeviceContainer gnbDevices = nrHelper->InstallGnbDevice(gnbNodes, bandwidthAndBwps.second);
    NetDeviceContainer ueDevices = nrHelper->InstallUeDevice(ueNodes, bandwidthAndBwps.second);

    InternetStackHelper internet;
    internet.Install(ueNodes);
    Ipv4InterfaceContainer ueInterfaces = nrEpcHelper->AssignUeIpv4Address(ueDevices);

    nrHelper->AttachToGnb(ueDevices.Get(0), gnbDevices.Get(0));

    Ptr<Node> remoteHost = nrEpcHelper->SetupRemoteHost("100Gb/s", 30000, MilliSeconds(10)).first;

    constexpr uint16_t port = 2001;
    UdpServerHelper server(port);
    ApplicationContainer serverApps = server.Install(ueNodes.Get(0));
    serverApps.Start(MilliSeconds(40));
    serverApps.Stop(MilliSeconds(300));

    UdpClientHelper client(ueInterfaces.GetAddress(0), port);
    client.SetAttribute("MaxPackets", UintegerValue(100));
    client.SetAttribute("Interval", TimeValue(MilliSeconds(1)));
    client.SetAttribute("PacketSize", UintegerValue(100));
    ApplicationContainer clientApps = client.Install(remoteHost);
    clientApps.Start(MilliSeconds(40));
    clientApps.Stop(MilliSeconds(300));

    nrHelper->EnableTraces();

    Simulator::Stop(MilliSeconds(350));
    Simulator::Run();
    nrHelper->GetRlcStatsCalculator()->Dispose();
    nrHelper->GetPdcpStatsCalculator()->Dispose();
    Simulator::Destroy();

    const std::vector<std::string> expectedFiles = {
        "DlDataSinr.txt",
        "RxPacketTrace.txt",
        "RxedGnbMacCtrlMsgsTrace.txt",
        "NrDlMacStats.txt",
        "NrDlTxRlcStats.txt",
        "NrDlPdcpTxStats.txt",
        "NrDlRlcStatsE2E.txt",
        "NrDlPdcpStatsE2E.txt",
    };

    for (const auto& filename : expectedFiles)
    {
        const fs::path expectedPath = m_resultsDirectory / filename;
        NS_TEST_ASSERT_MSG_EQ(fs::exists(expectedPath),
                              true,
                              "Expected trace file was not created: " << expectedPath);

        std::ifstream traceFile(expectedPath);
        std::string header;
        std::string firstDataRow;
        const bool hasHeader = static_cast<bool>(std::getline(traceFile, header));
        const bool hasData = static_cast<bool>(std::getline(traceFile, firstDataRow));
        NS_TEST_ASSERT_MSG_EQ(hasHeader, true, "Trace file has no header: " << expectedPath);
        NS_TEST_ASSERT_MSG_EQ(hasData, true, "Trace file has no data row: " << expectedPath);
    }
}

void
NrTraceResultsFolderTestCase::DoTeardown()
{
    Simulator::Destroy();
    Config::Reset();

    std::error_code error;
    std::filesystem::remove_all(m_resultsDirectory, error);
}

/**
 * @ingroup nr-test
 *
 * @brief Test suite for the shared NR trace results folder.
 */
class NrTraceResultsFolderTestSuite : public TestSuite
{
  public:
    NrTraceResultsFolderTestSuite()
        : TestSuite("nr-trace-results-folder", Type::SYSTEM)
    {
        AddTestCase(new NrTraceResultsFolderTestCase, TestCase::Duration::QUICK);
    }
};

static NrTraceResultsFolderTestSuite
    g_nrTraceResultsFolderTestSuite; //!< Static variable for test registration
