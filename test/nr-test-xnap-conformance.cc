// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-xnap-conformance.cc
 *
 * @brief Test suite `nr-xnap-conformance`: conformance-style round-trip tests of the
 * inter-gNB (Xn) signalling message headers that realise the Xn handover role, framed
 * as XnAP procedure conformance in the spirit of the elementary procedures of 3GPP TS
 * 38.423. Each test case encodes one XnAP procedure's message as it is put on the wire by
 * NrEpcXn (the per-message header wrapped by the common NrEpcXnHeader carrying the procedure
 * code and the initiating/successful/unsuccessful message type), serializes it into a
 * Packet, deserializes it into fresh headers, and asserts that every field it set
 * round-trips. Covered procedures: Handover Preparation (HANDOVER REQUEST, HANDOVER REQUEST
 * ACKNOWLEDGE, HANDOVER PREPARATION FAILURE), SN Status Transfer (including the per-bearer
 * DL/UL PDCP SN and DL/UL HFN full-COUNT status), UE Context Release, and Handover Cancel.
 * The common-header procedure code / message type is asserted for every procedure.
 *
 * Coverage boundary: the fields serialized by the headers are exercised; message parameters
 * that live only in the SAP structures and are never serialized into the header (the source
 * cell id, and the RRC context / transparent container carried as separate packet payload)
 * are outside the header round-trip and are not asserted here.
 *
 * Reference: 3GPP TS 38.423 (XnAP) clause 8 (elementary procedures) and clause 9.1 (message
 * functional definition and content); the clause of each procedure is given in the test case
 * documentation below.
 *
 * @note This is a self-consistency (encode/decode) test of the model's own wire format. The
 * model does not use the ASN.1 aligned PER transfer syntax of TS 38.423 clauses 9.3 and 9.4,
 * so the octets are not comparable with a real XnAP capture. The procedure codes and the
 * procedure criticalities are those of TS 38.423 clauses 9.3.7 and 9.3.3 and are checked
 * against the values of the specification.
 */

#include "ns3/ipv4-address.h"
#include "ns3/nr-epc-xn-header.h"
#include "ns3/nr-epc-xn-sap.h"
#include "ns3/nr-qos-flow.h"
#include "ns3/packet.h"
#include "ns3/test.h"

#include <cstdint>
#include <vector>

namespace ns3
{

namespace
{

/**
 * @brief Prepend the XnAP common header, mirroring NrEpcXn::DoSend*.
 *
 * The per-message header is expected to already be the outermost header of @p pdu; this adds
 * the NrEpcXnHeader on top, carrying the procedure code and message type of the elementary
 * procedure and echoing the length / number of IEs of the wrapped message.
 *
 * @param pdu the packet already carrying the per-message header
 * @param procedureCode the XnAP procedure code (NrEpcXnHeader::ProcedureCode_t)
 * @param messageType the XnAP message type (NrEpcXnHeader::TypeOfMessage_t)
 * @param lengthOfIes the length of IEs echoed into the common header
 * @param numberOfIes the number of IEs echoed into the common header
 */
void
WrapWithCommonHeader(Ptr<Packet> pdu,
                     uint8_t procedureCode,
                     uint8_t messageType,
                     uint32_t lengthOfIes,
                     uint32_t numberOfIes)
{
    NrEpcXnHeader common;
    common.SetMessageType(messageType);
    common.SetProcedureCode(procedureCode);
    common.SetLengthOfIes(lengthOfIes);
    common.SetNumberOfIes(numberOfIes);
    pdu->AddHeader(common);
}

} // namespace

/**
 * @ingroup tests
 *
 * @brief XnAP common header round-trip (TS 38.423 common PDU: procedure code and message
 * type of the elementary procedure).
 *
 * Reference: 3GPP TS 38.423 clause 9.3.4 (XnAP-PDU: initiating message, successful outcome,
 * unsuccessful outcome), clause 9.3.7 (procedure code constants) and clause 9.3.3 (criticality
 * of the elementary procedures).
 */
class NrXnapCommonHeaderTestCase : public TestCase
{
  public:
    NrXnapCommonHeaderTestCase()
        : TestCase("XnAP common header: procedure code and message type round-trip")
    {
    }

  private:
    void DoRun() override
    {
        // Every (procedure code, message type) combination used by NrEpcXn round-trips
        // through the fixed 7-octet common header.
        const std::vector<std::pair<uint8_t, uint8_t>> cases = {
            {NrEpcXnHeader::HandoverPreparation, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::HandoverPreparation, NrEpcXnHeader::SuccessfulOutcome},
            {NrEpcXnHeader::HandoverPreparation, NrEpcXnHeader::UnsuccessfulOutcome},
            {NrEpcXnHeader::SnStatusTransfer, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::UeContextRelease, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::HandoverCancel, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::HandoverSuccess, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::EarlyStatusTransfer, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::LoadIndication, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::ResourceStatusReporting, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::XnSetup, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::XnSetup, NrEpcXnHeader::SuccessfulOutcome},
            {NrEpcXnHeader::NgRanNodeConfigurationUpdate, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::NgRanNodeConfigurationUpdate, NrEpcXnHeader::SuccessfulOutcome},
            {NrEpcXnHeader::Reset, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::Reset, NrEpcXnHeader::SuccessfulOutcome},
            {NrEpcXnHeader::ErrorIndication, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::RetrieveUeContext, NrEpcXnHeader::InitiatingMessage},
            {NrEpcXnHeader::RetrieveUeContext, NrEpcXnHeader::SuccessfulOutcome},
        };

        for (const auto& [procedureCode, messageType] : cases)
        {
            NrEpcXnHeader h;
            h.SetProcedureCode(procedureCode);
            h.SetMessageType(messageType);
            h.SetLengthOfIes(20);
            h.SetNumberOfIes(4);

            NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(), 7, "the XnAP common header is 7 octets");

            Ptr<Packet> p = Create<Packet>();
            p->AddHeader(h);
            NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                                  h.GetSerializedSize(),
                                  "the serialized size matches the packet size");

            NrEpcXnHeader parsed;
            p->RemoveHeader(parsed);
            NS_TEST_ASSERT_MSG_EQ((uint32_t)parsed.GetProcedureCode(),
                                  (uint32_t)procedureCode,
                                  "the procedure code round-trips");
            NS_TEST_ASSERT_MSG_EQ((uint32_t)parsed.GetMessageType(),
                                  (uint32_t)messageType,
                                  "the message type round-trips");
            NS_TEST_ASSERT_MSG_EQ((uint32_t)parsed.GetCriticality(),
                                  (uint32_t)NrEpcXnHeader::GetProcedureCriticality(procedureCode),
                                  "the criticality of the procedure round-trips");
            NS_TEST_ASSERT_MSG_EQ(parsed.GetLengthOfIes(), 20, "the length round-trips");
            NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the common header is fully consumed");
        }

        // The procedure codes are the constants of TS 38.423 clause 9.3.7
        const std::vector<std::pair<uint8_t, uint8_t>> specCodes = {
            {NrEpcXnHeader::HandoverPreparation, 0},
            {NrEpcXnHeader::SnStatusTransfer, 1},
            {NrEpcXnHeader::HandoverCancel, 2},
            {NrEpcXnHeader::RetrieveUeContext, 3},
            {NrEpcXnHeader::UeContextRelease, 6},
            {NrEpcXnHeader::SnAddition, 7},
            {NrEpcXnHeader::XnSetup, 17},
            {NrEpcXnHeader::NgRanNodeConfigurationUpdate, 18},
            {NrEpcXnHeader::Reset, 20},
            {NrEpcXnHeader::ErrorIndication, 21},
            {NrEpcXnHeader::HandoverSuccess, 29},
            {NrEpcXnHeader::ConditionalHandoverCancel, 30},
            {NrEpcXnHeader::EarlyStatusTransfer, 31},
            {NrEpcXnHeader::ResourceStatusReporting, 35},
        };
        for (const auto& [modelCode, specCode] : specCodes)
        {
            NS_TEST_ASSERT_MSG_EQ((uint32_t)modelCode,
                                  (uint32_t)specCode,
                                  "the procedure code is the one of TS 38.423 clause 9.3.7");
            NS_TEST_ASSERT_MSG_EQ(NrEpcXnHeader::IsProcedureCodeSupported(modelCode),
                                  true,
                                  "the procedure is implemented");
        }
        NS_TEST_ASSERT_MSG_EQ(NrEpcXnHeader::IsProcedureCodeSupported(4),
                              false,
                              "RAN Paging (code 4) is not implemented");

