// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "nr-epc-xn-ltm-header.h"

#include "nr-epc-xn-header.h"

#include "ns3/abort.h"
#include "ns3/log.h"

#include <limits>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrEpcXnLtmHeader");

namespace
{

/// Position of the criticality in the octet that carries it in an IE
const uint32_t CRITICALITY_SHIFT = 6;
/// IE criticality reject, as encoded by NrEpcXn
const uint8_t CRITICALITY_REJECT = NrEpcXnHeader::Reject << CRITICALITY_SHIFT;
/// IE criticality ignore, as encoded by NrEpcXn
const uint8_t CRITICALITY_IGNORE = NrEpcXnHeader::Ignore << CRITICALITY_SHIFT;
/// Size, in octets, of the number of IEs that starts a message
const uint32_t IE_COUNT_LENGTH = 1;
/// Largest size, in octets, of the value of an IE: its length is encoded in 16 bits
const uint32_t IE_VALUE_LENGTH_MAX = std::numeric_limits<uint16_t>::max();

/**
 * Octet string under construction, written in network byte order.
 */
class ByteWriter
{
  public:
    /**
     * Append one octet.
     * @param v the value
     */
    void U8(uint8_t v)
    {
        m_bytes.push_back(v);
    }

    /**
     * Append a 16-bit value.
     * @param v the value
     */
    void U16(uint16_t v)
    {
        U8(v >> 8);
        U8(v & 0xff);
    }

    /**
     * Append a 32-bit value.
     * @param v the value
     */
    void U32(uint32_t v)
    {
        U16(v >> 16);
        U16(v & 0xffff);
    }

    /**
     * Append a 64-bit value.
     * @param v the value
     */
    void U64(uint64_t v)
    {
        U32(v >> 32);
        U32(v & 0xffffffff);
    }

    /**
     * Append the number of items of a list (2 octets).
     * @param n the number of items
     */
    void Count(std::size_t n)
    {
        NS_ABORT_MSG_IF(n > 0xffff, "List of " << n << " items cannot be encoded");
        U16(n);
    }

    /**
     * Append another octet string.
     * @param o the octet string to append
     */
    void Append(const ByteWriter& o)
    {
        m_bytes.insert(m_bytes.end(), o.m_bytes.begin(), o.m_bytes.end());
    }

    /**
     * Get the number of octets written.
     * @return the number of octets
     */
    uint32_t Size() const
    {
        return m_bytes.size();
    }

    /**
     * Copy the octets into a buffer.
     * @param i the position of the buffer to write at
     */
    void Write(Buffer::Iterator& i) const
    {
        i.Write(m_bytes.data(), m_bytes.size());
    }

  private:
    std::vector<uint8_t> m_bytes; //!< the octets
};

/**
 * Encoded message: the number of IEs followed by the IEs (ProtocolIE-ID, criticality, length
 * of the value, value).
 */
class IeWriter
{
  public:
    /**
     * Append an IE.
     * @param id the ProtocolIE-ID
     * @param criticality the encoded criticality of the IE
     * @param value the encoded value of the IE
     */
    void Add(uint16_t id, uint8_t criticality, const ByteWriter& value)
    {
        NS_ABORT_MSG_IF(value.Size() > IE_VALUE_LENGTH_MAX,
                        "IE " << id << " is too long to be encoded");
        m_ies.U16(id);
        m_ies.U8(criticality);
        m_ies.U16(value.Size());
        m_ies.Append(value);
        m_count++;
    }

    /**
     * Get the size of the encoded message.
     * @return the number of octets
     */
    uint32_t Size() const
    {
        return IE_COUNT_LENGTH + m_ies.Size();
    }

    /**
     * Get the number of IEs of the message.
     * @return the number of IEs
     */
    uint32_t Count() const
    {
        return m_count;
    }

    /**
     * Copy the encoded message into a buffer.
     * @param i the position of the buffer to write at
     */
    void Write(Buffer::Iterator i) const
    {
        i.WriteU8(m_count);
        m_ies.Write(i);
    }

  private:
    ByteWriter m_ies;   //!< the encoded IEs
    uint8_t m_count{0}; //!< the number of IEs
};

/**
 * Reader of a buffer that counts the octets it consumes.
 */
class ByteReader
{
  public:
    /**
     * Constructor.
     * @param i the position of the buffer to read from
     */
    ByteReader(Buffer::Iterator i)
        : m_i(i)
    {
    }

    /**
     * Read one octet.
     * @return the value
     */
    uint8_t U8()
    {
        m_read += sizeof(uint8_t);
        return m_i.ReadU8();
    }

    /**
     * Read a 16-bit value.
     * @return the value
     */
    uint16_t U16()
    {
        m_read += sizeof(uint16_t);
        return m_i.ReadNtohU16();
    }

    /**
     * Read a 32-bit value.
     * @return the value
     */
    uint32_t U32()
    {
        m_read += sizeof(uint32_t);
        return m_i.ReadNtohU32();
    }

    /**
     * Read a 64-bit value.
     * @return the value
     */
    uint64_t U64()
    {
        m_read += sizeof(uint64_t);
        return m_i.ReadNtohU64();
    }

    /**
     * Skip octets.
     * @param n the number of octets to skip
     */
    void Skip(uint32_t n)
    {
        m_read += n;
        m_i.Next(n);
    }

    /**
     * Get the number of octets consumed.
     * @return the number of octets
     */
    uint32_t Consumed() const
    {
        return m_read;
    }

