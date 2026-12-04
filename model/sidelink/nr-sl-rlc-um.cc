// Copyright (c) 2011 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only
//
// Author: Manuel Requena <manuel.requena@cttc.es>
// Modified by: CTTC for NR Sidelink

#include "nr-sl-rlc-um.h"

#include "ns3/double.h"
#include "ns3/log.h"
#include "ns3/nr-rlc-header.h"
#include "ns3/nr-rlc-sdu-status-tag.h"
#include "ns3/nr-rlc-tag.h"
#include "ns3/simulator.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrSlRlcUm");

NS_OBJECT_ENSURE_REGISTERED(NrSlRlcUm);

NrSlRlcUm::NrSlRlcUm()
    : m_maxTxBufferSize(10 * 1024),
      m_txBufferSize(0),
      m_sequenceNumber(0),
      m_vrUr(0),
      m_vrUx(0),
      m_vrUh(0),
      m_windowSize(512),
      m_expectedSeqNumber(0),
      m_firstPduRxed(false)
{
    NS_LOG_FUNCTION(this);
    m_reassemblingState = WAITING_S0_FULL;
}

NrSlRlcUm::~NrSlRlcUm()
{
    NS_LOG_FUNCTION(this);
}

TypeId
NrSlRlcUm::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::NrSlRlcUm")
            .SetParent<NrSlRlc>()
            .SetGroupName("Nr")
            .AddConstructor<NrSlRlcUm>()
            .AddAttribute("MaxTxBufferSize",
                          "Maximum Size of the Transmission Buffer (in Bytes)",
                          UintegerValue(10 * 1024),
                          MakeUintegerAccessor(&NrSlRlcUm::m_maxTxBufferSize),
                          MakeUintegerChecker<uint32_t>())
            .AddAttribute("ReorderingTimer",
                          "Value of the t-Reordering timer (See section 7.3 of 3GPP TS 36.322)",
                          TimeValue(MilliSeconds(100)),
                          MakeTimeAccessor(&NrSlRlcUm::m_reorderingTimerValue),
                          MakeTimeChecker())
            .AddAttribute(
                "EnablePdcpDiscarding",
                "Whether to use the PDCP discarding, i.e., perform discarding at the moment "
                "of passing the PDCP SDU to RLC)",
                BooleanValue(true),
                MakeBooleanAccessor(&NrSlRlcUm::m_enablePdcpDiscarding),
                MakeBooleanChecker())
            .AddAttribute("DiscardTimerMs",
                          "Discard timer in milliseconds to be used to discard packets. "
                          "If set to 0 then packet delay budget will be used as the discard "
                          "timer value, otherwise it will be used this value.",
                          UintegerValue(0),
                          MakeUintegerAccessor(&NrSlRlcUm::m_discardTimerMs),
                          MakeUintegerChecker<uint32_t>())
            .AddAttribute("OutOfOrderDelivery",
                          "Whether to deliver RLC SDUs out of order without waiting for a "
                          "reordering timer to expire",
                          BooleanValue(true),
                          MakeBooleanAccessor(&NrSlRlcUm::m_outOfOrderDelivery),
                          MakeBooleanChecker())
            .AddAttribute("DiscardTimerScale",
                          "Scale factor by which to multiply the discard timer",
                          DoubleValue(1.0),
                          MakeDoubleAccessor(&NrSlRlcUm::m_discardTimerScale),
                          MakeDoubleChecker<double>(1, 10))
            .AddTraceSource("TxBufferSize",
                            "Size of the RLC transmit buffer in bytes",
                            MakeTraceSourceAccessor(&NrSlRlcUm::m_txBufferSize),
                            "ns3::TracedValueCallback::Uint32");
    return tid;
}

void
NrSlRlcUm::DoDispose()
{
    NS_LOG_FUNCTION(this);
    m_reorderingTimer.Cancel();
    m_bsrTimer.Cancel();

    m_txBuffer.clear();
    m_rxBuffer.clear();
    NrSlRlc::DoDispose();
}

void
NrSlRlcUm::DoTransmitPdcpPdu(Ptr<Packet> p)
{
    NS_FATAL_ERROR("RLC UM for NR Sidelink does not support the Uu interface");
}

void
NrSlRlcUm::DoNotifyTxOpportunity(NrMacSapUser::TxOpportunityParameters txOpParams)
{
    NS_FATAL_ERROR("RLC UM for NR Sidelink does not support the Uu interface");
}

void
NrSlRlcUm::DoNotifyHarqDeliveryFailure()
{
    NS_FATAL_ERROR("RLC UM for NR Sidelink does not support the Uu interface");
}

void
NrSlRlcUm::DoReceivePdu(NrMacSapUser::ReceivePduParameters rxPduParams)
{
    NS_FATAL_ERROR("RLC UM for NR Sidelink does not support the Uu interface");
}

