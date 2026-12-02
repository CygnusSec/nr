// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-xnap-runtime.cc
 *
 * @brief Test suite `nr-xnap-runtime`: end-to-end runtime exercise of the XnAP Xn Setup
 * elementary procedure (3GPP TS 38.423 clause 8.4.1, messages of clauses 9.1.3.1/9.1.3.2)
 * over live Xn-C sockets (UDP in the model; SCTP per 3GPP TS 38.422 is not modelled).
 *
 * Unlike the `nr-xnap-conformance` suite, which round-trips the message headers in memory,
 * this suite builds a real two-gNB topology (two nodes joined by a point-to-point link, each
 * carrying an NrEpcXn entity bound to a UDP Xn-C socket) and drives the Xn interface
 * association through NrEpcXn::AddXnInterface. When the EnableXnSetup attribute is set, adding
 * the Xn interface triggers an XN SETUP REQUEST / XN SETUP RESPONSE exchange that actually
 * traverses the sockets; each NrEpcXn then stores the served-cell advertisement received from
 * its peer. The test asserts that, with the procedure enabled, each gNB has stored the peer's
 * served cell, and that, with it disabled (the default), neither gNB stores anything and the
 * legacy behaviour is unchanged.
 *
 * The suite also drives UE-associated messages through the same sockets and checks what the
 * receiving NrEpcXn hands to its SAP user: the HANDOVER CANCEL is delivered as the initiating
 * message of a class 2 procedure (TS 38.423 clause 8.2.3), the UE CONTEXT RELEASE reaches the
 * source with the source and target cell IDs set (TS 38.423 clause 8.2.7), the SN STATUS
 * TRANSFER carries an 18-bit PDCP SN COUNT (TS 38.423 clause 9.2.1.14), and the HANDOVER
 * SUCCESS and EARLY STATUS TRANSFER of a DAPS handover are delivered (clauses 8.2.8 and
 * 8.2.10). Finally a message with a not comprehended procedure code is answered with an ERROR
 * INDICATION when its criticality is "reject" and silently ignored when it is "ignore" (TS
 * 38.423 clause 10, which applies TS 38.413 clause 10.3.4.1), instead of aborting.
 */

#include "ns3/boolean.h"
#include "ns3/inet-socket-address.h"
#include "ns3/internet-stack-helper.h"
#include "ns3/ipv4-address-helper.h"
#include "ns3/ipv4-address.h"
#include "ns3/node-container.h"
#include "ns3/nr-epc-xn-header.h"
#include "ns3/nr-epc-xn-sap.h"
#include "ns3/nr-epc-xn.h"
#include "ns3/packet.h"
#include "ns3/point-to-point-helper.h"
#include "ns3/simulator.h"
#include "ns3/socket.h"
#include "ns3/string.h"
#include "ns3/test.h"

#include <cstdint>
#include <vector>

