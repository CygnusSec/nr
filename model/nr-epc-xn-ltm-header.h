// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#ifndef NR_EPC_XN_LTM_HEADER_H
#define NR_EPC_XN_LTM_HEADER_H

#include "ns3/header.h"
#include "ns3/nr-export.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

/**
 * @file
 * @ingroup nr
 *
 * XnAP messages of the Rel-19 inter-gNB L1/L2 Triggered Mobility (LTM) procedures of 3GPP
 * TS 38.423 V19.4.0 clause 8.6, with the message contents of clause 9.1.5:
 *
 * - LTM Configuration Update (clause 8.6.1): LTM CONFIGURATION UPDATE, LTM CONFIGURATION
 *   UPDATE ACKNOWLEDGE and LTM CONFIGURATION UPDATE FAILURE (clauses 9.1.5.1 to 9.1.5.3);
 * - TA Information Transfer (clause 8.6.2): TA INFORMATION TRANSFER (clause 9.1.5.4);
 * - Cell Switch Notification (clause 8.6.3): CELL SWITCH NOTIFICATION (clause 9.1.5.5);
 * - LTM Cancel (clause 8.6.4): LTM CANCEL (clause 9.1.5.6).
 *
 * The CSI-RS Coordination procedure (clause 8.6.5, CSI-RS COORDINATION REQUEST and CSI-RS
 * COORDINATION RESPONSE, clauses 9.1.5.7 and 9.1.5.8) is not implemented, because the model has
 * no semi-persistent CSI-RS activation. Only its procedure code is defined
 * (NrEpcXnLtm::CSI_RS_COORDINATION).
 *
 * @note As for the other Xn messages of the model (see NrEpcXnHeader), the encoding is an ad hoc
 * format and not the ASN.1 aligned PER transfer syntax of TS 38.423 clause 9.4, so the message
 * sizes are only indicative. Every message is encoded as the number of IEs (1 octet) followed by
 * the IEs, each one as: ProtocolIE-ID (2 octets, the value of TS 38.423 clause 9.3.7),
 * criticality (1 octet, 0 for reject and 1 << 6 for ignore), length of the value (2 octets) and
 * the value. Lists are a 2-octet number of items followed by the items. An absent optional IE is
 * not encoded, and the decoder skips an IE whose ProtocolIE-ID it does not know. A list IE whose
 * ASN.1 lower bound is one item is absent when the list is empty.
 *
 * @note The NR CGI is reduced to the 16-bit cell ID of the model, the Global gNB ID to a 32-bit
 * gNB ID (the PLMN identity is not modelled), and the Cause to the 16-bit cause value used by
 * the other Xn messages of the model. The OCTET STRING IEs that transport RRC information
 * elements are either reduced to one octet (TCI state IDs, Tag ID Pointer) or not modelled.
 */