  private:
    Buffer::Iterator m_i; //!< the reading position
    uint32_t m_read{0};   //!< the number of octets consumed
};

/**
 * Decode a message written by IeWriter. The value of each IE is handed to a callback, which
 * consumes it if it knows the ProtocolIE-ID. Whatever the callback leaves unread is skipped.
 *
 * @tparam F callable with the signature void(uint16_t id, ByteReader& r)
 * @param start the position of the buffer to read from
 * @param onIe the callback that decodes the value of an IE
 * @return the number of octets consumed
 */
template <typename F>
uint32_t
DecodeIes(Buffer::Iterator start, F onIe)
{
    ByteReader r(start);
    const uint8_t count = r.U8();
    for (uint8_t k = 0; k < count; k++)
    {
        const uint16_t id = r.U16();
        r.U8(); // criticality
        const uint16_t length = r.U16();
        const uint32_t before = r.Consumed();
        onIe(id, r);
        const uint32_t used = r.Consumed() - before;
        NS_ABORT_MSG_IF(used > length, "IE " << id << " is longer than its encoded length");
        r.Skip(length - used);
    }
    return r.Consumed();
}

/**
 * Encode a list as its number of items followed by the items.
 *
 * @tparam T type of the items
 * @tparam F callable with the signature void(ByteWriter& w, const T& item)
 * @param w the octet string to append to
 * @param list the list
 * @param writeItem the encoder of one item
 */
template <typename T, typename F>
void
WriteList(ByteWriter& w, const std::vector<T>& list, F writeItem)
{
    w.Count(list.size());
    for (const auto& item : list)
    {
        writeItem(w, item);
    }
}

/**
 * Decode a list written by WriteList.
 *
 * @tparam T type of the items
 * @tparam F callable with the signature T(ByteReader& r)
 * @param r the reader
 * @param readItem the decoder of one item
 * @return the list
 */
template <typename T, typename F>
std::vector<T>
ReadList(ByteReader& r, F readItem)
{
    const uint16_t n = r.U16();
    std::vector<T> list;
    list.reserve(n);
    for (uint16_t k = 0; k < n; k++)
    {
        list.push_back(readItem(r));
    }
    return list;
}

/**
 * Encode a 32-bit value as the value of an IE.
 * @param v the value
 * @return the encoded value
 */
ByteWriter
ValueU32(uint32_t v)
{
    ByteWriter w;
    w.U32(v);
    return w;
}

/**
 * Encode a 16-bit value as the value of an IE.
 * @param v the value
 * @return the encoded value
 */
ByteWriter
ValueU16(uint16_t v)
{
    ByteWriter w;
    w.U16(v);
    return w;
}

/**
 * Encode a requester of early RACH resources.
 * @param w the octet string to append to
 * @param id the requester
 */
void
WriteEarlyRachResourcesId(ByteWriter& w, const NrEpcXnLtmEarlyRachResourcesId& id)
{
    w.U32(id.gnbId);
    w.U64(id.requesterId);
}

/**
 * Decode a requester of early RACH resources.
 * @param r the reader
 * @return the requester
 */
NrEpcXnLtmEarlyRachResourcesId
ReadEarlyRachResourcesId(ByteReader& r)
{
    NrEpcXnLtmEarlyRachResourcesId id;
    id.gnbId = r.U32();
    id.requesterId = r.U64();
    return id;
}

/**
 * Encode an Early Sync Information IE.
 * @param w the octet string to append to
 * @param info the Early Sync Information
 */
void
WriteEarlySyncInformation(ByteWriter& w, const NrEpcXnLtmEarlySyncInformation& info)
{
    WriteList(w,
              info.earlyRachResourcesList,
              [](ByteWriter& w, const NrEpcXnLtmEarlyRachResourcesItem& item) {
                  w.U32(item.gnbId);
                  w.U64(item.requesterId);
                  WriteList(w, item.preambleIndexList, [](ByteWriter& w, uint8_t preamble) {
                      w.U8(preamble);
                  });
              });
}

/**
 * Decode an Early Sync Information IE.
 * @param r the reader
 * @return the Early Sync Information
 */
NrEpcXnLtmEarlySyncInformation
ReadEarlySyncInformation(ByteReader& r)
{
    NrEpcXnLtmEarlySyncInformation info;
    info.earlyRachResourcesList = ReadList<NrEpcXnLtmEarlyRachResourcesItem>(r, [](ByteReader& r) {
        NrEpcXnLtmEarlyRachResourcesItem item;
        item.gnbId = r.U32();
        item.requesterId = r.U64();
        item.preambleIndexList = ReadList<uint8_t>(r, [](ByteReader& r) { return r.U8(); });
        return item;
    });
    return info;
}

/**
 * Encode an item of the Data Forwarding Info for LTM List.
 * @param w the octet string to append to
 * @param item the item
 */
void
WriteDataForwardingInfoItem(ByteWriter& w, const NrEpcXnLtmDataForwardingInfoItem& item)
{
    w.U8(item.pduSessionId);
    WriteList(w, item.qosFlowsAccepted, [](ByteWriter& w, uint8_t qfi) { w.U8(qfi); });
    w.U8(item.dlForwardingTunnel.has_value() ? 1 : 0);
    if (item.dlForwardingTunnel)
    {
        w.U32(item.dlForwardingTunnel->transportLayerAddress);
        w.U32(item.dlForwardingTunnel->gtpTeid);
    }
}

/**
 * Decode an item of the Data Forwarding Info for LTM List.
 * @param r the reader
 * @return the item
 */
NrEpcXnLtmDataForwardingInfoItem
ReadDataForwardingInfoItem(ByteReader& r)
{
    NrEpcXnLtmDataForwardingInfoItem item;
    item.pduSessionId = r.U8();
    item.qosFlowsAccepted = ReadList<uint8_t>(r, [](ByteReader& r) { return r.U8(); });
    if (r.U8() != 0)
    {
        NrEpcXnLtmForwardingTunnel tunnel;
        tunnel.transportLayerAddress = r.U32();
        tunnel.gtpTeid = r.U32();
        item.dlForwardingTunnel = tunnel;
    }
    return item;
}

/// Presence flags of the optional members of NrEpcXnLtmCandidateCellUpdateItem
const uint8_t HAS_EARLY_SYNC_INFORMATION = 0x01;      //!< presence flag
const uint8_t HAS_AS_SECURITY_INFORMATION = 0x02;     //!< presence flag
const uint8_t HAS_NO_SECURITY_CHANGE_ID = 0x04;       //!< presence flag
const uint8_t HAS_LAST_TARGET_UE_XNAP_ID = 0x08;      //!< presence flag
const uint8_t HAS_EARLY_SYNC_RESOURCES_TO_ADD = 0x10; //!< presence flag

/**
 * Encode an item of the LTM Updates to Candidate Cell Information List.
 * @param w the octet string to append to
 * @param item the item
 */
void
WriteCandidateCellUpdateItem(ByteWriter& w, const NrEpcXnLtmCandidateCellUpdateItem& item)
{
    w.U16(item.candidateCellId);
    w.U8((item.earlySyncInformation ? HAS_EARLY_SYNC_INFORMATION : 0) |
         (item.asSecurityInformation ? HAS_AS_SECURITY_INFORMATION : 0) |
         (item.ltmNoSecurityChangeId ? HAS_NO_SECURITY_CHANGE_ID : 0) |
         (item.lastTargetNgRanNodeUeXnapId ? HAS_LAST_TARGET_UE_XNAP_ID : 0) |
         (item.earlySyncResourcesToAdd ? HAS_EARLY_SYNC_RESOURCES_TO_ADD : 0));
    if (item.earlySyncInformation)
    {
        WriteEarlySyncInformation(w, *item.earlySyncInformation);
    }
    if (item.asSecurityInformation)
    {
        for (auto octet : item.asSecurityInformation->keyNgRanStar)
        {
            w.U8(octet);
        }
        w.U8(item.asSecurityInformation->ncc);
    }
    if (item.ltmNoSecurityChangeId)
    {
        w.U8(*item.ltmNoSecurityChangeId);
    }
    WriteList(w, item.dataForwardingInfoForLtmList, WriteDataForwardingInfoItem);
    if (item.lastTargetNgRanNodeUeXnapId)
    {
        w.U32(*item.lastTargetNgRanNodeUeXnapId);
    }
    if (item.earlySyncResourcesToAdd)
    {
        WriteList(w, *item.earlySyncResourcesToAdd, WriteEarlyRachResourcesId);
    }
    WriteList(w, item.earlySyncResourcesToRelease, WriteEarlyRachResourcesId);
}

/**
 * Decode an item of the LTM Updates to Candidate Cell Information List.
 * @param r the reader
 * @return the item
 */
NrEpcXnLtmCandidateCellUpdateItem
ReadCandidateCellUpdateItem(ByteReader& r)
{
    NrEpcXnLtmCandidateCellUpdateItem item;
    item.candidateCellId = r.U16();
    const uint8_t flags = r.U8();
    if (flags & HAS_EARLY_SYNC_INFORMATION)
    {
        item.earlySyncInformation = ReadEarlySyncInformation(r);
    }
    if (flags & HAS_AS_SECURITY_INFORMATION)
    {
        NrEpcXnLtmAsSecurityInformation security;
        for (auto& octet : security.keyNgRanStar)
        {
            octet = r.U8();
        }
        security.ncc = r.U8();
        item.asSecurityInformation = security;
    }
    if (flags & HAS_NO_SECURITY_CHANGE_ID)
    {
        item.ltmNoSecurityChangeId = r.U8();
    }
    item.dataForwardingInfoForLtmList =
        ReadList<NrEpcXnLtmDataForwardingInfoItem>(r, ReadDataForwardingInfoItem);
    if (flags & HAS_LAST_TARGET_UE_XNAP_ID)
    {
        item.lastTargetNgRanNodeUeXnapId = r.U32();
    }
    if (flags & HAS_EARLY_SYNC_RESOURCES_TO_ADD)
    {
        item.earlySyncResourcesToAdd =
            ReadList<NrEpcXnLtmEarlyRachResourcesId>(r, ReadEarlyRachResourcesId);
    }
    item.earlySyncResourcesToRelease =
        ReadList<NrEpcXnLtmEarlyRachResourcesId>(r, ReadEarlyRachResourcesId);
    return item;
}

/**
 * Encode a CELL SWITCH NOTIFICATION message.
 * @param p the content of the message
 * @return the encoded message
 */
IeWriter
Encode(const NrEpcXnCellSwitchNotificationParams& p)
{
    IeWriter ies;
    ies.Add(NrEpcXnLtm::ID_SOURCE_NG_RAN_NODE_UE_XNAP_ID,
            CRITICALITY_REJECT,
            ValueU32(p.sourceNgRanNodeUeXnapId));
    ies.Add(NrEpcXnLtm::ID_TARGET_NG_RAN_NODE_UE_XNAP_ID,
            CRITICALITY_REJECT,
            ValueU32(p.targetNgRanNodeUeXnapId));
    ies.Add(NrEpcXnLtm::ID_TARGET_CELL_GLOBAL_ID, CRITICALITY_REJECT, ValueU16(p.targetCellId));
    if (p.cellSwitchInformation)
    {
        ByteWriter w;
        w.U8(p.cellSwitchInformation->jointOrDlTciStateId);
        w.U8(p.cellSwitchInformation->ulTciStateId.has_value() ? 1 : 0);
        if (p.cellSwitchInformation->ulTciStateId)
        {
            w.U8(*p.cellSwitchInformation->ulTciStateId);
        }
        ies.Add(NrEpcXnLtm::ID_LTM_CELL_SWITCH_INFORMATION, CRITICALITY_IGNORE, w);
    }
    if (!p.ueAssociationInformationList.empty())
    {
        ByteWriter w;
        WriteList(w,
                  p.ueAssociationInformationList,
                  [](ByteWriter& w, const NrEpcXnLtmUeAssociationItem& item) {
                      w.U16(item.candidateCellId);
                      w.U32(item.lastTargetNgRanNodeUeXnapId);
                  });
        ies.Add(NrEpcXnLtm::ID_LTM_UE_ASSOCIATION_INFORMATION_LIST, CRITICALITY_IGNORE, w);
    }
    if (!p.cellSwitchTaInformationList.empty())
    {
        ByteWriter w;
        WriteList(w,
                  p.cellSwitchTaInformationList,
                  [](ByteWriter& w, const NrEpcXnLtmCellSwitchTaItem& item) {
                      w.U16(item.candidateCellId);
                      w.U16(item.taValue);
                      w.U8(item.tagIdPointer.has_value() ? 1 : 0);
                      if (item.tagIdPointer)
                      {
                          w.U8(*item.tagIdPointer);
                      }
                  });
        ies.Add(NrEpcXnLtm::ID_CELL_SWITCH_TA_INFORMATION_LIST, CRITICALITY_IGNORE, w);
    }
    return ies;
}

/**
 * Decode a CELL SWITCH NOTIFICATION message.
 * @param start the position of the buffer to read from
 * @param p [out] the content of the message
 * @return the number of octets consumed
 */
uint32_t
Decode(Buffer::Iterator start, NrEpcXnCellSwitchNotificationParams& p)
{
    p = {};
    return DecodeIes(start, [&p](uint16_t id, ByteReader& r) {
        switch (id)
        {
        case NrEpcXnLtm::ID_SOURCE_NG_RAN_NODE_UE_XNAP_ID:
            p.sourceNgRanNodeUeXnapId = r.U32();
            break;
        case NrEpcXnLtm::ID_TARGET_NG_RAN_NODE_UE_XNAP_ID:
            p.targetNgRanNodeUeXnapId = r.U32();
            break;
        case NrEpcXnLtm::ID_TARGET_CELL_GLOBAL_ID:
            p.targetCellId = r.U16();
            break;
        case NrEpcXnLtm::ID_LTM_CELL_SWITCH_INFORMATION: {
            NrEpcXnLtmCellSwitchInformation info;
            info.jointOrDlTciStateId = r.U8();
            if (r.U8() != 0)
            {
                info.ulTciStateId = r.U8();
            }
            p.cellSwitchInformation = info;
            break;
        }
        case NrEpcXnLtm::ID_LTM_UE_ASSOCIATION_INFORMATION_LIST:
            p.ueAssociationInformationList =
                ReadList<NrEpcXnLtmUeAssociationItem>(r, [](ByteReader& r) {
                    NrEpcXnLtmUeAssociationItem item;
                    item.candidateCellId = r.U16();
                    item.lastTargetNgRanNodeUeXnapId = r.U32();
                    return item;
                });
            break;
        case NrEpcXnLtm::ID_CELL_SWITCH_TA_INFORMATION_LIST:
            p.cellSwitchTaInformationList =
                ReadList<NrEpcXnLtmCellSwitchTaItem>(r, [](ByteReader& r) {
                    NrEpcXnLtmCellSwitchTaItem item;
                    item.candidateCellId = r.U16();
                    item.taValue = r.U16();
                    if (r.U8() != 0)
                    {
                        item.tagIdPointer = r.U8();
                    }
                    return item;
                });
            break;
        default:
            break;
        }
    });
}

/// Presence flags of the optional members of NrEpcXnLtmTaInformationItem
const uint8_t HAS_TAG_ID_POINTER = 0x01; //!< presence flag
const uint8_t HAS_SERVING_GNB_ID = 0x02; //!< presence flag

/**
 * Encode a TA INFORMATION TRANSFER message.
 * @param p the content of the message
 * @return the encoded message
 */
IeWriter
Encode(const NrEpcXnTaInformationTransferParams& p)
{
    IeWriter ies;
    ByteWriter w;
    WriteList(w, p.taInformationList, [](ByteWriter& w, const NrEpcXnLtmTaInformationItem& item) {
        w.U64(item.earlyRachResourcesRequesterId);
        w.U16(item.candidateCellId);
        w.U16(item.taValue);
        w.U8(item.preambleIndex);
        w.U16(item.raRnti);
        w.U8((item.tagIdPointer ? HAS_TAG_ID_POINTER : 0) |
             (item.servingGnbId ? HAS_SERVING_GNB_ID : 0));
        if (item.tagIdPointer)
        {
            w.U8(*item.tagIdPointer);
        }
        if (item.servingGnbId)
        {
            w.U32(*item.servingGnbId);
        }
    });
    ies.Add(NrEpcXnLtm::ID_TA_INFORMATION_LIST, CRITICALITY_REJECT, w);
    return ies;
}

/**
 * Decode a TA INFORMATION TRANSFER message.
 * @param start the position of the buffer to read from
 * @param p [out] the content of the message
 * @return the number of octets consumed
 */
uint32_t
Decode(Buffer::Iterator start, NrEpcXnTaInformationTransferParams& p)
{
    p = {};
    return DecodeIes(start, [&p](uint16_t id, ByteReader& r) {
        if (id != NrEpcXnLtm::ID_TA_INFORMATION_LIST)
        {
            return;
        }
        p.taInformationList = ReadList<NrEpcXnLtmTaInformationItem>(r, [](ByteReader& r) {
            NrEpcXnLtmTaInformationItem item;
            item.earlyRachResourcesRequesterId = r.U64();
            item.candidateCellId = r.U16();
            item.taValue = r.U16();
            item.preambleIndex = r.U8();
            item.raRnti = r.U16();
            const uint8_t flags = r.U8();
            if (flags & HAS_TAG_ID_POINTER)
            {
                item.tagIdPointer = r.U8();
            }
            if (flags & HAS_SERVING_GNB_ID)
            {
                item.servingGnbId = r.U32();
            }
            return item;
        });
    });
}

/**
 * Encode an LTM CONFIGURATION UPDATE message.
 * @param p the content of the message
 * @return the encoded message
 */
IeWriter
Encode(const NrEpcXnLtmConfigurationUpdateParams& p)
{
    IeWriter ies;
    ies.Add(NrEpcXnLtm::ID_NG_RAN_NODE1_ID, CRITICALITY_REJECT, ValueU32(p.ngRanNode1UeXnapId));
    if (p.ngRanNode2UeXnapId)
    {
        ies.Add(NrEpcXnLtm::ID_NG_RAN_NODE2_ID,
                CRITICALITY_REJECT,
                ValueU32(*p.ngRanNode2UeXnapId));
    }
    if (!p.updatesToCandidateCellList.empty())
    {
        ByteWriter w;
        WriteList(w, p.updatesToCandidateCellList, WriteCandidateCellUpdateItem);
        ies.Add(NrEpcXnLtm::ID_LTM_UPDATES_TO_CELL_LIST, CRITICALITY_IGNORE, w);
    }
    if (p.ueSecurityInformation)
    {
        ByteWriter w;
        w.U16(p.ueSecurityInformation->nrEncryptionAlgorithms);
        w.U16(p.ueSecurityInformation->nrIntegrityProtectionAlgorithms);
        WriteList(w,
                  p.ueSecurityInformation->userPlaneSecurityInformationList,
                  [](ByteWriter& w, const NrEpcXnLtmUserPlaneSecurityItem& item) {
                      w.U8(item.pduSessionId);
                      w.U8(item.securityIndication.has_value() ? 1 : 0);
                      if (item.securityIndication)
                      {
                          w.U8(item.securityIndication->integrityProtectionIndication);
                          w.U8(item.securityIndication->confidentialityProtectionIndication);
                      }
                  });
        ies.Add(NrEpcXnLtm::ID_LTM_UE_SECURITY_INFORMATION, CRITICALITY_IGNORE, w);
    }
    return ies;
}

/**
 * Decode an LTM CONFIGURATION UPDATE message.
 * @param start the position of the buffer to read from
 * @param p [out] the content of the message
 * @return the number of octets consumed
 */
uint32_t
Decode(Buffer::Iterator start, NrEpcXnLtmConfigurationUpdateParams& p)
{
    p = {};
    return DecodeIes(start, [&p](uint16_t id, ByteReader& r) {
        switch (id)
        {
        case NrEpcXnLtm::ID_NG_RAN_NODE1_ID:
            p.ngRanNode1UeXnapId = r.U32();
            break;
        case NrEpcXnLtm::ID_NG_RAN_NODE2_ID:
            p.ngRanNode2UeXnapId = r.U32();
            break;
        case NrEpcXnLtm::ID_LTM_UPDATES_TO_CELL_LIST:
            p.updatesToCandidateCellList =
                ReadList<NrEpcXnLtmCandidateCellUpdateItem>(r, ReadCandidateCellUpdateItem);
            break;
        case NrEpcXnLtm::ID_LTM_UE_SECURITY_INFORMATION: {
            NrEpcXnLtmUeSecurityInformation info;
            info.nrEncryptionAlgorithms = r.U16();
            info.nrIntegrityProtectionAlgorithms = r.U16();
            info.userPlaneSecurityInformationList =
                ReadList<NrEpcXnLtmUserPlaneSecurityItem>(r, [](ByteReader& r) {
                    NrEpcXnLtmUserPlaneSecurityItem item;
                    item.pduSessionId = r.U8();
                    if (r.U8() != 0)
                    {
                        NrEpcXnLtmSecurityIndication indication;
                        indication.integrityProtectionIndication = r.U8();
                        indication.confidentialityProtectionIndication = r.U8();
                        item.securityIndication = indication;
                    }
                    return item;
                });
            p.ueSecurityInformation = info;
            break;
        }
        default:
            break;
        }
    });
}

/// Flags of the optional members of NrEpcXnLtmCandidateCellAckItem
const uint8_t IS_COMPLETE_CANDIDATE_CONFIGURATION = 0x01; //!< presence flag
const uint8_t HAS_ACK_EARLY_SYNC_INFORMATION = 0x02;      //!< presence flag

/**
 * Encode an LTM CONFIGURATION UPDATE ACKNOWLEDGE message.
 * @param p the content of the message
 * @return the encoded message
 */
IeWriter
Encode(const NrEpcXnLtmConfigurationUpdateAckParams& p)
{
    IeWriter ies;
    ies.Add(NrEpcXnLtm::ID_NG_RAN_NODE1_ID, CRITICALITY_REJECT, ValueU32(p.ngRanNode1UeXnapId));
    ies.Add(NrEpcXnLtm::ID_NG_RAN_NODE2_ID, CRITICALITY_REJECT, ValueU32(p.ngRanNode2UeXnapId));
    if (!p.updatesFromCandidateCellList.empty())
    {
        ByteWriter w;
        WriteList(w,
                  p.updatesFromCandidateCellList,
                  [](ByteWriter& w, const NrEpcXnLtmCandidateCellAckItem& item) {
                      w.U16(item.candidateCellId);
                      w.U8((item.completeCandidateConfiguration
                                ? IS_COMPLETE_CANDIDATE_CONFIGURATION
                                : 0) |
                           (item.earlySyncInformation ? HAS_ACK_EARLY_SYNC_INFORMATION : 0));
                      if (item.earlySyncInformation)
                      {
                          WriteEarlySyncInformation(w, *item.earlySyncInformation);
                      }
                  });
        ies.Add(NrEpcXnLtm::ID_LTM_UPDATES_FROM_CELL_LIST, CRITICALITY_IGNORE, w);
    }
    return ies;
}

/**
 * Decode an LTM CONFIGURATION UPDATE ACKNOWLEDGE message.
 * @param start the position of the buffer to read from
 * @param p [out] the content of the message
 * @return the number of octets consumed
 */
uint32_t
Decode(Buffer::Iterator start, NrEpcXnLtmConfigurationUpdateAckParams& p)
{
    p = {};
    return DecodeIes(start, [&p](uint16_t id, ByteReader& r) {
        switch (id)
        {
        case NrEpcXnLtm::ID_NG_RAN_NODE1_ID:
            p.ngRanNode1UeXnapId = r.U32();
            break;
        case NrEpcXnLtm::ID_NG_RAN_NODE2_ID:
            p.ngRanNode2UeXnapId = r.U32();
            break;
        case NrEpcXnLtm::ID_LTM_UPDATES_FROM_CELL_LIST:
            p.updatesFromCandidateCellList =
                ReadList<NrEpcXnLtmCandidateCellAckItem>(r, [](ByteReader& r) {
                    NrEpcXnLtmCandidateCellAckItem item;
                    item.candidateCellId = r.U16();
                    const uint8_t flags = r.U8();
                    item.completeCandidateConfiguration =
                        (flags & IS_COMPLETE_CANDIDATE_CONFIGURATION) != 0;
                    if (flags & HAS_ACK_EARLY_SYNC_INFORMATION)
                    {
                        item.earlySyncInformation = ReadEarlySyncInformation(r);
                    }
                    return item;
                });
            break;
        default:
            break;
        }
    });
}

/**
 * Encode an LTM CONFIGURATION UPDATE FAILURE message.
 * @param p the content of the message
 * @return the encoded message
 */
IeWriter
Encode(const NrEpcXnLtmConfigurationUpdateFailureParams& p)
{
    IeWriter ies;
    ies.Add(NrEpcXnLtm::ID_NG_RAN_NODE1_ID, CRITICALITY_REJECT, ValueU32(p.ngRanNode1UeXnapId));
    if (p.ngRanNode2UeXnapId)
    {
        ies.Add(NrEpcXnLtm::ID_NG_RAN_NODE2_ID,
                CRITICALITY_REJECT,
                ValueU32(*p.ngRanNode2UeXnapId));
    }
    ies.Add(NrEpcXnLtm::ID_CAUSE, CRITICALITY_IGNORE, ValueU16(p.cause));
    return ies;
}

/**
 * Decode an LTM CONFIGURATION UPDATE FAILURE message.
 * @param start the position of the buffer to read from
 * @param p [out] the content of the message
 * @return the number of octets consumed
 */
uint32_t
Decode(Buffer::Iterator start, NrEpcXnLtmConfigurationUpdateFailureParams& p)
{
    p = {};
    return DecodeIes(start, [&p](uint16_t id, ByteReader& r) {
        switch (id)
        {
        case NrEpcXnLtm::ID_NG_RAN_NODE1_ID:
            p.ngRanNode1UeXnapId = r.U32();
            break;
        case NrEpcXnLtm::ID_NG_RAN_NODE2_ID:
            p.ngRanNode2UeXnapId = r.U32();
            break;
        case NrEpcXnLtm::ID_CAUSE:
            p.cause = r.U16();
            break;
        default:
            break;
        }
    });
}

/**
 * Encode an LTM CANCEL message.
 * @param p the content of the message
 * @return the encoded message
 */
IeWriter
Encode(const NrEpcXnLtmCancelParams& p)
{
    IeWriter ies;
    ies.Add(NrEpcXnLtm::ID_SOURCE_NG_RAN_NODE_UE_XNAP_ID,
            CRITICALITY_REJECT,
            ValueU32(p.sourceNgRanNodeUeXnapId));
    ies.Add(NrEpcXnLtm::ID_TARGET_NG_RAN_NODE_UE_XNAP_ID,
            CRITICALITY_REJECT,
            ValueU32(p.targetNgRanNodeUeXnapId));
    if (p.cause)
    {
        ies.Add(NrEpcXnLtm::ID_CAUSE, CRITICALITY_IGNORE, ValueU16(*p.cause));
    }
    if (!p.candidateCellsToBeCancelledList.empty())
    {
        ByteWriter w;
        WriteList(w, p.candidateCellsToBeCancelledList, [](ByteWriter& w, uint16_t cellId) {
            w.U16(cellId);
        });
        ies.Add(NrEpcXnLtm::ID_LTM_CELLS_TO_BE_CANCELLED_LIST, CRITICALITY_IGNORE, w);
    }
    return ies;
}

/**
 * Decode an LTM CANCEL message.
 * @param start the position of the buffer to read from
 * @param p [out] the content of the message
 * @return the number of octets consumed
 */
uint32_t
Decode(Buffer::Iterator start, NrEpcXnLtmCancelParams& p)
{
    p = {};
    return DecodeIes(start, [&p](uint16_t id, ByteReader& r) {
        switch (id)
        {
        case NrEpcXnLtm::ID_SOURCE_NG_RAN_NODE_UE_XNAP_ID:
            p.sourceNgRanNodeUeXnapId = r.U32();
            break;
        case NrEpcXnLtm::ID_TARGET_NG_RAN_NODE_UE_XNAP_ID:
            p.targetNgRanNodeUeXnapId = r.U32();
            break;
        case NrEpcXnLtm::ID_CAUSE:
            p.cause = r.U16();
            break;
        case NrEpcXnLtm::ID_LTM_CELLS_TO_BE_CANCELLED_LIST:
            p.candidateCellsToBeCancelledList =
                ReadList<uint16_t>(r, [](ByteReader& r) { return r.U16(); });
            break;
        default:
            break;
        }
    });
}

} // namespace