        // Criticality of the elementary procedures (TS 38.423 clause 9.3.3)
        for (uint8_t code : {NrEpcXnHeader::HandoverPreparation,
                             NrEpcXnHeader::RetrieveUeContext,
                             NrEpcXnHeader::UeContextRelease,
                             NrEpcXnHeader::SnAddition,
                             NrEpcXnHeader::XnSetup,
                             NrEpcXnHeader::NgRanNodeConfigurationUpdate,
                             NrEpcXnHeader::Reset})
        {
            NS_TEST_ASSERT_MSG_EQ((uint32_t)NrEpcXnHeader::GetProcedureCriticality(code),
                                  (uint32_t)NrEpcXnHeader::Reject,
                                  "procedure " << +code << " has criticality reject");
        }
        for (uint8_t code : {NrEpcXnHeader::SnStatusTransfer,
                             NrEpcXnHeader::HandoverCancel,
                             NrEpcXnHeader::ErrorIndication,
                             NrEpcXnHeader::HandoverSuccess,
                             NrEpcXnHeader::ConditionalHandoverCancel,
                             NrEpcXnHeader::EarlyStatusTransfer,
                             NrEpcXnHeader::ResourceStatusReporting})
        {
            NS_TEST_ASSERT_MSG_EQ((uint32_t)NrEpcXnHeader::GetProcedureCriticality(code),
                                  (uint32_t)NrEpcXnHeader::Ignore,
                                  "procedure " << +code << " has criticality ignore");
        }

        // A body longer than 252 octets is represented by the length field
        for (uint32_t length : {252U, 253U, 1000U, 70000U})
        {
            NrEpcXnHeader h;
            h.SetProcedureCode(NrEpcXnHeader::HandoverPreparation);
            h.SetMessageType(NrEpcXnHeader::InitiatingMessage);
            h.SetLengthOfIes(length);
            h.SetNumberOfIes(4);
            Ptr<Packet> p = Create<Packet>();
            p->AddHeader(h);
            NrEpcXnHeader parsed;
            p->RemoveHeader(parsed);
            NS_TEST_ASSERT_MSG_EQ(parsed.GetLengthOfIes(),
                                  length,
                                  "a body length of " << length << " octets round-trips");
        }
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP Handover Preparation procedure (TS 38.423): the HANDOVER REQUEST, HANDOVER
 * REQUEST ACKNOWLEDGE and HANDOVER PREPARATION FAILURE messages, each wrapped by the common
 * header under the HandoverPreparation procedure code.
 *
 * Reference: 3GPP TS 38.423 clause 8.2.1 (Handover Preparation) and clauses 9.1.1.1, 9.1.1.2
 * and 9.1.1.3 (message contents). The "E-RAB" and "MME UE S1AP id" fields are LTE X2AP
 * (3GPP TS 36.423) names retained by the model for the PDU session resources and the AMF UE
 * NGAP ID.
 */
class NrXnapHandoverPreparationTestCase : public TestCase
{
  public:
    NrXnapHandoverPreparationTestCase()
        : TestCase("XnAP Handover Preparation: request, request-ack and preparation-failure")
    {
    }

  private:
    void DoRun() override
    {
        HandoverRequest();
        HandoverRequestAck();
        HandoverPreparationFailure();
    }