bool
NrSlRlcUm::IsInsideReorderingWindow(nr::SequenceNumber10 seqNumber)
{
    NS_LOG_FUNCTION(this << seqNumber);
    NS_LOG_LOGIC("Reordering Window: " << m_vrUh << " - " << m_windowSize << " <= " << seqNumber
                                       << " < " << m_vrUh);

    m_vrUh.SetModulusBase(m_vrUh - m_windowSize);
    seqNumber.SetModulusBase(m_vrUh - m_windowSize);

    if (((m_vrUh - m_windowSize) <= seqNumber) && (seqNumber < m_vrUh))
    {
        NS_LOG_LOGIC(seqNumber << " is INSIDE the reordering window");
        return true;
    }
    else
    {
        NS_LOG_LOGIC(seqNumber << " is OUTSIDE the reordering window");
        return false;
    }
}

////////////////////////////////// NR SL //////////////////////////////////////

void
NrSlRlcUm::ExpireNrSlReorderingTimer()
{
    NS_LOG_FUNCTION(this << m_rnti << (uint32_t)m_lcid);
    NS_LOG_LOGIC("NR SL Reordering timer has expired");

    // 5.1.2.2.4 Actions when t-Reordering expires
    // When t-Reordering expires, the receiving UM RLC entity shall:
    // - update VR(UR) to the SN of the first UMD PDU with SN >= VR(UX) that has not been received;
    // - reassemble RLC SDUs from any UMD PDUs with SN < updated VR(UR), remove RLC headers when
    // doing so
    //   and deliver the reassembled RLC SDUs to upper layer in ascending order of the RLC SN if not
    //   delivered before;
    // - if VR(UH) > VR(UR):
    //    - start t-Reordering;
    //    - set VR(UX) to VR(UH).

    std::map<uint16_t, Ptr<Packet>>::iterator it;
    nr::SequenceNumber10 newVrUr = m_vrUx;

    while ((it = m_rxBuffer.find(newVrUr.GetValue())) != m_rxBuffer.end())
    {
        newVrUr++;
    }
    nr::SequenceNumber10 oldVrUr = m_vrUr;
    m_vrUr = newVrUr;
    NS_LOG_LOGIC("NR SL New VR(UR) = " << m_vrUr);

    NrSlReassembleSnInterval(oldVrUr, m_vrUr);

    if (m_vrUh > m_vrUr)
    {
        NS_LOG_LOGIC("Start reordering timer for NR SL");
        m_reorderingTimer = Simulator::Schedule(m_reorderingTimerValue,
                                                &NrSlRlcUm::ExpireNrSlReorderingTimer,
                                                this);
        m_vrUx = m_vrUh;
        NS_LOG_LOGIC("NR SL: New VR(UX) = " << m_vrUx);
    }
}

void
NrSlRlcUm::ExpireNrSlBsrTimer()
{
    NS_LOG_LOGIC("NR SL BSR Timer expires");

    if (!m_txBuffer.empty())
    {
        DoReportNrSlBufferStatus();
        m_bsrTimer = Simulator::Schedule(MilliSeconds(10), &NrSlRlcUm::ExpireNrSlBsrTimer, this);
    }
}

