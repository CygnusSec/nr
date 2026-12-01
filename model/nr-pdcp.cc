// Copyright (c) 2011-2012 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only
//
// Author: Manuel Requena <manuel.requena@cttc.es>

#include "nr-pdcp.h"

#include "nr-pdcp-header.h"
#include "nr-pdcp-sap.h"
#include "nr-pdcp-tag.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/simulator.h"

#include <algorithm>
#include <limits>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrPdcp");

/// NrPdcpSpecificNrRlcSapUser class
class NrPdcpSpecificNrRlcSapUser : public NrRlcSapUser
{
  public:
    /**
     * Constructor
     *
     * @param pdcp PDCP
     */
    NrPdcpSpecificNrRlcSapUser(NrPdcp* pdcp);

    // Interface provided to lower RLC entity (implemented from NrRlcSapUser)
    void ReceivePdcpPdu(Ptr<Packet> p) override;

  private:
    NrPdcpSpecificNrRlcSapUser();
    NrPdcp* m_pdcp; ///< the PDCP
};

NrPdcpSpecificNrRlcSapUser::NrPdcpSpecificNrRlcSapUser(NrPdcp* pdcp)
    : m_pdcp(pdcp)
{
}

NrPdcpSpecificNrRlcSapUser::NrPdcpSpecificNrRlcSapUser()
{
}

void
NrPdcpSpecificNrRlcSapUser::ReceivePdcpPdu(Ptr<Packet> p)
{
    m_pdcp->DoReceivePdu(p);
}

///////////////////////////////////////

NS_OBJECT_ENSURE_REGISTERED(NrPdcp);

NrPdcp::NrPdcp()
    : m_pdcpSapUser(nullptr),
      m_rlcSapProvider(nullptr),
      m_rnti(0),
      m_lcid(0)
{
    NS_LOG_FUNCTION(this);
    m_pdcpSapProvider = new NrPdcpSpecificNrPdcpSapProvider<NrPdcp>(this);
    m_rlcSapUser = new NrPdcpSpecificNrRlcSapUser(this);
}

NrPdcp::~NrPdcp()
{
    NS_LOG_FUNCTION(this);
}

TypeId
NrPdcp::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrPdcp")
                            .SetParent<Object>()
                            .SetGroupName("Nr")
                            .AddTraceSource("TxPDU",
                                            "PDU transmission notified to the RLC.",
                                            MakeTraceSourceAccessor(&NrPdcp::m_txPdu),
                                            "ns3::NrPdcp::PduTxTracedCallback")
                            .AddTraceSource("RxPDU",
                                            "PDU received.",
                                            MakeTraceSourceAccessor(&NrPdcp::m_rxPdu),
                                            "ns3::NrPdcp::PduRxTracedCallback");
    return tid;
}

void
NrPdcp::DoDispose()
{
    NS_LOG_FUNCTION(this);
    m_reorderingTimer.Cancel();
    m_reorderingRunning = false;
    m_rxBuffer.clear();
    delete (m_pdcpSapProvider);
    delete (m_rlcSapUser);
}

void
NrPdcp::SetRnti(uint16_t rnti)
{
    NS_LOG_FUNCTION(this << (uint32_t)rnti);
    m_rnti = rnti;
}

void
NrPdcp::SetLcId(uint8_t lcId)
{
    NS_LOG_FUNCTION(this << (uint32_t)lcId);
    m_lcid = lcId;
}

void
NrPdcp::SetNrPdcpSapUser(NrPdcpSapUser* s)
{
    NS_LOG_FUNCTION(this << s);
    m_pdcpSapUser = s;
}

NrPdcpSapProvider*
NrPdcp::GetNrPdcpSapProvider()
{
    NS_LOG_FUNCTION(this);
    return m_pdcpSapProvider;
}

void
NrPdcp::SetNrRlcSapProvider(NrRlcSapProvider* s)
{
    NS_LOG_FUNCTION(this << s);
    m_rlcSapProvider = s;
}

NrRlcSapUser*
NrPdcp::GetNrRlcSapUser()
{
    NS_LOG_FUNCTION(this);
    return m_rlcSapUser;
}

NrPdcp::Status
NrPdcp::GetStatus() const
{
    Status s;
    s.txCount = m_txNext;
    s.rxCount = m_rxDeliv;
    return s;
}

void
NrPdcp::SetStatus(Status s)
{
    NS_LOG_FUNCTION(this << s.txCount << s.rxCount);
    m_reorderingTimer.Cancel();
    m_reorderingRunning = false;
    m_rxBuffer.clear();
    m_txNext = s.txCount;
    m_rxNext = s.rxCount;
    m_rxDeliv = s.rxCount;
    m_rxReorder = s.rxCount;
}

void
NrPdcp::SetSnLength(uint8_t txBits, uint8_t rxBits)
{
    NS_LOG_FUNCTION(this << +txBits << +rxBits);
    NS_ABORT_MSG_IF((txBits != 12 && txBits != 18) || (rxBits != 12 && rxBits != 18),
                    "the PDCP SN has 12 or 18 bits (TS 38.331, PDCP-Config)");
    m_txSnLength = txBits;
    m_rxSnLength = rxBits;
}