namespace NrEpcXnLtm
{

uint8_t
GetProcedureCriticality(uint8_t procedureCode)
{
    switch (procedureCode)
    {
    case LTM_CONFIGURATION_UPDATE:
    case CSI_RS_COORDINATION:
        return NrEpcXnHeader::Reject;
    case CELL_SWITCH_NOTIFICATION:
    case TA_INFORMATION_TRANSFER:
    case LTM_CANCEL:
        return NrEpcXnHeader::Ignore;
    default:
        return NrEpcXnHeader::GetProcedureCriticality(procedureCode);
    }
}

bool
IsClass1(uint8_t procedureCode)
{
    return procedureCode == LTM_CONFIGURATION_UPDATE || procedureCode == CSI_RS_COORDINATION;
}

} // namespace NrEpcXnLtm

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnCellSwitchNotificationHeader);

TypeId
NrEpcXnCellSwitchNotificationHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnCellSwitchNotificationHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnCellSwitchNotificationHeader>();
    return tid;
}

TypeId
NrEpcXnCellSwitchNotificationHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnCellSwitchNotificationHeader::GetSerializedSize() const
{
    return Encode(m_params).Size();
}

void
NrEpcXnCellSwitchNotificationHeader::Serialize(Buffer::Iterator start) const
{
    Encode(m_params).Write(start);
}

