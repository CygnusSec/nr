// Copyright (c) 2012 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only
//
// Author: Manuel Requena <manuel.requena@cttc.es>

#include "nr-epc-xn-header.h"

#include "ns3/abort.h"
#include "ns3/log.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrEpcXnHeader");

namespace
{
/// @name Sizes, in octets, of the fields that the messages of this file are made of
///@{
constexpr uint32_t MESSAGE_TYPE_LENGTH = 1;            ///< message type
constexpr uint32_t PROCEDURE_CODE_LENGTH = 1;          ///< procedure code
constexpr uint32_t CRITICALITY_LENGTH = 1;             ///< criticality
constexpr uint32_t MESSAGE_LENGTH_LENGTH = 3;          ///< 24-bit length of the message
constexpr uint32_t IE_COUNT_LENGTH = 1;                ///< number of IEs of the message
constexpr uint32_t IE_ID_LENGTH = 2;                   ///< protocol IE id
constexpr uint32_t IE_VALUE_LENGTH_LENGTH = 1;         ///< length of the value of an IE
constexpr uint32_t UE_XNAP_ID_LENGTH = 2;              ///< NG-RAN node UE XnAP ID or C-RNTI
constexpr uint32_t UE_CORE_ID_LENGTH = 4;              ///< UE identity in the core network
constexpr uint32_t AMF_UE_NGAP_ID_LENGTH = 8;          ///< AMF UE NGAP ID
constexpr uint32_t IMSI_LENGTH = 8;                    ///< IMSI
constexpr uint32_t CELL_ID_LENGTH = 2;                 ///< cell identity
constexpr uint32_t NR_CGI_LENGTH = 4;                  ///< NR cell global identity
constexpr uint32_t PLMN_ID_LENGTH = 4;                 ///< PLMN identity
constexpr uint32_t GLOBAL_GNB_ID_LENGTH = 4;           ///< global gNB identity
constexpr uint32_t PCI_LENGTH = 2;                     ///< physical cell identity
constexpr uint32_t TAC_LENGTH = 4;                     ///< tracking area code
constexpr uint32_t NR_ARFCN_LENGTH = 4;                ///< NR-ARFCN
constexpr uint32_t CAUSE_LENGTH = 2;                   ///< Cause
constexpr uint32_t SHORT_CAUSE_LENGTH = 1;             ///< Cause of the HANDOVER REQUEST
constexpr uint32_t CRITICALITY_DIAGNOSTICS_LENGTH = 2; ///< Criticality Diagnostics
constexpr uint32_t RESET_TYPE_LENGTH = 1;              ///< reset type
constexpr uint32_t INTEGRITY_PROTECTION_LENGTH = 2;    ///< UE context integrity protection
constexpr uint32_t MEASUREMENT_ID_LENGTH = 2;          ///< measurement identity
constexpr uint32_t LIST_SIZE8_LENGTH = 1;              ///< number of items of a list, 8 bits
constexpr uint32_t LIST_SIZE16_LENGTH = 2;             ///< number of items of a list, 16 bits
constexpr uint32_t LIST_SIZE32_LENGTH = 4;             ///< number of items of a list, 32 bits
constexpr uint32_t ERAB_ID_LENGTH = 2;                 ///< bearer identity
constexpr uint32_t FIVE_QI_LENGTH = 2;                 ///< 5QI
constexpr uint32_t BIT_RATE_LENGTH = 8;                ///< bit rate
constexpr uint32_t ARP_LENGTH = 3;                     ///< allocation and retention priority
constexpr uint32_t FLAGS_LENGTH = 1;                   ///< octet of flags
constexpr uint32_t IPV4_ADDRESS_LENGTH = 4;            ///< transport layer address
constexpr uint32_t GTP_TEID_LENGTH = 4;                ///< GTP tunnel endpoint identifier
constexpr uint32_t PDCP_SN_LENGTH_LENGTH = 1;          ///< length of the PDCP SN
constexpr uint32_t PDCP_COUNT_FIELD_LENGTH = 4;        ///< PDCP SN or HFN
constexpr uint32_t BITMAP_SIZE_LENGTH = 4;             ///< number of bits of a bitmap
constexpr uint32_t LOAD_INDICATOR_LENGTH = 1;          ///< load indicator
constexpr uint32_t PRB_USAGE_LENGTH = 2;               ///< PRB usage
constexpr uint32_t CAPACITY_VALUE_LENGTH = 2;          ///< capacity value or class
constexpr uint32_t RNTP_FIELD_LENGTH = 2; ///< field of the relative narrowband TX power
///@}

/// Message type, procedure code, criticality, length and number of IEs
constexpr uint32_t XNAP_HEADER_LENGTH = MESSAGE_TYPE_LENGTH + PROCEDURE_CODE_LENGTH +
                                        CRITICALITY_LENGTH + MESSAGE_LENGTH_LENGTH +
                                        IE_COUNT_LENGTH;
/// Octets that the length field of the message covers after the IEs: the number of IEs and the
/// two octets that the length field itself has beyond its first
constexpr uint32_t XNAP_LENGTH_FIELD_OVERHEAD = 3;
/// IE id, criticality and length of the value
constexpr uint32_t IE_HEADER_LENGTH = IE_ID_LENGTH + CRITICALITY_LENGTH + IE_VALUE_LENGTH_LENGTH;

/// @name Sizes, in octets, of the items of the lists
///@{
/// bearer to be set up
constexpr uint32_t ERAB_TO_BE_SETUP_ITEM_LENGTH = ERAB_ID_LENGTH + FIVE_QI_LENGTH +
                                                  4 * BIT_RATE_LENGTH + ARP_LENGTH + FLAGS_LENGTH +
                                                  IPV4_ADDRESS_LENGTH + GTP_TEID_LENGTH;
/// admitted bearer: identity and the uplink and downlink forwarding tunnels
constexpr uint32_t ERAB_ADMITTED_ITEM_LENGTH = ERAB_ID_LENGTH + 2 * GTP_TEID_LENGTH;
/// admitted bearer of a handover, which also says whether DAPS was accepted
constexpr uint32_t HANDOVER_ERAB_ADMITTED_ITEM_LENGTH = ERAB_ADMITTED_ITEM_LENGTH + FLAGS_LENGTH;
/// bearer not admitted
constexpr uint32_t ERAB_NOT_ADMITTED_ITEM_LENGTH = ERAB_ID_LENGTH + CAUSE_LENGTH;
/// DRB subject to status transfer, without its bitmap: UL and DL COUNT (PDCP SN and HFN)
constexpr uint32_t SN_STATUS_ITEM_FIXED_LENGTH =
    ERAB_ID_LENGTH + PDCP_SN_LENGTH_LENGTH + BITMAP_SIZE_LENGTH + 4 * PDCP_COUNT_FIELD_LENGTH;
/// DRB subject to early status transfer: first DL COUNT (PDCP SN and HFN)
constexpr uint32_t EARLY_STATUS_ITEM_LENGTH =
    ERAB_ID_LENGTH + PDCP_SN_LENGTH_LENGTH + 2 * PDCP_COUNT_FIELD_LENGTH;
/// served cell
constexpr uint32_t SERVED_CELL_ITEM_LENGTH =
    NR_CGI_LENGTH + PCI_LENGTH + TAC_LENGTH + NR_ARFCN_LENGTH;
/// cell measurement result: cell, four load indicators, six PRB usages, two capacities
constexpr uint32_t CELL_MEASUREMENT_RESULT_ITEM_LENGTH =
    CELL_ID_LENGTH + 4 * LOAD_INDICATOR_LENGTH + 6 * PRB_USAGE_LENGTH + 4 * CAPACITY_VALUE_LENGTH;
/// relative narrowband TX power: threshold, antenna ports, P_B and PDCCH interference impact
constexpr uint32_t RNTP_FIXED_LENGTH = 4 * RNTP_FIELD_LENGTH;
///@}

/// @name Number of mandatory IEs and size, in octets, of the fixed part of each message
///@{
constexpr uint32_t HANDOVER_REQUEST_IES = 4;
constexpr uint32_t HANDOVER_REQUEST_OLD_ID_IE_LENGTH = IE_HEADER_LENGTH + UE_XNAP_ID_LENGTH;
constexpr uint32_t HANDOVER_REQUEST_CAUSE_IE_LENGTH = IE_HEADER_LENGTH + SHORT_CAUSE_LENGTH;
constexpr uint32_t HANDOVER_REQUEST_TARGET_CELL_IE_LENGTH =
    IE_HEADER_LENGTH + PLMN_ID_LENGTH + NR_CGI_LENGTH;
/// UE context information, which has no length field, up to the number of bearers
constexpr uint32_t HANDOVER_REQUEST_UE_CONTEXT_IE_LENGTH = IE_ID_LENGTH + CRITICALITY_LENGTH +
                                                           UE_CORE_ID_LENGTH + 2 * BIT_RATE_LENGTH +
                                                           LIST_SIZE32_LENGTH;
constexpr uint32_t HANDOVER_REQUEST_FIXED_LENGTH =
    HANDOVER_REQUEST_OLD_ID_IE_LENGTH + HANDOVER_REQUEST_CAUSE_IE_LENGTH +
    HANDOVER_REQUEST_TARGET_CELL_IE_LENGTH + HANDOVER_REQUEST_UE_CONTEXT_IE_LENGTH;

constexpr uint32_t HANDOVER_REQUEST_ACK_IES = 4;
constexpr uint32_t HANDOVER_REQUEST_ACK_FIXED_LENGTH =
    2 * UE_XNAP_ID_LENGTH + 2 * LIST_SIZE32_LENGTH;

/// IEs of the LTM information of the acknowledgement: the information and the early sync
/// response
constexpr uint32_t LTM_INFORMATION_ACK_IES = 2;

constexpr uint32_t HANDOVER_PREPARATION_FAILURE_IES = 3;
constexpr uint32_t HANDOVER_PREPARATION_FAILURE_LENGTH =
    UE_XNAP_ID_LENGTH + CAUSE_LENGTH + CRITICALITY_DIAGNOSTICS_LENGTH;

constexpr uint32_t SN_STATUS_TRANSFER_IES = 3;
constexpr uint32_t SN_STATUS_TRANSFER_FIXED_LENGTH = 2 * UE_XNAP_ID_LENGTH + LIST_SIZE16_LENGTH;

constexpr uint32_t UE_CONTEXT_RELEASE_IES = 2;
constexpr uint32_t UE_CONTEXT_RELEASE_LENGTH = 2 * UE_XNAP_ID_LENGTH;

constexpr uint32_t SN_ADDITION_REQUEST_IES = 4;
constexpr uint32_t SN_ADDITION_REQUEST_FIXED_LENGTH =
    UE_XNAP_ID_LENGTH + CELL_ID_LENGTH + IMSI_LENGTH + LIST_SIZE32_LENGTH;

constexpr uint32_t SN_ADDITION_REQUEST_ACK_IES = 4;
constexpr uint32_t SN_ADDITION_REQUEST_ACK_FIXED_LENGTH =
    3 * UE_XNAP_ID_LENGTH + LIST_SIZE32_LENGTH;

constexpr uint32_t LOAD_INFORMATION_IES = 1;
constexpr uint32_t LOAD_INFORMATION_FIXED_LENGTH = IE_HEADER_LENGTH + LIST_SIZE16_LENGTH;

constexpr uint32_t RESOURCE_STATUS_UPDATE_IES = 3;
constexpr uint32_t RESOURCE_STATUS_UPDATE_FIXED_LENGTH =
    2 * MEASUREMENT_ID_LENGTH + LIST_SIZE16_LENGTH;

constexpr uint32_t HANDOVER_CANCEL_IES = 3;
constexpr uint32_t HANDOVER_CANCEL_LENGTH = 2 * UE_XNAP_ID_LENGTH + CAUSE_LENGTH;

constexpr uint32_t HANDOVER_SUCCESS_IES = 3;
constexpr uint32_t HANDOVER_SUCCESS_LENGTH = 2 * UE_XNAP_ID_LENGTH + CELL_ID_LENGTH;

/// Mandatory IEs; the list of candidate cells to cancel is one more when it is not empty
constexpr uint32_t CONDITIONAL_HANDOVER_CANCEL_IES = 3;
constexpr uint32_t CONDITIONAL_HANDOVER_CANCEL_FIXED_LENGTH =
    2 * UE_XNAP_ID_LENGTH + CAUSE_LENGTH + LIST_SIZE8_LENGTH;

constexpr uint32_t EARLY_STATUS_TRANSFER_IES = 3;
constexpr uint32_t EARLY_STATUS_TRANSFER_FIXED_LENGTH = 2 * UE_XNAP_ID_LENGTH + LIST_SIZE16_LENGTH;

constexpr uint32_t XN_SETUP_IES = 3;
constexpr uint32_t XN_SETUP_FIXED_LENGTH =
    GLOBAL_GNB_ID_LENGTH + PLMN_ID_LENGTH + LIST_SIZE16_LENGTH;

constexpr uint32_t CONFIGURATION_UPDATE_IES = 3;
constexpr uint32_t CONFIGURATION_UPDATE_FIXED_LENGTH =
    GLOBAL_GNB_ID_LENGTH + 2 * LIST_SIZE16_LENGTH;

constexpr uint32_t CONFIGURATION_UPDATE_ACK_IES = 2;
constexpr uint32_t CONFIGURATION_UPDATE_ACK_LENGTH =
    GLOBAL_GNB_ID_LENGTH + CRITICALITY_DIAGNOSTICS_LENGTH;

constexpr uint32_t RESET_REQUEST_IES = 2;
constexpr uint32_t RESET_REQUEST_LENGTH = CAUSE_LENGTH + RESET_TYPE_LENGTH;

constexpr uint32_t RESET_RESPONSE_IES = 1;
constexpr uint32_t RESET_RESPONSE_LENGTH = CRITICALITY_DIAGNOSTICS_LENGTH;

constexpr uint32_t ERROR_INDICATION_IES = 4;
constexpr uint32_t ERROR_INDICATION_LENGTH =
    2 * UE_XNAP_ID_LENGTH + CAUSE_LENGTH + CRITICALITY_DIAGNOSTICS_LENGTH;

constexpr uint32_t RETRIEVE_UE_CONTEXT_REQUEST_IES = 5;
constexpr uint32_t RETRIEVE_UE_CONTEXT_REQUEST_LENGTH =
    2 * UE_XNAP_ID_LENGTH + NR_CGI_LENGTH + CAUSE_LENGTH + INTEGRITY_PROTECTION_LENGTH;

constexpr uint32_t RETRIEVE_UE_CONTEXT_RESPONSE_IES = 5;
constexpr uint32_t RETRIEVE_UE_CONTEXT_RESPONSE_FIXED_LENGTH =
    2 * UE_XNAP_ID_LENGTH + NR_CGI_LENGTH + LIST_SIZE32_LENGTH + AMF_UE_NGAP_ID_LENGTH +
    LIST_SIZE32_LENGTH;

constexpr uint32_t RETRIEVE_UE_CONTEXT_FAILURE_IES = 2;
constexpr uint32_t RETRIEVE_UE_CONTEXT_FAILURE_LENGTH = UE_XNAP_ID_LENGTH + CAUSE_LENGTH;
///@}

/// @name Protocol IE ids (3GPP TS 38.423 clause 9.3.7) of the IEs that carry their id
///@{
constexpr uint16_t ID_CAUSE = 5;
constexpr uint16_t ID_CELL_INFORMATION = 6;
constexpr uint16_t ID_OLD_GNB_UE_XNAP_ID = 10;
constexpr uint16_t ID_TARGET_CELL_ID = 11;
constexpr uint16_t ID_UE_CONTEXT_INFORMATION = 14;
constexpr uint16_t ID_CHO_INFORMATION_REQ = 158;
constexpr uint16_t ID_CHO_INFORMATION_ACK = 159;
///@}

/// Position of the criticality in the octet that carries it in an IE
constexpr uint32_t IE_CRITICALITY_SHIFT = 6;
/// Criticality octet of an IE with criticality reject
constexpr uint8_t IE_CRITICALITY_REJECT = NrEpcXnHeader::Reject << IE_CRITICALITY_SHIFT;
/// Criticality octet of an IE with criticality ignore
constexpr uint8_t IE_CRITICALITY_IGNORE = NrEpcXnHeader::Ignore << IE_CRITICALITY_SHIFT;

/// Largest value of the 24-bit length of a message
constexpr uint32_t MESSAGE_LENGTH_MAX = 0xffffff;
/// PLMN identity written in the target cell identity: the model has a single PLMN
constexpr uint32_t PLACEHOLDER_PLMN_ID = 0x123456;
/// Position of the cell identity in the 32 bits that carry it in the target cell identity
constexpr uint32_t TARGET_CELL_ID_SHIFT = 4;
/// Size of the value of the cell information IE, as this model writes it
constexpr uint32_t CELL_INFORMATION_VALUE_LENGTH = 4;
/// Size of a random access preamble index
constexpr uint32_t PREAMBLE_ID_LENGTH = 1;
/// Size of the LTM No Security Change ID
constexpr uint32_t NO_SECURITY_CHANGE_ID_LENGTH = 1;

/// @name Flags in the number of bearers of the handover request and of its acknowledgement
///@{
constexpr uint32_t BEARER_COUNT_CHO_FLAG = 0x80000000; ///< conditional handover IE present
constexpr uint32_t BEARER_COUNT_LTM_FLAG = 0x40000000; ///< LTM information IEs present
/// bits that hold the number of bearers
constexpr uint32_t BEARER_COUNT_MASK = ~(BEARER_COUNT_CHO_FLAG | BEARER_COUNT_LTM_FLAG);
///@}

/// @name Flags of a bearer to be set up
///@{
constexpr uint8_t ERAB_FLAG_DL_FORWARDING = 0x01; ///< downlink forwarding proposed
constexpr uint8_t ERAB_FLAG_DAPS_REQUEST = 0x02;  ///< DAPS handover requested
///@}
} // namespace

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnHeader);