    /// HANDOVER REQUEST (initiating message of Handover Preparation).
    void HandoverRequest()
    {
        // Two E-RABs to be setup, with distinct QoS and transport parameters.
        std::vector<NrEpcXnSap::ErabToBeSetupItem> bearers;

        NrEpcXnSap::ErabToBeSetupItem b0;
        b0.erabId = 7;
        b0.erabLevelQosParameters.fiveQi = NrQosFlow::GBR_CONV_VIDEO;
        b0.erabLevelQosParameters.gbrQosInfo.gbrDl = 1000000;
        b0.erabLevelQosParameters.gbrQosInfo.gbrUl = 500000;
        b0.erabLevelQosParameters.gbrQosInfo.mbrDl = 2000000;
        b0.erabLevelQosParameters.gbrQosInfo.mbrUl = 1000000;
        b0.erabLevelQosParameters.arp.priorityLevel = 3;
        b0.erabLevelQosParameters.arp.preemptionCapability = true;
        b0.erabLevelQosParameters.arp.preemptionVulnerability = false;
        b0.dlForwarding = true;
        b0.dapsRequest = true;
        b0.transportLayerAddress = Ipv4Address("1.2.3.4");
        b0.gtpTeid = 0xdeadbeef;
        bearers.push_back(b0);

        NrEpcXnSap::ErabToBeSetupItem b1;
        b1.erabId = 9;
        b1.erabLevelQosParameters.fiveQi = NrQosFlow::NGBR_VIDEO_TCP_DEFAULT;
        b1.erabLevelQosParameters.gbrQosInfo.gbrDl = 0;
        b1.erabLevelQosParameters.gbrQosInfo.gbrUl = 0;
        b1.erabLevelQosParameters.gbrQosInfo.mbrDl = 0;
        b1.erabLevelQosParameters.gbrQosInfo.mbrUl = 0;
        b1.erabLevelQosParameters.arp.priorityLevel = 15;
        b1.erabLevelQosParameters.arp.preemptionCapability = false;
        b1.erabLevelQosParameters.arp.preemptionVulnerability = true;
        b1.dlForwarding = false;
        b1.transportLayerAddress = Ipv4Address("5.6.7.8");
        b1.gtpTeid = 0x12345678;
        bearers.push_back(b1);

        NrEpcXnHandoverRequestHeader h;
        h.SetOldGnbUeXnapId(0x1234);
        // The cause IE of HANDOVER REQUEST is serialized in a single octet, so only its low
        // 8 bits are on the wire; use an 8-bit value.
        h.SetCause(0x2a);
        h.SetTargetCellId(0x02bc);
        h.SetMmeUeS1apId(0xcafebabe);
        h.SetUeAggregateMaxBitRateDownlink(0x1122334455667788ULL);
        h.SetUeAggregateMaxBitRateUplink(0x99aabbccddeeff00ULL);
        h.SetBearers(bearers);

        // Base header (23 fixed + 27 UE context) is 50 octets, plus 48 per E-RAB.
        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              50 + 48 * 2,
                              "HANDOVER REQUEST serialized size (base + 2 E-RABs)");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::HandoverPreparation,
                             NrEpcXnHeader::InitiatingMessage,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::HandoverPreparation,
                              "procedure code is HandoverPreparation");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::InitiatingMessage,
                              "message type is InitiatingMessage");

        NrEpcXnHandoverRequestHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "old gNB UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCause(), 0x2a, "cause (8-bit)");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetTargetCellId(), 0x02bc, "target cell id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetMmeUeS1apId(), 0xcafebabe, "MME UE S1AP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetUeAggregateMaxBitRateDownlink(),
                              0x1122334455667788ULL,
                              "UE aggregate max bit rate downlink");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetUeAggregateMaxBitRateUplink(),
                              0x99aabbccddeeff00ULL,
                              "UE aggregate max bit rate uplink");

        auto out = parsed.GetBearers();
        NS_TEST_ASSERT_MSG_EQ(out.size(), bearers.size(), "E-RAB count round-trips");
        for (std::size_t k = 0; k < bearers.size(); ++k)
        {
            NS_TEST_ASSERT_MSG_EQ(out[k].erabId, bearers[k].erabId, "E-RAB id round-trips");
            NS_TEST_ASSERT_MSG_EQ((uint32_t)out[k].erabLevelQosParameters.fiveQi,
                                  (uint32_t)bearers[k].erabLevelQosParameters.fiveQi,
                                  "E-RAB 5QI round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].erabLevelQosParameters.gbrQosInfo.gbrDl,
                                  bearers[k].erabLevelQosParameters.gbrQosInfo.gbrDl,
                                  "E-RAB GBR DL round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].erabLevelQosParameters.gbrQosInfo.gbrUl,
                                  bearers[k].erabLevelQosParameters.gbrQosInfo.gbrUl,
                                  "E-RAB GBR UL round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].erabLevelQosParameters.gbrQosInfo.mbrDl,
                                  bearers[k].erabLevelQosParameters.gbrQosInfo.mbrDl,
                                  "E-RAB MBR DL round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].erabLevelQosParameters.gbrQosInfo.mbrUl,
                                  bearers[k].erabLevelQosParameters.gbrQosInfo.mbrUl,
                                  "E-RAB MBR UL round-trips");
            NS_TEST_ASSERT_MSG_EQ((uint32_t)out[k].erabLevelQosParameters.arp.priorityLevel,
                                  (uint32_t)bearers[k].erabLevelQosParameters.arp.priorityLevel,
                                  "E-RAB ARP priority level round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].erabLevelQosParameters.arp.preemptionCapability,
                                  bearers[k].erabLevelQosParameters.arp.preemptionCapability,
                                  "E-RAB ARP preemption capability round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].erabLevelQosParameters.arp.preemptionVulnerability,
                                  bearers[k].erabLevelQosParameters.arp.preemptionVulnerability,
                                  "E-RAB ARP preemption vulnerability round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].dlForwarding,
                                  bearers[k].dlForwarding,
                                  "E-RAB DL forwarding round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].dapsRequest,
                                  bearers[k].dapsRequest,
                                  "DAPS Request Information round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].transportLayerAddress.Get(),
                                  bearers[k].transportLayerAddress.Get(),
                                  "E-RAB transport layer address round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].gtpTeid, bearers[k].gtpTeid, "E-RAB GTP TEID round-trips");
        }

        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the HANDOVER REQUEST PDU is fully consumed");
    }

    /// HANDOVER REQUEST ACKNOWLEDGE (successful outcome of Handover Preparation).
    void HandoverRequestAck()
    {
        std::vector<NrEpcXnSap::ErabAdmittedItem> admitted;
        NrEpcXnSap::ErabAdmittedItem a0;
        a0.erabId = 7;
        a0.ulGtpTeid = 0x0a0b0c0d;
        a0.dlGtpTeid = 0x0d0c0b0a;
        a0.dapsAccepted = true;
        admitted.push_back(a0);
        NrEpcXnSap::ErabAdmittedItem a1;
        a1.erabId = 9;
        a1.ulGtpTeid = 0x11112222;
        a1.dlGtpTeid = 0x33334444;
        admitted.push_back(a1);

        std::vector<NrEpcXnSap::ErabNotAdmittedItem> notAdmitted;
        NrEpcXnSap::ErabNotAdmittedItem n0;
        n0.erabId = 11;
        n0.cause = 0xabcd;
        notAdmitted.push_back(n0);

        NrEpcXnHandoverRequestAckHeader h;
        h.SetOldGnbUeXnapId(0x1234);
        h.SetNewGnbUeXnapId(0x5678);
        h.SetAdmittedBearers(admitted);
        h.SetNotAdmittedBearers(notAdmitted);

        // Base 12 octets, plus 11 per admitted and 4 per not-admitted E-RAB.
        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              12 + 11 * 2 + 4 * 1,
                              "HANDOVER REQUEST ACK serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::HandoverPreparation,
                             NrEpcXnHeader::SuccessfulOutcome,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::HandoverPreparation,
                              "procedure code is HandoverPreparation");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::SuccessfulOutcome,
                              "message type is SuccessfulOutcome");

        NrEpcXnHandoverRequestAckHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "old gNB UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "new gNB UE XnAP id");

        auto outAdmitted = parsed.GetAdmittedBearers();
        NS_TEST_ASSERT_MSG_EQ(outAdmitted.size(), admitted.size(), "admitted E-RAB count");
        for (std::size_t k = 0; k < admitted.size(); ++k)
        {
            NS_TEST_ASSERT_MSG_EQ(outAdmitted[k].erabId, admitted[k].erabId, "admitted E-RAB id");
            NS_TEST_ASSERT_MSG_EQ(outAdmitted[k].ulGtpTeid,
                                  admitted[k].ulGtpTeid,
                                  "admitted E-RAB UL GTP TEID");
            NS_TEST_ASSERT_MSG_EQ(outAdmitted[k].dlGtpTeid,
                                  admitted[k].dlGtpTeid,
                                  "admitted E-RAB DL GTP TEID");
            NS_TEST_ASSERT_MSG_EQ(outAdmitted[k].dapsAccepted,
                                  admitted[k].dapsAccepted,
                                  "DAPS Response Information round-trips");
        }

        auto outNotAdmitted = parsed.GetNotAdmittedBearers();
        NS_TEST_ASSERT_MSG_EQ(outNotAdmitted.size(),
                              notAdmitted.size(),
                              "not-admitted E-RAB count");
        for (std::size_t k = 0; k < notAdmitted.size(); ++k)
        {
            NS_TEST_ASSERT_MSG_EQ(outNotAdmitted[k].erabId,
                                  notAdmitted[k].erabId,
                                  "not-admitted E-RAB id");
            NS_TEST_ASSERT_MSG_EQ(outNotAdmitted[k].cause,
                                  notAdmitted[k].cause,
                                  "not-admitted E-RAB cause");
        }

        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the HANDOVER REQUEST ACK PDU is fully consumed");
    }

    /// HANDOVER PREPARATION FAILURE (unsuccessful outcome of Handover Preparation).
    void HandoverPreparationFailure()
    {
        NrEpcXnHandoverPreparationFailureHeader h;
        h.SetOldGnbUeXnapId(0x1234);
        h.SetCause(0xabcd);
        h.SetCriticalityDiagnostics(0x5a5a);

        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              6,
                              "HANDOVER PREPARATION FAILURE serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::HandoverPreparation,
                             NrEpcXnHeader::UnsuccessfulOutcome,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::HandoverPreparation,
                              "procedure code is HandoverPreparation");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::UnsuccessfulOutcome,
                              "message type is UnsuccessfulOutcome");

        NrEpcXnHandoverPreparationFailureHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "old gNB UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCause(), 0xabcd, "cause (16-bit)");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCriticalityDiagnostics(),
                              0x5a5a,
                              "criticality diagnostics");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the HO PREPARATION FAILURE PDU is fully consumed");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP SN Status Transfer procedure (TS 38.423): the SN STATUS TRANSFER message
 * carrying per-E-RAB PDCP SN / HFN status. Exercises the full-COUNT transfer, i.e. the
 * DL/UL PDCP SN together with the recently added DL/UL HFN fields, and the UL receive-status
 * bitmap.
 *
 * Reference: 3GPP TS 38.423 clause 8.2.2 (SN Status Transfer), clause 9.1.1.4 (SN STATUS
 * TRANSFER) and clause 9.2.1.14 (DRBs Subject To Status Transfer List).
 */
class NrXnapSnStatusTransferTestCase : public TestCase
{
  public:
    NrXnapSnStatusTransferTestCase()
        : TestCase("XnAP SN Status Transfer: 12-bit and 18-bit PDCP SN COUNT round-trip")
    {
    }

