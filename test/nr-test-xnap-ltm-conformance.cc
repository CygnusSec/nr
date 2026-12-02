// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-xnap-ltm-conformance.cc
 *
 * @brief Test suite `nr-xnap-ltm-conformance`: conformance-style tests of the XnAP messages of
 * the Rel-19 inter-gNB L1/L2 Triggered Mobility (LTM) procedures of 3GPP TS 38.423 V19.4.0
 * clause 8.6 (message contents in clause 9.1.5). Each test case fills the parameters of one
 * message, serializes the message header into a Packet under the common NrEpcXnHeader,
 * deserializes it into fresh headers and checks that every parameter round-trips, both with all
 * the optional IEs present and with all of them absent. The serialized size, the number of IEs
 * and the procedure code constants are checked against the values of the specification.
 *
 * @note This is a self-consistency (encode/decode) test of the model's own wire format. The
 * model does not use the ASN.1 aligned PER transfer syntax of TS 38.423 clause 9.4, so the
 * octets are not comparable with a real XnAP capture. The procedure codes, the ProtocolIE-IDs
 * and the criticalities are those of TS 38.423 clauses 9.3.7, 9.3.3 and 9.3.4.
 */

#include "ns3/nr-epc-xn-header.h"
#include "ns3/nr-epc-xn-ltm-header.h"
#include "ns3/packet.h"
#include "ns3/test.h"

#include <cstdint>
#include <vector>

namespace ns3
{

/**
 * @ingroup tests
 *
 * @brief Base class of the LTM message test cases: round-trip of one message through a Packet.
 */
class NrXnapLtmMessageTestCase : public TestCase
{
  public:
    /**
     * Constructor.
     * @param name the name of the test case
     */
    NrXnapLtmMessageTestCase(const std::string& name)
        : TestCase(name)
    {
    }

  protected:
    /// Size of the common NrEpcXnHeader, in octets
    static constexpr uint32_t COMMON_HEADER_SIZE = 7;

    /**
     * Serialize a message under the common XnAP header, deserialize it and check the sizes, the
     * procedure code and the message type.
     *
     * @tparam H type of the message header
     * @tparam P type of the parameters of the message
     * @param params the parameters to encode
     * @param procedureCode the procedure code of the elementary procedure
     * @param messageType the message type (a NrEpcXnHeader::TypeOfMessage_t value)
     * @param expectedSize the expected size of the message header, in octets
     * @param expectedIes the expected number of IEs
     * @return the decoded parameters
     */
    template <typename H, typename P>
    P RoundTrip(const P& params,
                uint8_t procedureCode,
                uint8_t messageType,
                uint32_t expectedSize,
                uint32_t expectedIes)
    {
        H h;
        h.SetParams(params);
        NS_TEST_EXPECT_MSG_EQ(h.GetSerializedSize(), expectedSize, "serialized size");
        NS_TEST_EXPECT_MSG_EQ(h.GetLengthOfIes(), expectedSize, "length of IEs");
        NS_TEST_EXPECT_MSG_EQ(h.GetNumberOfIes(), expectedIes, "number of IEs");

        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_EXPECT_MSG_EQ(p->GetSize(),
                              h.GetSerializedSize(),
                              "the serialized size matches the octets written");

        NrEpcXnHeader common;
        common.SetMessageType(messageType);
        common.SetProcedureCode(procedureCode);
        common.SetLengthOfIes(h.GetLengthOfIes());
        common.SetNumberOfIes(h.GetNumberOfIes());
        p->AddHeader(common);
        NS_TEST_EXPECT_MSG_EQ(p->GetSize(), COMMON_HEADER_SIZE + expectedSize, "size of the PDU");

        NrEpcXnHeader parsedCommon;
        p->RemoveHeader(parsedCommon);
        NS_TEST_EXPECT_MSG_EQ(+parsedCommon.GetProcedureCode(), +procedureCode, "procedure code");
        NS_TEST_EXPECT_MSG_EQ(+parsedCommon.GetMessageType(), +messageType, "message type");
        NS_TEST_EXPECT_MSG_EQ(parsedCommon.GetLengthOfIes(), expectedSize, "length of IEs");

        H parsed;
        const uint32_t consumed = p->RemoveHeader(parsed);
        NS_TEST_EXPECT_MSG_EQ(consumed, expectedSize, "octets consumed by the decoder");
        NS_TEST_EXPECT_MSG_EQ(p->GetSize(), 0, "the PDU is fully consumed");
        NS_TEST_EXPECT_MSG_EQ(parsed.GetSerializedSize(),
                              expectedSize,
                              "the decoded header has the same length");
        NS_TEST_EXPECT_MSG_EQ(parsed.GetNumberOfIes(), expectedIes, "decoded number of IEs");
        return parsed.GetParams();
    }

    /**
     * Compare two Early Sync Information IEs member by member.
     * @param a the decoded value
     * @param b the expected value
     */
    void CheckEarlySyncInformation(const NrEpcXnLtmEarlySyncInformation& a,
                                   const NrEpcXnLtmEarlySyncInformation& b)
    {
        NS_TEST_ASSERT_MSG_EQ(a.earlyRachResourcesList.size(),
                              b.earlyRachResourcesList.size(),
                              "size of the Early RACH Resources List");
        for (std::size_t k = 0; k < b.earlyRachResourcesList.size(); k++)
        {
            const auto& x = a.earlyRachResourcesList[k];
            const auto& y = b.earlyRachResourcesList[k];
            NS_TEST_EXPECT_MSG_EQ(x.gnbId, y.gnbId, "Global gNB ID");
            NS_TEST_EXPECT_MSG_EQ(x.requesterId, y.requesterId, "Requester ID");
            NS_TEST_EXPECT_MSG_EQ((x.preambleIndexList == y.preambleIndexList),
                                  true,
                                  "Preamble Index List");
        }
    }
};

/**
 * @ingroup tests
 *
 * @brief Procedure codes, criticalities and classes of the LTM elementary procedures.
 *
 * Reference: 3GPP TS 38.423 V19.4.0 clause 9.3.7 (id-lTMConfigurationUpdate 55,
 * id-cSIRSCoordination 56, id-cellSwitchNotification 57, id-tAInformationTransfer 58,
 * id-lTMCancel 59, the ProtocolIE-ID constants and maxnoofLTMCells, maxnoofTAList,
 * maxnoofEarlyRACHResourcesID), clause 9.3.3 (criticality of the elementary procedures) and
 * clause 8.1 (Table 8.1-1, class 1 procedures; Table 8.1-2, class 2 procedures).
 */
class NrXnapLtmProcedureCodesTestCase : public TestCase
{
  public:
    NrXnapLtmProcedureCodesTestCase()
        : TestCase("XnAP LTM: procedure codes, criticality and class of the procedures")
    {
    }