void
NrSlRlcUm::DoTransmitNrSlPdcpPdu(const NrSlRlcSapProvider::NrSlTransmitPdcpPduParameters& params)
{
    Ptr<Packet> p = params.pdcpPdu;

    NS_LOG_FUNCTION(this << m_rnti << (uint32_t)m_lcid << p->GetSize());

    // Discard packets that have been queued longer than the PDB
    if (m_enablePdcpDiscarding && (m_discardTimerMs || m_packetDelayBudgetMs))
    {
        uint32_t discardTimerMs = m_discardTimerMs ? m_discardTimerMs : m_packetDelayBudgetMs;
        Time sojournTimeThreshold = MilliSeconds(discardTimerMs * m_discardTimerScale);

        NS_LOG_LOGIC("Removing SDUs older than " << sojournTimeThreshold.As(Time::MS)
                                                 << " from TX buffer");
        auto txPduIt = m_txBuffer.begin();
        while (txPduIt != m_txBuffer.end())
        {
            NrRlcSduStatusTag tag;
            txPduIt->m_pdu->PeekPacketTag(tag);
            Time timeQueued = Simulator::Now() - txPduIt->m_waitingSince;
            if (timeQueued > sojournTimeThreshold)
            {
                if (tag.GetStatus() != NrRlcSduStatusTag::FULL_SDU)
                {
                    // Increase the sequence number so the receiver gets an
                    // indication that the packet was "lost"; otherwise the
                    // receiver may erroneously combine SDUs
                    NS_LOG_LOGIC("Incrementing sequence number from "
                                 << m_sequenceNumber << " to " << (m_sequenceNumber + 1)
                                 << " since SDU segment will be discarded");
                    m_sequenceNumber++;
                }

                uint32_t pduSize = txPduIt->m_pdu->GetSize();
                NS_LOG_INFO("Discarding SDU of size " << pduSize << " with a queue time of "
                                                      << timeQueued.GetMilliSeconds() << " ms");
                m_txDropTrace(txPduIt->m_pdu);
                m_txBufferSize -= pduSize;
                txPduIt = m_txBuffer.erase(txPduIt);
            }
            else
            {
                txPduIt++;
            }
        }
    }
    else
    {
        NS_LOG_WARN("Skipping Discard Timer / PDB enforcement - conditions not met!");
    }

    if (m_txBufferSize + p->GetSize() <= m_maxTxBufferSize)
    {
        /** Store PDCP PDU */
        NrRlcSduStatusTag tag;
        tag.SetStatus(NrRlcSduStatusTag::FULL_SDU);
        p->AddPacketTag(tag);

        m_txBuffer.emplace_back(p, Simulator::Now());
        m_txBufferSize += p->GetSize();
        NS_LOG_INFO("New packet with size " << p->GetSize() << " added to LC " << +m_lcid
                                            << ", new Tx buffer size: " << m_txBuffer.size()
                                            << " bytes: " << m_txBufferSize);
    }
    else
    {
        // Discard full RLC SDU
        NS_LOG_INFO("TxBuffer on LC " << +m_lcid << " is full; packet size " << p->GetSize()
                                      << "; packet discarded.");
        NS_LOG_LOGIC("NR SL MaxTxBufferSize = " << m_maxTxBufferSize);
        NS_LOG_LOGIC("NR SL txBufferSize    = " << m_txBufferSize);
        NS_LOG_LOGIC("NR SL packet size     = " << p->GetSize());
        m_txDropTrace(p);
    }

    /** NR SL Report Buffer Status */
    DoReportNrSlBufferStatus();
    m_bsrTimer.Cancel();
}

void
NrSlRlcUm::DoReportNrSlBufferStatus()
{
    Time holDelay(0);
    uint32_t queueSize = 0;

    if (!m_txBuffer.empty())
    {
        holDelay = Simulator::Now() - m_txBuffer.front().m_waitingSince;

        queueSize =
            m_txBufferSize + 2 * m_txBuffer.size(); // Data in tx queue + estimated headers size
    }

    auto r = NrSlMacSapProvider::NrSlReportBufferStatusParameters(m_rnti,
                                                                  m_lcid,
                                                                  queueSize,
                                                                  holDelay.GetMilliSeconds(),
                                                                  0,
                                                                  0,
                                                                  0,
                                                                  m_srcL2Id,
                                                                  m_dstL2Id);

    NS_LOG_LOGIC("Send NR SL ReportBufferStatus = " << r.txQueueSize << ", " << r.txQueueHolDelay);
    m_nrSlMacSapProvider->ReportNrSlBufferStatus(r);
}

