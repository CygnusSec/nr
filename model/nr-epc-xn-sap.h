// Copyright (c) 2012 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only
//
// Author: Manuel Requena <manuel.requena@cttc.es>

#ifndef NR_EPC_XN_SAP_H
#define NR_EPC_XN_SAP_H

#include "nr-epc-xn-ltm-header.h"
#include "nr-qos-flow.h"

#include "ns3/ipv4-address.h"
#include "ns3/nr-export.h"
#include "ns3/packet.h"

#include <bitset>
#include <vector>

namespace ns3
{

class Node;

/**
 * The Xn SAP defines the service between the Xn entity and the RRC entity.
 *
 * The Xn SAP follows the specification 3GPP TS 38.423: "NG-RAN; Xn application protocol (XnAP)"
 *
 * The service primitives corresponds to the XnAP procedures and messages and
 * the service parameters corresponds to the Information Elements
 *
 * Note: Unless stated otherwise, any section number in this file refers to 3GPP TS 38.423.
 * The structures were derived from the LTE X2 SAP (3GPP TS 36.423, X2AP); the basic mobility
 * messages keep the same numbering in both specifications (sections 9.1.1.1 to 9.1.1.6). The
 * structures that only exist in X2AP (LOAD INFORMATION and the LTE RESOURCE STATUS UPDATE
 * content) cite TS 36.423 explicitly.
 *
 * Note: "E-RAB" identifiers and items are LTE terminology retained from the X2 SAP. In XnAP
 * the corresponding resources are PDU session resources, QoS flows and DRBs (TS 38.423
 * section 9.2.1); the model identifies them by a single bearer id.
 */

/**
 * @brief Common structures for NrEpcXnSapProvider and NrEpcXnSapUser
 *
 * The structures carry the parameters of the XnAP messages of 3GPP TS 38.423 clause 9.1
 * (message contents) and the IEs of clause 9.2, in a simplified form.
 */
class NR_EXPORT NrEpcXnSap
{
  public:
    virtual ~NrEpcXnSap() = default;

    /**
     * E-RABs to be setup item as
     * it is used in the HANDOVER REQUEST message.
     * See section 9.1.1.1 for further info about the parameters
     * (in XnAP: PDU Session Resources To Be Setup List, TS 38.423 section 9.2.1.1)
     */
    struct NR_EXPORT ErabToBeSetupItem
    {
        uint16_t erabId;                   ///< E-RAB ID
        NrQosFlow erabLevelQosParameters;  ///< E-RAB level QOS parameters
        bool dlForwarding;                 ///< DL forwarding
        Ipv4Address transportLayerAddress; ///< transport layer address
        uint32_t gtpTeid;                  ///< TEID
        /// DAPS Request Information (TS 38.423 section 9.2.1.33): DAPS HO required for the DRB
        bool dapsRequest{false};

        ErabToBeSetupItem()
            : erabLevelQosParameters(NrQosFlow(NrQosFlow::GBR_CONV_VOICE))
        {
        }
    };

    /**
     * E-RABs admitted item as
     * it is used in the HANDOVER REQUEST ACKNOWLEDGE message.
     * See section 9.1.1.2 for further info about the parameters
     * (in XnAP: PDU Session Resources Admitted List, TS 38.423 section 9.2.1.2)
     */
    struct NR_EXPORT ErabAdmittedItem
    {
        uint16_t erabId{0};    ///< E-RAB ID
        uint32_t ulGtpTeid{0}; ///< uplink GTP TEID
        uint32_t dlGtpTeid{0}; ///< downlink GTP TEID
        /// DAPS Response Information (TS 38.423 section 9.2.1.34): DAPS HO accepted for the DRB
        bool dapsAccepted{false};
    };

    /**
     * E-RABs not admitted item as
     * it is used in the HANDOVER REQUEST ACKNOWLEDGE message.
     * See section 9.1.1.2 for further info about the parameters
     * (in XnAP: PDU Session Resources Not Admitted List, TS 38.423 section 9.2.1.3)
     */
    struct NR_EXPORT ErabNotAdmittedItem
    {
        uint16_t erabId; ///< E-RAB ID
        uint16_t cause;  ///< cause
    };

    /**
     * Largest Receive Status Of UL PDCP SDUs bitmap, in bits, of a DRB with a 12-bit PDCP SN
     * (DRBBStatusTransfer12bitsSN, TS 38.423 section 9.2.1.14).
     */
    static const uint32_t m_maxRxStatusBits12 = 2048;
    /**
     * Largest Receive Status Of UL PDCP SDUs bitmap, in bits, of a DRB with an 18-bit PDCP SN
     * (DRBBStatusTransfer18bitsSN, TS 38.423 section 9.2.1.14).
     */
    static const uint32_t m_maxRxStatusBits18 = 131072;

    /**
     * DRBs subject to status transfer item as it is used in the SN STATUS TRANSFER message
     * (DRBs Subject To Status Transfer List, TS 38.423 section 9.2.1.14). The UL and DL COUNT
     * values are the COUNT Value for PDCP SN Length 12 (12-bit PDCP SN, 20-bit HFN, section
     * 9.2.3.36) or the COUNT Value for PDCP SN Length 18 (18-bit PDCP SN, 14-bit HFN, section
     * 9.2.3.37), selected by pdcpSnLength. The bearer is identified by the model's bearer id
     * instead of the DRB ID.
     */
    struct NR_EXPORT ErabsSubjectToStatusTransferItem
    {
        uint16_t erabId{0};       ///< bearer ID
        uint8_t pdcpSnLength{12}; ///< PDCP SN length of the DRB in bits (12 or 18)
        /// Receive Status Of UL PDCP SDUs (optional: empty if absent; at most
        /// m_maxRxStatusBits12 or m_maxRxStatusBits18 bits depending on pdcpSnLength)
        std::vector<bool> receiveStatusOfUlPdcpSdus;
        uint32_t ulPdcpSn{0}; ///< PDCP SN part of the UL COUNT value
        uint32_t ulHfn{0};    ///< HFN part of the UL COUNT value
        uint32_t dlPdcpSn{0}; ///< PDCP SN part of the DL COUNT value
        uint32_t dlHfn{0};    ///< HFN part of the DL COUNT value
    };

    /**
     * DRBs subject to early status transfer item as it is used in the EARLY STATUS TRANSFER
     * message (FIRST DL COUNT Value of the DRBs Subject To Early Status Transfer List, TS 38.423
     * section 9.1.1.14).
     */
    struct NR_EXPORT DrbsSubjectToEarlyStatusTransferItem
    {
        uint16_t erabId{0};        ///< bearer ID
        uint8_t pdcpSnLength{12};  ///< PDCP SN length of the DRB in bits (12 or 18)
        uint32_t firstDlPdcpSn{0}; ///< PDCP SN part of the FIRST DL COUNT value
        uint32_t firstDlHfn{0};    ///< HFN part of the FIRST DL COUNT value
    };