NrEpcXnHeader::NrEpcXnHeader()
    : m_messageType(0),
      m_procedureCode(0),
      m_criticality(Reject),
      m_lengthOfIes(0),
      m_numberOfIes(0)
{
}

NrEpcXnHeader::~NrEpcXnHeader()
{
}

TypeId
NrEpcXnHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnHeader>();
    return tid;
}

TypeId
NrEpcXnHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnHeader::GetSerializedSize() const
{
    return XNAP_HEADER_LENGTH;
}

void
NrEpcXnHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteU8(m_messageType);
    i.WriteU8(m_procedureCode);
    i.WriteU8(m_criticality);

    // 24-bit length of the body plus XNAP_LENGTH_FIELD_OVERHEAD
    const uint32_t length = m_lengthOfIes + XNAP_LENGTH_FIELD_OVERHEAD;
    NS_ABORT_MSG_IF(length > MESSAGE_LENGTH_MAX,
                    "Xn message body of " << m_lengthOfIes << " octets too long");
    i.WriteU8((length >> 16) & 0xff);
    i.WriteHtonU16(length & 0xffff);
    i.WriteU8(m_numberOfIes);
}

uint32_t
NrEpcXnHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_messageType = i.ReadU8();
    m_procedureCode = i.ReadU8();
    m_criticality = i.ReadU8();

    uint32_t length = static_cast<uint32_t>(i.ReadU8()) << 16;
    length |= i.ReadNtohU16();
    m_lengthOfIes = length - XNAP_LENGTH_FIELD_OVERHEAD;
    m_numberOfIes = i.ReadU8();

    return GetSerializedSize();
}

void
NrEpcXnHeader::Print(std::ostream& os) const
{
    os << "MessageType=" << (uint32_t)m_messageType;
    os << " ProcedureCode=" << (uint32_t)m_procedureCode;
    os << " Criticality=" << (uint32_t)m_criticality;
    os << " LengthOfIEs=" << (uint32_t)m_lengthOfIes;
    os << " NumberOfIEs=" << (uint32_t)m_numberOfIes;
}

uint8_t
NrEpcXnHeader::GetMessageType() const
{
    return m_messageType;
}

void
NrEpcXnHeader::SetMessageType(uint8_t messageType)
{
    m_messageType = messageType;
}

uint8_t
NrEpcXnHeader::GetProcedureCode() const
{
    return m_procedureCode;
}

void
NrEpcXnHeader::SetProcedureCode(uint8_t procedureCode)
{
    m_procedureCode = procedureCode;
    m_criticality = GetProcedureCriticality(procedureCode);
}

uint8_t
NrEpcXnHeader::GetCriticality() const
{
    return m_criticality;
}

uint8_t
NrEpcXnHeader::GetProcedureCriticality(uint8_t procedureCode)
{
    switch (procedureCode)
    {
    case SnStatusTransfer:
    case HandoverCancel:
    case ErrorIndication:
    case HandoverSuccess:
    case ConditionalHandoverCancel:
    case EarlyStatusTransfer:
    case ResourceStatusReporting:
    case CellSwitchNotification:
    case TaInformationTransfer:
    case LtmCancel:
    case LoadIndication:
        return Ignore;
    default:
        return Reject;
    }
}

bool
NrEpcXnHeader::IsProcedureCodeSupported(uint8_t procedureCode)
{
    switch (procedureCode)
    {
    case HandoverPreparation:
    case SnStatusTransfer:
    case HandoverCancel:
    case RetrieveUeContext:
    case UeContextRelease:
    case SnAddition:
    case XnSetup:
    case NgRanNodeConfigurationUpdate:
    case Reset:
    case ErrorIndication:
    case HandoverSuccess:
    case ConditionalHandoverCancel:
    case EarlyStatusTransfer:
    case ResourceStatusReporting:
    case LtmConfigurationUpdate:
    case CellSwitchNotification:
    case TaInformationTransfer:
    case LtmCancel:
    case LoadIndication:
        return true;
    default:
        return false;
    }
}

uint32_t
NrEpcXnHeader::GetLengthOfIes() const
{
    return m_lengthOfIes;
}

void
NrEpcXnHeader::SetLengthOfIes(uint32_t lengthOfIes)
{
    m_lengthOfIes = lengthOfIes;
}

void
NrEpcXnHeader::SetNumberOfIes(uint32_t numberOfIes)
{
    m_numberOfIes = numberOfIes;
}

/////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnHandoverRequestHeader);

NrEpcXnHandoverRequestHeader::NrEpcXnHandoverRequestHeader()
    : m_numberOfIes(HANDOVER_REQUEST_IES),
      m_headerLength(HANDOVER_REQUEST_FIXED_LENGTH),
      m_oldGnbUeXnapId(0),
      m_cause(0),
      m_targetCellId(0),
      m_mmeUeS1apId(0)
{
    m_erabsToBeSetupList.clear();
}

NrEpcXnHandoverRequestHeader::~NrEpcXnHandoverRequestHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_erabsToBeSetupList.clear();
}

TypeId
NrEpcXnHandoverRequestHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnHandoverRequestHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnHandoverRequestHeader>();
    return tid;
}

TypeId
NrEpcXnHandoverRequestHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnHandoverRequestHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnHandoverRequestHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(ID_OLD_GNB_UE_XNAP_ID);
    i.WriteU8(IE_CRITICALITY_REJECT);
    i.WriteU8(UE_XNAP_ID_LENGTH);
    i.WriteHtonU16(m_oldGnbUeXnapId);

    i.WriteHtonU16(ID_CAUSE);
    i.WriteU8(IE_CRITICALITY_IGNORE);
    i.WriteU8(SHORT_CAUSE_LENGTH);
    i.WriteU8(m_cause);

    i.WriteHtonU16(ID_TARGET_CELL_ID);
    i.WriteU8(IE_CRITICALITY_REJECT);
    i.WriteU8(PLMN_ID_LENGTH + NR_CGI_LENGTH);
    i.WriteHtonU32(PLACEHOLDER_PLMN_ID);
    i.WriteHtonU32(m_targetCellId << TARGET_CELL_ID_SHIFT);

    i.WriteHtonU16(ID_UE_CONTEXT_INFORMATION);
    i.WriteU8(IE_CRITICALITY_REJECT);

    i.WriteHtonU32(m_mmeUeS1apId);
    i.WriteHtonU64(m_ueAggregateMaxBitRateDownlink);
    i.WriteHtonU64(m_ueAggregateMaxBitRateUplink);

    std::vector<NrEpcXnSap::ErabToBeSetupItem>::size_type sz = m_erabsToBeSetupList.size();
    // number of bearers; the most significant bit flags the optional Conditional Handover
    // Information Request IE
    i.WriteHtonU32(sz | (m_haveChoInformationRequest ? BEARER_COUNT_CHO_FLAG : 0) |
                   (m_haveLtmInformation ? BEARER_COUNT_LTM_FLAG : 0));
    for (int j = 0; j < (int)sz; j++)
    {
        i.WriteHtonU16(m_erabsToBeSetupList[j].erabId);
        i.WriteHtonU16(m_erabsToBeSetupList[j].erabLevelQosParameters.fiveQi);
        i.WriteHtonU64(m_erabsToBeSetupList[j].erabLevelQosParameters.gbrQosInfo.gbrDl);
        i.WriteHtonU64(m_erabsToBeSetupList[j].erabLevelQosParameters.gbrQosInfo.gbrUl);
        i.WriteHtonU64(m_erabsToBeSetupList[j].erabLevelQosParameters.gbrQosInfo.mbrDl);
        i.WriteHtonU64(m_erabsToBeSetupList[j].erabLevelQosParameters.gbrQosInfo.mbrUl);
        i.WriteU8(m_erabsToBeSetupList[j].erabLevelQosParameters.arp.priorityLevel);
        i.WriteU8(m_erabsToBeSetupList[j].erabLevelQosParameters.arp.preemptionCapability);
        i.WriteU8(m_erabsToBeSetupList[j].erabLevelQosParameters.arp.preemptionVulnerability);
        // bit 0: DL forwarding proposed, bit 1: DAPS Request Information (DAPS HO required)
        i.WriteU8((m_erabsToBeSetupList[j].dlForwarding ? ERAB_FLAG_DL_FORWARDING : 0) |
                  (m_erabsToBeSetupList[j].dapsRequest ? ERAB_FLAG_DAPS_REQUEST : 0));
        i.WriteHtonU32(m_erabsToBeSetupList[j].transportLayerAddress.Get());
        i.WriteHtonU32(m_erabsToBeSetupList[j].gtpTeid);
    }

    if (m_haveChoInformationRequest)
    {
        i.WriteHtonU16(ID_CHO_INFORMATION_REQ);
        i.WriteU8(IE_CRITICALITY_REJECT);
        i.WriteU8(CHO_INFORMATION_REQUEST_LENGTH - IE_HEADER_LENGTH);
        i.WriteU8(m_choTrigger);
        i.WriteHtonU16(m_choTargetGnbUeXnapId);
        i.WriteU8(m_choEstimatedArrivalProbability);
    }

    if (m_haveLtmInformation)
    {
        i.WriteHtonU16(ID_LTM_HANDOVER_INFORMATION_REQUEST);
        i.WriteU8(IE_CRITICALITY_REJECT);
        i.WriteU8(LTM_INFORMATION_REQUEST_LENGTH - IE_HEADER_LENGTH);
        // Target NG-RAN node UE XnAP ID of an already established UE association
        i.WriteHtonU16(m_ltmRequestedRnti);
        // LTM Configuration ID Mapping List
        i.WriteU8(m_ltmConfigIdMapping.size());
        for (uint32_t j = 0; j < LTM_MAX_MAPPINGS; j++)
        {
            const bool present = j < m_ltmConfigIdMapping.size();
            i.WriteU8(present ? m_ltmConfigIdMapping[j].first : 0);
            i.WriteHtonU16(present ? m_ltmConfigIdMapping[j].second : 0);
        }
    }
}

uint32_t
NrEpcXnHandoverRequestHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_headerLength = 0;
    m_numberOfIes = 0;

    i.ReadNtohU16();
    i.ReadU8();
    i.ReadU8();
    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_headerLength += HANDOVER_REQUEST_OLD_ID_IE_LENGTH;
    m_numberOfIes++;

    i.ReadNtohU16();
    i.ReadU8();
    i.ReadU8();
    m_cause = i.ReadU8();
    m_headerLength += HANDOVER_REQUEST_CAUSE_IE_LENGTH;
    m_numberOfIes++;

    i.ReadNtohU16();
    i.ReadU8();
    i.ReadU8();
    i.ReadNtohU32();
    m_targetCellId = i.ReadNtohU32() >> TARGET_CELL_ID_SHIFT;
    m_headerLength += HANDOVER_REQUEST_TARGET_CELL_IE_LENGTH;
    m_numberOfIes++;

    i.ReadNtohU16();
    i.ReadU8();
    m_mmeUeS1apId = i.ReadNtohU32();
    m_ueAggregateMaxBitRateDownlink = i.ReadNtohU64();
    m_ueAggregateMaxBitRateUplink = i.ReadNtohU64();
    const uint32_t bearerCount = i.ReadNtohU32();
    m_haveChoInformationRequest = (bearerCount & BEARER_COUNT_CHO_FLAG) != 0;
    m_haveLtmInformation = (bearerCount & BEARER_COUNT_LTM_FLAG) != 0;
    int sz = bearerCount & BEARER_COUNT_MASK;
    m_headerLength += HANDOVER_REQUEST_UE_CONTEXT_IE_LENGTH;
    m_numberOfIes++;

    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::ErabToBeSetupItem erabItem;

        erabItem.erabId = i.ReadNtohU16();

        erabItem.erabLevelQosParameters = NrQosFlow((NrQosFlow::FiveQi)i.ReadNtohU16());
        erabItem.erabLevelQosParameters.gbrQosInfo.gbrDl = i.ReadNtohU64();
        erabItem.erabLevelQosParameters.gbrQosInfo.gbrUl = i.ReadNtohU64();
        erabItem.erabLevelQosParameters.gbrQosInfo.mbrDl = i.ReadNtohU64();
        erabItem.erabLevelQosParameters.gbrQosInfo.mbrUl = i.ReadNtohU64();
        erabItem.erabLevelQosParameters.arp.priorityLevel = i.ReadU8();
        erabItem.erabLevelQosParameters.arp.preemptionCapability = i.ReadU8();
        erabItem.erabLevelQosParameters.arp.preemptionVulnerability = i.ReadU8();

        const uint8_t flags = i.ReadU8();
        erabItem.dlForwarding = (flags & ERAB_FLAG_DL_FORWARDING) != 0;
        erabItem.dapsRequest = (flags & ERAB_FLAG_DAPS_REQUEST) != 0;
        erabItem.transportLayerAddress = Ipv4Address(i.ReadNtohU32());
        erabItem.gtpTeid = i.ReadNtohU32();

        m_erabsToBeSetupList.push_back(erabItem);
        m_headerLength += ERAB_TO_BE_SETUP_ITEM_LENGTH;
    }

    if (m_haveChoInformationRequest)
    {
        i.ReadNtohU16();
        i.ReadU8();
        i.ReadU8();
        m_choTrigger = static_cast<NrEpcXnSap::ChoTrigger>(i.ReadU8());
        m_choTargetGnbUeXnapId = i.ReadNtohU16();
        m_choEstimatedArrivalProbability = i.ReadU8();
        m_headerLength += CHO_INFORMATION_REQUEST_LENGTH;
        m_numberOfIes++;
    }

    if (m_haveLtmInformation)
    {
        i.ReadNtohU16();
        i.ReadU8();
        i.ReadU8();
        m_ltmRequestedRnti = i.ReadNtohU16();
        const uint8_t nMappings = i.ReadU8();
        m_ltmConfigIdMapping.clear();
        for (uint32_t j = 0; j < LTM_MAX_MAPPINGS; j++)
        {
            const uint8_t configId = i.ReadU8();
            const uint16_t cellId = i.ReadNtohU16();
            if (j < nMappings)
            {
                m_ltmConfigIdMapping.emplace_back(configId, cellId);
            }
        }
        m_headerLength += LTM_INFORMATION_REQUEST_LENGTH;
        m_numberOfIes++;
    }

    return GetSerializedSize();
}