namespace ns3
{

/**
 * @ingroup nr
 *
 * Constants of the Rel-19 LTM elementary procedures of XnAP (3GPP TS 38.423 V19.4.0), which
 * are not part of NrEpcXnHeader::ProcedureCode_t.
 */
namespace NrEpcXnLtm
{

/// id-lTMConfigurationUpdate (TS 38.423 clause 9.3.7)
inline constexpr uint8_t LTM_CONFIGURATION_UPDATE = 55;
/// id-cSIRSCoordination (TS 38.423 clause 9.3.7); the procedure is not implemented
inline constexpr uint8_t CSI_RS_COORDINATION = 56;
/// id-cellSwitchNotification (TS 38.423 clause 9.3.7)
inline constexpr uint8_t CELL_SWITCH_NOTIFICATION = 57;
/// id-tAInformationTransfer (TS 38.423 clause 9.3.7)
inline constexpr uint8_t TA_INFORMATION_TRANSFER = 58;
/// id-lTMCancel (TS 38.423 clause 9.3.7)
inline constexpr uint8_t LTM_CANCEL = 59;

/// maxnoofLTMCells (TS 38.423 clause 9.3.7)
inline constexpr uint32_t MAX_NO_OF_LTM_CELLS = 8;
/// maxnoofTAList (TS 38.423 clause 9.3.7)
inline constexpr uint32_t MAX_NO_OF_TA_LIST = 8;
/// maxnoofEarlyRACHResourcesID (TS 38.423 clause 9.3.7)
inline constexpr uint32_t MAX_NO_OF_EARLY_RACH_RESOURCES_ID = 8;

/**
 * ProtocolIE-ID constants (TS 38.423 clause 9.3.7) of the IEs encoded by the LTM messages.
 * The last four are protocol extension IEs of list items, which the model encodes inside the
 * item and not as separate IEs.
 */
enum ProtocolIeId : uint16_t
{
    ID_CAUSE = 7,                                 ///< id-Cause
    ID_SOURCE_NG_RAN_NODE_UE_XNAP_ID = 73,        ///< id-sourceNG-RANnodeUEXnAPID
    ID_TARGET_CELL_GLOBAL_ID = 78,                ///< id-targetCellGlobalID
    ID_TARGET_NG_RAN_NODE_UE_XNAP_ID = 79,        ///< id-targetNG-RANnodeUEXnAPID
    ID_LTM_CELL_SWITCH_INFORMATION = 497,         ///< id-LTMCellSwitchInformation
    ID_LTM_UE_ASSOCIATION_INFORMATION_LIST = 498, ///< id-LTMUEAssociationInformation-List
    ID_CELL_SWITCH_TA_INFORMATION_LIST = 499,     ///< id-CellSwitchTAInformation-List
    ID_TA_INFORMATION_LIST = 500,                 ///< id-TAInformation-List
    ID_LTM_UPDATES_TO_CELL_LIST = 502,            ///< id-LTMUpdatesToCandidateCellInformation-List
    ID_LTM_UE_SECURITY_INFORMATION = 503,         ///< id-LTMUESecurityInformation
    ID_NG_RAN_NODE1_ID = 504,                     ///< id-NGRAN-Node1-ID
    ID_NG_RAN_NODE2_ID = 505,                     ///< id-NGRAN-Node2-ID
    ID_LTM_UPDATES_FROM_CELL_LIST = 506,      ///< id-LTMUpdatesFromCandidateCellInformation-List
    ID_LTM_CELLS_TO_BE_CANCELLED_LIST = 507,  ///< id-LTMCandidateCellsToBeCancelled-List
    ID_SERVING_GNB_ID = 551,                  ///< id-ServingGNB-ID (extension)
    ID_EARLY_SYNC_RESOURCES_TO_ADD = 555,     ///< id-earlySyncResourcestoAdd (extension)
    ID_EARLY_SYNC_RESOURCES_TO_RELEASE = 556, ///< id-earlySyncResourcestoRelease (extension)
    ID_EARLY_SYNC_INFORMATION = 557,          ///< id-earlySyncInformation (extension)
};

/**
 * Criticality that TS 38.423 clause 9.3.3 (Elementary Procedure Definitions) assigns to an
 * elementary procedure. It extends NrEpcXnHeader::GetProcedureCriticality with the LTM
 * procedures.
 *
 * @param procedureCode the procedure code
 * @return the criticality of the procedure (a NrEpcXnHeader::Criticality_t value); for a code
 * that is not one of the LTM procedures, the value of NrEpcXnHeader::GetProcedureCriticality
 */
NR_EXPORT uint8_t GetProcedureCriticality(uint8_t procedureCode);

/**
 * Whether an LTM elementary procedure is a class 1 procedure (with a response message,
 * TS 38.423 Table 8.1-1) or a class 2 procedure (without response, Table 8.1-2).
 *
 * @param procedureCode the procedure code
 * @return true for LTM Configuration Update and CSI-RS Coordination; false for Cell Switch
 * Notification, TA Information Transfer, LTM Cancel and any code that is not an LTM procedure
 */
NR_EXPORT bool IsClass1(uint8_t procedureCode);

} // namespace NrEpcXnLtm

/**
 * @ingroup nr
 *
 * Identity of an entity that requests early RACH resources: the Global gNB ID and Early RACH
 * Resources Requester ID pair of the Early RACH Resources Providers List (TS 38.423 clause
 * 9.2.3.217) and of the Early Sync Resources to Release IE (clause 9.2.3.250).
 */
struct NrEpcXnLtmEarlyRachResourcesId
{
    uint32_t gnbId{0};       ///< gNB ID of the Global gNB ID (BIT STRING of 22 to 32 bits)
    uint64_t requesterId{0}; ///< Early RACH Resources Requester ID (0..68719476735)

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmEarlyRachResourcesId& o) const = default;
};