    /**
     * Served NR cell information item as it is used in the XN SETUP REQUEST /
     * XN SETUP RESPONSE and NG-RAN NODE CONFIGURATION UPDATE messages to advertise
     * the cells served by an NG-RAN node.
     * See TS 38.423 section 9.2.2.11 (Served Cell Information NR) for further info.
     */
    struct NR_EXPORT ServedCellInfoItem
    {
        uint32_t nrCgi;     ///< NR Cell Global Identity
        uint16_t pci;       ///< physical cell identity
        uint32_t tac;       ///< tracking area code
        uint32_t nrArfcnDl; ///< DL NR-ARFCN (absolute radio frequency channel number)
    };

    /**
     * UL Interference OverloadIndication as
     * it is used in the LOAD INFORMATION message.
     * See 3GPP TS 36.423 (LTE X2AP) section 9.2.17 for further info about the values
     */
    enum UlInterferenceOverloadIndicationItem
    {
        HighInterference,
        MediumInterference,
        LowInterference
    };

    /**
     * UL High Interference Information as
     * it is used in the LOAD INFORMATION message.
     * See 3GPP TS 36.423 (LTE X2AP) section 9.1.2.1 for further info about the parameters
     */
    struct NR_EXPORT UlHighInterferenceInformationItem
    {
        uint16_t targetCellId; ///< target cell ID
        std::vector<bool>
            ulHighInterferenceIndicationList; ///< UL high interference indication list
    };

    /**
     * Relative Narrowband Tx Power (RNTP) as
     * it is used in the LOAD INFORMATION message.
     * See 3GPP TS 36.423 (LTE X2AP) section 9.2.19 for further info about the parameters
     *
     * Note: You can use INT16_MIN value for -infinite value
     *       in the rntpThreshold field
     */
    struct NR_EXPORT RelativeNarrowbandTxBand
    {
        std::vector<bool> rntpPerPrbList;             ///< RNTP per prb list
        int16_t rntpThreshold{INT16_MIN};             ///< RNTP threshold
        uint16_t antennaPorts{UINT16_MAX};            ///< antenna ports
        uint16_t pB{UINT16_MAX};                      ///< PB
        uint16_t pdcchInterferenceImpact{UINT16_MAX}; ///< PDC channel interference list
    };

    /**
     * Cell Information Item as
     * it is used in the LOAD INFORMATION message.
     * See 3GPP TS 36.423 (LTE X2AP) section 9.1.2.1 for further info about the parameters
     */
    struct NR_EXPORT CellInformationItem
    {
        uint16_t sourceCellId; ///< source cell ID
        std::vector<UlInterferenceOverloadIndicationItem>
            ulInterferenceOverloadIndicationList; ///< UL interference overload indication list
        std::vector<UlHighInterferenceInformationItem>
            ulHighInterferenceInformationList; ///< UL high interference information list
        RelativeNarrowbandTxBand relativeNarrowbandTxBand; ///< relative narrow transmit band
    };

    /**
     * Load Indicator as
     * it is used in the RESOURCE STATUS UPDATE message.
     * See 3GPP TS 36.423 (LTE X2AP) section 9.2.36 for further info about the value
     */
    enum LoadIndicator
    {
        LowLoad,
        MediumLoad,
        HighLoad,
        Overload
    };

    /**
     * Composite Available Capacity as
     * it is used in the RESOURCE STATUS UPDATE message.
     * See 3GPP TS 36.423 (LTE X2AP) section 9.2.45 for further info about the parameters
     */
    struct NR_EXPORT CompositeAvailCapacity
    {
        uint16_t cellCapacityClassValue; ///< cell capacity class value
        uint16_t capacityValue;          ///< capacity value
    };

    /**
     * Cell Measurement Result Item as
     * it is used in the RESOURCE STATUS UPDATE message.
     * See 3GPP TS 36.423 (LTE X2AP) section 9.1.2.14 for further info about the parameters
     * (the XnAP RESOURCE STATUS UPDATE of TS 38.423 section 9.1.3.21 has different IEs)
     */
    struct NR_EXPORT CellMeasurementResultItem
    {
        uint16_t sourceCellId; ///< source cell id

        LoadIndicator dlHardwareLoadIndicator; ///< DL hardware load indicator
        LoadIndicator ulHardwareLoadIndicator; ///< UL hardware load indicator

        LoadIndicator dlS1TnlLoadIndicator; ///< DL S1 TNL load indicator
        LoadIndicator ulS1TnlLoadIndicator; ///< UL S1 TNL load indicator

        uint16_t dlGbrPrbUsage;    ///< DL GBR PRB usage
        uint16_t ulGbrPrbUsage;    ///< UL GBR PRB usage
        uint16_t dlNonGbrPrbUsage; ///< DL Non GBR PRB usage
        uint16_t ulNonGbrPrbUsage; ///< UL Non GBR PRB usage
        uint16_t dlTotalPrbUsage;  ///< DL Total PRB usage
        uint16_t ulTotalPrbUsage;  ///< UL Total PRB usage

        CompositeAvailCapacity dlCompositeAvailableCapacity; ///< DL composite available capacity
        CompositeAvailCapacity ulCompositeAvailableCapacity; ///< UL composite available capacity
    };

    /**
     * Cause ID enumeration: the values of the Cause IE of TS 38.423 section 9.2.3.2 that the
     * model uses. The Cause IE is a choice of per-layer enumerations; the model flattens the
     * few values it needs into one enumeration, so the numeric values are model-local.
     */
    enum IdCause
    {
        HandoverDesirableForRadioReason,    ///< radio network layer cause
        TimeCriticalHandover,               ///< radio network layer cause
        TXnRelocOverallExpiry,              ///< radio network layer cause "TXnRELOCoverall Expiry"
        TXnRelocPrepExpiry,                 ///< radio network layer cause "TXnRELOCprep Expiry"
        AbstractSyntaxErrorReject,          ///< protocol cause "Abstract Syntax Error (Reject)"
        AbstractSyntaxErrorIgnoreAndNotify, ///< protocol cause "Abstract Syntax Error (Ignore And
                                            ///< Notify)"
        ProcedureCancelled,                 ///< radio network layer cause "Procedure cancelled"
        UnspecifiedCause,                   ///< radio network layer cause "Unspecified"
        /// radio network layer cause "Reserved Resources Timeout" (model-local name of the
        /// expiry of the validity of a prepared conditional handover at the target)
        ChoResourcesTimeout
    };

    /// CHO Trigger of the Conditional Handover Information Request IE (TS 38.423 section
    /// 9.1.1.1)
    enum ChoTrigger
    {
        ChoInitiation, ///< CHO-initiation
        ChoReplace     ///< CHO-replace
    };