void
NrPdcp::SetTReordering(Time tReordering)
{
    NS_LOG_FUNCTION(this << tReordering);
    NS_ABORT_MSG_IF(tReordering.IsStrictlyNegative(), "t-Reordering cannot be negative");
    m_tReordering = tReordering;
    // TS 38.323 clause 5.2.2.3: a t-Reordering reconfigured while it runs restarts from RX_NEXT
    if (m_reorderingRunning)
    {
        m_reorderingTimer.Cancel();
        m_rxReorder = m_rxNext;
        if (m_tReordering != Time::Max())
        {
            m_reorderingTimer = Simulator::Schedule(m_tReordering, &NrPdcp::ExpireReordering, this);
        }
    }
}

void
NrPdcp::SetOutOfOrderDelivery(bool outOfOrderDelivery)
{
    NS_LOG_FUNCTION(this << outOfOrderDelivery);
    m_outOfOrderDelivery = outOfOrderDelivery;
}

void
NrPdcp::Reestablish(bool deliverStoredSdus)
{
    NS_LOG_FUNCTION(this << deliverStoredSdus);
    // TS 38.323 clause 5.1.2, for the SRBs and the UM DRBs
    m_reorderingTimer.Cancel();
    m_reorderingRunning = false;
    if (deliverStoredSdus)
    {
        for (auto& [count, stored] : m_rxBuffer)
        {
            if (!stored.delivered)
            {
                DeliverToUpperLayer(stored.sdu);
            }
        }
    }
    m_rxBuffer.clear();
    m_txNext = 0;
    m_rxNext = 0;
    m_rxDeliv = 0;
    m_rxReorder = 0;
}

void
NrPdcp::TakeOverStateFrom(Ptr<NrPdcp> other)
{
    NS_LOG_FUNCTION(this << other);
    // TS 38.323 clause 5.1.2, for the AM DRBs: the state and the stored SDUs carry on, and so
    // does t-Reordering
    m_reorderingTimer.Cancel();
    m_txNext = other->m_txNext;
    m_rxNext = other->m_rxNext;
    m_rxDeliv = other->m_rxDeliv;
    m_rxReorder = other->m_rxReorder;
    m_rxBuffer = std::move(other->m_rxBuffer);
    other->m_rxBuffer.clear();
    m_reorderingRunning = other->m_reorderingRunning;
    other->m_reorderingRunning = false;
    if (other->m_reorderingTimer.IsPending())
    {
        m_reorderingTimer = Simulator::Schedule(Simulator::GetDelayLeft(other->m_reorderingTimer),
                                                &NrPdcp::ExpireReordering,
                                                this);
        other->m_reorderingTimer.Cancel();
    }
}

////////////////////////////////////////

void
NrPdcp::DoTransmitPdcpSdu(NrPdcpSapProvider::TransmitPdcpSduParameters params)
{
    NS_LOG_FUNCTION(this << m_rnti << static_cast<uint16_t>(m_lcid) << params.pdcpSdu->GetSize());
    Ptr<Packet> p = params.pdcpSdu;

    // An SDU that the RLC entity would discard on arrival is dropped before this entity takes
    // it, as queue management above the PDCP, which TS 38.323 does not define. This entity then
    // associates a COUNT with every SDU that it takes (clause 5.2.1), and no SDU with a COUNT is
    // discarded below it, which would leave a SN gap at the receiver (clause 5.3, NOTE 2)
    NrPdcpHeader pdcpHeader;
    pdcpHeader.SetSnLength(m_txSnLength);
    if (!m_rlcSapProvider->AdmitPdcpSdu(p, p->GetSize() + pdcpHeader.GetSerializedSize()))
    {
        NS_LOG_LOGIC("The RLC entity does not take the SDU, dropped without a COUNT");
        return;
    }

    // Sender timestamp
    NrPdcpTag pdcpTag(Simulator::Now());

    // TS 38.323 clause 5.2.1: the COUNT of the SDU is TX_NEXT, and its SN the low bits of it
    pdcpHeader.SetSequenceNumber(m_txNext);
    m_txNext++;

    pdcpHeader.SetDcBit(NrPdcpHeader::DATA_PDU);
    p->AddHeader(pdcpHeader);
    p->AddByteTag(pdcpTag, 1, pdcpHeader.GetSerializedSize());

    m_txPdu(m_rnti, m_lcid, p->GetSize());

    NrRlcSapProvider::TransmitPdcpPduParameters txParams;
    txParams.rnti = m_rnti;
    txParams.lcid = m_lcid;
    txParams.pdcpPdu = p;

    NS_LOG_INFO("Transmitting PDCP PDU with header: " << pdcpHeader);
    m_rlcSapProvider->TransmitPdcpPdu(txParams);
}