void
NrSlRlcUm::DoNotifyNrSlTxOpportunity(const NrSlMacSapUser::NrSlTxOpportunityParameters& txOpParams)
{
    NS_LOG_FUNCTION(this << m_rnti << (uint32_t)m_lcid << txOpParams.bytes);

    NS_ABORT_MSG_IF(m_srcL2Id != 0 && m_channelType != NrSlRlc::STCH,
                    "The logical channel type should be set to STCH to send Sidelink pdu");

    if (txOpParams.bytes <= 2)
    {
        // Stingy MAC: Header fix part is 2 bytes, we need more bytes for the data
        NS_LOG_LOGIC("NR SL TX opportunity too small = " << txOpParams.bytes);
        return;
    }

    Ptr<Packet> packet = Create<Packet>();
    NrRlcHeader rlcHeader;

    // Build Data field
    uint32_t nextSegmentSize = txOpParams.bytes - 2;
    uint32_t nextSegmentId = 1;
    uint32_t dataFieldAddedSize = 0;
    std::vector<Ptr<Packet>> dataField;

    // Remove the first packet from the transmission buffer.
    // If only a segment of the packet is taken, then the remaining is given back later
    if (m_txBuffer.empty())
    {
        NS_LOG_LOGIC("NR SL No data pending");
        return;
    }

    Ptr<Packet> firstSegment = m_txBuffer.begin()->m_pdu->Copy();
    Time firstSegmentTime = m_txBuffer.begin()->m_waitingSince;

    NS_LOG_LOGIC("NR SL SDUs in TxBuffer  = " << m_txBuffer.size());
    NS_LOG_LOGIC("NR SL First SDU buffer  = " << firstSegment);
    NS_LOG_LOGIC("NR SL First SDU size    = " << firstSegment->GetSize());
    NS_LOG_LOGIC("NR SL Next segment size = " << nextSegmentSize);
    NS_LOG_LOGIC("NR SL Remove SDU from TxBuffer");
    m_txBufferSize -= firstSegment->GetSize();
    NS_LOG_LOGIC("NR SL txBufferSize      = " << m_txBufferSize);
    m_txBuffer.erase(m_txBuffer.begin());

    while (firstSegment && (firstSegment->GetSize() > 0) && (nextSegmentSize > 0))
    {
        NS_LOG_LOGIC(
            "NR SL: WHILE ( firstSegment && firstSegment->GetSize > 0 && nextSegmentSize > 0 )");
        NS_LOG_LOGIC("NR SL: firstSegment size = " << firstSegment->GetSize());
        NS_LOG_LOGIC("NR SL: nextSegmentSize   = " << nextSegmentSize);
        if ((firstSegment->GetSize() >
             nextSegmentSize) || // Segment larger than 2047 octets can only be mapped to the end of
                                 // the Data field
            (firstSegment->GetSize() > 2047))
        {
            // Take the minimum size, due to the 2047-bytes 3GPP exception
            // This exception is due to the length of the LI field (just 11 bits)
            uint32_t currSegmentSize = std::min(firstSegment->GetSize(), nextSegmentSize);

            NS_LOG_LOGIC("NR SL: IF ( firstSegment > nextSegmentSize ||");
            NS_LOG_LOGIC("NR SL: firstSegment > 2047 )");

            // Segment txBuffer.FirstBuffer and
            // Give back the remaining segment to the transmission buffer
            Ptr<Packet> newSegment = firstSegment->CreateFragment(0, currSegmentSize);
            NS_LOG_LOGIC("NR SL: newSegment size   = " << newSegment->GetSize());

            // Status tag of the new and remaining segments
            // Note: This is the only place where a PDU is segmented and
            // therefore its status can change
            NrRlcSduStatusTag oldTag;
            NrRlcSduStatusTag newTag;
            firstSegment->RemovePacketTag(oldTag);
            newSegment->RemovePacketTag(newTag);
            if (oldTag.GetStatus() == NrRlcSduStatusTag::FULL_SDU)
            {
                newTag.SetStatus(NrRlcSduStatusTag::FIRST_SEGMENT);
                oldTag.SetStatus(NrRlcSduStatusTag::LAST_SEGMENT);
            }
            else if (oldTag.GetStatus() == NrRlcSduStatusTag::LAST_SEGMENT)
            {
                newTag.SetStatus(NrRlcSduStatusTag::MIDDLE_SEGMENT);
                // oldTag.SetStatus (NrRlcSduStatusTag::LAST_SEGMENT);
            }

            // Give back the remaining segment to the transmission buffer
            firstSegment->RemoveAtStart(currSegmentSize);
            NS_LOG_LOGIC(
                "NR SL: firstSegment size (after RemoveAtStart) = " << firstSegment->GetSize());
            if (firstSegment->GetSize() > 0)
            {
                firstSegment->AddPacketTag(oldTag);

                m_txBuffer.insert(m_txBuffer.begin(), TxPdu(firstSegment, firstSegmentTime));
                m_txBufferSize += m_txBuffer.begin()->m_pdu->GetSize();

                NS_LOG_LOGIC("NR SL TX buffer: Give back the remaining segment");
                NS_LOG_LOGIC("NR SL TX buffers = " << m_txBuffer.size());
                NS_LOG_LOGIC("NR SL Front buffer size = " << m_txBuffer.begin()->m_pdu->GetSize());
                NS_LOG_LOGIC("NR SL txBufferSize = " << m_txBufferSize);
            }
            else
            {
                // Whole segment was taken, so adjust tag
                if (newTag.GetStatus() == NrRlcSduStatusTag::FIRST_SEGMENT)
                {
                    newTag.SetStatus(NrRlcSduStatusTag::FULL_SDU);
                }
                else if (newTag.GetStatus() == NrRlcSduStatusTag::MIDDLE_SEGMENT)
                {
                    newTag.SetStatus(NrRlcSduStatusTag::LAST_SEGMENT);
                }
            }
            // Segment is completely taken or
            // the remaining segment is given back to the transmission buffer
            firstSegment = nullptr;

            // Put status tag once it has been adjusted
            newSegment->AddPacketTag(newTag);

            // Add Segment to Data field
            dataFieldAddedSize = newSegment->GetSize();
            dataField.push_back(newSegment);
            newSegment = nullptr;

            // ExtensionBit (Next_Segment - 1) = 0
            rlcHeader.PushExtensionBit(NrRlcHeader::DATA_FIELD_FOLLOWS);

            // no LengthIndicator for the last one

            nextSegmentSize -= dataFieldAddedSize;
            nextSegmentId++;

            // nextSegmentSize MUST be zero (only if segment is smaller or equal to 2047)

            // (NO more segments) → exit
            // break;
        }
        else if ((nextSegmentSize - firstSegment->GetSize() <= 2) || (m_txBuffer.empty()))
        {
            NS_LOG_LOGIC(
                "NR SL: IF nextSegmentSize - firstSegment->GetSize () <= 2 || txBuffer.size == 0");
            // Add txBuffer.FirstBuffer to DataField
            dataFieldAddedSize = firstSegment->GetSize();
            dataField.push_back(firstSegment);
            firstSegment = nullptr;

            // ExtensionBit (Next_Segment - 1) = 0
            rlcHeader.PushExtensionBit(NrRlcHeader::DATA_FIELD_FOLLOWS);

            // no LengthIndicator for the last one

            nextSegmentSize -= dataFieldAddedSize;
            nextSegmentId++;

            NS_LOG_LOGIC("NR SL SDUs in TxBuffer  = " << m_txBuffer.size());
            if (!m_txBuffer.empty())
            {
                NS_LOG_LOGIC("NR SL First SDU buffer  = " << m_txBuffer.begin()->m_pdu);
                NS_LOG_LOGIC("NR SL First SDU size    = " << m_txBuffer.begin()->m_pdu->GetSize());
            }
            NS_LOG_LOGIC("NR SL Next segment size = " << nextSegmentSize);

            // nextSegmentSize <= 2 (only if txBuffer is not empty)

            // (NO more segments) → exit
            // break;
        }
        else // (firstSegment->GetSize () < m_nextSegmentSize) && (m_txBuffer.size () > 0)
        {
            NS_LOG_LOGIC("NR SL : IF firstSegment < NextSegmentSize && txBuffer.size > 0");
            // Add txBuffer.FirstBuffer to DataField
            dataFieldAddedSize = firstSegment->GetSize();
            dataField.push_back(firstSegment);

            // ExtensionBit (Next_Segment - 1) = 1
            rlcHeader.PushExtensionBit(NrRlcHeader::E_LI_FIELDS_FOLLOWS);

            // LengthIndicator (Next_Segment)  = txBuffer.FirstBuffer.length()
            rlcHeader.PushLengthIndicator(firstSegment->GetSize());

            nextSegmentSize -= ((nextSegmentId % 2) ? (2) : (1)) + dataFieldAddedSize;
            nextSegmentId++;

            NS_LOG_LOGIC("NR SL SDUs in TxBuffer  = " << m_txBuffer.size());
            if (!m_txBuffer.empty())
            {
                NS_LOG_LOGIC("NR SL First SDU buffer  = " << m_txBuffer.begin()->m_pdu);
                NS_LOG_LOGIC("NR SL First SDU size    = " << m_txBuffer.begin()->m_pdu->GetSize());
            }
            NS_LOG_LOGIC("NR SL Next segment size = " << nextSegmentSize);
            NS_LOG_LOGIC("NR SL Remove SDU from TxBuffer");

            // (more segments)
            firstSegment = m_txBuffer.begin()->m_pdu->Copy();
            firstSegmentTime = m_txBuffer.begin()->m_waitingSince;
            m_txBufferSize -= firstSegment->GetSize();
            m_txBuffer.erase(m_txBuffer.begin());
            NS_LOG_LOGIC("NR SL: txBufferSize = " << m_txBufferSize);
        }
    }

    // Build RLC header
    rlcHeader.SetSequenceNumber(m_sequenceNumber++);

    // Build RLC PDU with DataField and Header
    std::vector<Ptr<Packet>>::iterator it;
    it = dataField.begin();

    uint8_t framingInfo = 0;

    // FIRST SEGMENT
    NrRlcSduStatusTag tag;
    NS_ASSERT_MSG((*it)->PeekPacketTag(tag), "NrRlcSduStatusTag is missing for NR SL");
    (*it)->PeekPacketTag(tag);
    if ((tag.GetStatus() == NrRlcSduStatusTag::FULL_SDU) ||
        (tag.GetStatus() == NrRlcSduStatusTag::FIRST_SEGMENT))
    {
        framingInfo |= NrRlcHeader::FIRST_BYTE;
    }
    else
    {
        framingInfo |= NrRlcHeader::NO_FIRST_BYTE;
    }

    while (it < dataField.end())
    {
        NS_LOG_LOGIC("Adding SDU/segment to packet for NR SL, length = " << (*it)->GetSize());

        NS_ASSERT_MSG((*it)->PeekPacketTag(tag), "NrRlcSduStatusTag is missing for NR SL");
        (*it)->RemovePacketTag(tag);
        if (packet->GetSize() > 0)
        {
            packet->AddAtEnd(*it);
        }
        else
        {
            packet = (*it);
        }
        it++;
    }

    // LAST SEGMENT (Note: There could be only one and be the first one)
    it--;
    if ((tag.GetStatus() == NrRlcSduStatusTag::FULL_SDU) ||
        (tag.GetStatus() == NrRlcSduStatusTag::LAST_SEGMENT))
    {
        framingInfo |= NrRlcHeader::LAST_BYTE;
    }
    else
    {
        framingInfo |= NrRlcHeader::NO_LAST_BYTE;
    }

    rlcHeader.SetFramingInfo(framingInfo);

    NS_LOG_LOGIC("NR SL RLC header: " << rlcHeader);
    packet->AddHeader(rlcHeader);

    // Sender timestamp
    NrRlcTag rlcTag(Simulator::Now());
    rlcTag.SetTxRnti(m_rnti);
    packet->AddByteTag(rlcTag, 1, rlcHeader.GetSerializedSize());
    m_txPdu(m_rnti, m_lcid, packet->GetSize());

    // Send RLC PDU to MAC layer
    NS_LOG_INFO("Dequeuing packet of size " << packet->GetSize() << " on LC ID " << +m_lcid
                                            << " to MAC layer");
    auto params = NrSlMacSapProvider::NrSlRlcPduParameters(packet,
                                                           m_rnti,
                                                           m_lcid,
                                                           txOpParams.layer,
                                                           txOpParams.harqId,
                                                           txOpParams.bwpId,
                                                           m_srcL2Id,
                                                           m_dstL2Id);
    m_nrSlMacSapProvider->TransmitNrSlRlcPdu(params);

    if (!m_txBuffer.empty())
    {
        m_bsrTimer.Cancel();
        m_bsrTimer = Simulator::Schedule(MilliSeconds(10), &NrSlRlcUm::ExpireNrSlBsrTimer, this);
    }
}