    /**
     * @brief Parameters of the HANDOVER REQUEST message.
     *
     * See section 9.1.1.1 for further info about the parameters
     */
    struct NR_EXPORT HandoverRequestParams
    {
        uint16_t oldGnbUeXnapId;                ///< old gNB UE Xn AP ID
        uint16_t cause;                         ///< cause
        uint16_t sourceCellId;                  ///< source cell ID
        uint16_t targetCellId;                  ///< target cell ID
        uint32_t mmeUeS1apId;                   ///< MME UE S1 AP ID
        uint64_t ueAggregateMaxBitRateDownlink; ///< UE aggregate max bit rate downlink
        uint64_t ueAggregateMaxBitRateUplink;   ///< UE aggregate max bit rate uplink
        std::vector<ErabToBeSetupItem> bearers; ///< bearers
        Ptr<Packet> rrcContext;                 ///< RRC context
        /// Whether the Conditional Handover Information Request IE is present: the request
        /// concerns a conditional handover (section 8.2.1.2)
        bool haveChoInformationRequest{false};
        ChoTrigger choTrigger{ChoInitiation}; ///< CHO Trigger
        /// Target NG-RAN node UE XnAP ID of the prepared conditional handover to replace
        /// (present with CHO-replace, 0 otherwise)
        uint16_t choTargetGnbUeXnapId{0};
        /// Estimated Arrival Probability (1..100), 0 if absent
        uint8_t choEstimatedArrivalProbability{0};
        /// Whether the LTM Handover Information Request IE is present (TS 38.423 V19 clause
        /// 9.1.1.1): the request prepares an LTM candidate cell
        bool haveLtmInformation{false};
        /// Target NG-RAN node UE XnAP ID of an already established UE association: the C-RNTI
        /// that the UE holds for the candidate cell in the LTM candidate configuration that it
        /// stores, which the candidate cell allocates again (subsequent LTM). Zero: none.
        uint16_t ltmRequestedRnti{0};
        /// LTM Configuration ID Mapping List of the LTM Handover Information Request IE (TS
        /// 38.423 V19 clause 9.1.1.1): the Target Configuration ID of each candidate cell of
        /// the UE, which lets the candidate go on with LTM once it serves the UE
        std::vector<std::pair<uint8_t, uint16_t>> ltmConfigIdMapping;
    };

    /**
     * @brief Parameters of the HANDOVER REQUEST ACKNOWLEDGE message.
     *
     * See section 9.1.1.2 for further info about the parameters
     */
    struct NR_EXPORT HandoverRequestAckParams
    {
        uint16_t oldGnbUeXnapId;                             ///< old gNB UE Xn AP ID
        uint16_t newGnbUeXnapId;                             ///< new gNB UE Xn AP ID
        uint16_t sourceCellId;                               ///< source cell ID
        uint16_t targetCellId;                               ///< target cell ID
        std::vector<ErabAdmittedItem> admittedBearers;       ///< admitted bearers
        std::vector<ErabNotAdmittedItem> notAdmittedBearers; ///< not admitted bearers
        Ptr<Packet> rrcContext;                              ///< RRC context
        /// Whether the Conditional Handover Information Acknowledge IE is present (section
        /// 8.2.1.2)
        bool haveChoInformationAck{false};
        uint16_t choRequestedTargetCellId{0}; ///< Requested Target Cell ID
        /// Maximum Number of CHO Preparations (1..8), 0 if absent
        uint8_t choMaxPreparations{0};
        /// Whether the acknowledgement is that of an LTM candidate cell (model information, see
        /// HandoverRequestParams::haveLtmInformation)
        bool haveLtmInformation{false};
        /// Contention-free preamble reserved in the candidate cell for a RACH-based LTM cell
        /// switch, which the serving cell puts in the LTM Cell Switch Command MAC CE
        uint8_t ltmCfraPreambleId{0};
        /// Preamble reserved in the candidate cell for the early UL synchronization (PDCCH
        /// order), 0 if none
        uint8_t ltmEarlySyncPreambleId{0};
        /// LTM No Security Change ID of the LTM Handover Information Request Acknowledge IE (TS
        /// 38.423 V19 clause 9.1.1.2): the candidate cells with the same value need no key
        /// change at a cell switch between them. Zero: not assigned.
        uint8_t ltmNoSecurityChangeId{0};
    };

    /**
     * @brief Parameters of the HANDOVER PREPARATION FAILURE message.
     *
     * See section 9.1.1.3 for further info about the parameters
     */
    struct NR_EXPORT HandoverPreparationFailureParams
    {
        uint16_t oldGnbUeXnapId;         ///< old gNB UE Xn AP ID
        uint16_t sourceCellId;           ///< source cell ID
        uint16_t targetCellId;           ///< target cell ID
        uint16_t cause;                  ///< cause
        uint16_t criticalityDiagnostics; ///< criticality diagnostics
    };

    /**
     * @brief Parameters of the SN STATUS TRANSFER message.
     *
     * See section 9.1.1.4 for further info about the parameters
     */
    struct NR_EXPORT SnStatusTransferParams
    {
        uint16_t oldGnbUeXnapId; ///< old gNB UE Xn AP ID
        uint16_t newGnbUeXnapId; ///< new gNB UE Xn AP ID
        uint16_t sourceCellId;   ///< source cell ID
        uint16_t targetCellId;   ///< target cell ID
        std::vector<ErabsSubjectToStatusTransferItem>
            erabsSubjectToStatusTransferList; ///< ERABs subject to status transfer list
    };

    /**
     * @brief Parameters of the UE CONTEXT RELEASE message.
     *
     * See section 9.1.1.5 for further info about the parameters. The message carries only the
     * two UE XnAP IDs: the sender uses sourceCellId to select the Xn interface, and on receipt
     * the Xn entity sets both cell IDs from the interface the message arrived on.
     */
    struct NR_EXPORT UeContextReleaseParams
    {
        uint16_t oldGnbUeXnapId;  ///< old gNB UE Xn AP ID
        uint16_t newGnbUeXnapId;  ///< new gNB UE Xn AP ID
        uint16_t sourceCellId{0}; ///< source cell ID
        uint16_t targetCellId{0}; ///< target cell ID
    };

    /**
     * @brief Parameters of the LOAD INFORMATION message.
     *
     * See 3GPP TS 36.423 (LTE X2AP) section 9.1.2.1 for further info about the parameters.
     * XnAP (TS 38.423) has no Load Indication procedure.
     */
    struct NR_EXPORT LoadInformationParams
    {
        uint16_t targetCellId{UINT16_MAX};                    ///< target cell ID
        std::vector<CellInformationItem> cellInformationList; ///< cell information list
    };

    /**
     * @brief Parameters of the RESOURCE STATUS UPDATE message.
     *
     * See 3GPP TS 36.423 (LTE X2AP) section 9.1.2.14 for further info about the parameters.
     * The XnAP counterpart is the Resource Status Reporting procedure (TS 38.423 sections
     * 8.4.11 and 9.1.3.21).
     */
    struct NR_EXPORT ResourceStatusUpdateParams
    {
        uint16_t targetCellId;      ///< target cell ID
        uint16_t gnb1MeasurementId; ///< gNB1 measurement ID
        uint16_t gnb2MeasurementId; ///< gNB2 measurement ID
        std::vector<CellMeasurementResultItem>
            cellMeasurementResultList; ///< cell measurement result list
    };

