// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-ltm-preparation.cc
 *
 * @brief Test suite `nr-ltm-preparation`: the preparation of LTM (L1/L2 triggered mobility)
 * candidate cells in live multi-cell simulations, with the ideal and with the real RRC
 * protocol.
 *
 * A static UE is served by a gNB that has two LTM candidate cells, of two other gNBs. The
 * serving gNB must prepare both candidates over Xn (HANDOVER REQUEST with the LTM information,
 * TS 38.423 clause 8.2.1) and give the UE their configurations with one RRCReconfiguration
 * (ltm-Config, TS 38.331 clause 5.3.5.18), which the UE stores. Two scenarios follow:
 *
 * - Release: the serving gNB releases the UE. Both candidates must be cancelled with the
 *   Handover Cancel procedure (TS 38.423 clause 8.2.3) and free their resources, and the UE
 *   must release ltm-Config.
 * - Handover: the serving gNB hands the UE over to one of the candidate cells with an RRC
 *   handover command. The candidates, which were prepared for the source cell, must be
 *   released, and the handover command must release ltm-Config in the UE (TS 38.300 clause
 *   9.2.3.5.1).
 *
 * Reference documents: 3GPP TS 38.300 clause 9.2.3.5, TS 38.331 clause 5.3.5.18, TS 38.423
 * clauses 8.2.1 and 8.2.3.
 */

#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/isotropic-antenna-model.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/nr-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/rng-seed-manager.h"

#include <map>
#include <vector>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("NrLtmPreparationTest");

/**
 * @ingroup nr-test
 *
 * @brief Preparation of LTM candidate cells in a live simulation, and their release.
 */
class NrLtmPreparationTestCase : public TestCase
{
  public:
    /// The scenario of the test case
    enum Scenario
    {
        RELEASE, ///< the serving gNB releases a UE with prepared candidates
        HANDOVER ///< the serving gNB hands the UE over with an RRC handover command
    };

    /**
     * Constructor.
     *
     * @param scenario the scenario
     * @param useIdealRrc whether to use the ideal RRC protocol
     */
    NrLtmPreparationTestCase(Scenario scenario, bool useIdealRrc);

  private:
    void DoRun() override;

    /**
     * @brief Sink of NrGnbRrc/LtmCandidateConfigured
     * @param imsi the IMSI
     * @param cellId the serving cell
     * @param rnti the RNTI
     * @param candidates the number of candidate configurations sent
     */
    void CandidateConfigured(uint64_t imsi, uint16_t cellId, uint16_t rnti, uint8_t candidates);

    /// Sample what the UE and the gNBs store about the candidates
    void SampleCandidates();

    /// Release the UE from its serving gNB (source initiated release)
    void ReleaseUe();

    /// Sample the UE contexts of the gNBs and the candidates of the UE at the end
    void SampleAtEnd();

    Scenario m_scenario; ///< the scenario
    bool m_useIdealRrc;  ///< whether to use the ideal RRC protocol

    Ptr<NrUeRrc> m_ueRrc;            ///< the UE RRC
    NetDeviceContainer m_gnbDevices; ///< the gNBs

    std::vector<uint16_t> m_configuredCells;  ///< serving cell of each ltm-Config sent
    std::vector<uint8_t> m_configuredNumbers; ///< candidates of each ltm-Config sent
    Time m_firstConfigured;                   ///< when the first ltm-Config was sent

    std::map<uint8_t, uint16_t> m_ueCandidatesSampled; ///< candidates of the UE at the sample
    /// candidates of the serving gNB at the sample
    std::map<uint8_t, std::pair<uint16_t, bool>> m_servingCandidatesSampled;
    std::vector<std::size_t> m_joiningAtSample;      ///< prepared UE contexts of the other gNBs
    std::vector<std::size_t> m_contextsAtEnd;        ///< UE contexts of the gNBs at the end
    std::map<uint8_t, uint16_t> m_ueCandidatesAtEnd; ///< candidates of the UE at the end
};