void
NrEpcXnHandoverRequestHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId = " << m_oldGnbUeXnapId;
    os << " Cause = " << m_cause;
    os << " TargetCellId = " << m_targetCellId;
    os << " MmeUeS1apId = " << m_mmeUeS1apId;
    os << " UeAggrMaxBitRateDownlink = " << m_ueAggregateMaxBitRateDownlink;
    os << " UeAggrMaxBitRateUplink = " << m_ueAggregateMaxBitRateUplink;
    os << " NumOfBearers = " << m_erabsToBeSetupList.size();
    if (m_haveChoInformationRequest)
    {
        os << " ChoTrigger = "
           << (m_choTrigger == NrEpcXnSap::ChoReplace ? "CHO-replace" : "CHO-initiation");
    }

    std::vector<NrEpcXnSap::ErabToBeSetupItem>::size_type sz = m_erabsToBeSetupList.size();
    if (sz > 0)
    {
        os << " [";
    }
    for (int j = 0; j < (int)sz; j++)
    {
        os << m_erabsToBeSetupList[j].erabId;
        if (j < (int)sz - 1)
        {
            os << ", ";
        }
        else
        {
            os << "]";
        }
    }
}

uint16_t
NrEpcXnHandoverRequestHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnHandoverRequestHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnHandoverRequestHeader::GetCause() const
{
    return m_cause;
}

void
NrEpcXnHandoverRequestHeader::SetCause(uint16_t cause)
{
    m_cause = cause;
}

uint16_t
NrEpcXnHandoverRequestHeader::GetTargetCellId() const
{
    return m_targetCellId;
}

void
NrEpcXnHandoverRequestHeader::SetTargetCellId(uint16_t targetCellId)
{
    m_targetCellId = targetCellId;
}

uint32_t
NrEpcXnHandoverRequestHeader::GetMmeUeS1apId() const
{
    return m_mmeUeS1apId;
}

void
NrEpcXnHandoverRequestHeader::SetMmeUeS1apId(uint32_t mmeUeS1apId)
{
    m_mmeUeS1apId = mmeUeS1apId;
}

std::vector<NrEpcXnSap::ErabToBeSetupItem>
NrEpcXnHandoverRequestHeader::GetBearers() const
{
    return m_erabsToBeSetupList;
}

void
NrEpcXnHandoverRequestHeader::SetBearers(std::vector<NrEpcXnSap::ErabToBeSetupItem> bearers)
{
    m_headerLength += ERAB_TO_BE_SETUP_ITEM_LENGTH * bearers.size();
    m_erabsToBeSetupList = bearers;
}

uint64_t
NrEpcXnHandoverRequestHeader::GetUeAggregateMaxBitRateDownlink() const
{
    return m_ueAggregateMaxBitRateDownlink;
}

void
NrEpcXnHandoverRequestHeader::SetUeAggregateMaxBitRateDownlink(uint64_t bitRate)
{
    m_ueAggregateMaxBitRateDownlink = bitRate;
}

uint64_t
NrEpcXnHandoverRequestHeader::GetUeAggregateMaxBitRateUplink() const
{
    return m_ueAggregateMaxBitRateUplink;
}

void
NrEpcXnHandoverRequestHeader::SetUeAggregateMaxBitRateUplink(uint64_t bitRate)
{
    m_ueAggregateMaxBitRateUplink = bitRate;
}

void
NrEpcXnHandoverRequestHeader::SetChoInformationRequest(NrEpcXnSap::ChoTrigger trigger,
                                                       uint16_t targetGnbUeXnapId,
                                                       uint8_t estimatedArrivalProbability)
{
    if (!m_haveChoInformationRequest)
    {
        m_haveChoInformationRequest = true;
        m_headerLength += CHO_INFORMATION_REQUEST_LENGTH;
        m_numberOfIes++;
    }
    m_choTrigger = trigger;
    m_choTargetGnbUeXnapId = targetGnbUeXnapId;
    m_choEstimatedArrivalProbability = estimatedArrivalProbability;
}

void
NrEpcXnHandoverRequestHeader::SetLtmInformation(
    uint16_t requestedRnti,
    const std::vector<std::pair<uint8_t, uint16_t>>& mapping)
{
    NS_ABORT_MSG_IF(mapping.size() > LTM_MAX_MAPPINGS, "more than maxnoofLTMCells LTM cells");
    m_ltmConfigIdMapping = mapping;
    if (!m_haveLtmInformation)
    {
        m_haveLtmInformation = true;
        m_headerLength += LTM_INFORMATION_REQUEST_LENGTH;
        m_numberOfIes++;
    }
    m_ltmRequestedRnti = requestedRnti;
}

bool
NrEpcXnHandoverRequestHeader::HasLtmInformation() const
{
    return m_haveLtmInformation;
}

uint16_t
NrEpcXnHandoverRequestHeader::GetLtmRequestedRnti() const
{
    return m_ltmRequestedRnti;
}

std::vector<std::pair<uint8_t, uint16_t>>
NrEpcXnHandoverRequestHeader::GetLtmConfigIdMapping() const
{
    return m_ltmConfigIdMapping;
}

bool
NrEpcXnHandoverRequestHeader::HasChoInformationRequest() const
{
    return m_haveChoInformationRequest;
}

NrEpcXnSap::ChoTrigger
NrEpcXnHandoverRequestHeader::GetChoTrigger() const
{
    return m_choTrigger;
}

uint16_t
NrEpcXnHandoverRequestHeader::GetChoTargetGnbUeXnapId() const
{
    return m_choTargetGnbUeXnapId;
}

uint8_t
NrEpcXnHandoverRequestHeader::GetChoEstimatedArrivalProbability() const
{
    return m_choEstimatedArrivalProbability;
}

uint32_t
NrEpcXnHandoverRequestHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnHandoverRequestHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

/////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnHandoverRequestAckHeader);

NrEpcXnHandoverRequestAckHeader::NrEpcXnHandoverRequestAckHeader()
    : m_numberOfIes(HANDOVER_REQUEST_ACK_IES),
      m_headerLength(HANDOVER_REQUEST_ACK_FIXED_LENGTH),
      m_oldGnbUeXnapId(0),
      m_newGnbUeXnapId(0)
{
}

NrEpcXnHandoverRequestAckHeader::~NrEpcXnHandoverRequestAckHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_erabsAdmittedList.clear();
    m_erabsNotAdmittedList.clear();
}

TypeId
NrEpcXnHandoverRequestAckHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnHandoverRequestAckHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnHandoverRequestAckHeader>();
    return tid;
}

TypeId
NrEpcXnHandoverRequestAckHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnHandoverRequestAckHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnHandoverRequestAckHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_oldGnbUeXnapId);
    i.WriteHtonU16(m_newGnbUeXnapId);

    std::vector<NrEpcXnSap::ErabAdmittedItem>::size_type sz = m_erabsAdmittedList.size();
    // number of admitted bearers; the most significant bit flags the optional Conditional
    // Handover Information Acknowledge IE
    i.WriteHtonU32(sz | (m_haveChoInformationAck ? BEARER_COUNT_CHO_FLAG : 0) |
                   (m_haveLtmInformation ? BEARER_COUNT_LTM_FLAG : 0));
    for (int j = 0; j < (int)sz; j++)
    {
        i.WriteHtonU16(m_erabsAdmittedList[j].erabId);
        i.WriteHtonU32(m_erabsAdmittedList[j].ulGtpTeid);
        i.WriteHtonU32(m_erabsAdmittedList[j].dlGtpTeid);
        i.WriteU8(m_erabsAdmittedList[j].dapsAccepted ? 1 : 0);
    }

    std::vector<NrEpcXnSap::ErabNotAdmittedItem>::size_type sz2 = m_erabsNotAdmittedList.size();
    i.WriteHtonU32(sz2);
    for (int j = 0; j < (int)sz2; j++)
    {
        i.WriteHtonU16(m_erabsNotAdmittedList[j].erabId);
        i.WriteHtonU16(m_erabsNotAdmittedList[j].cause);
    }

    if (m_haveChoInformationAck)
    {
        i.WriteHtonU16(ID_CHO_INFORMATION_ACK);
        i.WriteU8(IE_CRITICALITY_REJECT);
        i.WriteU8(CHO_INFORMATION_ACK_LENGTH - IE_HEADER_LENGTH);
        i.WriteHtonU16(m_choRequestedTargetCellId);
        i.WriteU8(m_choMaxPreparations);
    }

    if (m_haveLtmInformation)
    {
        i.WriteHtonU16(ID_LTM_HANDOVER_INFORMATION_REQUEST_ACKNOWLEDGE);
        i.WriteU8(IE_CRITICALITY_IGNORE);
        i.WriteU8(PREAMBLE_ID_LENGTH + NO_SECURITY_CHANGE_ID_LENGTH);
        // LTM CFRA Resource Information and LTM No Security Change ID
        i.WriteU8(m_ltmCfraPreambleId);
        i.WriteU8(m_ltmNoSecurityChangeId);
        i.WriteHtonU16(ID_EARLY_SYNC_INFORMATION_RESPONSE);
        i.WriteU8(IE_CRITICALITY_IGNORE);
        i.WriteU8(PREAMBLE_ID_LENGTH);
        i.WriteU8(m_ltmEarlySyncPreambleId);
    }
}

uint32_t
NrEpcXnHandoverRequestAckHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_headerLength = 0;
    m_numberOfIes = HANDOVER_REQUEST_ACK_IES;

    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_newGnbUeXnapId = i.ReadNtohU16();
    m_headerLength += 2 * UE_XNAP_ID_LENGTH;

    const uint32_t admittedCount = i.ReadNtohU32();
    m_haveChoInformationAck = (admittedCount & BEARER_COUNT_CHO_FLAG) != 0;
    m_haveLtmInformation = (admittedCount & BEARER_COUNT_LTM_FLAG) != 0;
    int sz = admittedCount & BEARER_COUNT_MASK;
    m_headerLength += LIST_SIZE32_LENGTH;

    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::ErabAdmittedItem erabItem;

        erabItem.erabId = i.ReadNtohU16();
        erabItem.ulGtpTeid = i.ReadNtohU32();
        erabItem.dlGtpTeid = i.ReadNtohU32();
        erabItem.dapsAccepted = i.ReadU8() != 0;

        m_erabsAdmittedList.push_back(erabItem);
        m_headerLength += HANDOVER_ERAB_ADMITTED_ITEM_LENGTH;
    }

    sz = i.ReadNtohU32();
    m_headerLength += LIST_SIZE32_LENGTH;

    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::ErabNotAdmittedItem erabItem;

        erabItem.erabId = i.ReadNtohU16();
        erabItem.cause = i.ReadNtohU16();

        m_erabsNotAdmittedList.push_back(erabItem);
        m_headerLength += ERAB_NOT_ADMITTED_ITEM_LENGTH;
    }

    if (m_haveChoInformationAck)
    {
        i.ReadNtohU16();
        i.ReadU8();
        i.ReadU8();
        m_choRequestedTargetCellId = i.ReadNtohU16();
        m_choMaxPreparations = i.ReadU8();
        m_headerLength += CHO_INFORMATION_ACK_LENGTH;
        m_numberOfIes++;
    }

    if (m_haveLtmInformation)
    {
        i.ReadNtohU16();
        i.ReadU8();
        i.ReadU8();
        m_ltmCfraPreambleId = i.ReadU8();
        m_ltmNoSecurityChangeId = i.ReadU8();
        i.ReadNtohU16();
        i.ReadU8();
        i.ReadU8();
        m_ltmEarlySyncPreambleId = i.ReadU8();
        m_headerLength += LTM_INFORMATION_ACK_LENGTH;
        m_numberOfIes += LTM_INFORMATION_ACK_IES;
    }

    return GetSerializedSize();
}

void
NrEpcXnHandoverRequestAckHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId=" << m_oldGnbUeXnapId;
    os << " NewGnbUeXnapId=" << m_newGnbUeXnapId;

    os << " AdmittedBearers=" << m_erabsAdmittedList.size();
    std::vector<NrEpcXnSap::ErabAdmittedItem>::size_type sz = m_erabsAdmittedList.size();
    if (sz > 0)
    {
        os << " [";
    }
    for (int j = 0; j < (int)sz; j++)
    {
        os << m_erabsAdmittedList[j].erabId;
        if (j < (int)sz - 1)
        {
            os << ", ";
        }
        else
        {
            os << "]";
        }
    }

    os << " NotAdmittedBearers=" << m_erabsNotAdmittedList.size();
    std::vector<NrEpcXnSap::ErabNotAdmittedItem>::size_type sz2 = m_erabsNotAdmittedList.size();
    if (sz2 > 0)
    {
        os << " [";
    }
    for (int j = 0; j < (int)sz2; j++)
    {
        os << m_erabsNotAdmittedList[j].erabId;
        if (j < (int)sz2 - 1)
        {
            os << ", ";
        }
        else
        {
            os << "]";
        }
    }
}

uint16_t
NrEpcXnHandoverRequestAckHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnHandoverRequestAckHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnHandoverRequestAckHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnHandoverRequestAckHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

std::vector<NrEpcXnSap::ErabAdmittedItem>
NrEpcXnHandoverRequestAckHeader::GetAdmittedBearers() const
{
    return m_erabsAdmittedList;
}

void
NrEpcXnHandoverRequestAckHeader::SetAdmittedBearers(
    std::vector<NrEpcXnSap::ErabAdmittedItem> bearers)
{
    m_headerLength += HANDOVER_ERAB_ADMITTED_ITEM_LENGTH * bearers.size();
    m_erabsAdmittedList = bearers;
}

std::vector<NrEpcXnSap::ErabNotAdmittedItem>
NrEpcXnHandoverRequestAckHeader::GetNotAdmittedBearers() const
{
    return m_erabsNotAdmittedList;
}

void
NrEpcXnHandoverRequestAckHeader::SetNotAdmittedBearers(
    std::vector<NrEpcXnSap::ErabNotAdmittedItem> bearers)
{
    m_headerLength += ERAB_NOT_ADMITTED_ITEM_LENGTH * bearers.size();
    m_erabsNotAdmittedList = bearers;
}

