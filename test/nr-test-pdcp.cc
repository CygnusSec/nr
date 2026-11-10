// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "nr-simple-helper.h"
#include "nr-test-entities.h"

#include "ns3/boolean.h"
#include "ns3/error-model.h"
#include "ns3/net-device-container.h"
#include "ns3/node-container.h"
#include "ns3/nr-pdcp-header.h"
#include "ns3/nr-pdcp-sap.h"
#include "ns3/nr-pdcp.h"
#include "ns3/nr-rlc-sap.h"
#include "ns3/nstime.h"
#include "ns3/packet.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"
#include "ns3/string.h"
#include "ns3/test.h"
#include "ns3/uinteger.h"

#include <algorithm>
#include <cstdint>
#include <list>
#include <set>
#include <string>
#include <vector>

/**
 * @file
 * @ingroup nr-test
 *
 * The PDCP of TS 38.323: the data PDU with a SN of 12 and of 18 bits (clauses 6.2.2.2 and
 * 6.2.2.3), the COUNT of the transmitted SDUs (clause 5.2.1), the reception with its window, its
 * discard of duplicates, its in-order delivery and t-Reordering (clauses 5.2.2.1 to 5.2.2.3), the
 * out-of-order delivery, the wrap of the SN into the HFN, and the re-establishment of clause
 * 5.1.2. A system suite then loses a PDU over RLC UM and checks that the SDUs behind it wait for
 * t-Reordering, and only for it.
 */

namespace ns3
{

namespace
{

/**
 * @ingroup nr-test
 *
 * The lower and upper layers of the PDCP entities under test: the lower layer keeps every PDU
 * that an entity submits, for the test to hand over in any order, and refuses the SDUs whose
 * identities the test lists. The upper layer records the identity of every SDU that an entity
 * delivers.
 */
class NrPdcpTestLayers : public NrRlcSapProvider, public NrPdcpSapUser
{
  public:
    void TransmitPdcpPdu(TransmitPdcpPduParameters params) override
    {
        m_pdus.push_back(params.pdcpPdu);
    }

    bool AdmitPdcpSdu(Ptr<const Packet> sdu, uint32_t pduSize) override
    {
        return m_refused.count(ReadIdentity(sdu)) == 0;
    }

    void ReceivePdcpSdu(ReceivePdcpSduParameters params) override
    {
        m_delivered.push_back(ReadIdentity(params.pdcpSdu));
    }

    /**
     * Read the identity that the first 4 bytes of an SDU carry.
     *
     * @param sdu the SDU
     * @return the identity
     */
    static uint32_t ReadIdentity(Ptr<const Packet> sdu)
    {
        uint8_t buf[4];
        sdu->CopyData(buf, sizeof(buf));
        return buf[0] | (buf[1] << 8) | (buf[2] << 16) | (static_cast<uint32_t>(buf[3]) << 24);
    }

    std::vector<Ptr<Packet>> m_pdus;   ///< the PDUs submitted to the lower layer, in order
    std::vector<uint32_t> m_delivered; ///< the identities of the delivered SDUs, in order
    std::set<uint32_t> m_refused;      ///< the identities of the SDUs that the lower layer refuses
};

/**
 * Create a PDCP entity linked to the test layers.
 *
 * @param layers the lower and upper layers
 * @param snLength the length of the SN in both directions, 12 or 18 bits
 * @param tReordering t-Reordering, Time::Max () for infinity
 * @param outOfOrderDelivery whether outOfOrderDelivery is configured
 * @return the entity
 */
Ptr<NrPdcp>
CreatePdcp(NrPdcpTestLayers& layers, uint8_t snLength, Time tReordering, bool outOfOrderDelivery)
{
    Ptr<NrPdcp> pdcp = CreateObject<NrPdcp>();
    pdcp->SetRnti(1);
    pdcp->SetLcId(4);
    pdcp->SetSnLength(snLength, snLength);
    pdcp->SetTReordering(tReordering);
    pdcp->SetOutOfOrderDelivery(outOfOrderDelivery);
    pdcp->SetNrRlcSapProvider(&layers);
    pdcp->SetNrPdcpSapUser(&layers);
    return pdcp;
}

/**
 * Transmit an SDU whose 4 bytes carry its identity.
 *
 * @param pdcp the transmitting entity
 * @param id the identity of the SDU
 */
void
Transmit(Ptr<NrPdcp> pdcp, uint32_t id)
{
    uint8_t buf[4] = {static_cast<uint8_t>(id),
                      static_cast<uint8_t>(id >> 8),
                      static_cast<uint8_t>(id >> 16),
                      static_cast<uint8_t>(id >> 24)};
    NrPdcpSapProvider::TransmitPdcpSduParameters params;
    params.pdcpSdu = Create<Packet>(buf, sizeof(buf));
    params.rnti = 1;
    params.lcid = 4;
    pdcp->GetNrPdcpSapProvider()->TransmitPdcpSdu(params);
}

/**
 * Hand a copy of a PDU to a receiving entity, as the RLC does.
 *
 * @param pdcp the receiving entity
 * @param pdu the PDU
 */
void
Receive(Ptr<NrPdcp> pdcp, Ptr<const Packet> pdu)
{
    pdcp->GetNrRlcSapUser()->ReceivePdcpPdu(pdu->Copy());
}

} // namespace

/**
 * @ingroup nr-test
 *
 * The data PDU of a DRB carries the D/C bit, the reserved bits and a SN of 12 bits in 2 bytes
 * (TS 38.323 clause 6.2.2.2, Figure 6.2.2.2-1) or of 18 bits in 3 bytes (clause 6.2.2.3, Figure
 * 6.2.2.3-1), and the SN is the low bits of the COUNT.
 */
class NrPdcpHeaderTestCase : public TestCase
{
  public:
    NrPdcpHeaderTestCase()
        : TestCase("The PDCP data PDU with a SN of 12 and of 18 bits")
    {
    }