/**
 * @ingroup nr
 *
 * Item of the Early RACH Resources List of the Early UL Sync Config (TS 38.423 clause
 * 9.2.3.218): the preambles reserved in a candidate cell for a requesting entity.
 */
struct NrEpcXnLtmEarlyRachResourcesItem
{
    uint32_t gnbId{0};                      ///< gNB ID of the Global gNB ID
    uint64_t requesterId{0};                ///< Early RACH Resources Requester ID
    std::vector<uint8_t> preambleIndexList; ///< Preamble Index List (each 0..63); may be empty

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmEarlyRachResourcesItem& o) const = default;
};

/**
 * @ingroup nr
 *
 * Early Sync Information IE (TS 38.423 clause 9.2.3.218), reduced to the Early RACH Resources
 * List of the Early UL Sync Config.
 *
 * Not modelled: the RACH Configuration OCTET STRING and the Early UL Sync Config SUL.
 */
struct NrEpcXnLtmEarlySyncInformation
{
    /// Early RACH Resources List
    std::vector<NrEpcXnLtmEarlyRachResourcesItem> earlyRachResourcesList;

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmEarlySyncInformation& o) const = default;
};

/**
 * @ingroup nr
 *
 * AS Security Information IE (TS 38.423 clause 9.2.3.50).
 */
struct NrEpcXnLtmAsSecurityInformation
{
    std::array<uint8_t, 32> keyNgRanStar{}; ///< Key NG-RAN Star (BIT STRING of 256 bits)
    uint8_t ncc{0};                         ///< Next Hop Chaining Count (0..7)

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmAsSecurityInformation& o) const = default;
};

/**
 * @ingroup nr
 *
 * GTP tunnel of the UP Transport Layer Information IE: a transport layer address, reduced to
 * an IPv4 address, and a GTP TEID.
 */
struct NrEpcXnLtmForwardingTunnel
{
    uint32_t transportLayerAddress{0}; ///< Transport Layer Address (IPv4 address)
    uint32_t gtpTeid{0};               ///< GTP TEID

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmForwardingTunnel& o) const = default;
};

/**
 * @ingroup nr
 *
 * Item of the Data Forwarding Info for LTM List (TS 38.423 clause 9.1.5.1): the PDU Session ID
 * and the Data Forwarding Info from target NG-RAN node IE (clause 9.2.1.16), reduced to the QoS
 * flows accepted for data forwarding and the PDU session level DL data forwarding tunnel.
 *
 * Not modelled: the PDU Session level UL Data Forwarding UP TNL Information and the Data
 * Forwarding Response DRB List.
 */
struct NrEpcXnLtmDataForwardingInfoItem
{
    uint8_t pduSessionId{0};               ///< PDU Session ID (0..255)
    std::vector<uint8_t> qosFlowsAccepted; ///< QoS Flow Identifiers accepted for data forwarding
    /// PDU session level DL data forwarding tunnel (optional)
    std::optional<NrEpcXnLtmForwardingTunnel> dlForwardingTunnel;

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmDataForwardingInfoItem& o) const = default;
};

/**
 * @ingroup nr
 *
 * Item of the LTM Updates to Candidate Cell Information List IE of the LTM CONFIGURATION UPDATE
 * message (TS 38.423 clause 9.1.5.1).
 *
 * Not modelled: the LTM CFRA Resource Information, the UE Based TA Measurement Configuration
 * and the TCI States Configurations List (OCTET STRINGs that transport RRC information).
 */