void
NrEpcXnHandoverRequestAckHeader::SetChoInformationAck(uint16_t requestedTargetCellId,
                                                      uint8_t maxChoPreparations)
{
    if (!m_haveChoInformationAck)
    {
        m_haveChoInformationAck = true;
        m_headerLength += CHO_INFORMATION_ACK_LENGTH;
        m_numberOfIes++;
    }
    m_choRequestedTargetCellId = requestedTargetCellId;
    m_choMaxPreparations = maxChoPreparations;
}

void
NrEpcXnHandoverRequestAckHeader::SetLtmInformation(uint8_t cfraPreambleId,
                                                   uint8_t earlySyncPreambleId,
                                                   uint8_t noSecurityChangeId)
{
    if (!m_haveLtmInformation)
    {
        m_haveLtmInformation = true;
        m_headerLength += LTM_INFORMATION_ACK_LENGTH;
        m_numberOfIes += LTM_INFORMATION_ACK_IES;
    }
    m_ltmNoSecurityChangeId = noSecurityChangeId;
    m_ltmCfraPreambleId = cfraPreambleId;
    m_ltmEarlySyncPreambleId = earlySyncPreambleId;
}

bool
NrEpcXnHandoverRequestAckHeader::HasLtmInformation() const
{
    return m_haveLtmInformation;
}

uint8_t
NrEpcXnHandoverRequestAckHeader::GetLtmNoSecurityChangeId() const
{
    return m_ltmNoSecurityChangeId;
}

uint8_t
NrEpcXnHandoverRequestAckHeader::GetLtmCfraPreambleId() const
{
    return m_ltmCfraPreambleId;
}

uint8_t
NrEpcXnHandoverRequestAckHeader::GetLtmEarlySyncPreambleId() const
{
    return m_ltmEarlySyncPreambleId;
}

bool
NrEpcXnHandoverRequestAckHeader::HasChoInformationAck() const
{
    return m_haveChoInformationAck;
}

uint16_t
NrEpcXnHandoverRequestAckHeader::GetChoRequestedTargetCellId() const
{
    return m_choRequestedTargetCellId;
}

uint8_t
NrEpcXnHandoverRequestAckHeader::GetChoMaxPreparations() const
{
    return m_choMaxPreparations;
}

uint32_t
NrEpcXnHandoverRequestAckHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnHandoverRequestAckHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

/////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnHandoverPreparationFailureHeader);

NrEpcXnHandoverPreparationFailureHeader::NrEpcXnHandoverPreparationFailureHeader()
    : m_numberOfIes(HANDOVER_PREPARATION_FAILURE_IES),
      m_headerLength(HANDOVER_PREPARATION_FAILURE_LENGTH),
      m_oldGnbUeXnapId(0),
      m_cause(0),
      m_criticalityDiagnostics(0)
{
}

NrEpcXnHandoverPreparationFailureHeader::~NrEpcXnHandoverPreparationFailureHeader()
{
}

TypeId
NrEpcXnHandoverPreparationFailureHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnHandoverPreparationFailureHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnHandoverPreparationFailureHeader>();
    return tid;
}

TypeId
NrEpcXnHandoverPreparationFailureHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnHandoverPreparationFailureHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnHandoverPreparationFailureHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_oldGnbUeXnapId);
    i.WriteHtonU16(m_cause);
    i.WriteHtonU16(m_criticalityDiagnostics);
}

uint32_t
NrEpcXnHandoverPreparationFailureHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_cause = i.ReadNtohU16();
    m_criticalityDiagnostics = i.ReadNtohU16();

    m_headerLength = HANDOVER_PREPARATION_FAILURE_LENGTH;
    m_numberOfIes = HANDOVER_PREPARATION_FAILURE_IES;

    return GetSerializedSize();
}

void
NrEpcXnHandoverPreparationFailureHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId = " << m_oldGnbUeXnapId;
    os << " Cause = " << m_cause;
    os << " CriticalityDiagnostics = " << m_criticalityDiagnostics;
}

uint16_t
NrEpcXnHandoverPreparationFailureHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnHandoverPreparationFailureHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnHandoverPreparationFailureHeader::GetCause() const
{
    return m_cause;
}

void
NrEpcXnHandoverPreparationFailureHeader::SetCause(uint16_t cause)
{
    m_cause = cause;
}

uint16_t
NrEpcXnHandoverPreparationFailureHeader::GetCriticalityDiagnostics() const
{
    return m_criticalityDiagnostics;
}

void
NrEpcXnHandoverPreparationFailureHeader::SetCriticalityDiagnostics(uint16_t criticalityDiagnostics)
{
    m_criticalityDiagnostics = criticalityDiagnostics;
}

uint32_t
NrEpcXnHandoverPreparationFailureHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnHandoverPreparationFailureHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

/////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnSnStatusTransferHeader);

NrEpcXnSnStatusTransferHeader::NrEpcXnSnStatusTransferHeader()
    : m_numberOfIes(SN_STATUS_TRANSFER_IES),
      m_headerLength(SN_STATUS_TRANSFER_FIXED_LENGTH),
      m_oldGnbUeXnapId(0),
      m_newGnbUeXnapId(0)
{
    m_erabsSubjectToStatusTransferList.clear();
}

NrEpcXnSnStatusTransferHeader::~NrEpcXnSnStatusTransferHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_erabsSubjectToStatusTransferList.clear();
}

TypeId
NrEpcXnSnStatusTransferHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnSnStatusTransferHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnSnStatusTransferHeader>();
    return tid;
}

TypeId
NrEpcXnSnStatusTransferHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnSnStatusTransferHeader::GetSerializedSize() const
{
    return m_headerLength;
}

/**
 * Serialized size of one DRBs Subject To Status Transfer item.
 *
 * @param item the item
 * @return the size in octets
 */
static uint32_t
SnStatusItemSize(const NrEpcXnSap::ErabsSubjectToStatusTransferItem& item)
{
    // The bitmap takes one octet for every eight bits, the last one padded
    return SN_STATUS_ITEM_FIXED_LENGTH + (item.receiveStatusOfUlPdcpSdus.size() + 7) / 8;
}

void
NrEpcXnSnStatusTransferHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_oldGnbUeXnapId);
    i.WriteHtonU16(m_newGnbUeXnapId);
    i.WriteHtonU16(m_erabsSubjectToStatusTransferList.size());

    for (const auto& item : m_erabsSubjectToStatusTransferList)
    {
        i.WriteHtonU16(item.erabId);
        i.WriteU8(item.pdcpSnLength);

        const uint32_t nBits = item.receiveStatusOfUlPdcpSdus.size();
        i.WriteHtonU32(nBits);
        for (uint32_t byte = 0; byte < (nBits + 7) / 8; byte++)
        {
            uint8_t value = 0;
            for (uint32_t bit = 0; bit < 8 && 8 * byte + bit < nBits; bit++)
            {
                if (item.receiveStatusOfUlPdcpSdus[8 * byte + bit])
                {
                    value |= static_cast<uint8_t>(1U << bit);
                }
            }
            i.WriteU8(value);
        }

        i.WriteHtonU32(item.ulPdcpSn);
        i.WriteHtonU32(item.ulHfn);
        i.WriteHtonU32(item.dlPdcpSn);
        i.WriteHtonU32(item.dlHfn);
    }
}

uint32_t
NrEpcXnSnStatusTransferHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_newGnbUeXnapId = i.ReadNtohU16();
    int sz = i.ReadNtohU16();

    m_numberOfIes = SN_STATUS_TRANSFER_IES;
    m_headerLength = SN_STATUS_TRANSFER_FIXED_LENGTH;
    m_erabsSubjectToStatusTransferList.clear();

    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::ErabsSubjectToStatusTransferItem item;
        item.erabId = i.ReadNtohU16();
        item.pdcpSnLength = i.ReadU8();

        const uint32_t nBits = i.ReadNtohU32();
        item.receiveStatusOfUlPdcpSdus.resize(nBits);
        for (uint32_t byte = 0; byte < (nBits + 7) / 8; byte++)
        {
            const uint8_t value = i.ReadU8();
            for (uint32_t bit = 0; bit < 8 && 8 * byte + bit < nBits; bit++)
            {
                item.receiveStatusOfUlPdcpSdus[8 * byte + bit] = ((value >> bit) & 1) != 0;
            }
        }

        item.ulPdcpSn = i.ReadNtohU32();
        item.ulHfn = i.ReadNtohU32();
        item.dlPdcpSn = i.ReadNtohU32();
        item.dlHfn = i.ReadNtohU32();

        m_headerLength += SnStatusItemSize(item);
        m_erabsSubjectToStatusTransferList.push_back(item);
    }

    return GetSerializedSize();
}

void
NrEpcXnSnStatusTransferHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId = " << m_oldGnbUeXnapId;
    os << " NewGnbUeXnapId = " << m_newGnbUeXnapId;
    os << " ErabsSubjectToStatusTransferList size = " << m_erabsSubjectToStatusTransferList.size();

    std::vector<NrEpcXnSap::ErabsSubjectToStatusTransferItem>::size_type sz =
        m_erabsSubjectToStatusTransferList.size();
    if (sz > 0)
    {
        os << " [";
    }
    for (int j = 0; j < (int)sz; j++)
    {
        os << m_erabsSubjectToStatusTransferList[j].erabId;
        if (j < (int)sz - 1)
        {
            os << ", ";
        }
        else
        {
            os << "]";
        }
    }
}

uint16_t
NrEpcXnSnStatusTransferHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnSnStatusTransferHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnSnStatusTransferHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnSnStatusTransferHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

std::vector<NrEpcXnSap::ErabsSubjectToStatusTransferItem>
NrEpcXnSnStatusTransferHeader::GetErabsSubjectToStatusTransferList() const
{
    return m_erabsSubjectToStatusTransferList;
}

void
NrEpcXnSnStatusTransferHeader::SetErabsSubjectToStatusTransferList(
    std::vector<NrEpcXnSap::ErabsSubjectToStatusTransferItem> erabs)
{
    m_headerLength = SN_STATUS_TRANSFER_FIXED_LENGTH;
    for (const auto& item : erabs)
    {
        NS_ABORT_MSG_IF(item.pdcpSnLength != 12 && item.pdcpSnLength != 18,
                        "PDCP SN length must be 12 or 18 bits, got " << +item.pdcpSnLength);
        const uint32_t maxBits = item.pdcpSnLength == 12 ? NrEpcXnSap::m_maxRxStatusBits12
                                                         : NrEpcXnSap::m_maxRxStatusBits18;
        NS_ABORT_MSG_IF(item.receiveStatusOfUlPdcpSdus.size() > maxBits,
                        "Receive Status Of UL PDCP SDUs longer than " << maxBits << " bits");
        const uint32_t snModulus = 1U << item.pdcpSnLength;
        const uint32_t hfnModulus = 1U << (32 - item.pdcpSnLength);
        NS_ABORT_MSG_IF(item.ulPdcpSn >= snModulus || item.dlPdcpSn >= snModulus,
                        "PDCP SN does not fit in " << +item.pdcpSnLength << " bits");
        NS_ABORT_MSG_IF(item.ulHfn >= hfnModulus || item.dlHfn >= hfnModulus,
                        "HFN does not fit in " << 32 - item.pdcpSnLength << " bits");
        m_headerLength += SnStatusItemSize(item);
    }
    m_erabsSubjectToStatusTransferList = erabs;
}

uint32_t
NrEpcXnSnStatusTransferHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnSnStatusTransferHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

/////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnUeContextReleaseHeader);

NrEpcXnUeContextReleaseHeader::NrEpcXnUeContextReleaseHeader()
    : m_numberOfIes(UE_CONTEXT_RELEASE_IES),
      m_headerLength(UE_CONTEXT_RELEASE_LENGTH),
      m_oldGnbUeXnapId(0),
      m_newGnbUeXnapId(0)
{
}

NrEpcXnUeContextReleaseHeader::~NrEpcXnUeContextReleaseHeader()
{
}

TypeId
NrEpcXnUeContextReleaseHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnUeContextReleaseHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnUeContextReleaseHeader>();
    return tid;
}

TypeId
NrEpcXnUeContextReleaseHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnUeContextReleaseHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnUeContextReleaseHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_oldGnbUeXnapId);
    i.WriteHtonU16(m_newGnbUeXnapId);
}

uint32_t
NrEpcXnUeContextReleaseHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_newGnbUeXnapId = i.ReadNtohU16();
    m_numberOfIes = UE_CONTEXT_RELEASE_IES;
    m_headerLength = UE_CONTEXT_RELEASE_LENGTH;

    return GetSerializedSize();
}

void
NrEpcXnUeContextReleaseHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId=" << m_oldGnbUeXnapId;
    os << " NewGnbUeXnapId=" << m_newGnbUeXnapId;
}

uint16_t
NrEpcXnUeContextReleaseHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnUeContextReleaseHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnUeContextReleaseHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnUeContextReleaseHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

uint32_t
NrEpcXnUeContextReleaseHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnUeContextReleaseHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

/////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnSnAdditionRequestHeader);

NrEpcXnSnAdditionRequestHeader::NrEpcXnSnAdditionRequestHeader()
    : m_numberOfIes(SN_ADDITION_REQUEST_IES),
      m_headerLength(SN_ADDITION_REQUEST_FIXED_LENGTH),
      m_mnGnbUeXnapId(0),
      m_snCellId(0),
      m_imsi(0)
{
}

NrEpcXnSnAdditionRequestHeader::~NrEpcXnSnAdditionRequestHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_snCellId = 0;
    m_imsi = 0;
    m_erabsToBeSetupList.clear();
}

TypeId
NrEpcXnSnAdditionRequestHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnSnAdditionRequestHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnSnAdditionRequestHeader>();
    return tid;
}

TypeId
NrEpcXnSnAdditionRequestHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnSnAdditionRequestHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnSnAdditionRequestHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_mnGnbUeXnapId);
    i.WriteHtonU16(m_snCellId);
    i.WriteHtonU64(m_imsi);

    std::vector<NrEpcXnSap::ErabToBeSetupItem>::size_type sz = m_erabsToBeSetupList.size();
    i.WriteHtonU32(sz);
    for (int j = 0; j < (int)sz; j++)
    {
        i.WriteHtonU16(m_erabsToBeSetupList[j].erabId);
    }
}

uint32_t
NrEpcXnSnAdditionRequestHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_headerLength = 0;
    m_numberOfIes = SN_ADDITION_REQUEST_IES;

    m_mnGnbUeXnapId = i.ReadNtohU16();
    m_snCellId = i.ReadNtohU16();
    m_imsi = i.ReadNtohU64();
    m_headerLength += UE_XNAP_ID_LENGTH + CELL_ID_LENGTH + IMSI_LENGTH;

    int sz = i.ReadNtohU32();
    m_headerLength += LIST_SIZE32_LENGTH;

    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::ErabToBeSetupItem erabItem;
        erabItem.erabId = i.ReadNtohU16();
        m_erabsToBeSetupList.push_back(erabItem);
        m_headerLength += ERAB_ID_LENGTH;
    }

    return GetSerializedSize();
}

void
NrEpcXnSnAdditionRequestHeader::Print(std::ostream& os) const
{
    os << "MnGnbUeXnapId=" << m_mnGnbUeXnapId;
    os << " SnCellId=" << m_snCellId;
    os << " Imsi=" << m_imsi;
    os << " Bearers=" << m_erabsToBeSetupList.size();
}

uint16_t
NrEpcXnSnAdditionRequestHeader::GetMnGnbUeXnapId() const
{
    return m_mnGnbUeXnapId;
}