  private:
    void DoRun() override
    {
        std::vector<NrEpcXnSap::ErabsSubjectToStatusTransferItem> items;

        // A DRB with a 12-bit PDCP SN: 12-bit SN, 20-bit HFN, bitmap of up to 2048 bits
        NrEpcXnSap::ErabsSubjectToStatusTransferItem it0;
        it0.erabId = 7;
        it0.pdcpSnLength = 12;
        it0.ulPdcpSn = 0x0111;
        it0.ulHfn = 0xfffff;
        it0.dlPdcpSn = 0x0fff;
        it0.dlHfn = 0x12345;
        it0.receiveStatusOfUlPdcpSdus.assign(NrEpcXnSap::m_maxRxStatusBits12, false);
        it0.receiveStatusOfUlPdcpSdus[0] = true;
        it0.receiveStatusOfUlPdcpSdus[5] = true;
        it0.receiveStatusOfUlPdcpSdus[NrEpcXnSap::m_maxRxStatusBits12 - 1] = true;
        items.push_back(it0);

        // A DRB with an 18-bit PDCP SN: 18-bit SN, 14-bit HFN, and a bitmap whose length is
        // not a multiple of 8
        NrEpcXnSap::ErabsSubjectToStatusTransferItem it1;
        it1.erabId = 13;
        it1.pdcpSnLength = 18;
        it1.ulPdcpSn = 0x3ffff;
        it1.ulHfn = 0x3fff;
        it1.dlPdcpSn = 0x2abcd;
        it1.dlHfn = 0x1234;
        it1.receiveStatusOfUlPdcpSdus.assign(101, false);
        it1.receiveStatusOfUlPdcpSdus[1] = true;
        it1.receiveStatusOfUlPdcpSdus[63] = true;
        it1.receiveStatusOfUlPdcpSdus[64] = true;
        it1.receiveStatusOfUlPdcpSdus[100] = true;
        items.push_back(it1);

        // A DRB without the optional Receive Status Of UL PDCP SDUs
        NrEpcXnSap::ErabsSubjectToStatusTransferItem it2;
        it2.erabId = 14;
        it2.pdcpSnLength = 18;
        it2.ulPdcpSn = 1;
        it2.dlPdcpSn = 2;
        items.push_back(it2);

        NrEpcXnSnStatusTransferHeader h;
        h.SetOldGnbUeXnapId(0x1234);
        h.SetNewGnbUeXnapId(0x5678);
        h.SetErabsSubjectToStatusTransferList(items);

        // Base 6 octets, plus 23 octets and the bitmap (rounded up to octets) per item.
        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              6 + (23 + 256) + (23 + 13) + 23,
                              "SN STATUS TRANSFER serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::SnStatusTransfer,
                             NrEpcXnHeader::InitiatingMessage,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::SnStatusTransfer,
                              "procedure code is SnStatusTransfer");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::InitiatingMessage,
                              "message type is InitiatingMessage");

        NrEpcXnSnStatusTransferHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "old gNB UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "new gNB UE XnAP id");

        auto out = parsed.GetErabsSubjectToStatusTransferList();
        NS_TEST_ASSERT_MSG_EQ(out.size(), items.size(), "E-RAB status item count round-trips");
        for (std::size_t k = 0; k < items.size(); ++k)
        {
            NS_TEST_ASSERT_MSG_EQ(out[k].erabId, items[k].erabId, "status item E-RAB id");
            NS_TEST_ASSERT_MSG_EQ(out[k].ulPdcpSn, items[k].ulPdcpSn, "UL PDCP SN round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].ulHfn, items[k].ulHfn, "UL HFN round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].dlPdcpSn, items[k].dlPdcpSn, "DL PDCP SN round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].dlHfn, items[k].dlHfn, "DL HFN round-trips");
            NS_TEST_ASSERT_MSG_EQ((uint32_t)out[k].pdcpSnLength,
                                  (uint32_t)items[k].pdcpSnLength,
                                  "PDCP SN length round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].receiveStatusOfUlPdcpSdus.size(),
                                  items[k].receiveStatusOfUlPdcpSdus.size(),
                                  "UL receive-status bitmap length round-trips");
            NS_TEST_ASSERT_MSG_EQ(
                (out[k].receiveStatusOfUlPdcpSdus == items[k].receiveStatusOfUlPdcpSdus),
                true,
                "the full UL receive-status bitmap round-trips");
        }

        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the SN STATUS TRANSFER PDU is fully consumed");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP UE Context Release procedure (TS 38.423): the UE CONTEXT RELEASE message.
 *
 * Reference: 3GPP TS 38.423 clause 8.2.7 (UE Context Release) and clause 9.1.1.5.
 */
class NrXnapUeContextReleaseTestCase : public TestCase
{
  public:
    NrXnapUeContextReleaseTestCase()
        : TestCase("XnAP UE Context Release: old/new gNB UE XnAP id round-trip")
    {
    }

  private:
    void DoRun() override
    {
        NrEpcXnUeContextReleaseHeader h;
        h.SetOldGnbUeXnapId(0x1234);
        h.SetNewGnbUeXnapId(0x5678);

        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(), 4, "UE CONTEXT RELEASE serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::UeContextRelease,
                             NrEpcXnHeader::InitiatingMessage,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::UeContextRelease,
                              "procedure code is UeContextRelease");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::InitiatingMessage,
                              "message type is InitiatingMessage");

        NrEpcXnUeContextReleaseHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "old gNB UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "new gNB UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the UE CONTEXT RELEASE PDU is fully consumed");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP Handover Cancel procedure (TS 38.423): the HANDOVER CANCEL message.
 *
 * Reference: 3GPP TS 38.423 clause 8.2.3 (Handover Cancel) and clause 9.1.1.6.
 */
class NrXnapHandoverCancelTestCase : public TestCase
{
  public:
    NrXnapHandoverCancelTestCase()
        : TestCase("XnAP Handover Cancel: old/new gNB UE XnAP id and cause round-trip")
    {
    }

  private:
    void DoRun() override
    {
        NrEpcXnHandoverCancelHeader h;
        h.SetOldGnbUeXnapId(0x1234);
        h.SetNewGnbUeXnapId(0x5678);
        h.SetCause(0xbeef);

        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(), 6, "HANDOVER CANCEL serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::HandoverCancel,
                             NrEpcXnHeader::InitiatingMessage,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::HandoverCancel,
                              "procedure code is HandoverCancel");
        // Class 2 elementary procedure (TS 38.423 clauses 8.1 and 8.2.3): an initiating message
        // without response
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::InitiatingMessage,
                              "message type is InitiatingMessage");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetCriticality(),
                              (uint32_t)NrEpcXnHeader::Ignore,
                              "the Handover Cancel procedure has criticality ignore");

        NrEpcXnHandoverCancelHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "old gNB UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "new gNB UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCause(), 0xbeef, "cause (16-bit)");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the HANDOVER CANCEL PDU is fully consumed");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP Handover Success and Early Status Transfer procedures (TS 38.423), used by the
 * DAPS handover: the HANDOVER SUCCESS and EARLY STATUS TRANSFER messages.
 *
 * Reference: 3GPP TS 38.423 clauses 8.2.8 and 9.1.1.12 (Handover Success) and clauses 8.2.10
 * and 9.1.1.14 (Early Status Transfer, first DL COUNT stage).
 */
class NrXnapDapsMessagesTestCase : public TestCase
{
  public:
    NrXnapDapsMessagesTestCase()
        : TestCase("XnAP Handover Success and Early Status Transfer round-trip")
    {
    }

  private:
    void DoRun() override
    {
        {
            NrEpcXnHandoverSuccessHeader h;
            h.SetOldGnbUeXnapId(0x1234);
            h.SetNewGnbUeXnapId(0x5678);
            h.SetTargetCellId(0x02bc);
            NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(), 6, "HANDOVER SUCCESS serialized size");

            Ptr<Packet> p = Create<Packet>();
            p->AddHeader(h);
            WrapWithCommonHeader(p,
                                 NrEpcXnHeader::HandoverSuccess,
                                 NrEpcXnHeader::InitiatingMessage,
                                 h.GetLengthOfIes(),
                                 h.GetNumberOfIes());

            NrEpcXnHeader common;
            p->RemoveHeader(common);
            NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                                  29,
                                  "procedure code is id-handoverSuccess");
            NrEpcXnHandoverSuccessHeader parsed;
            p->RemoveHeader(parsed);
            NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "source UE XnAP id");
            NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "target UE XnAP id");
            NS_TEST_ASSERT_MSG_EQ(parsed.GetTargetCellId(), 0x02bc, "requested target cell id");
            NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the HANDOVER SUCCESS PDU is fully consumed");
        }
        {
            std::vector<NrEpcXnSap::DrbsSubjectToEarlyStatusTransferItem> drbs;
            NrEpcXnSap::DrbsSubjectToEarlyStatusTransferItem d0;
            d0.erabId = 7;
            d0.pdcpSnLength = 12;
            d0.firstDlPdcpSn = 0xfff;
            d0.firstDlHfn = 0xfffff;
            drbs.push_back(d0);
            NrEpcXnSap::DrbsSubjectToEarlyStatusTransferItem d1;
            d1.erabId = 9;
            d1.pdcpSnLength = 18;
            d1.firstDlPdcpSn = 0x3ffff;
            d1.firstDlHfn = 0x3fff;
            drbs.push_back(d1);

            NrEpcXnEarlyStatusTransferHeader h;
            h.SetOldGnbUeXnapId(0x1234);
            h.SetNewGnbUeXnapId(0x5678);
            h.SetDrbsSubjectToEarlyStatusTransferList(drbs);
            NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                                  6 + 11 * 2,
                                  "EARLY STATUS TRANSFER serialized size");

            Ptr<Packet> p = Create<Packet>();
            p->AddHeader(h);
            WrapWithCommonHeader(p,
                                 NrEpcXnHeader::EarlyStatusTransfer,
                                 NrEpcXnHeader::InitiatingMessage,
                                 h.GetLengthOfIes(),
                                 h.GetNumberOfIes());

            NrEpcXnHeader common;
            p->RemoveHeader(common);
            NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                                  31,
                                  "procedure code is id-earlyStatusTransfer");
            NrEpcXnEarlyStatusTransferHeader parsed;
            p->RemoveHeader(parsed);
            NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "source UE XnAP id");
            NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "target UE XnAP id");
            auto out = parsed.GetDrbsSubjectToEarlyStatusTransferList();
            NS_TEST_ASSERT_MSG_EQ(out.size(), drbs.size(), "DRB count round-trips");
            for (std::size_t k = 0; k < drbs.size(); ++k)
            {
                NS_TEST_ASSERT_MSG_EQ(out[k].erabId, drbs[k].erabId, "bearer id round-trips");
                NS_TEST_ASSERT_MSG_EQ((uint32_t)out[k].pdcpSnLength,
                                      (uint32_t)drbs[k].pdcpSnLength,
                                      "PDCP SN length round-trips");
                NS_TEST_ASSERT_MSG_EQ(out[k].firstDlPdcpSn,
                                      drbs[k].firstDlPdcpSn,
                                      "FIRST DL COUNT PDCP SN round-trips");
                NS_TEST_ASSERT_MSG_EQ(out[k].firstDlHfn,
                                      drbs[k].firstDlHfn,
                                      "FIRST DL COUNT HFN round-trips");
            }
            NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the EARLY STATUS TRANSFER is fully consumed");
        }
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP messages and information elements of the conditional handover (TS 38.423): the
 * Conditional Handover Information Request IE of the HANDOVER REQUEST, the Conditional
 * Handover Information Acknowledge IE of the HANDOVER REQUEST ACKNOWLEDGE and the CONDITIONAL
 * HANDOVER CANCEL message.
 *
 * Reference: 3GPP TS 38.423 clause 8.2.1.2 (Handover Preparation with the Conditional Handover
 * Information Request and Acknowledge IEs), clauses 9.1.1.1 and 9.1.1.2 (their contents: CHO
 * Trigger, Target NG-RAN node UE XnAP ID, Estimated Arrival Probability; Requested Target Cell
 * ID, Maximum Number of CHO Preparations), clauses 8.2.9 and 9.1.1.13 (Conditional Handover
 * Cancel, a class 2 procedure initiated by the target NG-RAN node) and clauses 9.3.3 and 9.3.7
 * (criticality ignore, procedure code id-conditionalHandoverCancel = 30).
 */