struct NrEpcXnLtmCandidateCellUpdateItem
{
    uint16_t candidateCellId{0}; ///< Candidate Cell ID (NR CGI)
    std::optional<NrEpcXnLtmEarlySyncInformation> earlySyncInformation; ///< Early Sync Information
    /// AS Security Information
    std::optional<NrEpcXnLtmAsSecurityInformation> asSecurityInformation;
    std::optional<uint8_t> ltmNoSecurityChangeId; ///< LTM No Security Change ID (1..9)
    /// Data Forwarding Info for LTM List; absent if empty
    std::vector<NrEpcXnLtmDataForwardingInfoItem> dataForwardingInfoForLtmList;
    std::optional<uint32_t> lastTargetNgRanNodeUeXnapId; ///< Last Target NG-RAN node UE XnAP ID
    /**
     * Early Sync Resources to Add (extension id-earlySyncResourcestoAdd, an Early Sync Information
     * Request IE, clause 9.2.3.217). When present, the Early Sync Configuration Request is "true"
     * and the value is the Early RACH Resources Providers List, which may be empty.
     */
    std::optional<std::vector<NrEpcXnLtmEarlyRachResourcesId>> earlySyncResourcesToAdd;
    /**
     * Early Sync Resources to Release (extension id-earlySyncResourcestoRelease, clause
     * 9.2.3.250); absent if empty.
     */
    std::vector<NrEpcXnLtmEarlyRachResourcesId> earlySyncResourcesToRelease;

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmCandidateCellUpdateItem& o) const = default;
};

/**
 * @ingroup nr
 *
 * Security Indication IE of an item of the LTM User Plane Security Information List.
 *
 * Not modelled: the Maximum Integrity Protected Data Rate.
 */
struct NrEpcXnLtmSecurityIndication
{
    /// Values of the Integrity Protection Indication and Confidentiality Protection Indication
    enum Indication : uint8_t
    {
        REQUIRED = 0,   ///< required
        PREFERRED = 1,  ///< preferred
        NOT_NEEDED = 2, ///< not-needed
    };

    uint8_t integrityProtectionIndication{REQUIRED}; ///< Integrity Protection Indication
    /// Confidentiality Protection Indication
    uint8_t confidentialityProtectionIndication{REQUIRED};

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmSecurityIndication& o) const = default;
};

/**
 * @ingroup nr
 *
 * Item of the LTM User Plane Security Information List (TS 38.423 clause 9.2.3.230).
 */
struct NrEpcXnLtmUserPlaneSecurityItem
{
    uint8_t pduSessionId{0};                                        ///< PDU Session ID (0..255)
    std::optional<NrEpcXnLtmSecurityIndication> securityIndication; ///< Security Indication

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmUserPlaneSecurityItem& o) const = default;
};

/**
 * @ingroup nr
 *
 * LTM UE Security Information IE (TS 38.423 clause 9.2.3.230): the UE security related
 * information for subsequent LTM. The key and the NCC are not part of this IE; they are carried
 * per candidate cell by the AS Security Information IE (NrEpcXnLtmAsSecurityInformation).
 */
struct NrEpcXnLtmUeSecurityInformation
{
    uint16_t nrEncryptionAlgorithms{0};          ///< NR Encryption Algorithms (BIT STRING, 16 bits)
    uint16_t nrIntegrityProtectionAlgorithms{0}; ///< NR Integrity Protection Algorithms (16 bits)
    /// LTM User Plane Security Information List
    std::vector<NrEpcXnLtmUserPlaneSecurityItem> userPlaneSecurityInformationList;

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmUeSecurityInformation& o) const = default;
};

/**
 * @ingroup nr
 *
 * Parameters of the LTM CONFIGURATION UPDATE message (TS 38.423 clause 9.1.5.1).
 */