  private:
    void DoRun() override
    {
        for (uint8_t snLength : {12, 18})
        {
            const uint32_t sn = snLength == 12 ? 0xABC : 0x2ABCD;
            NrPdcpHeader header;
            header.SetSnLength(snLength);
            header.SetDcBit(NrPdcpHeader::DATA_PDU);
            header.SetSequenceNumber(sn);
            NS_TEST_ASSERT_MSG_EQ(header.GetSerializedSize(),
                                  snLength == 12 ? 2 : 3,
                                  "the size of the header with a SN of " << +snLength << " bits");

            Ptr<Packet> p = Create<Packet>(10);
            p->AddHeader(header);
            std::vector<uint8_t> bytes(p->GetSize());
            p->CopyData(bytes.data(), bytes.size());
            if (snLength == 12)
            {
                NS_TEST_ASSERT_MSG_EQ(+bytes[0],
                                      0x80 | 0x0A,
                                      "D/C, 3 reserved bits and the 4 high bits of the SN");
                NS_TEST_ASSERT_MSG_EQ(+bytes[1], 0xBC, "the 8 low bits of the SN");
            }
            else
            {
                NS_TEST_ASSERT_MSG_EQ(+bytes[0],
                                      0x80 | 0x02,
                                      "D/C, 5 reserved bits and the 2 high bits of the SN");
                NS_TEST_ASSERT_MSG_EQ(+bytes[1], 0xAB, "the middle 8 bits of the SN");
                NS_TEST_ASSERT_MSG_EQ(+bytes[2], 0xCD, "the 8 low bits of the SN");
            }

            NrPdcpHeader received;
            received.SetSnLength(snLength);
            p->RemoveHeader(received);
            NS_TEST_ASSERT_MSG_EQ(received.GetSequenceNumber(), sn, "the SN comes out unchanged");
            NS_TEST_ASSERT_MSG_EQ(+received.GetDcBit(),
                                  +NrPdcpHeader::DATA_PDU,
                                  "the D/C bit of a data PDU");
            NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 10, "the data field stays whole");

            // the SN of a COUNT is its low bits
            header.SetSequenceNumber((5U << snLength) | 7);
            NS_TEST_ASSERT_MSG_EQ(header.GetSequenceNumber(), 7, "the SN of a COUNT");
        }
    }
};

/**
 * @ingroup nr-test
 *
 * In-order delivery (TS 38.323 clauses 5.2.1, 5.2.2.1 and 5.2.2.2). The COUNT of each SDU is
 * TX_NEXT, and an SDU in sequence leaves at once. A hole holds the SDUs behind it until it is
 * filled or t-Reordering expires. At the expiry, the SDUs below RX_REORD leave, and t-Reordering
 * restarts for a hole that remains. A PDU below RX_DELIV and a duplicate of a stored one are
 * discarded, and a t-Reordering reconfigured while it runs restarts from RX_NEXT (clause 5.2.2.3).
 */
class NrPdcpInOrderTestCase : public TestCase
{
  public:
    NrPdcpInOrderTestCase()
        : TestCase("PDCP in-order delivery with a hole held until t-Reordering expires")
    {
    }