  private:
    void DoRun() override
    {
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::LTM_CONFIGURATION_UPDATE, 55, "lTMConfigurationUpdate");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::CSI_RS_COORDINATION, 56, "cSIRSCoordination");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::CELL_SWITCH_NOTIFICATION, 57, "cellSwitchNotification");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::TA_INFORMATION_TRANSFER, 58, "tAInformationTransfer");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::LTM_CANCEL, 59, "lTMCancel");

        /// Expected properties of an elementary procedure
        struct Procedure
        {
            uint8_t code;        ///< procedure code
            uint8_t criticality; ///< criticality of clause 9.3.3
            bool class1;         ///< listed in Table 8.1-1
        };

        const std::vector<Procedure> procedures = {
            {NrEpcXnLtm::LTM_CONFIGURATION_UPDATE, NrEpcXnHeader::Reject, true},
            {NrEpcXnLtm::CSI_RS_COORDINATION, NrEpcXnHeader::Reject, true},
            {NrEpcXnLtm::CELL_SWITCH_NOTIFICATION, NrEpcXnHeader::Ignore, false},
            {NrEpcXnLtm::TA_INFORMATION_TRANSFER, NrEpcXnHeader::Ignore, false},
            {NrEpcXnLtm::LTM_CANCEL, NrEpcXnHeader::Ignore, false},
        };
        for (const auto& procedure : procedures)
        {
            NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::GetProcedureCriticality(procedure.code),
                                  +procedure.criticality,
                                  "criticality of procedure " << +procedure.code);
            NS_TEST_EXPECT_MSG_EQ(NrEpcXnLtm::IsClass1(procedure.code),
                                  procedure.class1,
                                  "class of procedure " << +procedure.code);
        }

        // The helpers defer to NrEpcXnHeader for the procedures that are not LTM procedures
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::GetProcedureCriticality(NrEpcXnHeader::HandoverCancel),
                              +NrEpcXnHeader::Ignore,
                              "criticality of Handover Cancel");
        NS_TEST_EXPECT_MSG_EQ(
            +NrEpcXnLtm::GetProcedureCriticality(NrEpcXnHeader::HandoverPreparation),
            +NrEpcXnHeader::Reject,
            "criticality of Handover Preparation");
        NS_TEST_EXPECT_MSG_EQ(NrEpcXnLtm::IsClass1(NrEpcXnHeader::HandoverCancel),
                              false,
                              "Handover Cancel is not an LTM class 1 procedure");

        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_CAUSE, 7, "id-Cause");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_SOURCE_NG_RAN_NODE_UE_XNAP_ID,
                              73,
                              "id-sourceNG-RANnodeUEXnAPID");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_TARGET_CELL_GLOBAL_ID, 78, "id-targetCellGlobalID");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_TARGET_NG_RAN_NODE_UE_XNAP_ID,
                              79,
                              "id-targetNG-RANnodeUEXnAPID");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_LTM_CELL_SWITCH_INFORMATION,
                              497,
                              "id-LTMCellSwitchInformation");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_LTM_UE_ASSOCIATION_INFORMATION_LIST,
                              498,
                              "id-LTMUEAssociationInformation-List");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_CELL_SWITCH_TA_INFORMATION_LIST,
                              499,
                              "id-CellSwitchTAInformation-List");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_TA_INFORMATION_LIST, 500, "id-TAInformation-List");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_LTM_UPDATES_TO_CELL_LIST,
                              502,
                              "id-LTMUpdatesToCandidateCellInformation-List");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_LTM_UE_SECURITY_INFORMATION,
                              503,
                              "id-LTMUESecurityInformation");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_NG_RAN_NODE1_ID, 504, "id-NGRAN-Node1-ID");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_NG_RAN_NODE2_ID, 505, "id-NGRAN-Node2-ID");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_LTM_UPDATES_FROM_CELL_LIST,
                              506,
                              "id-LTMUpdatesFromCandidateCellInformation-List");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_LTM_CELLS_TO_BE_CANCELLED_LIST,
                              507,
                              "id-LTMCandidateCellsToBeCancelled-List");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_SERVING_GNB_ID, 551, "id-ServingGNB-ID");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_EARLY_SYNC_RESOURCES_TO_ADD,
                              555,
                              "id-earlySyncResourcestoAdd");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_EARLY_SYNC_RESOURCES_TO_RELEASE,
                              556,
                              "id-earlySyncResourcestoRelease");
        NS_TEST_EXPECT_MSG_EQ(+NrEpcXnLtm::ID_EARLY_SYNC_INFORMATION,
                              557,
                              "id-earlySyncInformation");

        NS_TEST_EXPECT_MSG_EQ(NrEpcXnLtm::MAX_NO_OF_LTM_CELLS, 8, "maxnoofLTMCells");
        NS_TEST_EXPECT_MSG_EQ(NrEpcXnLtm::MAX_NO_OF_TA_LIST, 8, "maxnoofTAList");
        NS_TEST_EXPECT_MSG_EQ(NrEpcXnLtm::MAX_NO_OF_EARLY_RACH_RESOURCES_ID,
                              8,
                              "maxnoofEarlyRACHResourcesID");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP Cell Switch Notification procedure: the CELL SWITCH NOTIFICATION message.
 *
 * Reference: 3GPP TS 38.423 V19.4.0 clause 8.6.3 (Cell Switch Notification) and clause
 * 9.1.5.5 (CELL SWITCH NOTIFICATION).
 */