NrLtmPreparationTestCase::NrLtmPreparationTestCase(Scenario scenario, bool useIdealRrc)
    : TestCase(std::string("NR LTM preparation, ") +
               (scenario == RELEASE ? "release of the UE" : "RRC handover of the UE") + ", " +
               (useIdealRrc ? "ideal RRC" : "real RRC")),
      m_scenario(scenario),
      m_useIdealRrc(useIdealRrc)
{
}

void
NrLtmPreparationTestCase::CandidateConfigured(uint64_t /* imsi */,
                                              uint16_t cellId,
                                              uint16_t /* rnti */,
                                              uint8_t candidates)
{
    if (m_configuredCells.empty())
    {
        m_firstConfigured = Simulator::Now();
    }
    m_configuredCells.push_back(cellId);
    m_configuredNumbers.push_back(candidates);
}

void
NrLtmPreparationTestCase::SampleCandidates()
{
    m_ueCandidatesSampled = m_ueRrc->GetLtmCandidateCells();
    Ptr<NrGnbRrc> servingRrc = m_gnbDevices.Get(0)->GetObject<NrGnbNetDevice>()->GetRrc();
    if (servingRrc->HasUeManager(m_ueRrc->GetRnti()))
    {
        m_servingCandidatesSampled =
            servingRrc->GetUeManager(m_ueRrc->GetRnti())->GetLtmCandidateCells();
    }
    m_joiningAtSample.clear();
    for (uint32_t i = 1; i < m_gnbDevices.GetN(); i++)
    {
        std::size_t joining = 0;
        for (const auto& [rnti, ueManager] :
             m_gnbDevices.Get(i)->GetObject<NrGnbNetDevice>()->GetRrc()->GetUeMap())
        {
            if (ueManager->GetState() == NrUeManager::HANDOVER_JOINING && ueManager->IsLtmTarget())
            {
                joining++;
            }
        }
        m_joiningAtSample.push_back(joining);
    }
}

void
NrLtmPreparationTestCase::ReleaseUe()
{
    Ptr<NrGnbRrc> servingRrc = m_gnbDevices.Get(0)->GetObject<NrGnbNetDevice>()->GetRrc();
    if (servingRrc->HasUeManager(m_ueRrc->GetRnti()))
    {
        servingRrc->GetUeManager(m_ueRrc->GetRnti())->SendRrcConnectionRelease();
    }
}

void
NrLtmPreparationTestCase::SampleAtEnd()
{
    m_contextsAtEnd.clear();
    for (uint32_t i = 0; i < m_gnbDevices.GetN(); i++)
    {
        m_contextsAtEnd.push_back(
            m_gnbDevices.Get(i)->GetObject<NrGnbNetDevice>()->GetRrc()->GetUeMap().size());
    }
    m_ueCandidatesAtEnd = m_ueRrc->GetLtmCandidateCells();
}

