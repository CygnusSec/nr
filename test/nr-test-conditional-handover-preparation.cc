// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-conditional-handover-preparation.cc
 *
 * @brief Test suite `nr-conditional-handover-preparation`: the preparation of conditional
 * handover (CHO) candidates in live multi-cell simulations, with the ideal and with the real
 * RRC protocol.
 *
 * The gNBs use NrConditionalHandoverAlgorithm, which makes the source gNB prepare the reported
 * neighbour cells as candidates (HANDOVER REQUEST with the Conditional Handover Information
 * Request IE, TS 38.423 clause 8.2.1) and configure the UE with the conditional
 * reconfiguration (TS 38.331 clause 5.3.5.13). The UE stores the candidates. A static UE has
 * two neighbour cells, with an execution condition that cannot be fulfilled. Two scenarios
 * are run:
 *
 * - Release: the source gNB releases the UE. Both candidates must be cancelled with the
 *   Handover Cancel procedure (TS 38.423 clause 8.2.3) and free their resources.
 * - Validity: the candidate gNBs keep a prepared candidate for a limited time. When it
 *   elapses they must release it and tell the source with the Conditional Handover Cancel
 *   procedure (TS 38.423 clause 8.2.9).
 *
 * Reference documents: 3GPP TS 38.300 clause 9.2.3.4, TS 38.331 clause 5.3.5.13, TS 38.423
 * clauses 8.2.1, 8.2.3 and 8.2.9.
 */

#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/isotropic-antenna-model.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/nr-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/rng-seed-manager.h"

#include <vector>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("NrConditionalHandoverPreparationTest");

/**
 * @ingroup nr-test
 *
 * @brief Preparation of conditional handover candidates in a live simulation, and their
 * cancellation by the source or by the candidate.
 */
class NrConditionalHandoverPreparationTestCase : public TestCase
{
  public:
    /// The scenario of the test case
    enum Scenario
    {
        RELEASE, ///< the source releases a UE with prepared candidates
        VALIDITY ///< the candidates release the resources the UE does not use
    };

    /**
     * Constructor.
     *
     * @param scenario the scenario
     * @param useIdealRrc whether to use the ideal RRC protocol
     */
    NrConditionalHandoverPreparationTestCase(Scenario scenario, bool useIdealRrc);

  private:
    void DoRun() override;

    /// A traced event
    struct Record
    {
        Time time;            ///< when the trace fired
        uint16_t cellId;      ///< the cell of the node that fired it
        uint16_t otherCellId; ///< the candidate cell, 0 if not applicable
    };

    /**
     * @param log a list of traced events
     * @param cellId the cell of the node that fired the trace
     * @param otherCellId the candidate cell
     * @return the first event of the list with these cells, or nullptr
     */
    static const Record* Find(const std::vector<Record>& log,
                              uint16_t cellId,
                              uint16_t otherCellId);

    /**
     * @brief Sink of the traces with the signature (IMSI, cell ID, RNTI, other cell ID)
     * @param log where to record the event
     * @param imsi the IMSI
     * @param cellId the cell of the node that fired the trace
     * @param rnti the RNTI
     * @param otherCellId the candidate cell
     */
    void CellPairEvent(std::vector<Record>* log,
                       uint64_t imsi,
                       uint16_t cellId,
                       uint16_t rnti,
                       uint16_t otherCellId);

    /**
     * @brief Sink of the traces with the signature (IMSI, cell ID, RNTI)
     * @param log where to record the event
     * @param imsi the IMSI
     * @param cellId the cell of the node that fired the trace
     * @param rnti the RNTI
     */
    void CellEvent(std::vector<Record>* log, uint64_t imsi, uint16_t cellId, uint16_t rnti);

    /// Sample what the UE and the gNBs store about the candidates
    void SampleCandidates();

    /// Release the UE from its serving gNB (source initiated release)
    void ReleaseUe();

    /// Count the UE contexts of the candidate gNBs after the release
    void SampleAfterRelease();

    Scenario m_scenario; ///< the scenario
    bool m_useIdealRrc;  ///< whether to use the ideal RRC protocol

    Ptr<NrUeRrc> m_ueRrc;            ///< the UE RRC
    NetDeviceContainer m_gnbDevices; ///< the gNBs

