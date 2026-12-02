// Copyright (c) 2012 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only
//
// Author: Manuel Requena <manuel.requena@cttc.es>

#include "nr-epc-xn.h"

#include "nr-epc-gtpu-header.h"
#include "nr-epc-xn-header.h"
#include "nr-epc-xn-ltm-header.h"

#include "ns3/boolean.h"
#include "ns3/inet-socket-address.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/packet.h"
#include "ns3/simulator.h"
#include "ns3/trace-source-accessor.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrEpcXn");

NrXnIfaceInfo::NrXnIfaceInfo(Ipv4Address remoteIpAddr,
                             Ptr<Socket> localCtrlPlaneSocket,
                             Ptr<Socket> localUserPlaneSocket)
{
    m_remoteIpAddr = remoteIpAddr;
    m_localCtrlPlaneSocket = localCtrlPlaneSocket;
    m_localUserPlaneSocket = localUserPlaneSocket;
}

NrXnIfaceInfo::~NrXnIfaceInfo()
{
    m_localCtrlPlaneSocket = nullptr;
    m_localUserPlaneSocket = nullptr;
}

NrXnIfaceInfo&
NrXnIfaceInfo::operator=(const NrXnIfaceInfo& value)
{
    NS_LOG_FUNCTION(this);
    m_remoteIpAddr = value.m_remoteIpAddr;
    m_localCtrlPlaneSocket = value.m_localCtrlPlaneSocket;
    m_localUserPlaneSocket = value.m_localUserPlaneSocket;
    return *this;
}

///////////////////////////////////////////

NrXnCellInfo::NrXnCellInfo(uint16_t localCellId, uint16_t remoteCellId)
    : m_localCellId{localCellId},
      m_remoteCellId{remoteCellId}
{
}

NrXnCellInfo::~NrXnCellInfo()
{
}

NrXnCellInfo&
NrXnCellInfo::operator=(const NrXnCellInfo& value)
{
    NS_LOG_FUNCTION(this);
    m_localCellId = value.m_localCellId;
    m_remoteCellId = value.m_remoteCellId;
    return *this;
}

///////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXn);

NrEpcXn::NrEpcXn()
    : m_xncUdpPort(4444),
      m_xnuUdpPort(2152),
      m_enableXnSetup(false)
{
    NS_LOG_FUNCTION(this);

    m_xnSapProvider = new NrEpcXnSpecificEpcXnSapProvider<NrEpcXn>(this);
}

NrEpcXn::~NrEpcXn()
{
    NS_LOG_FUNCTION(this);
}

void
NrEpcXn::DoDispose()
{
    NS_LOG_FUNCTION(this);

    m_xnInterfaceSockets.clear();
    m_xnInterfaceCellIds.clear();
    delete m_xnSapProvider;
}

TypeId
NrEpcXn::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::NrEpcXn")
            .SetParent<Object>()
            .SetGroupName("Nr")
            .AddAttribute("EnableXnSetup",
                          "If true, run the XnAP Xn Setup elementary procedure (XN SETUP "
                          "REQUEST/RESPONSE) over the Xn-C interface when an Xn interface is "
                          "added between two gNBs, so each node stores the served cells "
                          "advertised by its peer. Default off; the direct handover wiring is "
                          "unchanged when disabled.",
                          BooleanValue(false),
                          MakeBooleanAccessor(&NrEpcXn::m_enableXnSetup),
                          MakeBooleanChecker())
            .AddTraceSource("TxErrorIndication",
                            "An ERROR INDICATION was sent to a peer NG-RAN node (local cell ID, "
                            "remote cell ID, cause, reported procedure code)",
                            MakeTraceSourceAccessor(&NrEpcXn::m_txErrorIndicationTrace),
                            "ns3::NrEpcXn::ErrorIndicationTracedCallback")
            .AddTraceSource("RxErrorIndication",
                            "An ERROR INDICATION was received from a peer NG-RAN node (local "
                            "cell ID, remote cell ID, cause, reported procedure code)",
                            MakeTraceSourceAccessor(&NrEpcXn::m_rxErrorIndicationTrace),
                            "ns3::NrEpcXn::ErrorIndicationTracedCallback");
    return tid;
}

std::vector<NrEpcXnSap::ServedCellInfoItem>
NrEpcXn::GetPeerServedCells(uint16_t remoteCellId) const
{
    NS_LOG_FUNCTION(this << remoteCellId);
    auto it = m_peerServedCells.find(remoteCellId);
    if (it == m_peerServedCells.end())
    {
        return {};
    }
    return it->second;
}

std::vector<NrEpcXnSap::ServedCellInfoItem>
NrEpcXn::BuildLocalServedCells(uint16_t localCellId) const
{
    NS_LOG_FUNCTION(this << localCellId);
    // The NrEpcXn entity is not a full NG-RAN node configuration store; advertise a single
    // served cell derived from the local cell ID. This is enough to exercise the Xn Setup
    // procedure end to end and to key the stored peer info by cell ID.
    NrEpcXnSap::ServedCellInfoItem cell;
    cell.nrCgi = localCellId;
    cell.pci = localCellId;
    cell.tac = 0;
    cell.nrArfcnDl = 0;
    return {cell};
}

void
NrEpcXn::SetEpcXnSapUser(NrEpcXnSapUser* s)
{
    NS_LOG_FUNCTION(this << s);
    m_xnSapUser = s;
}

NrEpcXnSapProvider*
NrEpcXn::GetEpcXnSapProvider()
{
    NS_LOG_FUNCTION(this);
    return m_xnSapProvider;
}

void
NrEpcXn::AddXnInterface(uint16_t localCellId,
                        Ipv4Address localXnAddress,
                        uint16_t remoteCellId,
                        Ipv4Address remoteXnAddress)
{
    NS_LOG_FUNCTION(this << localCellId << localXnAddress << remoteCellId << remoteXnAddress);

    int retval;

    // Get local gNB where this Xn entity belongs to
    Ptr<Node> localGnb = GetObject<Node>();

    // Create Xn-C socket for the local gNB
    Ptr<Socket> localXncSocket =
        Socket::CreateSocket(localGnb, TypeId::LookupByName("ns3::UdpSocketFactory"));
    retval = localXncSocket->Bind(InetSocketAddress(localXnAddress, m_xncUdpPort));
    NS_ASSERT(retval == 0);
    localXncSocket->SetRecvCallback(MakeCallback(&NrEpcXn::RecvFromXncSocket, this));

    // Create Xn-U socket for the local gNB
    Ptr<Socket> localXnuSocket =
        Socket::CreateSocket(localGnb, TypeId::LookupByName("ns3::UdpSocketFactory"));
    retval = localXnuSocket->Bind(InetSocketAddress(localXnAddress, m_xnuUdpPort));
    NS_ASSERT(retval == 0);
    localXnuSocket->SetRecvCallback(MakeCallback(&NrEpcXn::RecvFromXnuSocket, this));

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(remoteCellId) == m_xnInterfaceSockets.end(),
                  "Mapping for remoteCellId = " << remoteCellId << " is already known");

    m_xnInterfaceSockets[remoteCellId] =
        Create<NrXnIfaceInfo>(remoteXnAddress, localXncSocket, localXnuSocket);

    NS_ASSERT_MSG(m_xnInterfaceCellIds.find(localXncSocket) == m_xnInterfaceCellIds.end(),
                  "Mapping for control plane localSocket = " << localXncSocket
                                                             << " is already known");
    m_xnInterfaceCellIds[localXncSocket] = Create<NrXnCellInfo>(localCellId, remoteCellId);

    NS_ASSERT_MSG(m_xnInterfaceCellIds.find(localXnuSocket) == m_xnInterfaceCellIds.end(),
                  "Mapping for data plane localSocket = " << localXnuSocket << " is already known");
    m_xnInterfaceCellIds[localXnuSocket] = Create<NrXnCellInfo>(localCellId, remoteCellId);

    // Xn Setup elementary procedure (node association, TS 38.423 clause 8.4.1). Only one side
    // initiates (the lower cell ID), so a single XN SETUP REQUEST/RESPONSE exchange results. The
    // send is deferred to the current simulation time so that the peer socket (created by the
    // symmetric AddXnInterface call) is already bound. Gated by EnableXnSetup, default off.
    if (m_enableXnSetup && localCellId < remoteCellId)
    {
        Simulator::ScheduleNow(&NrEpcXn::DoSendXnSetupRequest, this, localCellId, remoteCellId);
    }
}