struct NrEpcXnLtmConfigurationUpdateParams
{
    uint32_t ngRanNode1UeXnapId{0};             ///< NG-RAN node 1 UE XnAP ID
    std::optional<uint32_t> ngRanNode2UeXnapId; ///< NG-RAN node 2 UE XnAP ID
    /// LTM Updates to Candidate Cell Information List; absent if empty
    std::vector<NrEpcXnLtmCandidateCellUpdateItem> updatesToCandidateCellList;
    /// LTM UE Security Information
    std::optional<NrEpcXnLtmUeSecurityInformation> ueSecurityInformation;

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmConfigurationUpdateParams& o) const = default;
};

/**
 * @ingroup nr
 *
 * Item of the LTM Updates from Candidate Cell Information List IE of the LTM CONFIGURATION
 * UPDATE ACKNOWLEDGE message (TS 38.423 clause 9.1.5.2).
 *
 * Not modelled: the LTM Candidate Configuration and the CSI Report Configuration for Early CSI
 * Acquisition (OCTET STRINGs that transport RRC information).
 */
struct NrEpcXnLtmCandidateCellAckItem
{
    uint16_t candidateCellId{0}; ///< Candidate Cell ID (NR CGI)
    /// Complete Candidate Configuration Indicator present (value "complete")
    bool completeCandidateConfiguration{false};
    /// Early Sync Information (extension id-earlySyncInformation)
    std::optional<NrEpcXnLtmEarlySyncInformation> earlySyncInformation;

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmCandidateCellAckItem& o) const = default;
};

/**
 * @ingroup nr
 *
 * Parameters of the LTM CONFIGURATION UPDATE ACKNOWLEDGE message (TS 38.423 clause 9.1.5.2).
 */
struct NrEpcXnLtmConfigurationUpdateAckParams
{
    uint32_t ngRanNode1UeXnapId{0}; ///< NG-RAN node 1 UE XnAP ID
    uint32_t ngRanNode2UeXnapId{0}; ///< NG-RAN node 2 UE XnAP ID
    /// LTM Updates from Candidate Cell Information List; absent if empty
    std::vector<NrEpcXnLtmCandidateCellAckItem> updatesFromCandidateCellList;

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmConfigurationUpdateAckParams& o) const = default;
};

/**
 * @ingroup nr
 *
 * Parameters of the LTM CONFIGURATION UPDATE FAILURE message (TS 38.423 clause 9.1.5.3).
 */
struct NrEpcXnLtmConfigurationUpdateFailureParams
{
    uint32_t ngRanNode1UeXnapId{0};             ///< NG-RAN node 1 UE XnAP ID
    std::optional<uint32_t> ngRanNode2UeXnapId; ///< NG-RAN node 2 UE XnAP ID
    uint16_t cause{0};                          ///< Cause

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmConfigurationUpdateFailureParams& o) const = default;
};

/**
 * @ingroup nr
 *
 * Item of the TA Information List IE of the TA INFORMATION TRANSFER message (TS 38.423 clause
 * 9.1.5.4).
 */
struct NrEpcXnLtmTaInformationItem
{
    /// Early RACH Resources Requester ID (0..68719476735)
    uint64_t earlyRachResourcesRequesterId{0};
    uint16_t candidateCellId{0};          ///< Candidate Cell ID (NR CGI)
    uint16_t taValue{0};                  ///< TA Value (0..4095), as defined in TS 38.213
    uint8_t preambleIndex{0};             ///< Preamble Index (0..63)
    uint16_t raRnti{0};                   ///< RA-RNTI (0..65535)
    std::optional<uint8_t> tagIdPointer;  ///< Tag ID Pointer (OCTET STRING, one octet here)
    std::optional<uint32_t> servingGnbId; ///< Serving gNB ID (extension id-ServingGNB-ID)

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmTaInformationItem& o) const = default;
};

/**
 * @ingroup nr
 *
 * Parameters of the TA INFORMATION TRANSFER message (TS 38.423 clause 9.1.5.4). The message
 * uses non UE-associated signalling and has no UE XnAP ID: the receiving node identifies the
 * UE from the requester ID, the preamble index and the RA-RNTI of each item.
 */