void
NrLtmPreparationTestCase::DoRun()
{
    const uint32_t previousSeed = RngSeedManager::GetSeed();
    const uint64_t previousRun = RngSeedManager::GetRun();
    Config::Reset();
    Config::SetDefault("ns3::NrGnbPhy::TxPower", DoubleValue(20));
    Config::SetDefault("ns3::NrUePhy::EnableUplinkPowerControl", BooleanValue(false));
    Config::SetDefault("ns3::NrGnbRrc::EnableLtm", BooleanValue(true));

    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    nrHelper->SetAttribute("UseIdealRrc", BooleanValue(m_useIdealRrc));
    nrHelper->SetSchedulerTypeId(TypeId::LookupByName("ns3::NrMacSchedulerTdmaRR"));
    nrHelper->SetHandoverAlgorithmType("ns3::NrNoOpHandoverAlgorithm");

    NodeContainer gnbNodes;
    gnbNodes.Create(3);
    NodeContainer ueNodes;
    ueNodes.Create(1);

    Ptr<NrPointToPointEpcHelper> epcHelper = CreateObject<NrPointToPointEpcHelper>();
    nrHelper->SetEpcHelper(epcHelper);

    // The gNBs are on a 400 m triangle and the UE is in the middle
    Ptr<ListPositionAllocator> positionAlloc = CreateObject<ListPositionAllocator>();
    positionAlloc->Add(Vector(0, 0, 0));
    positionAlloc->Add(Vector(400, 0, 0));
    positionAlloc->Add(Vector(200, 350, 0));
    positionAlloc->Add(Vector(200, 110, 0));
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

    m_gnbDevices = nrHelper->InstallGnbDevice(gnbNodes, allBwps);
    nrHelper->AssignStreams({.gnbDevs = m_gnbDevices});
    std::vector<uint16_t> cellIds;
    for (uint32_t i = 0; i < m_gnbDevices.GetN(); i++)
    {
        Ptr<NrGnbNetDevice> gnbDevice = m_gnbDevices.Get(i)->GetObject<NrGnbNetDevice>();
        cellIds.push_back(gnbDevice->GetCellId());
        Ptr<NrGnbRrc> gnbRrc = gnbDevice->GetRrc();
        gnbRrc->SetAttribute("AdmitHandoverRequest", BooleanValue(true));
        gnbRrc->TraceConnectWithoutContext(
            "LtmCandidateConfigured",
            MakeCallback(&NrLtmPreparationTestCase::CandidateConfigured, this));
    }
    // The cells of the two other gNBs are the LTM candidates of the UEs of gNB 0
    Ptr<NrGnbRrc> servingRrc = m_gnbDevices.Get(0)->GetObject<NrGnbNetDevice>()->GetRrc();
    servingRrc->AddLtmCandidate(0, cellIds.at(1));
    servingRrc->AddLtmCandidate(1, cellIds.at(2));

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

    nrHelper->AttachToGnb(ueDevices.Get(0), m_gnbDevices.Get(0));
    nrHelper->AddXnInterface(gnbNodes);

    m_ueRrc = ueDevices.Get(0)->GetObject<NrUeNetDevice>()->GetRrc();

    using Self = NrLtmPreparationTestCase;
    const Time eventTime = Seconds(1.0);
    Simulator::Schedule(eventTime - MilliSeconds(1), &Self::SampleCandidates, this);
    if (m_scenario == RELEASE)
    {
        Simulator::Schedule(eventTime, &Self::ReleaseUe, this);
    }
    else
    {
        nrHelper->HandoverRequest(eventTime,
                                  ueDevices.Get(0),
                                  m_gnbDevices.Get(0),
                                  m_gnbDevices.Get(1));
    }
    // A released UE selects a cell and connects again: the release is checked before it does
    const Time stopTime = eventTime + MilliSeconds(m_scenario == RELEASE ? 20 : 500);
    Simulator::Schedule(stopTime - MilliSeconds(1), &Self::SampleAtEnd, this);

    Simulator::Stop(stopTime);
    Simulator::Run();

    const NrUeRrc::State ueState = m_ueRrc->GetState();
    const uint16_t ueCellId = m_ueRrc->GetCellId();

    m_ueRrc = nullptr;
    m_gnbDevices = NetDeviceContainer();
    Simulator::Destroy();
    RngSeedManager::SetSeed(previousSeed);
    RngSeedManager::SetRun(previousRun);

    // TS 38.300 clause 9.2.3.5.2, steps 1 and 2: both candidates were prepared and the UE was
    // given their configurations in one RRCReconfiguration
    NS_TEST_ASSERT_MSG_EQ(m_configuredCells.size(), 1, "one ltm-Config was to be sent");
    NS_TEST_ASSERT_MSG_EQ(m_configuredCells.front(), cellIds.at(0), "by the serving cell");
    NS_TEST_ASSERT_MSG_EQ(+m_configuredNumbers.front(), 2, "with both candidates");
    NS_TEST_ASSERT_MSG_LT(m_firstConfigured, eventTime, "before the UE is released or handed over");

    NS_TEST_ASSERT_MSG_EQ(m_servingCandidatesSampled.size(),
                          2,
                          "the serving gNB has two candidates");
    for (uint8_t candidateId : {0, 1})
    {
        NS_TEST_ASSERT_MSG_EQ(m_servingCandidatesSampled.count(candidateId),
                              1,
                              "the serving gNB lacks candidate " << +candidateId);
        NS_TEST_ASSERT_MSG_EQ(m_servingCandidatesSampled.at(candidateId).first,
                              cellIds.at(candidateId + 1),
                              "cell of candidate " << +candidateId);
        NS_TEST_ASSERT_MSG_EQ(m_servingCandidatesSampled.at(candidateId).second,
                              true,
                              "candidate " << +candidateId << " is not configured in the UE");
        // The UE knows the candidate as ltm-CandidateId candidateId + 1
        NS_TEST_ASSERT_MSG_EQ(m_ueCandidatesSampled.count(candidateId + 1),
                              1,
                              "the UE did not store ltm-CandidateId " << candidateId + 1);
        NS_TEST_ASSERT_MSG_EQ(m_ueCandidatesSampled.at(candidateId + 1),
                              cellIds.at(candidateId + 1),
                              "cell of ltm-CandidateId " << candidateId + 1);
    }
    NS_TEST_ASSERT_MSG_EQ(m_ueCandidatesSampled.size(), 2, "the UE stores two candidates");
    NS_TEST_ASSERT_MSG_EQ(m_joiningAtSample.size(), 2, "two candidate gNBs");
    NS_TEST_ASSERT_MSG_EQ(m_joiningAtSample.at(0), 1, "gNB 1 holds no prepared UE context");
    NS_TEST_ASSERT_MSG_EQ(m_joiningAtSample.at(1), 1, "gNB 2 holds no prepared UE context");

    // The candidates were prepared for the serving cell: they are released with the UE, or
    // when it is handed over (TS 38.300 clause 9.2.3.5.1), and the UE releases ltm-Config
    NS_TEST_ASSERT_MSG_EQ(m_contextsAtEnd.size(), 3, "three gNBs");
    NS_TEST_ASSERT_MSG_EQ(m_contextsAtEnd.at(0), 0, "gNB 0 kept the UE context");
    NS_TEST_ASSERT_MSG_EQ(m_contextsAtEnd.at(2), 0, "gNB 2 kept the prepared UE context");
    NS_TEST_ASSERT_MSG_EQ(m_ueCandidatesAtEnd.size(), 0, "the UE kept LTM candidates");
    NS_TEST_ASSERT_MSG_EQ(m_configuredCells.size(), 1, "no other ltm-Config was to be sent");
    if (m_scenario == RELEASE)
    {
        NS_TEST_ASSERT_MSG_EQ(m_contextsAtEnd.at(1), 0, "gNB 1 kept the prepared UE context");
    }
    else
    {
        NS_TEST_ASSERT_MSG_EQ(m_contextsAtEnd.at(1), 1, "gNB 1 does not serve the UE alone");
        NS_TEST_ASSERT_MSG_EQ(ueCellId, cellIds.at(1), "the UE is not served by the target cell");
        NS_TEST_ASSERT_MSG_EQ(ueState, NrUeRrc::CONNECTED_NORMALLY, "the UE is not connected");
    }
}

/**
 * @ingroup nr-test
 *
 * @brief The `nr-ltm-preparation` test suite.
 */
class NrLtmPreparationTestSuite : public TestSuite
{
  public:
    NrLtmPreparationTestSuite()
        : TestSuite("nr-ltm-preparation", Type::SYSTEM)
    {
        using Case = NrLtmPreparationTestCase;
        for (bool useIdealRrc : {true, false})
        {
            AddTestCase(new Case(Case::RELEASE, useIdealRrc), Duration::QUICK);
            AddTestCase(new Case(Case::HANDOVER, useIdealRrc), Duration::QUICK);
        }
    }
};

/// Static instance of the test suite
static NrLtmPreparationTestSuite g_nrLtmPreparationTestSuite;