void
NrEpcXnSnAdditionRequestHeader::SetMnGnbUeXnapId(uint16_t xnapId)
{
    m_mnGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnSnAdditionRequestHeader::GetSnCellId() const
{
    return m_snCellId;
}

void
NrEpcXnSnAdditionRequestHeader::SetSnCellId(uint16_t cellId)
{
    m_snCellId = cellId;
}

uint64_t
NrEpcXnSnAdditionRequestHeader::GetImsi() const
{
    return m_imsi;
}

void
NrEpcXnSnAdditionRequestHeader::SetImsi(uint64_t imsi)
{
    m_imsi = imsi;
}

std::vector<NrEpcXnSap::ErabToBeSetupItem>
NrEpcXnSnAdditionRequestHeader::GetBearers() const
{
    return m_erabsToBeSetupList;
}

void
NrEpcXnSnAdditionRequestHeader::SetBearers(std::vector<NrEpcXnSap::ErabToBeSetupItem> bearers)
{
    m_headerLength += ERAB_ID_LENGTH * bearers.size();
    m_erabsToBeSetupList = bearers;
}

uint32_t
NrEpcXnSnAdditionRequestHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnSnAdditionRequestHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

/////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnSnAdditionRequestAckHeader);

NrEpcXnSnAdditionRequestAckHeader::NrEpcXnSnAdditionRequestAckHeader()
    : m_numberOfIes(SN_ADDITION_REQUEST_ACK_IES),
      m_headerLength(SN_ADDITION_REQUEST_ACK_FIXED_LENGTH),
      m_mnGnbUeXnapId(0),
      m_snGnbUeXnapId(0),
      m_snRnti(0)
{
}

NrEpcXnSnAdditionRequestAckHeader::~NrEpcXnSnAdditionRequestAckHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_snRnti = 0;
    m_erabsAdmittedList.clear();
}

TypeId
NrEpcXnSnAdditionRequestAckHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnSnAdditionRequestAckHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnSnAdditionRequestAckHeader>();
    return tid;
}

TypeId
NrEpcXnSnAdditionRequestAckHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnSnAdditionRequestAckHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnSnAdditionRequestAckHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_mnGnbUeXnapId);
    i.WriteHtonU16(m_snGnbUeXnapId);
    i.WriteHtonU16(m_snRnti);

    std::vector<NrEpcXnSap::ErabAdmittedItem>::size_type sz = m_erabsAdmittedList.size();
    i.WriteHtonU32(sz);
    for (int j = 0; j < (int)sz; j++)
    {
        i.WriteHtonU16(m_erabsAdmittedList[j].erabId);
        i.WriteHtonU32(m_erabsAdmittedList[j].ulGtpTeid);
        i.WriteHtonU32(m_erabsAdmittedList[j].dlGtpTeid);
    }
}

uint32_t
NrEpcXnSnAdditionRequestAckHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_headerLength = 0;
    m_numberOfIes = SN_ADDITION_REQUEST_ACK_IES;

    m_mnGnbUeXnapId = i.ReadNtohU16();
    m_snGnbUeXnapId = i.ReadNtohU16();
    m_snRnti = i.ReadNtohU16();
    m_headerLength += 3 * UE_XNAP_ID_LENGTH;

    int sz = i.ReadNtohU32();
    m_headerLength += LIST_SIZE32_LENGTH;

    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::ErabAdmittedItem erabItem;
        erabItem.erabId = i.ReadNtohU16();
        erabItem.ulGtpTeid = i.ReadNtohU32();
        erabItem.dlGtpTeid = i.ReadNtohU32();
        m_erabsAdmittedList.push_back(erabItem);
        m_headerLength += ERAB_ADMITTED_ITEM_LENGTH;
    }

    return GetSerializedSize();
}

void
NrEpcXnSnAdditionRequestAckHeader::Print(std::ostream& os) const
{
    os << "MnGnbUeXnapId=" << m_mnGnbUeXnapId;
    os << " SnGnbUeXnapId=" << m_snGnbUeXnapId;
    os << " SnRnti=" << m_snRnti;
    os << " AdmittedBearers=" << m_erabsAdmittedList.size();
}

uint16_t
NrEpcXnSnAdditionRequestAckHeader::GetMnGnbUeXnapId() const
{
    return m_mnGnbUeXnapId;
}

void
NrEpcXnSnAdditionRequestAckHeader::SetMnGnbUeXnapId(uint16_t xnapId)
{
    m_mnGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnSnAdditionRequestAckHeader::GetSnGnbUeXnapId() const
{
    return m_snGnbUeXnapId;
}

void
NrEpcXnSnAdditionRequestAckHeader::SetSnGnbUeXnapId(uint16_t xnapId)
{
    m_snGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnSnAdditionRequestAckHeader::GetSnRnti() const
{
    return m_snRnti;
}

void
NrEpcXnSnAdditionRequestAckHeader::SetSnRnti(uint16_t rnti)
{
    m_snRnti = rnti;
}

std::vector<NrEpcXnSap::ErabAdmittedItem>
NrEpcXnSnAdditionRequestAckHeader::GetAdmittedBearers() const
{
    return m_erabsAdmittedList;
}

void
NrEpcXnSnAdditionRequestAckHeader::SetAdmittedBearers(
    std::vector<NrEpcXnSap::ErabAdmittedItem> bearers)
{
    m_headerLength += ERAB_ADMITTED_ITEM_LENGTH * bearers.size();
    m_erabsAdmittedList = bearers;
}

uint32_t
NrEpcXnSnAdditionRequestAckHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnSnAdditionRequestAckHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

/////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnLoadInformationHeader);

NrEpcXnLoadInformationHeader::NrEpcXnLoadInformationHeader()
    : m_numberOfIes(LOAD_INFORMATION_IES),
      m_headerLength(LOAD_INFORMATION_FIXED_LENGTH)
{
    m_cellInformationList.clear();
}

NrEpcXnLoadInformationHeader::~NrEpcXnLoadInformationHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_cellInformationList.clear();
}

TypeId
NrEpcXnLoadInformationHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnLoadInformationHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnLoadInformationHeader>();
    return tid;
}

TypeId
NrEpcXnLoadInformationHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnLoadInformationHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnLoadInformationHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(ID_CELL_INFORMATION);
    i.WriteU8(IE_CRITICALITY_IGNORE);
    i.WriteU8(CELL_INFORMATION_VALUE_LENGTH);

    std::vector<NrEpcXnSap::CellInformationItem>::size_type sz = m_cellInformationList.size();
    i.WriteHtonU16(sz); // number of cellInformationItems

    for (int j = 0; j < (int)sz; j++)
    {
        i.WriteHtonU16(m_cellInformationList[j].sourceCellId);

        std::vector<NrEpcXnSap::UlInterferenceOverloadIndicationItem>::size_type sz2;
        sz2 = m_cellInformationList[j].ulInterferenceOverloadIndicationList.size();
        i.WriteHtonU16(sz2); // number of UlInterferenceOverloadIndicationItem

        for (int k = 0; k < (int)sz2; k++)
        {
            i.WriteU8(m_cellInformationList[j].ulInterferenceOverloadIndicationList[k]);
        }

        std::vector<NrEpcXnSap::UlHighInterferenceInformationItem>::size_type sz3;
        sz3 = m_cellInformationList[j].ulHighInterferenceInformationList.size();
        i.WriteHtonU16(sz3); // number of UlHighInterferenceInformationItem

        for (int k = 0; k < (int)sz3; k++)
        {
            i.WriteHtonU16(
                m_cellInformationList[j].ulHighInterferenceInformationList[k].targetCellId);

            std::vector<bool>::size_type sz4;
            sz4 = m_cellInformationList[j]
                      .ulHighInterferenceInformationList[k]
                      .ulHighInterferenceIndicationList.size();
            i.WriteHtonU16(sz4);

            for (int m = 0; m < (int)sz4; m++)
            {
                i.WriteU8(m_cellInformationList[j]
                              .ulHighInterferenceInformationList[k]
                              .ulHighInterferenceIndicationList[m]);
            }
        }

        std::vector<bool>::size_type sz5;
        sz5 = m_cellInformationList[j].relativeNarrowbandTxBand.rntpPerPrbList.size();
        i.WriteHtonU16(sz5);

        for (int k = 0; k < (int)sz5; k++)
        {
            i.WriteU8(m_cellInformationList[j].relativeNarrowbandTxBand.rntpPerPrbList[k]);
        }

        i.WriteHtonU16(m_cellInformationList[j].relativeNarrowbandTxBand.rntpThreshold);
        i.WriteHtonU16(m_cellInformationList[j].relativeNarrowbandTxBand.antennaPorts);
        i.WriteHtonU16(m_cellInformationList[j].relativeNarrowbandTxBand.pB);
        i.WriteHtonU16(m_cellInformationList[j].relativeNarrowbandTxBand.pdcchInterferenceImpact);
    }
}

uint32_t
NrEpcXnLoadInformationHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_headerLength = 0;
    m_numberOfIes = 0;

    i.ReadNtohU16();
    i.ReadU8();
    i.ReadU8();
    int sz = i.ReadNtohU16();
    m_headerLength += LOAD_INFORMATION_FIXED_LENGTH;
    m_numberOfIes++;

    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::CellInformationItem cellInfoItem;
        cellInfoItem.sourceCellId = i.ReadNtohU16();
        m_headerLength += CELL_ID_LENGTH;

        int sz2 = i.ReadNtohU16();
        m_headerLength += LIST_SIZE16_LENGTH;
        for (int k = 0; k < sz2; k++)
        {
            auto item = (NrEpcXnSap::UlInterferenceOverloadIndicationItem)i.ReadU8();
            cellInfoItem.ulInterferenceOverloadIndicationList.push_back(item);
        }
        m_headerLength += sz2;

        int sz3 = i.ReadNtohU16();
        m_headerLength += LIST_SIZE16_LENGTH;
        for (int k = 0; k < sz3; k++)
        {
            NrEpcXnSap::UlHighInterferenceInformationItem item;
            item.targetCellId = i.ReadNtohU16();
            m_headerLength += CELL_ID_LENGTH;

            int sz4 = i.ReadNtohU16();
            m_headerLength += LIST_SIZE16_LENGTH;
            for (int m = 0; m < sz4; m++)
            {
                item.ulHighInterferenceIndicationList.push_back(i.ReadU8());
            }
            m_headerLength += sz4;

            cellInfoItem.ulHighInterferenceInformationList.push_back(item);
        }

        int sz5 = i.ReadNtohU16();
        m_headerLength += LIST_SIZE16_LENGTH;
        for (int k = 0; k < sz5; k++)
        {
            cellInfoItem.relativeNarrowbandTxBand.rntpPerPrbList.push_back(i.ReadU8());
        }
        m_headerLength += sz5;

        cellInfoItem.relativeNarrowbandTxBand.rntpThreshold = i.ReadNtohU16();
        cellInfoItem.relativeNarrowbandTxBand.antennaPorts = i.ReadNtohU16();
        cellInfoItem.relativeNarrowbandTxBand.pB = i.ReadNtohU16();
        cellInfoItem.relativeNarrowbandTxBand.pdcchInterferenceImpact = i.ReadNtohU16();
        m_headerLength += RNTP_FIXED_LENGTH;

        m_cellInformationList.push_back(cellInfoItem);
    }

    return GetSerializedSize();
}

void
NrEpcXnLoadInformationHeader::Print(std::ostream& os) const
{
    os << "NumOfCellInformationItems=" << m_cellInformationList.size();
}

std::vector<NrEpcXnSap::CellInformationItem>
NrEpcXnLoadInformationHeader::GetCellInformationList() const
{
    return m_cellInformationList;
}

void
NrEpcXnLoadInformationHeader::SetCellInformationList(
    std::vector<NrEpcXnSap::CellInformationItem> cellInformationList)
{
    m_cellInformationList = cellInformationList;
    m_headerLength += LIST_SIZE16_LENGTH;

    std::vector<NrEpcXnSap::CellInformationItem>::size_type sz = m_cellInformationList.size();
    for (int j = 0; j < (int)sz; j++)
    {
        m_headerLength += CELL_ID_LENGTH;

        std::vector<NrEpcXnSap::UlInterferenceOverloadIndicationItem>::size_type sz2;
        sz2 = m_cellInformationList[j].ulInterferenceOverloadIndicationList.size();
        m_headerLength += LIST_SIZE16_LENGTH + sz2;

        std::vector<NrEpcXnSap::UlHighInterferenceInformationItem>::size_type sz3;
        sz3 = m_cellInformationList[j].ulHighInterferenceInformationList.size();
        m_headerLength += LIST_SIZE16_LENGTH;

        for (int k = 0; k < (int)sz3; k++)
        {
            std::vector<bool>::size_type sz4;
            sz4 = m_cellInformationList[j]
                      .ulHighInterferenceInformationList[k]
                      .ulHighInterferenceIndicationList.size();
            m_headerLength += CELL_ID_LENGTH + LIST_SIZE16_LENGTH + sz4;
        }

        std::vector<bool>::size_type sz5;
        sz5 = m_cellInformationList[j].relativeNarrowbandTxBand.rntpPerPrbList.size();
        m_headerLength += LIST_SIZE16_LENGTH + sz5 + RNTP_FIXED_LENGTH;
    }
}

uint32_t
NrEpcXnLoadInformationHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnLoadInformationHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnResourceStatusUpdateHeader);

NrEpcXnResourceStatusUpdateHeader::NrEpcXnResourceStatusUpdateHeader()
    : m_numberOfIes(RESOURCE_STATUS_UPDATE_IES),
      m_headerLength(RESOURCE_STATUS_UPDATE_FIXED_LENGTH),
      m_gnb1MeasurementId(0),
      m_gnb2MeasurementId(0)
{
    m_cellMeasurementResultList.clear();
}

NrEpcXnResourceStatusUpdateHeader::~NrEpcXnResourceStatusUpdateHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_cellMeasurementResultList.clear();
}

TypeId
NrEpcXnResourceStatusUpdateHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnResourceStatusUpdateHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnResourceStatusUpdateHeader>();
    return tid;
}

TypeId
NrEpcXnResourceStatusUpdateHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnResourceStatusUpdateHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnResourceStatusUpdateHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_gnb1MeasurementId);
    i.WriteHtonU16(m_gnb2MeasurementId);

    std::vector<NrEpcXnSap::CellMeasurementResultItem>::size_type sz =
        m_cellMeasurementResultList.size();
    i.WriteHtonU16(sz); // number of CellMeasurementResultItem

    for (int j = 0; j < (int)sz; j++)
    {
        NrEpcXnSap::CellMeasurementResultItem item = m_cellMeasurementResultList[j];

        i.WriteHtonU16(item.sourceCellId);
        i.WriteU8(item.dlHardwareLoadIndicator);
        i.WriteU8(item.ulHardwareLoadIndicator);
        i.WriteU8(item.dlS1TnlLoadIndicator);
        i.WriteU8(item.ulS1TnlLoadIndicator);

        i.WriteHtonU16(item.dlGbrPrbUsage);
        i.WriteHtonU16(item.ulGbrPrbUsage);
        i.WriteHtonU16(item.dlNonGbrPrbUsage);
        i.WriteHtonU16(item.ulNonGbrPrbUsage);
        i.WriteHtonU16(item.dlTotalPrbUsage);
        i.WriteHtonU16(item.ulTotalPrbUsage);

        i.WriteHtonU16(item.dlCompositeAvailableCapacity.cellCapacityClassValue);
        i.WriteHtonU16(item.dlCompositeAvailableCapacity.capacityValue);
        i.WriteHtonU16(item.ulCompositeAvailableCapacity.cellCapacityClassValue);
        i.WriteHtonU16(item.ulCompositeAvailableCapacity.capacityValue);
    }
}