namespace ns3
{

namespace
{

/// Cell ID of the first (lower-id, i.e. Xn Setup initiator) gNB.
constexpr uint16_t CELL_ID_0 = 1;
/// Cell ID of the second (higher-id, i.e. Xn Setup responder) gNB.
constexpr uint16_t CELL_ID_1 = 2;

/**
 * @brief Build a two-gNB Xn topology.
 *
 * Creates two nodes joined by a point-to-point link, aggregates a fresh NrEpcXn to each,
 * sets the EnableXnSetup attribute to @p enableXnSetup and associates the Xn interface in both
 * directions.
 *
 * @param enableXnSetup whether to enable the Xn Setup elementary procedure on both gNBs
 * @param [out] xn0 the NrEpcXn of the first gNB (cell id CELL_ID_0)
 * @param [out] xn1 the NrEpcXn of the second gNB (cell id CELL_ID_1)
 * @param [out] gnbs the two gNB nodes
 * @param [out] addr0 the Xn address of the first gNB
 * @param [out] addr1 the Xn address of the second gNB
 */
void
BuildXnTopology(bool enableXnSetup,
                Ptr<NrEpcXn>& xn0,
                Ptr<NrEpcXn>& xn1,
                NodeContainer& gnbs,
                Ipv4Address& addr0,
                Ipv4Address& addr1)
{
    gnbs.Create(2);

    InternetStackHelper internet;
    internet.Install(gnbs);

    PointToPointHelper p2p;
    p2p.SetDeviceAttribute("DataRate", StringValue("100Mbps"));
    p2p.SetChannelAttribute("Delay", StringValue("1ms"));
    NetDeviceContainer devices = p2p.Install(gnbs);

    Ipv4AddressHelper ipv4;
    ipv4.SetBase("10.0.0.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = ipv4.Assign(devices);
    addr0 = interfaces.GetAddress(0);
    addr1 = interfaces.GetAddress(1);

    xn0 = CreateObject<NrEpcXn>();
    xn1 = CreateObject<NrEpcXn>();
    xn0->SetAttribute("EnableXnSetup", BooleanValue(enableXnSetup));
    xn1->SetAttribute("EnableXnSetup", BooleanValue(enableXnSetup));
    gnbs.Get(0)->AggregateObject(xn0);
    gnbs.Get(1)->AggregateObject(xn1);

    // Associate the Xn interface symmetrically, exactly as NrNoBackhaulEpcHelper does. The
    // lower-cell-id side (CELL_ID_0) initiates the Xn Setup exchange when it is enabled.
    xn0->AddXnInterface(CELL_ID_0, addr0, CELL_ID_1, addr1);
    xn1->AddXnInterface(CELL_ID_1, addr1, CELL_ID_0, addr0);
}

/**
 * @brief Build a two-gNB Xn topology and run the simulation.
 *
 * Builds the topology of BuildXnTopology and runs the simulator so any Xn-C exchange
 * completes. The two NrEpcXn entities are returned to the caller through @p xn0 / @p xn1; the
 * caller is responsible for Simulator::Destroy().
 *
 * @param enableXnSetup whether to enable the Xn Setup elementary procedure on both gNBs
 * @param [out] xn0 the NrEpcXn of the first gNB (cell id CELL_ID_0)
 * @param [out] xn1 the NrEpcXn of the second gNB (cell id CELL_ID_1)
 */
void
BuildAndRunXnTopology(bool enableXnSetup, Ptr<NrEpcXn>& xn0, Ptr<NrEpcXn>& xn1)
{
    NodeContainer gnbs;
    Ipv4Address addr0;
    Ipv4Address addr1;
    BuildXnTopology(enableXnSetup, xn0, xn1, gnbs, addr0, addr1);

    Simulator::Stop(Seconds(1.0));
    Simulator::Run();
}

/**
 * @brief An Xn SAP user that records the messages NrEpcXn delivers to the RRC.
 */
class XnSapUserRecorder : public NrEpcXnSapUser
{
  public:
    void RecvHandoverRequest(HandoverRequestParams params) override
    {
    }

    void RecvHandoverRequestAck(HandoverRequestAckParams params) override
    {
    }

    void RecvHandoverPreparationFailure(HandoverPreparationFailureParams params) override
    {
    }

    void RecvSnStatusTransfer(SnStatusTransferParams params) override
    {
        m_snStatusTransfers.push_back(params);
    }

    void RecvUeContextRelease(UeContextReleaseParams params) override
    {
        m_ueContextReleases.push_back(params);
    }

    void RecvLoadInformation(LoadInformationParams params) override
    {
    }

    void RecvResourceStatusUpdate(ResourceStatusUpdateParams params) override
    {
    }

    void RecvUeData(UeDataParams params) override
    {
    }

    void RecvHandoverCancel(HandoverCancelParams params) override
    {
        m_handoverCancels.push_back(params);
    }

    void RecvHandoverSuccess(HandoverSuccessParams params) override
    {
        m_handoverSuccesses.push_back(params);
    }

    void RecvConditionalHandoverCancel(ConditionalHandoverCancelParams params) override
    {
        m_conditionalHandoverCancels.push_back(params);
    }

    void RecvLtmInformation(LtmInformationParams) override
    {
    }

    void RecvEarlyStatusTransfer(EarlyStatusTransferParams params) override
    {
        m_earlyStatusTransfers.push_back(params);
    }

    void RecvRetrieveUeContextRequest(RetrieveUeContextRequestParams params) override
    {
    }

    void RecvRetrieveUeContextResponse(RetrieveUeContextResponseParams params) override
    {
    }

    void RecvSnAdditionRequest(SnAdditionRequestParams params) override
    {
    }

    void RecvSnAdditionRequestAck(SnAdditionRequestAckParams params) override
    {
    }

    std::vector<SnStatusTransferParams> m_snStatusTransfers;       ///< received SN STATUS TRANSFERs
    std::vector<UeContextReleaseParams> m_ueContextReleases;       ///< received UE CONTEXT RELEASEs
    std::vector<HandoverCancelParams> m_handoverCancels;           ///< received HANDOVER CANCELs
    std::vector<HandoverSuccessParams> m_handoverSuccesses;        ///< received HANDOVER SUCCESSes
    std::vector<EarlyStatusTransferParams> m_earlyStatusTransfers; ///< received EARLY STATUS
                                                                   ///< TRANSFERs
    /// received CONDITIONAL HANDOVER CANCELs
    std::vector<ConditionalHandoverCancelParams> m_conditionalHandoverCancels;
};

} // namespace

/**
 * @ingroup tests
 *
 * @brief With EnableXnSetup set, the XN SETUP REQUEST/RESPONSE exchange runs over the Xn-C
 * sockets and each gNB stores the served cell advertised by its peer.
 *
 * Reference: 3GPP TS 38.423 clause 8.4.1 (Xn Setup, successful operation) and clause 9.2.2.11
 * (Served Cell Information NR).
 */
class NrXnapRuntimeXnSetupEnabledTestCase : public TestCase
{
  public:
    NrXnapRuntimeXnSetupEnabledTestCase()
        : TestCase("Xn Setup enabled: each gNB stores its peer's served cell over live sockets")
    {
    }