    std::vector<Record> m_gnbHandoverStart;     ///< gNB: handover command sent
    std::vector<Record> m_gnbChoPreparation;    ///< gNB: candidate requested
    std::vector<Record> m_gnbChoConfigured;     ///< gNB: candidate configured in the UE
    std::vector<Record> m_gnbChoCancel;         ///< gNB: candidate cancelled
    std::vector<Record> m_gnbConnectionRelease; ///< gNB: UE context removed

    bool m_ueAttemptCondReconfig{false};             ///< attemptCondReconfig sampled at the UE
    std::vector<uint16_t> m_ueCandidatesSampled;     ///< candidate cells of the UE at the sample
    std::size_t m_sourceCandidatesSampled{0};        ///< candidates of the source at the sample
    std::vector<std::size_t> m_joiningAtSample;      ///< prepared UE contexts of the other gNBs
    std::vector<std::size_t> m_contextsAfterRelease; ///< UE contexts of the other gNBs
};

NrConditionalHandoverPreparationTestCase::NrConditionalHandoverPreparationTestCase(
    Scenario scenario,
    bool useIdealRrc)
    : TestCase(std::string("NR conditional handover preparation, ") +
               (scenario == RELEASE ? "cancel upon release of the UE"
                                    : "release by the candidate after its validity") +
               ", " + (useIdealRrc ? "ideal RRC" : "real RRC")),
      m_scenario(scenario),
      m_useIdealRrc(useIdealRrc)
{
}

const NrConditionalHandoverPreparationTestCase::Record*
NrConditionalHandoverPreparationTestCase::Find(const std::vector<Record>& log,
                                               uint16_t cellId,
                                               uint16_t otherCellId)
{
    for (const auto& record : log)
    {
        if (record.cellId == cellId && record.otherCellId == otherCellId)
        {
            return &record;
        }
    }
    return nullptr;
}

void
NrConditionalHandoverPreparationTestCase::CellPairEvent(std::vector<Record>* log,
                                                        uint64_t /* imsi */,
                                                        uint16_t cellId,
                                                        uint16_t /* rnti */,
                                                        uint16_t otherCellId)
{
    log->push_back({Simulator::Now(), cellId, otherCellId});
}

void
NrConditionalHandoverPreparationTestCase::CellEvent(std::vector<Record>* log,
                                                    uint64_t /* imsi */,
                                                    uint16_t cellId,
                                                    uint16_t /* rnti */)
{
    log->push_back({Simulator::Now(), cellId, 0});
}

void
NrConditionalHandoverPreparationTestCase::SampleCandidates()
{
    m_ueCandidatesSampled = m_ueRrc->GetCondReconfigCandidateCells();
    m_ueAttemptCondReconfig = m_ueRrc->IsAttemptCondReconfigConfigured();
    Ptr<NrGnbRrc> sourceRrc = m_gnbDevices.Get(0)->GetObject<NrGnbNetDevice>()->GetRrc();
    if (sourceRrc->HasUeManager(m_ueRrc->GetRnti()))
    {
        m_sourceCandidatesSampled =
            sourceRrc->GetUeManager(m_ueRrc->GetRnti())->GetChoCandidateCells().size();
    }
    m_joiningAtSample.clear();
    for (uint32_t i = 1; i < m_gnbDevices.GetN(); i++)
    {
        std::size_t joining = 0;
        for (const auto& [rnti, ueManager] :
             m_gnbDevices.Get(i)->GetObject<NrGnbNetDevice>()->GetRrc()->GetUeMap())
        {
            if (ueManager->GetState() == NrUeManager::HANDOVER_JOINING && ueManager->IsChoTarget())
            {
                joining++;
            }
        }
        m_joiningAtSample.push_back(joining);
    }
}

void
NrConditionalHandoverPreparationTestCase::ReleaseUe()
{
    Ptr<NrGnbRrc> sourceRrc = m_gnbDevices.Get(0)->GetObject<NrGnbNetDevice>()->GetRrc();
    if (sourceRrc->HasUeManager(m_ueRrc->GetRnti()))
    {
        sourceRrc->GetUeManager(m_ueRrc->GetRnti())->SendRrcConnectionRelease();
    }
}