uint32_t
NrEpcXnResourceStatusUpdateHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_gnb1MeasurementId = i.ReadNtohU16();
    m_gnb2MeasurementId = i.ReadNtohU16();

    int sz = i.ReadNtohU16();
    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::CellMeasurementResultItem item;

        item.sourceCellId = i.ReadNtohU16();
        item.dlHardwareLoadIndicator = (NrEpcXnSap::LoadIndicator)i.ReadU8();
        item.ulHardwareLoadIndicator = (NrEpcXnSap::LoadIndicator)i.ReadU8();
        item.dlS1TnlLoadIndicator = (NrEpcXnSap::LoadIndicator)i.ReadU8();
        item.ulS1TnlLoadIndicator = (NrEpcXnSap::LoadIndicator)i.ReadU8();

        item.dlGbrPrbUsage = i.ReadNtohU16();
        item.ulGbrPrbUsage = i.ReadNtohU16();
        item.dlNonGbrPrbUsage = i.ReadNtohU16();
        item.ulNonGbrPrbUsage = i.ReadNtohU16();
        item.dlTotalPrbUsage = i.ReadNtohU16();
        item.ulTotalPrbUsage = i.ReadNtohU16();

        item.dlCompositeAvailableCapacity.cellCapacityClassValue = i.ReadNtohU16();
        item.dlCompositeAvailableCapacity.capacityValue = i.ReadNtohU16();
        item.ulCompositeAvailableCapacity.cellCapacityClassValue = i.ReadNtohU16();
        item.ulCompositeAvailableCapacity.capacityValue = i.ReadNtohU16();

        m_cellMeasurementResultList.push_back(item);
    }

    m_headerLength = RESOURCE_STATUS_UPDATE_FIXED_LENGTH + sz * CELL_MEASUREMENT_RESULT_ITEM_LENGTH;
    m_numberOfIes = RESOURCE_STATUS_UPDATE_IES;

    return GetSerializedSize();
}

void
NrEpcXnResourceStatusUpdateHeader::Print(std::ostream& os) const
{
    os << "Gnb1MeasurementId = " << m_gnb1MeasurementId
       << " Gnb2MeasurementId = " << m_gnb2MeasurementId
       << " NumOfCellMeasurementResultItems = " << m_cellMeasurementResultList.size();
}

uint16_t
NrEpcXnResourceStatusUpdateHeader::GetGnb1MeasurementId() const
{
    return m_gnb1MeasurementId;
}

void
NrEpcXnResourceStatusUpdateHeader::SetGnb1MeasurementId(uint16_t gnb1MeasurementId)
{
    m_gnb1MeasurementId = gnb1MeasurementId;
}

uint16_t
NrEpcXnResourceStatusUpdateHeader::GetGnb2MeasurementId() const
{
    return m_gnb2MeasurementId;
}

void
NrEpcXnResourceStatusUpdateHeader::SetGnb2MeasurementId(uint16_t gnb2MeasurementId)
{
    m_gnb2MeasurementId = gnb2MeasurementId;
}

std::vector<NrEpcXnSap::CellMeasurementResultItem>
NrEpcXnResourceStatusUpdateHeader::GetCellMeasurementResultList() const
{
    return m_cellMeasurementResultList;
}

void
NrEpcXnResourceStatusUpdateHeader::SetCellMeasurementResultList(
    std::vector<NrEpcXnSap::CellMeasurementResultItem> cellMeasurementResultList)
{
    m_cellMeasurementResultList = cellMeasurementResultList;

    std::vector<NrEpcXnSap::CellMeasurementResultItem>::size_type sz =
        m_cellMeasurementResultList.size();
    m_headerLength += sz * CELL_MEASUREMENT_RESULT_ITEM_LENGTH;
}

uint32_t
NrEpcXnResourceStatusUpdateHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnResourceStatusUpdateHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnHandoverCancelHeader);

NrEpcXnHandoverCancelHeader::NrEpcXnHandoverCancelHeader()
    : m_numberOfIes(HANDOVER_CANCEL_IES),
      m_headerLength(HANDOVER_CANCEL_LENGTH),
      m_oldGnbUeXnapId(0),
      m_newGnbUeXnapId(0),
      m_cause(0)
{
}

NrEpcXnHandoverCancelHeader::~NrEpcXnHandoverCancelHeader()
{
}

TypeId
NrEpcXnHandoverCancelHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnHandoverCancelHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnHandoverCancelHeader>();
    return tid;
}

TypeId
NrEpcXnHandoverCancelHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnHandoverCancelHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnHandoverCancelHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_oldGnbUeXnapId);
    i.WriteHtonU16(m_newGnbUeXnapId);
    i.WriteHtonU16(m_cause);
}

uint32_t
NrEpcXnHandoverCancelHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_newGnbUeXnapId = i.ReadNtohU16();
    m_cause = i.ReadNtohU16();
    m_numberOfIes = HANDOVER_CANCEL_IES;
    m_headerLength = HANDOVER_CANCEL_LENGTH;

    return GetSerializedSize();
}

void
NrEpcXnHandoverCancelHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId=" << m_oldGnbUeXnapId;
    os << " NewGnbUeXnapId=" << m_newGnbUeXnapId;
    os << " Cause = " << m_cause;
}

uint16_t
NrEpcXnHandoverCancelHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnHandoverCancelHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnHandoverCancelHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnHandoverCancelHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnHandoverCancelHeader::GetCause() const
{
    return m_cause;
}

void
NrEpcXnHandoverCancelHeader::SetCause(uint16_t cause)
{
    m_cause = cause;
}

uint32_t
NrEpcXnHandoverCancelHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnHandoverCancelHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnHandoverSuccessHeader);

NrEpcXnHandoverSuccessHeader::NrEpcXnHandoverSuccessHeader()
    : m_oldGnbUeXnapId(0),
      m_newGnbUeXnapId(0),
      m_targetCellId(0)
{
}

NrEpcXnHandoverSuccessHeader::~NrEpcXnHandoverSuccessHeader()
{
}

TypeId
NrEpcXnHandoverSuccessHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnHandoverSuccessHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnHandoverSuccessHeader>();
    return tid;
}

TypeId
NrEpcXnHandoverSuccessHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnHandoverSuccessHeader::GetSerializedSize() const
{
    return HANDOVER_SUCCESS_LENGTH;
}

void
NrEpcXnHandoverSuccessHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_oldGnbUeXnapId);
    i.WriteHtonU16(m_newGnbUeXnapId);
    i.WriteHtonU16(m_targetCellId);
}

uint32_t
NrEpcXnHandoverSuccessHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_newGnbUeXnapId = i.ReadNtohU16();
    m_targetCellId = i.ReadNtohU16();

    return GetSerializedSize();
}

void
NrEpcXnHandoverSuccessHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId=" << m_oldGnbUeXnapId;
    os << " NewGnbUeXnapId=" << m_newGnbUeXnapId;
    os << " TargetCellId=" << m_targetCellId;
}

uint16_t
NrEpcXnHandoverSuccessHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnHandoverSuccessHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnHandoverSuccessHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnHandoverSuccessHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnHandoverSuccessHeader::GetTargetCellId() const
{
    return m_targetCellId;
}

void
NrEpcXnHandoverSuccessHeader::SetTargetCellId(uint16_t targetCellId)
{
    m_targetCellId = targetCellId;
}

uint32_t
NrEpcXnHandoverSuccessHeader::GetLengthOfIes() const
{
    return GetSerializedSize();
}

uint32_t
NrEpcXnHandoverSuccessHeader::GetNumberOfIes() const
{
    return HANDOVER_SUCCESS_IES;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnConditionalHandoverCancelHeader);

NrEpcXnConditionalHandoverCancelHeader::NrEpcXnConditionalHandoverCancelHeader()
    : m_oldGnbUeXnapId(0),
      m_newGnbUeXnapId(0),
      m_cause(0)
{
}

NrEpcXnConditionalHandoverCancelHeader::~NrEpcXnConditionalHandoverCancelHeader()
{
}

TypeId
NrEpcXnConditionalHandoverCancelHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnConditionalHandoverCancelHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnConditionalHandoverCancelHeader>();
    return tid;
}

TypeId
NrEpcXnConditionalHandoverCancelHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnConditionalHandoverCancelHeader::GetSerializedSize() const
{
    return CONDITIONAL_HANDOVER_CANCEL_FIXED_LENGTH +
           CELL_ID_LENGTH * m_candidateCellsToCancel.size();
}

void
NrEpcXnConditionalHandoverCancelHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_oldGnbUeXnapId);
    i.WriteHtonU16(m_newGnbUeXnapId);
    i.WriteHtonU16(m_cause);
    i.WriteU8(m_candidateCellsToCancel.size());
    for (uint16_t cellId : m_candidateCellsToCancel)
    {
        i.WriteHtonU16(cellId);
    }
}

uint32_t
NrEpcXnConditionalHandoverCancelHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_newGnbUeXnapId = i.ReadNtohU16();
    m_cause = i.ReadNtohU16();
    const uint8_t numCells = i.ReadU8();
    m_candidateCellsToCancel.clear();
    for (uint8_t j = 0; j < numCells; j++)
    {
        m_candidateCellsToCancel.push_back(i.ReadNtohU16());
    }

    return GetSerializedSize();
}

void
NrEpcXnConditionalHandoverCancelHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId=" << m_oldGnbUeXnapId;
    os << " NewGnbUeXnapId=" << m_newGnbUeXnapId;
    os << " Cause=" << m_cause;
    os << " CandidateCellsToCancel=" << m_candidateCellsToCancel.size();
}

uint16_t
NrEpcXnConditionalHandoverCancelHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnConditionalHandoverCancelHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnConditionalHandoverCancelHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnConditionalHandoverCancelHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnConditionalHandoverCancelHeader::GetCause() const
{
    return m_cause;
}

void
NrEpcXnConditionalHandoverCancelHeader::SetCause(uint16_t cause)
{
    m_cause = cause;
}

std::vector<uint16_t>
NrEpcXnConditionalHandoverCancelHeader::GetCandidateCellsToCancel() const
{
    return m_candidateCellsToCancel;
}

void
NrEpcXnConditionalHandoverCancelHeader::SetCandidateCellsToCancel(std::vector<uint16_t> cells)
{
    NS_ABORT_MSG_IF(cells.size() > 8, "at most maxnoofCHOcells (8) candidate cells");
    m_candidateCellsToCancel = cells;
}

uint32_t
NrEpcXnConditionalHandoverCancelHeader::GetLengthOfIes() const
{
    return GetSerializedSize();
}

uint32_t
NrEpcXnConditionalHandoverCancelHeader::GetNumberOfIes() const
{
    return CONDITIONAL_HANDOVER_CANCEL_IES + (m_candidateCellsToCancel.empty() ? 0 : 1);
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnEarlyStatusTransferHeader);

NrEpcXnEarlyStatusTransferHeader::NrEpcXnEarlyStatusTransferHeader()
    : m_oldGnbUeXnapId(0),
      m_newGnbUeXnapId(0)
{
}

NrEpcXnEarlyStatusTransferHeader::~NrEpcXnEarlyStatusTransferHeader()
{
}

TypeId
NrEpcXnEarlyStatusTransferHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnEarlyStatusTransferHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnEarlyStatusTransferHeader>();
    return tid;
}

TypeId
NrEpcXnEarlyStatusTransferHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnEarlyStatusTransferHeader::GetSerializedSize() const
{
    // the two UE XnAP IDs (4), the number of items (2), then per item the bearer id (2), the
    // PDCP SN length (1) and the FIRST DL COUNT value (PDCP SN and HFN, 4 octets each)
    return EARLY_STATUS_TRANSFER_FIXED_LENGTH + EARLY_STATUS_ITEM_LENGTH * m_drbs.size();
}

void
NrEpcXnEarlyStatusTransferHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_oldGnbUeXnapId);
    i.WriteHtonU16(m_newGnbUeXnapId);
    i.WriteHtonU16(m_drbs.size());
    for (const auto& item : m_drbs)
    {
        i.WriteHtonU16(item.erabId);
        i.WriteU8(item.pdcpSnLength);
        i.WriteHtonU32(item.firstDlPdcpSn);
        i.WriteHtonU32(item.firstDlHfn);
    }
}

uint32_t
NrEpcXnEarlyStatusTransferHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_newGnbUeXnapId = i.ReadNtohU16();
    const uint16_t sz = i.ReadNtohU16();
    m_drbs.clear();
    for (uint16_t j = 0; j < sz; j++)
    {
        NrEpcXnSap::DrbsSubjectToEarlyStatusTransferItem item;
        item.erabId = i.ReadNtohU16();
        item.pdcpSnLength = i.ReadU8();
        item.firstDlPdcpSn = i.ReadNtohU32();
        item.firstDlHfn = i.ReadNtohU32();
        m_drbs.push_back(item);
    }

    return GetSerializedSize();
}

void
NrEpcXnEarlyStatusTransferHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId=" << m_oldGnbUeXnapId;
    os << " NewGnbUeXnapId=" << m_newGnbUeXnapId;
    os << " DrbsSubjectToEarlyStatusTransferList size=" << m_drbs.size();
}

uint16_t
NrEpcXnEarlyStatusTransferHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnEarlyStatusTransferHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnEarlyStatusTransferHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnEarlyStatusTransferHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

std::vector<NrEpcXnSap::DrbsSubjectToEarlyStatusTransferItem>
NrEpcXnEarlyStatusTransferHeader::GetDrbsSubjectToEarlyStatusTransferList() const
{
    return m_drbs;
}

void
NrEpcXnEarlyStatusTransferHeader::SetDrbsSubjectToEarlyStatusTransferList(
    std::vector<NrEpcXnSap::DrbsSubjectToEarlyStatusTransferItem> drbs)
{
    m_drbs = drbs;
}

uint32_t
NrEpcXnEarlyStatusTransferHeader::GetLengthOfIes() const
{
    return GetSerializedSize();
}

uint32_t
NrEpcXnEarlyStatusTransferHeader::GetNumberOfIes() const
{
    return EARLY_STATUS_TRANSFER_IES;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnSetupRequestHeader);

NrEpcXnSetupRequestHeader::NrEpcXnSetupRequestHeader()
    : m_numberOfIes(XN_SETUP_IES),
      m_headerLength(XN_SETUP_FIXED_LENGTH),
      m_globalGnbId(0),
      m_plmnId(0)
{
    m_servedCells.clear();
}

NrEpcXnSetupRequestHeader::~NrEpcXnSetupRequestHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_servedCells.clear();
}

TypeId
NrEpcXnSetupRequestHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnSetupRequestHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnSetupRequestHeader>();
    return tid;
}

TypeId
NrEpcXnSetupRequestHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnSetupRequestHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnSetupRequestHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU32(m_globalGnbId);
    i.WriteHtonU32(m_plmnId);

    std::vector<NrEpcXnSap::ServedCellInfoItem>::size_type sz = m_servedCells.size();
    i.WriteHtonU16(sz); // number of served cells

    for (int j = 0; j < (int)sz; j++)
    {
        i.WriteHtonU32(m_servedCells[j].nrCgi);
        i.WriteHtonU16(m_servedCells[j].pci);
        i.WriteHtonU32(m_servedCells[j].tac);
        i.WriteHtonU32(m_servedCells[j].nrArfcnDl);
    }
}

