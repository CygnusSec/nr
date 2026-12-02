// Copyright (c) 2012 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only
//
// Author: Manuel Requena <manuel.requena@cttc.es>

#ifndef NR_EPC_XN_H
#define NR_EPC_XN_H

#include "nr-epc-xn-sap.h"

#include "ns3/callback.h"
#include "ns3/nr-export.h"
#include "ns3/object.h"
#include "ns3/ptr.h"
#include "ns3/socket.h"
#include "ns3/traced-callback.h"

#include <map>

namespace ns3
{

/**
 * NrXnIfaceInfo
 *
 * Transport endpoints of one Xn interface instance: the Xn-C socket (signalling transport,
 * 3GPP TS 38.422, modelled over UDP instead of SCTP) and the Xn-U socket (data transport,
 * 3GPP TS 38.424, GTP-U over UDP).
 */
class NR_EXPORT NrXnIfaceInfo : public SimpleRefCount<NrXnIfaceInfo>
{
  public:
    /**
     * Constructor
     *
     * @param remoteIpAddr remote IP address
     * @param localCtrlPlaneSocket control plane socket
     * @param localUserPlaneSocket user plane socket
     */
    NrXnIfaceInfo(Ipv4Address remoteIpAddr,
                  Ptr<Socket> localCtrlPlaneSocket,
                  Ptr<Socket> localUserPlaneSocket);
    virtual ~NrXnIfaceInfo();

    /**
     * Assignment operator
     * @param value value to assign
     * @returns NrXnIfaceInfo&
     */
    NrXnIfaceInfo& operator=(const NrXnIfaceInfo& value);

  public:
    Ipv4Address m_remoteIpAddr;         ///< remote IP address
    Ptr<Socket> m_localCtrlPlaneSocket; ///< local control plane socket
    Ptr<Socket> m_localUserPlaneSocket; ///< local user plane socket
};

/**
 * NrXnCellInfo
 *
 * Local and remote cell IDs of one Xn interface instance (3GPP TS 38.420). The model keys an
 * Xn interface by a pair of cell IDs instead of by Global NG-RAN Node IDs.
 */
class NR_EXPORT NrXnCellInfo : public SimpleRefCount<NrXnCellInfo>
{
  public:
    /**
     * Constructor
     *
     * @param localCellId local cell ID
     * @param remoteCellId remote cell ID
     */
    NrXnCellInfo(uint16_t localCellId, uint16_t remoteCellId);
    virtual ~NrXnCellInfo();

    /**
     * Assignment operator
     * @param value value to assign
     * @returns NrXnCellInfo&
     */
    NrXnCellInfo& operator=(const NrXnCellInfo& value);

  public:
    uint16_t m_localCellId;  ///< local cell ID
    uint16_t m_remoteCellId; ///< remote cell ID
};

/**
 * @ingroup nr
 *
 * This entity is installed inside an gNB and provides the functionality for the Xn interface
 *
 * Reference documents: 3GPP TS 38.420 (Xn general aspects and principles), TS 38.423 (XnAP),
 * TS 38.422 (Xn signalling transport) and TS 38.424 (Xn data transport). Stage 2 descriptions
 * are in TS 38.300 clause 9.2.3 (mobility in RRC_CONNECTED) and, for NR-DC, in TS 37.340
 * clause 10.
 *
 * Implemented XnAP elementary procedures (TS 38.423 clause 8): Handover Preparation (8.2.1),
 * SN Status Transfer (8.2.2), Handover Cancel (8.2.3), Retrieve UE Context (8.2.4, successful
 * outcome only), UE Context Release (8.2.7), Handover Success (8.2.8), Early Status Transfer
 * (8.2.10, first DL COUNT stage only), S-NG-RAN node Addition Preparation (8.3.1, successful
 * outcome only) and Xn Setup (8.4.1, successful outcome only). NG-RAN node Configuration Update
 * (8.4.2) and Reset (8.4.4) are decoded and logged only. Error Indication (8.4.5) is generated
 * on receipt of a message with a not comprehended procedure code, as TS 38.423 clause 10 (by
 * reference to TS 38.413 clause 10.3.4.1) requires, and is decoded, traced and logged on
 * receipt. LOAD INFORMATION and RESOURCE STATUS UPDATE keep the LTE X2AP content of 3GPP TS
 * 36.423.
 *
 * @note Abstractions with respect to the specifications: Xn-C runs over UDP (port 4444)
 * instead of SCTP (TS 38.422); the messages use an ad hoc fixed-layout encoding instead of
 * ASN.1 aligned PER (TS 38.423 clauses 9.3 and 9.4), with the procedure codes and procedure
 * criticalities of TS 38.423 clauses 9.3.7 and 9.3.3; the handover timers of TS 38.423 clause
 * 9.5 (TXnRELOCprep, TXnRELOCoverall) are run by NrGnbRrc, not by this entity, and TXnDCprep and
 * TXnDCoverall are not implemented; Xn-U forwarding uses a plain GTP-U header (3GPP TS 29.281)
 * without the NR user plane protocol frames of 3GPP TS 38.425.
 *
 * @see NrEpcXnHeader
 * @see NrEpcXnSapProvider
 * @see NrEpcXnSapUser
 */
class NR_EXPORT NrEpcXn : public Object
{
    /// allow NrEpcXnSpecificEpcXnSapProvider<NrEpcXn> class friend access
    friend class NrEpcXnSpecificEpcXnSapProvider<NrEpcXn>;