struct NrEpcXnTaInformationTransferParams
{
    std::vector<NrEpcXnLtmTaInformationItem> taInformationList; ///< TA Information List (mandatory)

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnTaInformationTransferParams& o) const = default;
};

/**
 * @ingroup nr
 *
 * LTM Cell Switch Information IE of the CELL SWITCH NOTIFICATION message (TS 38.423 clause
 * 9.1.5.5): the TCI state(s) selected by the source NG-RAN node. Both members are OCTET STRINGs
 * in TS 38.423, reduced here to one octet.
 */
struct NrEpcXnLtmCellSwitchInformation
{
    uint8_t jointOrDlTciStateId{0};      ///< Joint or DL TCI State ID
    std::optional<uint8_t> ulTciStateId; ///< UL TCI State ID

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmCellSwitchInformation& o) const = default;
};

/**
 * @ingroup nr
 *
 * Item of the LTM UE Association Information List IE of the CELL SWITCH NOTIFICATION message
 * (TS 38.423 clause 9.1.5.5).
 */
struct NrEpcXnLtmUeAssociationItem
{
    uint16_t candidateCellId{0};             ///< Candidate Cell ID (NR CGI)
    uint32_t lastTargetNgRanNodeUeXnapId{0}; ///< Last Target NG-RAN node UE XnAP ID

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmUeAssociationItem& o) const = default;
};

/**
 * @ingroup nr
 *
 * Item of the Cell Switch TA Information List IE of the CELL SWITCH NOTIFICATION message
 * (TS 38.423 clause 9.1.5.5).
 */
struct NrEpcXnLtmCellSwitchTaItem
{
    uint16_t candidateCellId{0};         ///< Candidate Cell ID (NR CGI)
    uint16_t taValue{0};                 ///< TA Value (0..4095)
    std::optional<uint8_t> tagIdPointer; ///< Tag ID Pointer (OCTET STRING, one octet here)

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmCellSwitchTaItem& o) const = default;
};

/**
 * @ingroup nr
 *
 * Parameters of the CELL SWITCH NOTIFICATION message (TS 38.423 clause 9.1.5.5).
 */
struct NrEpcXnCellSwitchNotificationParams
{
    uint32_t sourceNgRanNodeUeXnapId{0}; ///< Source NG-RAN node UE XnAP ID reference
    uint32_t targetNgRanNodeUeXnapId{0}; ///< Target NG-RAN node UE XnAP ID reference
    uint16_t targetCellId{0};            ///< Target Cell Global ID (NR CGI)
    /// LTM Cell Switch Information
    std::optional<NrEpcXnLtmCellSwitchInformation> cellSwitchInformation;
    /// LTM UE Association Information List; absent if empty
    std::vector<NrEpcXnLtmUeAssociationItem> ueAssociationInformationList;
    /// Cell Switch TA Information List; absent if empty
    std::vector<NrEpcXnLtmCellSwitchTaItem> cellSwitchTaInformationList;

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnCellSwitchNotificationParams& o) const = default;
};

/**
 * @ingroup nr
 *
 * Parameters of the LTM CANCEL message (TS 38.423 clause 9.1.5.6).
 */
struct NrEpcXnLtmCancelParams
{
    uint32_t sourceNgRanNodeUeXnapId{0}; ///< Source NG-RAN node UE XnAP ID
    uint32_t targetNgRanNodeUeXnapId{0}; ///< Target NG-RAN node UE XnAP ID
    std::optional<uint16_t> cause;       ///< Cause
    /// LTM Candidate Cells To Be Cancelled List (Target Cell ID of each item, clause 9.2.3.247);
    /// absent if empty
    std::vector<uint16_t> candidateCellsToBeCancelledList;

    /**
     * Compare two values.
     * @param o the other value
     * @return true if all the members are equal
     */
    bool operator==(const NrEpcXnLtmCancelParams& o) const = default;
};

