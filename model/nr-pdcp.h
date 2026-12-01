// Copyright (c) 2011-2012 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only
//
// Author: Manuel Requena <manuel.requena@cttc.es>

#ifndef NR_PDCP_H
#define NR_PDCP_H

#include "nr-pdcp-sap.h"
#include "nr-rlc-sap.h"

#include "ns3/event-id.h"
#include "ns3/nr-export.h"
#include "ns3/nstime.h"
#include "ns3/object.h"
#include "ns3/trace-source-accessor.h"
#include "ns3/traced-value.h"

#include <map>

namespace ns3
{

/**
 * PDCP entity. The transmitting side numbers the SDUs with a COUNT, made of a hyper frame number
 * (HFN) and a SN of 12 or 18 bits. The receiving side follows 3GPP TS 38.323 clause 5.2.2: it
 * derives the COUNT of each PDU from RX_DELIV, discards the duplicates and what arrives below
 * RX_DELIV, and delivers in ascending order of COUNT, waiting for a missing PDU until t-Reordering
 * expires, or delivers each SDU at once if outOfOrderDelivery is configured. The RRC configures
 * the SN lengths, t-Reordering and outOfOrderDelivery (the PDCP-Config of 3GPP TS 38.331). The
 * ciphering, the integrity protection, the header compression and the MAC-I of the SRBs are not
 * modeled.
 */
class NR_EXPORT NrPdcp : public Object // SimpleRefCount<NrPdcp>
{
    /// allow NrPdcpSpecificNrRlcSapUser class friend access
    friend class NrPdcpSpecificNrRlcSapUser;
    /// allow NrPdcpSpecificNrPdcpSapProvider<NrPdcp> class friend access
    friend class NrPdcpSpecificNrPdcpSapProvider<NrPdcp>;

  public:
    NrPdcp();
    ~NrPdcp() override;
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    void DoDispose() override;

    /**
     *
     *
     * @param rnti
     */
    void SetRnti(uint16_t rnti);

    /**
     *
     *
     * @param lcId
     */
    void SetLcId(uint8_t lcId);

    /**
     *
     *
     * @param s the PDCP SAP user to be used by this NR_PDCP
     */
    void SetNrPdcpSapUser(NrPdcpSapUser* s);

    /**
     *
     *
     * @return the PDCP SAP Provider interface offered to the RRC by this NR_PDCP
     */
    NrPdcpSapProvider* GetNrPdcpSapProvider();

    /**
     *
     *
     * @param s the RLC SAP Provider to be used by this NR_PDCP
     */
    void SetNrRlcSapProvider(NrRlcSapProvider* s);

    /**
     *
     *
     * @return the RLC SAP User interface offered to the RLC by this NR_PDCP
     */
    NrRlcSapUser* GetNrRlcSapUser();

    /// the number of SNs of 12 bits
    static const uint16_t MAX_PDCP_SN = 4096;

    /**
     * The state that the PDCP of an AM DRB keeps across a handover (the COUNT values of the SN
     * STATUS TRANSFER, 3GPP TS 38.423 clause 9.1.1.4)
     */
    struct NR_EXPORT Status
    {
        uint32_t txCount{0}; ///< TX_NEXT, the COUNT of the next PDCP SDU to transmit
        uint32_t rxCount{0}; ///< RX_DELIV, the COUNT of the first PDCP SDU not yet delivered
    };

    /**
     * Set the length of the SNs that this entity transmits and receives (pdcp-SN-SizeUL and
     * pdcp-SN-SizeDL of the PDCP-Config, 3GPP TS 38.331)
     *
     * @param txBits 12 or 18
     * @param rxBits 12 or 18
     */
    void SetSnLength(uint8_t txBits, uint8_t rxBits);

    /**
     * Set the value of t-Reordering (3GPP TS 38.323 clause 7.3). Time::Max () stands for the
     * infinity that the UE applies when the field is absent (3GPP TS 38.331, PDCP-Config). If
     * t-Reordering is running, it restarts with the new value and RX_REORD = RX_NEXT (clause
     * 5.2.2.3).
     *
     * @param tReordering the value of t-Reordering
     */
    void SetTReordering(Time tReordering);

    /**
     * Set whether outOfOrderDelivery is configured (3GPP TS 38.323 clause 5.2.2.1)
     *
     * @param outOfOrderDelivery whether to deliver each SDU at once
     */
    void SetOutOfOrderDelivery(bool outOfOrderDelivery);

    /**
     * Re-establish the entity as 3GPP TS 38.323 clause 5.1.2 does for an SRB or a UM DRB: stop
     * t-Reordering, deliver the stored SDUs in ascending order of COUNT (a UM DRB) or discard
     * them (an SRB), and set TX_NEXT, RX_NEXT and RX_DELIV to their initial values.
     *
     * @param deliverStoredSdus true for a UM DRB, false for an SRB
     */
    void Reestablish(bool deliverStoredSdus);