    /**
     * @brief Parameters of the UE DATA primitive
     *
     * Forward UE data during the handover procedure from source gNB (sourceCellId)
     * to target gNB (targetCellId) using a GTP-U tunnel (gtpTeid).
     * Xn-U data transport is specified in 3GPP TS 38.424 (GTP-U over UDP/IP, 3GPP TS 29.281);
     * the data forwarding principles are in 3GPP TS 38.300 clause 9.2.3.2.2.
     */
    struct NR_EXPORT UeDataParams
    {
        uint16_t sourceCellId; ///< source cell ID
        uint16_t targetCellId; ///< target cell ID
        uint32_t gtpTeid;      ///< GTP TEID
        Ptr<Packet> ueData;    ///< UE data
        /// The data is a PDCP Data PDU that keeps the PDCP SN given by the source (the PDCP
        /// PDU number of the GTP-U extension header of TS 38.415), not a PDCP SDU
        bool pdcpPdu{false};
    };

    /**
     * @brief Parameters of the HANDOVER CANCEL message.
     *
     * See section 9.1.1.6 for further info about the parameters
     */
    struct NR_EXPORT HandoverCancelParams
    {
        uint16_t oldGnbUeXnapId; ///< old gNB UE Xn AP ID
        uint16_t newGnbUeXnapId; ///< new gNB UE Xn AP ID
        uint16_t sourceCellId;   ///< source cell ID
        uint16_t targetCellId;   ///< target cell ID
        uint16_t cause;          ///< cause
    };

    /**
     * @brief Parameters of the HANDOVER SUCCESS message.
     *
     * See section 9.1.1.12 for further info about the parameters. Sent by the target NG-RAN
     * node to the source NG-RAN node during a DAPS handover or a conditional handover (section
     * 8.2.8).
     */
    struct NR_EXPORT HandoverSuccessParams
    {
        uint16_t oldGnbUeXnapId; ///< source NG-RAN node UE XnAP ID
        uint16_t newGnbUeXnapId; ///< target NG-RAN node UE XnAP ID
        uint16_t sourceCellId;   ///< source cell ID
        uint16_t targetCellId;   ///< requested target cell ID
    };

    /**
     * @brief Parameters of the CONDITIONAL HANDOVER CANCEL message.
     *
     * See section 9.1.1.13 for further info about the parameters. Sent by the target NG-RAN
     * node to the source NG-RAN node to cancel an already prepared conditional handover
     * (section 8.2.9).
     */
    struct NR_EXPORT ConditionalHandoverCancelParams
    {
        uint16_t oldGnbUeXnapId; ///< source NG-RAN node UE XnAP ID
        uint16_t newGnbUeXnapId; ///< target NG-RAN node UE XnAP ID
        uint16_t sourceCellId;   ///< source cell ID
        uint16_t targetCellId;   ///< cell ID of the target NG-RAN node that sends the message
        uint16_t cause;          ///< cause
        /// Candidate Cells To Be Cancelled List (optional): if empty, every candidate cell of
        /// the UE-associated signalling connection is cancelled
        std::vector<uint16_t> candidateCellsToCancel;
    };

    /// Kind of an LTM INFORMATION TRANSFER message
    enum LtmInformationType
    {
        /// Candidate to serving cell: the timing advance of the UE towards the candidate cell
        LtmTaInformation = 0,
        /// Serving to candidate cell: an LTM Cell Switch Command to the candidate cell was sent
        LtmCellSwitchNotification = 1
    };

    /// An LTM candidate configuration of a UE, as the network keeps it
    struct NR_EXPORT LtmCandidateItem
    {
        uint8_t candidateId{0}; ///< Target Configuration ID (0..7)
        uint16_t cellId{0};     ///< candidate cell
        uint16_t rnti{0};       ///< C-RNTI of the UE in the candidate configuration
    };

    /**
     * @brief LTM information that two gNBs exchange about a UE, carried by the XnAP messages of
     * TS 38.423 V19 clause 8.6: the TA INFORMATION TRANSFER (clause 8.6.2, candidate to serving
     * node) for LtmTaInformation and the CELL SWITCH NOTIFICATION (clause 8.6.3, source to
     * target node) for LtmCellSwitchNotification.
     */
    struct NR_EXPORT LtmInformationParams
    {
        LtmInformationType type{LtmTaInformation}; ///< kind of message
        uint16_t oldGnbUeXnapId{0};                ///< UE XnAP ID in the serving node
        uint16_t newGnbUeXnapId{0};                ///< UE XnAP ID in the candidate node
        uint16_t sourceCellId{0};                  ///< serving cell
        uint16_t targetCellId{0};                  ///< candidate cell
        /// Timing Advance Command T_A of the UE towards the candidate cell (LtmTaInformation)
        uint16_t timingAdvanceCommand{0xFFF};
        /// The candidate configurations that the UE stores (LtmCellSwitchNotification): the
        /// LTM UE Association Information List, whose items have no configuration identity
        /// (candidateId is not conveyed)
        std::vector<LtmCandidateItem> candidates;
    };

    /**
     * @brief An LTM CONFIGURATION UPDATE message (TS 38.423 V19 clauses 8.6.1 and 9.1.5.1)
     * and the cells that route it.
     */
    struct NR_EXPORT LtmConfigurationUpdateParams
    {
        uint16_t sourceCellId{0};                    ///< cell of NG-RAN node1, the sender
        uint16_t targetCellId{0};                    ///< cell of NG-RAN node2
        NrEpcXnLtmConfigurationUpdateParams message; ///< content of the message
    };

    /**
     * @brief An LTM CONFIGURATION UPDATE ACKNOWLEDGE message (TS 38.423 V19 clause 9.1.5.2)
     * and the cells that route it.
     */
    struct NR_EXPORT LtmConfigurationUpdateAckParams
    {
        uint16_t sourceCellId{0};                       ///< cell of NG-RAN node1
        uint16_t targetCellId{0};                       ///< cell of NG-RAN node2, the sender
        NrEpcXnLtmConfigurationUpdateAckParams message; ///< content of the message
    };

    /**
     * @brief Parameters of the EARLY STATUS TRANSFER message.
     *
     * See section 9.1.1.14 for further info about the parameters. Sent by the source NG-RAN
     * node to the target NG-RAN node during a DAPS handover (section 8.2.10). Only the "first DL
     * COUNT" procedure stage is modelled.
     */
    struct NR_EXPORT EarlyStatusTransferParams
    {
        uint16_t oldGnbUeXnapId; ///< source NG-RAN node UE XnAP ID
        uint16_t newGnbUeXnapId; ///< target NG-RAN node UE XnAP ID
        uint16_t sourceCellId;   ///< source cell ID
        uint16_t targetCellId;   ///< target cell ID
        std::vector<DrbsSubjectToEarlyStatusTransferItem>
            drbsSubjectToEarlyStatusTransferList; ///< DRBs subject to early status transfer list
    };