class NrXnapCellSwitchNotificationTestCase : public NrXnapLtmMessageTestCase
{
  public:
    NrXnapCellSwitchNotificationTestCase()
        : NrXnapLtmMessageTestCase("XnAP Cell Switch Notification: CELL SWITCH NOTIFICATION")
    {
    }

  private:
    void DoRun() override
    {
        // All the optional IEs present
        NrEpcXnCellSwitchNotificationParams params;
        params.sourceNgRanNodeUeXnapId = 0x89abcdef;
        params.targetNgRanNodeUeXnapId = 0x01234567;
        params.targetCellId = 0x1357;
        params.cellSwitchInformation =
            NrEpcXnLtmCellSwitchInformation{.jointOrDlTciStateId = 93, .ulTciStateId = 41};
        params.ueAssociationInformationList = {
            {.candidateCellId = 5, .lastTargetNgRanNodeUeXnapId = 0xfedcba98},
            {.candidateCellId = 6, .lastTargetNgRanNodeUeXnapId = 7},
        };
        params.cellSwitchTaInformationList = {
            {.candidateCellId = 5, .taValue = 4095, .tagIdPointer = 3},
            {.candidateCellId = 6, .taValue = 17, .tagIdPointer = std::nullopt},
        };

        // 1 (number of IEs) + 9 + 9 (UE XnAP IDs) + 7 (cell ID) + 8 (TCI states)
        // + 19 (two UE associations) + 18 (two TA items, one with a Tag ID Pointer)
        auto parsed =
            RoundTrip<NrEpcXnCellSwitchNotificationHeader>(params,
                                                           NrEpcXnLtm::CELL_SWITCH_NOTIFICATION,
                                                           NrEpcXnHeader::InitiatingMessage,
                                                           71,
                                                           6);
        NS_TEST_EXPECT_MSG_EQ(parsed.sourceNgRanNodeUeXnapId, 0x89abcdef, "source UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.targetNgRanNodeUeXnapId, 0x01234567, "target UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.targetCellId, 0x1357, "Target Cell Global ID");
        NS_TEST_ASSERT_MSG_EQ(parsed.cellSwitchInformation.has_value(),
                              true,
                              "LTM Cell Switch Information is present");
        NS_TEST_EXPECT_MSG_EQ(+parsed.cellSwitchInformation->jointOrDlTciStateId,
                              93,
                              "Joint or DL TCI State ID");
        NS_TEST_ASSERT_MSG_EQ(parsed.cellSwitchInformation->ulTciStateId.has_value(),
                              true,
                              "UL TCI State ID is present");
        NS_TEST_EXPECT_MSG_EQ(+*parsed.cellSwitchInformation->ulTciStateId, 41, "UL TCI State ID");
        NS_TEST_ASSERT_MSG_EQ(parsed.ueAssociationInformationList.size(),
                              2,
                              "size of the LTM UE Association Information List");
        for (std::size_t k = 0; k < 2; k++)
        {
            NS_TEST_EXPECT_MSG_EQ(parsed.ueAssociationInformationList[k].candidateCellId,
                                  params.ueAssociationInformationList[k].candidateCellId,
                                  "Candidate Cell ID of UE association " << k);
            NS_TEST_EXPECT_MSG_EQ(
                parsed.ueAssociationInformationList[k].lastTargetNgRanNodeUeXnapId,
                params.ueAssociationInformationList[k].lastTargetNgRanNodeUeXnapId,
                "Last Target NG-RAN node UE XnAP ID of UE association " << k);
        }
        NS_TEST_ASSERT_MSG_EQ(parsed.cellSwitchTaInformationList.size(),
                              2,
                              "size of the Cell Switch TA Information List");
        for (std::size_t k = 0; k < 2; k++)
        {
            NS_TEST_EXPECT_MSG_EQ(parsed.cellSwitchTaInformationList[k].candidateCellId,
                                  params.cellSwitchTaInformationList[k].candidateCellId,
                                  "Candidate Cell ID of TA item " << k);
            NS_TEST_EXPECT_MSG_EQ(parsed.cellSwitchTaInformationList[k].taValue,
                                  params.cellSwitchTaInformationList[k].taValue,
                                  "TA Value of TA item " << k);
            NS_TEST_EXPECT_MSG_EQ((parsed.cellSwitchTaInformationList[k].tagIdPointer ==
                                   params.cellSwitchTaInformationList[k].tagIdPointer),
                                  true,
                                  "Tag ID Pointer of TA item " << k);
        }
        NS_TEST_EXPECT_MSG_EQ((parsed == params), true, "all the parameters round-trip");

        // LTM Cell Switch Information without the optional UL TCI State ID
        params.cellSwitchInformation->ulTciStateId.reset();
        parsed =
            RoundTrip<NrEpcXnCellSwitchNotificationHeader>(params,
                                                           NrEpcXnLtm::CELL_SWITCH_NOTIFICATION,
                                                           NrEpcXnHeader::InitiatingMessage,
                                                           70,
                                                           6);
        NS_TEST_ASSERT_MSG_EQ(parsed.cellSwitchInformation.has_value(),
                              true,
                              "LTM Cell Switch Information is present");
        NS_TEST_EXPECT_MSG_EQ(parsed.cellSwitchInformation->ulTciStateId.has_value(),
                              false,
                              "UL TCI State ID is absent");
        NS_TEST_EXPECT_MSG_EQ((parsed == params), true, "all the parameters round-trip");

        // Only the mandatory IEs: empty lists and absent optional IE
        NrEpcXnCellSwitchNotificationParams mandatory;
        mandatory.sourceNgRanNodeUeXnapId = 1;
        mandatory.targetNgRanNodeUeXnapId = 0xffffffff;
        mandatory.targetCellId = 0xffff;
        parsed =
            RoundTrip<NrEpcXnCellSwitchNotificationHeader>(mandatory,
                                                           NrEpcXnLtm::CELL_SWITCH_NOTIFICATION,
                                                           NrEpcXnHeader::InitiatingMessage,
                                                           26,
                                                           3);
        NS_TEST_EXPECT_MSG_EQ(parsed.sourceNgRanNodeUeXnapId, 1, "source UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.targetNgRanNodeUeXnapId, 0xffffffff, "target UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.targetCellId, 0xffff, "Target Cell Global ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.cellSwitchInformation.has_value(),
                              false,
                              "LTM Cell Switch Information is absent");
        NS_TEST_EXPECT_MSG_EQ(parsed.ueAssociationInformationList.empty(),
                              true,
                              "LTM UE Association Information List is absent");
        NS_TEST_EXPECT_MSG_EQ(parsed.cellSwitchTaInformationList.empty(),
                              true,
                              "Cell Switch TA Information List is absent");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP TA Information Transfer procedure: the TA INFORMATION TRANSFER message.
 *
 * Reference: 3GPP TS 38.423 V19.4.0 clause 8.6.2 (TA Information Transfer) and clause 9.1.5.4
 * (TA INFORMATION TRANSFER).
 */
class NrXnapTaInformationTransferTestCase : public NrXnapLtmMessageTestCase
{
  public:
    NrXnapTaInformationTransferTestCase()
        : NrXnapLtmMessageTestCase("XnAP TA Information Transfer: TA INFORMATION TRANSFER")
    {
    }

  private:
    void DoRun() override
    {
        // One item with the optional Tag ID Pointer and Serving gNB ID, one item without
        NrEpcXnTaInformationTransferParams params;
        params.taInformationList = {
            {.earlyRachResourcesRequesterId = 68719476735,
             .candidateCellId = 0x0a0b,
             .taValue = 4095,
             .preambleIndex = 63,
             .raRnti = 0xfedc,
             .tagIdPointer = 2,
             .servingGnbId = 0xc0ffee11},
            {.earlyRachResourcesRequesterId = 9,
             .candidateCellId = 4,
             .taValue = 0,
             .preambleIndex = 0,
             .raRnti = 1,
             .tagIdPointer = std::nullopt,
             .servingGnbId = std::nullopt},
        };

        // 1 (number of IEs) + 5 (IE header) + 2 (number of items) + 21 + 16 (items)
        auto parsed =
            RoundTrip<NrEpcXnTaInformationTransferHeader>(params,
                                                          NrEpcXnLtm::TA_INFORMATION_TRANSFER,
                                                          NrEpcXnHeader::InitiatingMessage,
                                                          45,
                                                          1);
        NS_TEST_ASSERT_MSG_EQ(parsed.taInformationList.size(),
                              2,
                              "size of the TA Information List");
        for (std::size_t k = 0; k < 2; k++)
        {
            const auto& a = parsed.taInformationList[k];
            const auto& b = params.taInformationList[k];
            NS_TEST_EXPECT_MSG_EQ(a.earlyRachResourcesRequesterId,
                                  b.earlyRachResourcesRequesterId,
                                  "Early RACH Resources Requester ID of item " << k);
            NS_TEST_EXPECT_MSG_EQ(a.candidateCellId,
                                  b.candidateCellId,
                                  "Candidate Cell ID of item " << k);
            NS_TEST_EXPECT_MSG_EQ(a.taValue, b.taValue, "TA Value of item " << k);
            NS_TEST_EXPECT_MSG_EQ(+a.preambleIndex,
                                  +b.preambleIndex,
                                  "Preamble Index of item " << k);
            NS_TEST_EXPECT_MSG_EQ(a.raRnti, b.raRnti, "RA-RNTI of item " << k);
            NS_TEST_EXPECT_MSG_EQ((a.tagIdPointer == b.tagIdPointer),
                                  true,
                                  "Tag ID Pointer of item " << k);
            NS_TEST_EXPECT_MSG_EQ((a.servingGnbId == b.servingGnbId),
                                  true,
                                  "Serving gNB ID of item " << k);
        }
        NS_TEST_EXPECT_MSG_EQ(parsed.taInformationList[0].servingGnbId.has_value(),
                              true,
                              "Serving gNB ID of the first item is present");
        NS_TEST_EXPECT_MSG_EQ(parsed.taInformationList[1].servingGnbId.has_value(),
                              false,
                              "Serving gNB ID of the second item is absent");
        NS_TEST_EXPECT_MSG_EQ((parsed == params), true, "all the parameters round-trip");

        // The TA Information List IE is mandatory, so it is encoded even when it has no item
        parsed = RoundTrip<NrEpcXnTaInformationTransferHeader>(NrEpcXnTaInformationTransferParams{},
                                                               NrEpcXnLtm::TA_INFORMATION_TRANSFER,
                                                               NrEpcXnHeader::InitiatingMessage,
                                                               8,
                                                               1);
        NS_TEST_EXPECT_MSG_EQ(parsed.taInformationList.empty(), true, "empty TA Information List");
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP LTM Configuration Update procedure: the LTM CONFIGURATION UPDATE, LTM
 * CONFIGURATION UPDATE ACKNOWLEDGE and LTM CONFIGURATION UPDATE FAILURE messages.
 *
 * Reference: 3GPP TS 38.423 V19.4.0 clause 8.6.1 (LTM Configuration Update; successful
 * operation in clause 8.6.1.2, unsuccessful operation in clause 8.6.1.3) and clauses 9.1.5.1,
 * 9.1.5.2 and 9.1.5.3 (message contents). The IEs of the candidate cell items are those of
 * clauses 9.2.3.217 (Early Sync Information Request), 9.2.3.218 (Early Sync Information),
 * 9.2.3.250 (Early Sync Resources to Release), 9.2.3.50 (AS Security Information), 9.2.1.16
 * (Data Forwarding Info from target NG-RAN node) and 9.2.3.230 (LTM UE Security Information).
 */
class NrXnapLtmConfigurationUpdateTestCase : public NrXnapLtmMessageTestCase
{
  public:
    NrXnapLtmConfigurationUpdateTestCase()
        : NrXnapLtmMessageTestCase(
              "XnAP LTM Configuration Update: UPDATE, UPDATE ACKNOWLEDGE and UPDATE FAILURE")
    {
    }

  private:
    /// LTM CONFIGURATION UPDATE (clause 9.1.5.1)
    void TestUpdate()
    {
        NrEpcXnLtmCandidateCellUpdateItem full;
        full.candidateCellId = 0x0102;
        full.earlySyncInformation = NrEpcXnLtmEarlySyncInformation{
            .earlyRachResourcesList = {
                {.gnbId = 0x00abcdef, .requesterId = 68719476735, .preambleIndexList = {0, 63}},
                {.gnbId = 2, .requesterId = 3, .preambleIndexList = {}},
            }};
        NrEpcXnLtmAsSecurityInformation security;
        for (std::size_t k = 0; k < security.keyNgRanStar.size(); k++)
        {
            security.keyNgRanStar[k] = 0xff - 3 * k;
        }
        security.ncc = 7;
        full.asSecurityInformation = security;
        full.ltmNoSecurityChangeId = 9;
        full.dataForwardingInfoForLtmList = {
            {.pduSessionId = 255,
             .qosFlowsAccepted = {1, 63},
             .dlForwardingTunnel = NrEpcXnLtmForwardingTunnel{.transportLayerAddress = 0x0a000001,
                                                              .gtpTeid = 0xdeadbeef}},
            {.pduSessionId = 0, .qosFlowsAccepted = {}, .dlForwardingTunnel = std::nullopt},
        };
        full.lastTargetNgRanNodeUeXnapId = 0x80000001;
        full.earlySyncResourcesToAdd =
            std::vector<NrEpcXnLtmEarlyRachResourcesId>{{.gnbId = 11, .requesterId = 12}};
        full.earlySyncResourcesToRelease = {
            {.gnbId = 0xffffffff, .requesterId = 1},
            {.gnbId = 21, .requesterId = 0x0000000fedcba987},
        };

        NrEpcXnLtmCandidateCellUpdateItem bare;
        bare.candidateCellId = 0x0304;

        NrEpcXnLtmConfigurationUpdateParams params;
        params.ngRanNode1UeXnapId = 0x11223344;
        params.ngRanNode2UeXnapId = 0x55667788;
        params.updatesToCandidateCellList = {full, bare};
        params.ueSecurityInformation = NrEpcXnLtmUeSecurityInformation{
            .nrEncryptionAlgorithms = 0xe000,
            .nrIntegrityProtectionAlgorithms = 0x6000,
            .userPlaneSecurityInformationList = {
                {.pduSessionId = 5,
                 .securityIndication =
                     NrEpcXnLtmSecurityIndication{.integrityProtectionIndication =
                                                      NrEpcXnLtmSecurityIndication::PREFERRED,
                                                  .confidentialityProtectionIndication =
                                                      NrEpcXnLtmSecurityIndication::NOT_NEEDED}},
                {.pduSessionId = 6, .securityIndication = std::nullopt},
            }};

        // 1 (number of IEs) + 9 + 9 (UE XnAP IDs) + 147 (candidate cells: 5 + 2 + 133 + 7)
        // + 17 (LTM UE Security Information: 5 + 6 + 4 + 2)
        auto parsed =
            RoundTrip<NrEpcXnLtmConfigurationUpdateHeader>(params,
                                                           NrEpcXnLtm::LTM_CONFIGURATION_UPDATE,
                                                           NrEpcXnHeader::InitiatingMessage,
                                                           183,
                                                           4);
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode1UeXnapId, 0x11223344, "NG-RAN node 1 UE XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(parsed.ngRanNode2UeXnapId.has_value(),
                              true,
                              "NG-RAN node 2 UE XnAP ID is present");
        NS_TEST_EXPECT_MSG_EQ(*parsed.ngRanNode2UeXnapId, 0x55667788, "NG-RAN node 2 UE XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(parsed.updatesToCandidateCellList.size(),
                              2,
                              "size of the LTM Updates to Candidate Cell Information List");

        const auto& cell = parsed.updatesToCandidateCellList[0];
        NS_TEST_EXPECT_MSG_EQ(cell.candidateCellId, 0x0102, "Candidate Cell ID");
        NS_TEST_ASSERT_MSG_EQ(cell.earlySyncInformation.has_value(),
                              true,
                              "Early Sync Information is present");
        CheckEarlySyncInformation(*cell.earlySyncInformation, *full.earlySyncInformation);
        NS_TEST_ASSERT_MSG_EQ(cell.asSecurityInformation.has_value(),
                              true,
                              "AS Security Information is present");
        NS_TEST_EXPECT_MSG_EQ((cell.asSecurityInformation->keyNgRanStar == security.keyNgRanStar),
                              true,
                              "Key NG-RAN Star");
        NS_TEST_EXPECT_MSG_EQ(+cell.asSecurityInformation->ncc, 7, "Next Hop Chaining Count");
        NS_TEST_ASSERT_MSG_EQ(cell.ltmNoSecurityChangeId.has_value(),
                              true,
                              "LTM No Security Change ID is present");
        NS_TEST_EXPECT_MSG_EQ(+*cell.ltmNoSecurityChangeId, 9, "LTM No Security Change ID");
        NS_TEST_ASSERT_MSG_EQ(cell.dataForwardingInfoForLtmList.size(),
                              2,
                              "size of the Data Forwarding Info for LTM List");
        const auto& forwarding = cell.dataForwardingInfoForLtmList[0];
        NS_TEST_EXPECT_MSG_EQ(+forwarding.pduSessionId, 255, "PDU Session ID");
        NS_TEST_EXPECT_MSG_EQ((forwarding.qosFlowsAccepted == std::vector<uint8_t>{1, 63}),
                              true,
                              "QoS flows accepted for data forwarding");
        NS_TEST_ASSERT_MSG_EQ(forwarding.dlForwardingTunnel.has_value(),
                              true,
                              "DL data forwarding tunnel is present");
        NS_TEST_EXPECT_MSG_EQ(forwarding.dlForwardingTunnel->transportLayerAddress,
                              0x0a000001,
                              "transport layer address");
        NS_TEST_EXPECT_MSG_EQ(forwarding.dlForwardingTunnel->gtpTeid, 0xdeadbeef, "GTP TEID");
        NS_TEST_EXPECT_MSG_EQ(+cell.dataForwardingInfoForLtmList[1].pduSessionId,
                              0,
                              "PDU Session ID");
        NS_TEST_EXPECT_MSG_EQ(cell.dataForwardingInfoForLtmList[1].qosFlowsAccepted.empty(),
                              true,
                              "no QoS flow");
        NS_TEST_EXPECT_MSG_EQ(cell.dataForwardingInfoForLtmList[1].dlForwardingTunnel.has_value(),
                              false,
                              "DL data forwarding tunnel is absent");
        NS_TEST_ASSERT_MSG_EQ(cell.lastTargetNgRanNodeUeXnapId.has_value(),
                              true,
                              "Last Target NG-RAN node UE XnAP ID is present");
        NS_TEST_EXPECT_MSG_EQ(*cell.lastTargetNgRanNodeUeXnapId,
                              0x80000001,
                              "Last Target NG-RAN node UE XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(cell.earlySyncResourcesToAdd.has_value(),
                              true,
                              "Early Sync Resources to Add is present");
        NS_TEST_EXPECT_MSG_EQ((*cell.earlySyncResourcesToAdd == *full.earlySyncResourcesToAdd),
                              true,
                              "Early Sync Resources to Add");
        NS_TEST_EXPECT_MSG_EQ(
            (cell.earlySyncResourcesToRelease == full.earlySyncResourcesToRelease),
            true,
            "Early Sync Resources to Release");

        const auto& other = parsed.updatesToCandidateCellList[1];
        NS_TEST_EXPECT_MSG_EQ(other.candidateCellId, 0x0304, "Candidate Cell ID");
        NS_TEST_EXPECT_MSG_EQ(other.earlySyncInformation.has_value(),
                              false,
                              "Early Sync Information is absent");
        NS_TEST_EXPECT_MSG_EQ(other.asSecurityInformation.has_value(),
                              false,
                              "AS Security Information is absent");
        NS_TEST_EXPECT_MSG_EQ(other.ltmNoSecurityChangeId.has_value(),
                              false,
                              "LTM No Security Change ID is absent");
        NS_TEST_EXPECT_MSG_EQ(other.dataForwardingInfoForLtmList.empty(),
                              true,
                              "Data Forwarding Info for LTM List is absent");
        NS_TEST_EXPECT_MSG_EQ(other.lastTargetNgRanNodeUeXnapId.has_value(),
                              false,
                              "Last Target NG-RAN node UE XnAP ID is absent");
        NS_TEST_EXPECT_MSG_EQ(other.earlySyncResourcesToAdd.has_value(),
                              false,
                              "Early Sync Resources to Add is absent");
        NS_TEST_EXPECT_MSG_EQ(other.earlySyncResourcesToRelease.empty(),
                              true,
                              "Early Sync Resources to Release is absent");

        NS_TEST_ASSERT_MSG_EQ(parsed.ueSecurityInformation.has_value(),
                              true,
                              "LTM UE Security Information is present");
        NS_TEST_EXPECT_MSG_EQ(parsed.ueSecurityInformation->nrEncryptionAlgorithms,
                              0xe000,
                              "NR Encryption Algorithms");
        NS_TEST_EXPECT_MSG_EQ(parsed.ueSecurityInformation->nrIntegrityProtectionAlgorithms,
                              0x6000,
                              "NR Integrity Protection Algorithms");
        NS_TEST_EXPECT_MSG_EQ((parsed.ueSecurityInformation->userPlaneSecurityInformationList ==
                               params.ueSecurityInformation->userPlaneSecurityInformationList),
                              true,
                              "LTM User Plane Security Information List");
        NS_TEST_EXPECT_MSG_EQ((parsed == params), true, "all the parameters round-trip");

        // Early Sync Resources to Add with no Early RACH Resources Providers List is still a
        // request, distinct from an absent IE
        NrEpcXnLtmConfigurationUpdateParams request;
        request.ngRanNode1UeXnapId = 3;
        request.updatesToCandidateCellList = {bare};
        request.updatesToCandidateCellList[0].earlySyncResourcesToAdd.emplace();
        // 1 + 9 + 5 + 2 + 7 (bare item) + 2 (empty providers list)
        parsed =
            RoundTrip<NrEpcXnLtmConfigurationUpdateHeader>(request,
                                                           NrEpcXnLtm::LTM_CONFIGURATION_UPDATE,
                                                           NrEpcXnHeader::InitiatingMessage,
                                                           26,
                                                           2);
        NS_TEST_ASSERT_MSG_EQ(parsed.updatesToCandidateCellList.size(), 1, "one candidate cell");
        NS_TEST_ASSERT_MSG_EQ(
            parsed.updatesToCandidateCellList[0].earlySyncResourcesToAdd.has_value(),
            true,
            "Early Sync Resources to Add is present");
        NS_TEST_EXPECT_MSG_EQ(parsed.updatesToCandidateCellList[0].earlySyncResourcesToAdd->empty(),
                              true,
                              "no Early RACH Resources Providers List");
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode2UeXnapId.has_value(),
                              false,
                              "NG-RAN node 2 UE XnAP ID is absent");

        // Only the mandatory IE
        NrEpcXnLtmConfigurationUpdateParams mandatory;
        mandatory.ngRanNode1UeXnapId = 0xffffffff;
        parsed =
            RoundTrip<NrEpcXnLtmConfigurationUpdateHeader>(mandatory,
                                                           NrEpcXnLtm::LTM_CONFIGURATION_UPDATE,
                                                           NrEpcXnHeader::InitiatingMessage,
                                                           10,
                                                           1);
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode1UeXnapId, 0xffffffff, "NG-RAN node 1 UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode2UeXnapId.has_value(),
                              false,
                              "NG-RAN node 2 UE XnAP ID is absent");
        NS_TEST_EXPECT_MSG_EQ(parsed.updatesToCandidateCellList.empty(),
                              true,
                              "LTM Updates to Candidate Cell Information List is absent");
        NS_TEST_EXPECT_MSG_EQ(parsed.ueSecurityInformation.has_value(),
                              false,
                              "LTM UE Security Information is absent");
    }

    /// LTM CONFIGURATION UPDATE ACKNOWLEDGE (clause 9.1.5.2)
    void TestAcknowledge()
    {
        NrEpcXnLtmConfigurationUpdateAckParams params;
        params.ngRanNode1UeXnapId = 0x0000beef;
        params.ngRanNode2UeXnapId = 0xcafe0000;
        params.updatesFromCandidateCellList = {
            {.candidateCellId = 0x0102,
             .completeCandidateConfiguration = false,
             .earlySyncInformation =
                 NrEpcXnLtmEarlySyncInformation{
                     .earlyRachResourcesList = {{.gnbId = 0x12345678,
                                                 .requesterId = 0x0000000a0b0c0d0e,
                                                 .preambleIndexList = {10, 20, 30}}}}},
            {.candidateCellId = 0x0304,
             .completeCandidateConfiguration = true,
             .earlySyncInformation = std::nullopt},
        };

        // 1 (number of IEs) + 9 + 9 (UE XnAP IDs) + 32 (candidate cells: 5 + 2 + 22 + 3)
        auto parsed =
            RoundTrip<NrEpcXnLtmConfigurationUpdateAckHeader>(params,
                                                              NrEpcXnLtm::LTM_CONFIGURATION_UPDATE,
                                                              NrEpcXnHeader::SuccessfulOutcome,
                                                              51,
                                                              3);
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode1UeXnapId, 0x0000beef, "NG-RAN node 1 UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode2UeXnapId, 0xcafe0000, "NG-RAN node 2 UE XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(parsed.updatesFromCandidateCellList.size(),
                              2,
                              "size of the LTM Updates from Candidate Cell Information List");
        const auto& first = parsed.updatesFromCandidateCellList[0];
        NS_TEST_EXPECT_MSG_EQ(first.candidateCellId, 0x0102, "Candidate Cell ID");
        NS_TEST_EXPECT_MSG_EQ(first.completeCandidateConfiguration,
                              false,
                              "Complete Candidate Configuration Indicator is absent");
        NS_TEST_ASSERT_MSG_EQ(first.earlySyncInformation.has_value(),
                              true,
                              "Early Sync Information is present");
        CheckEarlySyncInformation(*first.earlySyncInformation,
                                  *params.updatesFromCandidateCellList[0].earlySyncInformation);
        const auto& second = parsed.updatesFromCandidateCellList[1];
        NS_TEST_EXPECT_MSG_EQ(second.candidateCellId, 0x0304, "Candidate Cell ID");
        NS_TEST_EXPECT_MSG_EQ(second.completeCandidateConfiguration,
                              true,
                              "Complete Candidate Configuration Indicator is present");
        NS_TEST_EXPECT_MSG_EQ(second.earlySyncInformation.has_value(),
                              false,
                              "Early Sync Information is absent");
        NS_TEST_EXPECT_MSG_EQ((parsed == params), true, "all the parameters round-trip");

        // Only the mandatory IEs
        params.updatesFromCandidateCellList.clear();
        parsed =
            RoundTrip<NrEpcXnLtmConfigurationUpdateAckHeader>(params,
                                                              NrEpcXnLtm::LTM_CONFIGURATION_UPDATE,
                                                              NrEpcXnHeader::SuccessfulOutcome,
                                                              19,
                                                              2);
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode1UeXnapId, 0x0000beef, "NG-RAN node 1 UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode2UeXnapId, 0xcafe0000, "NG-RAN node 2 UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.updatesFromCandidateCellList.empty(),
                              true,
                              "LTM Updates from Candidate Cell Information List is absent");
    }