class NrXnapConditionalHandoverTestCase : public TestCase
{
  public:
    NrXnapConditionalHandoverTestCase()
        : TestCase("XnAP conditional handover: CHO information IEs and CONDITIONAL HANDOVER CANCEL")
    {
    }

  private:
    void DoRun() override
    {
        ChoInformationRequest();
        ChoInformationAck();
        ConditionalHandoverCancel();
    }

    /// HANDOVER REQUEST with and without the Conditional Handover Information Request IE.
    void ChoInformationRequest()
    {
        NrEpcXnSap::ErabToBeSetupItem bearer;
        bearer.erabId = 5;
        bearer.erabLevelQosParameters.fiveQi = NrQosFlow::NGBR_VIDEO_TCP_DEFAULT;
        bearer.transportLayerAddress = Ipv4Address("1.2.3.4");
        bearer.gtpTeid = 0x01020304;

        NrEpcXnHandoverRequestHeader plain;
        plain.SetOldGnbUeXnapId(0x1234);
        plain.SetCause(1);
        plain.SetTargetCellId(7);
        plain.SetMmeUeS1apId(99);
        plain.SetUeAggregateMaxBitRateDownlink(1);
        plain.SetUeAggregateMaxBitRateUplink(2);
        plain.SetBearers({bearer});
        NS_TEST_ASSERT_MSG_EQ(plain.HasChoInformationRequest(),
                              false,
                              "the optional IE is absent by default");
        const uint32_t plainSize = plain.GetSerializedSize();
        const uint32_t plainIes = plain.GetNumberOfIes();
        {
            Ptr<Packet> p = Create<Packet>();
            p->AddHeader(plain);
            NrEpcXnHandoverRequestHeader parsed;
            p->RemoveHeader(parsed);
            NS_TEST_ASSERT_MSG_EQ(parsed.HasChoInformationRequest(),
                                  false,
                                  "a request without the IE is an ordinary handover request");
            NS_TEST_ASSERT_MSG_EQ(parsed.GetBearers().size(), 1, "the bearer list round-trips");
            NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the HANDOVER REQUEST is fully consumed");
        }

        NrEpcXnHandoverRequestHeader cho;
        cho.SetOldGnbUeXnapId(0x1234);
        cho.SetCause(1);
        cho.SetTargetCellId(7);
        cho.SetMmeUeS1apId(99);
        cho.SetUeAggregateMaxBitRateDownlink(1);
        cho.SetUeAggregateMaxBitRateUplink(2);
        cho.SetBearers({bearer});
        cho.SetChoInformationRequest(NrEpcXnSap::ChoReplace, 0x4321, 75);
        // Setting the IE again replaces its value without adding a second one
        cho.SetChoInformationRequest(NrEpcXnSap::ChoReplace, 0x4321, 75);
        NS_TEST_ASSERT_MSG_EQ(cho.GetSerializedSize(),
                              plainSize +
                                  NrEpcXnHandoverRequestHeader::CHO_INFORMATION_REQUEST_LENGTH,
                              "the IE adds its length to the HANDOVER REQUEST");
        NS_TEST_ASSERT_MSG_EQ(cho.GetNumberOfIes(), plainIes + 1, "the IE is counted once");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(cho);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              cho.GetSerializedSize(),
                              "the serialized size matches the packet size");
        WrapWithCommonHeader(p,
                             NrEpcXnHeader::HandoverPreparation,
                             NrEpcXnHeader::InitiatingMessage,
                             cho.GetLengthOfIes(),
                             cho.GetNumberOfIes());
        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::HandoverPreparation,
                              "a conditional handover is requested with Handover Preparation");
        NrEpcXnHandoverRequestHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.HasChoInformationRequest(), true, "the IE is present");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetChoTrigger(),
                              NrEpcXnSap::ChoReplace,
                              "CHO Trigger round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetChoTargetGnbUeXnapId(),
                              0x4321,
                              "Target NG-RAN node UE XnAP ID round-trips");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)parsed.GetChoEstimatedArrivalProbability(),
                              75,
                              "Estimated Arrival Probability round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "source UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetTargetCellId(), 7, "target cell id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetBearers().size(), 1, "the bearer list round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetBearers().at(0).gtpTeid, 0x01020304, "bearer TEID");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetSerializedSize(),
                              cho.GetSerializedSize(),
                              "the parsed length is the serialized one");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the HANDOVER REQUEST is fully consumed");

        // CHO-initiation, the trigger of a new candidate
        NrEpcXnHandoverRequestHeader initiation;
        initiation.SetUeAggregateMaxBitRateDownlink(1);
        initiation.SetUeAggregateMaxBitRateUplink(2);
        initiation.SetChoInformationRequest(NrEpcXnSap::ChoInitiation, 0, 0);
        Ptr<Packet> p2 = Create<Packet>();
        p2->AddHeader(initiation);
        NrEpcXnHandoverRequestHeader parsed2;
        p2->RemoveHeader(parsed2);
        NS_TEST_ASSERT_MSG_EQ(parsed2.HasChoInformationRequest(), true, "the IE is present");
        NS_TEST_ASSERT_MSG_EQ(parsed2.GetChoTrigger(),
                              NrEpcXnSap::ChoInitiation,
                              "CHO-initiation round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed2.GetBearers().empty(), true, "no bearer was set");
    }

    /// HANDOVER REQUEST ACKNOWLEDGE with and without the Conditional Handover Information
    /// Acknowledge IE.
    void ChoInformationAck()
    {
        NrEpcXnSap::ErabAdmittedItem admitted;
        admitted.erabId = 5;
        admitted.ulGtpTeid = 0x11;
        admitted.dlGtpTeid = 0x22;

        NrEpcXnHandoverRequestAckHeader plain;
        plain.SetOldGnbUeXnapId(0x1234);
        plain.SetNewGnbUeXnapId(0x5678);
        plain.SetAdmittedBearers({admitted});
        const uint32_t plainSize = plain.GetSerializedSize();
        {
            Ptr<Packet> p = Create<Packet>();
            p->AddHeader(plain);
            NrEpcXnHandoverRequestAckHeader parsed;
            p->RemoveHeader(parsed);
            NS_TEST_ASSERT_MSG_EQ(parsed.HasChoInformationAck(), false, "the IE is absent");
            NS_TEST_ASSERT_MSG_EQ(parsed.GetAdmittedBearers().size(), 1, "admitted list");
            NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the acknowledge is fully consumed");
        }

        NrEpcXnHandoverRequestAckHeader cho;
        cho.SetOldGnbUeXnapId(0x1234);
        cho.SetNewGnbUeXnapId(0x5678);
        cho.SetAdmittedBearers({admitted});
        cho.SetChoInformationAck(0x02bc, 8);
        NS_TEST_ASSERT_MSG_EQ(cho.GetSerializedSize(),
                              plainSize +
                                  NrEpcXnHandoverRequestAckHeader::CHO_INFORMATION_ACK_LENGTH,
                              "the IE adds its length to the HANDOVER REQUEST ACKNOWLEDGE");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(cho);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              cho.GetSerializedSize(),
                              "the serialized size matches the packet size");
        NrEpcXnHandoverRequestAckHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.HasChoInformationAck(), true, "the IE is present");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetChoRequestedTargetCellId(),
                              0x02bc,
                              "Requested Target Cell ID round-trips");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)parsed.GetChoMaxPreparations(),
                              8,
                              "Maximum Number of CHO Preparations round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "source UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "target UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetAdmittedBearers().size(), 1, "admitted list");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetAdmittedBearers().at(0).dlGtpTeid, 0x22, "DL TEID");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the acknowledge is fully consumed");
    }

    /// CONDITIONAL HANDOVER CANCEL (target to source NG-RAN node).
    void ConditionalHandoverCancel()
    {
        for (const std::vector<uint16_t>& cells :
             {std::vector<uint16_t>{}, std::vector<uint16_t>{3, 0x02bc}})
        {
            NrEpcXnConditionalHandoverCancelHeader h;
            h.SetOldGnbUeXnapId(0x1234);
            h.SetNewGnbUeXnapId(0x5678);
            h.SetCause(NrEpcXnSap::ChoResourcesTimeout);
            h.SetCandidateCellsToCancel(cells);
            NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                                  7 + 2 * cells.size(),
                                  "CONDITIONAL HANDOVER CANCEL serialized size");
            // Source and target UE XnAP ID and Cause are mandatory, the Candidate Cells To Be
            // Cancelled List is optional
            NS_TEST_ASSERT_MSG_EQ(h.GetNumberOfIes(),
                                  cells.empty() ? 3 : 4,
                                  "number of IEs of the CONDITIONAL HANDOVER CANCEL");

            Ptr<Packet> p = Create<Packet>();
            p->AddHeader(h);
            NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                                  h.GetSerializedSize(),
                                  "the serialized size matches the packet size");
            WrapWithCommonHeader(p,
                                 NrEpcXnHeader::ConditionalHandoverCancel,
                                 NrEpcXnHeader::InitiatingMessage,
                                 h.GetLengthOfIes(),
                                 h.GetNumberOfIes());

            NrEpcXnHeader common;
            p->RemoveHeader(common);
            NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                                  30,
                                  "procedure code is id-conditionalHandoverCancel");
            NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                                  (uint32_t)NrEpcXnHeader::InitiatingMessage,
                                  "a class 2 procedure: initiating message without response");
            NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetCriticality(),
                                  (uint32_t)NrEpcXnHeader::Ignore,
                                  "the Conditional Handover Cancel procedure has criticality "
                                  "ignore");

            NrEpcXnConditionalHandoverCancelHeader parsed;
            p->RemoveHeader(parsed);
            NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "source UE XnAP id");
            NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "target UE XnAP id");
            NS_TEST_ASSERT_MSG_EQ(parsed.GetCause(),
                                  (uint16_t)NrEpcXnSap::ChoResourcesTimeout,
                                  "cause round-trips");
            NS_TEST_ASSERT_MSG_EQ(parsed.GetCandidateCellsToCancel().size(),
                                  cells.size(),
                                  "Candidate Cells To Be Cancelled List size round-trips");
            for (std::size_t k = 0; k < cells.size(); k++)
            {
                NS_TEST_ASSERT_MSG_EQ(parsed.GetCandidateCellsToCancel().at(k),
                                      cells.at(k),
                                      "candidate cell round-trips");
            }
            NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                                  0,
                                  "the CONDITIONAL HANDOVER CANCEL is fully consumed");
        }
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP Xn Setup procedure (TS 38.423): the XN SETUP REQUEST and XN SETUP RESPONSE
 * messages of the NG-RAN node association setup, carrying the Global NG-RAN Node ID, PLMN
 * identity and the list of served NR cells (NR CGI, PCI, TAC, DL NR-ARFCN).
 *
 * Reference: 3GPP TS 38.423 clause 8.4.1 (Xn Setup), clauses 9.1.3.1 and 9.1.3.2 (message
 * contents) and clause 9.2.2.11 (Served Cell Information NR).
 */