    /**
     * @brief Parameters of the RETRIEVE UE CONTEXT REQUEST message.
     *
     * Sent by the new (target) gNB to the last-serving (old) gNB during RRC
     * re-establishment to fetch the stored UE context.
     * See TS 38.423 sections 8.2.4 and 9.1.1.8 for further info about the parameters.
     */
    struct NR_EXPORT RetrieveUeContextRequestParams
    {
        uint16_t newGnbUeXnapId; ///< new gNB UE Xn AP ID (allocated by the requesting gNB)
        uint16_t cRnti;          ///< C-RNTI the UE used at the last-serving cell
        uint16_t sourceCellId;   ///< last-serving (old) cell ID
        uint16_t targetCellId;   ///< requesting (new) cell ID
        uint16_t cause;          ///< cause
        /// Integrity protection (TS 38.423 clause 9.1.1.8): the shortMAC-I of the
        /// RRCReestablishmentRequest
        uint16_t integrityProtection{0};
    };

    /**
     * @brief Parameters of the RETRIEVE UE CONTEXT RESPONSE message.
     *
     * Returned by the last-serving (old) gNB to the new (target) gNB, carrying the
     * admitted bearers of the retrieved UE context.
     * See TS 38.423 sections 8.2.4 and 9.1.1.9 for further info about the parameters.
     */
    struct NR_EXPORT RetrieveUeContextResponseParams
    {
        uint16_t oldGnbUeXnapId;                       ///< old gNB UE Xn AP ID
        uint16_t newGnbUeXnapId;                       ///< new gNB UE Xn AP ID
        uint16_t sourceCellId;                         ///< last-serving (old) cell ID
        uint16_t targetCellId;                         ///< requesting (new) cell ID
        std::vector<ErabAdmittedItem> admittedBearers; ///< admitted bearers of the UE context
        /// AMF UE NGAP ID of the UE Context Information (TS 38.423 clause 9.1.1.9), which
        /// identifies the UE towards the core network (the IMSI in the model)
        uint64_t amfUeNgapId{0};
        /// PDU Session Resources To Be Setup List of the UE Context Information: the bearers
        /// of the UE with their QoS and their tunnels
        std::vector<ErabToBeSetupItem> ueContextBearers;
    };

    /**
     * @brief Parameters of the RETRIEVE UE CONTEXT FAILURE message (TS 38.423 clauses 8.2.4.3
     * and 9.1.1.10).
     */
    struct NR_EXPORT RetrieveUeContextFailureParams
    {
        uint16_t newGnbUeXnapId{0}; ///< New NG-RAN node UE XnAP ID reference
        uint16_t sourceCellId{0};   ///< last-serving (old) cell ID
        uint16_t targetCellId{0};   ///< requesting (new) cell ID
        uint16_t cause{0};          ///< Cause
    };

    /**
     * @brief Parameters of the S-NODE ADDITION REQUEST message (NR-DC, TS 38.423
     * clause 9.1.2.1 / TS 37.340).
     *
     * Sent by the Master Node (mnCellId) to a candidate Secondary Node (snCellId)
     * to request that it admit a UE and configure a Secondary Cell Group for the
     * listed bearers.
     */
    struct NR_EXPORT SnAdditionRequestParams
    {
        uint16_t mnGnbUeXnapId;                 ///< MN gNB UE Xn AP ID (allocated by the MN)
        uint16_t mnCellId;                      ///< requesting (MN) cell ID
        uint16_t snCellId;                      ///< candidate (SN) cell ID
        uint64_t imsi;                          ///< UE IMSI (context key at the SN)
        std::vector<ErabToBeSetupItem> bearers; ///< SCG bearers to be set up at the SN
    };

    /**
     * @brief Parameters of the S-NODE ADDITION REQUEST ACKNOWLEDGE message (NR-DC,
     * TS 38.423 clause 9.1.2.2 / TS 37.340).
     *
     * Returned by the Secondary Node to the Master Node once it has admitted the
     * UE, allocated the SCG C-RNTI and configured the SCG bearers.
     */
    struct NR_EXPORT SnAdditionRequestAckParams
    {
        uint16_t mnGnbUeXnapId;                        ///< MN gNB UE Xn AP ID (echoed back)
        uint16_t snGnbUeXnapId;                        ///< SN gNB UE Xn AP ID (allocated by the SN)
        uint16_t mnCellId;                             ///< requesting (MN) cell ID
        uint16_t snCellId;                             ///< admitting (SN) cell ID
        uint16_t snRnti;                               ///< SCG C-RNTI allocated by the SN
        std::vector<ErabAdmittedItem> admittedBearers; ///< admitted SCG bearers
    };
};

/**
 * These service primitives of this part of the Xn SAP
 * are provided by the Xn entity and issued by RRC entity
 *
 * Each primitive triggers the transmission of the corresponding XnAP message of 3GPP
 * TS 38.423: Handover Preparation (clause 8.2.1), SN Status Transfer (8.2.2), Handover Cancel
 * (8.2.3), Retrieve UE Context (8.2.4), UE Context Release (8.2.7), Handover Success (8.2.8),
 * Early Status Transfer (8.2.10) and S-NG-RAN node Addition Preparation (8.3.1). SendUeData
 * forwards user data over Xn-U (3GPP TS 38.424).
 */
class NR_EXPORT NrEpcXnSapProvider : public NrEpcXnSap
{
  public:
    //
    // Service primitives
    //

    /**
     * Send handover request function
     * @param params handover request parameters
     */
    virtual void SendHandoverRequest(HandoverRequestParams params) = 0;

    /**
     * Send handover request ack function
     * @param params the handover request ack parameters
     */
    virtual void SendHandoverRequestAck(HandoverRequestAckParams params) = 0;

    /**
     * Send handover preparation failure function
     * @param params the handover preparation failure
     */
    virtual void SendHandoverPreparationFailure(HandoverPreparationFailureParams params) = 0;

    /**
     * Send SN status transfer function
     * @param params the SN status transfer parameters
     */
    virtual void SendSnStatusTransfer(SnStatusTransferParams params) = 0;

    /**
     * Send UE context release function
     * @param params the UE context release parameters
     */
    virtual void SendUeContextRelease(UeContextReleaseParams params) = 0;

    /**
     * Send load information function
     * @param params the load information parameters
     */
    virtual void SendLoadInformation(LoadInformationParams params) = 0;

    /**
     * Send resource status update function
     * @param params the resource statue update parameters
     */
    virtual void SendResourceStatusUpdate(ResourceStatusUpdateParams params) = 0;

    /**
     * Send UE data function
     * @param params the UE data parameters
     */
    virtual void SendUeData(UeDataParams params) = 0;