  public:
    /**
     * Constructor
     */
    NrEpcXn();

    /**
     * Destructor
     */
    ~NrEpcXn() override;

    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    void DoDispose() override;

    /**
     * @param s the Xn SAP User to be used by this EPC Xn entity
     */
    void SetEpcXnSapUser(NrEpcXnSapUser* s);

    /**
     * @return the Xn SAP Provider interface offered by this EPC Xn entity
     */
    NrEpcXnSapProvider* GetEpcXnSapProvider();

    /**
     * Add an Xn interface to this EPC Xn entity
     * @param gnb1CellId the cell ID of the current gNB
     * @param gnb1XnAddress the address of the current gNB
     * @param gnb2CellId the cell ID of the neighbouring gNB
     * @param gnb2XnAddress the address of the neighbouring gNB
     */
    void AddXnInterface(uint16_t gnb1CellId,
                        Ipv4Address gnb1XnAddress,
                        uint16_t gnb2CellId,
                        Ipv4Address gnb2XnAddress);

    /**
     * Method to be assigned to the recv callback of the Xn-C (Xn Control Plane) socket.
     * It is called when the gNB receives a packet from the peer gNB of the Xn-C interface
     *
     * @param socket socket of the Xn-C interface
     */
    void RecvFromXncSocket(Ptr<Socket> socket);

    /**
     * Method to be assigned to the recv callback of the Xn-U (Xn User Plane) socket.
     * It is called when the gNB receives a packet from the peer gNB of the Xn-U interface
     *
     * @param socket socket of the Xn-U interface
     */
    void RecvFromXnuSocket(Ptr<Socket> socket);

    /**
     * @brief Get the served-cell information advertised by a peer NG-RAN node.
     *
     * The list is populated when the Xn Setup elementary procedure (gated by the
     * EnableXnSetup attribute) completes with that peer, either on receipt of its
     * XN SETUP REQUEST or of its XN SETUP RESPONSE.
     *
     * @param remoteCellId the cell ID identifying the peer Xn interface
     * @return the peer's served-cell list (empty if the Xn Setup did not run)
     */
    std::vector<NrEpcXnSap::ServedCellInfoItem> GetPeerServedCells(uint16_t remoteCellId) const;

    /**
     * TracedCallback signature for the ERROR INDICATION trace sources.
     *
     * @param localCellId the cell ID of this NG-RAN node
     * @param remoteCellId the cell ID identifying the peer of the Xn interface
     * @param cause the Cause of the indication (a NrEpcXnSap::IdCause value)
     * @param procedureCode the procedure code reported in the Criticality Diagnostics
     */
    typedef void (*ErrorIndicationTracedCallback)(uint16_t localCellId,
                                                  uint16_t remoteCellId,
                                                  uint16_t cause,
                                                  uint8_t procedureCode);

