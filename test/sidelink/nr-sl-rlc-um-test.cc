// SPDX-FileCopyrightText: NIST contributions are not subject to US copyright
//
// SPDX-License-Identifier: NIST-Software
//

#include "nr-sl-rlc-um-test.h"

#include "nr-sl-test-mock-objects.h"

#include "ns3/boolean.h"
#include "ns3/log.h"
#include "ns3/nr-rlc-header.h"
#include "ns3/nr-rlc-tag.h"
#include "ns3/nr-sl-rlc-um.h"
#include "ns3/packet.h"
#include "ns3/simulator.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("NrSlRlcUmTest");

NrSlRlcUmTestSuite::NrSlRlcUmTestSuite()
    : TestSuite("nr-sl-rlc-um", Type::UNIT)
{
    AddTestCase(new NrSlRlcUmOneSduTestCase("One SDU, one PDU"), TestCase::Duration::QUICK);
    AddTestCase(new NrSlRlcUmPdbTestCase("Discard Timer and PDB Enforcement"),
                TestCase::Duration::QUICK);
    AddTestCase(new NrSlRlcUmRxTestCase("Receive path delivery modes"), TestCase::Duration::QUICK);
}

static NrSlRlcUmTestSuite nrRlcUmTestSuite;

NrSlRlcUmTestCase::NrSlRlcUmTestCase(std::string name)
    : TestCase(name)
{
}

void
NrSlRlcUmTestCase::DoSetup()
{
    // Create transmission PDCP test entity
    m_txPdcp = CreateObject<NrSlTestPdcp>();

    // Create transmission RLC entity
    m_txRlc = CreateObject<NrSlRlcUm>();
    m_txRlc->SetRnti(10);
    m_txRlc->SetLcId(5);

    // Create transmission MAC test entity
    m_txMac = CreateObject<NrSlTestMac>();

    // Connect SAPs: PDCP (TX) <-> RLC (Tx) <-> MAC (Tx)
    m_txPdcp->SetNrSlRlcSapProvider(m_txRlc->GetNrSlRlcSapProvider());
    m_txRlc->SetNrSlRlcSapUser(m_txPdcp->GetNrSlRlcSapUser());

    m_txRlc->SetNrSlMacSapProvider(m_txMac->GetNrSlMacSapProvider());
    m_txMac->SetNrSlMacSapUser(m_txRlc->GetNrSlMacSapUser());
}

void
NrSlRlcUmTestCase::CheckDataReceived(Time time, std::string shouldReceived, std::string assertMsg)
{
    Simulator::Schedule(time,
                        &NrSlRlcUmTestCase::DoCheckDataReceived,
                        this,
                        shouldReceived,
                        assertMsg);
}

void
NrSlRlcUmTestCase::DoCheckDataReceived(std::string shouldReceived, std::string assertMsg)
{
    NS_TEST_ASSERT_MSG_EQ(shouldReceived, m_txMac->GetDataReceived(), assertMsg);
}

/**
 * One SDU, One PDU
 */
NrSlRlcUmOneSduTestCase::NrSlRlcUmOneSduTestCase(std::string name)
    : NrSlRlcUmTestCase(name)
{
}