    /**
     * @brief Send handover Cancel to the target gNB
     * @param params the handover cancel parameters
     */
    virtual void SendHandoverCancel(HandoverCancelParams params) = 0;

    /**
     * Send handover success function
     * @param params the handover success parameters
     */
    virtual void SendHandoverSuccess(HandoverSuccessParams params) = 0;

    /**
     * Send conditional handover cancel function (target to source NG-RAN node)
     * @param params the conditional handover cancel parameters
     */
    virtual void SendConditionalHandoverCancel(ConditionalHandoverCancelParams params) = 0;

    /**
     * Send early status transfer function
     * @param params the early status transfer parameters
     */
    virtual void SendEarlyStatusTransfer(EarlyStatusTransferParams params) = 0;

    /**
     * Send LTM information transfer function (model message, see LtmInformationParams)
     * @param params the LTM information transfer parameters
     */
    virtual void SendLtmInformation(LtmInformationParams params) = 0;

    /**
     * @brief Send a Retrieve UE Context Request to the last-serving gNB.
     * @param params the retrieve UE context request parameters
     */
    virtual void SendRetrieveUeContextRequest(RetrieveUeContextRequestParams params) = 0;

    /**
     * @brief Send a Retrieve UE Context Response to the requesting gNB.
     * @param params the retrieve UE context response parameters
     */
    virtual void SendRetrieveUeContextResponse(RetrieveUeContextResponseParams params) = 0;

    /**
     * @brief Send a Retrieve UE Context Failure to the requesting gNB.
     * @param params the retrieve UE context failure parameters
     */
    virtual void SendRetrieveUeContextFailure(RetrieveUeContextFailureParams params) = 0;

    /**
     * @brief Send an LTM CONFIGURATION UPDATE to NG-RAN node2.
     * @param params the message and its route
     */
    virtual void SendLtmConfigurationUpdate(LtmConfigurationUpdateParams params) = 0;

    /**
     * @brief Send an LTM CONFIGURATION UPDATE ACKNOWLEDGE to NG-RAN node1.
     * @param params the message and its route
     */
    virtual void SendLtmConfigurationUpdateAck(LtmConfigurationUpdateAckParams params) = 0;

    /**
     * @brief Send an S-Node Addition Request to a candidate Secondary Node (NR-DC).
     * @param params the SN addition request parameters
     */
    virtual void SendSnAdditionRequest(SnAdditionRequestParams params) = 0;

    /**
     * @brief Send an S-Node Addition Request Acknowledge to the Master Node (NR-DC).
     * @param params the SN addition request acknowledge parameters
     */
    virtual void SendSnAdditionRequestAck(SnAdditionRequestAckParams params) = 0;
};

/**
 * These service primitives of this part of the Xn SAP
 * are provided by the RRC entity and issued by the Xn entity
 *
 * Each primitive indicates the reception of the corresponding XnAP message of 3GPP TS 38.423
 * (see NrEpcXnSapProvider for the clause of each elementary procedure).
 */
class NR_EXPORT NrEpcXnSapUser : public NrEpcXnSap
{
  public:
    /*
     * Service primitives
     */

    /**
     * Receive handover request function
     * @param params the handover request parameters
     */
    virtual void RecvHandoverRequest(HandoverRequestParams params) = 0;

    /**
     * Receive handover request ack function
     * @param params the handover request ack parameters
     */
    virtual void RecvHandoverRequestAck(HandoverRequestAckParams params) = 0;

    /**
     * Receive handover preparation failure function
     * @param params the handover preparation failure parameters
     */
    virtual void RecvHandoverPreparationFailure(HandoverPreparationFailureParams params) = 0;

    /**
     * Receive SN status transfer function
     * @param params the SN status transfer parameters
     */
    virtual void RecvSnStatusTransfer(SnStatusTransferParams params) = 0;

    /**
     * Receive UE context release function
     * @param params the receive UE context release parameters
     */
    virtual void RecvUeContextRelease(UeContextReleaseParams params) = 0;

    /**
     * Receive load information function
     * @param params the load information parameters
     */
    virtual void RecvLoadInformation(LoadInformationParams params) = 0;

    /**
     * Receive resource status update function
     * @param params the resource status update parameters
     */
    virtual void RecvResourceStatusUpdate(ResourceStatusUpdateParams params) = 0;

    /**
     * Receive UE data function
     * @param params UE data parameters
     */
    virtual void RecvUeData(UeDataParams params) = 0;

    /**
     * Receive handover cancel function
     * @param params the receive handover cancel parameters
     *
     */
    virtual void RecvHandoverCancel(HandoverCancelParams params) = 0;

    /**
     * Receive handover success function
     * @param params the handover success parameters
     */
    virtual void RecvHandoverSuccess(HandoverSuccessParams params) = 0;

    /**
     * Receive conditional handover cancel function
     * @param params the conditional handover cancel parameters
     */
    virtual void RecvConditionalHandoverCancel(ConditionalHandoverCancelParams params) = 0;

    /**
     * Receive early status transfer function
     * @param params the early status transfer parameters
     */
    virtual void RecvEarlyStatusTransfer(EarlyStatusTransferParams params) = 0;

    /**
     * Receive LTM information transfer function (model message, see LtmInformationParams)
     * @param params the LTM information transfer parameters
     */
    virtual void RecvLtmInformation(LtmInformationParams params) = 0;

    /**
     * @brief Receive a Retrieve UE Context Request from a peer gNB.
     * @param params the retrieve UE context request parameters
     */
    virtual void RecvRetrieveUeContextRequest(RetrieveUeContextRequestParams params) = 0;

    /**
     * @brief Receive a Retrieve UE Context Response from a peer gNB.
     * @param params the retrieve UE context response parameters
     */
    virtual void RecvRetrieveUeContextResponse(RetrieveUeContextResponseParams params) = 0;

    /**
     * @brief Receive a Retrieve UE Context Failure from a peer gNB. The default does nothing.
     * @param params the retrieve UE context failure parameters
     */
    virtual void RecvRetrieveUeContextFailure(
        [[maybe_unused]] RetrieveUeContextFailureParams params)
    {
    }

    /**
     * @brief Receive an LTM CONFIGURATION UPDATE. The default does nothing.
     * @param params the message and its route
     */
    virtual void RecvLtmConfigurationUpdate([[maybe_unused]] LtmConfigurationUpdateParams params)
    {
    }

    /**
     * @brief Receive an LTM CONFIGURATION UPDATE ACKNOWLEDGE. The default does nothing.
     * @param params the message and its route
     */
    virtual void RecvLtmConfigurationUpdateAck(
        [[maybe_unused]] LtmConfigurationUpdateAckParams params)
    {
    }

    /**
     * @brief Receive an S-Node Addition Request from a peer gNB (NR-DC).
     * @param params the SN addition request parameters
     */
    virtual void RecvSnAdditionRequest(SnAdditionRequestParams params) = 0;