  private:
    void DoRun() override
    {
        Ptr<NrEpcXn> xn0;
        Ptr<NrEpcXn> xn1;
        BuildAndRunXnTopology(true, xn0, xn1);

        // gNB0 (initiator) learns gNB1's served cell from the XN SETUP RESPONSE; gNB1
        // (responder) learns gNB0's served cell from the XN SETUP REQUEST. NrEpcXn advertises a
        // single served cell whose NR CGI / PCI are derived from the local cell id.
        std::vector<NrEpcXnSap::ServedCellInfoItem> peerOf0 = xn0->GetPeerServedCells(CELL_ID_1);
        std::vector<NrEpcXnSap::ServedCellInfoItem> peerOf1 = xn1->GetPeerServedCells(CELL_ID_0);

        NS_TEST_ASSERT_MSG_EQ(peerOf0.size(),
                              1,
                              "gNB0 must store exactly one served cell from its peer gNB1");
        NS_TEST_ASSERT_MSG_EQ(peerOf0[0].nrCgi,
                              CELL_ID_1,
                              "gNB0 must store gNB1's served cell NR CGI");
        NS_TEST_ASSERT_MSG_EQ(peerOf0[0].pci, CELL_ID_1, "gNB0 must store gNB1's served cell PCI");

        NS_TEST_ASSERT_MSG_EQ(peerOf1.size(),
                              1,
                              "gNB1 must store exactly one served cell from its peer gNB0");
        NS_TEST_ASSERT_MSG_EQ(peerOf1[0].nrCgi,
                              CELL_ID_0,
                              "gNB1 must store gNB0's served cell NR CGI");
        NS_TEST_ASSERT_MSG_EQ(peerOf1[0].pci, CELL_ID_0, "gNB1 must store gNB0's served cell PCI");

        Simulator::Destroy();
    }
};

/**
 * @ingroup tests
 *
 * @brief With EnableXnSetup left at its default (false), adding the Xn interface runs no Xn
 * Setup exchange and neither gNB stores any peer served-cell information.
 *
 * Reference: 3GPP TS 38.423 clause 8.4.1 (Xn Setup). Skipping the procedure is a model
 * option, not a specified behaviour.
 */
class NrXnapRuntimeXnSetupDisabledTestCase : public TestCase
{
  public:
    NrXnapRuntimeXnSetupDisabledTestCase()
        : TestCase("Xn Setup disabled (default): no served cells are exchanged or stored")
    {
    }