uint32_t
NrEpcXnCellSwitchNotificationHeader::Deserialize(Buffer::Iterator start)
{
    return Decode(start, m_params);
}

void
NrEpcXnCellSwitchNotificationHeader::Print(std::ostream& os) const
{
    os << "SourceNgRanNodeUeXnapId=" << m_params.sourceNgRanNodeUeXnapId;
    os << " TargetNgRanNodeUeXnapId=" << m_params.targetNgRanNodeUeXnapId;
    os << " TargetCellId=" << m_params.targetCellId;
    if (m_params.cellSwitchInformation)
    {
        os << " JointOrDlTciStateId=" << +m_params.cellSwitchInformation->jointOrDlTciStateId;
    }
    os << " LtmUeAssociationInformationList size=" << m_params.ueAssociationInformationList.size();
    os << " CellSwitchTaInformationList size=" << m_params.cellSwitchTaInformationList.size();
}

void
NrEpcXnCellSwitchNotificationHeader::SetParams(const NrEpcXnCellSwitchNotificationParams& params)
{
    NS_ABORT_MSG_IF(params.ueAssociationInformationList.size() > NrEpcXnLtm::MAX_NO_OF_LTM_CELLS,
                    "The LTM UE Association Information List exceeds maxnoofLTMCells");
    NS_ABORT_MSG_IF(params.cellSwitchTaInformationList.size() > NrEpcXnLtm::MAX_NO_OF_TA_LIST,
                    "The Cell Switch TA Information List exceeds maxnoofTAList");
    m_params = params;
}