    /**
     * @brief Receive an S-Node Addition Request Acknowledge from a peer gNB (NR-DC).
     * @param params the SN addition request acknowledge parameters
     */
    virtual void RecvSnAdditionRequestAck(SnAdditionRequestAckParams params) = 0;
};

///////////////////////////////////////

/**
 * NrEpcXnSpecificEpcXnSapProvider
 *
 * Forwards the NrEpcXnSapProvider primitives (XnAP, 3GPP TS 38.423) to the owner class.
 */
template <class C>
class NrEpcXnSpecificEpcXnSapProvider : public NrEpcXnSapProvider
{
  public:
    /**
     * Constructor
     *
     * @param x2 the owner class
     */
    NrEpcXnSpecificEpcXnSapProvider(C* x2);

    // Delete default constructor to avoid misuse
    NrEpcXnSpecificEpcXnSapProvider() = delete;

    //
    // Interface implemented from NrEpcXnSapProvider
    //

    /**
     * Send handover request function
     * @param params the handover request parameters
     */
    void SendHandoverRequest(HandoverRequestParams params) override;

    /**
     * Send handover request ack function
     * @param params the handover request ack parameters
     */
    void SendHandoverRequestAck(HandoverRequestAckParams params) override;

    /**
     * Send handover preparation failure function
     * @param params the handover preparation failure parameters
     */
    void SendHandoverPreparationFailure(HandoverPreparationFailureParams params) override;

    /**
     * Send SN status transfer function
     * @param params the SN status transfer parameters
     */
    void SendSnStatusTransfer(SnStatusTransferParams params) override;

    /**
     * Send UE context release function
     * @param params the UE context release parameters
     */
    void SendUeContextRelease(UeContextReleaseParams params) override;

    /**
     * Send load information function
     * @param params the load information parameters
     */
    void SendLoadInformation(LoadInformationParams params) override;

    /**
     * Send resource status update function
     * @param params the resource status update parameters
     */
    void SendResourceStatusUpdate(ResourceStatusUpdateParams params) override;

    /**
     * Send UE data function
     * @param params the UE data parameters
     */
    void SendUeData(UeDataParams params) override;

    /**
     * @brief Send handover Cancel to the target gNB
     * @param params the handover cancel parameters
     */
    void SendHandoverCancel(HandoverCancelParams params) override;

    /**
     * Send handover success function
     * @param params the handover success parameters
     */
    void SendHandoverSuccess(HandoverSuccessParams params) override;

    /**
     * Send conditional handover cancel function
     * @param params the conditional handover cancel parameters
     */
    void SendConditionalHandoverCancel(ConditionalHandoverCancelParams params) override;

    /**
     * Send early status transfer function
     * @param params the early status transfer parameters
     */
    void SendEarlyStatusTransfer(EarlyStatusTransferParams params) override;

    /**
     * Send LTM information transfer function
     * @param params the LTM information transfer parameters
     */
    void SendLtmInformation(LtmInformationParams params) override;

    /**
     * @brief Send a Retrieve UE Context Request to the last-serving gNB.
     * @param params the retrieve UE context request parameters
     */
    void SendRetrieveUeContextRequest(RetrieveUeContextRequestParams params) override;

    /**
     * @brief Send a Retrieve UE Context Response to the requesting gNB.
     * @param params the retrieve UE context response parameters
     */
    void SendRetrieveUeContextResponse(RetrieveUeContextResponseParams params) override;
    void SendRetrieveUeContextFailure(RetrieveUeContextFailureParams params) override;
    void SendLtmConfigurationUpdate(LtmConfigurationUpdateParams params) override;
    void SendLtmConfigurationUpdateAck(LtmConfigurationUpdateAckParams params) override;

    /**
     * @brief Send an S-Node Addition Request to a candidate Secondary Node (NR-DC).
     * @param params the SN addition request parameters
     */
    void SendSnAdditionRequest(SnAdditionRequestParams params) override;

    /**
     * @brief Send an S-Node Addition Request Acknowledge to the Master Node (NR-DC).
     * @param params the SN addition request acknowledge parameters
     */
    void SendSnAdditionRequestAck(SnAdditionRequestAckParams params) override;