void
NrEpcXn::RecvFromXncSocket(Ptr<Socket> socket)
{
    NS_LOG_FUNCTION(this << socket);

    NS_LOG_LOGIC("Recv Xn message: from Socket");
    Ptr<Packet> packet = socket->Recv();
    NS_LOG_LOGIC("packetLen = " << packet->GetSize());

    NS_ASSERT_MSG(m_xnInterfaceCellIds.find(socket) != m_xnInterfaceCellIds.end(),
                  "Missing infos of local and remote CellId");
    Ptr<NrXnCellInfo> cellsInfo = m_xnInterfaceCellIds[socket];

    NrEpcXnHeader xnHeader;
    packet->RemoveHeader(xnHeader);

    NS_LOG_LOGIC("Xn header: " << xnHeader);

    uint8_t messageType = xnHeader.GetMessageType();
    uint8_t procedureCode = xnHeader.GetProcedureCode();

    if (procedureCode == NrEpcXnHeader::HandoverPreparation)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: HANDOVER REQUEST");

            NrEpcXnHandoverRequestHeader xnHoReqHeader;
            packet->RemoveHeader(xnHoReqHeader);

            NS_LOG_INFO("Xn HandoverRequest header: " << xnHoReqHeader);

            NrEpcXnSapUser::HandoverRequestParams params;
            params.oldGnbUeXnapId = xnHoReqHeader.GetOldGnbUeXnapId();
            params.cause = xnHoReqHeader.GetCause();
            params.sourceCellId = cellsInfo->m_remoteCellId;
            params.targetCellId = xnHoReqHeader.GetTargetCellId();
            params.mmeUeS1apId = xnHoReqHeader.GetMmeUeS1apId();
            params.ueAggregateMaxBitRateDownlink = xnHoReqHeader.GetUeAggregateMaxBitRateDownlink();
            params.ueAggregateMaxBitRateUplink = xnHoReqHeader.GetUeAggregateMaxBitRateUplink();
            params.bearers = xnHoReqHeader.GetBearers();
            params.rrcContext = packet;
            params.haveChoInformationRequest = xnHoReqHeader.HasChoInformationRequest();
            params.choTrigger = xnHoReqHeader.GetChoTrigger();
            params.choTargetGnbUeXnapId = xnHoReqHeader.GetChoTargetGnbUeXnapId();
            params.choEstimatedArrivalProbability =
                xnHoReqHeader.GetChoEstimatedArrivalProbability();
            params.haveLtmInformation = xnHoReqHeader.HasLtmInformation();
            params.ltmRequestedRnti = xnHoReqHeader.GetLtmRequestedRnti();
            params.ltmConfigIdMapping = xnHoReqHeader.GetLtmConfigIdMapping();

            NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
            NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
            NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
            NS_LOG_LOGIC("mmeUeS1apId = " << params.mmeUeS1apId);
            NS_LOG_LOGIC("cellsInfo->m_localCellId = " << cellsInfo->m_localCellId);

            m_xnSapUser->RecvHandoverRequest(params);
        }
        else if (messageType == NrEpcXnHeader::SuccessfulOutcome)
        {
            NS_LOG_LOGIC("Recv Xn message: HANDOVER REQUEST ACK");

            NrEpcXnHandoverRequestAckHeader xnHoReqAckHeader;
            packet->RemoveHeader(xnHoReqAckHeader);

            NS_LOG_INFO("Xn HandoverRequestAck header: " << xnHoReqAckHeader);

            NrEpcXnSapUser::HandoverRequestAckParams params;
            params.oldGnbUeXnapId = xnHoReqAckHeader.GetOldGnbUeXnapId();
            params.newGnbUeXnapId = xnHoReqAckHeader.GetNewGnbUeXnapId();
            params.sourceCellId = cellsInfo->m_localCellId;
            params.targetCellId = cellsInfo->m_remoteCellId;
            params.admittedBearers = xnHoReqAckHeader.GetAdmittedBearers();
            params.notAdmittedBearers = xnHoReqAckHeader.GetNotAdmittedBearers();
            params.rrcContext = packet;
            params.haveChoInformationAck = xnHoReqAckHeader.HasChoInformationAck();
            params.choRequestedTargetCellId = xnHoReqAckHeader.GetChoRequestedTargetCellId();
            params.choMaxPreparations = xnHoReqAckHeader.GetChoMaxPreparations();
            params.haveLtmInformation = xnHoReqAckHeader.HasLtmInformation();
            params.ltmCfraPreambleId = xnHoReqAckHeader.GetLtmCfraPreambleId();
            params.ltmEarlySyncPreambleId = xnHoReqAckHeader.GetLtmEarlySyncPreambleId();
            params.ltmNoSecurityChangeId = xnHoReqAckHeader.GetLtmNoSecurityChangeId();

            NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
            NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
            NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
            NS_LOG_LOGIC("targetCellId = " << params.targetCellId);

            m_xnSapUser->RecvHandoverRequestAck(params);
        }
        else // messageType == NrEpcXnHeader::UnsuccessfulOutcome
        {
            NS_LOG_LOGIC("Recv Xn message: HANDOVER PREPARATION FAILURE");

            NrEpcXnHandoverPreparationFailureHeader xnHoPrepFailHeader;
            packet->RemoveHeader(xnHoPrepFailHeader);

            NS_LOG_INFO("Xn HandoverPreparationFailure header: " << xnHoPrepFailHeader);

            NrEpcXnSapUser::HandoverPreparationFailureParams params;
            params.oldGnbUeXnapId = xnHoPrepFailHeader.GetOldGnbUeXnapId();
            params.sourceCellId = cellsInfo->m_localCellId;
            params.targetCellId = cellsInfo->m_remoteCellId;
            params.cause = xnHoPrepFailHeader.GetCause();
            params.criticalityDiagnostics = xnHoPrepFailHeader.GetCriticalityDiagnostics();

            NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
            NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
            NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
            NS_LOG_LOGIC("cause = " << params.cause);
            NS_LOG_LOGIC("criticalityDiagnostics = " << params.criticalityDiagnostics);

            m_xnSapUser->RecvHandoverPreparationFailure(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::LoadIndication)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: LOAD INFORMATION");

            NrEpcXnLoadInformationHeader xnLoadInfoHeader;
            packet->RemoveHeader(xnLoadInfoHeader);

            NS_LOG_INFO("Xn LoadInformation header: " << xnLoadInfoHeader);

            NrEpcXnSapUser::LoadInformationParams params;
            params.cellInformationList = xnLoadInfoHeader.GetCellInformationList();

            NS_LOG_LOGIC("cellInformationList size = " << params.cellInformationList.size());

            m_xnSapUser->RecvLoadInformation(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::SnStatusTransfer)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: SN STATUS TRANSFER");

            NrEpcXnSnStatusTransferHeader xnSnStatusXferHeader;
            packet->RemoveHeader(xnSnStatusXferHeader);

            NS_LOG_INFO("Xn SnStatusTransfer header: " << xnSnStatusXferHeader);

            NrEpcXnSapUser::SnStatusTransferParams params;
            params.oldGnbUeXnapId = xnSnStatusXferHeader.GetOldGnbUeXnapId();
            params.newGnbUeXnapId = xnSnStatusXferHeader.GetNewGnbUeXnapId();
            params.sourceCellId = cellsInfo->m_remoteCellId;
            params.targetCellId = cellsInfo->m_localCellId;
            params.erabsSubjectToStatusTransferList =
                xnSnStatusXferHeader.GetErabsSubjectToStatusTransferList();

            NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
            NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
            NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
            NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
            NS_LOG_LOGIC("erabsList size = " << params.erabsSubjectToStatusTransferList.size());

            m_xnSapUser->RecvSnStatusTransfer(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::UeContextRelease)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: UE CONTEXT RELEASE");

            NrEpcXnUeContextReleaseHeader xnUeCtxReleaseHeader;
            packet->RemoveHeader(xnUeCtxReleaseHeader);

            NS_LOG_INFO("Xn UeContextRelease header: " << xnUeCtxReleaseHeader);

            // The message carries only the two UE XnAP IDs (TS 38.423 clause 9.1.1.5). It is
            // sent by the target to the source, so the receiving node is the source.
            NrEpcXnSapUser::UeContextReleaseParams params;
            params.oldGnbUeXnapId = xnUeCtxReleaseHeader.GetOldGnbUeXnapId();
            params.newGnbUeXnapId = xnUeCtxReleaseHeader.GetNewGnbUeXnapId();
            params.sourceCellId = cellsInfo->m_localCellId;
            params.targetCellId = cellsInfo->m_remoteCellId;

            NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
            NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
            NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
            NS_LOG_LOGIC("targetCellId = " << params.targetCellId);

            m_xnSapUser->RecvUeContextRelease(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::ResourceStatusReporting)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: RESOURCE STATUS UPDATE");

            NrEpcXnResourceStatusUpdateHeader xnResStatUpdHeader;
            packet->RemoveHeader(xnResStatUpdHeader);

            NS_LOG_INFO("Xn ResourceStatusUpdate header: " << xnResStatUpdHeader);

            NrEpcXnSapUser::ResourceStatusUpdateParams params;
            params.targetCellId = 0;
            params.gnb1MeasurementId = xnResStatUpdHeader.GetGnb1MeasurementId();
            params.gnb2MeasurementId = xnResStatUpdHeader.GetGnb2MeasurementId();
            params.cellMeasurementResultList = xnResStatUpdHeader.GetCellMeasurementResultList();

            NS_LOG_LOGIC("gnb1MeasurementId = " << params.gnb1MeasurementId);
            NS_LOG_LOGIC("gnb2MeasurementId = " << params.gnb2MeasurementId);
            NS_LOG_LOGIC(
                "cellMeasurementResultList size = " << params.cellMeasurementResultList.size());

            m_xnSapUser->RecvResourceStatusUpdate(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::HandoverCancel)
    {
        // Class 2 elementary procedure: HANDOVER CANCEL is an initiating message without
        // response (TS 38.423 clauses 8.1 and 8.2.3)
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: HANDOVER CANCEL");

            NrEpcXnHandoverCancelHeader xnHoCancelHeader;
            packet->RemoveHeader(xnHoCancelHeader);

            NS_LOG_INFO("Xn HandoverCancel header: " << xnHoCancelHeader);

            NrEpcXnSapUser::HandoverCancelParams params;
            params.oldGnbUeXnapId = xnHoCancelHeader.GetOldGnbUeXnapId();
            params.newGnbUeXnapId = xnHoCancelHeader.GetNewGnbUeXnapId();
            params.sourceCellId = cellsInfo->m_remoteCellId;
            params.targetCellId = cellsInfo->m_localCellId;
            params.cause = xnHoCancelHeader.GetCause();

            NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
            NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
            NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
            NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
            NS_LOG_LOGIC("cause = " << params.cause);

            m_xnSapUser->RecvHandoverCancel(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::HandoverSuccess)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: HANDOVER SUCCESS");

            NrEpcXnHandoverSuccessHeader xnHoSuccessHeader;
            packet->RemoveHeader(xnHoSuccessHeader);

            NS_LOG_INFO("Xn HandoverSuccess header: " << xnHoSuccessHeader);

            NrEpcXnSapUser::HandoverSuccessParams params;
            params.oldGnbUeXnapId = xnHoSuccessHeader.GetOldGnbUeXnapId();
            params.newGnbUeXnapId = xnHoSuccessHeader.GetNewGnbUeXnapId();
            params.sourceCellId = cellsInfo->m_localCellId;
            params.targetCellId = xnHoSuccessHeader.GetTargetCellId();

            m_xnSapUser->RecvHandoverSuccess(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::ConditionalHandoverCancel)
    {
        // Class 2 elementary procedure (TS 38.423 clauses 8.1 and 8.2.9)
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: CONDITIONAL HANDOVER CANCEL");

            NrEpcXnConditionalHandoverCancelHeader xnChoCancelHeader;
            packet->RemoveHeader(xnChoCancelHeader);

            NS_LOG_INFO("Xn ConditionalHandoverCancel header: " << xnChoCancelHeader);

            NrEpcXnSapUser::ConditionalHandoverCancelParams params;
            params.oldGnbUeXnapId = xnChoCancelHeader.GetOldGnbUeXnapId();
            params.newGnbUeXnapId = xnChoCancelHeader.GetNewGnbUeXnapId();
            params.sourceCellId = cellsInfo->m_localCellId;
            params.targetCellId = cellsInfo->m_remoteCellId;
            params.cause = xnChoCancelHeader.GetCause();
            params.candidateCellsToCancel = xnChoCancelHeader.GetCandidateCellsToCancel();

            m_xnSapUser->RecvConditionalHandoverCancel(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::TaInformationTransfer)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            // TS 38.423 V19 clause 8.6.2, non UE-associated: the Early RACH Resources Requester
            // ID tells the serving node which UE the timing advance is of
            NS_LOG_LOGIC("Recv Xn message: TA INFORMATION TRANSFER");
            NrEpcXnTaInformationTransferHeader xnTaHeader;
            packet->RemoveHeader(xnTaHeader);
            for (const auto& item : xnTaHeader.GetParams().taInformationList)
            {
                NrEpcXnSap::LtmInformationParams params;
                params.type = NrEpcXnSap::LtmTaInformation;
                params.oldGnbUeXnapId = static_cast<uint16_t>(item.earlyRachResourcesRequesterId);
                params.sourceCellId = cellsInfo->m_localCellId;
                params.targetCellId = item.candidateCellId;
                params.timingAdvanceCommand = item.taValue;
                m_xnSapUser->RecvLtmInformation(params);
            }
        }
    }
    else if (procedureCode == NrEpcXnHeader::CellSwitchNotification)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            // TS 38.423 V19 clause 8.6.3
            NS_LOG_LOGIC("Recv Xn message: CELL SWITCH NOTIFICATION");
            NrEpcXnCellSwitchNotificationHeader xnNotificationHeader;
            packet->RemoveHeader(xnNotificationHeader);
            const NrEpcXnCellSwitchNotificationParams message = xnNotificationHeader.GetParams();
            NrEpcXnSap::LtmInformationParams params;
            params.type = NrEpcXnSap::LtmCellSwitchNotification;
            params.oldGnbUeXnapId = static_cast<uint16_t>(message.sourceNgRanNodeUeXnapId);
            params.newGnbUeXnapId = static_cast<uint16_t>(message.targetNgRanNodeUeXnapId);
            params.sourceCellId = cellsInfo->m_remoteCellId;
            params.targetCellId = message.targetCellId;
            if (!message.cellSwitchTaInformationList.empty())
            {
                params.timingAdvanceCommand = message.cellSwitchTaInformationList.front().taValue;
            }
            for (const auto& item : message.ueAssociationInformationList)
            {
                NrEpcXnSap::LtmCandidateItem candidate;
                candidate.cellId = item.candidateCellId;
                candidate.rnti = static_cast<uint16_t>(item.lastTargetNgRanNodeUeXnapId);
                params.candidates.push_back(candidate);
            }
            m_xnSapUser->RecvLtmInformation(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::LtmConfigurationUpdate)
    {
        // TS 38.423 V19 clause 8.6.1
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: LTM CONFIGURATION UPDATE");
            NrEpcXnLtmConfigurationUpdateHeader xnUpdateHeader;
            packet->RemoveHeader(xnUpdateHeader);
            NrEpcXnSap::LtmConfigurationUpdateParams params;
            params.sourceCellId = cellsInfo->m_remoteCellId;
            params.targetCellId = cellsInfo->m_localCellId;
            params.message = xnUpdateHeader.GetParams();
            m_xnSapUser->RecvLtmConfigurationUpdate(params);
        }
        else if (messageType == NrEpcXnHeader::SuccessfulOutcome)
        {
            NS_LOG_LOGIC("Recv Xn message: LTM CONFIGURATION UPDATE ACKNOWLEDGE");
            NrEpcXnLtmConfigurationUpdateAckHeader xnAckHeader;
            packet->RemoveHeader(xnAckHeader);
            NrEpcXnSap::LtmConfigurationUpdateAckParams params;
            params.sourceCellId = cellsInfo->m_localCellId;
            params.targetCellId = cellsInfo->m_remoteCellId;
            params.message = xnAckHeader.GetParams();
            m_xnSapUser->RecvLtmConfigurationUpdateAck(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::EarlyStatusTransfer)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: EARLY STATUS TRANSFER");

            NrEpcXnEarlyStatusTransferHeader xnEarlyStatusHeader;
            packet->RemoveHeader(xnEarlyStatusHeader);

            NS_LOG_INFO("Xn EarlyStatusTransfer header: " << xnEarlyStatusHeader);

            NrEpcXnSapUser::EarlyStatusTransferParams params;
            params.oldGnbUeXnapId = xnEarlyStatusHeader.GetOldGnbUeXnapId();
            params.newGnbUeXnapId = xnEarlyStatusHeader.GetNewGnbUeXnapId();
            params.sourceCellId = cellsInfo->m_remoteCellId;
            params.targetCellId = cellsInfo->m_localCellId;
            params.drbsSubjectToEarlyStatusTransferList =
                xnEarlyStatusHeader.GetDrbsSubjectToEarlyStatusTransferList();

            m_xnSapUser->RecvEarlyStatusTransfer(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::XnSetup)
    {
        // Node-association (non UE-associated) Xn Setup elementary procedure (TS 38.423 clause
        // 8.4.1; the XN SETUP FAILURE unsuccessful outcome is not modelled). The peer's
        // served-cell advertisement is stored, keyed by the peer cell ID. On the REQUEST, the
        // responder replies with its own XN SETUP RESPONSE. This is a NrEpcXn-internal
        // procedure (no per-UE NrEpcXnSapUser primitive).
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: XN SETUP REQUEST");
            NrEpcXnSetupRequestHeader xnSetupReqHeader;
            packet->RemoveHeader(xnSetupReqHeader);
            NS_LOG_INFO("Xn XnSetupRequest header: " << xnSetupReqHeader);

            m_peerServedCells[cellsInfo->m_remoteCellId] = xnSetupReqHeader.GetServedCells();
            NS_LOG_LOGIC("Stored " << xnSetupReqHeader.GetServedCells().size()
                                   << " served cell(s) from peer cellId "
                                   << cellsInfo->m_remoteCellId);

            DoSendXnSetupResponse(cellsInfo->m_localCellId, cellsInfo->m_remoteCellId);
        }
        else if (messageType == NrEpcXnHeader::SuccessfulOutcome)
        {
            NS_LOG_LOGIC("Recv Xn message: XN SETUP RESPONSE");
            NrEpcXnSetupResponseHeader xnSetupRespHeader;
            packet->RemoveHeader(xnSetupRespHeader);
            NS_LOG_INFO("Xn XnSetupResponse header: " << xnSetupRespHeader);

            m_peerServedCells[cellsInfo->m_remoteCellId] = xnSetupRespHeader.GetServedCells();
            NS_LOG_LOGIC("Stored " << xnSetupRespHeader.GetServedCells().size()
                                   << " served cell(s) from peer cellId "
                                   << cellsInfo->m_remoteCellId);
        }
    }
    else if (procedureCode == NrEpcXnHeader::NgRanNodeConfigurationUpdate)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: NG-RAN NODE CONFIGURATION UPDATE");
            NrEpcXnNgRanNodeConfigurationUpdateHeader xnCfgUpdHeader;
            packet->RemoveHeader(xnCfgUpdHeader);
            NS_LOG_INFO("Xn NgRanNodeConfigurationUpdate header: " << xnCfgUpdHeader);
        }
        else if (messageType == NrEpcXnHeader::SuccessfulOutcome)
        {
            NS_LOG_LOGIC("Recv Xn message: NG-RAN NODE CONFIGURATION UPDATE ACKNOWLEDGE");
            NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader xnCfgUpdAckHeader;
            packet->RemoveHeader(xnCfgUpdAckHeader);
            NS_LOG_INFO("Xn NgRanNodeConfigurationUpdateAcknowledge header: " << xnCfgUpdAckHeader);
        }
    }
    else if (procedureCode == NrEpcXnHeader::Reset)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: RESET REQUEST");
            NrEpcXnResetRequestHeader xnResetReqHeader;
            packet->RemoveHeader(xnResetReqHeader);
            NS_LOG_INFO("Xn ResetRequest header: " << xnResetReqHeader);
        }
        else if (messageType == NrEpcXnHeader::SuccessfulOutcome)
        {
            NS_LOG_LOGIC("Recv Xn message: RESET RESPONSE");
            NrEpcXnResetResponseHeader xnResetRespHeader;
            packet->RemoveHeader(xnResetRespHeader);
            NS_LOG_INFO("Xn ResetResponse header: " << xnResetRespHeader);
        }
    }
    else if (procedureCode == NrEpcXnHeader::ErrorIndication)
    {
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: ERROR INDICATION");
            NrEpcXnErrorIndicationHeader xnErrIndHeader;
            packet->RemoveHeader(xnErrIndHeader);
            NS_LOG_INFO("Xn ErrorIndication header: " << xnErrIndHeader);
            m_rxErrorIndicationTrace(
                cellsInfo->m_localCellId,
                cellsInfo->m_remoteCellId,
                xnErrIndHeader.GetCause(),
                static_cast<uint8_t>(xnErrIndHeader.GetCriticalityDiagnostics() >> 8));
        }
    }
    else if (procedureCode == NrEpcXnHeader::RetrieveUeContext)
    {
        // Retrieve UE Context elementary procedure (TS 38.423 clause 8.2.4; with its
        // unsuccessful outcome of clause 8.2.4.3), used during RRC re-establishment: the new
        // (target) gNB fetches the UE context from the last-serving (old) gNB. Both messages
        // are UE-associated and are forwarded to the RRC via the NrEpcXnSapUser.
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: RETRIEVE UE CONTEXT REQUEST");
            NrEpcXnRetrieveUeContextRequestHeader xnRetrieveReqHeader;
            packet->RemoveHeader(xnRetrieveReqHeader);
            NS_LOG_INFO("Xn RetrieveUeContextRequest header: " << xnRetrieveReqHeader);

            NrEpcXnSapUser::RetrieveUeContextRequestParams params;
            params.newGnbUeXnapId = xnRetrieveReqHeader.GetNewGnbUeXnapId();
            params.cRnti = xnRetrieveReqHeader.GetCRnti();
            params.sourceCellId = cellsInfo->m_localCellId;
            params.targetCellId = cellsInfo->m_remoteCellId;
            params.cause = xnRetrieveReqHeader.GetCause();
            params.integrityProtection = xnRetrieveReqHeader.GetIntegrityProtection();

            NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
            NS_LOG_LOGIC("cRnti = " << params.cRnti);
            NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
            NS_LOG_LOGIC("targetCellId = " << params.targetCellId);

            m_xnSapUser->RecvRetrieveUeContextRequest(params);
        }
        else if (messageType == NrEpcXnHeader::SuccessfulOutcome)
        {
            NS_LOG_LOGIC("Recv Xn message: RETRIEVE UE CONTEXT RESPONSE");
            NrEpcXnRetrieveUeContextResponseHeader xnRetrieveRespHeader;
            packet->RemoveHeader(xnRetrieveRespHeader);
            NS_LOG_INFO("Xn RetrieveUeContextResponse header: " << xnRetrieveRespHeader);

            NrEpcXnSapUser::RetrieveUeContextResponseParams params;
            params.oldGnbUeXnapId = xnRetrieveRespHeader.GetOldGnbUeXnapId();
            params.newGnbUeXnapId = xnRetrieveRespHeader.GetNewGnbUeXnapId();
            params.sourceCellId = cellsInfo->m_remoteCellId;
            params.targetCellId = cellsInfo->m_localCellId;
            params.admittedBearers = xnRetrieveRespHeader.GetAdmittedBearers();
            params.amfUeNgapId = xnRetrieveRespHeader.GetAmfUeNgapId();
            params.ueContextBearers = xnRetrieveRespHeader.GetUeContextBearers();

            NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
            NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
            NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
            NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
            NS_LOG_LOGIC("admittedBearers size = " << params.admittedBearers.size());

            m_xnSapUser->RecvRetrieveUeContextResponse(params);
        }
        else if (messageType == NrEpcXnHeader::UnsuccessfulOutcome)
        {
            NS_LOG_LOGIC("Recv Xn message: RETRIEVE UE CONTEXT FAILURE");
            NrEpcXnRetrieveUeContextFailureHeader xnRetrieveFailHeader;
            packet->RemoveHeader(xnRetrieveFailHeader);

            NrEpcXnSapUser::RetrieveUeContextFailureParams params;
            params.newGnbUeXnapId = xnRetrieveFailHeader.GetNewGnbUeXnapId();
            params.sourceCellId = cellsInfo->m_remoteCellId;
            params.targetCellId = cellsInfo->m_localCellId;
            params.cause = xnRetrieveFailHeader.GetCause();
            m_xnSapUser->RecvRetrieveUeContextFailure(params);
        }
    }
    else if (procedureCode == NrEpcXnHeader::SnAddition)
    {
        // NR-DC S-Node Addition Preparation (TS 38.423 8.3.1, 9.1.2 / TS 37.340 10.2.2). The MN
        // sends the request to the candidate SN; the SN admits and replies with the
        // acknowledge carrying the allocated SCG C-RNTI. Both messages are
        // UE-associated and forwarded to the RRC via the NrEpcXnSapUser.
        if (messageType == NrEpcXnHeader::InitiatingMessage)
        {
            NS_LOG_LOGIC("Recv Xn message: S-NODE ADDITION REQUEST");
            NrEpcXnSnAdditionRequestHeader xnSnAddReqHeader;
            packet->RemoveHeader(xnSnAddReqHeader);
            NS_LOG_INFO("Xn SnAdditionRequest header: " << xnSnAddReqHeader);

            NrEpcXnSapUser::SnAdditionRequestParams params;
            params.mnGnbUeXnapId = xnSnAddReqHeader.GetMnGnbUeXnapId();
            params.mnCellId = cellsInfo->m_remoteCellId;
            params.snCellId = cellsInfo->m_localCellId;
            params.imsi = xnSnAddReqHeader.GetImsi();
            params.bearers = xnSnAddReqHeader.GetBearers();

            NS_LOG_LOGIC("mnGnbUeXnapId = " << params.mnGnbUeXnapId);
            NS_LOG_LOGIC("mnCellId = " << params.mnCellId);
            NS_LOG_LOGIC("snCellId = " << params.snCellId);
            NS_LOG_LOGIC("imsi = " << params.imsi);

            m_xnSapUser->RecvSnAdditionRequest(params);
        }
        else if (messageType == NrEpcXnHeader::SuccessfulOutcome)
        {
            NS_LOG_LOGIC("Recv Xn message: S-NODE ADDITION REQUEST ACKNOWLEDGE");
            NrEpcXnSnAdditionRequestAckHeader xnSnAddAckHeader;
            packet->RemoveHeader(xnSnAddAckHeader);
            NS_LOG_INFO("Xn SnAdditionRequestAck header: " << xnSnAddAckHeader);

            NrEpcXnSapUser::SnAdditionRequestAckParams params;
            params.mnGnbUeXnapId = xnSnAddAckHeader.GetMnGnbUeXnapId();
            params.snGnbUeXnapId = xnSnAddAckHeader.GetSnGnbUeXnapId();
            params.mnCellId = cellsInfo->m_localCellId;
            params.snCellId = cellsInfo->m_remoteCellId;
            params.snRnti = xnSnAddAckHeader.GetSnRnti();
            params.admittedBearers = xnSnAddAckHeader.GetAdmittedBearers();

            NS_LOG_LOGIC("mnGnbUeXnapId = " << params.mnGnbUeXnapId);
            NS_LOG_LOGIC("snGnbUeXnapId = " << params.snGnbUeXnapId);
            NS_LOG_LOGIC("snRnti = " << params.snRnti);

            m_xnSapUser->RecvSnAdditionRequestAck(params);
        }
    }
    else
    {
        HandleUnknownProcedureCode(cellsInfo->m_localCellId,
                                   cellsInfo->m_remoteCellId,
                                   messageType,
                                   procedureCode,
                                   xnHeader.GetCriticality());
    }
}