void
NrSlRlcUmOneSduTestCase::DoRun()
{
    // PDCP entity sends data
    m_txPdcp->SendData(Seconds(0.100), "ABCDEFGHIJKLMNOPQRSTUVWXYZ");

    // MAC entity sends TxOpp to RLC entity
    m_txMac->SendTxOpportunity(Seconds(0.150), 28);
    CheckDataReceived(Seconds(0.200), "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "SDU is not OK");

    Simulator::Run();
    Simulator::Destroy();
}

/**
 * Discard Timer and PDB Enforcement
 */
NrSlRlcUmPdbTestCase::NrSlRlcUmPdbTestCase(std::string name)
    : NrSlRlcUmTestCase(name)
{
}

void
NrSlRlcUmPdbTestCase::DoRun()
{
    m_txRlc->SetPacketDelayBudgetMs(40);
    m_txRlc->SetAttribute("EnablePdcpDiscarding", BooleanValue(true));
    m_txRlc->TraceConnectWithoutContext("TxDrop",
                                        MakeCallback(&NrSlRlcUmPdbTestCase::TxDropCallback, this));

    // PDCP entity sends data
    m_txPdcp->SendData(Seconds(0.100), "ABCDEFGHIJKLM");
    m_txPdcp->SendData(Seconds(0.150), "NOPQRSTUVWXYZ");

    // MAC entity sends TxOpp to RLC entity
    m_txMac->SendTxOpportunity(Seconds(0.175), 30);
    CheckDataReceived(Seconds(0.200), "NOPQRSTUVWXYZ", "SDU is not OK");

    Simulator::Run();
    Simulator::Destroy();

    NS_TEST_ASSERT_MSG_EQ(m_pktDrop, true, "No packet was dropped");
}

void
NrSlRlcUmPdbTestCase::TxDropCallback(Ptr<const Packet> p)
{
    NS_TEST_ASSERT_MSG_EQ(m_pktDrop, false, "More than one packet has been dropped");

    m_pktDrop = true;
}

/**
 * Receive path delivery modes
 */
namespace
{
/// Payload size of the SDU with SN 0; the size of any other SDU is this plus its SN
const uint32_t SL_RLC_TEST_BASE_SDU_SIZE = 100;
} // namespace

NrSlRlcUmRxTestCase::NrSlRlcUmRxTestCase(std::string name)
    : TestCase(name)
{
}

Ptr<NrSlRlc>
NrSlRlcUmRxTestCase::CreateRlc(bool outOfOrder)
{
    m_delivered.clear();
    Ptr<NrSlRlcUm> rlc = CreateObject<NrSlRlcUm>();
    rlc->SetAttribute("OutOfOrderDelivery", BooleanValue(outOfOrder));
    rlc->SetRlcChannelType(NrSlRlc::STCH);
    rlc->SetNrSlRlcSapUser(&m_sapUser);
    return rlc;
}

void
NrSlRlcUmRxTestCase::ReceivePdu(Ptr<NrSlRlc> rlc, uint16_t sn)
{
    NrRlcHeader header;
    header.SetSequenceNumber(nr::SequenceNumber10(sn));
    header.PushExtensionBit(NrRlcHeader::DATA_FIELD_FOLLOWS);
    header.SetFramingInfo(NrRlcHeader::FIRST_BYTE | NrRlcHeader::LAST_BYTE);

    Ptr<Packet> pdu = Create<Packet>(SL_RLC_TEST_BASE_SDU_SIZE + sn);
    pdu->AddHeader(header);
    NrRlcTag tag(Simulator::Now());
    pdu->AddByteTag(tag);

    rlc->GetNrSlMacSapUser()->ReceiveNrSlRlcPdu(
        NrSlMacSapUser::NrSlReceiveRlcPduParameters(pdu, 10, 5, 1, 2));
}

void
NrSlRlcUmRxTestCase::DoReceiveNrSlPdcpPdu(Ptr<Packet> p)
{
    m_delivered +=
        (m_delivered.empty() ? "" : " ") + std::to_string(p->GetSize() - SL_RLC_TEST_BASE_SDU_SIZE);
}

void
NrSlRlcUmRxTestCase::TestOutOfOrderLatePdu()
{
    Ptr<NrSlRlc> rlc = CreateRlc(true);

    ReceivePdu(rlc, 0);
    ReceivePdu(rlc, 2);
    ReceivePdu(rlc, 3);
    ReceivePdu(rlc, 4);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 2 3 4", "PDUs after a hole must not wait for it");

    ReceivePdu(rlc, 3);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 2 3 4", "A duplicate must not be delivered");

    ReceivePdu(rlc, 1);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 2 3 4 1", "A late PDU must be delivered immediately");

    ReceivePdu(rlc, 5);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 2 3 4 1 5", "The next new PDU must not wait");

    Simulator::Run();
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 2 3 4 1 5", "Nothing may remain for t-Reordering");
    Simulator::Destroy();
}

void
NrSlRlcUmRxTestCase::TestOutOfOrderExpiry()
{
    Ptr<NrSlRlc> rlc = CreateRlc(true);

    ReceivePdu(rlc, 0);
    ReceivePdu(rlc, 2);
    ReceivePdu(rlc, 3);
    Simulator::Run();
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 2 3", "t-Reordering must not deliver again");

    ReceivePdu(rlc, 1);
    ReceivePdu(rlc, 3);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 2 3", "SNs below VR(UR) must be discarded");

    ReceivePdu(rlc, 4);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 2 3 4", "The next new PDU must be delivered");
    Simulator::Destroy();
}

void
NrSlRlcUmRxTestCase::TestOutOfOrderWrap()
{
    Ptr<NrSlRlc> rlc = CreateRlc(true);

    ReceivePdu(rlc, 1022);
    ReceivePdu(rlc, 0);
    ReceivePdu(rlc, 1);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "1022 0 1", "PDUs after a hole must not wait for it");

    ReceivePdu(rlc, 1023);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "1022 0 1 1023", "A late PDU must be delivered immediately");

    ReceivePdu(rlc, 0);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "1022 0 1 1023", "A duplicate must not be delivered");

    ReceivePdu(rlc, 2);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "1022 0 1 1023 2", "The next new PDU must not wait");

    Simulator::Run();
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "1022 0 1 1023 2", "Nothing may remain for t-Reordering");
    Simulator::Destroy();
}