uint32_t
NrEpcXnSetupRequestHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_globalGnbId = i.ReadNtohU32();
    m_plmnId = i.ReadNtohU32();
    int sz = i.ReadNtohU16();

    m_numberOfIes = XN_SETUP_IES;
    m_headerLength = XN_SETUP_FIXED_LENGTH + sz * SERVED_CELL_ITEM_LENGTH;

    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::ServedCellInfoItem item;
        item.nrCgi = i.ReadNtohU32();
        item.pci = i.ReadNtohU16();
        item.tac = i.ReadNtohU32();
        item.nrArfcnDl = i.ReadNtohU32();
        m_servedCells.push_back(item);
    }

    return GetSerializedSize();
}

void
NrEpcXnSetupRequestHeader::Print(std::ostream& os) const
{
    os << "GlobalGnbId = " << m_globalGnbId;
    os << " PlmnId = " << m_plmnId;
    os << " NumOfServedCells = " << m_servedCells.size();
}

uint32_t
NrEpcXnSetupRequestHeader::GetGlobalGnbId() const
{
    return m_globalGnbId;
}

void
NrEpcXnSetupRequestHeader::SetGlobalGnbId(uint32_t gnbId)
{
    m_globalGnbId = gnbId;
}

uint32_t
NrEpcXnSetupRequestHeader::GetPlmnId() const
{
    return m_plmnId;
}

void
NrEpcXnSetupRequestHeader::SetPlmnId(uint32_t plmnId)
{
    m_plmnId = plmnId;
}

std::vector<NrEpcXnSap::ServedCellInfoItem>
NrEpcXnSetupRequestHeader::GetServedCells() const
{
    return m_servedCells;
}

void
NrEpcXnSetupRequestHeader::SetServedCells(std::vector<NrEpcXnSap::ServedCellInfoItem> servedCells)
{
    m_headerLength += SERVED_CELL_ITEM_LENGTH * servedCells.size();
    m_servedCells = servedCells;
}

uint32_t
NrEpcXnSetupRequestHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnSetupRequestHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnSetupResponseHeader);

NrEpcXnSetupResponseHeader::NrEpcXnSetupResponseHeader()
    : m_numberOfIes(XN_SETUP_IES),
      m_headerLength(XN_SETUP_FIXED_LENGTH),
      m_globalGnbId(0),
      m_plmnId(0)
{
    m_servedCells.clear();
}

NrEpcXnSetupResponseHeader::~NrEpcXnSetupResponseHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_servedCells.clear();
}

TypeId
NrEpcXnSetupResponseHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnSetupResponseHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnSetupResponseHeader>();
    return tid;
}

TypeId
NrEpcXnSetupResponseHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnSetupResponseHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnSetupResponseHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU32(m_globalGnbId);
    i.WriteHtonU32(m_plmnId);

    std::vector<NrEpcXnSap::ServedCellInfoItem>::size_type sz = m_servedCells.size();
    i.WriteHtonU16(sz); // number of served cells

    for (int j = 0; j < (int)sz; j++)
    {
        i.WriteHtonU32(m_servedCells[j].nrCgi);
        i.WriteHtonU16(m_servedCells[j].pci);
        i.WriteHtonU32(m_servedCells[j].tac);
        i.WriteHtonU32(m_servedCells[j].nrArfcnDl);
    }
}

uint32_t
NrEpcXnSetupResponseHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_globalGnbId = i.ReadNtohU32();
    m_plmnId = i.ReadNtohU32();
    int sz = i.ReadNtohU16();

    m_numberOfIes = XN_SETUP_IES;
    m_headerLength = XN_SETUP_FIXED_LENGTH + sz * SERVED_CELL_ITEM_LENGTH;

    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::ServedCellInfoItem item;
        item.nrCgi = i.ReadNtohU32();
        item.pci = i.ReadNtohU16();
        item.tac = i.ReadNtohU32();
        item.nrArfcnDl = i.ReadNtohU32();
        m_servedCells.push_back(item);
    }

    return GetSerializedSize();
}

void
NrEpcXnSetupResponseHeader::Print(std::ostream& os) const
{
    os << "GlobalGnbId = " << m_globalGnbId;
    os << " PlmnId = " << m_plmnId;
    os << " NumOfServedCells = " << m_servedCells.size();
}

uint32_t
NrEpcXnSetupResponseHeader::GetGlobalGnbId() const
{
    return m_globalGnbId;
}

void
NrEpcXnSetupResponseHeader::SetGlobalGnbId(uint32_t gnbId)
{
    m_globalGnbId = gnbId;
}

uint32_t
NrEpcXnSetupResponseHeader::GetPlmnId() const
{
    return m_plmnId;
}

void
NrEpcXnSetupResponseHeader::SetPlmnId(uint32_t plmnId)
{
    m_plmnId = plmnId;
}

std::vector<NrEpcXnSap::ServedCellInfoItem>
NrEpcXnSetupResponseHeader::GetServedCells() const
{
    return m_servedCells;
}

void
NrEpcXnSetupResponseHeader::SetServedCells(std::vector<NrEpcXnSap::ServedCellInfoItem> servedCells)
{
    m_headerLength += SERVED_CELL_ITEM_LENGTH * servedCells.size();
    m_servedCells = servedCells;
}

uint32_t
NrEpcXnSetupResponseHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnSetupResponseHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnNgRanNodeConfigurationUpdateHeader);

NrEpcXnNgRanNodeConfigurationUpdateHeader::NrEpcXnNgRanNodeConfigurationUpdateHeader()
    : m_numberOfIes(CONFIGURATION_UPDATE_IES),
      m_headerLength(CONFIGURATION_UPDATE_FIXED_LENGTH),
      m_globalGnbId(0)
{
    m_servedCellsToAdd.clear();
    m_servedCellsToDelete.clear();
}

NrEpcXnNgRanNodeConfigurationUpdateHeader::~NrEpcXnNgRanNodeConfigurationUpdateHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_servedCellsToAdd.clear();
    m_servedCellsToDelete.clear();
}

TypeId
NrEpcXnNgRanNodeConfigurationUpdateHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnNgRanNodeConfigurationUpdateHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnNgRanNodeConfigurationUpdateHeader>();
    return tid;
}

TypeId
NrEpcXnNgRanNodeConfigurationUpdateHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnNgRanNodeConfigurationUpdateHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnNgRanNodeConfigurationUpdateHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU32(m_globalGnbId);

    std::vector<NrEpcXnSap::ServedCellInfoItem>::size_type szAdd = m_servedCellsToAdd.size();
    i.WriteHtonU16(szAdd); // number of served cells to add
    for (int j = 0; j < (int)szAdd; j++)
    {
        i.WriteHtonU32(m_servedCellsToAdd[j].nrCgi);
        i.WriteHtonU16(m_servedCellsToAdd[j].pci);
        i.WriteHtonU32(m_servedCellsToAdd[j].tac);
        i.WriteHtonU32(m_servedCellsToAdd[j].nrArfcnDl);
    }

    std::vector<uint32_t>::size_type szDel = m_servedCellsToDelete.size();
    i.WriteHtonU16(szDel); // number of served cells to delete
    for (int j = 0; j < (int)szDel; j++)
    {
        i.WriteHtonU32(m_servedCellsToDelete[j]);
    }
}

uint32_t
NrEpcXnNgRanNodeConfigurationUpdateHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_globalGnbId = i.ReadNtohU32();

    int szAdd = i.ReadNtohU16();
    for (int j = 0; j < szAdd; j++)
    {
        NrEpcXnSap::ServedCellInfoItem item;
        item.nrCgi = i.ReadNtohU32();
        item.pci = i.ReadNtohU16();
        item.tac = i.ReadNtohU32();
        item.nrArfcnDl = i.ReadNtohU32();
        m_servedCellsToAdd.push_back(item);
    }

    int szDel = i.ReadNtohU16();
    for (int j = 0; j < szDel; j++)
    {
        m_servedCellsToDelete.push_back(i.ReadNtohU32());
    }

    m_numberOfIes = CONFIGURATION_UPDATE_IES;
    m_headerLength =
        CONFIGURATION_UPDATE_FIXED_LENGTH + szAdd * SERVED_CELL_ITEM_LENGTH + szDel * NR_CGI_LENGTH;

    return GetSerializedSize();
}

void
NrEpcXnNgRanNodeConfigurationUpdateHeader::Print(std::ostream& os) const
{
    os << "GlobalGnbId = " << m_globalGnbId;
    os << " NumOfServedCellsToAdd = " << m_servedCellsToAdd.size();
    os << " NumOfServedCellsToDelete = " << m_servedCellsToDelete.size();
}

uint32_t
NrEpcXnNgRanNodeConfigurationUpdateHeader::GetGlobalGnbId() const
{
    return m_globalGnbId;
}

void
NrEpcXnNgRanNodeConfigurationUpdateHeader::SetGlobalGnbId(uint32_t gnbId)
{
    m_globalGnbId = gnbId;
}

std::vector<NrEpcXnSap::ServedCellInfoItem>
NrEpcXnNgRanNodeConfigurationUpdateHeader::GetServedCellsToAdd() const
{
    return m_servedCellsToAdd;
}

void
NrEpcXnNgRanNodeConfigurationUpdateHeader::SetServedCellsToAdd(
    std::vector<NrEpcXnSap::ServedCellInfoItem> servedCells)
{
    m_headerLength += SERVED_CELL_ITEM_LENGTH * servedCells.size();
    m_servedCellsToAdd = servedCells;
}

std::vector<uint32_t>
NrEpcXnNgRanNodeConfigurationUpdateHeader::GetServedCellsToDelete() const
{
    return m_servedCellsToDelete;
}

void
NrEpcXnNgRanNodeConfigurationUpdateHeader::SetServedCellsToDelete(std::vector<uint32_t> cgis)
{
    m_headerLength += NR_CGI_LENGTH * cgis.size();
    m_servedCellsToDelete = cgis;
}

uint32_t
NrEpcXnNgRanNodeConfigurationUpdateHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnNgRanNodeConfigurationUpdateHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader);

NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::
    NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader()
    : m_numberOfIes(CONFIGURATION_UPDATE_ACK_IES),
      m_headerLength(CONFIGURATION_UPDATE_ACK_LENGTH),
      m_globalGnbId(0),
      m_criticalityDiagnostics(0)
{
}

NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::
    ~NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
}

TypeId
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader>();
    return tid;
}

TypeId
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU32(m_globalGnbId);
    i.WriteHtonU16(m_criticalityDiagnostics);
}

uint32_t
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_globalGnbId = i.ReadNtohU32();
    m_criticalityDiagnostics = i.ReadNtohU16();

    m_numberOfIes = CONFIGURATION_UPDATE_ACK_IES;
    m_headerLength = CONFIGURATION_UPDATE_ACK_LENGTH;

    return GetSerializedSize();
}

void
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::Print(std::ostream& os) const
{
    os << "GlobalGnbId = " << m_globalGnbId;
    os << " CriticalityDiagnostics = " << m_criticalityDiagnostics;
}

uint32_t
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::GetGlobalGnbId() const
{
    return m_globalGnbId;
}

void
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::SetGlobalGnbId(uint32_t gnbId)
{
    m_globalGnbId = gnbId;
}

uint16_t
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::GetCriticalityDiagnostics() const
{
    return m_criticalityDiagnostics;
}

void
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::SetCriticalityDiagnostics(
    uint16_t criticalityDiagnostics)
{
    m_criticalityDiagnostics = criticalityDiagnostics;
}

uint32_t
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnResetRequestHeader);

NrEpcXnResetRequestHeader::NrEpcXnResetRequestHeader()
    : m_numberOfIes(RESET_REQUEST_IES),
      m_headerLength(RESET_REQUEST_LENGTH),
      m_cause(0),
      m_resetType(0)
{
}

NrEpcXnResetRequestHeader::~NrEpcXnResetRequestHeader()
{
}

TypeId
NrEpcXnResetRequestHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnResetRequestHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnResetRequestHeader>();
    return tid;
}

TypeId
NrEpcXnResetRequestHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnResetRequestHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnResetRequestHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_cause);
    i.WriteU8(m_resetType);
}

uint32_t
NrEpcXnResetRequestHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_cause = i.ReadNtohU16();
    m_resetType = i.ReadU8();

    m_numberOfIes = RESET_REQUEST_IES;
    m_headerLength = RESET_REQUEST_LENGTH;

    return GetSerializedSize();
}

void
NrEpcXnResetRequestHeader::Print(std::ostream& os) const
{
    os << "Cause = " << m_cause;
    os << " ResetType = " << (uint32_t)m_resetType;
}

uint16_t
NrEpcXnResetRequestHeader::GetCause() const
{
    return m_cause;
}

void
NrEpcXnResetRequestHeader::SetCause(uint16_t cause)
{
    m_cause = cause;
}

uint8_t
NrEpcXnResetRequestHeader::GetResetType() const
{
    return m_resetType;
}

void
NrEpcXnResetRequestHeader::SetResetType(uint8_t resetType)
{
    m_resetType = resetType;
}

uint32_t
NrEpcXnResetRequestHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnResetRequestHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnResetResponseHeader);

NrEpcXnResetResponseHeader::NrEpcXnResetResponseHeader()
    : m_numberOfIes(RESET_RESPONSE_IES),
      m_headerLength(RESET_RESPONSE_LENGTH),
      m_criticalityDiagnostics(0)
{
}

NrEpcXnResetResponseHeader::~NrEpcXnResetResponseHeader()
{
}

TypeId
NrEpcXnResetResponseHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnResetResponseHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnResetResponseHeader>();
    return tid;
}

TypeId
NrEpcXnResetResponseHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnResetResponseHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnResetResponseHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_criticalityDiagnostics);
}

uint32_t
NrEpcXnResetResponseHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_criticalityDiagnostics = i.ReadNtohU16();

    m_numberOfIes = RESET_RESPONSE_IES;
    m_headerLength = RESET_RESPONSE_LENGTH;

    return GetSerializedSize();
}

void
NrEpcXnResetResponseHeader::Print(std::ostream& os) const
{
    os << "CriticalityDiagnostics = " << m_criticalityDiagnostics;
}

uint16_t
NrEpcXnResetResponseHeader::GetCriticalityDiagnostics() const
{
    return m_criticalityDiagnostics;
}

void
NrEpcXnResetResponseHeader::SetCriticalityDiagnostics(uint16_t criticalityDiagnostics)
{
    m_criticalityDiagnostics = criticalityDiagnostics;
}

uint32_t
NrEpcXnResetResponseHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnResetResponseHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnErrorIndicationHeader);

NrEpcXnErrorIndicationHeader::NrEpcXnErrorIndicationHeader()
    : m_numberOfIes(ERROR_INDICATION_IES),
      m_headerLength(ERROR_INDICATION_LENGTH),
      m_oldGnbUeXnapId(0),
      m_newGnbUeXnapId(0),
      m_cause(0),
      m_criticalityDiagnostics(0)
{
}

NrEpcXnErrorIndicationHeader::~NrEpcXnErrorIndicationHeader()
{
}

TypeId
NrEpcXnErrorIndicationHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnErrorIndicationHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnErrorIndicationHeader>();
    return tid;
}

TypeId
NrEpcXnErrorIndicationHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnErrorIndicationHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnErrorIndicationHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_oldGnbUeXnapId);
    i.WriteHtonU16(m_newGnbUeXnapId);
    i.WriteHtonU16(m_cause);
    i.WriteHtonU16(m_criticalityDiagnostics);
}