class NrXnapXnSetupTestCase : public TestCase
{
  public:
    NrXnapXnSetupTestCase()
        : TestCase("XnAP Xn Setup: request and response served-cells round-trip")
    {
    }

  private:
    void DoRun() override
    {
        XnSetupRequest();
        XnSetupResponse();
    }

    /// Build a representative list of served NR cells.
    static std::vector<NrEpcXnSap::ServedCellInfoItem> MakeServedCells()
    {
        std::vector<NrEpcXnSap::ServedCellInfoItem> cells;
        NrEpcXnSap::ServedCellInfoItem c0;
        c0.nrCgi = 0x0abcde01;
        c0.pci = 123;
        c0.tac = 0x00abcdef;
        c0.nrArfcnDl = 632448;
        cells.push_back(c0);
        NrEpcXnSap::ServedCellInfoItem c1;
        c1.nrCgi = 0x0abcde02;
        c1.pci = 456;
        c1.tac = 0x00123456;
        c1.nrArfcnDl = 620000;
        cells.push_back(c1);
        return cells;
    }

    /// Assert a served-cell list round-trips field-for-field.
    void CheckServedCells(const std::vector<NrEpcXnSap::ServedCellInfoItem>& out,
                          const std::vector<NrEpcXnSap::ServedCellInfoItem>& in)
    {
        NS_TEST_ASSERT_MSG_EQ(out.size(), in.size(), "served cell count round-trips");
        for (std::size_t k = 0; k < in.size(); ++k)
        {
            NS_TEST_ASSERT_MSG_EQ(out[k].nrCgi, in[k].nrCgi, "served cell NR CGI round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].pci, in[k].pci, "served cell PCI round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].tac, in[k].tac, "served cell TAC round-trips");
            NS_TEST_ASSERT_MSG_EQ(out[k].nrArfcnDl,
                                  in[k].nrArfcnDl,
                                  "served cell DL NR-ARFCN round-trips");
        }
    }

    /// XN SETUP REQUEST (initiating message of Xn Setup).
    void XnSetupRequest()
    {
        auto cells = MakeServedCells();

        NrEpcXnSetupRequestHeader h;
        h.SetGlobalGnbId(0x00cafe01);
        h.SetPlmnId(0x00123456);
        h.SetServedCells(cells);

        // Base 10 octets (gNB id + PLMN + count), plus 14 per served cell.
        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              10 + 14 * 2,
                              "XN SETUP REQUEST serialized size (base + 2 served cells)");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::XnSetup,
                             NrEpcXnHeader::InitiatingMessage,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::XnSetup,
                              "procedure code is XnSetup");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::InitiatingMessage,
                              "message type is InitiatingMessage");

        NrEpcXnSetupRequestHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetGlobalGnbId(), 0x00cafe01, "global gNB id round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetPlmnId(), 0x00123456, "PLMN id round-trips");
        CheckServedCells(parsed.GetServedCells(), cells);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the XN SETUP REQUEST PDU is fully consumed");
    }

    /// XN SETUP RESPONSE (successful outcome of Xn Setup).
    void XnSetupResponse()
    {
        auto cells = MakeServedCells();

        NrEpcXnSetupResponseHeader h;
        h.SetGlobalGnbId(0x00beef02);
        h.SetPlmnId(0x00654321);
        h.SetServedCells(cells);

        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              10 + 14 * 2,
                              "XN SETUP RESPONSE serialized size (base + 2 served cells)");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::XnSetup,
                             NrEpcXnHeader::SuccessfulOutcome,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::XnSetup,
                              "procedure code is XnSetup");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::SuccessfulOutcome,
                              "message type is SuccessfulOutcome");

        NrEpcXnSetupResponseHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetGlobalGnbId(), 0x00beef02, "global gNB id round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetPlmnId(), 0x00654321, "PLMN id round-trips");
        CheckServedCells(parsed.GetServedCells(), cells);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the XN SETUP RESPONSE PDU is fully consumed");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP NG-RAN Node Configuration Update procedure (TS 38.423): the NG-RAN NODE
 * CONFIGURATION UPDATE message (served cells to add / delete) and its ACKNOWLEDGE.
 *
 * Reference: 3GPP TS 38.423 clause 8.4.2 (NG-RAN node Configuration Update) and clauses
 * 9.1.3.4 and 9.1.3.5 (message contents).
 */