  private:
    void DoRun() override
    {
        NrPdcpTestLayers txLayers;
        NrPdcpTestLayers rxLayers;
        Ptr<NrPdcp> tx = CreatePdcp(txLayers, 12, MilliSeconds(100), false);
        Ptr<NrPdcp> rx = CreatePdcp(rxLayers, 12, MilliSeconds(100), false);
        for (uint32_t id = 0; id < 16; id++)
        {
            Transmit(tx, id);
        }
        NS_TEST_ASSERT_MSG_EQ(tx->GetStatus().txCount, 16, "TX_NEXT counts the SDUs");
        const std::vector<Ptr<Packet>>& pdus = txLayers.m_pdus;
        NS_TEST_ASSERT_MSG_EQ(pdus.size(), 16, "one PDU per SDU");
        for (uint32_t count = 0; count < pdus.size(); count++)
        {
            NrPdcpHeader header;
            pdus.at(count)->PeekHeader(header);
            NS_TEST_ASSERT_MSG_EQ(header.GetSequenceNumber(), count, "the SN is the COUNT");
        }

        std::vector<std::vector<uint32_t>> seen;
        auto check = [&rxLayers, &seen]() { seen.push_back(rxLayers.m_delivered); };

        // 0 ms: COUNTs 0 and 1 leave at once, COUNTs 3 and 4 wait for COUNT 2
        Receive(rx, pdus.at(0));
        Receive(rx, pdus.at(1));
        Receive(rx, pdus.at(3));
        Receive(rx, pdus.at(4));
        check(); // seen[0]
        // 50 ms: COUNT 2 fills the hole before t-Reordering expires
        Simulator::Schedule(MilliSeconds(50), [&]() {
            Receive(rx, pdus.at(2));
            check(); // seen[1]
        });
        // 60 ms: a hole at COUNT 5 holds COUNT 6 until t-Reordering expires at 160 ms
        Simulator::Schedule(MilliSeconds(60), [&]() { Receive(rx, pdus.at(6)); });
        Simulator::Schedule(MilliSeconds(159), check); // seen[2]
        Simulator::Schedule(MilliSeconds(161), check); // seen[3]
        // 170 ms: the late COUNT 5 is below RX_DELIV. COUNT 8 and its duplicate open a hole at
        // COUNT 7, and COUNT 10 another at COUNT 9
        Simulator::Schedule(MilliSeconds(170), [&]() {
            Receive(rx, pdus.at(5));
            Receive(rx, pdus.at(8));
            Receive(rx, pdus.at(8));
            Receive(rx, pdus.at(10));
            check(); // seen[4]
        });
        // 270 ms: the expiry delivers COUNT 8, below RX_REORD, and restarts t-Reordering for the
        // hole at COUNT 9, which delivers COUNT 10 at 370 ms
        Simulator::Schedule(MilliSeconds(271), check); // seen[5]
        Simulator::Schedule(MilliSeconds(369), check); // seen[6]
        Simulator::Schedule(MilliSeconds(371), check); // seen[7]
        // 400 ms: COUNT 12 opens a hole at COUNT 11. At 420 ms, t-Reordering is reconfigured to
        // 50 ms with COUNT 13 received, so it restarts with RX_REORD = 14 and expires at 470 ms
        Simulator::Schedule(MilliSeconds(400), [&]() { Receive(rx, pdus.at(12)); });
        Simulator::Schedule(MilliSeconds(410), [&]() { Receive(rx, pdus.at(13)); });
        Simulator::Schedule(MilliSeconds(420), [&]() { rx->SetTReordering(MilliSeconds(50)); });
        Simulator::Schedule(MilliSeconds(469), check); // seen[8]
        Simulator::Schedule(MilliSeconds(471), check); // seen[9]
        Simulator::Run();

        using Ids = std::vector<uint32_t>;
        NS_TEST_ASSERT_MSG_EQ(seen.size(), 10, "every check ran");
        NS_TEST_ASSERT_MSG_EQ((seen[0] == Ids{0, 1}), true, "a hole holds the SDUs behind it");
        NS_TEST_ASSERT_MSG_EQ((seen[1] == Ids{0, 1, 2, 3, 4}),
                              true,
                              "the PDU that fills the hole releases the SDUs in order");
        NS_TEST_ASSERT_MSG_EQ((seen[2] == Ids{0, 1, 2, 3, 4}),
                              true,
                              "the SDU behind a hole waits for t-Reordering");
        NS_TEST_ASSERT_MSG_EQ((seen[3] == Ids{0, 1, 2, 3, 4, 6}),
                              true,
                              "the expiry of t-Reordering delivers the SDU behind the hole");
        NS_TEST_ASSERT_MSG_EQ((seen[4] == Ids{0, 1, 2, 3, 4, 6}),
                              true,
                              "a PDU below RX_DELIV and the SDUs behind a hole are not delivered");
        NS_TEST_ASSERT_MSG_EQ((seen[5] == Ids{0, 1, 2, 3, 4, 6, 8}),
                              true,
                              "the expiry delivers the SDUs below RX_REORD, once each");
        NS_TEST_ASSERT_MSG_EQ((seen[6] == Ids{0, 1, 2, 3, 4, 6, 8}),
                              true,
                              "t-Reordering restarts for the hole that remains");
        NS_TEST_ASSERT_MSG_EQ((seen[7] == Ids{0, 1, 2, 3, 4, 6, 8, 10}),
                              true,
                              "the restarted t-Reordering delivers the SDU behind that hole");
        NS_TEST_ASSERT_MSG_EQ((seen[8] == Ids{0, 1, 2, 3, 4, 6, 8, 10}),
                              true,
                              "the reconfigured t-Reordering runs again from the reconfiguration");
        NS_TEST_ASSERT_MSG_EQ((seen[9] == Ids{0, 1, 2, 3, 4, 6, 8, 10, 12, 13}),
                              true,
                              "the reconfigured t-Reordering delivers the SDUs below RX_NEXT");
        NS_TEST_ASSERT_MSG_EQ(rx->GetStatus().rxCount, 14, "RX_DELIV after the last expiry");

        Simulator::Destroy();
    }
};

/**
 * @ingroup nr-test
 *
 * Out-of-order delivery (TS 38.323 clause 5.2.2.1, with outOfOrderDelivery configured): each SDU
 * leaves as soon as its PDU arrives, a duplicate is discarded, RX_DELIV still follows the SDUs in
 * sequence, and t-Reordering still moves RX_DELIV past a hole, below which a late PDU is
 * discarded.
 */
class NrPdcpOutOfOrderTestCase : public TestCase
{
  public:
    NrPdcpOutOfOrderTestCase()
        : TestCase("PDCP out-of-order delivery")
    {
    }

  private:
    void DoRun() override
    {
        NrPdcpTestLayers txLayers;
        NrPdcpTestLayers rxLayers;
        Ptr<NrPdcp> tx = CreatePdcp(txLayers, 12, MilliSeconds(100), false);
        Ptr<NrPdcp> rx = CreatePdcp(rxLayers, 12, MilliSeconds(100), true);
        for (uint32_t id = 0; id < 6; id++)
        {
            Transmit(tx, id);
        }
        const std::vector<Ptr<Packet>>& pdus = txLayers.m_pdus;
        using Ids = std::vector<uint32_t>;

        Receive(rx, pdus.at(0));
        Receive(rx, pdus.at(2));
        Receive(rx, pdus.at(3));
        NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0, 2, 3}),
                              true,
                              "the SDUs behind a hole leave at once");
        Receive(rx, pdus.at(1));
        Receive(rx, pdus.at(2));
        NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0, 2, 3, 1}),
                              true,
                              "the late SDU leaves at once, and a duplicate is discarded");
        NS_TEST_ASSERT_MSG_EQ(rx->GetStatus().rxCount, 4, "RX_DELIV follows the SDUs in sequence");

        Receive(rx, pdus.at(5));
        NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0, 2, 3, 1, 5}),
                              true,
                              "the SDU behind the hole at COUNT 4 leaves at once");
        Simulator::Schedule(MilliSeconds(110), [&]() { Receive(rx, pdus.at(4)); });
        Simulator::Run();
        NS_TEST_ASSERT_MSG_EQ(rx->GetStatus().rxCount,
                              6,
                              "t-Reordering moves RX_DELIV past the hole");
        NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0, 2, 3, 1, 5}),
                              true,
                              "a PDU below RX_DELIV is discarded");

        Simulator::Destroy();
    }
};