    /// LTM CONFIGURATION UPDATE FAILURE (clause 9.1.5.3)
    void TestFailure()
    {
        NrEpcXnLtmConfigurationUpdateFailureParams params;
        params.ngRanNode1UeXnapId = 0x13572468;
        params.ngRanNode2UeXnapId = 0x24681357;
        params.cause = 0xbeef;

        // 1 (number of IEs) + 9 + 9 (UE XnAP IDs) + 7 (Cause)
        auto parsed = RoundTrip<NrEpcXnLtmConfigurationUpdateFailureHeader>(
            params,
            NrEpcXnLtm::LTM_CONFIGURATION_UPDATE,
            NrEpcXnHeader::UnsuccessfulOutcome,
            26,
            3);
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode1UeXnapId, 0x13572468, "NG-RAN node 1 UE XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(parsed.ngRanNode2UeXnapId.has_value(),
                              true,
                              "NG-RAN node 2 UE XnAP ID is present");
        NS_TEST_EXPECT_MSG_EQ(*parsed.ngRanNode2UeXnapId, 0x24681357, "NG-RAN node 2 UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.cause, 0xbeef, "Cause");

        // Without the optional NG-RAN node 2 UE XnAP ID
        params.ngRanNode2UeXnapId.reset();
        parsed = RoundTrip<NrEpcXnLtmConfigurationUpdateFailureHeader>(
            params,
            NrEpcXnLtm::LTM_CONFIGURATION_UPDATE,
            NrEpcXnHeader::UnsuccessfulOutcome,
            17,
            2);
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode1UeXnapId, 0x13572468, "NG-RAN node 1 UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.ngRanNode2UeXnapId.has_value(),
                              false,
                              "NG-RAN node 2 UE XnAP ID is absent");
        NS_TEST_EXPECT_MSG_EQ(parsed.cause, 0xbeef, "Cause");
    }

    void DoRun() override
    {
        TestUpdate();
        TestAcknowledge();
        TestFailure();
    }
};