  private:
    void DoRun() override
    {
        Ptr<NrEpcXn> xn0;
        Ptr<NrEpcXn> xn1;
        BuildAndRunXnTopology(false, xn0, xn1);

        NS_TEST_ASSERT_MSG_EQ(xn0->GetPeerServedCells(CELL_ID_1).empty(),
                              true,
                              "gNB0 must store no peer served cells when Xn Setup is disabled");
        NS_TEST_ASSERT_MSG_EQ(xn1->GetPeerServedCells(CELL_ID_0).empty(),
                              true,
                              "gNB1 must store no peer served cells when Xn Setup is disabled");

        Simulator::Destroy();
    }
};

/**
 * @ingroup tests
 *
 * @brief UE-associated XnAP messages sent over live Xn-C sockets reach the SAP user of the
 * peer with the message type, the cell IDs and the PDCP COUNT values the specification
 * defines.
 *
 * Reference: 3GPP TS 38.423 clauses 8.2.2 and 9.2.1.14 (SN Status Transfer), 8.2.3 (Handover
 * Cancel, class 2), 8.2.7 and 9.1.1.5 (UE Context Release), 8.2.8 (Handover Success), 8.2.9
 * and 9.1.1.13 (Conditional Handover Cancel, class 2, target to source) and 8.2.10 (Early
 * Status Transfer).
 */
class NrXnapRuntimeUeAssociatedTestCase : public TestCase
{
  public:
    NrXnapRuntimeUeAssociatedTestCase()
        : TestCase("UE-associated XnAP messages over live sockets: types, cell IDs and COUNT")
    {
    }