void
NrSlRlcUm::DoReceiveNrSlRlcPdu(NrSlMacSapUser::NrSlReceiveRlcPduParameters rxPduParams)
{
    NS_LOG_FUNCTION(this << m_rnti << (uint32_t)m_lcid << rxPduParams.p->GetSize());

    // Receiver timestamp
    NrRlcTag rlcTag;
    Time delay;

    bool ret = rxPduParams.p->FindFirstMatchingByteTag(rlcTag);
    NS_ASSERT_MSG(ret, "NrRlcTag is missing for NR SL");

    delay = Simulator::Now() - rlcTag.GetSenderTimestamp();
    m_rxPdu(m_rnti, m_lcid, rxPduParams.p->GetSize(), delay.GetNanoSeconds());

    // 5.1.2.2 Receive operations

    // Get RLC header parameters
    NrRlcHeader rlcHeader;
    rxPduParams.p->PeekHeader(rlcHeader);
    NS_LOG_LOGIC("NR SL RLC header: " << rlcHeader);
    nr::SequenceNumber10 seqNumber = rlcHeader.GetSequenceNumber();

    // 5.1.2.2.1 General
    // The receiving UM RLC entity shall maintain a reordering window according to state variable
    // VR(UH) as follows:
    // - a SN falls within the reordering window if (VR(UH) - UM_Window_Size) <= SN < VR(UH);
    // - a SN falls outside of the reordering window otherwise.
    // When receiving an UMD PDU from lower layer, the receiving UM RLC entity shall:
    // - either discard the received UMD PDU or place it in the reception buffer (see sub
    // clause 5.1.2.2.2);
    // - if the received UMD PDU was placed in the reception buffer:
    // - update state variables, reassemble and deliver RLC SDUs to upper layer and start/stop
    // t-Reordering as needed (see sub clause 5.1.2.2.3); When t-Reordering expires, the receiving
    // UM RLC entity shall:
    // - update state variables, reassemble and deliver RLC SDUs to upper layer and start
    // t-Reordering as needed (see sub clause 5.1.2.2.4).

    // 5.1.2.2.2 Actions when an UMD PDU is received from lower layer
    // When an UMD PDU with SN = x is received from lower layer, the receiving UM RLC entity shall:
    // - if VR(UR) < x < VR(UH) and the UMD PDU with SN = x has been received before; or
    // - if (VR(UH) - UM_Window_Size) <= x < VR(UR):
    //    - discard the received UMD PDU;
    // - else:
    //    - place the received UMD PDU in the reception buffer.

    NS_ABORT_MSG_IF(rxPduParams.dstL2Id != 0 && m_channelType != NrSlRlc::STCH,
                    "The logical channel type should be set to STCH to receive Sidelink pdu");

    // 7.1 State variables
    if (this->m_channelType == NrSlRlc::STCH && !this->m_firstPduRxed)
    {
        NS_LOG_DEBUG("This is the first NR sidelink pdu. m_firstPduRxed = " << m_firstPduRxed);
        this->m_vrUr = seqNumber;
        this->m_vrUh = seqNumber;
        this->m_expectedSeqNumber = seqNumber;
        this->m_firstPduRxed = true;
    }

    NS_LOG_LOGIC("NR VR(UR) = " << m_vrUr);
    NS_LOG_LOGIC("NR SL VR(UX) = " << m_vrUx);
    NS_LOG_LOGIC("NR SL VR(UH) = " << m_vrUh);
    NS_LOG_LOGIC("NR SL SN = " << seqNumber);

    m_vrUr.SetModulusBase(m_vrUh - m_windowSize);
    m_vrUh.SetModulusBase(m_vrUh - m_windowSize);
    seqNumber.SetModulusBase(m_vrUh - m_windowSize);

    if (((m_vrUr < seqNumber) && (seqNumber < m_vrUh) &&
         (m_rxBuffer.count(seqNumber.GetValue()) > 0)) ||
        (((m_vrUh - m_windowSize) <= seqNumber) && (seqNumber < m_vrUr)))
    {
        NS_LOG_LOGIC("NR SL PDU discarded");
        rxPduParams.p = nullptr;
        return;
    }
    else
    {
        NS_LOG_LOGIC("NR SL Place PDU in the reception buffer");
        m_rxBuffer[seqNumber.GetValue()] = rxPduParams.p;
    }

    // 5.1.2.2.3 Actions when an UMD PDU is placed in the reception buffer
    // When an UMD PDU with SN = x is placed in the reception buffer, the receiving UM RLC entity
    // shall:
    // - if rlc-OutOfOrderDelivery is configured:
    //   - if all byte segments of the UMD PDU are received:
    //   - reassemble the RLC SDU using the byte segments of the UMD PDU,
    //     remove RLC headers when doing so and deliver the reassembled RLC
    //     SDU to upper layer if not delivered before;

    if (m_outOfOrderDelivery)
    {
        // Keep a null entry so that VR(UR) can advance over this SN and a later
        // duplicate is recognized as already received.
        auto& entry = m_rxBuffer[seqNumber.GetValue()];
        NrSlReassembleAndDeliver(entry);
        entry = nullptr;
    }

    // - if x falls outside of the reordering window:
    //    - update VR(UH) to x + 1;
    //    - reassemble RLC SDUs from any UMD PDUs with SN that falls outside of the reordering
    //    window, remove
    //      RLC headers when doing so and deliver the reassembled RLC SDUs to upper layer in
    //      ascending order of the RLC SN if not delivered before;
    //    - if VR(UR) falls outside of the reordering window:
    //        - set VR(UR) to (VR(UH) - UM_Window_Size);

    if (!IsInsideReorderingWindow(seqNumber))
    {
        NS_LOG_LOGIC("NR SL SN is outside the reordering window");

        m_vrUh = seqNumber + 1;
        NS_LOG_LOGIC("New VR(UH) = " << m_vrUh);

        NrSlReassembleOutsideWindow();

        if (!IsInsideReorderingWindow(m_vrUr))
        {
            m_vrUr = m_vrUh - m_windowSize;
            NS_LOG_LOGIC("NR SL VR(UR) is outside the reordering window");
            NS_LOG_LOGIC("NR SL New VR(UR) = " << m_vrUr);
        }
    }

    // - if the reception buffer contains an UMD PDU with SN = VR(UR):
    //    - update VR(UR) to the SN of the first UMD PDU with SN > current VR(UR) that has not been
    //    received;
    //    - reassemble RLC SDUs from any UMD PDUs with SN < updated VR(UR), remove RLC headers when
    //    doing
    //      so and deliver the reassembled RLC SDUs to upper layer in ascending order of the RLC SN
    //      if not delivered before;

    if (m_rxBuffer.count(m_vrUr.GetValue()) > 0)
    {
        NS_LOG_LOGIC("NR SL Reception buffer contains SN = " << m_vrUr);

        nr::SequenceNumber10 oldVrUr = m_vrUr;

        nr::SequenceNumber10 newVrUr = m_vrUr + 1;
        while (m_rxBuffer.count(newVrUr.GetValue()) > 0)
        {
            newVrUr++;
        }
        m_vrUr = newVrUr;
        NS_LOG_LOGIC("NR SL New VR(UR) = " << m_vrUr);

        NrSlReassembleSnInterval(oldVrUr, m_vrUr);
    }

    // m_vrUh can change previously, set new modulus base
    // for the t-Reordering timer-related comparisons
    m_vrUr.SetModulusBase(m_vrUh - m_windowSize);
    m_vrUx.SetModulusBase(m_vrUh - m_windowSize);
    m_vrUh.SetModulusBase(m_vrUh - m_windowSize);

    // - if t-Reordering is running:
    //    - if VR(UX) <= VR(UR); or
    //    - if VR(UX) falls outside of the reordering window and VR(UX) is not equal to VR(UH)::
    //        - stop and reset t-Reordering;
    if (m_reorderingTimer.IsPending())
    {
        NS_LOG_LOGIC("NR SL Reordering timer is running");

        if ((m_vrUx <= m_vrUr) || ((!IsInsideReorderingWindow(m_vrUx)) && (m_vrUx != m_vrUh)))
        {
            NS_LOG_LOGIC("NR Sl Stop reordering timer");
            m_reorderingTimer.Cancel();
        }
    }

    // - if t-Reordering is not running (includes the case when t-Reordering is stopped due to
    // actions above):
    //    - if VR(UH) > VR(UR):
    //        - start t-Reordering;
    //        - set VR(UX) to VR(UH).
    if (!m_reorderingTimer.IsPending())
    {
        NS_LOG_LOGIC("NR SL Reordering timer is not running");

        if (m_vrUh > m_vrUr)
        {
            NS_LOG_LOGIC("NR SL VR(UH) > VR(UR)");
            NS_LOG_LOGIC("NR SL Start reordering timer");
            m_reorderingTimer = Simulator::Schedule(m_reorderingTimerValue,
                                                    &NrSlRlcUm::ExpireNrSlReorderingTimer,
                                                    this);
            m_vrUx = m_vrUh;
            NS_LOG_LOGIC("NR SL New VR(UX) = " << m_vrUx);
        }
    }
}