  protected:
    // Interface provided by NrEpcXnSapProvider
    /**
     * Send handover request function
     * @param params the send handover request parameters
     */
    virtual void DoSendHandoverRequest(NrEpcXnSapProvider::HandoverRequestParams params);
    /**
     * Send handover request ack function
     * @param params the send handover request ack parameters
     */
    virtual void DoSendHandoverRequestAck(NrEpcXnSapProvider::HandoverRequestAckParams params);
    /**
     * Send handover preparation failure function
     * @param params the handover preparation failure parameters
     */
    virtual void DoSendHandoverPreparationFailure(
        NrEpcXnSapProvider::HandoverPreparationFailureParams params);
    /**
     * Send SN status transfer function
     * @param params the SN status transfer parameters
     */
    virtual void DoSendSnStatusTransfer(NrEpcXnSapProvider::SnStatusTransferParams params);
    /**
     * Send UE context release function
     * @param params the UE context release parameters
     */
    virtual void DoSendUeContextRelease(NrEpcXnSapProvider::UeContextReleaseParams params);
    /**
     * Send load information function
     * @param params the send load information parameters
     */
    virtual void DoSendLoadInformation(NrEpcXnSapProvider::LoadInformationParams params);
    /**
     * Send resource status update function
     * @param params the send resource status update parameters
     */
    virtual void DoSendResourceStatusUpdate(NrEpcXnSapProvider::ResourceStatusUpdateParams params);
    /**
     * Send UE data function
     *
     * @param params NrEpcXnSapProvider::UeDataParams
     */
    virtual void DoSendUeData(NrEpcXnSapProvider::UeDataParams params);
    /**
     * @brief Send Handover Cancel function
     * @param params the handover cancel parameters
     *
     */
    virtual void DoSendHandoverCancel(NrEpcXnSapProvider::HandoverCancelParams params);
    /**
     * @brief Send Handover Success function (TS 38.423 clause 8.2.8)
     * @param params the handover success parameters
     */
    virtual void DoSendHandoverSuccess(NrEpcXnSapProvider::HandoverSuccessParams params);
    /**
     * @brief Send Conditional Handover Cancel function (TS 38.423 clause 8.2.9)
     * @param params the conditional handover cancel parameters
     */
    virtual void DoSendConditionalHandoverCancel(
        NrEpcXnSapProvider::ConditionalHandoverCancelParams params);
    /**
     * @brief Send Early Status Transfer function (TS 38.423 clause 8.2.10)
     * @param params the early status transfer parameters
     */
    virtual void DoSendEarlyStatusTransfer(NrEpcXnSapProvider::EarlyStatusTransferParams params);
    /**
     * @brief Send LTM Information Transfer function (model message, not of TS 38.423)
     * @param params the LTM information transfer parameters
     */
    virtual void DoSendLtmInformation(NrEpcXnSapProvider::LtmInformationParams params);

    /**
     * @brief Send Retrieve UE Context Request function (TS 38.423 clause 8.2.4)
     * @param params the retrieve UE context request parameters
     */
    virtual void DoSendRetrieveUeContextRequest(
        NrEpcXnSapProvider::RetrieveUeContextRequestParams params);
    /**
     * @brief Send Retrieve UE Context Response function (TS 38.423 clause 8.2.4)
     * @param params the retrieve UE context response parameters
     */
    virtual void DoSendRetrieveUeContextResponse(
        NrEpcXnSapProvider::RetrieveUeContextResponseParams params);
    /**
     * @brief Send Retrieve UE Context Failure function (TS 38.423 clause 8.2.4.3)
     * @param params the retrieve UE context failure parameters
     */
    virtual void DoSendRetrieveUeContextFailure(
        NrEpcXnSapProvider::RetrieveUeContextFailureParams params);
    /**
     * @brief Send LTM Configuration Update function (TS 38.423 V19 clause 8.6.1)
     * @param params the message and its route
     */
    virtual void DoSendLtmConfigurationUpdate(
        NrEpcXnSapProvider::LtmConfigurationUpdateParams params);
    /**
     * @brief Send LTM Configuration Update Acknowledge function (TS 38.423 V19 clause 8.6.1)
     * @param params the message and its route
     */
    virtual void DoSendLtmConfigurationUpdateAck(
        NrEpcXnSapProvider::LtmConfigurationUpdateAckParams params);

    /**
     * @brief Send an S-Node Addition Request to the SN (NR-DC, TS 38.423 clause 8.3.1).
     * @param params the SN addition request parameters
     */
    virtual void DoSendSnAdditionRequest(NrEpcXnSapProvider::SnAdditionRequestParams params);
    /**
     * @brief Send an S-Node Addition Request Acknowledge to the MN (NR-DC, TS 38.423 8.3.1).
     * @param params the SN addition request acknowledge parameters
     */
    virtual void DoSendSnAdditionRequestAck(NrEpcXnSapProvider::SnAdditionRequestAckParams params);