  private:
    void DoRun() override
    {
        Ptr<NrEpcXn> xn0;
        Ptr<NrEpcXn> xn1;
        NodeContainer gnbs;
        Ipv4Address addr0;
        Ipv4Address addr1;
        BuildXnTopology(false, xn0, xn1, gnbs, addr0, addr1);

        // gNB0 is the source of the handover and gNB1 the target
        XnSapUserRecorder source;
        XnSapUserRecorder target;
        xn0->SetEpcXnSapUser(&source);
        xn1->SetEpcXnSapUser(&target);
        NrEpcXnSapProvider* sourceSap = xn0->GetEpcXnSapProvider();
        NrEpcXnSapProvider* targetSap = xn1->GetEpcXnSapProvider();

        NrEpcXnSap::HandoverCancelParams cancel;
        cancel.oldGnbUeXnapId = 11;
        cancel.newGnbUeXnapId = 22;
        cancel.sourceCellId = CELL_ID_0;
        cancel.targetCellId = CELL_ID_1;
        cancel.cause = NrEpcXnSap::TXnRelocPrepExpiry;
        Simulator::Schedule(MilliSeconds(10),
                            &NrEpcXnSapProvider::SendHandoverCancel,
                            sourceSap,
                            cancel);

        NrEpcXnSap::SnStatusTransferParams snStatus;
        snStatus.oldGnbUeXnapId = 11;
        snStatus.newGnbUeXnapId = 22;
        snStatus.sourceCellId = CELL_ID_0;
        snStatus.targetCellId = CELL_ID_1;
        NrEpcXnSap::ErabsSubjectToStatusTransferItem item;
        item.erabId = 5;
        item.pdcpSnLength = 18;
        item.ulPdcpSn = 0x3fffe;
        item.ulHfn = 0x3ffe;
        item.dlPdcpSn = 0x20001;
        item.dlHfn = 0x2001;
        snStatus.erabsSubjectToStatusTransferList.push_back(item);
        Simulator::Schedule(MilliSeconds(20),
                            &NrEpcXnSapProvider::SendSnStatusTransfer,
                            sourceSap,
                            snStatus);

        NrEpcXnSap::EarlyStatusTransferParams earlyStatus;
        earlyStatus.oldGnbUeXnapId = 11;
        earlyStatus.newGnbUeXnapId = 22;
        earlyStatus.sourceCellId = CELL_ID_0;
        earlyStatus.targetCellId = CELL_ID_1;
        NrEpcXnSap::DrbsSubjectToEarlyStatusTransferItem earlyItem;
        earlyItem.erabId = 5;
        earlyItem.pdcpSnLength = 18;
        earlyItem.firstDlPdcpSn = 0x20000;
        earlyItem.firstDlHfn = 0x2001;
        earlyStatus.drbsSubjectToEarlyStatusTransferList.push_back(earlyItem);
        Simulator::Schedule(MilliSeconds(30),
                            &NrEpcXnSapProvider::SendEarlyStatusTransfer,
                            sourceSap,
                            earlyStatus);

        NrEpcXnSap::HandoverSuccessParams success;
        success.oldGnbUeXnapId = 11;
        success.newGnbUeXnapId = 22;
        success.sourceCellId = CELL_ID_0;
        success.targetCellId = CELL_ID_1;
        Simulator::Schedule(MilliSeconds(40),
                            &NrEpcXnSapProvider::SendHandoverSuccess,
                            targetSap,
                            success);

        // The CONDITIONAL HANDOVER CANCEL is sent by the target NG-RAN node (TS 38.423 clause
        // 8.2.9.2)
        NrEpcXnSap::ConditionalHandoverCancelParams choCancel;
        choCancel.oldGnbUeXnapId = 11;
        choCancel.newGnbUeXnapId = 22;
        choCancel.sourceCellId = CELL_ID_0;
        choCancel.targetCellId = CELL_ID_1;
        choCancel.cause = NrEpcXnSap::ChoResourcesTimeout;
        choCancel.candidateCellsToCancel = {CELL_ID_1};
        Simulator::Schedule(MilliSeconds(45),
                            &NrEpcXnSapProvider::SendConditionalHandoverCancel,
                            targetSap,
                            choCancel);

        // The UE CONTEXT RELEASE carries only the two UE XnAP IDs: the sender names the source
        // cell to route the message, and leaves the target cell unset
        NrEpcXnSap::UeContextReleaseParams release;
        release.oldGnbUeXnapId = 11;
        release.newGnbUeXnapId = 22;
        release.sourceCellId = CELL_ID_0;
        Simulator::Schedule(MilliSeconds(50),
                            &NrEpcXnSapProvider::SendUeContextRelease,
                            targetSap,
                            release);

        Simulator::Stop(Seconds(1.0));
        Simulator::Run();

        NS_TEST_ASSERT_MSG_EQ(target.m_handoverCancels.size(),
                              1,
                              "the target received the HANDOVER CANCEL");
        NS_TEST_ASSERT_MSG_EQ(target.m_handoverCancels[0].oldGnbUeXnapId, 11, "source XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(target.m_handoverCancels[0].newGnbUeXnapId, 22, "target XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(target.m_handoverCancels[0].sourceCellId,
                              CELL_ID_0,
                              "the HANDOVER CANCEL comes from the source cell");
        NS_TEST_ASSERT_MSG_EQ(target.m_handoverCancels[0].targetCellId,
                              CELL_ID_1,
                              "the HANDOVER CANCEL is for the target cell");
        NS_TEST_ASSERT_MSG_EQ(target.m_handoverCancels[0].cause,
                              NrEpcXnSap::TXnRelocPrepExpiry,
                              "the cause is carried");
        NS_TEST_ASSERT_MSG_EQ(source.m_handoverCancels.empty(),
                              true,
                              "the source did not receive a HANDOVER CANCEL");

        NS_TEST_ASSERT_MSG_EQ(target.m_snStatusTransfers.size(),
                              1,
                              "the target received the SN STATUS TRANSFER");
        const auto& rxList = target.m_snStatusTransfers[0].erabsSubjectToStatusTransferList;
        NS_TEST_ASSERT_MSG_EQ(rxList.size(), 1, "one DRB subject to status transfer");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)rxList[0].pdcpSnLength, 18, "18-bit PDCP SN");
        NS_TEST_ASSERT_MSG_EQ(rxList[0].ulPdcpSn, 0x3fffe, "18-bit UL PDCP SN");
        NS_TEST_ASSERT_MSG_EQ(rxList[0].ulHfn, 0x3ffe, "14-bit UL HFN");
        NS_TEST_ASSERT_MSG_EQ(rxList[0].dlPdcpSn, 0x20001, "18-bit DL PDCP SN");
        NS_TEST_ASSERT_MSG_EQ(rxList[0].dlHfn, 0x2001, "14-bit DL HFN");