/**
 * @ingroup nr-test
 *
 * A t-Reordering of 0 ms, the value ms0 of TS 38.331, with in-order delivery (TS 38.323 clauses
 * 5.2.2.1 and 5.2.2.2). The SDU behind a hole waits only for the expiry of t-Reordering, which
 * comes at once, and RX_DELIV moves past the hole, so the late PDU is discarded.
 */
class NrPdcpZeroTReorderingTestCase : public TestCase
{
  public:
    NrPdcpZeroTReorderingTestCase()
        : TestCase("PDCP in-order delivery with a t-Reordering of 0 ms")
    {
    }

  private:
    void DoRun() override
    {
        NrPdcpTestLayers txLayers;
        NrPdcpTestLayers rxLayers;
        Ptr<NrPdcp> tx = CreatePdcp(txLayers, 12, MilliSeconds(100), false);
        Ptr<NrPdcp> rx = CreatePdcp(rxLayers, 12, MilliSeconds(0), false);
        for (uint32_t id = 0; id < 4; id++)
        {
            Transmit(tx, id);
        }
        const std::vector<Ptr<Packet>>& pdus = txLayers.m_pdus;
        using Ids = std::vector<uint32_t>;

        Receive(rx, pdus.at(0));
        Receive(rx, pdus.at(2));
        NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0}),
                              true,
                              "the SDU behind the hole waits for the expiry of t-Reordering");
        Ids atOneMs;
        Simulator::Schedule(MilliSeconds(1), [&]() {
            atOneMs = rxLayers.m_delivered;
            Receive(rx, pdus.at(1));
            Receive(rx, pdus.at(3));
        });
        Simulator::Run();
        NS_TEST_ASSERT_MSG_EQ((atOneMs == Ids{0, 2}),
                              true,
                              "a t-Reordering of 0 ms expires at once and delivers the SDU behind "
                              "the hole");
        NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0, 2, 3}),
                              true,
                              "the late PDU is below RX_DELIV and is discarded, and the next SDU "
                              "leaves at once");
        NS_TEST_ASSERT_MSG_EQ(rx->GetStatus().rxCount, 4, "RX_DELIV is past every COUNT received");

        Simulator::Destroy();
    }
};

/**
 * @ingroup nr-test
 *
 * An infinite t-Reordering, started by a hole, runs until it is stopped, although it never expires
 * (TS 38.323 clause 5.2.2.1). Reconfigured to 50 ms while it runs, it restarts at once with
 * RX_REORD = RX_NEXT (clause 5.2.2.3), and its expiry delivers the SDUs behind the hole (clause
 * 5.2.2.2).
 */
class NrPdcpInfiniteTReorderingTestCase : public TestCase
{
  public:
    NrPdcpInfiniteTReorderingTestCase()
        : TestCase("PDCP infinite t-Reordering reconfigured while it runs")
    {
    }

  private:
    void DoRun() override
    {
        NrPdcpTestLayers txLayers;
        NrPdcpTestLayers rxLayers;
        Ptr<NrPdcp> tx = CreatePdcp(txLayers, 12, MilliSeconds(100), false);
        Ptr<NrPdcp> rx = CreatePdcp(rxLayers, 12, Time::Max(), false);
        for (uint32_t id = 0; id < 4; id++)
        {
            Transmit(tx, id);
        }
        const std::vector<Ptr<Packet>>& pdus = txLayers.m_pdus;
        using Ids = std::vector<uint32_t>;

        // COUNT 1 is missing, so the infinite t-Reordering starts and holds COUNTs 2 and 3
        Receive(rx, pdus.at(0));
        Receive(rx, pdus.at(2));
        Receive(rx, pdus.at(3));
        std::vector<Ids> seen;
        Simulator::Schedule(MilliSeconds(100), [&]() {
            seen.push_back(rxLayers.m_delivered);
            rx->SetTReordering(MilliSeconds(50));
        });
        Simulator::Schedule(MilliSeconds(149), [&]() { seen.push_back(rxLayers.m_delivered); });
        Simulator::Schedule(MilliSeconds(151), [&]() { seen.push_back(rxLayers.m_delivered); });
        Simulator::Run();

        NS_TEST_ASSERT_MSG_EQ(seen.size(), 3, "every check ran");
        NS_TEST_ASSERT_MSG_EQ((seen[0] == Ids{0}),
                              true,
                              "the infinite t-Reordering holds the SDUs behind the hole");
        NS_TEST_ASSERT_MSG_EQ((seen[1] == Ids{0}),
                              true,
                              "the reconfigured t-Reordering restarts at the reconfiguration");
        NS_TEST_ASSERT_MSG_EQ((seen[2] == Ids{0, 2, 3}),
                              true,
                              "its expiry, 50 ms after the reconfiguration, delivers them");
        NS_TEST_ASSERT_MSG_EQ(rx->GetStatus().rxCount, 4, "RX_DELIV is past the hole");

        Simulator::Destroy();
    }
};

/**
 * @ingroup nr-test
 *
 * An SDU that the RLC entity would discard on arrival is dropped before the PDCP entity takes it,
 * so it gets no COUNT (TS 38.323 clause 5.2.1). The next SDU gets the next COUNT, and the
 * receiver, with in-order delivery, sees no SN gap (clause 5.3, NOTE 2) and delivers every SDU at
 * once.
 */