    /**
     * Take over the state of the entity of an AM DRB that the RRC re-creates at a handover, which
     * 3GPP TS 38.323 clause 5.1.2 keeps: TX_NEXT, RX_NEXT, RX_DELIV, the stored SDUs and
     * t-Reordering, which keeps running until the instant it was due.
     *
     * @param other the entity that the new one replaces, left empty
     */
    void TakeOverStateFrom(Ptr<NrPdcp> other);

    /**
     *
     * @return the current status of the PDCP
     */
    Status GetStatus() const;

    /**
     * Set the status of the PDCP
     *
     * @param s
     */
    void SetStatus(Status s);

    /**
     * TracedCallback for PDU transmission event.
     *
     * @param [in] rnti The C-RNTI identifying the UE.
     * @param [in] lcid The logical channel id corresponding to
     *             the sending RLC instance.
     * @param [in] size Packet size.
     */
    typedef void (*PduTxTracedCallback)(uint16_t rnti, uint8_t lcid, uint32_t size);

    /**
     * TracedCallback signature for PDU receive event.
     *
     * @param [in] rnti The C-RNTI identifying the UE.
     * @param [in] lcid The logical channel id corresponding to
     *             the sending RLC instance.
     * @param [in] size Packet size.
     * @param [in] delay Delay since packet sent, in ns..
     */
    typedef void (*PduRxTracedCallback)(const uint16_t rnti,
                                        const uint8_t lcid,
                                        const uint32_t size,
                                        const uint64_t delay);

  protected:
    /**
     * Interface provided to upper RRC entity
     *
     * @param params the TransmitPdcpSduParameters
     */
    virtual void DoTransmitPdcpSdu(NrPdcpSapProvider::TransmitPdcpSduParameters params);

    NrPdcpSapUser* m_pdcpSapUser;         ///< PDCP SAP user
    NrPdcpSapProvider* m_pdcpSapProvider; ///< PDCP SAP provider

    /**
     * Interface provided to lower RLC entity
     *
     * @param p packet
     */
    virtual void DoReceivePdu(Ptr<Packet> p);

    NrRlcSapUser* m_rlcSapUser;         ///< RLC SAP user
    NrRlcSapProvider* m_rlcSapProvider; ///< RLC SAP provider

    uint16_t m_rnti; ///< RNTI
    uint8_t m_lcid;  ///< LCID

    /**
     * Used to inform of a PDU delivery to the RLC SAP provider.
     * The parameters are RNTI, LCID and bytes delivered
     */
    TracedCallback<uint16_t, uint8_t, uint32_t> m_txPdu;
    /**
     * Used to inform of a PDU reception from the RLC SAP user.
     * The parameters are RNTI, LCID, bytes delivered and delivery delay in nanoseconds.
     */
    TracedCallback<uint16_t, uint8_t, uint32_t, uint64_t> m_rxPdu;

  private:
    /// A PDCP SDU in the reception buffer
    struct StoredSdu
    {
        Ptr<Packet> sdu;       ///< the SDU, null once delivered
        bool delivered{false}; ///< whether it was delivered out of order already
    };

    /**
     * Deliver an SDU to the upper layer
     *
     * @param sdu the SDU
     */
    void DeliverToUpperLayer(Ptr<Packet> sdu);

    /**
     * Deliver the stored SDUs with consecutive COUNT values from RX_DELIV on and update RX_DELIV
     * to the first COUNT not received (3GPP TS 38.323 clauses 5.2.2.1 and 5.2.2.2)
     */
    void DeliverConsecutiveFromRxDeliv();

    /// Called when t-Reordering expires (3GPP TS 38.323 clause 5.2.2.2)
    void ExpireReordering();

    /// Start t-Reordering if RX_DELIV < RX_NEXT, unless it is infinite (clause 5.2.2.1)
    void StartReorderingIfNeeded();

    // State variables (3GPP TS 38.323 clause 7.1), as COUNT values
    uint32_t m_txNext{0};    ///< TX_NEXT
    uint32_t m_rxNext{0};    ///< RX_NEXT
    uint32_t m_rxDeliv{0};   ///< RX_DELIV
    uint32_t m_rxReorder{0}; ///< RX_REORD

    uint8_t m_txSnLength{12};                 ///< length of the transmitted SNs, in bits
    uint8_t m_rxSnLength{12};                 ///< length of the received SNs, in bits
    Time m_tReordering{MilliSeconds(100)};    ///< t-Reordering (Time::Max () for infinity)
    bool m_outOfOrderDelivery{false};         ///< whether outOfOrderDelivery is configured
    std::map<uint32_t, StoredSdu> m_rxBuffer; ///< the reception buffer, by COUNT

    EventId m_reorderingTimer; ///< t-Reordering, scheduled only when it is finite

    /**
     * Whether the timer t-Reordering is running (TS 38.323 clause 5.2.2.1), finite or infinite:
     * it starts when a COUNT is missing and stops when the hole is filled or it expires. This is
     * the state of the timer, not a configuration: outOfOrderDelivery decides the delivery
     */
    bool m_reorderingRunning{false};
};

} // namespace ns3

#endif // NR_PDCP_H