class NrXnapNgRanNodeConfigUpdateTestCase : public TestCase
{
  public:
    NrXnapNgRanNodeConfigUpdateTestCase()
        : TestCase("XnAP NG-RAN Node Configuration Update: update and acknowledge round-trip")
    {
    }

  private:
    void DoRun() override
    {
        ConfigurationUpdate();
        ConfigurationUpdateAcknowledge();
    }

    /// NG-RAN NODE CONFIGURATION UPDATE (initiating message).
    void ConfigurationUpdate()
    {
        std::vector<NrEpcXnSap::ServedCellInfoItem> toAdd;
        NrEpcXnSap::ServedCellInfoItem c0;
        c0.nrCgi = 0x0a0b0c0d;
        c0.pci = 77;
        c0.tac = 0x00fedcba;
        c0.nrArfcnDl = 600000;
        toAdd.push_back(c0);

        std::vector<uint32_t> toDelete = {0x11223344, 0x55667788, 0x99aabbcc};

        NrEpcXnNgRanNodeConfigurationUpdateHeader h;
        h.SetGlobalGnbId(0x00abcd03);
        h.SetServedCellsToAdd(toAdd);
        h.SetServedCellsToDelete(toDelete);

        // Base 8 octets (gNB id + add-count + del-count), 14 per added cell, 4 per deleted CGI.
        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              8 + 14 * 1 + 4 * 3,
                              "NG-RAN NODE CONFIGURATION UPDATE serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::NgRanNodeConfigurationUpdate,
                             NrEpcXnHeader::InitiatingMessage,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::NgRanNodeConfigurationUpdate,
                              "procedure code is NgRanNodeConfigurationUpdate");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::InitiatingMessage,
                              "message type is InitiatingMessage");

        NrEpcXnNgRanNodeConfigurationUpdateHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetGlobalGnbId(), 0x00abcd03, "global gNB id round-trips");

        auto outAdd = parsed.GetServedCellsToAdd();
        NS_TEST_ASSERT_MSG_EQ(outAdd.size(), toAdd.size(), "served cells to add count round-trips");
        for (std::size_t k = 0; k < toAdd.size(); ++k)
        {
            NS_TEST_ASSERT_MSG_EQ(outAdd[k].nrCgi, toAdd[k].nrCgi, "add cell NR CGI round-trips");
            NS_TEST_ASSERT_MSG_EQ(outAdd[k].pci, toAdd[k].pci, "add cell PCI round-trips");
            NS_TEST_ASSERT_MSG_EQ(outAdd[k].tac, toAdd[k].tac, "add cell TAC round-trips");
            NS_TEST_ASSERT_MSG_EQ(outAdd[k].nrArfcnDl,
                                  toAdd[k].nrArfcnDl,
                                  "add cell DL NR-ARFCN round-trips");
        }

        auto outDel = parsed.GetServedCellsToDelete();
        NS_TEST_ASSERT_MSG_EQ(outDel.size(),
                              toDelete.size(),
                              "served cells to delete count round-trips");
        for (std::size_t k = 0; k < toDelete.size(); ++k)
        {
            NS_TEST_ASSERT_MSG_EQ(outDel[k], toDelete[k], "deleted cell NR CGI round-trips");
        }
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the CONFIGURATION UPDATE PDU is fully consumed");
    }

    /// NG-RAN NODE CONFIGURATION UPDATE ACKNOWLEDGE (successful outcome).
    void ConfigurationUpdateAcknowledge()
    {
        NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader h;
        h.SetGlobalGnbId(0x00abcd03);
        h.SetCriticalityDiagnostics(0x5a5a);

        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              6,
                              "CONFIGURATION UPDATE ACKNOWLEDGE serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::NgRanNodeConfigurationUpdate,
                             NrEpcXnHeader::SuccessfulOutcome,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::NgRanNodeConfigurationUpdate,
                              "procedure code is NgRanNodeConfigurationUpdate");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::SuccessfulOutcome,
                              "message type is SuccessfulOutcome");

        NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetGlobalGnbId(), 0x00abcd03, "global gNB id round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCriticalityDiagnostics(),
                              0x5a5a,
                              "criticality diagnostics round-trips");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the CONFIG UPDATE ACK PDU is fully consumed");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP Reset procedure (TS 38.423): the RESET REQUEST (cause + reset scope) and
 * RESET RESPONSE (criticality diagnostics) messages of the Xn interface reset.
 *
 * Reference: 3GPP TS 38.423 clause 8.4.4 (Reset) and clauses 9.1.3.10 and 9.1.3.11 (message
 * contents).
 */
class NrXnapResetTestCase : public TestCase
{
  public:
    NrXnapResetTestCase()
        : TestCase("XnAP Reset: request and response round-trip")
    {
    }

  private:
    void DoRun() override
    {
        ResetRequest();
        ResetResponse();
    }

    /// RESET REQUEST (initiating message of Reset).
    void ResetRequest()
    {
        NrEpcXnResetRequestHeader h;
        h.SetCause(0xbeef);
        h.SetResetType(1);

        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(), 3, "RESET REQUEST serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::Reset,
                             NrEpcXnHeader::InitiatingMessage,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::Reset,
                              "procedure code is Reset");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::InitiatingMessage,
                              "message type is InitiatingMessage");

        NrEpcXnResetRequestHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCause(), 0xbeef, "cause (16-bit) round-trips");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)parsed.GetResetType(), 1, "reset type round-trips");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the RESET REQUEST PDU is fully consumed");
    }

    /// RESET RESPONSE (successful outcome of Reset).
    void ResetResponse()
    {
        NrEpcXnResetResponseHeader h;
        h.SetCriticalityDiagnostics(0xa5a5);

        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(), 2, "RESET RESPONSE serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::Reset,
                             NrEpcXnHeader::SuccessfulOutcome,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::Reset,
                              "procedure code is Reset");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::SuccessfulOutcome,
                              "message type is SuccessfulOutcome");

        NrEpcXnResetResponseHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCriticalityDiagnostics(),
                              0xa5a5,
                              "criticality diagnostics round-trips");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the RESET RESPONSE PDU is fully consumed");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP Error Indication procedure (TS 38.423): the ERROR INDICATION message
 * carrying the (optional) UE XnAP IDs, cause and criticality diagnostics.
 *
 * Reference: 3GPP TS 38.423 clause 8.4.5 (Error Indication) and clause 9.1.3.12.
 */
class NrXnapErrorIndicationTestCase : public TestCase
{
  public:
    NrXnapErrorIndicationTestCase()
        : TestCase("XnAP Error Indication: UE XnAP ids, cause and criticality round-trip")
    {
    }

  private:
    void DoRun() override
    {
        NrEpcXnErrorIndicationHeader h;
        h.SetOldGnbUeXnapId(0x1234);
        h.SetNewGnbUeXnapId(0x5678);
        h.SetCause(0xabcd);
        h.SetCriticalityDiagnostics(0x0f0f);

        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(), 8, "ERROR INDICATION serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::ErrorIndication,
                             NrEpcXnHeader::InitiatingMessage,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::ErrorIndication,
                              "procedure code is ErrorIndication");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::InitiatingMessage,
                              "message type is InitiatingMessage");

        NrEpcXnErrorIndicationHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "old gNB UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "new gNB UE XnAP id");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCause(), 0xabcd, "cause (16-bit) round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCriticalityDiagnostics(),
                              0x0f0f,
                              "criticality diagnostics round-trips");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the ERROR INDICATION PDU is fully consumed");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP Retrieve UE Context procedure (TS 38.423): the RETRIEVE UE CONTEXT REQUEST
 * (used in RRC re-establishment at a new gNB) and RETRIEVE UE CONTEXT RESPONSE messages.
 *
 * Reference: 3GPP TS 38.423 clause 8.2.4 (Retrieve UE Context) and clauses 9.1.1.8 and
 * 9.1.1.9 (message contents). The RETRIEVE UE CONTEXT FAILURE message (clause 9.1.1.10) is
 * not modelled.
 */
class NrXnapRetrieveUeContextTestCase : public TestCase
{
  public:
    NrXnapRetrieveUeContextTestCase()
        : TestCase("XnAP Retrieve UE Context: request, response and failure round-trip")
    {
    }