        NS_TEST_ASSERT_MSG_EQ(target.m_earlyStatusTransfers.size(),
                              1,
                              "the target received the EARLY STATUS TRANSFER");
        const auto& earlyList =
            target.m_earlyStatusTransfers[0].drbsSubjectToEarlyStatusTransferList;
        NS_TEST_ASSERT_MSG_EQ(earlyList.size(), 1, "one DRB subject to early status transfer");
        NS_TEST_ASSERT_MSG_EQ(earlyList[0].firstDlPdcpSn, 0x20000, "FIRST DL COUNT PDCP SN");
        NS_TEST_ASSERT_MSG_EQ(earlyList[0].firstDlHfn, 0x2001, "FIRST DL COUNT HFN");
        NS_TEST_ASSERT_MSG_EQ(target.m_earlyStatusTransfers[0].sourceCellId,
                              CELL_ID_0,
                              "the EARLY STATUS TRANSFER comes from the source cell");

        NS_TEST_ASSERT_MSG_EQ(source.m_handoverSuccesses.size(),
                              1,
                              "the source received the HANDOVER SUCCESS");
        NS_TEST_ASSERT_MSG_EQ(source.m_handoverSuccesses[0].oldGnbUeXnapId, 11, "source XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(source.m_handoverSuccesses[0].targetCellId,
                              CELL_ID_1,
                              "the requested target cell ID is carried");

        NS_TEST_ASSERT_MSG_EQ(source.m_conditionalHandoverCancels.size(),
                              1,
                              "the source received the CONDITIONAL HANDOVER CANCEL");
        NS_TEST_ASSERT_MSG_EQ(source.m_conditionalHandoverCancels[0].oldGnbUeXnapId,
                              11,
                              "source XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(source.m_conditionalHandoverCancels[0].newGnbUeXnapId,
                              22,
                              "target XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(source.m_conditionalHandoverCancels[0].sourceCellId,
                              CELL_ID_0,
                              "the CONDITIONAL HANDOVER CANCEL is for the source cell");
        NS_TEST_ASSERT_MSG_EQ(source.m_conditionalHandoverCancels[0].targetCellId,
                              CELL_ID_1,
                              "the CONDITIONAL HANDOVER CANCEL comes from the target cell");
        NS_TEST_ASSERT_MSG_EQ(source.m_conditionalHandoverCancels[0].cause,
                              NrEpcXnSap::ChoResourcesTimeout,
                              "the cause is carried");
        NS_TEST_ASSERT_MSG_EQ(source.m_conditionalHandoverCancels[0].candidateCellsToCancel.size(),
                              1,
                              "the Candidate Cells To Be Cancelled List is carried");
        NS_TEST_ASSERT_MSG_EQ(target.m_conditionalHandoverCancels.empty(),
                              true,
                              "the target did not receive a CONDITIONAL HANDOVER CANCEL");

        NS_TEST_ASSERT_MSG_EQ(source.m_ueContextReleases.size(),
                              1,
                              "the source received the UE CONTEXT RELEASE");
        NS_TEST_ASSERT_MSG_EQ(source.m_ueContextReleases[0].oldGnbUeXnapId, 11, "source XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(source.m_ueContextReleases[0].newGnbUeXnapId, 22, "target XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(source.m_ueContextReleases[0].sourceCellId,
                              CELL_ID_0,
                              "the source cell ID is set on receipt");
        NS_TEST_ASSERT_MSG_EQ(source.m_ueContextReleases[0].targetCellId,
                              CELL_ID_1,
                              "the target cell ID is set on receipt");

        Simulator::Destroy();
    }
};

/**
 * @ingroup tests
 *
 * @brief A message with a not comprehended procedure code is rejected with an ERROR
 * INDICATION if its criticality is "reject", and silently ignored if it is "ignore".
 *
 * Reference: 3GPP TS 38.423 clause 10 (which applies TS 38.413 clause 10) and TS 38.413
 * clause 10.3.4.1 (Procedure Code); TS 38.423 clauses 8.4.5 and 9.1.3.12 (Error Indication).
 */
class NrXnapRuntimeUnknownProcedureTestCase : public TestCase
{
  public:
    NrXnapRuntimeUnknownProcedureTestCase()
        : TestCase("Unknown XnAP procedure code: ERROR INDICATION or ignore, by criticality")
    {
    }