NrEpcXnCellSwitchNotificationParams
NrEpcXnCellSwitchNotificationHeader::GetParams() const
{
    return m_params;
}

uint32_t
NrEpcXnCellSwitchNotificationHeader::GetLengthOfIes() const
{
    return GetSerializedSize();
}

uint32_t
NrEpcXnCellSwitchNotificationHeader::GetNumberOfIes() const
{
    return Encode(m_params).Count();
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnTaInformationTransferHeader);

TypeId
NrEpcXnTaInformationTransferHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnTaInformationTransferHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnTaInformationTransferHeader>();
    return tid;
}

TypeId
NrEpcXnTaInformationTransferHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnTaInformationTransferHeader::GetSerializedSize() const
{
    return Encode(m_params).Size();
}

void
NrEpcXnTaInformationTransferHeader::Serialize(Buffer::Iterator start) const
{
    Encode(m_params).Write(start);
}

uint32_t
NrEpcXnTaInformationTransferHeader::Deserialize(Buffer::Iterator start)
{
    return Decode(start, m_params);
}

void
NrEpcXnTaInformationTransferHeader::Print(std::ostream& os) const
{
    os << "TaInformationList size=" << m_params.taInformationList.size();
}

void
NrEpcXnTaInformationTransferHeader::SetParams(const NrEpcXnTaInformationTransferParams& params)
{
    NS_ABORT_MSG_IF(params.taInformationList.size() > NrEpcXnLtm::MAX_NO_OF_TA_LIST,
                    "The TA Information List exceeds maxnoofTAList");
    m_params = params;
}