class NrPdcpRefusedSduTestCase : public TestCase
{
  public:
    NrPdcpRefusedSduTestCase()
        : TestCase("PDCP SDU that the RLC entity refuses, dropped without a COUNT")
    {
    }

  private:
    void DoRun() override
    {
        NrPdcpTestLayers txLayers;
        NrPdcpTestLayers rxLayers;
        txLayers.m_refused = {1, 2};
        Ptr<NrPdcp> tx = CreatePdcp(txLayers, 12, MilliSeconds(100), false);
        Ptr<NrPdcp> rx = CreatePdcp(rxLayers, 12, MilliSeconds(100), false);
        for (uint32_t id = 0; id < 5; id++)
        {
            Transmit(tx, id);
        }
        const std::vector<Ptr<Packet>>& pdus = txLayers.m_pdus;
        NS_TEST_ASSERT_MSG_EQ(pdus.size(), 3, "no PDU for the refused SDUs");
        NS_TEST_ASSERT_MSG_EQ(tx->GetStatus().txCount, 3, "TX_NEXT counts only the SDUs taken");
        for (uint32_t count = 0; count < pdus.size(); count++)
        {
            NrPdcpHeader header;
            pdus.at(count)->PeekHeader(header);
            NS_TEST_ASSERT_MSG_EQ(header.GetSequenceNumber(), count, "the COUNTs leave no gap");
        }

        for (const auto& pdu : pdus)
        {
            Receive(rx, pdu);
        }
        using Ids = std::vector<uint32_t>;
        NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0, 3, 4}),
                              true,
                              "the receiver delivers every SDU at once, in order");
        NS_TEST_ASSERT_MSG_EQ(rx->GetStatus().rxCount, 3, "RX_DELIV is past every COUNT received");

        Simulator::Destroy();
    }
};

/**
 * @ingroup nr-test
 *
 * The COUNT carries on across the wrap of the SN, with the HFN that the receiver derives from
 * RX_DELIV and the window of half the SN space (TS 38.323 clause 5.2.2.1), for SNs of 12 and of
 * 18 bits. A PDU from before the wrap that comes back after RX_DELIV wrapped falls below
 * RX_DELIV and is discarded.
 */
class NrPdcpSnWrapTestCase : public TestCase
{
  public:
    NrPdcpSnWrapTestCase()
        : TestCase("The PDCP COUNT across the wrap of SNs of 12 and 18 bits")
    {
    }

  private:
    void DoRun() override
    {
        for (uint8_t snLength : {12, 18})
        {
            NrPdcpTestLayers txLayers;
            NrPdcpTestLayers rxLayers;
            Ptr<NrPdcp> tx = CreatePdcp(txLayers, snLength, MilliSeconds(100), false);
            Ptr<NrPdcp> rx = CreatePdcp(rxLayers, snLength, MilliSeconds(100), false);
            const uint32_t start = (1U << snLength) - 2;
            NrPdcp::Status status;
            status.txCount = start;
            status.rxCount = 0;
            tx->SetStatus(status);
            status.txCount = 0;
            status.rxCount = start;
            rx->SetStatus(status);

            for (uint32_t id = 0; id < 4; id++)
            {
                Transmit(tx, id);
            }
            const std::vector<Ptr<Packet>>& pdus = txLayers.m_pdus;
            const std::vector<uint32_t> sns = {(1U << snLength) - 2, (1U << snLength) - 1, 0, 1};
            for (uint32_t i = 0; i < pdus.size(); i++)
            {
                NrPdcpHeader header;
                header.SetSnLength(snLength);
                pdus.at(i)->PeekHeader(header);
                NS_TEST_ASSERT_MSG_EQ(header.GetSequenceNumber(),
                                      sns.at(i),
                                      "the SN wraps with " << +snLength << " bits");
            }

            using Ids = std::vector<uint32_t>;
            Receive(rx, pdus.at(2));
            NS_TEST_ASSERT_MSG_EQ(rxLayers.m_delivered.empty(),
                                  true,
                                  "the first SN after the wrap waits for the two before it");
            Receive(rx, pdus.at(0));
            NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0}), true, "in sequence");
            Receive(rx, pdus.at(1));
            NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0, 1, 2}),
                                  true,
                                  "the SN after the wrap belongs to the next HFN");
            Receive(rx, pdus.at(3));
            NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0, 1, 2, 3}), true, "in sequence");
            NS_TEST_ASSERT_MSG_EQ(rx->GetStatus().rxCount,
                                  (1U << snLength) + 2,
                                  "RX_DELIV carries the HFN of 1");
            NS_TEST_ASSERT_MSG_EQ(tx->GetStatus().txCount,
                                  (1U << snLength) + 2,
                                  "TX_NEXT carries the HFN of 1");

            Receive(rx, pdus.at(1));
            NS_TEST_ASSERT_MSG_EQ(rxLayers.m_delivered.size(),
                                  4,
                                  "a PDU of the previous HFN is discarded");
            Simulator::Destroy();
        }
    }
};

/**
 * @ingroup nr-test
 *
 * The re-establishment of TS 38.323 clause 5.1.2. A UM DRB stops t-Reordering, delivers its
 * stored SDUs in ascending order of COUNT and starts over from the initial values, both in
 * transmission and in reception. An SRB discards its stored SDUs. An AM DRB, whose entity the
 * model re-creates at a handover, carries its state, its stored SDUs and its running
 * t-Reordering over to the new entity. An infinite t-Reordering, the default of an SRB (TS
 * 38.331 clause 9.2.1), never expires.
 */
class NrPdcpReestablishmentTestCase : public TestCase
{
  public:
    NrPdcpReestablishmentTestCase()
        : TestCase("The PDCP re-establishment of UM DRBs, SRBs and AM DRBs")
    {
    }