void
NrEpcXn::HandleUnknownProcedureCode(uint16_t localCellId,
                                    uint16_t remoteCellId,
                                    uint8_t messageType,
                                    uint8_t procedureCode,
                                    uint8_t criticality)
{
    NS_LOG_FUNCTION(this << localCellId << remoteCellId << +messageType << +procedureCode
                         << +criticality);

    if (criticality == NrEpcXnHeader::Ignore)
    {
        NS_LOG_INFO("Ignoring Xn message with not comprehended procedure code " << +procedureCode);
        return;
    }

    const uint16_t cause = (criticality == NrEpcXnHeader::Notify)
                               ? NrEpcXnSap::AbstractSyntaxErrorIgnoreAndNotify
                               : NrEpcXnSap::AbstractSyntaxErrorReject;
    const uint16_t criticalityDiagnostics = (static_cast<uint16_t>(procedureCode) << 8) |
                                            ((messageType & 0x3) << 2) | (criticality & 0x3);
    NS_LOG_INFO("Xn message with not comprehended procedure code "
                << +procedureCode << ": sending ERROR INDICATION to cellId " << remoteCellId);
    DoSendErrorIndication(localCellId, remoteCellId, cause, criticalityDiagnostics);
}

void
NrEpcXn::DoSendErrorIndication(uint16_t localCellId,
                               uint16_t remoteCellId,
                               uint16_t cause,
                               uint16_t criticalityDiagnostics)
{
    NS_LOG_FUNCTION(this << localCellId << remoteCellId << cause << criticalityDiagnostics);

    auto it = m_xnInterfaceSockets.find(remoteCellId);
    NS_ASSERT_MSG(it != m_xnInterfaceSockets.end(),
                  "Missing infos for remoteCellId = " << remoteCellId);
    Ptr<Socket> sourceSocket = it->second->m_localCtrlPlaneSocket;
    Ipv4Address targetIpAddr = it->second->m_remoteIpAddr;

    NS_LOG_INFO("Send Xn message: ERROR INDICATION");

    // The indication is not UE-associated here: the UE XnAP IDs are optional (TS 38.423 clause
    // 9.1.3.12) and a message with an unknown procedure code cannot be parsed for them.
    NrEpcXnErrorIndicationHeader xnErrIndHeader;
    xnErrIndHeader.SetOldGnbUeXnapId(0);
    xnErrIndHeader.SetNewGnbUeXnapId(0);
    xnErrIndHeader.SetCause(cause);
    xnErrIndHeader.SetCriticalityDiagnostics(criticalityDiagnostics);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::ErrorIndication);
    xnHeader.SetLengthOfIes(xnErrIndHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnErrIndHeader.GetNumberOfIes());

    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnErrIndHeader);
    packet->AddHeader(xnHeader);

    m_txErrorIndicationTrace(localCellId,
                             remoteCellId,
                             cause,
                             static_cast<uint8_t>(criticalityDiagnostics >> 8));

    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xncUdpPort));
}