NrEpcXnTaInformationTransferParams
NrEpcXnTaInformationTransferHeader::GetParams() const
{
    return m_params;
}

uint32_t
NrEpcXnTaInformationTransferHeader::GetLengthOfIes() const
{
    return GetSerializedSize();
}

uint32_t
NrEpcXnTaInformationTransferHeader::GetNumberOfIes() const
{
    return Encode(m_params).Count();
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnLtmConfigurationUpdateHeader);

TypeId
NrEpcXnLtmConfigurationUpdateHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnLtmConfigurationUpdateHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnLtmConfigurationUpdateHeader>();
    return tid;
}

TypeId
NrEpcXnLtmConfigurationUpdateHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnLtmConfigurationUpdateHeader::GetSerializedSize() const
{
    return Encode(m_params).Size();
}

void
NrEpcXnLtmConfigurationUpdateHeader::Serialize(Buffer::Iterator start) const
{
    Encode(m_params).Write(start);
}

uint32_t
NrEpcXnLtmConfigurationUpdateHeader::Deserialize(Buffer::Iterator start)
{
    return Decode(start, m_params);
}

void
NrEpcXnLtmConfigurationUpdateHeader::Print(std::ostream& os) const
{
    os << "NgRanNode1UeXnapId=" << m_params.ngRanNode1UeXnapId;
    if (m_params.ngRanNode2UeXnapId)
    {
        os << " NgRanNode2UeXnapId=" << *m_params.ngRanNode2UeXnapId;
    }
    os << " LtmUpdatesToCandidateCellInformationList size="
       << m_params.updatesToCandidateCellList.size();
    os << " LtmUeSecurityInformation=" << m_params.ueSecurityInformation.has_value();
}