  private:
    void DoRun() override
    {
        using Ids = std::vector<uint32_t>;
        NrPdcpTestLayers txLayers;
        Ptr<NrPdcp> tx = CreatePdcp(txLayers, 12, MilliSeconds(100), false);
        for (uint32_t id = 0; id < 4; id++)
        {
            Transmit(tx, id);
        }
        const std::vector<Ptr<Packet>> pdus = txLayers.m_pdus;

        // a UM DRB
        {
            NrPdcpTestLayers rxLayers;
            Ptr<NrPdcp> rx = CreatePdcp(rxLayers, 12, MilliSeconds(100), false);
            Receive(rx, pdus.at(0));
            Receive(rx, pdus.at(3));
            Receive(rx, pdus.at(2));
            NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0}), true, "the hole holds");
            rx->Reestablish(true);
            NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0, 2, 3}),
                                  true,
                                  "a UM DRB delivers its stored SDUs in ascending order of COUNT");
            NS_TEST_ASSERT_MSG_EQ(rx->GetStatus().rxCount, 0, "RX_DELIV starts over");
            Simulator::Run();
            NS_TEST_ASSERT_MSG_EQ(rxLayers.m_delivered.size(), 3, "t-Reordering was stopped");
            Receive(rx, pdus.at(0));
            NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0, 2, 3, 0}),
                                  true,
                                  "the COUNTs start over in reception");

            tx->Reestablish(true);
            NS_TEST_ASSERT_MSG_EQ(tx->GetStatus().txCount, 0, "TX_NEXT starts over");
            Transmit(tx, 9);
            NrPdcpHeader header;
            txLayers.m_pdus.back()->PeekHeader(header);
            NS_TEST_ASSERT_MSG_EQ(header.GetSequenceNumber(),
                                  0,
                                  "the COUNTs start over in transmission");
            Simulator::Destroy();
        }

        // an SRB, with the infinite t-Reordering of its default configuration
        {
            NrPdcpTestLayers rxLayers;
            Ptr<NrPdcp> rx = CreatePdcp(rxLayers, 12, Time::Max(), false);
            Receive(rx, pdus.at(0));
            Receive(rx, pdus.at(2));
            Simulator::Run();
            NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0}),
                                  true,
                                  "an infinite t-Reordering never expires");
            rx->Reestablish(false);
            NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0}),
                                  true,
                                  "an SRB discards its stored SDUs");
            NS_TEST_ASSERT_MSG_EQ(rx->GetStatus().rxCount, 0, "RX_DELIV starts over");
            Receive(rx, pdus.at(1));
            NS_TEST_ASSERT_MSG_EQ((rxLayers.m_delivered == Ids{0}),
                                  true,
                                  "nothing of the discarded state is left");
            Simulator::Destroy();
        }

        // an AM DRB re-created at a handover
        {
            NrPdcpTestLayers rxLayers;
            Ptr<NrPdcp> oldRx = CreatePdcp(rxLayers, 12, MilliSeconds(100), false);
            Ptr<NrPdcp> newRx;
            Receive(oldRx, pdus.at(0));
            Receive(oldRx, pdus.at(2));
            Transmit(oldRx, 20);
            Transmit(oldRx, 21);
            std::vector<Ids> seen;
            Simulator::Schedule(MilliSeconds(40), [&]() {
                newRx = CreatePdcp(rxLayers, 12, MilliSeconds(100), false);
                newRx->TakeOverStateFrom(oldRx);
            });
            Simulator::Schedule(MilliSeconds(50), [&]() { Receive(newRx, pdus.at(3)); });
            Simulator::Schedule(MilliSeconds(99), [&]() { seen.push_back(rxLayers.m_delivered); });
            Simulator::Schedule(MilliSeconds(101), [&]() { seen.push_back(rxLayers.m_delivered); });
            Simulator::Run();
            NS_TEST_ASSERT_MSG_EQ(seen.size(), 2, "every check ran");
            NS_TEST_ASSERT_MSG_EQ((seen[0] == Ids{0}),
                                  true,
                                  "the new entity holds the stored SDU behind the hole");
            NS_TEST_ASSERT_MSG_EQ((seen[1] == Ids{0, 2, 3}),
                                  true,
                                  "the t-Reordering started by the old entity expires in the new");
            NS_TEST_ASSERT_MSG_EQ(newRx->GetStatus().rxCount, 4, "RX_DELIV carries on");
            NS_TEST_ASSERT_MSG_EQ(newRx->GetStatus().txCount, 2, "TX_NEXT carries on");
            Simulator::Destroy();
        }
    }
};

/**
 * @ingroup nr-test
 *
 * The PDCP test suite.
 */
class NrPdcpTestSuite : public TestSuite
{
  public:
    NrPdcpTestSuite()
        : TestSuite("nr-test-pdcp", Type::UNIT)
    {
        AddTestCase(new NrPdcpHeaderTestCase(), Duration::QUICK);
        AddTestCase(new NrPdcpInOrderTestCase(), Duration::QUICK);
        AddTestCase(new NrPdcpOutOfOrderTestCase(), Duration::QUICK);
        AddTestCase(new NrPdcpZeroTReorderingTestCase(), Duration::QUICK);
        AddTestCase(new NrPdcpInfiniteTReorderingTestCase(), Duration::QUICK);
        AddTestCase(new NrPdcpRefusedSduTestCase(), Duration::QUICK);
        AddTestCase(new NrPdcpSnWrapTestCase(), Duration::QUICK);
        AddTestCase(new NrPdcpReestablishmentTestCase(), Duration::QUICK);
    }
};

/// The PDCP test suite
static NrPdcpTestSuite g_nrPdcpTestSuite;