uint32_t
NrEpcXnErrorIndicationHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_newGnbUeXnapId = i.ReadNtohU16();
    m_cause = i.ReadNtohU16();
    m_criticalityDiagnostics = i.ReadNtohU16();

    m_numberOfIes = ERROR_INDICATION_IES;
    m_headerLength = ERROR_INDICATION_LENGTH;

    return GetSerializedSize();
}

void
NrEpcXnErrorIndicationHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId = " << m_oldGnbUeXnapId;
    os << " NewGnbUeXnapId = " << m_newGnbUeXnapId;
    os << " Cause = " << m_cause;
    os << " CriticalityDiagnostics = " << m_criticalityDiagnostics;
}

uint16_t
NrEpcXnErrorIndicationHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnErrorIndicationHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnErrorIndicationHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnErrorIndicationHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnErrorIndicationHeader::GetCause() const
{
    return m_cause;
}

void
NrEpcXnErrorIndicationHeader::SetCause(uint16_t cause)
{
    m_cause = cause;
}

uint16_t
NrEpcXnErrorIndicationHeader::GetCriticalityDiagnostics() const
{
    return m_criticalityDiagnostics;
}

void
NrEpcXnErrorIndicationHeader::SetCriticalityDiagnostics(uint16_t criticalityDiagnostics)
{
    m_criticalityDiagnostics = criticalityDiagnostics;
}

uint32_t
NrEpcXnErrorIndicationHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnErrorIndicationHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnRetrieveUeContextRequestHeader);

NrEpcXnRetrieveUeContextRequestHeader::NrEpcXnRetrieveUeContextRequestHeader()
    : m_numberOfIes(RETRIEVE_UE_CONTEXT_REQUEST_IES),
      m_headerLength(RETRIEVE_UE_CONTEXT_REQUEST_LENGTH),
      m_newGnbUeXnapId(0),
      m_cRnti(0),
      m_sourceCellId(0),
      m_cause(0)
{
}

NrEpcXnRetrieveUeContextRequestHeader::~NrEpcXnRetrieveUeContextRequestHeader()
{
}

TypeId
NrEpcXnRetrieveUeContextRequestHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnRetrieveUeContextRequestHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnRetrieveUeContextRequestHeader>();
    return tid;
}

TypeId
NrEpcXnRetrieveUeContextRequestHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnRetrieveUeContextRequestHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnRetrieveUeContextRequestHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_newGnbUeXnapId);
    i.WriteHtonU16(m_cRnti);
    i.WriteHtonU32(m_sourceCellId);
    i.WriteHtonU16(m_cause);
    i.WriteHtonU16(m_integrityProtection);
}

uint32_t
NrEpcXnRetrieveUeContextRequestHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_newGnbUeXnapId = i.ReadNtohU16();
    m_cRnti = i.ReadNtohU16();
    m_sourceCellId = i.ReadNtohU32();
    m_cause = i.ReadNtohU16();
    m_integrityProtection = i.ReadNtohU16();

    m_numberOfIes = RETRIEVE_UE_CONTEXT_REQUEST_IES;
    m_headerLength = RETRIEVE_UE_CONTEXT_REQUEST_LENGTH;

    return GetSerializedSize();
}

void
NrEpcXnRetrieveUeContextRequestHeader::Print(std::ostream& os) const
{
    os << "NewGnbUeXnapId = " << m_newGnbUeXnapId;
    os << " CRnti = " << m_cRnti;
    os << " SourceCellId = " << m_sourceCellId;
    os << " Cause = " << m_cause;
}

uint16_t
NrEpcXnRetrieveUeContextRequestHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnRetrieveUeContextRequestHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnRetrieveUeContextRequestHeader::GetCRnti() const
{
    return m_cRnti;
}

void
NrEpcXnRetrieveUeContextRequestHeader::SetCRnti(uint16_t cRnti)
{
    m_cRnti = cRnti;
}

uint32_t
NrEpcXnRetrieveUeContextRequestHeader::GetSourceCellId() const
{
    return m_sourceCellId;
}

void
NrEpcXnRetrieveUeContextRequestHeader::SetSourceCellId(uint32_t sourceCellId)
{
    m_sourceCellId = sourceCellId;
}

uint16_t
NrEpcXnRetrieveUeContextRequestHeader::GetCause() const
{
    return m_cause;
}

void
NrEpcXnRetrieveUeContextRequestHeader::SetCause(uint16_t cause)
{
    m_cause = cause;
}

uint16_t
NrEpcXnRetrieveUeContextRequestHeader::GetIntegrityProtection() const
{
    return m_integrityProtection;
}

void
NrEpcXnRetrieveUeContextRequestHeader::SetIntegrityProtection(uint16_t integrityProtection)
{
    m_integrityProtection = integrityProtection;
}

uint32_t
NrEpcXnRetrieveUeContextRequestHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnRetrieveUeContextRequestHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnRetrieveUeContextResponseHeader);

NrEpcXnRetrieveUeContextResponseHeader::NrEpcXnRetrieveUeContextResponseHeader()
    : m_numberOfIes(RETRIEVE_UE_CONTEXT_RESPONSE_IES),
      m_headerLength(RETRIEVE_UE_CONTEXT_RESPONSE_FIXED_LENGTH),
      m_oldGnbUeXnapId(0),
      m_newGnbUeXnapId(0),
      m_targetCellId(0)
{
    m_erabsAdmittedList.clear();
}

NrEpcXnRetrieveUeContextResponseHeader::~NrEpcXnRetrieveUeContextResponseHeader()
{
    m_numberOfIes = 0;
    m_headerLength = 0;
    m_erabsAdmittedList.clear();
}

TypeId
NrEpcXnRetrieveUeContextResponseHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnRetrieveUeContextResponseHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnRetrieveUeContextResponseHeader>();
    return tid;
}

TypeId
NrEpcXnRetrieveUeContextResponseHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnRetrieveUeContextResponseHeader::GetSerializedSize() const
{
    return m_headerLength;
}

void
NrEpcXnRetrieveUeContextResponseHeader::Serialize(Buffer::Iterator start) const
{
    Buffer::Iterator i = start;

    i.WriteHtonU16(m_oldGnbUeXnapId);
    i.WriteHtonU16(m_newGnbUeXnapId);
    i.WriteHtonU32(m_targetCellId);

    std::vector<NrEpcXnSap::ErabAdmittedItem>::size_type sz = m_erabsAdmittedList.size();
    i.WriteHtonU32(sz);
    for (int j = 0; j < (int)sz; j++)
    {
        i.WriteHtonU16(m_erabsAdmittedList[j].erabId);
        i.WriteHtonU32(m_erabsAdmittedList[j].ulGtpTeid);
        i.WriteHtonU32(m_erabsAdmittedList[j].dlGtpTeid);
    }

    // UE Context Information - Retrieve UE Context Response
    i.WriteHtonU64(m_amfUeNgapId);
    i.WriteHtonU32(m_ueContextBearers.size());
    for (const auto& bearer : m_ueContextBearers)
    {
        i.WriteHtonU16(bearer.erabId);
        i.WriteHtonU16(bearer.erabLevelQosParameters.fiveQi);
        i.WriteHtonU64(bearer.erabLevelQosParameters.gbrQosInfo.gbrDl);
        i.WriteHtonU64(bearer.erabLevelQosParameters.gbrQosInfo.gbrUl);
        i.WriteHtonU64(bearer.erabLevelQosParameters.gbrQosInfo.mbrDl);
        i.WriteHtonU64(bearer.erabLevelQosParameters.gbrQosInfo.mbrUl);
        i.WriteU8(bearer.erabLevelQosParameters.arp.priorityLevel);
        i.WriteU8(bearer.erabLevelQosParameters.arp.preemptionCapability);
        i.WriteU8(bearer.erabLevelQosParameters.arp.preemptionVulnerability);
        i.WriteU8(bearer.dlForwarding ? ERAB_FLAG_DL_FORWARDING : 0);
        i.WriteHtonU32(bearer.transportLayerAddress.Get());
        i.WriteHtonU32(bearer.gtpTeid);
    }
}

uint32_t
NrEpcXnRetrieveUeContextResponseHeader::Deserialize(Buffer::Iterator start)
{
    Buffer::Iterator i = start;

    m_oldGnbUeXnapId = i.ReadNtohU16();
    m_newGnbUeXnapId = i.ReadNtohU16();
    m_targetCellId = i.ReadNtohU32();

    int sz = i.ReadNtohU32();
    for (int j = 0; j < sz; j++)
    {
        NrEpcXnSap::ErabAdmittedItem erabItem;
        erabItem.erabId = i.ReadNtohU16();
        erabItem.ulGtpTeid = i.ReadNtohU32();
        erabItem.dlGtpTeid = i.ReadNtohU32();
        m_erabsAdmittedList.push_back(erabItem);
    }

    m_amfUeNgapId = i.ReadNtohU64();
    const uint32_t nBearers = i.ReadNtohU32();
    m_ueContextBearers.clear();
    for (uint32_t j = 0; j < nBearers; j++)
    {
        NrEpcXnSap::ErabToBeSetupItem bearer;
        bearer.erabId = i.ReadNtohU16();
        bearer.erabLevelQosParameters = NrQosFlow(static_cast<NrQosFlow::FiveQi>(i.ReadNtohU16()));
        bearer.erabLevelQosParameters.gbrQosInfo.gbrDl = i.ReadNtohU64();
        bearer.erabLevelQosParameters.gbrQosInfo.gbrUl = i.ReadNtohU64();
        bearer.erabLevelQosParameters.gbrQosInfo.mbrDl = i.ReadNtohU64();
        bearer.erabLevelQosParameters.gbrQosInfo.mbrUl = i.ReadNtohU64();
        bearer.erabLevelQosParameters.arp.priorityLevel = i.ReadU8();
        bearer.erabLevelQosParameters.arp.preemptionCapability = i.ReadU8();
        bearer.erabLevelQosParameters.arp.preemptionVulnerability = i.ReadU8();
        bearer.dlForwarding = (i.ReadU8() & ERAB_FLAG_DL_FORWARDING) != 0;
        bearer.transportLayerAddress = Ipv4Address(i.ReadNtohU32());
        bearer.gtpTeid = i.ReadNtohU32();
        m_ueContextBearers.push_back(bearer);
    }

    m_numberOfIes = RETRIEVE_UE_CONTEXT_RESPONSE_IES;
    m_headerLength = RETRIEVE_UE_CONTEXT_RESPONSE_FIXED_LENGTH + sz * ERAB_ADMITTED_ITEM_LENGTH +
                     nBearers * ERAB_TO_BE_SETUP_ITEM_LENGTH;

    return GetSerializedSize();
}

void
NrEpcXnRetrieveUeContextResponseHeader::Print(std::ostream& os) const
{
    os << "OldGnbUeXnapId = " << m_oldGnbUeXnapId;
    os << " NewGnbUeXnapId = " << m_newGnbUeXnapId;
    os << " TargetCellId = " << m_targetCellId;
    os << " NumOfAdmittedBearers = " << m_erabsAdmittedList.size();
}

uint16_t
NrEpcXnRetrieveUeContextResponseHeader::GetOldGnbUeXnapId() const
{
    return m_oldGnbUeXnapId;
}

void
NrEpcXnRetrieveUeContextResponseHeader::SetOldGnbUeXnapId(uint16_t xnapId)
{
    m_oldGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnRetrieveUeContextResponseHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnRetrieveUeContextResponseHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

uint32_t
NrEpcXnRetrieveUeContextResponseHeader::GetTargetCellId() const
{
    return m_targetCellId;
}

void
NrEpcXnRetrieveUeContextResponseHeader::SetTargetCellId(uint32_t targetCellId)
{
    m_targetCellId = targetCellId;
}

std::vector<NrEpcXnSap::ErabAdmittedItem>
NrEpcXnRetrieveUeContextResponseHeader::GetAdmittedBearers() const
{
    return m_erabsAdmittedList;
}

void
NrEpcXnRetrieveUeContextResponseHeader::SetAdmittedBearers(
    std::vector<NrEpcXnSap::ErabAdmittedItem> bearers)
{
    m_headerLength += ERAB_ADMITTED_ITEM_LENGTH * bearers.size();
    m_erabsAdmittedList = bearers;
}

uint64_t
NrEpcXnRetrieveUeContextResponseHeader::GetAmfUeNgapId() const
{
    return m_amfUeNgapId;
}

void
NrEpcXnRetrieveUeContextResponseHeader::SetAmfUeNgapId(uint64_t amfUeNgapId)
{
    m_amfUeNgapId = amfUeNgapId;
}

std::vector<NrEpcXnSap::ErabToBeSetupItem>
NrEpcXnRetrieveUeContextResponseHeader::GetUeContextBearers() const
{
    return m_ueContextBearers;
}

void
NrEpcXnRetrieveUeContextResponseHeader::SetUeContextBearers(
    std::vector<NrEpcXnSap::ErabToBeSetupItem> bearers)
{
    m_headerLength += ERAB_TO_BE_SETUP_ITEM_LENGTH * bearers.size();
    m_ueContextBearers = bearers;
}

uint32_t
NrEpcXnRetrieveUeContextResponseHeader::GetLengthOfIes() const
{
    return m_headerLength;
}

uint32_t
NrEpcXnRetrieveUeContextResponseHeader::GetNumberOfIes() const
{
    return m_numberOfIes;
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnRetrieveUeContextFailureHeader);

TypeId
NrEpcXnRetrieveUeContextFailureHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnRetrieveUeContextFailureHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnRetrieveUeContextFailureHeader>();
    return tid;
}

TypeId
NrEpcXnRetrieveUeContextFailureHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnRetrieveUeContextFailureHeader::GetSerializedSize() const
{
    return RETRIEVE_UE_CONTEXT_FAILURE_LENGTH;
}

void
NrEpcXnRetrieveUeContextFailureHeader::Serialize(Buffer::Iterator start) const
{
    start.WriteHtonU16(m_newGnbUeXnapId);
    start.WriteHtonU16(m_cause);
}

uint32_t
NrEpcXnRetrieveUeContextFailureHeader::Deserialize(Buffer::Iterator start)
{
    m_newGnbUeXnapId = start.ReadNtohU16();
    m_cause = start.ReadNtohU16();
    return GetSerializedSize();
}

void
NrEpcXnRetrieveUeContextFailureHeader::Print(std::ostream& os) const
{
    os << "NewGnbUeXnapId = " << m_newGnbUeXnapId << " Cause = " << m_cause;
}

uint16_t
NrEpcXnRetrieveUeContextFailureHeader::GetNewGnbUeXnapId() const
{
    return m_newGnbUeXnapId;
}

void
NrEpcXnRetrieveUeContextFailureHeader::SetNewGnbUeXnapId(uint16_t xnapId)
{
    m_newGnbUeXnapId = xnapId;
}

uint16_t
NrEpcXnRetrieveUeContextFailureHeader::GetCause() const
{
    return m_cause;
}

void
NrEpcXnRetrieveUeContextFailureHeader::SetCause(uint16_t cause)
{
    m_cause = cause;
}

uint32_t
NrEpcXnRetrieveUeContextFailureHeader::GetLengthOfIes() const
{
    return GetSerializedSize();
}

uint32_t
NrEpcXnRetrieveUeContextFailureHeader::GetNumberOfIes() const
{
    return RETRIEVE_UE_CONTEXT_FAILURE_IES;
}

} // namespace ns3