void
NrEpcXnLtmConfigurationUpdateHeader::SetParams(const NrEpcXnLtmConfigurationUpdateParams& params)
{
    NS_ABORT_MSG_IF(params.updatesToCandidateCellList.size() > NrEpcXnLtm::MAX_NO_OF_LTM_CELLS,
                    "The LTM Updates to Candidate Cell Information List exceeds maxnoofLTMCells");
    m_params = params;
}

NrEpcXnLtmConfigurationUpdateParams
NrEpcXnLtmConfigurationUpdateHeader::GetParams() const
{
    return m_params;
}

uint32_t
NrEpcXnLtmConfigurationUpdateHeader::GetLengthOfIes() const
{
    return GetSerializedSize();
}

uint32_t
NrEpcXnLtmConfigurationUpdateHeader::GetNumberOfIes() const
{
    return Encode(m_params).Count();
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnLtmConfigurationUpdateAckHeader);

TypeId
NrEpcXnLtmConfigurationUpdateAckHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnLtmConfigurationUpdateAckHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnLtmConfigurationUpdateAckHeader>();
    return tid;
}

TypeId
NrEpcXnLtmConfigurationUpdateAckHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnLtmConfigurationUpdateAckHeader::GetSerializedSize() const
{
    return Encode(m_params).Size();
}