/**
 * @ingroup nr-test
 *
 * A PDU lost over RLC UM holds the SDUs behind it at the receiving PDCP for t-Reordering, and
 * only for it. The gNB sends an SDU of 100 bytes every 7 ms, each in an RLC PDU of its own, and
 * the fifth PDU is lost. The RLC delivers every other SDU to the PDCP as it arrives (TS 38.322
 * clause 5.2.2.2), so the SDUs behind the loss leave the PDCP together when t-Reordering, started
 * by the first of them, expires (TS 38.323 clause 5.2.2.2).
 */
class NrPdcpUmLossTestCase : public TestCase
{
  public:
    /**
     * Constructor.
     *
     * @param tReordering the t-Reordering of the receiving PDCP
     */
    NrPdcpUmLossTestCase(Time tReordering)
        : TestCase("A PDU lost over RLC UM holds the SDUs behind it for a t-Reordering of " +
                   std::to_string(tReordering.GetMilliSeconds()) + " ms"),
          m_tReordering(tReordering)
    {
    }

  private:
    void DoRun() override
    {
        Ptr<NrSimpleHelper> helper = CreateObject<NrSimpleHelper>();
        helper->SetAttribute("RlcEntity", StringValue("RlcUm"));
        NodeContainer gnbNodes;
        NodeContainer ueNodes;
        gnbNodes.Create(1);
        ueNodes.Create(1);
        NetDeviceContainer gnbDevs = helper->InstallGnbDevice(gnbNodes);
        NetDeviceContainer ueDevs = helper->InstallUeDevice(ueNodes);
        m_ueRrc = helper->m_ueRrc;
        helper->GetUePdcp()->SetTReordering(m_tReordering);

        // the fifth PDU of the downlink is lost
        Ptr<ReceiveListErrorModel> errorModel = CreateObject<ReceiveListErrorModel>();
        errorModel->SetList(std::list<uint32_t>{4});
        ueDevs.Get(0)->SetAttribute("ReceiveErrorModel", PointerValue(errorModel));

        // an SDU of 100 bytes every 7 ms, each sent 1 ms after it arrives, in a PDU of its own
        helper->m_gnbRrc->SetArrivalTime(MilliSeconds(7));
        helper->m_gnbRrc->SetPduSize(100);
        helper->m_gnbMac->SetTxOppSize(200);
        helper->m_gnbMac->SetTxOppTime(MilliSeconds(1));
        helper->m_gnbMac->SetTxOpportunityMode(NrTestMac::AUTOMATIC_MODE);
        helper->GetUePdcp()->TraceConnectWithoutContext(
            "RxPDU",
            MakeCallback(&NrPdcpUmLossTestCase::PduReceived, this));

        Simulator::Schedule(MilliSeconds(100), &NrTestRrc::Start, helper->m_gnbRrc);
        Simulator::Schedule(MilliSeconds(100 + 7 * 30 - 3), &NrTestRrc::Stop, helper->m_gnbRrc);
        Simulator::Stop(Seconds(1));
        Simulator::Run();

        NS_TEST_ASSERT_MSG_EQ(helper->m_gnbRrc->GetTxPdus(), 30, "the gNB sends 30 SDUs");
        NS_TEST_ASSERT_MSG_EQ(m_pdusReceived, 29, "the PDCP receives every PDU but the lost one");
        NS_TEST_ASSERT_MSG_EQ(m_ueRrc->GetRxPdus(), 29, "every SDU but the lost one leaves");
        NS_TEST_ASSERT_MSG_LT(m_maxDelay,
                              MilliSeconds(2),
                              "the RLC delivers each PDU to the PDCP as it arrives");
        NS_TEST_ASSERT_MSG_EQ(m_deliveredBeforeExpiry,
                              4,
                              "the SDUs behind the lost one wait for t-Reordering");
        NS_TEST_ASSERT_MSG_GT(m_receivedAtExpiry, 5, "more than one SDU waits behind the loss");
        NS_TEST_ASSERT_MSG_EQ(m_deliveredAfterExpiry,
                              m_receivedAtExpiry,
                              "the expiry delivers every SDU that waited");
        NS_TEST_ASSERT_MSG_EQ(m_releaseTime - m_arrivalAfterLoss,
                              m_tReordering,
                              "the SDUs behind the loss wait for exactly t-Reordering");

        Simulator::Destroy();
    }

    /**
     * The RxPDU trace of the receiving PDCP: the arrival of a PDU from the RLC.
     *
     * @param rnti the RNTI
     * @param lcid the LCID
     * @param size the size of the PDU
     * @param delay the delay since the PDCP of the gNB sent the PDU, in ns
     */
    void PduReceived(uint16_t rnti, uint8_t lcid, uint32_t size, uint64_t delay)
    {
        m_pdusReceived++;
        m_maxDelay = std::max(m_maxDelay, NanoSeconds(delay));
        if (m_pdusReceived == 5)
        {
            // the first PDU behind the lost one
            m_arrivalAfterLoss = Simulator::Now();
            Simulator::Schedule(m_tReordering - MicroSeconds(500),
                                [this]() { m_deliveredBeforeExpiry = m_ueRrc->GetRxPdus(); });
            Simulator::Schedule(m_tReordering + MicroSeconds(500), [this]() {
                m_deliveredAfterExpiry = m_ueRrc->GetRxPdus();
                m_receivedAtExpiry = m_pdusReceived;
                m_releaseTime = m_ueRrc->GetRxLastTime();
            });
        }
    }