/**
 * @ingroup nr
 *
 * CELL SWITCH NOTIFICATION message of the Cell Switch Notification elementary procedure (3GPP
 * TS 38.423 clauses 8.6.3 and 9.1.5.5), sent by the source NG-RAN node to inform the target
 * NG-RAN node that the cell switch command was sent to the UE, and to transfer the selected TCI
 * state. Class 2 procedure, UE-associated signalling.
 *
 * All the IEs of the message are modelled, with the reductions documented in
 * NrEpcXnCellSwitchNotificationParams. The message has no IE that tells whether the cell switch
 * is RACH-less.
 */
class NR_EXPORT NrEpcXnCellSwitchNotificationHeader : public Header
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    TypeId GetInstanceTypeId() const override;
    uint32_t GetSerializedSize() const override;
    void Serialize(Buffer::Iterator start) const override;
    uint32_t Deserialize(Buffer::Iterator start) override;
    void Print(std::ostream& os) const override;

    /**
     * @brief Set the content of the message
     * @param params the parameters of the message
     */
    void SetParams(const NrEpcXnCellSwitchNotificationParams& params);
    /**
     * @brief Get the content of the message
     * @return the parameters of the message
     */
    NrEpcXnCellSwitchNotificationParams GetParams() const;

    /**
     * @brief Get length of IEs function
     * @return the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @brief Get number of IEs function
     * @return the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    NrEpcXnCellSwitchNotificationParams m_params; ///< content of the message
};

/**
 * @ingroup nr
 *
 * TA INFORMATION TRANSFER message of the TA Information Transfer elementary procedure (3GPP
 * TS 38.423 clauses 8.6.2 and 9.1.5.4), sent by the NG-RAN node 1 to inform the NG-RAN node 2
 * about the timing advance value and related information. Class 2 procedure, non UE-associated
 * signalling.
 *
 * All the IEs of the message are modelled, with the reductions documented in
 * NrEpcXnLtmTaInformationItem.
 */
class NR_EXPORT NrEpcXnTaInformationTransferHeader : public Header
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    TypeId GetInstanceTypeId() const override;
    uint32_t GetSerializedSize() const override;
    void Serialize(Buffer::Iterator start) const override;
    uint32_t Deserialize(Buffer::Iterator start) override;
    void Print(std::ostream& os) const override;

    /**
     * @brief Set the content of the message
     * @param params the parameters of the message
     */
    void SetParams(const NrEpcXnTaInformationTransferParams& params);
    /**
     * @brief Get the content of the message
     * @return the parameters of the message
     */
    NrEpcXnTaInformationTransferParams GetParams() const;

    /**
     * @brief Get length of IEs function
     * @return the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @brief Get number of IEs function
     * @return the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    NrEpcXnTaInformationTransferParams m_params; ///< content of the message
};

/**
 * @ingroup nr
 *
 * LTM CONFIGURATION UPDATE message of the LTM Configuration Update elementary procedure (3GPP
 * TS 38.423 clauses 8.6.1 and 9.1.5.1), sent by the NG-RAN node 1 to update the LTM
 * configuration data. Class 1 procedure, UE-associated signalling.
 *
 * Not modelled: the LTM Updates to Candidate Node Information IE (Reference Configuration, LTM
 * Configuration ID Mapping List, CSI Resource Configuration), the LTM Updates to Source Node
 * Information List IE, and the members of the candidate cell item listed in
 * NrEpcXnLtmCandidateCellUpdateItem.
 */
class NR_EXPORT NrEpcXnLtmConfigurationUpdateHeader : public Header
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    TypeId GetInstanceTypeId() const override;
    uint32_t GetSerializedSize() const override;
    void Serialize(Buffer::Iterator start) const override;
    uint32_t Deserialize(Buffer::Iterator start) override;
    void Print(std::ostream& os) const override;

    /**
     * @brief Set the content of the message
     * @param params the parameters of the message
     */
    void SetParams(const NrEpcXnLtmConfigurationUpdateParams& params);
    /**
     * @brief Get the content of the message
     * @return the parameters of the message
     */
    NrEpcXnLtmConfigurationUpdateParams GetParams() const;

    /**
     * @brief Get length of IEs function
     * @return the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @brief Get number of IEs function
     * @return the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    NrEpcXnLtmConfigurationUpdateParams m_params; ///< content of the message
};

/**
 * @ingroup nr
 *
 * LTM CONFIGURATION UPDATE ACKNOWLEDGE message of the LTM Configuration Update elementary
 * procedure (3GPP TS 38.423 clauses 8.6.1 and 9.1.5.2), sent by the NG-RAN node 2 to the NG-RAN
 * node 1.
 *
 * Not modelled: the Criticality Diagnostics IE and the members of the candidate cell item
 * listed in NrEpcXnLtmCandidateCellAckItem.
 */