void
NrSlRlcUm::NrSlReassembleOutsideWindow()
{
    NS_LOG_LOGIC("NR SL Reassemble Outside Window");

    // Scan in SN order from VR(UR), which may wrap past the highest buffer key
    auto it = m_rxBuffer.lower_bound(m_vrUr.GetValue());

    for (size_t remaining = m_rxBuffer.size(); remaining > 0; remaining--)
    {
        if (it == m_rxBuffer.end())
        {
            it = m_rxBuffer.begin();
        }

        if (IsInsideReorderingWindow(nr::SequenceNumber10(it->first)))
        {
            break;
        }

        NS_LOG_LOGIC("NR SL SN = " << it->first);

        // A null entry was already delivered out of order
        if (it->second)
        {
            NrSlReassembleAndDeliver(it->second);
        }

        it = m_rxBuffer.erase(it);
    }

    if (it != m_rxBuffer.end())
    {
        NS_LOG_LOGIC("NR SL (SN = " << it->first << ") is inside the reordering window");
    }
}

void
NrSlRlcUm::NrSlReassembleSnInterval(nr::SequenceNumber10 lowSeqNumber,
                                    nr::SequenceNumber10 highSeqNumber)
{
    NS_LOG_LOGIC("NR SL Reassemble SN between " << lowSeqNumber << " and " << highSeqNumber);

    std::map<uint16_t, Ptr<Packet>>::iterator it;

    nr::SequenceNumber10 reassembleSn = lowSeqNumber;
    NS_LOG_LOGIC("NR SL reassembleSN = " << reassembleSn);
    NS_LOG_LOGIC("NR SL highSeqNumber = " << highSeqNumber);
    while (reassembleSn < highSeqNumber)
    {
        NS_LOG_LOGIC("NR SL reassembleSn < highSeqNumber");
        it = m_rxBuffer.find(reassembleSn.GetValue());
        if (it != m_rxBuffer.end())
        {
            NS_LOG_LOGIC("NR Sl SN = " << it->first);

            // A null entry was already delivered out of order
            if (it->second)
            {
                NrSlReassembleAndDeliver(it->second);
            }

            m_rxBuffer.erase(it);
        }

        reassembleSn++;
    }
}

void
NrSlRlcUm::NrSlReassembleAndDeliver(Ptr<Packet> packet)
{
    NrRlcHeader rlcHeader;
    packet->RemoveHeader(rlcHeader);
    const uint8_t framingInfo = rlcHeader.GetFramingInfo();
    const nr::SequenceNumber10 currSeqNumber = rlcHeader.GetSequenceNumber();
    const bool expectedSnLost = (currSeqNumber != m_expectedSeqNumber);
    NS_LOG_LOGIC("NR SL expected SN = " << m_expectedSeqNumber << ", current SN = " << currSeqNumber
                                        << ", FI = " << (uint16_t)framingInfo
                                        << ", reassembling state = " << m_reassemblingState);
    m_expectedSeqNumber = currSeqNumber + 1;

    SplitDataFields(rlcHeader, packet, m_sdusBuffer);

    m_reassemblingState = ReassembleSdus(m_sdusBuffer,
                                         m_keepS0,
                                         (framingInfo & NrRlcHeader::NO_FIRST_BYTE) != 0,
                                         (framingInfo & NrRlcHeader::NO_LAST_BYTE) == 0,
                                         !expectedSnLost)
                              ? WAITING_SI_SF
                              : WAITING_S0_FULL;
}

} // namespace ns3