void
NrSlRlcUmRxTestCase::TestInOrder()
{
    Ptr<NrSlRlc> rlc = CreateRlc(false);

    ReceivePdu(rlc, 0);
    ReceivePdu(rlc, 2);
    ReceivePdu(rlc, 3);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0", "PDUs after a hole must wait for it");

    ReceivePdu(rlc, 1);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 1 2 3", "Filling the hole must release the PDUs");

    ReceivePdu(rlc, 5);
    ReceivePdu(rlc, 6);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 1 2 3", "PDUs after a new hole must wait for it");

    Simulator::Run();
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "0 1 2 3 5 6", "t-Reordering expiry must release the PDUs");
    Simulator::Destroy();
}

void
NrSlRlcUmRxTestCase::TestInOrderWrap()
{
    Ptr<NrSlRlc> rlc = CreateRlc(false);

    ReceivePdu(rlc, 1022);
    ReceivePdu(rlc, 0);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "1022", "A PDU after a hole must wait for it");

    ReceivePdu(rlc, 1023);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "1022 1023 0", "VR(UR) must advance across the wrap");
    Simulator::Destroy();
}

void
NrSlRlcUmRxTestCase::TestInOrderWindowSlideAcrossWrap()
{
    Ptr<NrSlRlc> rlc = CreateRlc(false);

    ReceivePdu(rlc, 1000);
    ReceivePdu(rlc, 1002);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "1000", "A PDU after a hole must wait for it");

    // The window becomes [1003, 490], so SN 1002 falls outside it although SN 490
    // has the lower buffer key
    ReceivePdu(rlc, 490);
    NS_TEST_ASSERT_MSG_EQ(m_delivered, "1000 1002", "The SN outside the window must be delivered");

    Simulator::Run();
    NS_TEST_ASSERT_MSG_EQ(m_delivered,
                          "1000 1002 490",
                          "t-Reordering expiry must release the last PDU");
    Simulator::Destroy();
}

void
NrSlRlcUmRxTestCase::DoRun()
{
    TestOutOfOrderLatePdu();
    TestOutOfOrderExpiry();
    TestOutOfOrderWrap();
    TestInOrder();
    TestInOrderWrap();
    TestInOrderWindowSlideAcrossWrap();
}