class NR_EXPORT NrEpcXnLtmConfigurationUpdateAckHeader : public Header
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    TypeId GetInstanceTypeId() const override;
    uint32_t GetSerializedSize() const override;
    void Serialize(Buffer::Iterator start) const override;
    uint32_t Deserialize(Buffer::Iterator start) override;
    void Print(std::ostream& os) const override;

    /**
     * @brief Set the content of the message
     * @param params the parameters of the message
     */
    void SetParams(const NrEpcXnLtmConfigurationUpdateAckParams& params);
    /**
     * @brief Get the content of the message
     * @return the parameters of the message
     */
    NrEpcXnLtmConfigurationUpdateAckParams GetParams() const;

    /**
     * @brief Get length of IEs function
     * @return the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @brief Get number of IEs function
     * @return the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    NrEpcXnLtmConfigurationUpdateAckParams m_params; ///< content of the message
};

/**
 * @ingroup nr
 *
 * LTM CONFIGURATION UPDATE FAILURE message of the LTM Configuration Update elementary procedure
 * (3GPP TS 38.423 clauses 8.6.1.3 and 9.1.5.3), sent by the NG-RAN node 2 when it cannot accept
 * the update.
 *
 * Not modelled: the Criticality Diagnostics IE.
 */
class NR_EXPORT NrEpcXnLtmConfigurationUpdateFailureHeader : public Header
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    TypeId GetInstanceTypeId() const override;
    uint32_t GetSerializedSize() const override;
    void Serialize(Buffer::Iterator start) const override;
    uint32_t Deserialize(Buffer::Iterator start) override;
    void Print(std::ostream& os) const override;

    /**
     * @brief Set the content of the message
     * @param params the parameters of the message
     */
    void SetParams(const NrEpcXnLtmConfigurationUpdateFailureParams& params);
    /**
     * @brief Get the content of the message
     * @return the parameters of the message
     */
    NrEpcXnLtmConfigurationUpdateFailureParams GetParams() const;

    /**
     * @brief Get length of IEs function
     * @return the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @brief Get number of IEs function
     * @return the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    NrEpcXnLtmConfigurationUpdateFailureParams m_params; ///< content of the message
};

/**
 * @ingroup nr
 *
 * LTM CANCEL message of the LTM Cancel elementary procedure (3GPP TS 38.423 clauses 8.6.4 and
 * 9.1.5.6), sent by the target NG-RAN node to the source NG-RAN node to cancel an already
 * prepared LTM handover. Class 2 procedure, UE-associated signalling.
 *
 * All the IEs of the message are modelled.
 */
class NR_EXPORT NrEpcXnLtmCancelHeader : public Header
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    TypeId GetInstanceTypeId() const override;
    uint32_t GetSerializedSize() const override;
    void Serialize(Buffer::Iterator start) const override;
    uint32_t Deserialize(Buffer::Iterator start) override;
    void Print(std::ostream& os) const override;

    /**
     * @brief Set the content of the message
     * @param params the parameters of the message
     */
    void SetParams(const NrEpcXnLtmCancelParams& params);
    /**
     * @brief Get the content of the message
     * @return the parameters of the message
     */
    NrEpcXnLtmCancelParams GetParams() const;

    /**
     * @brief Get length of IEs function
     * @return the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @brief Get number of IEs function
     * @return the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    NrEpcXnLtmCancelParams m_params; ///< content of the message
};

} // namespace ns3

#endif // NR_EPC_XN_LTM_HEADER_H