  private:
    C* m_xn; ///< owner class
};

template <class C>
NrEpcXnSpecificEpcXnSapProvider<C>::NrEpcXnSpecificEpcXnSapProvider(C* x2)
    : m_xn(x2)
{
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendHandoverRequest(HandoverRequestParams params)
{
    m_xn->DoSendHandoverRequest(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendHandoverRequestAck(HandoverRequestAckParams params)
{
    m_xn->DoSendHandoverRequestAck(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendHandoverPreparationFailure(
    HandoverPreparationFailureParams params)
{
    m_xn->DoSendHandoverPreparationFailure(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendSnStatusTransfer(SnStatusTransferParams params)
{
    m_xn->DoSendSnStatusTransfer(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendUeContextRelease(UeContextReleaseParams params)
{
    m_xn->DoSendUeContextRelease(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendLoadInformation(LoadInformationParams params)
{
    m_xn->DoSendLoadInformation(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendResourceStatusUpdate(ResourceStatusUpdateParams params)
{
    m_xn->DoSendResourceStatusUpdate(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendUeData(UeDataParams params)
{
    m_xn->DoSendUeData(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendHandoverCancel(HandoverCancelParams params)
{
    m_xn->DoSendHandoverCancel(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendHandoverSuccess(HandoverSuccessParams params)
{
    m_xn->DoSendHandoverSuccess(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendConditionalHandoverCancel(
    ConditionalHandoverCancelParams params)
{
    m_xn->DoSendConditionalHandoverCancel(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendEarlyStatusTransfer(EarlyStatusTransferParams params)
{
    m_xn->DoSendEarlyStatusTransfer(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendLtmInformation(LtmInformationParams params)
{
    m_xn->DoSendLtmInformation(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendRetrieveUeContextRequest(
    RetrieveUeContextRequestParams params)
{
    m_xn->DoSendRetrieveUeContextRequest(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendRetrieveUeContextResponse(
    RetrieveUeContextResponseParams params)
{
    m_xn->DoSendRetrieveUeContextResponse(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendRetrieveUeContextFailure(
    RetrieveUeContextFailureParams params)
{
    m_xn->DoSendRetrieveUeContextFailure(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendLtmConfigurationUpdate(LtmConfigurationUpdateParams params)
{
    m_xn->DoSendLtmConfigurationUpdate(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendLtmConfigurationUpdateAck(
    LtmConfigurationUpdateAckParams params)
{
    m_xn->DoSendLtmConfigurationUpdateAck(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendSnAdditionRequest(SnAdditionRequestParams params)
{
    m_xn->DoSendSnAdditionRequest(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapProvider<C>::SendSnAdditionRequestAck(SnAdditionRequestAckParams params)
{
    m_xn->DoSendSnAdditionRequestAck(params);
}

/**
 * NrEpcXnSpecificEpcXnSapUser
 *
 * Forwards the NrEpcXnSapUser primitives (XnAP, 3GPP TS 38.423) to the owner class.
 */
template <class C>
class NrEpcXnSpecificEpcXnSapUser : public NrEpcXnSapUser
{
  public:
    /**
     * Constructor
     *
     * @param rrc RRC
     */
    NrEpcXnSpecificEpcXnSapUser(C* rrc);

    // Delete default constructor to avoid misuse
    NrEpcXnSpecificEpcXnSapUser() = delete;

    //
    // Interface implemented from NrEpcXnSapUser
    //

    /**
     * Receive handover request function
     * @param params the receive handover request parameters
     */
    void RecvHandoverRequest(HandoverRequestParams params) override;

    /**
     * Receive handover request ack function
     * @param params the receive handover request ack parameters
     */
    void RecvHandoverRequestAck(HandoverRequestAckParams params) override;

    /**
     * Receive handover preparation failure function
     * @param params the receive handover preparation failure parameters
     */
    void RecvHandoverPreparationFailure(HandoverPreparationFailureParams params) override;

    /**
     * Receive SN status transfer function
     * @param params the SN status transfer parameters
     */
    void RecvSnStatusTransfer(SnStatusTransferParams params) override;

    /**
     * Receive UE context release function
     * @param params the UE context release parameters
     */
    void RecvUeContextRelease(UeContextReleaseParams params) override;

    /**
     * Receive load information function
     * @param params the load information parameters
     */
    void RecvLoadInformation(LoadInformationParams params) override;

    /**
     * Receive resource status update function
     * @param params the receive resource status update
     */
    void RecvResourceStatusUpdate(ResourceStatusUpdateParams params) override;

    /**
     * Receive UE data function
     * @param params the UE data parameters
     */
    void RecvUeData(UeDataParams params) override;

    /**
     * Receive handover cancel function
     * @param params the receive handover cancel parameters
     *
     */
    void RecvHandoverCancel(HandoverCancelParams params) override;

    /**
     * Receive handover success function
     * @param params the handover success parameters
     */
    void RecvHandoverSuccess(HandoverSuccessParams params) override;

    /**
     * Receive conditional handover cancel function
     * @param params the conditional handover cancel parameters
     */
    void RecvConditionalHandoverCancel(ConditionalHandoverCancelParams params) override;

    /**
     * Receive early status transfer function
     * @param params the early status transfer parameters
     */
    void RecvEarlyStatusTransfer(EarlyStatusTransferParams params) override;

    /**
     * Receive LTM information transfer function
     * @param params the LTM information transfer parameters
     */
    void RecvLtmInformation(LtmInformationParams params) override;

    /**
     * @brief Receive a Retrieve UE Context Request from a peer gNB.
     * @param params the retrieve UE context request parameters
     */
    void RecvRetrieveUeContextRequest(RetrieveUeContextRequestParams params) override;

    /**
     * @brief Receive a Retrieve UE Context Response from a peer gNB.
     * @param params the retrieve UE context response parameters
     */
    void RecvRetrieveUeContextResponse(RetrieveUeContextResponseParams params) override;
    void RecvRetrieveUeContextFailure(RetrieveUeContextFailureParams params) override;
    void RecvLtmConfigurationUpdate(LtmConfigurationUpdateParams params) override;
    void RecvLtmConfigurationUpdateAck(LtmConfigurationUpdateAckParams params) override;

    /**
     * @brief Receive an S-Node Addition Request from a peer gNB (NR-DC).
     * @param params the SN addition request parameters
     */
    void RecvSnAdditionRequest(SnAdditionRequestParams params) override;

    /**
     * @brief Receive an S-Node Addition Request Acknowledge from a peer gNB (NR-DC).
     * @param params the SN addition request acknowledge parameters
     */
    void RecvSnAdditionRequestAck(SnAdditionRequestAckParams params) override;

  private:
    C* m_rrc; ///< owner class
};

template <class C>
NrEpcXnSpecificEpcXnSapUser<C>::NrEpcXnSpecificEpcXnSapUser(C* rrc)
    : m_rrc(rrc)
{
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvHandoverRequest(HandoverRequestParams params)
{
    m_rrc->DoRecvHandoverRequest(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvHandoverRequestAck(HandoverRequestAckParams params)
{
    m_rrc->DoRecvHandoverRequestAck(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvHandoverPreparationFailure(
    HandoverPreparationFailureParams params)
{
    m_rrc->DoRecvHandoverPreparationFailure(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvSnStatusTransfer(SnStatusTransferParams params)
{
    m_rrc->DoRecvSnStatusTransfer(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvUeContextRelease(UeContextReleaseParams params)
{
    m_rrc->DoRecvUeContextRelease(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvLoadInformation(LoadInformationParams params)
{
    m_rrc->DoRecvLoadInformation(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvResourceStatusUpdate(ResourceStatusUpdateParams params)
{
    m_rrc->DoRecvResourceStatusUpdate(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvUeData(UeDataParams params)
{
    m_rrc->DoRecvUeData(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvHandoverCancel(HandoverCancelParams params)
{
    m_rrc->DoRecvHandoverCancel(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvHandoverSuccess(HandoverSuccessParams params)
{
    m_rrc->DoRecvHandoverSuccess(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvConditionalHandoverCancel(
    ConditionalHandoverCancelParams params)
{
    m_rrc->DoRecvConditionalHandoverCancel(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvEarlyStatusTransfer(EarlyStatusTransferParams params)
{
    m_rrc->DoRecvEarlyStatusTransfer(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvLtmInformation(LtmInformationParams params)
{
    m_rrc->DoRecvLtmInformation(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvRetrieveUeContextRequest(RetrieveUeContextRequestParams params)
{
    m_rrc->DoRecvRetrieveUeContextRequest(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvRetrieveUeContextResponse(
    RetrieveUeContextResponseParams params)
{
    m_rrc->DoRecvRetrieveUeContextResponse(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvRetrieveUeContextFailure(RetrieveUeContextFailureParams params)
{
    m_rrc->DoRecvRetrieveUeContextFailure(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvLtmConfigurationUpdate(LtmConfigurationUpdateParams params)
{
    m_rrc->DoRecvLtmConfigurationUpdate(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvLtmConfigurationUpdateAck(
    LtmConfigurationUpdateAckParams params)
{
    m_rrc->DoRecvLtmConfigurationUpdateAck(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvSnAdditionRequest(SnAdditionRequestParams params)
{
    m_rrc->DoRecvSnAdditionRequest(params);
}

template <class C>
void
NrEpcXnSpecificEpcXnSapUser<C>::RecvSnAdditionRequestAck(SnAdditionRequestAckParams params)
{
    m_rrc->DoRecvSnAdditionRequestAck(params);
}

} // namespace ns3

#endif // NR_EPC_XN_SAP_H