  private:
    void DoRun() override
    {
        RetrieveRequest();
        RetrieveResponse();
        RetrieveFailure();
    }

    /// RETRIEVE UE CONTEXT REQUEST (initiating message).
    void RetrieveRequest()
    {
        NrEpcXnRetrieveUeContextRequestHeader h;
        h.SetNewGnbUeXnapId(0x5678);
        h.SetCRnti(0x9abc);
        h.SetSourceCellId(0x0abcde01);
        h.SetCause(0x0011);
        // TS 38.423 clause 9.1.1.8: Integrity protection, the shortMAC-I of the
        // RRCReestablishmentRequest
        h.SetIntegrityProtection(0xbeef);

        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              12,
                              "RETRIEVE UE CONTEXT REQUEST serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::RetrieveUeContext,
                             NrEpcXnHeader::InitiatingMessage,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::RetrieveUeContext,
                              "procedure code is RetrieveUeContext");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::InitiatingMessage,
                              "message type is InitiatingMessage");

        NrEpcXnRetrieveUeContextRequestHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "new gNB UE XnAP id round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCRnti(), 0x9abc, "C-RNTI round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetSourceCellId(),
                              0x0abcde01,
                              "source cell id (NR CGI) round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCause(), 0x0011, "cause round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetIntegrityProtection(),
                              0xbeef,
                              "integrity protection round-trips");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the RETRIEVE UE CONTEXT REQUEST is fully consumed");
    }

    /// RETRIEVE UE CONTEXT RESPONSE (successful outcome).
    void RetrieveResponse()
    {
        std::vector<NrEpcXnSap::ErabAdmittedItem> admitted;
        NrEpcXnSap::ErabAdmittedItem a0;
        a0.erabId = 5;
        a0.ulGtpTeid = 0x0a0b0c0d;
        a0.dlGtpTeid = 0x0d0c0b0a;
        admitted.push_back(a0);
        NrEpcXnSap::ErabAdmittedItem a1;
        a1.erabId = 8;
        a1.ulGtpTeid = 0xaabbccdd;
        a1.dlGtpTeid = 0xddccbbaa;
        admitted.push_back(a1);

        NrEpcXnRetrieveUeContextResponseHeader h;
        h.SetOldGnbUeXnapId(0x1234);
        h.SetNewGnbUeXnapId(0x5678);
        h.SetTargetCellId(0x0abcde02);
        h.SetAdmittedBearers(admitted);
        // TS 38.423 clause 9.1.1.9, UE Context Information - Retrieve UE Context Response
        NrEpcXnSap::ErabToBeSetupItem bearer;
        bearer.erabId = 5;
        bearer.erabLevelQosParameters = NrQosFlow(NrQosFlow::NGBR_VIDEO_TCP_DEFAULT);
        bearer.dlForwarding = true;
        bearer.transportLayerAddress = Ipv4Address("10.0.0.7");
        bearer.gtpTeid = 0x01020304;
        h.SetAmfUeNgapId(0x0000000a0b0c0d0eULL);
        h.SetUeContextBearers({bearer});

        // Base 24 octets (ids, target CGI, count, AMF UE NGAP ID, count), plus 10 per admitted
        // bearer and 48 per bearer of the UE context.
        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              24 + 10 * 2 + 48,
                              "RETRIEVE UE CONTEXT RESPONSE serialized size");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the packet size");

        WrapWithCommonHeader(p,
                             NrEpcXnHeader::RetrieveUeContext,
                             NrEpcXnHeader::SuccessfulOutcome,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());

        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              (uint32_t)NrEpcXnHeader::RetrieveUeContext,
                              "procedure code is RetrieveUeContext");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::SuccessfulOutcome,
                              "message type is SuccessfulOutcome");

        NrEpcXnRetrieveUeContextResponseHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetOldGnbUeXnapId(), 0x1234, "old gNB UE XnAP id round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "new gNB UE XnAP id round-trips");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetTargetCellId(),
                              0x0abcde02,
                              "target cell id (NR CGI) round-trips");

        auto out = parsed.GetAdmittedBearers();
        NS_TEST_ASSERT_MSG_EQ(out.size(), admitted.size(), "admitted bearer count round-trips");
        for (std::size_t k = 0; k < admitted.size(); ++k)
        {
            NS_TEST_ASSERT_MSG_EQ(out[k].erabId, admitted[k].erabId, "admitted bearer id");
            NS_TEST_ASSERT_MSG_EQ(out[k].ulGtpTeid, admitted[k].ulGtpTeid, "admitted UL GTP TEID");
            NS_TEST_ASSERT_MSG_EQ(out[k].dlGtpTeid, admitted[k].dlGtpTeid, "admitted DL GTP TEID");
        }
        NS_TEST_ASSERT_MSG_EQ(parsed.GetAmfUeNgapId(),
                              0x0000000a0b0c0d0eULL,
                              "AMF UE NGAP ID round-trips");
        auto context = parsed.GetUeContextBearers();
        NS_TEST_ASSERT_MSG_EQ(context.size(), 1, "UE context bearer count round-trips");
        if (context.size() == 1)
        {
            NS_TEST_ASSERT_MSG_EQ(context[0].erabId, 5, "UE context bearer id");
            NS_TEST_ASSERT_MSG_EQ(context[0].erabLevelQosParameters.fiveQi,
                                  NrQosFlow::NGBR_VIDEO_TCP_DEFAULT,
                                  "UE context bearer QoS");
            NS_TEST_ASSERT_MSG_EQ(context[0].dlForwarding, true, "UE context DL forwarding");
            NS_TEST_ASSERT_MSG_EQ(context[0].transportLayerAddress,
                                  Ipv4Address("10.0.0.7"),
                                  "UE context transport layer address");
            NS_TEST_ASSERT_MSG_EQ(context[0].gtpTeid, 0x01020304, "UE context GTP TEID");
        }
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(),
                              0,
                              "the RETRIEVE UE CONTEXT RESPONSE is fully consumed");
    }

    /// RETRIEVE UE CONTEXT FAILURE (unsuccessful outcome, TS 38.423 clauses 8.2.4.3, 9.1.1.10).
    void RetrieveFailure()
    {
        NrEpcXnRetrieveUeContextFailureHeader h;
        h.SetNewGnbUeXnapId(0x5678);
        h.SetCause(0x0003);
        NS_TEST_ASSERT_MSG_EQ(h.GetSerializedSize(),
                              4,
                              "RETRIEVE UE CONTEXT FAILURE serialized size");
        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        WrapWithCommonHeader(p,
                             NrEpcXnHeader::RetrieveUeContext,
                             NrEpcXnHeader::UnsuccessfulOutcome,
                             h.GetLengthOfIes(),
                             h.GetNumberOfIes());
        NrEpcXnHeader common;
        p->RemoveHeader(common);
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetProcedureCode(),
                              3,
                              "id-retrieveUEContext is 3 (TS 38.423 clause 9.3.7)");
        NS_TEST_ASSERT_MSG_EQ((uint32_t)common.GetMessageType(),
                              (uint32_t)NrEpcXnHeader::UnsuccessfulOutcome,
                              "message type is UnsuccessfulOutcome");
        NrEpcXnRetrieveUeContextFailureHeader parsed;
        p->RemoveHeader(parsed);
        NS_TEST_ASSERT_MSG_EQ(parsed.GetNewGnbUeXnapId(), 0x5678, "new gNB UE XnAP id reference");
        NS_TEST_ASSERT_MSG_EQ(parsed.GetCause(), 0x0003, "cause round-trips");
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), 0, "the RETRIEVE UE CONTEXT FAILURE is consumed");
    }
};

/**
 * @ingroup tests
 *
 * @brief The `nr-xnap-conformance` test suite.
 *
 * Reference: 3GPP TS 38.423 (XnAP) clauses 8.2 (basic mobility procedures), 8.4 (global
 * procedures) and 9.1 (message contents).
 */
class NrXnapConformanceTestSuite : public TestSuite
{
  public:
    NrXnapConformanceTestSuite()
        : TestSuite("nr-xnap-conformance", Type::UNIT)
    {
        AddTestCase(new NrXnapCommonHeaderTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapHandoverPreparationTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapSnStatusTransferTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapUeContextReleaseTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapHandoverCancelTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapDapsMessagesTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapConditionalHandoverTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapXnSetupTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapNgRanNodeConfigUpdateTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapResetTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapErrorIndicationTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapRetrieveUeContextTestCase(), Duration::QUICK);
    }
};

static NrXnapConformanceTestSuite g_nrXnapConformanceTestSuite;

} // namespace ns3