void
NrPdcp::DoReceivePdu(Ptr<Packet> p)
{
    NS_LOG_FUNCTION(this << m_rnti << (uint32_t)m_lcid << p->GetSize());

    // Receiver timestamp
    NrPdcpTag pdcpTag;
    Time delay;
    p->FindFirstMatchingByteTag(pdcpTag);
    delay = Simulator::Now() - pdcpTag.GetSenderTimestamp();
    m_rxPdu(m_rnti, m_lcid, p->GetSize(), delay.GetNanoSeconds());

    NrPdcpHeader pdcpHeader;
    pdcpHeader.SetSnLength(m_rxSnLength);
    p->RemoveHeader(pdcpHeader);
    NS_LOG_LOGIC("PDCP header: " << pdcpHeader);

    // TS 38.323 clause 5.2.2.1: the COUNT of the received PDU, from the HFN of RX_DELIV and the
    // window of half the SN space
    const int64_t rcvdSn = pdcpHeader.GetSequenceNumber();
    const int64_t window = int64_t{1} << (m_rxSnLength - 1);
    const int64_t snMask = (int64_t{1} << m_rxSnLength) - 1;
    const int64_t delivSn = m_rxDeliv & snMask;
    const int64_t delivHfn = m_rxDeliv >> m_rxSnLength;
    int64_t rcvdHfn = delivHfn;
    if (rcvdSn < delivSn - window)
    {
        rcvdHfn = delivHfn + 1;
    }
    else if (rcvdSn >= delivSn + window)
    {
        rcvdHfn = delivHfn - 1;
    }
    const int64_t rcvdCount = (rcvdHfn << m_rxSnLength) | rcvdSn;

    if (rcvdHfn < 0 || rcvdCount < m_rxDeliv || m_rxBuffer.count(rcvdCount) > 0 ||
        rcvdCount > std::numeric_limits<uint32_t>::max())
    {
        NS_LOG_LOGIC("Discarding the PDU with COUNT " << rcvdCount << ", RX_DELIV " << m_rxDeliv
                                                      << ": received before or out of the window");
        return;
    }
    const auto count = static_cast<uint32_t>(rcvdCount);
    NS_LOG_LOGIC("Storing the SDU with COUNT " << count);
    m_rxBuffer[count].sdu = p;
    if (count >= m_rxNext)
    {
        m_rxNext = count + 1;
    }
    if (m_outOfOrderDelivery)
    {
        DeliverToUpperLayer(p);
        m_rxBuffer[count].sdu = nullptr;
        m_rxBuffer[count].delivered = true;
    }
    if (count == m_rxDeliv)
    {
        DeliverConsecutiveFromRxDeliv();
    }
    if (m_reorderingRunning && m_rxDeliv >= m_rxReorder)
    {
        m_reorderingTimer.Cancel();
        m_reorderingRunning = false;
    }
    StartReorderingIfNeeded();
}

void
NrPdcp::DeliverToUpperLayer(Ptr<Packet> sdu)
{
    NS_LOG_FUNCTION(this << sdu);
    NrPdcpSapUser::ReceivePdcpSduParameters params;
    params.pdcpSdu = sdu;
    params.rnti = m_rnti;
    params.lcid = m_lcid;
    m_pdcpSapUser->ReceivePdcpSdu(params);
}

void
NrPdcp::DeliverConsecutiveFromRxDeliv()
{
    NS_LOG_FUNCTION(this);
    for (auto it = m_rxBuffer.find(m_rxDeliv); it != m_rxBuffer.end() && it->first == m_rxDeliv;
         it = m_rxBuffer.find(m_rxDeliv))
    {
        if (!it->second.delivered)
        {
            DeliverToUpperLayer(it->second.sdu);
        }
        m_rxBuffer.erase(it);
        m_rxDeliv++;
    }
    NS_LOG_LOGIC("RX_DELIV " << m_rxDeliv);
}

void
NrPdcp::StartReorderingIfNeeded()
{
    if (!m_reorderingRunning && m_rxDeliv < m_rxNext)
    {
        m_rxReorder = m_rxNext;
        m_reorderingRunning = true;
        if (m_tReordering != Time::Max())
        {
            NS_LOG_LOGIC("Starting t-Reordering, RX_REORD " << m_rxReorder);
            m_reorderingTimer = Simulator::Schedule(m_tReordering, &NrPdcp::ExpireReordering, this);
        }
    }
}

void
NrPdcp::ExpireReordering()
{
    NS_LOG_FUNCTION(this << m_rxReorder);
    m_reorderingRunning = false;
    // TS 38.323 clause 5.2.2.2: deliver what is stored below RX_REORD, then the consecutive SDUs
    // from RX_REORD on, and update RX_DELIV to the first COUNT not received from RX_REORD on
    for (auto it = m_rxBuffer.begin(); it != m_rxBuffer.end() && it->first < m_rxReorder;)
    {
        if (!it->second.delivered)
        {
            DeliverToUpperLayer(it->second.sdu);
        }
        it = m_rxBuffer.erase(it);
    }
    m_rxDeliv = std::max(m_rxDeliv, m_rxReorder);
    DeliverConsecutiveFromRxDeliv();
    StartReorderingIfNeeded();
}

} // namespace ns3