  private:
    /// A sent or received ERROR INDICATION
    struct ErrorIndication
    {
        uint16_t localCellId;  ///< cell of the NrEpcXn that fired the trace
        uint16_t remoteCellId; ///< its peer
        uint16_t cause;        ///< the Cause
        uint8_t procedureCode; ///< the reported procedure code
    };

    /**
     * @brief TxErrorIndication trace sink
     * @param localCellId the cell ID of the sender
     * @param remoteCellId the cell ID of its peer
     * @param cause the Cause
     * @param procedureCode the reported procedure code
     */
    void TxErrorIndication(uint16_t localCellId,
                           uint16_t remoteCellId,
                           uint16_t cause,
                           uint8_t procedureCode)
    {
        m_tx.push_back({localCellId, remoteCellId, cause, procedureCode});
    }

    /**
     * @brief RxErrorIndication trace sink
     * @param localCellId the cell ID of the receiver
     * @param remoteCellId the cell ID of its peer
     * @param cause the Cause
     * @param procedureCode the reported procedure code
     */
    void RxErrorIndication(uint16_t localCellId,
                           uint16_t remoteCellId,
                           uint16_t cause,
                           uint8_t procedureCode)
    {
        m_rx.push_back({localCellId, remoteCellId, cause, procedureCode});
    }

    /**
     * @brief Send, from a plain UDP socket, an Xn-C message made of a raw common header.
     * @param socket the sending socket
     * @param to the destination Xn-C address
     * @param procedureCode the procedure code octet
     * @param criticality the criticality octet
     */
    static void SendRawXnMessage(Ptr<Socket> socket,
                                 InetSocketAddress to,
                                 uint8_t procedureCode,
                                 uint8_t criticality)
    {
        // message type (initiating message), procedure code, criticality, a 24-bit length of
        // the 3 trailing octets, number of IEs, then a 4-octet body
        const uint8_t pdu[] = {NrEpcXnHeader::InitiatingMessage,
                               procedureCode,
                               criticality,
                               0,
                               0,
                               7,
                               1,
                               0xde,
                               0xad,
                               0xbe,
                               0xef};
        socket->SendTo(Create<Packet>(pdu, sizeof(pdu)), 0, to);
    }