void
NrEpcXnLtmConfigurationUpdateAckHeader::Serialize(Buffer::Iterator start) const
{
    Encode(m_params).Write(start);
}

uint32_t
NrEpcXnLtmConfigurationUpdateAckHeader::Deserialize(Buffer::Iterator start)
{
    return Decode(start, m_params);
}

void
NrEpcXnLtmConfigurationUpdateAckHeader::Print(std::ostream& os) const
{
    os << "NgRanNode1UeXnapId=" << m_params.ngRanNode1UeXnapId;
    os << " NgRanNode2UeXnapId=" << m_params.ngRanNode2UeXnapId;
    os << " LtmUpdatesFromCandidateCellInformationList size="
       << m_params.updatesFromCandidateCellList.size();
}

void
NrEpcXnLtmConfigurationUpdateAckHeader::SetParams(
    const NrEpcXnLtmConfigurationUpdateAckParams& params)
{
    NS_ABORT_MSG_IF(params.updatesFromCandidateCellList.size() > NrEpcXnLtm::MAX_NO_OF_LTM_CELLS,
                    "The LTM Updates from Candidate Cell Information List exceeds maxnoofLTMCells");
    m_params = params;
}

NrEpcXnLtmConfigurationUpdateAckParams
NrEpcXnLtmConfigurationUpdateAckHeader::GetParams() const
{
    return m_params;
}

uint32_t
NrEpcXnLtmConfigurationUpdateAckHeader::GetLengthOfIes() const
{
    return GetSerializedSize();
}

uint32_t
NrEpcXnLtmConfigurationUpdateAckHeader::GetNumberOfIes() const
{
    return Encode(m_params).Count();
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnLtmConfigurationUpdateFailureHeader);

TypeId
NrEpcXnLtmConfigurationUpdateFailureHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnLtmConfigurationUpdateFailureHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnLtmConfigurationUpdateFailureHeader>();
    return tid;
}

TypeId
NrEpcXnLtmConfigurationUpdateFailureHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnLtmConfigurationUpdateFailureHeader::GetSerializedSize() const
{
    return Encode(m_params).Size();
}

void
NrEpcXnLtmConfigurationUpdateFailureHeader::Serialize(Buffer::Iterator start) const
{
    Encode(m_params).Write(start);
}

uint32_t
NrEpcXnLtmConfigurationUpdateFailureHeader::Deserialize(Buffer::Iterator start)
{
    return Decode(start, m_params);
}

void
NrEpcXnLtmConfigurationUpdateFailureHeader::Print(std::ostream& os) const
{
    os << "NgRanNode1UeXnapId=" << m_params.ngRanNode1UeXnapId;
    if (m_params.ngRanNode2UeXnapId)
    {
        os << " NgRanNode2UeXnapId=" << *m_params.ngRanNode2UeXnapId;
    }
    os << " Cause=" << m_params.cause;
}

void
NrEpcXnLtmConfigurationUpdateFailureHeader::SetParams(
    const NrEpcXnLtmConfigurationUpdateFailureParams& params)
{
    m_params = params;
}

NrEpcXnLtmConfigurationUpdateFailureParams
NrEpcXnLtmConfigurationUpdateFailureHeader::GetParams() const
{
    return m_params;
}

uint32_t
NrEpcXnLtmConfigurationUpdateFailureHeader::GetLengthOfIes() const
{
    return GetSerializedSize();
}

uint32_t
NrEpcXnLtmConfigurationUpdateFailureHeader::GetNumberOfIes() const
{
    return Encode(m_params).Count();
}

///////////////////////////////////////////////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrEpcXnLtmCancelHeader);

TypeId
NrEpcXnLtmCancelHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrEpcXnLtmCancelHeader")
                            .SetParent<Header>()
                            .SetGroupName("Nr")
                            .AddConstructor<NrEpcXnLtmCancelHeader>();
    return tid;
}

TypeId
NrEpcXnLtmCancelHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
NrEpcXnLtmCancelHeader::GetSerializedSize() const
{
    return Encode(m_params).Size();
}

void
NrEpcXnLtmCancelHeader::Serialize(Buffer::Iterator start) const
{
    Encode(m_params).Write(start);
}

uint32_t
NrEpcXnLtmCancelHeader::Deserialize(Buffer::Iterator start)
{
    return Decode(start, m_params);
}

void
NrEpcXnLtmCancelHeader::Print(std::ostream& os) const
{
    os << "SourceNgRanNodeUeXnapId=" << m_params.sourceNgRanNodeUeXnapId;
    os << " TargetNgRanNodeUeXnapId=" << m_params.targetNgRanNodeUeXnapId;
    if (m_params.cause)
    {
        os << " Cause=" << *m_params.cause;
    }
    os << " LtmCandidateCellsToBeCancelledList size="
       << m_params.candidateCellsToBeCancelledList.size();
}

void
NrEpcXnLtmCancelHeader::SetParams(const NrEpcXnLtmCancelParams& params)
{
    NS_ABORT_MSG_IF(params.candidateCellsToBeCancelledList.size() > NrEpcXnLtm::MAX_NO_OF_LTM_CELLS,
                    "The LTM Candidate Cells To Be Cancelled List exceeds maxnoofLTMCells");
    m_params = params;
}

NrEpcXnLtmCancelParams
NrEpcXnLtmCancelHeader::GetParams() const
{
    return m_params;
}

uint32_t
NrEpcXnLtmCancelHeader::GetLengthOfIes() const
{
    return GetSerializedSize();
}

uint32_t
NrEpcXnLtmCancelHeader::GetNumberOfIes() const
{
    return Encode(m_params).Count();
}

} // namespace ns3