/**
 * @ingroup tests
 *
 * @brief XnAP LTM Cancel procedure: the LTM CANCEL message, including its octets on the wire
 * and the decoding of a message that carries an IE unknown to the model.
 *
 * Reference: 3GPP TS 38.423 V19.4.0 clause 8.6.4 (LTM Cancel), clause 9.1.5.6 (LTM CANCEL) and
 * clause 9.2.3.247 (LTM Candidate Cells To Be Cancelled List).
 */
class NrXnapLtmCancelTestCase : public NrXnapLtmMessageTestCase
{
  public:
    NrXnapLtmCancelTestCase()
        : NrXnapLtmMessageTestCase("XnAP LTM Cancel: LTM CANCEL")
    {
    }

  private:
    void DoRun() override
    {
        NrEpcXnLtmCancelParams params;
        params.sourceNgRanNodeUeXnapId = 0x11223344;
        params.targetNgRanNodeUeXnapId = 0x55667788;
        params.cause = 42;
        params.candidateCellsToBeCancelledList = {11, 12, 13};

        // 1 (number of IEs) + 9 + 9 (UE XnAP IDs) + 7 (Cause) + 13 (three cells)
        auto parsed = RoundTrip<NrEpcXnLtmCancelHeader>(params,
                                                        NrEpcXnLtm::LTM_CANCEL,
                                                        NrEpcXnHeader::InitiatingMessage,
                                                        39,
                                                        4);
        NS_TEST_EXPECT_MSG_EQ(parsed.sourceNgRanNodeUeXnapId, 0x11223344, "source UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.targetNgRanNodeUeXnapId, 0x55667788, "target UE XnAP ID");
        NS_TEST_ASSERT_MSG_EQ(parsed.cause.has_value(), true, "Cause is present");
        NS_TEST_EXPECT_MSG_EQ(*parsed.cause, 42, "Cause");
        NS_TEST_EXPECT_MSG_EQ(
            (parsed.candidateCellsToBeCancelledList == std::vector<uint16_t>{11, 12, 13}),
            true,
            "LTM Candidate Cells To Be Cancelled List");

        // Each IE is its ProtocolIE-ID (73, 79, 7, 507), its criticality (reject 0x00, ignore
        // 0x40), the length of its value and its value
        const std::vector<uint8_t> wire = {
            0x04,                                                 // number of IEs
            0x00, 0x49, 0x00, 0x00, 0x04, 0x11, 0x22, 0x33, 0x44, // source UE XnAP ID
            0x00, 0x4f, 0x00, 0x00, 0x04, 0x55, 0x66, 0x77, 0x88, // target UE XnAP ID
            0x00, 0x07, 0x40, 0x00, 0x02, 0x00, 0x2a,             // Cause
            0x01, 0xfb, 0x40, 0x00, 0x08, 0x00, 0x03, 0x00, 0x0b, // cells to be cancelled
            0x00, 0x0c, 0x00, 0x0d,
        };
        NrEpcXnLtmCancelHeader h;
        h.SetParams(params);
        Ptr<Packet> p = Create<Packet>();
        p->AddHeader(h);
        NS_TEST_ASSERT_MSG_EQ(p->GetSize(), wire.size(), "size of the LTM CANCEL message");
        std::vector<uint8_t> octets(p->GetSize());
        p->CopyData(octets.data(), octets.size());
        NS_TEST_EXPECT_MSG_EQ((octets == wire), true, "octets of the LTM CANCEL message");

        // A message with an IE that the model does not know (ProtocolIE-ID 0x7fff, 3 octets)
        // between the mandatory IEs and the Cause: the decoder skips it
        std::vector<uint8_t> extended = wire;
        extended[0] = 5;
        const std::vector<uint8_t> unknown = {0x7f, 0xff, 0x40, 0x00, 0x03, 0xaa, 0xbb, 0xcc};
        extended.insert(extended.begin() + 19, unknown.begin(), unknown.end());
        p = Create<Packet>(extended.data(), extended.size());
        NrEpcXnLtmCancelHeader skipping;
        NS_TEST_EXPECT_MSG_EQ(p->RemoveHeader(skipping), extended.size(), "octets consumed");
        NS_TEST_EXPECT_MSG_EQ((skipping.GetParams() == params),
                              true,
                              "the known IEs are decoded and the unknown IE is skipped");

        // Only the mandatory IEs
        NrEpcXnLtmCancelParams mandatory;
        mandatory.sourceNgRanNodeUeXnapId = 0;
        mandatory.targetNgRanNodeUeXnapId = 0xffffffff;
        parsed = RoundTrip<NrEpcXnLtmCancelHeader>(mandatory,
                                                   NrEpcXnLtm::LTM_CANCEL,
                                                   NrEpcXnHeader::InitiatingMessage,
                                                   19,
                                                   2);
        NS_TEST_EXPECT_MSG_EQ(parsed.sourceNgRanNodeUeXnapId, 0, "source UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.targetNgRanNodeUeXnapId, 0xffffffff, "target UE XnAP ID");
        NS_TEST_EXPECT_MSG_EQ(parsed.cause.has_value(), false, "Cause is absent");
        NS_TEST_EXPECT_MSG_EQ(parsed.candidateCellsToBeCancelledList.empty(),
                              true,
                              "LTM Candidate Cells To Be Cancelled List is absent");
    }
};

/**
 * @ingroup tests
 *
 * @brief The `nr-xnap-ltm-conformance` test suite.
 *
 * Reference: 3GPP TS 38.423 V19.4.0 clause 8.6 (procedures for LTM) and clause 9.1.5 (message
 * contents).
 */
class NrXnapLtmConformanceTestSuite : public TestSuite
{
  public:
    NrXnapLtmConformanceTestSuite()
        : TestSuite("nr-xnap-ltm-conformance", Type::UNIT)
    {
        AddTestCase(new NrXnapLtmProcedureCodesTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapCellSwitchNotificationTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapTaInformationTransferTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapLtmConfigurationUpdateTestCase(), Duration::QUICK);
        AddTestCase(new NrXnapLtmCancelTestCase(), Duration::QUICK);
    }
};

static NrXnapLtmConformanceTestSuite g_nrXnapLtmConformanceTestSuite;

} // namespace ns3