    /**
     * @brief Send an XN SETUP REQUEST to a peer NG-RAN node (Xn Setup elementary procedure).
     *
     * See 3GPP TS 38.423 clauses 8.4.1 and 9.1.3.1.
     * Node-association (non UE-associated) procedure. Advertises the local served cells to
     * the peer identified by @p remoteCellId. Only invoked when the EnableXnSetup attribute
     * is set.
     *
     * @param localCellId the cell ID of the local NG-RAN node
     * @param remoteCellId the cell ID identifying the peer Xn interface
     */
    void DoSendXnSetupRequest(uint16_t localCellId, uint16_t remoteCellId);
    /**
     * @brief Send an XN SETUP RESPONSE to a peer NG-RAN node (Xn Setup elementary procedure).
     *
     * @param localCellId the cell ID of the local NG-RAN node
     * @param remoteCellId the cell ID identifying the peer Xn interface
     */
    void DoSendXnSetupResponse(uint16_t localCellId, uint16_t remoteCellId);

    /**
     * @brief Build the local served-cell advertisement for the Xn Setup procedure.
     *
     * @param localCellId the cell ID of the local NG-RAN node
     * @return a one-entry served-cell list derived from the local cell ID
     */
    std::vector<NrEpcXnSap::ServedCellInfoItem> BuildLocalServedCells(uint16_t localCellId) const;

    NrEpcXnSapUser* m_xnSapUser;         ///< Xn SAP user
    NrEpcXnSapProvider* m_xnSapProvider; ///< Xn SAP provider

  private:
    /**
     * @brief Handle a received message whose procedure code is not comprehended.
     *
     * TS 38.423 clause 10 applies TS 38.413 clause 10: per its clause 10.3.4.1, a procedure
     * whose Procedure Code is marked "reject" is rejected with the Error Indication procedure,
     * one marked "ignore and notify sender" is ignored and reported with the Error Indication
     * procedure, and one marked "ignore" is silently ignored.
     *
     * @param localCellId the cell ID of this NG-RAN node
     * @param remoteCellId the cell ID identifying the peer Xn interface
     * @param messageType the type of the received message (a NrEpcXnHeader::TypeOfMessage_t)
     * @param procedureCode the not comprehended procedure code
     * @param criticality the criticality received with the procedure code
     */
    void HandleUnknownProcedureCode(uint16_t localCellId,
                                    uint16_t remoteCellId,
                                    uint8_t messageType,
                                    uint8_t procedureCode,
                                    uint8_t criticality);

    /**
     * @brief Send an ERROR INDICATION to a peer NG-RAN node (TS 38.423 clauses 8.4.5, 9.1.3.12).
     *
     * @param localCellId the cell ID of this NG-RAN node
     * @param remoteCellId the cell ID identifying the peer Xn interface
     * @param cause the Cause (a NrEpcXnSap::IdCause value)
     * @param criticalityDiagnostics the packed Criticality Diagnostics (see
     * NrEpcXnErrorIndicationHeader)
     */
    void DoSendErrorIndication(uint16_t localCellId,
                               uint16_t remoteCellId,
                               uint16_t cause,
                               uint16_t criticalityDiagnostics);

    /// Fired when an ERROR INDICATION is sent: local cell, remote cell, cause, procedure code
    TracedCallback<uint16_t, uint16_t, uint16_t, uint8_t> m_txErrorIndicationTrace;
    /// Fired when an ERROR INDICATION is received: local cell, remote cell, cause, procedure code
    TracedCallback<uint16_t, uint16_t, uint16_t, uint8_t> m_rxErrorIndicationTrace;

    /**
     * Map the targetCellId to the corresponding (sourceSocket, remoteIpAddr) to be used
     * to send the Xn message
     */
    std::map<uint16_t, Ptr<NrXnIfaceInfo>> m_xnInterfaceSockets;

    /**
     * Map the localSocket (the one receiving the Xn message)
     * to the corresponding (sourceCellId, targetCellId) associated with the Xn interface
     */
    std::map<Ptr<Socket>, Ptr<NrXnCellInfo>> m_xnInterfaceCellIds;

    /**
     * UDP ports to be used for the Xn-C interface
     */
    uint16_t m_xncUdpPort;
    /**
     * UDP ports to be used for the Xn-U interface
     */
    uint16_t m_xnuUdpPort;

    /**
     * The `EnableXnSetup` attribute. When true, an XN SETUP REQUEST/RESPONSE exchange is
     * run over the Xn-C interface each time an Xn interface is added between two gNBs, so
     * that each node learns the served cells advertised by its peer. Default false, leaving
     * the direct handover wiring unchanged.
     */
    bool m_enableXnSetup;

    /**
     * Map the peer cell ID to the served-cell information advertised by that peer through
     * the Xn Setup elementary procedure.
     */
    std::map<uint16_t, std::vector<NrEpcXnSap::ServedCellInfoItem>> m_peerServedCells;
};

} // namespace ns3

#endif // NR_EPC_XN_H