void
NrEpcXn::RecvFromXnuSocket(Ptr<Socket> socket)
{
    NS_LOG_FUNCTION(this << socket);

    NS_LOG_LOGIC("Recv UE DATA through Xn-U interface from Socket");
    Ptr<Packet> packet = socket->Recv();
    NS_LOG_LOGIC("packetLen = " << packet->GetSize());

    NS_ASSERT_MSG(m_xnInterfaceCellIds.find(socket) != m_xnInterfaceCellIds.end(),
                  "Missing infos of local and remote CellId");
    Ptr<NrXnCellInfo> cellsInfo = m_xnInterfaceCellIds[socket];

    NrGtpuHeader gtpu;
    packet->RemoveHeader(gtpu);

    NS_LOG_LOGIC("GTP-U header: " << gtpu);

    NrEpcXnSapUser::UeDataParams params;
    params.sourceCellId = cellsInfo->m_remoteCellId;
    params.targetCellId = cellsInfo->m_localCellId;
    params.gtpTeid = gtpu.GetTeid();
    params.ueData = packet;
    params.pdcpPdu = gtpu.GetNPduNumberFlag();

    m_xnSapUser->RecvUeData(params);
}

//
// Implementation of the Xn SAP Provider
//
void
NrEpcXn::DoSendHandoverRequest(NrEpcXnSapProvider::HandoverRequestParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
    NS_LOG_LOGIC("mmeUeS1apId  = " << params.mmeUeS1apId);

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.targetCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for targetCellId = " << params.targetCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[params.targetCellId];
    Ptr<Socket> sourceSocket = socketInfo->m_localCtrlPlaneSocket;
    Ipv4Address targetIpAddr = socketInfo->m_remoteIpAddr;

    NS_LOG_LOGIC("sourceSocket = " << sourceSocket);
    NS_LOG_LOGIC("targetIpAddr = " << targetIpAddr);

    NS_LOG_INFO("Send Xn message: HANDOVER REQUEST");

    // Build the Xn message
    NrEpcXnHandoverRequestHeader xnHoReqHeader;
    xnHoReqHeader.SetOldGnbUeXnapId(params.oldGnbUeXnapId);
    xnHoReqHeader.SetCause(params.cause);
    xnHoReqHeader.SetTargetCellId(params.targetCellId);
    xnHoReqHeader.SetMmeUeS1apId(params.mmeUeS1apId);
    xnHoReqHeader.SetUeAggregateMaxBitRateDownlink(params.ueAggregateMaxBitRateDownlink);
    xnHoReqHeader.SetUeAggregateMaxBitRateUplink(params.ueAggregateMaxBitRateUplink);
    xnHoReqHeader.SetBearers(params.bearers);
    if (params.haveChoInformationRequest)
    {
        xnHoReqHeader.SetChoInformationRequest(params.choTrigger,
                                               params.choTargetGnbUeXnapId,
                                               params.choEstimatedArrivalProbability);
    }
    if (params.haveLtmInformation)
    {
        xnHoReqHeader.SetLtmInformation(params.ltmRequestedRnti, params.ltmConfigIdMapping);
    }

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::HandoverPreparation);
    xnHeader.SetLengthOfIes(xnHoReqHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnHoReqHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn HandoverRequest header: " << xnHoReqHeader);

    // Build the Xn packet
    Ptr<Packet> packet = (params.rrcContext) ? (params.rrcContext) : (Create<Packet>());
    packet->AddHeader(xnHoReqHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendHandoverRequestAck(NrEpcXnSapProvider::HandoverRequestAckParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
    NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.sourceCellId) != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for sourceCellId = " << params.sourceCellId);

    Ptr<Socket> localSocket = m_xnInterfaceSockets[params.sourceCellId]->m_localCtrlPlaneSocket;
    Ipv4Address remoteIpAddr = m_xnInterfaceSockets[params.sourceCellId]->m_remoteIpAddr;

    NS_LOG_LOGIC("localSocket = " << localSocket);
    NS_LOG_LOGIC("remoteIpAddr = " << remoteIpAddr);

    NS_LOG_INFO("Send Xn message: HANDOVER REQUEST ACK");

    // Build the Xn message
    NrEpcXnHandoverRequestAckHeader xnHoAckHeader;
    xnHoAckHeader.SetOldGnbUeXnapId(params.oldGnbUeXnapId);
    xnHoAckHeader.SetNewGnbUeXnapId(params.newGnbUeXnapId);
    xnHoAckHeader.SetAdmittedBearers(params.admittedBearers);
    xnHoAckHeader.SetNotAdmittedBearers(params.notAdmittedBearers);
    if (params.haveChoInformationAck)
    {
        xnHoAckHeader.SetChoInformationAck(params.choRequestedTargetCellId,
                                           params.choMaxPreparations);
    }
    if (params.haveLtmInformation)
    {
        xnHoAckHeader.SetLtmInformation(params.ltmCfraPreambleId,
                                        params.ltmEarlySyncPreambleId,
                                        params.ltmNoSecurityChangeId);
    }

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::SuccessfulOutcome);
    xnHeader.SetProcedureCode(NrEpcXnHeader::HandoverPreparation);
    xnHeader.SetLengthOfIes(xnHoAckHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnHoAckHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn HandoverAck header: " << xnHoAckHeader);
    NS_LOG_INFO("RRC context: " << params.rrcContext);

    // Build the Xn packet
    Ptr<Packet> packet = (params.rrcContext) ? (params.rrcContext) : (Create<Packet>());
    packet->AddHeader(xnHoAckHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    localSocket->SendTo(packet, 0, InetSocketAddress(remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendHandoverPreparationFailure(
    NrEpcXnSapProvider::HandoverPreparationFailureParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
    NS_LOG_LOGIC("cause = " << params.cause);
    NS_LOG_LOGIC("criticalityDiagnostics = " << params.criticalityDiagnostics);

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.sourceCellId) != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for sourceCellId = " << params.sourceCellId);

    Ptr<Socket> localSocket = m_xnInterfaceSockets[params.sourceCellId]->m_localCtrlPlaneSocket;
    Ipv4Address remoteIpAddr = m_xnInterfaceSockets[params.sourceCellId]->m_remoteIpAddr;

    NS_LOG_LOGIC("localSocket = " << localSocket);
    NS_LOG_LOGIC("remoteIpAddr = " << remoteIpAddr);

    NS_LOG_INFO("Send Xn message: HANDOVER PREPARATION FAILURE");

    // Build the Xn message
    NrEpcXnHandoverPreparationFailureHeader xnHoPrepFailHeader;
    xnHoPrepFailHeader.SetOldGnbUeXnapId(params.oldGnbUeXnapId);
    xnHoPrepFailHeader.SetCause(params.cause);
    xnHoPrepFailHeader.SetCriticalityDiagnostics(params.criticalityDiagnostics);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::UnsuccessfulOutcome);
    xnHeader.SetProcedureCode(NrEpcXnHeader::HandoverPreparation);
    xnHeader.SetLengthOfIes(xnHoPrepFailHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnHoPrepFailHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn HandoverPrepFail header: " << xnHoPrepFailHeader);

    // Build the Xn packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnHoPrepFailHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    localSocket->SendTo(packet, 0, InetSocketAddress(remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendSnStatusTransfer(NrEpcXnSapProvider::SnStatusTransferParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
    NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
    NS_LOG_LOGIC("erabsList size = " << params.erabsSubjectToStatusTransferList.size());

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.targetCellId) != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for targetCellId = " << params.targetCellId);

    Ptr<Socket> localSocket = m_xnInterfaceSockets[params.targetCellId]->m_localCtrlPlaneSocket;
    Ipv4Address remoteIpAddr = m_xnInterfaceSockets[params.targetCellId]->m_remoteIpAddr;

    NS_LOG_LOGIC("localSocket = " << localSocket);
    NS_LOG_LOGIC("remoteIpAddr = " << remoteIpAddr);

    NS_LOG_INFO("Send Xn message: SN STATUS TRANSFER");

    // Build the Xn message
    NrEpcXnSnStatusTransferHeader xnSnStatusXferHeader;
    xnSnStatusXferHeader.SetOldGnbUeXnapId(params.oldGnbUeXnapId);
    xnSnStatusXferHeader.SetNewGnbUeXnapId(params.newGnbUeXnapId);
    xnSnStatusXferHeader.SetErabsSubjectToStatusTransferList(
        params.erabsSubjectToStatusTransferList);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::SnStatusTransfer);
    xnHeader.SetLengthOfIes(xnSnStatusXferHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnSnStatusXferHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn SnStatusTransfer header: " << xnSnStatusXferHeader);

    // Build the Xn packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnSnStatusXferHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    localSocket->SendTo(packet, 0, InetSocketAddress(remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendUeContextRelease(NrEpcXnSapProvider::UeContextReleaseParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
    NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.sourceCellId) != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for sourceCellId = " << params.sourceCellId);

    Ptr<Socket> localSocket = m_xnInterfaceSockets[params.sourceCellId]->m_localCtrlPlaneSocket;
    Ipv4Address remoteIpAddr = m_xnInterfaceSockets[params.sourceCellId]->m_remoteIpAddr;

    NS_LOG_LOGIC("localSocket = " << localSocket);
    NS_LOG_LOGIC("remoteIpAddr = " << remoteIpAddr);

    NS_LOG_INFO("Send Xn message: UE CONTEXT RELEASE");

    // Build the Xn message
    NrEpcXnUeContextReleaseHeader xnUeCtxReleaseHeader;
    xnUeCtxReleaseHeader.SetOldGnbUeXnapId(params.oldGnbUeXnapId);
    xnUeCtxReleaseHeader.SetNewGnbUeXnapId(params.newGnbUeXnapId);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::UeContextRelease);
    xnHeader.SetLengthOfIes(xnUeCtxReleaseHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnUeCtxReleaseHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn UeContextRelease header: " << xnUeCtxReleaseHeader);

    // Build the Xn packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnUeCtxReleaseHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    localSocket->SendTo(packet, 0, InetSocketAddress(remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendLoadInformation(NrEpcXnSapProvider::LoadInformationParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
    NS_LOG_LOGIC("cellInformationList size = " << params.cellInformationList.size());

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.targetCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for targetCellId = " << params.targetCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[params.targetCellId];
    Ptr<Socket> sourceSocket = socketInfo->m_localCtrlPlaneSocket;
    Ipv4Address targetIpAddr = socketInfo->m_remoteIpAddr;

    NS_LOG_LOGIC("sourceSocket = " << sourceSocket);
    NS_LOG_LOGIC("targetIpAddr = " << targetIpAddr);

    NS_LOG_INFO("Send Xn message: LOAD INFORMATION");

    // Build the Xn message
    NrEpcXnLoadInformationHeader xnLoadInfoHeader;
    xnLoadInfoHeader.SetCellInformationList(params.cellInformationList);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::LoadIndication);
    xnHeader.SetLengthOfIes(xnLoadInfoHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnLoadInfoHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn LoadInformation header: " << xnLoadInfoHeader);

    // Build the Xn packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnLoadInfoHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendResourceStatusUpdate(NrEpcXnSapProvider::ResourceStatusUpdateParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
    NS_LOG_LOGIC("gnb1MeasurementId = " << params.gnb1MeasurementId);
    NS_LOG_LOGIC("gnb2MeasurementId = " << params.gnb2MeasurementId);
    NS_LOG_LOGIC("cellMeasurementResultList size = " << params.cellMeasurementResultList.size());

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.targetCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for targetCellId = " << params.targetCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[params.targetCellId];
    Ptr<Socket> sourceSocket = socketInfo->m_localCtrlPlaneSocket;
    Ipv4Address targetIpAddr = socketInfo->m_remoteIpAddr;

    NS_LOG_LOGIC("sourceSocket = " << sourceSocket);
    NS_LOG_LOGIC("targetIpAddr = " << targetIpAddr);

    NS_LOG_INFO("Send Xn message: RESOURCE STATUS UPDATE");

    // Build the Xn message
    NrEpcXnResourceStatusUpdateHeader xnResourceStatUpdHeader;
    xnResourceStatUpdHeader.SetGnb1MeasurementId(params.gnb1MeasurementId);
    xnResourceStatUpdHeader.SetGnb2MeasurementId(params.gnb2MeasurementId);
    xnResourceStatUpdHeader.SetCellMeasurementResultList(params.cellMeasurementResultList);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::ResourceStatusReporting);
    xnHeader.SetLengthOfIes(xnResourceStatUpdHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnResourceStatUpdHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn ResourceStatusUpdate header: " << xnResourceStatUpdHeader);

    // Build the Xn packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnResourceStatUpdHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendUeData(NrEpcXnSapProvider::UeDataParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);
    NS_LOG_LOGIC("gtpTeid = " << params.gtpTeid);

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.targetCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for targetCellId = " << params.targetCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[params.targetCellId];
    Ptr<Socket> sourceSocket = socketInfo->m_localUserPlaneSocket;
    Ipv4Address targetIpAddr = socketInfo->m_remoteIpAddr;

    NS_LOG_LOGIC("sourceSocket = " << sourceSocket);
    NS_LOG_LOGIC("targetIpAddr = " << targetIpAddr);

    NrGtpuHeader gtpu;
    gtpu.SetTeid(params.gtpTeid);
    // The N-PDU number flag stands for the PDCP PDU number of the GTP-U extension header: the
    // payload keeps the PDCP SN that the sender gave it
    gtpu.SetNPduNumberFlag(params.pdcpPdu);
    gtpu.SetLength(params.ueData->GetSize() + gtpu.GetSerializedSize() -
                   8); /// \todo This should be done in NrGtpuHeader
    NS_LOG_INFO("GTP-U header: " << gtpu);

    Ptr<Packet> packet = params.ueData;
    packet->AddHeader(gtpu);

    NS_LOG_INFO("Forward UE DATA through Xn interface");
    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xnuUdpPort));
}