void
NrConditionalHandoverPreparationTestCase::SampleAfterRelease()
{
    m_contextsAfterRelease.clear();
    for (uint32_t i = 1; i < m_gnbDevices.GetN(); i++)
    {
        m_contextsAfterRelease.push_back(
            m_gnbDevices.Get(i)->GetObject<NrGnbNetDevice>()->GetRrc()->GetUeMap().size());
    }
}

void
NrConditionalHandoverPreparationTestCase::DoRun()
{
    const uint32_t previousSeed = RngSeedManager::GetSeed();
    const uint64_t previousRun = RngSeedManager::GetRun();
    Config::Reset();
    Config::SetDefault("ns3::NrGnbPhy::TxPower", DoubleValue(20));
    Config::SetDefault("ns3::NrUePhy::EnableUplinkPowerControl", BooleanValue(false));
    const Time validity = MilliSeconds(700);
    if (m_scenario == VALIDITY)
    {
        Config::SetDefault("ns3::NrGnbRrc::ChoCandidateValidity", TimeValue(validity));
    }

    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    nrHelper->SetAttribute("UseIdealRrc", BooleanValue(m_useIdealRrc));
    nrHelper->SetSchedulerTypeId(TypeId::LookupByName("ns3::NrMacSchedulerTdmaRR"));

    nrHelper->SetHandoverAlgorithmType("ns3::NrConditionalHandoverAlgorithm");
    nrHelper->SetHandoverAlgorithmAttribute("MaxCandidates", UintegerValue(2));
    nrHelper->SetHandoverAlgorithmAttribute("AttemptCondReconfig", BooleanValue(true));
    nrHelper->SetHandoverAlgorithmAttribute("Hysteresis", DoubleValue(0.0));
    // condEventA4 with a threshold that no cell reaches: the execution condition of the
    // candidates cannot be fulfilled
    nrHelper->SetHandoverAlgorithmAttribute(
        "CondEvent",
        EnumValue(NrConditionalHandoverAlgorithm::COND_EVENT_A4));
    nrHelper->SetHandoverAlgorithmAttribute("A4Threshold", DoubleValue(-40.0));

    const double distance = 1000.0; // m

    NodeContainer gnbNodes;
    gnbNodes.Create(3);
    NodeContainer ueNodes;
    ueNodes.Create(1);

    Ptr<NrPointToPointEpcHelper> epcHelper = CreateObject<NrPointToPointEpcHelper>();
    nrHelper->SetEpcHelper(epcHelper);

    // gNB 0 and gNB 1 are on the X axis, at 1000 m and 2000 m. gNB 2 is 800 m off the axis,
    // abreast of gNB 0.
    Ptr<ListPositionAllocator> gnbPositionAlloc = CreateObject<ListPositionAllocator>();
    gnbPositionAlloc->Add(Vector(distance, 0, 0));
    gnbPositionAlloc->Add(Vector(2 * distance, 0, 0));
    gnbPositionAlloc->Add(Vector(distance, 800, 0));
    MobilityHelper gnbMobility;
    gnbMobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    gnbMobility.SetPositionAllocator(gnbPositionAlloc);
    gnbMobility.Install(gnbNodes);

    // A static UE, 300 m from gNB 0 and 700 m from gNB 1
    MobilityHelper ueMobility;
    ueMobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    ueMobility.Install(ueNodes);
    ueNodes.Get(0)->GetObject<MobilityModel>()->SetPosition(Vector(1300, 10, 0));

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
    for (auto it = m_gnbDevices.Begin(); it != m_gnbDevices.End(); ++it)
    {
        Ptr<NrGnbRrc> gnbRrc = (*it)->GetObject<NrGnbNetDevice>()->GetRrc();
        gnbRrc->SetAttribute("AdmitHandoverRequest", BooleanValue(true));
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

    nrHelper->AttachToGnb(ueDevices.Get(0), m_gnbDevices.Get(0));
    nrHelper->AddXnInterface(gnbNodes);

    std::vector<uint16_t> cellIds;
    using Self = NrConditionalHandoverPreparationTestCase;
    for (uint32_t i = 0; i < m_gnbDevices.GetN(); i++)
    {
        Ptr<NrGnbNetDevice> gnbDevice = m_gnbDevices.Get(i)->GetObject<NrGnbNetDevice>();
        cellIds.push_back(gnbDevice->GetCellId());
        Ptr<NrGnbRrc> gnbRrc = gnbDevice->GetRrc();
        gnbRrc->TraceConnectWithoutContext(
            "HandoverStart",
            MakeCallback(&Self::CellPairEvent, this).Bind(&m_gnbHandoverStart));
        gnbRrc->TraceConnectWithoutContext(
            "ChoPreparation",
            MakeCallback(&Self::CellPairEvent, this).Bind(&m_gnbChoPreparation));
        gnbRrc->TraceConnectWithoutContext(
            "ChoConfigured",
            MakeCallback(&Self::CellPairEvent, this).Bind(&m_gnbChoConfigured));
        gnbRrc->TraceConnectWithoutContext(
            "ChoCandidateCancel",
            MakeCallback(&Self::CellPairEvent, this).Bind(&m_gnbChoCancel));
        gnbRrc->TraceConnectWithoutContext(
            "NotifyConnectionRelease",
            MakeCallback(&Self::CellEvent, this).Bind(&m_gnbConnectionRelease));
    }
    const uint16_t sourceCellId = cellIds.at(0);

    m_ueRrc = ueDevices.Get(0)->GetObject<NrUeNetDevice>()->GetRrc();

    const Time eventTime = Seconds(2.0);
    Time stopTime;
    if (m_scenario == RELEASE)
    {
        Simulator::Schedule(eventTime - MilliSeconds(1), &Self::SampleCandidates, this);
        Simulator::Schedule(eventTime, &Self::ReleaseUe, this);
        Simulator::Schedule(eventTime + MilliSeconds(20), &Self::SampleAfterRelease, this);
        stopTime = eventTime + MilliSeconds(50);
    }
    else
    {
        stopTime = Seconds(3.0);
    }

    Simulator::Stop(stopTime);
    Simulator::Run();

    const NrUeRrc::State ueState = m_ueRrc->GetState();
    const uint16_t ueCellId = m_ueRrc->GetCellId();

    m_ueRrc = nullptr;
    m_gnbDevices = NetDeviceContainer();
    Simulator::Destroy();
    RngSeedManager::SetSeed(previousSeed);
    RngSeedManager::SetRun(previousRun);

    // TS 38.300 clause 9.2.3.4.2, steps 3 to 6: the candidates were requested from their gNBs
    // and, once acknowledged, configured in the UE
    for (uint16_t candidate : {cellIds.at(1), cellIds.at(2)})
    {
        const Record* requested = Find(m_gnbChoPreparation, sourceCellId, candidate);
        NS_TEST_ASSERT_MSG_EQ((requested != nullptr),
                              true,
                              "the source did not request candidate cell " << candidate);
        const Record* configured = Find(m_gnbChoConfigured, sourceCellId, candidate);
        NS_TEST_ASSERT_MSG_EQ((configured != nullptr),
                              true,
                              "the source did not configure the UE with candidate cell "
                                  << candidate);
        NS_TEST_ASSERT_MSG_LT(requested->time,
                              configured->time,
                              "candidate cell " << candidate
                                                << " was configured before it was prepared");
    }
    // The source never commands a handover: the gNB HandoverStart trace fires when a handover
    // command is sent to a UE
    NS_TEST_ASSERT_MSG_EQ(m_gnbHandoverStart.size(),
                          0,
                          "a gNB sent a handover command: the handover is not conditional");

    if (m_scenario == RELEASE)
    {
        NS_TEST_ASSERT_MSG_EQ(m_ueCandidatesSampled.size(),
                              2,
                              "the UE stored both candidates in VarConditionalReconfig");
        for (uint16_t candidate : {cellIds.at(1), cellIds.at(2)})
        {
            NS_TEST_ASSERT_MSG_EQ(
                std::count(m_ueCandidatesSampled.begin(), m_ueCandidatesSampled.end(), candidate),
                1,
                "the UE did not store candidate cell " << candidate);
        }
        NS_TEST_ASSERT_MSG_EQ(m_ueAttemptCondReconfig, true, "attemptCondReconfig is configured");
        NS_TEST_ASSERT_MSG_EQ(m_sourceCandidatesSampled, 2, "the source has two candidates");
        NS_TEST_ASSERT_MSG_EQ(m_joiningAtSample.size(), 2, "two candidate gNBs");
        NS_TEST_ASSERT_MSG_EQ(m_joiningAtSample.at(0), 1, "gNB 1 holds no prepared UE context");
        NS_TEST_ASSERT_MSG_EQ(m_joiningAtSample.at(1), 1, "gNB 2 holds no prepared UE context");

        // TS 38.300 clause 9.2.3.4.2, step 8c, and TS 38.423 clause 8.2.3: the source cancels
        // the candidates of the UE it releases, which free their resources
        for (uint16_t candidate : {cellIds.at(1), cellIds.at(2)})
        {
            bool cancelled = false;
            for (const auto& record : m_gnbChoCancel)
            {
                cancelled =
                    cancelled || (record.cellId == sourceCellId &&
                                  record.otherCellId == candidate && record.time >= eventTime);
            }
            NS_TEST_ASSERT_MSG_EQ(cancelled,
                                  true,
                                  "candidate cell " << candidate
                                                    << " was not cancelled upon the release");
        }
        NS_TEST_ASSERT_MSG_EQ(m_contextsAfterRelease.size(), 2, "two candidate gNBs");
        NS_TEST_ASSERT_MSG_EQ(m_contextsAfterRelease.at(0), 0, "gNB 1 kept the UE context");
        NS_TEST_ASSERT_MSG_EQ(m_contextsAfterRelease.at(1), 0, "gNB 2 kept the UE context");
    }
    else
    {
        // TS 38.423 clause 8.2.9: each candidate releases the prepared resources when their
        // validity elapses and the source learns it from the CONDITIONAL HANDOVER CANCEL
        for (uint16_t candidate : {cellIds.at(1), cellIds.at(2)})
        {
            const Record* requested = Find(m_gnbChoPreparation, sourceCellId, candidate);
            const Record* released = Find(m_gnbConnectionRelease, candidate, 0);
            NS_TEST_ASSERT_MSG_EQ((released != nullptr),
                                  true,
                                  "candidate cell " << candidate
                                                    << " kept the prepared UE context");
            NS_TEST_ASSERT_MSG_GT_OR_EQ(
                released->time,
                requested->time + validity,
                "candidate cell " << candidate << " released the UE context before its validity");
            NS_TEST_ASSERT_MSG_LT(released->time,
                                  requested->time + validity + MilliSeconds(50),
                                  "candidate cell " << candidate
                                                    << " released the UE context too late");
            const Record* cancelled = Find(m_gnbChoCancel, sourceCellId, candidate);
            NS_TEST_ASSERT_MSG_EQ((cancelled != nullptr),
                                  true,
                                  "the source was not told that candidate cell "
                                      << candidate << " released the UE context");
            NS_TEST_ASSERT_MSG_GT_OR_EQ(cancelled->time,
                                        released->time,
                                        "the source cancelled candidate cell "
                                            << candidate << " before the candidate did");
            NS_TEST_ASSERT_MSG_LT(cancelled->time,
                                  released->time + MilliSeconds(50),
                                  "the CONDITIONAL HANDOVER CANCEL of cell " << candidate
                                                                             << " was late");
        }
        // The UE is still served by the source
        NS_TEST_ASSERT_MSG_EQ(ueCellId, sourceCellId, "the UE left the source cell");
        NS_TEST_ASSERT_MSG_EQ(ueState, NrUeRrc::CONNECTED_NORMALLY, "the UE is not connected");
    }
}

/**
 * @ingroup nr-test
 *
 * @brief The `nr-conditional-handover-preparation` test suite.
 */
class NrConditionalHandoverPreparationTestSuite : public TestSuite
{
  public:
    NrConditionalHandoverPreparationTestSuite()
        : TestSuite("nr-conditional-handover-preparation", Type::SYSTEM)
    {
        using Case = NrConditionalHandoverPreparationTestCase;
        for (bool useIdealRrc : {true, false})
        {
            AddTestCase(new Case(Case::RELEASE, useIdealRrc), Duration::QUICK);
            AddTestCase(new Case(Case::VALIDITY, useIdealRrc), Duration::QUICK);
        }
    }
};

/// Static instance of the test suite
static NrConditionalHandoverPreparationTestSuite g_nrConditionalHandoverPreparationTestSuite;