    void DoRun() override
    {
        Ptr<NrEpcXn> xn0;
        Ptr<NrEpcXn> xn1;
        NodeContainer gnbs;
        Ipv4Address addr0;
        Ipv4Address addr1;
        BuildXnTopology(false, xn0, xn1, gnbs, addr0, addr1);

        xn0->TraceConnectWithoutContext(
            "RxErrorIndication",
            MakeCallback(&NrXnapRuntimeUnknownProcedureTestCase::RxErrorIndication, this));
        xn1->TraceConnectWithoutContext(
            "TxErrorIndication",
            MakeCallback(&NrXnapRuntimeUnknownProcedureTestCase::TxErrorIndication, this));

        // A second socket on gNB0 stands for a peer that implements more procedures than the
        // model: its messages reach the Xn-C port of gNB1 like those of the NrEpcXn of gNB0.
        Ptr<Socket> rawSocket =
            Socket::CreateSocket(gnbs.Get(0), TypeId::LookupByName("ns3::UdpSocketFactory"));
        rawSocket->Bind(InetSocketAddress(addr0, 5555));
        const InetSocketAddress xnc1(addr1, 4444);

        // RAN Paging (procedure code 4, criticality reject) is not implemented
        const uint8_t ranPaging = 4;
        NS_TEST_ASSERT_MSG_EQ(NrEpcXnHeader::IsProcedureCodeSupported(ranPaging),
                              false,
                              "the test needs a procedure code the model does not implement");
        Simulator::Schedule(MilliSeconds(10),
                            &NrXnapRuntimeUnknownProcedureTestCase::SendRawXnMessage,
                            rawSocket,
                            xnc1,
                            ranPaging,
                            static_cast<uint8_t>(NrEpcXnHeader::Reject));
        // Notification Control (procedure code 23, criticality ignore) is not implemented
        const uint8_t notificationControl = 23;
        Simulator::Schedule(MilliSeconds(20),
                            &NrXnapRuntimeUnknownProcedureTestCase::SendRawXnMessage,
                            rawSocket,
                            xnc1,
                            notificationControl,
                            static_cast<uint8_t>(NrEpcXnHeader::Ignore));
        // The same unknown code marked "ignore and notify sender" is ignored and reported
        Simulator::Schedule(MilliSeconds(30),
                            &NrXnapRuntimeUnknownProcedureTestCase::SendRawXnMessage,
                            rawSocket,
                            xnc1,
                            notificationControl,
                            static_cast<uint8_t>(NrEpcXnHeader::Notify));

        Simulator::Stop(Seconds(1.0));
        Simulator::Run();

        NS_TEST_ASSERT_MSG_EQ(m_tx.size(),
                              2,
                              "gNB1 sent an ERROR INDICATION for the reject and the notify "
                              "message, and none for the ignore one");
        NS_TEST_ASSERT_MSG_EQ(m_tx[0].localCellId, CELL_ID_1, "sent by gNB1");
        NS_TEST_ASSERT_MSG_EQ(m_tx[0].remoteCellId, CELL_ID_0, "to gNB0");
        NS_TEST_ASSERT_MSG_EQ(m_tx[0].cause,
                              NrEpcXnSap::AbstractSyntaxErrorReject,
                              "cause Abstract Syntax Error (Reject)");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)m_tx[0].procedureCode,
                              (uint32_t)ranPaging,
                              "the Criticality Diagnostics reports the procedure code");
        NS_TEST_ASSERT_MSG_EQ(m_tx[1].cause,
                              NrEpcXnSap::AbstractSyntaxErrorIgnoreAndNotify,
                              "cause Abstract Syntax Error (Ignore And Notify)");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)m_tx[1].procedureCode,
                              (uint32_t)notificationControl,
                              "the Criticality Diagnostics reports the procedure code");

        NS_TEST_ASSERT_MSG_EQ(m_rx.size(), 2, "gNB0 received both ERROR INDICATIONs");
        NS_TEST_ASSERT_MSG_EQ(m_rx[0].localCellId, CELL_ID_0, "received by gNB0");
        NS_TEST_ASSERT_MSG_EQ(m_rx[0].cause,
                              NrEpcXnSap::AbstractSyntaxErrorReject,
                              "the cause is carried");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)m_rx[0].procedureCode,
                              (uint32_t)ranPaging,
                              "the procedure code is carried");

        Simulator::Destroy();
    }

    std::vector<ErrorIndication> m_tx; ///< ERROR INDICATIONs sent by gNB1
    std::vector<ErrorIndication> m_rx; ///< ERROR INDICATIONs received by gNB0
};

/**
 * @ingroup tests
 *
 * @brief The `nr-xnap-runtime` test suite.
 *
 * Reference: 3GPP TS 38.423 clause 8.4.1 (Xn Setup), clauses 8.2.2, 8.2.3, 8.2.7, 8.2.8 and
 * 8.2.10 (UE-associated messages) and clause 10 (unknown procedure code).
 */
class NrXnapRuntimeTestSuite : public TestSuite
{
  public:
    NrXnapRuntimeTestSuite()
        : TestSuite("nr-xnap-runtime", Type::UNIT)
    {
        AddTestCase(new NrXnapRuntimeXnSetupEnabledTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapRuntimeXnSetupDisabledTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapRuntimeUeAssociatedTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapRuntimeUnknownProcedureTestCase(), Duration::QUICK);
    }
};

static NrXnapRuntimeTestSuite g_nrXnapRuntimeTestSuite; ///< the test suite instance

} // namespace ns3