void
NrEpcXn::DoSendHandoverCancel(NrEpcXnSapProvider::HandoverCancelParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
    NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.targetCellId) != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for targetCellId = " << params.targetCellId);

    Ptr<Socket> localSocket = m_xnInterfaceSockets[params.targetCellId]->m_localCtrlPlaneSocket;
    Ipv4Address remoteIpAddr = m_xnInterfaceSockets[params.targetCellId]->m_remoteIpAddr;

    NS_LOG_LOGIC("localSocket = " << localSocket);
    NS_LOG_LOGIC("remoteIpAddr = " << remoteIpAddr);

    NS_LOG_INFO("Send Xn message: HANDOVER CANCEL");

    // Build the Xn message
    NrEpcXnHandoverCancelHeader xnHandoverCancelHeader;
    xnHandoverCancelHeader.SetOldGnbUeXnapId(params.oldGnbUeXnapId);
    xnHandoverCancelHeader.SetNewGnbUeXnapId(params.newGnbUeXnapId);
    xnHandoverCancelHeader.SetCause(params.cause);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::HandoverCancel);
    xnHeader.SetLengthOfIes(xnHandoverCancelHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnHandoverCancelHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn HandoverCancel header: " << xnHandoverCancelHeader);

    // Build the Xn packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnHandoverCancelHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    localSocket->SendTo(packet, 0, InetSocketAddress(remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendHandoverSuccess(NrEpcXnSapProvider::HandoverSuccessParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
    NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);

    // The message is routed to the source NG-RAN node, identified by sourceCellId.
    auto it = m_xnInterfaceSockets.find(params.sourceCellId);
    NS_ASSERT_MSG(it != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for sourceCellId = " << params.sourceCellId);
    Ptr<Socket> localSocket = it->second->m_localCtrlPlaneSocket;
    Ipv4Address remoteIpAddr = it->second->m_remoteIpAddr;

    NS_LOG_INFO("Send Xn message: HANDOVER SUCCESS");

    NrEpcXnHandoverSuccessHeader xnHoSuccessHeader;
    xnHoSuccessHeader.SetOldGnbUeXnapId(params.oldGnbUeXnapId);
    xnHoSuccessHeader.SetNewGnbUeXnapId(params.newGnbUeXnapId);
    xnHoSuccessHeader.SetTargetCellId(params.targetCellId);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::HandoverSuccess);
    xnHeader.SetLengthOfIes(xnHoSuccessHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnHoSuccessHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn HandoverSuccess header: " << xnHoSuccessHeader);

    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnHoSuccessHeader);
    packet->AddHeader(xnHeader);

    localSocket->SendTo(packet, 0, InetSocketAddress(remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendLtmInformation(NrEpcXnSapProvider::LtmInformationParams params)
{
    NS_LOG_FUNCTION(this);

    // The timing advance goes from the candidate to the serving cell, the rest the other way
    const uint16_t peerCellId =
        params.type == NrEpcXnSap::LtmTaInformation ? params.sourceCellId : params.targetCellId;
    auto it = m_xnInterfaceSockets.find(peerCellId);
    NS_ASSERT_MSG(it != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for cellId = " << peerCellId);
    Ptr<Socket> localSocket = it->second->m_localCtrlPlaneSocket;
    Ipv4Address remoteIpAddr = it->second->m_remoteIpAddr;

    Ptr<Packet> packet = Create<Packet>();
    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    if (params.type == NrEpcXnSap::LtmTaInformation)
    {
        // TS 38.423 V19 clause 8.6.2
        NS_LOG_INFO("Send Xn message: TA INFORMATION TRANSFER");
        NrEpcXnLtmTaInformationItem item;
        item.earlyRachResourcesRequesterId = params.oldGnbUeXnapId;
        item.candidateCellId = params.targetCellId;
        item.taValue = params.timingAdvanceCommand;
        NrEpcXnTaInformationTransferParams message;
        message.taInformationList.push_back(item);
        NrEpcXnTaInformationTransferHeader xnTaHeader;
        xnTaHeader.SetParams(message);
        xnHeader.SetProcedureCode(NrEpcXnHeader::TaInformationTransfer);
        xnHeader.SetLengthOfIes(xnTaHeader.GetLengthOfIes());
        xnHeader.SetNumberOfIes(xnTaHeader.GetNumberOfIes());
        packet->AddHeader(xnTaHeader);
    }
    else
    {
        // TS 38.423 V19 clause 8.6.3
        NS_LOG_INFO("Send Xn message: CELL SWITCH NOTIFICATION");
        NrEpcXnCellSwitchNotificationParams message;
        message.sourceNgRanNodeUeXnapId = params.oldGnbUeXnapId;
        message.targetNgRanNodeUeXnapId = params.newGnbUeXnapId;
        message.targetCellId = params.targetCellId;
        for (const auto& candidate : params.candidates)
        {
            message.ueAssociationInformationList.push_back({candidate.cellId, candidate.rnti});
        }
        if (params.timingAdvanceCommand != 0xFFF)
        {
            message.cellSwitchTaInformationList.push_back(
                {params.targetCellId, params.timingAdvanceCommand, std::nullopt});
        }
        NrEpcXnCellSwitchNotificationHeader xnNotificationHeader;
        xnNotificationHeader.SetParams(message);
        xnHeader.SetProcedureCode(NrEpcXnHeader::CellSwitchNotification);
        xnHeader.SetLengthOfIes(xnNotificationHeader.GetLengthOfIes());
        xnHeader.SetNumberOfIes(xnNotificationHeader.GetNumberOfIes());
        packet->AddHeader(xnNotificationHeader);
    }
    packet->AddHeader(xnHeader);

    localSocket->SendTo(packet, 0, InetSocketAddress(remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendLtmConfigurationUpdate(NrEpcXnSapProvider::LtmConfigurationUpdateParams params)
{
    NS_LOG_FUNCTION(this << params.sourceCellId << params.targetCellId);
    auto it = m_xnInterfaceSockets.find(params.targetCellId);
    NS_ASSERT_MSG(it != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for cellId = " << params.targetCellId);
    NS_LOG_INFO("Send Xn message: LTM CONFIGURATION UPDATE");
    NrEpcXnLtmConfigurationUpdateHeader xnUpdateHeader;
    xnUpdateHeader.SetParams(params.message);
    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::LtmConfigurationUpdate);
    xnHeader.SetLengthOfIes(xnUpdateHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnUpdateHeader.GetNumberOfIes());
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnUpdateHeader);
    packet->AddHeader(xnHeader);
    it->second->m_localCtrlPlaneSocket->SendTo(
        packet,
        0,
        InetSocketAddress(it->second->m_remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendLtmConfigurationUpdateAck(NrEpcXnSapProvider::LtmConfigurationUpdateAckParams params)
{
    NS_LOG_FUNCTION(this << params.sourceCellId << params.targetCellId);
    auto it = m_xnInterfaceSockets.find(params.sourceCellId);
    NS_ASSERT_MSG(it != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for cellId = " << params.sourceCellId);
    NS_LOG_INFO("Send Xn message: LTM CONFIGURATION UPDATE ACKNOWLEDGE");
    NrEpcXnLtmConfigurationUpdateAckHeader xnAckHeader;
    xnAckHeader.SetParams(params.message);
    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::SuccessfulOutcome);
    xnHeader.SetProcedureCode(NrEpcXnHeader::LtmConfigurationUpdate);
    xnHeader.SetLengthOfIes(xnAckHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnAckHeader.GetNumberOfIes());
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnAckHeader);
    packet->AddHeader(xnHeader);
    it->second->m_localCtrlPlaneSocket->SendTo(
        packet,
        0,
        InetSocketAddress(it->second->m_remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendConditionalHandoverCancel(NrEpcXnSapProvider::ConditionalHandoverCancelParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
    NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);

    // The message is routed to the source NG-RAN node, identified by sourceCellId.
    auto it = m_xnInterfaceSockets.find(params.sourceCellId);
    NS_ASSERT_MSG(it != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for sourceCellId = " << params.sourceCellId);
    Ptr<Socket> localSocket = it->second->m_localCtrlPlaneSocket;
    Ipv4Address remoteIpAddr = it->second->m_remoteIpAddr;

    NS_LOG_INFO("Send Xn message: CONDITIONAL HANDOVER CANCEL");

    NrEpcXnConditionalHandoverCancelHeader xnChoCancelHeader;
    xnChoCancelHeader.SetOldGnbUeXnapId(params.oldGnbUeXnapId);
    xnChoCancelHeader.SetNewGnbUeXnapId(params.newGnbUeXnapId);
    xnChoCancelHeader.SetCause(params.cause);
    xnChoCancelHeader.SetCandidateCellsToCancel(params.candidateCellsToCancel);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::ConditionalHandoverCancel);
    xnHeader.SetLengthOfIes(xnChoCancelHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnChoCancelHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn ConditionalHandoverCancel header: " << xnChoCancelHeader);

    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnChoCancelHeader);
    packet->AddHeader(xnHeader);

    localSocket->SendTo(packet, 0, InetSocketAddress(remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendEarlyStatusTransfer(NrEpcXnSapProvider::EarlyStatusTransferParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
    NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);

    // The message is routed to the target NG-RAN node, identified by targetCellId.
    auto it = m_xnInterfaceSockets.find(params.targetCellId);
    NS_ASSERT_MSG(it != m_xnInterfaceSockets.end(),
                  "Socket infos not defined for targetCellId = " << params.targetCellId);
    Ptr<Socket> localSocket = it->second->m_localCtrlPlaneSocket;
    Ipv4Address remoteIpAddr = it->second->m_remoteIpAddr;

    NS_LOG_INFO("Send Xn message: EARLY STATUS TRANSFER");

    NrEpcXnEarlyStatusTransferHeader xnEarlyStatusHeader;
    xnEarlyStatusHeader.SetOldGnbUeXnapId(params.oldGnbUeXnapId);
    xnEarlyStatusHeader.SetNewGnbUeXnapId(params.newGnbUeXnapId);
    xnEarlyStatusHeader.SetDrbsSubjectToEarlyStatusTransferList(
        params.drbsSubjectToEarlyStatusTransferList);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::EarlyStatusTransfer);
    xnHeader.SetLengthOfIes(xnEarlyStatusHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnEarlyStatusHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn EarlyStatusTransfer header: " << xnEarlyStatusHeader);

    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnEarlyStatusHeader);
    packet->AddHeader(xnHeader);

    localSocket->SendTo(packet, 0, InetSocketAddress(remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendXnSetupRequest(uint16_t localCellId, uint16_t remoteCellId)
{
    NS_LOG_FUNCTION(this << localCellId << remoteCellId);

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(remoteCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for remoteCellId = " << remoteCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[remoteCellId];
    Ptr<Socket> sourceSocket = socketInfo->m_localCtrlPlaneSocket;
    Ipv4Address targetIpAddr = socketInfo->m_remoteIpAddr;

    NS_LOG_INFO("Send Xn message: XN SETUP REQUEST");

    // Build the Xn message
    NrEpcXnSetupRequestHeader xnSetupReqHeader;
    xnSetupReqHeader.SetGlobalGnbId(localCellId);
    xnSetupReqHeader.SetPlmnId(0);
    xnSetupReqHeader.SetServedCells(BuildLocalServedCells(localCellId));

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::XnSetup);
    xnHeader.SetLengthOfIes(xnSetupReqHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnSetupReqHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn XnSetupRequest header: " << xnSetupReqHeader);

    // Build the Xn packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnSetupReqHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendXnSetupResponse(uint16_t localCellId, uint16_t remoteCellId)
{
    NS_LOG_FUNCTION(this << localCellId << remoteCellId);

    NS_ASSERT_MSG(m_xnInterfaceSockets.find(remoteCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for remoteCellId = " << remoteCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[remoteCellId];
    Ptr<Socket> sourceSocket = socketInfo->m_localCtrlPlaneSocket;
    Ipv4Address targetIpAddr = socketInfo->m_remoteIpAddr;

    NS_LOG_INFO("Send Xn message: XN SETUP RESPONSE");

    // Build the Xn message
    NrEpcXnSetupResponseHeader xnSetupRespHeader;
    xnSetupRespHeader.SetGlobalGnbId(localCellId);
    xnSetupRespHeader.SetPlmnId(0);
    xnSetupRespHeader.SetServedCells(BuildLocalServedCells(localCellId));

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::SuccessfulOutcome);
    xnHeader.SetProcedureCode(NrEpcXnHeader::XnSetup);
    xnHeader.SetLengthOfIes(xnSetupRespHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnSetupRespHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn XnSetupResponse header: " << xnSetupRespHeader);

    // Build the Xn packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnSetupRespHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendRetrieveUeContextRequest(NrEpcXnSapProvider::RetrieveUeContextRequestParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
    NS_LOG_LOGIC("cRnti = " << params.cRnti);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);

    // The request is routed to the last-serving (old) gNB, identified by sourceCellId.
    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.sourceCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for sourceCellId = " << params.sourceCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[params.sourceCellId];
    Ptr<Socket> sourceSocket = socketInfo->m_localCtrlPlaneSocket;
    Ipv4Address targetIpAddr = socketInfo->m_remoteIpAddr;

    NS_LOG_INFO("Send Xn message: RETRIEVE UE CONTEXT REQUEST");

    // Build the Xn message
    NrEpcXnRetrieveUeContextRequestHeader xnRetrieveReqHeader;
    xnRetrieveReqHeader.SetNewGnbUeXnapId(params.newGnbUeXnapId);
    xnRetrieveReqHeader.SetCRnti(params.cRnti);
    xnRetrieveReqHeader.SetSourceCellId(params.sourceCellId);
    xnRetrieveReqHeader.SetCause(params.cause);
    xnRetrieveReqHeader.SetIntegrityProtection(params.integrityProtection);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::RetrieveUeContext);
    xnHeader.SetLengthOfIes(xnRetrieveReqHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnRetrieveReqHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn RetrieveUeContextRequest header: " << xnRetrieveReqHeader);

    // Build the Xn packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnRetrieveReqHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendRetrieveUeContextResponse(NrEpcXnSapProvider::RetrieveUeContextResponseParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("oldGnbUeXnapId = " << params.oldGnbUeXnapId);
    NS_LOG_LOGIC("newGnbUeXnapId = " << params.newGnbUeXnapId);
    NS_LOG_LOGIC("sourceCellId = " << params.sourceCellId);
    NS_LOG_LOGIC("targetCellId = " << params.targetCellId);

    // The response is routed back to the requesting (new) gNB, identified by targetCellId.
    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.targetCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for targetCellId = " << params.targetCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[params.targetCellId];
    Ptr<Socket> sourceSocket = socketInfo->m_localCtrlPlaneSocket;
    Ipv4Address targetIpAddr = socketInfo->m_remoteIpAddr;

    NS_LOG_INFO("Send Xn message: RETRIEVE UE CONTEXT RESPONSE");

    // Build the Xn message
    NrEpcXnRetrieveUeContextResponseHeader xnRetrieveRespHeader;
    xnRetrieveRespHeader.SetOldGnbUeXnapId(params.oldGnbUeXnapId);
    xnRetrieveRespHeader.SetNewGnbUeXnapId(params.newGnbUeXnapId);
    xnRetrieveRespHeader.SetTargetCellId(params.sourceCellId);
    xnRetrieveRespHeader.SetAdmittedBearers(params.admittedBearers);
    xnRetrieveRespHeader.SetAmfUeNgapId(params.amfUeNgapId);
    xnRetrieveRespHeader.SetUeContextBearers(params.ueContextBearers);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::SuccessfulOutcome);
    xnHeader.SetProcedureCode(NrEpcXnHeader::RetrieveUeContext);
    xnHeader.SetLengthOfIes(xnRetrieveRespHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnRetrieveRespHeader.GetNumberOfIes());

    NS_LOG_INFO("Xn header: " << xnHeader);
    NS_LOG_INFO("Xn RetrieveUeContextResponse header: " << xnRetrieveRespHeader);

    // Build the Xn packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnRetrieveRespHeader);
    packet->AddHeader(xnHeader);
    NS_LOG_INFO("packetLen = " << packet->GetSize());

    // Send the Xn message through the socket
    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendRetrieveUeContextFailure(NrEpcXnSapProvider::RetrieveUeContextFailureParams params)
{
    NS_LOG_FUNCTION(this);
    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.targetCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for targetCellId = " << params.targetCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[params.targetCellId];

    NS_LOG_INFO("Send Xn message: RETRIEVE UE CONTEXT FAILURE");
    NrEpcXnRetrieveUeContextFailureHeader xnRetrieveFailHeader;
    xnRetrieveFailHeader.SetNewGnbUeXnapId(params.newGnbUeXnapId);
    xnRetrieveFailHeader.SetCause(params.cause);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::UnsuccessfulOutcome);
    xnHeader.SetProcedureCode(NrEpcXnHeader::RetrieveUeContext);
    xnHeader.SetLengthOfIes(xnRetrieveFailHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnRetrieveFailHeader.GetNumberOfIes());

    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnRetrieveFailHeader);
    packet->AddHeader(xnHeader);
    socketInfo->m_localCtrlPlaneSocket->SendTo(
        packet,
        0,
        InetSocketAddress(socketInfo->m_remoteIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendSnAdditionRequest(NrEpcXnSapProvider::SnAdditionRequestParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("mnGnbUeXnapId = " << params.mnGnbUeXnapId);
    NS_LOG_LOGIC("mnCellId = " << params.mnCellId);
    NS_LOG_LOGIC("snCellId = " << params.snCellId);

    // The request is routed to the candidate Secondary Node, identified by snCellId.
    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.snCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for snCellId = " << params.snCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[params.snCellId];
    Ptr<Socket> sourceSocket = socketInfo->m_localCtrlPlaneSocket;
    Ipv4Address targetIpAddr = socketInfo->m_remoteIpAddr;

    NS_LOG_INFO("Send Xn message: S-NODE ADDITION REQUEST");

    NrEpcXnSnAdditionRequestHeader xnSnAddReqHeader;
    xnSnAddReqHeader.SetMnGnbUeXnapId(params.mnGnbUeXnapId);
    xnSnAddReqHeader.SetSnCellId(params.snCellId);
    xnSnAddReqHeader.SetImsi(params.imsi);
    xnSnAddReqHeader.SetBearers(params.bearers);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::InitiatingMessage);
    xnHeader.SetProcedureCode(NrEpcXnHeader::SnAddition);
    xnHeader.SetLengthOfIes(xnSnAddReqHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnSnAddReqHeader.GetNumberOfIes());

    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnSnAddReqHeader);
    packet->AddHeader(xnHeader);

    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xncUdpPort));
}

void
NrEpcXn::DoSendSnAdditionRequestAck(NrEpcXnSapProvider::SnAdditionRequestAckParams params)
{
    NS_LOG_FUNCTION(this);

    NS_LOG_LOGIC("mnGnbUeXnapId = " << params.mnGnbUeXnapId);
    NS_LOG_LOGIC("snGnbUeXnapId = " << params.snGnbUeXnapId);
    NS_LOG_LOGIC("mnCellId = " << params.mnCellId);
    NS_LOG_LOGIC("snCellId = " << params.snCellId);

    // The acknowledge is routed back to the Master Node, identified by mnCellId.
    NS_ASSERT_MSG(m_xnInterfaceSockets.find(params.mnCellId) != m_xnInterfaceSockets.end(),
                  "Missing infos for mnCellId = " << params.mnCellId);
    Ptr<NrXnIfaceInfo> socketInfo = m_xnInterfaceSockets[params.mnCellId];
    Ptr<Socket> sourceSocket = socketInfo->m_localCtrlPlaneSocket;
    Ipv4Address targetIpAddr = socketInfo->m_remoteIpAddr;

    NS_LOG_INFO("Send Xn message: S-NODE ADDITION REQUEST ACKNOWLEDGE");

    NrEpcXnSnAdditionRequestAckHeader xnSnAddAckHeader;
    xnSnAddAckHeader.SetMnGnbUeXnapId(params.mnGnbUeXnapId);
    xnSnAddAckHeader.SetSnGnbUeXnapId(params.snGnbUeXnapId);
    xnSnAddAckHeader.SetSnRnti(params.snRnti);
    xnSnAddAckHeader.SetAdmittedBearers(params.admittedBearers);

    NrEpcXnHeader xnHeader;
    xnHeader.SetMessageType(NrEpcXnHeader::SuccessfulOutcome);
    xnHeader.SetProcedureCode(NrEpcXnHeader::SnAddition);
    xnHeader.SetLengthOfIes(xnSnAddAckHeader.GetLengthOfIes());
    xnHeader.SetNumberOfIes(xnSnAddAckHeader.GetNumberOfIes());

    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(xnSnAddAckHeader);
    packet->AddHeader(xnHeader);

    sourceSocket->SendTo(packet, 0, InetSocketAddress(targetIpAddr, m_xncUdpPort));
}

} // namespace ns3