    Time m_tReordering;                  ///< the t-Reordering of the receiving PDCP
    Ptr<NrTestRrc> m_ueRrc;              ///< the upper layer of the receiving PDCP
    uint32_t m_pdusReceived{0};          ///< the PDUs that reached the receiving PDCP
    Time m_maxDelay;                     ///< the largest delay from PDCP to PDCP
    Time m_arrivalAfterLoss;             ///< the arrival of the first PDU behind the lost one
    uint32_t m_deliveredBeforeExpiry{0}; ///< the SDUs delivered just before the expiry
    uint32_t m_deliveredAfterExpiry{0};  ///< the SDUs delivered just after the expiry
    uint32_t m_receivedAtExpiry{0};      ///< the PDUs received just after the expiry
    Time m_releaseTime;                  ///< the last delivery just after the expiry
};

/**
 * @ingroup nr-test
 *
 * An RLC UM transmission buffer that fills refuses SDUs before the PDCP entity of the gNB takes
 * them, so they get no COUNT and leave no SN gap. The gNB offers an SDU of 100 bytes every 2 ms,
 * and the MAC takes 70 bytes 1.5 ms after each SDU, so the buffer of 300 bytes fills and the RLC
 * refuses about a third of the SDUs. The receiving PDCP, with in-order delivery and a
 * t-Reordering of 100 ms, delivers every SDU as it arrives: when the simulation stops, less than
 * t-Reordering after the last arrival, no SDU waits.
 */
class NrPdcpRlcRefusalTestCase : public TestCase
{
  public:
    NrPdcpRlcRefusalTestCase()
        : TestCase("SDUs that a full RLC UM buffer refuses leave no SN gap at the receiving PDCP")
    {
    }

  private:
    void DoRun() override
    {
        Ptr<NrSimpleHelper> helper = CreateObject<NrSimpleHelper>();
        helper->SetAttribute("RlcEntity", StringValue("RlcUm"));
        NodeContainer gnbNodes;
        NodeContainer ueNodes;
        gnbNodes.Create(1);
        ueNodes.Create(1);
        NetDeviceContainer gnbDevs = helper->InstallGnbDevice(gnbNodes);
        NetDeviceContainer ueDevs = helper->InstallUeDevice(ueNodes);
        Ptr<NrTestRrc> ueRrc = helper->m_ueRrc;
        helper->GetUePdcp()->SetTReordering(MilliSeconds(100));
        helper->GetGnbRlc()->SetAttribute("MaxTxBufferSize", UintegerValue(300));
        helper->GetGnbRlc()->SetAttribute("EnablePdcpDiscarding", BooleanValue(false));
        uint32_t refused = 0;
        helper->GetGnbRlc()->TraceConnectWithoutContext(
            "TxDrop",
            MakeBoundCallback(&NrPdcpRlcRefusalTestCase::CountRefusal, &refused));
        uint32_t received = 0;
        helper->GetUePdcp()->TraceConnectWithoutContext(
            "RxPDU",
            MakeBoundCallback(&NrPdcpRlcRefusalTestCase::CountReception, &received));

        helper->m_gnbRrc->SetArrivalTime(MilliSeconds(2));
        helper->m_gnbRrc->SetPduSize(100);
        helper->m_gnbMac->SetTxOppSize(70);
        helper->m_gnbMac->SetTxOppTime(MicroSeconds(1500));
        helper->m_gnbMac->SetTxOpportunityMode(NrTestMac::AUTOMATIC_MODE);

        Simulator::Schedule(MilliSeconds(100), &NrTestRrc::Start, helper->m_gnbRrc);
        Simulator::Schedule(MilliSeconds(300), &NrTestRrc::Stop, helper->m_gnbRrc);
        Simulator::Stop(MilliSeconds(330));
        Simulator::Run();

        NS_TEST_ASSERT_MSG_GT(refused, 10, "the full buffer refuses SDUs");
        NS_TEST_ASSERT_MSG_EQ(helper->GetGnbPdcp()->GetStatus().txCount + refused,
                              helper->m_gnbRrc->GetTxPdus(),
                              "every SDU is either refused or numbered");
        NS_TEST_ASSERT_MSG_GT(received, 50, "the receiving PDCP gets the SDUs that the RLC took");
        NS_TEST_ASSERT_MSG_EQ(ueRrc->GetRxPdus(),
                              received,
                              "no SDU waits at the receiving PDCP for t-Reordering");

        Simulator::Destroy();
    }

    /**
     * The TxDrop trace of the RLC entity of the gNB.
     *
     * @param refused the count of the refused SDUs
     * @param sdu the refused SDU
     */
    static void CountRefusal(uint32_t* refused, Ptr<const Packet> sdu)
    {
        (*refused)++;
    }

    /**
     * The RxPDU trace of the receiving PDCP.
     *
     * @param received the count of the PDUs received
     * @param rnti the RNTI
     * @param lcid the LCID
     * @param size the size of the PDU
     * @param delay the delay since the PDCP of the gNB sent the PDU, in ns
     */
    static void CountReception(uint32_t* received,
                               uint16_t rnti,
                               uint8_t lcid,
                               uint32_t size,
                               uint64_t delay)
    {
        (*received)++;
    }
};

/**
 * @ingroup nr-test
 *
 * The PDCP system test suite: a PDU lost over RLC UM.
 */
class NrPdcpUmLossTestSuite : public TestSuite
{
  public:
    NrPdcpUmLossTestSuite()
        : TestSuite("nr-test-pdcp-um-loss", Type::SYSTEM)
    {
        AddTestCase(new NrPdcpUmLossTestCase(MilliSeconds(50)), Duration::QUICK);
        AddTestCase(new NrPdcpUmLossTestCase(MilliSeconds(100)), Duration::QUICK);
        AddTestCase(new NrPdcpRlcRefusalTestCase(), Duration::QUICK);
    }
};

/// The PDCP system test suite
static NrPdcpUmLossTestSuite g_nrPdcpUmLossTestSuite;

} // namespace ns3
