// Copyright (c) 2012 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only
//
// Author: Manuel Requena <manuel.requena@cttc.es>

#ifndef NR_EPC_XN_HEADER_H
#define NR_EPC_XN_HEADER_H

#include "nr-epc-xn-sap.h"

#include "ns3/header.h"
#include "ns3/nr-export.h"

#include <vector>

namespace ns3
{
/**
 * @ingroup nr
 *
 * Common header prepended to every Xn-C message exchanged by NrEpcXn. It plays the role of
 * the XnAP-PDU envelope of 3GPP TS 38.423 clause 9.3.4 (PDU Definitions): the type of message
 * (initiating message, successful outcome, unsuccessful outcome), the procedure code and the
 * criticality of the elementary procedure (TS 38.423 clauses 8.1 and 9.3.3).
 *
 * @note The encoding is an ad hoc fixed-layout format inherited from the LTE X2 model, not the
 * ASN.1 aligned PER transfer syntax mandated by TS 38.423 clause 9.4. Message sizes are therefore
 * only indicative. The procedure codes and the criticality of each elementary procedure are the
 * ones of TS 38.423 clauses 9.3.7 and 9.3.3 (see ProcedureCode_t and GetProcedureCriticality).
 *
 * Layout (7 octets): message type (1), procedure code (1), criticality (1), length of the
 * message body plus the 3 trailing octets (3, so bodies larger than 252 octets are represented),
 * number of IEs (1).
 *
 * @see NrEpcXn
 */
class NR_EXPORT NrEpcXnHeader : public Header
{
  public:
    NrEpcXnHeader();
    ~NrEpcXnHeader() override;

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
     * Get message type function
     * @returns the message type
     */
    uint8_t GetMessageType() const;
    /**
     * Set message type function
     * @param messageType the message type
     */
    void SetMessageType(uint8_t messageType);

    /**
     * Get procedure code function
     * @returns the procedure code
     */
    uint8_t GetProcedureCode() const;
    /**
     * Set procedure code function
     * @param procedureCode the procedure code
     */
    void SetProcedureCode(uint8_t procedureCode);

    /**
     * Get the criticality of the elementary procedure (TS 38.423 clause 9.3.3).
     * @returns the criticality (a Criticality_t value)
     */
    uint8_t GetCriticality() const;

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Set length of IEs function
     * @param lengthOfIes the length of IEs (at most 2^24 - 4 octets)
     */
    void SetLengthOfIes(uint32_t lengthOfIes);
    /**
     * Set number of IEs function
     * @param numberOfIes the number of IEs
     */
    void SetNumberOfIes(uint32_t numberOfIes);

    /**
     * Procedure code enumeration: the ProcedureCode constants of 3GPP TS 38.423 clause 9.3.7
     * (Constant definitions) of the elementary procedures the model implements.
     *
     * @note LoadIndication is not an XnAP procedure: it is the LTE X2AP Load Indication
     * procedure (3GPP TS 36.423 clause 8.3.1) kept from the LTE model. TS 38.423 assigns it no
     * code, so it uses a model-private value outside the range assigned by clause 9.3.7.
     */
    enum ProcedureCode_t
    {
        HandoverPreparation = 0,           ///< id-handoverPreparation
        SnStatusTransfer = 1,              ///< id-sNStatusTransfer
        HandoverCancel = 2,                ///< id-handoverCancel
        RetrieveUeContext = 3,             ///< id-retrieveUEContext
        UeContextRelease = 6,              ///< id-uEContextRelease
        SnAddition = 7,                    ///< id-sNGRANnodeAdditionPreparation
        XnSetup = 17,                      ///< id-xnSetup
        NgRanNodeConfigurationUpdate = 18, ///< id-nGRANnodeConfigurationUpdate
        Reset = 20,                        ///< id-reset
        ErrorIndication = 21,              ///< id-errorIndication
        HandoverSuccess = 29,              ///< id-handoverSuccess
        ConditionalHandoverCancel = 30,    ///< id-conditionalHandoverCancel
        EarlyStatusTransfer = 31,          ///< id-earlyStatusTransfer
        ResourceStatusReporting = 35,      ///< id-resourceStatusReporting
        LtmConfigurationUpdate = 55,       ///< id-lTMConfigurationUpdate (Rel-19)
        CellSwitchNotification = 57,       ///< id-cellSwitchNotification (Rel-19)
        TaInformationTransfer = 58,        ///< id-tAInformationTransfer (Rel-19)
        LtmCancel = 59,                    ///< id-lTMCancel (Rel-19)
        LoadIndication = 255               ///< model-private (X2AP Load Indication, no XnAP code)
    };

    /// Criticality enumeration (3GPP TS 38.423 clause 9.3.5, Criticality)
    enum Criticality_t
    {
        Reject = 0,
        Ignore = 1,
        Notify = 2
    };

    /**
     * Criticality that TS 38.423 clause 9.3.3 (Elementary Procedure Definitions) assigns to an
     * elementary procedure.
     *
     * @param procedureCode the procedure code (a ProcedureCode_t value)
     * @returns the criticality of the procedure (a Criticality_t value); Reject for a code the
     * model does not implement
     */
    static uint8_t GetProcedureCriticality(uint8_t procedureCode);

    /**
     * Whether the model implements the elementary procedure of a procedure code.
     *
     * @param procedureCode the procedure code
     * @returns true if the code is one of ProcedureCode_t
     */
    static bool IsProcedureCodeSupported(uint8_t procedureCode);

    /// Type of message enumeration (XnAP-PDU choice, 3GPP TS 38.423 clause 9.3.4)
    enum TypeOfMessage_t
    {
        InitiatingMessage = 0,
        SuccessfulOutcome = 1,
        UnsuccessfulOutcome = 2
    };

  private:
    uint8_t m_messageType;   ///< message type
    uint8_t m_procedureCode; ///< procedure code
    uint8_t m_criticality;   ///< criticality of the elementary procedure

    uint32_t m_lengthOfIes; ///< length of IEs
    uint32_t m_numberOfIes; ///< number of IEs
};

/**
 * NrEpcXnHandoverRequestHeader
 *
 * HANDOVER REQUEST message of the Handover Preparation elementary procedure (3GPP TS 38.423
 * clauses 8.2.1 and 9.1.1.1), sent by the source NG-RAN node to the target NG-RAN node.
 *
 * @note LTE X2AP residue (3GPP TS 36.423 clause 9.1.1.1): the UE context is keyed by an
 * "MME UE S1AP ID" (XnAP carries the AMF UE NGAP ID in the NG-C UE associated Signalling
 * reference IE) and the resources are listed as "E-RABs" (XnAP uses the PDU Session Resources
 * To Be Setup List of TS 38.423 clause 9.2.1.1, with QoS flows). The Rel-16 DAPS Request
 * Information (TS 38.423 clause 9.2.1.33) is encoded per bearer.
 *
 * The optional Rel-16 Conditional Handover Information Request IE (TS 38.423 clauses 8.2.1.2
 * and 9.1.1.1, id-CHOinformation-Req = 158) follows the bearer list when present: CHO Trigger,
 * Target NG-RAN node UE XnAP ID (meaningful with CHO-replace) and Estimated Arrival
 * Probability (0 if absent). Its presence is flagged by the most significant bit of the bearer
 * count, which stands for the optional-IE bitmap of the PER encoding. The Conditional Handover
 * Time Based Information and the Maximum Number of Conditional Reconfigurations to Prepare are
 * not encoded.
 */
class NR_EXPORT NrEpcXnHandoverRequestHeader : public Header
{
  public:
    NrEpcXnHandoverRequestHeader();
    ~NrEpcXnHandoverRequestHeader() override;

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
     * Get old gNB Xn AP ID function
     * @returns the old gNB UE Xn AP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * Set old gNB Xn AP ID function
     * @param xnapId the Xn AP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * Get cause function
     * @returns the cause
     */
    uint16_t GetCause() const;
    /**
     * Set cause function
     * @param cause
     */
    void SetCause(uint16_t cause);

    /**
     * Get target cell id function
     * @returns the target cell ID
     */
    uint16_t GetTargetCellId() const;
    /**
     * Set target cell id function
     * @param targetCellId the target cell ID
     */
    void SetTargetCellId(uint16_t targetCellId);

    /**
     * Get MME UE S1 AP ID function
     * @returns the MME UE S1 AP ID
     */
    uint32_t GetMmeUeS1apId() const;
    /**
     * Set MME UE S1 AP ID function
     * @param mmeUeS1apId the MME UE S1 AP ID
     */
    void SetMmeUeS1apId(uint32_t mmeUeS1apId);

    /**
     * Get bearers function
     * @returns <NrEpcXnSap::ErabToBeSetupItem>
     */
    std::vector<NrEpcXnSap::ErabToBeSetupItem> GetBearers() const;
    /**
     * Set bearers function
     * @param bearers std::vector <NrEpcXnSap::ErabToBeSetupItem>
     */
    void SetBearers(std::vector<NrEpcXnSap::ErabToBeSetupItem> bearers);

    /**
     * Get UE Aggregate Max Bit Rate Downlink function
     * @returns the UE aggregate max bit rate downlink
     */
    uint64_t GetUeAggregateMaxBitRateDownlink() const;
    /**
     * Set UE Aggregate Max Bit Rate Downlink function
     * @param bitRate the bit rate
     */
    void SetUeAggregateMaxBitRateDownlink(uint64_t bitRate);

    /**
     * Get UE Aggregate Max Bit Rate Uplik function
     * @returns the UE aggregate max bit rate uplink
     */
    uint64_t GetUeAggregateMaxBitRateUplink() const;
    /**
     * Set UE Aggregate Max Bit Rate Uplik function
     * @param bitRate the bit rate
     */
    void SetUeAggregateMaxBitRateUplink(uint64_t bitRate);

    /**
     * Include the Conditional Handover Information Request IE (TS 38.423 clause 9.1.1.1).
     *
     * @param trigger the CHO Trigger
     * @param targetGnbUeXnapId the Target NG-RAN node UE XnAP ID of the prepared conditional
     * handover to replace (CHO-replace), 0 otherwise
     * @param estimatedArrivalProbability the Estimated Arrival Probability (1..100), 0 if absent
     */
    void SetChoInformationRequest(NrEpcXnSap::ChoTrigger trigger,
                                  uint16_t targetGnbUeXnapId,
                                  uint8_t estimatedArrivalProbability);
    /**
     * @returns true if the Conditional Handover Information Request IE is present
     */
    bool HasChoInformationRequest() const;
    /**
     * @returns the CHO Trigger
     */
    NrEpcXnSap::ChoTrigger GetChoTrigger() const;
    /**
     * @returns the Target NG-RAN node UE XnAP ID of the Conditional Handover Information
     * Request IE
     */
    uint16_t GetChoTargetGnbUeXnapId() const;
    /**
     * @returns the Estimated Arrival Probability, 0 if absent
     */
    uint8_t GetChoEstimatedArrivalProbability() const;

    /**
     * Get length of IEs
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

    /// Serialized size of the Conditional Handover Information Request IE in octets: IE id,
    /// criticality and length (4), CHO trigger (1), target UE XnAP ID (2) and estimated arrival
    /// probability (1)
    static constexpr uint32_t CHO_INFORMATION_REQUEST_LENGTH = 4 + 1 + 2 + 1;

    /**
     * Include the LTM Handover Information Request IE (TS 38.423 V19 clause 9.1.1.1,
     * id-LTMHandoverInformationRequest): the LTM Indicator, the Target NG-RAN node UE XnAP ID
     * of an already established UE association and the LTM Configuration ID Mapping List
     * @param requestedRnti the Target NG-RAN node UE XnAP ID (the C-RNTI to allocate again), 0
     * if none
     * @param mapping the LTM configuration identity of each candidate cell, at most
     * LTM_MAX_MAPPINGS of them
     */
    void SetLtmInformation(uint16_t requestedRnti,
                           const std::vector<std::pair<uint8_t, uint16_t>>& mapping = {});
    /**
     * @returns the LTM Configuration ID Mapping List: (LTM configuration identity, cell)
     */
    std::vector<std::pair<uint8_t, uint16_t>> GetLtmConfigIdMapping() const;
    /// ProtocolIE-ID of the LTM Handover Information Request IE (TS 38.423 V19 clause 9.3.7)
    static constexpr uint16_t ID_LTM_HANDOVER_INFORMATION_REQUEST = 493;
    /// maxnoofLTMCells (TS 38.423 V19 clause 9.3.7)
    static constexpr uint32_t LTM_MAX_MAPPINGS = 8;
    /**
     * @returns true if the LTM information is present
     */
    bool HasLtmInformation() const;
    /**
     * @returns the C-RNTI to allocate again, 0 if none
     */
    uint16_t GetLtmRequestedRnti() const;

    /// Serialized size of the LTM information in octets: IE id, criticality and length (4),
    /// C-RNTI (2), number of mappings (1) and, for each of the LTM_MAX_MAPPINGS mappings, the
    /// configuration ID (1) and the cell (2)
    static constexpr uint32_t LTM_INFORMATION_REQUEST_LENGTH =
        4 + 2 + 1 + (1 + 2) * LTM_MAX_MAPPINGS;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_oldGnbUeXnapId;                ///< old gNB UE X1 AP ID
    uint16_t m_cause;                         ///< cause
    uint16_t m_targetCellId;                  ///< target cell ID
    uint32_t m_mmeUeS1apId;                   ///< MME UE S1 AP ID
    uint64_t m_ueAggregateMaxBitRateDownlink; ///< aggregate max bit rate downlink
    uint64_t m_ueAggregateMaxBitRateUplink;   ///< aggregate max bit rate uplink
    std::vector<NrEpcXnSap::ErabToBeSetupItem> m_erabsToBeSetupList; ///< ERAB to be setup list
    bool m_haveChoInformationRequest{false}; ///< Conditional Handover Information Request present
    NrEpcXnSap::ChoTrigger m_choTrigger{NrEpcXnSap::ChoInitiation}; ///< CHO Trigger
    uint16_t m_choTargetGnbUeXnapId{0};          ///< Target NG-RAN node UE XnAP ID (CHO-replace)
    uint8_t m_choEstimatedArrivalProbability{0}; ///< Estimated Arrival Probability, 0 if absent
    bool m_haveLtmInformation{false};            ///< LTM information present
    std::vector<std::pair<uint8_t, uint16_t>> m_ltmConfigIdMapping; ///< LTM config ID mapping
    uint16_t m_ltmRequestedRnti{0}; ///< C-RNTI to allocate again, 0 if none
};

/**
 * NrEpcXnHandoverRequestAckHeader
 *
 * HANDOVER REQUEST ACKNOWLEDGE message of the Handover Preparation elementary procedure
 * (3GPP TS 38.423 clauses 8.2.1 and 9.1.1.2), sent by the target NG-RAN node to the source
 * NG-RAN node. The admitted / not admitted "E-RAB" lists stand for the PDU Session Resources
 * Admitted List and PDU Session Resources Not Admitted List (TS 38.423 clauses 9.2.1.2 and
 * 9.2.1.3). Each admitted item also carries the DAPS Response Information of its bearer (TS
 * 38.423 clause 9.2.1.34).
 *
 * The optional Rel-16 Conditional Handover Information Acknowledge IE (TS 38.423 clauses
 * 8.2.1.2 and 9.1.1.2, id-CHOinformation-Ack = 159) follows the not admitted list when present:
 * Requested Target Cell ID and Maximum Number of CHO Preparations (0 if absent). Its presence
 * is flagged by the most significant bit of the admitted bearer count, which stands for the
 * optional-IE bitmap of the PER encoding.
 */
class NR_EXPORT NrEpcXnHandoverRequestAckHeader : public Header
{
  public:
    NrEpcXnHandoverRequestAckHeader();
    ~NrEpcXnHandoverRequestAckHeader() override;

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
     * Get old gNB UE Xn AP ID function
     * @returns the old gNB UE Xn AP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * Set old gNB UE Xn AP ID function
     * @param xnapId the old gNB UE Xn AP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * Get new gNB UE Xn AP ID function
     * @returns the new gNB UE Xn AP ID
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * Set new gNB UE Xn AP ID function
     * @param xnapId the new gNB UE Xn AP ID
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);

    /**
     * Get admittied bearers function
     * @returns <NrEpcXnSap::ErabAdmittedItem>
     */
    std::vector<NrEpcXnSap::ErabAdmittedItem> GetAdmittedBearers() const;
    /**
     * Set admitted bearers function
     * @param bearers the admitted bearers
     */
    void SetAdmittedBearers(std::vector<NrEpcXnSap::ErabAdmittedItem> bearers);

    /**
     * Get not admitted bearers function
     * @returns the not admitted bearers
     */
    std::vector<NrEpcXnSap::ErabNotAdmittedItem> GetNotAdmittedBearers() const;
    /**
     * Set not admitted bearers function
     * @param bearers the not admitted bearers
     */
    void SetNotAdmittedBearers(std::vector<NrEpcXnSap::ErabNotAdmittedItem> bearers);

    /**
     * Include the Conditional Handover Information Acknowledge IE (TS 38.423 clause 9.1.1.2).
     *
     * @param requestedTargetCellId the Requested Target Cell ID
     * @param maxChoPreparations the Maximum Number of CHO Preparations (1..8), 0 if absent
     */
    void SetChoInformationAck(uint16_t requestedTargetCellId, uint8_t maxChoPreparations);
    /**
     * @returns true if the Conditional Handover Information Acknowledge IE is present
     */
    bool HasChoInformationAck() const;
    /**
     * @returns the Requested Target Cell ID of the Conditional Handover Information
     * Acknowledge IE
     */
    uint16_t GetChoRequestedTargetCellId() const;
    /**
     * @returns the Maximum Number of CHO Preparations, 0 if absent
     */
    uint8_t GetChoMaxPreparations() const;

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

    /// Serialized size of the Conditional Handover Information Acknowledge IE in octets: IE id,
    /// criticality and length (4), requested target cell (2) and maximum number of preparations
    /// (1)
    static constexpr uint32_t CHO_INFORMATION_ACK_LENGTH = 4 + 2 + 1;

    /**
     * Include the LTM Handover Information Request Acknowledge IE (TS 38.423 V19 clause
     * 9.1.1.2, id-LTMHandoverInformationRequestAcknowledge), with the LTM CFRA Resource
     * Information and the LTM No Security Change ID, and the Early Sync Information Response IE
     * (id-EarlySyncInformation-Response)
     * @param cfraPreambleId the contention-free preamble for a RACH-based cell switch
     * @param earlySyncPreambleId the preamble for the early UL synchronization, 0 if none
     * @param noSecurityChangeId the LTM No Security Change ID (1..9), 0 if not assigned
     */
    void SetLtmInformation(uint8_t cfraPreambleId,
                           uint8_t earlySyncPreambleId,
                           uint8_t noSecurityChangeId = 0);
    /**
     * @returns the LTM No Security Change ID, 0 if not assigned
     */
    uint8_t GetLtmNoSecurityChangeId() const;
    /// ProtocolIE-ID of the LTM Handover Information Request Acknowledge IE
    static constexpr uint16_t ID_LTM_HANDOVER_INFORMATION_REQUEST_ACKNOWLEDGE = 495;
    /// ProtocolIE-ID of the Early Sync Information Response IE
    static constexpr uint16_t ID_EARLY_SYNC_INFORMATION_RESPONSE = 496;
    /**
     * @returns true if the LTM information is present
     */
    bool HasLtmInformation() const;
    /**
     * @returns the contention-free preamble for a RACH-based cell switch
     */
    uint8_t GetLtmCfraPreambleId() const;
    /**
     * @returns the preamble for the early UL synchronization, 0 if none
     */
    uint8_t GetLtmEarlySyncPreambleId() const;

    /// Serialized size of the LTM information in octets, two IEs with their id, criticality and
    /// length (4 each): the CFRA preamble and the No Security Change ID (2), and the early
    /// synchronization preamble (1)
    static constexpr uint32_t LTM_INFORMATION_ACK_LENGTH = (4 + 2) + (4 + 1);

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_oldGnbUeXnapId;                                     ///< old gNB UE Xn AP ID
    uint16_t m_newGnbUeXnapId;                                     ///< new gNB UE Xn AP ID
    std::vector<NrEpcXnSap::ErabAdmittedItem> m_erabsAdmittedList; ///< ERABs admitted list
    std::vector<NrEpcXnSap::ErabNotAdmittedItem>
        m_erabsNotAdmittedList;          ///< ERABs not admitted list
    bool m_haveChoInformationAck{false}; ///< Conditional Handover Information Acknowledge present
    uint16_t m_choRequestedTargetCellId{0}; ///< Requested Target Cell ID
    uint8_t m_choMaxPreparations{0};        ///< Maximum Number of CHO Preparations, 0 if absent
    bool m_haveLtmInformation{false};       ///< LTM information present
    uint8_t m_ltmNoSecurityChangeId{0};     ///< LTM No Security Change ID
    uint8_t m_ltmCfraPreambleId{0};         ///< contention-free preamble of the candidate
    uint8_t m_ltmEarlySyncPreambleId{0};    ///< early UL synchronization preamble, 0 if none
};

/**
 * NrEpcXnHandoverPreparationFailureHeader
 *
 * HANDOVER PREPARATION FAILURE message, the unsuccessful outcome of the Handover Preparation
 * elementary procedure (3GPP TS 38.423 clauses 8.2.1.3 and 9.1.1.3). The cause and the
 * criticality diagnostics are opaque integers, not the Cause and Criticality Diagnostics IEs
 * of TS 38.423 clauses 9.2.3.2 and 9.2.3.3.
 */
class NR_EXPORT NrEpcXnHandoverPreparationFailureHeader : public Header
{
  public:
    NrEpcXnHandoverPreparationFailureHeader();
    ~NrEpcXnHandoverPreparationFailureHeader() override;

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
     * Get old gNB UE Xn AP ID function
     * @returns the old gNB UE Xn AP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * Set old gNB UE Xn AP ID function
     * @param xnapId the old gNB UE Xn AP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * Get cause function
     * @returns the cause
     */
    uint16_t GetCause() const;
    /**
     * Set cause function
     * @param cause
     */
    void SetCause(uint16_t cause);

    /**
     * Get criticality diagnostics function
     * @returns the criticality diagnostics
     */
    uint16_t GetCriticalityDiagnostics() const;
    /**
     * Set criticality diagnostics function
     * @param criticalityDiagnostics the criticality diagnostics
     */
    void SetCriticalityDiagnostics(uint16_t criticalityDiagnostics);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_oldGnbUeXnapId;         ///< old gNB UE Xn AP ID
    uint16_t m_cause;                  ///< cause
    uint16_t m_criticalityDiagnostics; ///< criticality diagnostics
};

/**
 * NrEpcXnSnStatusTransferHeader
 *
 * SN STATUS TRANSFER message of the SN Status Transfer elementary procedure (3GPP TS 38.423
 * clauses 8.2.2 and 9.1.1.4). The per-bearer items stand for the DRBs Subject To Status
 * Transfer List of TS 38.423 clause 9.2.1.14: the UL and DL COUNT values, for a 12-bit or an
 * 18-bit PDCP SN (clauses 9.2.3.36 and 9.2.3.37), and the optional receive status of UL PDCP
 * SDUs.
 */
class NR_EXPORT NrEpcXnSnStatusTransferHeader : public Header
{
  public:
    NrEpcXnSnStatusTransferHeader();
    ~NrEpcXnSnStatusTransferHeader() override;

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
     * Get old gNB UE Xn AP ID function
     * @returns the old gNB UE Xn AP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * Set old gNB UE Xn AP ID function
     * @param xnapId the old gNB UE Xn AP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * Get new gNB UE Xn AP ID function
     * @returns the new gNB UE XnAP ID
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * Set new gNB UE Xn AP ID function
     * @param xnapId the new gNB UE XnAP ID
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);

    /**
     * Get ERABs subject to status transfer list function
     * @returns std::vector <NrEpcXnSap::ErabsSubjectToStatusTransferItem>
     */
    std::vector<NrEpcXnSap::ErabsSubjectToStatusTransferItem> GetErabsSubjectToStatusTransferList()
        const;
    /**
     * Set ERABs subject to status transfer list function
     * @param erabs std::vector <NrEpcXnSap::ErabsSubjectToStatusTransferItem>
     */
    void SetErabsSubjectToStatusTransferList(
        std::vector<NrEpcXnSap::ErabsSubjectToStatusTransferItem> erabs);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_oldGnbUeXnapId; ///< old gNB UE Xn AP ID
    uint16_t m_newGnbUeXnapId; ///< new gNB UE Xn AP ID
    std::vector<NrEpcXnSap::ErabsSubjectToStatusTransferItem>
        m_erabsSubjectToStatusTransferList; ///< ERABs subject to status transfer list
};

/**
 * NrEpcXnUeContextReleaseHeader
 *
 * UE CONTEXT RELEASE message of the UE Context Release elementary procedure (3GPP TS 38.423
 * clauses 8.2.7 and 9.1.1.5), sent by the target NG-RAN node to the source NG-RAN node.
 */
class NR_EXPORT NrEpcXnUeContextReleaseHeader : public Header
{
  public:
    NrEpcXnUeContextReleaseHeader();
    ~NrEpcXnUeContextReleaseHeader() override;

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
     * Get old gNB UE Xn AP ID function
     * @returns the old gNB UE Xn AP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * Set old gNB UE Xn AP ID function
     * @param xnapId the old gNB UE Xn AP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * Get new gNB UE Xn AP ID function
     * @returns the new gNB UE Xn AP ID
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * Set new gNB UE Xn AP ID function
     * @param xnapId the new gNB UE Xn AP ID
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Set length of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_oldGnbUeXnapId; ///< old gNB UE Xn AP ID
    uint16_t m_newGnbUeXnapId; ///< new gNB UE Xn AP ID
};

/**
 * NrEpcXnSnAdditionRequestHeader (NR-DC S-Node Addition Request, TS 38.423 9.1.2.1)
 *
 * Initiating message of the S-NG-RAN node Addition Preparation elementary procedure (3GPP
 * TS 38.423 clause 8.3.1; stage 2 in 3GPP TS 37.340 clause 10.2.2). The model carries the UE
 * IMSI and a bearer id list in place of the XnAP IEs (UE security capabilities, S-NG-RAN node
 * security key, PDU Session Resources To Be Added List, M-NG-RAN node to S-NG-RAN node
 * Container).
 */
class NR_EXPORT NrEpcXnSnAdditionRequestHeader : public Header
{
  public:
    NrEpcXnSnAdditionRequestHeader();
    ~NrEpcXnSnAdditionRequestHeader() override;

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
     * @returns the MN gNB UE Xn AP ID
     */
    uint16_t GetMnGnbUeXnapId() const;
    /**
     * @param xnapId the MN gNB UE Xn AP ID
     */
    void SetMnGnbUeXnapId(uint16_t xnapId);
    /**
     * @returns the SN cell ID
     */
    uint16_t GetSnCellId() const;
    /**
     * @param cellId the SN cell ID
     */
    void SetSnCellId(uint16_t cellId);
    /**
     * @returns the UE IMSI
     */
    uint64_t GetImsi() const;
    /**
     * @param imsi the UE IMSI
     */
    void SetImsi(uint64_t imsi);
    /**
     * @returns the SCG bearers to be set up
     */
    std::vector<NrEpcXnSap::ErabToBeSetupItem> GetBearers() const;
    /**
     * @param bearers the SCG bearers to be set up
     */
    void SetBearers(std::vector<NrEpcXnSap::ErabToBeSetupItem> bearers);

    /**
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_mnGnbUeXnapId;                                        ///< MN gNB UE Xn AP ID
    uint16_t m_snCellId;                                             ///< SN cell ID
    uint64_t m_imsi;                                                 ///< UE IMSI
    std::vector<NrEpcXnSap::ErabToBeSetupItem> m_erabsToBeSetupList; ///< SCG bearers
};

/**
 * NrEpcXnSnAdditionRequestAckHeader (NR-DC S-Node Addition Request Acknowledge, TS 38.423 9.1.2.2)
 *
 * Successful outcome of the S-NG-RAN node Addition Preparation elementary procedure (3GPP
 * TS 38.423 clause 8.3.1; stage 2 in 3GPP TS 37.340 clause 10.2.2). The SCG C-RNTI is carried
 * as an explicit field instead of inside the S-NG-RAN node to M-NG-RAN node Container.
 */
class NR_EXPORT NrEpcXnSnAdditionRequestAckHeader : public Header
{
  public:
    NrEpcXnSnAdditionRequestAckHeader();
    ~NrEpcXnSnAdditionRequestAckHeader() override;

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
     * @returns the MN gNB UE Xn AP ID
     */
    uint16_t GetMnGnbUeXnapId() const;
    /**
     * @param xnapId the MN gNB UE Xn AP ID
     */
    void SetMnGnbUeXnapId(uint16_t xnapId);
    /**
     * @returns the SN gNB UE Xn AP ID
     */
    uint16_t GetSnGnbUeXnapId() const;
    /**
     * @param xnapId the SN gNB UE Xn AP ID
     */
    void SetSnGnbUeXnapId(uint16_t xnapId);
    /**
     * @returns the SCG C-RNTI allocated by the SN
     */
    uint16_t GetSnRnti() const;
    /**
     * @param rnti the SCG C-RNTI allocated by the SN
     */
    void SetSnRnti(uint16_t rnti);
    /**
     * @returns the admitted SCG bearers
     */
    std::vector<NrEpcXnSap::ErabAdmittedItem> GetAdmittedBearers() const;
    /**
     * @param bearers the admitted SCG bearers
     */
    void SetAdmittedBearers(std::vector<NrEpcXnSap::ErabAdmittedItem> bearers);

    /**
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_mnGnbUeXnapId; ///< MN gNB UE Xn AP ID
    uint16_t m_snGnbUeXnapId; ///< SN gNB UE Xn AP ID
    uint16_t m_snRnti;        ///< SCG C-RNTI allocated by the SN
    std::vector<NrEpcXnSap::ErabAdmittedItem> m_erabsAdmittedList; ///< admitted SCG bearers
};

/**
 * NrEpcXnLoadInformationHeader
 *
 * LOAD INFORMATION message kept from the LTE model: it is the LTE X2AP Load Indication
 * procedure of 3GPP TS 36.423 clauses 8.3.1 and 9.1.2.1. XnAP (3GPP TS 38.423) defines no
 * Load Indication procedure, so this message has no NR counterpart.
 */
class NR_EXPORT NrEpcXnLoadInformationHeader : public Header
{
  public:
    NrEpcXnLoadInformationHeader();
    ~NrEpcXnLoadInformationHeader() override;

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
     * Get cell information list function
     * @returns std::vector <NrEpcXnSap::CellInformationItem>
     */
    std::vector<NrEpcXnSap::CellInformationItem> GetCellInformationList() const;
    /**
     * Set cell information list function
     * @param cellInformationList std::vector <NrEpcXnSap::CellInformationItem>
     */
    void SetCellInformationList(std::vector<NrEpcXnSap::CellInformationItem> cellInformationList);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< length of IEs

    std::vector<NrEpcXnSap::CellInformationItem> m_cellInformationList; ///< cell information list
};

/**
 * NrEpcXnResourceStatusUpdateHeader
 *
 * RESOURCE STATUS UPDATE message. The content follows the LTE X2AP message of 3GPP TS 36.423
 * clause 9.1.2.14 (hardware load, S1 TNL load, PRB usage, composite available capacity). The
 * XnAP counterpart is the Resource Status Reporting procedure of 3GPP TS 38.423 clauses 8.4.11
 * and 9.1.3.21 (Rel-16), whose IEs differ; the preceding Resource Status Reporting Initiation
 * procedure (TS 38.423 clause 8.4.10) is not modelled.
 */
class NR_EXPORT NrEpcXnResourceStatusUpdateHeader : public Header
{
  public:
    NrEpcXnResourceStatusUpdateHeader();
    ~NrEpcXnResourceStatusUpdateHeader() override;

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
     * Get gNB1 measurement ID function
     * @returns the gNB1 measurement ID
     */
    uint16_t GetGnb1MeasurementId() const;
    /**
     * Set gNB1 measurement ID function
     * @param gnb1MeasurementId the gNB1 measurement ID
     */
    void SetGnb1MeasurementId(uint16_t gnb1MeasurementId);

    /**
     * Get gNB2 measurement ID function
     * @returns the gNB2 measurement ID
     */
    uint16_t GetGnb2MeasurementId() const;
    /**
     * Set gNB2 measurement ID function
     * @param gnb2MeasurementId gNB2 measruement ID
     */
    void SetGnb2MeasurementId(uint16_t gnb2MeasurementId);

    /**
     * Get cell measurement results list function
     * @returns the cell measurement results list
     */
    std::vector<NrEpcXnSap::CellMeasurementResultItem> GetCellMeasurementResultList() const;
    /**
     * Set cell measurement results list function
     * @param cellMeasurementResultList the cell measurement results list
     */
    void SetCellMeasurementResultList(
        std::vector<NrEpcXnSap::CellMeasurementResultItem> cellMeasurementResultList);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_gnb1MeasurementId; ///< gNB1 measurement
    uint16_t m_gnb2MeasurementId; ///< gNB2 measurement
    std::vector<NrEpcXnSap::CellMeasurementResultItem>
        m_cellMeasurementResultList; ///< cell measurement result list
};

/**
 * NrEpcXnHandoverCancelHeader
 *
 * HANDOVER CANCEL message of the Handover Cancel elementary procedure (3GPP TS 38.423 clauses
 * 8.2.3 and 9.1.1.6), sent by the source NG-RAN node to the target NG-RAN node. It also
 * cancels a prepared conditional handover (TS 38.300 clause 9.2.3.4.2, step 8c). The Rel-16
 * Candidate Cells To Be Cancelled List is not encoded: the model prepares one candidate cell
 * per UE-associated signalling connection, so the message always cancels that cell.
 */
class NR_EXPORT NrEpcXnHandoverCancelHeader : public Header
{
  public:
    NrEpcXnHandoverCancelHeader();
    ~NrEpcXnHandoverCancelHeader() override;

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
     * @brief Get old gNB UE Xn AP ID function
     * @returns the old gNB UE Xn AP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * @brief Set old gNB UE Xn AP ID function
     * @param xnapId the old gNB UE Xn AP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * @brief Get new gNB UE Xn AP ID function
     * @returns the new gNB UE Xn AP ID
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * @brief Set new gNB UE Xn AP ID function
     * @param xnapId the new gNB UE Xn AP ID
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);

    /**
     * @brief Get cause function
     * @returns the cause
     */
    uint16_t GetCause() const;
    /**
     * @brief Set cause function
     * @param cause
     */
    void SetCause(uint16_t cause);

    /**
     * @brief Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @brief Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_oldGnbUeXnapId; ///< old gNB UE Xn AP ID
    uint16_t m_newGnbUeXnapId; ///< new gNB UE Xn AP ID
    uint16_t m_cause;          ///< cause
};

/**
 * NrEpcXnHandoverSuccessHeader
 *
 * HANDOVER SUCCESS message of the Handover Success elementary procedure (3GPP TS 38.423 clauses
 * 8.2.8 and 9.1.1.12), sent by the target NG-RAN node to the source NG-RAN node when the UE has
 * successfully accessed the target cell during a DAPS handover or a conditional handover. The
 * Requested Target Cell ID is the model's cell ID.
 */
class NR_EXPORT NrEpcXnHandoverSuccessHeader : public Header
{
  public:
    NrEpcXnHandoverSuccessHeader();
    ~NrEpcXnHandoverSuccessHeader() override;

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
     * @brief Get the source NG-RAN node UE XnAP ID
     * @returns the source NG-RAN node UE XnAP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * @brief Set the source NG-RAN node UE XnAP ID
     * @param xnapId the source NG-RAN node UE XnAP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * @brief Get the target NG-RAN node UE XnAP ID
     * @returns the target NG-RAN node UE XnAP ID
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * @brief Set the target NG-RAN node UE XnAP ID
     * @param xnapId the target NG-RAN node UE XnAP ID
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);

    /**
     * @brief Get the requested target cell ID
     * @returns the requested target cell ID
     */
    uint16_t GetTargetCellId() const;
    /**
     * @brief Set the requested target cell ID
     * @param targetCellId the requested target cell ID
     */
    void SetTargetCellId(uint16_t targetCellId);

    /**
     * @brief Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @brief Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint16_t m_oldGnbUeXnapId; ///< source NG-RAN node UE XnAP ID
    uint16_t m_newGnbUeXnapId; ///< target NG-RAN node UE XnAP ID
    uint16_t m_targetCellId;   ///< requested target cell ID
};

/**
 * NrEpcXnConditionalHandoverCancelHeader
 *
 * CONDITIONAL HANDOVER CANCEL message of the Conditional Handover Cancel elementary procedure
 * (3GPP TS 38.423 clauses 8.2.9 and 9.1.1.13), sent by the target NG-RAN node to the source
 * NG-RAN node to cancel an already prepared conditional handover. The cause is an opaque
 * integer (NrEpcXnSap::IdCause). The optional Candidate Cells To Be Cancelled List is encoded
 * as a count (0 if absent) followed by the model's cell IDs; the Conditional Reconfigurations
 * To Be Cancelled List (CHO with candidate SCGs) is not encoded.
 *
 * Layout: source UE XnAP ID (2), target UE XnAP ID (2), cause (2), number of candidate cells
 * (1), candidate cell IDs (2 each).
 */
class NR_EXPORT NrEpcXnConditionalHandoverCancelHeader : public Header
{
  public:
    NrEpcXnConditionalHandoverCancelHeader();
    ~NrEpcXnConditionalHandoverCancelHeader() override;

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
     * @brief Get the source NG-RAN node UE XnAP ID
     * @returns the source NG-RAN node UE XnAP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * @brief Set the source NG-RAN node UE XnAP ID
     * @param xnapId the source NG-RAN node UE XnAP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * @brief Get the target NG-RAN node UE XnAP ID
     * @returns the target NG-RAN node UE XnAP ID
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * @brief Set the target NG-RAN node UE XnAP ID
     * @param xnapId the target NG-RAN node UE XnAP ID
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);

    /**
     * @brief Get the cause
     * @returns the cause
     */
    uint16_t GetCause() const;
    /**
     * @brief Set the cause
     * @param cause the cause
     */
    void SetCause(uint16_t cause);

    /**
     * @brief Get the Candidate Cells To Be Cancelled List
     * @returns the candidate cell IDs, empty if the IE is absent
     */
    std::vector<uint16_t> GetCandidateCellsToCancel() const;
    /**
     * @brief Set the Candidate Cells To Be Cancelled List
     * @param cells the candidate cell IDs (at most 8, maxnoofCHOcells)
     */
    void SetCandidateCellsToCancel(std::vector<uint16_t> cells);

    /**
     * @brief Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @brief Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint16_t m_oldGnbUeXnapId;                      ///< source NG-RAN node UE XnAP ID
    uint16_t m_newGnbUeXnapId;                      ///< target NG-RAN node UE XnAP ID
    uint16_t m_cause;                               ///< cause
    std::vector<uint16_t> m_candidateCellsToCancel; ///< Candidate Cells To Be Cancelled List
};

/**
 * NrEpcXnEarlyStatusTransferHeader
 *
 * EARLY STATUS TRANSFER message of the Early Status Transfer elementary procedure (3GPP TS
 * 38.423 clauses 8.2.10 and 9.1.1.14), sent by the source NG-RAN node to the target NG-RAN node
 * at the start of a DAPS handover. Only the "first DL COUNT" procedure stage (DRBs Subject To
 * Early Status Transfer List) is encoded; the "DL discarding" stage is not modelled.
 */
class NR_EXPORT NrEpcXnEarlyStatusTransferHeader : public Header
{
  public:
    NrEpcXnEarlyStatusTransferHeader();
    ~NrEpcXnEarlyStatusTransferHeader() override;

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
     * @brief Get the source NG-RAN node UE XnAP ID
     * @returns the source NG-RAN node UE XnAP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * @brief Set the source NG-RAN node UE XnAP ID
     * @param xnapId the source NG-RAN node UE XnAP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * @brief Get the target NG-RAN node UE XnAP ID
     * @returns the target NG-RAN node UE XnAP ID
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * @brief Set the target NG-RAN node UE XnAP ID
     * @param xnapId the target NG-RAN node UE XnAP ID
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);

    /**
     * @brief Get the DRBs subject to early status transfer list
     * @returns the list of items
     */
    std::vector<NrEpcXnSap::DrbsSubjectToEarlyStatusTransferItem>
    GetDrbsSubjectToEarlyStatusTransferList() const;
    /**
     * @brief Set the DRBs subject to early status transfer list
     * @param drbs the list of items
     */
    void SetDrbsSubjectToEarlyStatusTransferList(
        std::vector<NrEpcXnSap::DrbsSubjectToEarlyStatusTransferItem> drbs);

    /**
     * @brief Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @brief Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint16_t m_oldGnbUeXnapId; ///< source NG-RAN node UE XnAP ID
    uint16_t m_newGnbUeXnapId; ///< target NG-RAN node UE XnAP ID
    /// DRBs subject to early status transfer list
    std::vector<NrEpcXnSap::DrbsSubjectToEarlyStatusTransferItem> m_drbs;
};

/**
 * NrEpcXnSetupRequestHeader
 *
 * XN SETUP REQUEST message of the Xn Setup elementary procedure (TS 38.423 8.4.1, 9.1.3.1).
 * Advertises the Global NG-RAN Node ID and the list of served NR cells.
 */
class NR_EXPORT NrEpcXnSetupRequestHeader : public Header
{
  public:
    NrEpcXnSetupRequestHeader();
    ~NrEpcXnSetupRequestHeader() override;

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
     * Get global gNB ID function
     * @returns the global gNB ID
     */
    uint32_t GetGlobalGnbId() const;
    /**
     * Set global gNB ID function
     * @param gnbId the global gNB ID
     */
    void SetGlobalGnbId(uint32_t gnbId);

    /**
     * Get PLMN ID function
     * @returns the PLMN ID
     */
    uint32_t GetPlmnId() const;
    /**
     * Set PLMN ID function
     * @param plmnId the PLMN ID
     */
    void SetPlmnId(uint32_t plmnId);

    /**
     * Get served cells function
     * @returns the served cells list
     */
    std::vector<NrEpcXnSap::ServedCellInfoItem> GetServedCells() const;
    /**
     * Set served cells function
     * @param servedCells the served cells list
     */
    void SetServedCells(std::vector<NrEpcXnSap::ServedCellInfoItem> servedCells);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint32_t m_globalGnbId;                                    ///< global gNB ID
    uint32_t m_plmnId;                                         ///< PLMN ID
    std::vector<NrEpcXnSap::ServedCellInfoItem> m_servedCells; ///< served NR cells list
};

/**
 * NrEpcXnSetupResponseHeader
 *
 * XN SETUP RESPONSE message of the Xn Setup elementary procedure (TS 38.423 8.4.1, 9.1.3.2).
 * The responding NG-RAN node advertises its own Global NG-RAN Node ID and served cells.
 */
class NR_EXPORT NrEpcXnSetupResponseHeader : public Header
{
  public:
    NrEpcXnSetupResponseHeader();
    ~NrEpcXnSetupResponseHeader() override;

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
     * Get global gNB ID function
     * @returns the global gNB ID
     */
    uint32_t GetGlobalGnbId() const;
    /**
     * Set global gNB ID function
     * @param gnbId the global gNB ID
     */
    void SetGlobalGnbId(uint32_t gnbId);

    /**
     * Get PLMN ID function
     * @returns the PLMN ID
     */
    uint32_t GetPlmnId() const;
    /**
     * Set PLMN ID function
     * @param plmnId the PLMN ID
     */
    void SetPlmnId(uint32_t plmnId);

    /**
     * Get served cells function
     * @returns the served cells list
     */
    std::vector<NrEpcXnSap::ServedCellInfoItem> GetServedCells() const;
    /**
     * Set served cells function
     * @param servedCells the served cells list
     */
    void SetServedCells(std::vector<NrEpcXnSap::ServedCellInfoItem> servedCells);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint32_t m_globalGnbId;                                    ///< global gNB ID
    uint32_t m_plmnId;                                         ///< PLMN ID
    std::vector<NrEpcXnSap::ServedCellInfoItem> m_servedCells; ///< served NR cells list
};

/**
 * NrEpcXnNgRanNodeConfigurationUpdateHeader
 *
 * NG-RAN NODE CONFIGURATION UPDATE message (TS 38.423 8.4.2, 9.1.3.4). Carries the served
 * cells to be added and the NR CGIs of the served cells to be deleted.
 */
class NR_EXPORT NrEpcXnNgRanNodeConfigurationUpdateHeader : public Header
{
  public:
    NrEpcXnNgRanNodeConfigurationUpdateHeader();
    ~NrEpcXnNgRanNodeConfigurationUpdateHeader() override;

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
     * Get global gNB ID function
     * @returns the global gNB ID
     */
    uint32_t GetGlobalGnbId() const;
    /**
     * Set global gNB ID function
     * @param gnbId the global gNB ID
     */
    void SetGlobalGnbId(uint32_t gnbId);

    /**
     * Get served cells to add function
     * @returns the served cells to add list
     */
    std::vector<NrEpcXnSap::ServedCellInfoItem> GetServedCellsToAdd() const;
    /**
     * Set served cells to add function
     * @param servedCells the served cells to add list
     */
    void SetServedCellsToAdd(std::vector<NrEpcXnSap::ServedCellInfoItem> servedCells);

    /**
     * Get served cells to delete function
     * @returns the NR CGIs of the served cells to delete
     */
    std::vector<uint32_t> GetServedCellsToDelete() const;
    /**
     * Set served cells to delete function
     * @param cgis the NR CGIs of the served cells to delete
     */
    void SetServedCellsToDelete(std::vector<uint32_t> cgis);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint32_t m_globalGnbId;                                         ///< global gNB ID
    std::vector<NrEpcXnSap::ServedCellInfoItem> m_servedCellsToAdd; ///< served cells to add
    std::vector<uint32_t> m_servedCellsToDelete;                    ///< NR CGIs to delete
};

/**
 * NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader
 *
 * NG-RAN NODE CONFIGURATION UPDATE ACKNOWLEDGE message (TS 38.423 8.4.2, 9.1.3.5).
 */
class NR_EXPORT NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader : public Header
{
  public:
    NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader();
    ~NrEpcXnNgRanNodeConfigurationUpdateAcknowledgeHeader() override;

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
     * Get global gNB ID function
     * @returns the global gNB ID
     */
    uint32_t GetGlobalGnbId() const;
    /**
     * Set global gNB ID function
     * @param gnbId the global gNB ID
     */
    void SetGlobalGnbId(uint32_t gnbId);

    /**
     * Get criticality diagnostics function
     * @returns the criticality diagnostics
     */
    uint16_t GetCriticalityDiagnostics() const;
    /**
     * Set criticality diagnostics function
     * @param criticalityDiagnostics the criticality diagnostics
     */
    void SetCriticalityDiagnostics(uint16_t criticalityDiagnostics);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint32_t m_globalGnbId;            ///< global gNB ID
    uint16_t m_criticalityDiagnostics; ///< criticality diagnostics
};

/**
 * NrEpcXnResetRequestHeader
 *
 * RESET REQUEST message of the Reset elementary procedure (TS 38.423 8.4.4, 9.1.3.10).
 */
class NR_EXPORT NrEpcXnResetRequestHeader : public Header
{
  public:
    NrEpcXnResetRequestHeader();
    ~NrEpcXnResetRequestHeader() override;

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
     * Get cause function
     * @returns the cause
     */
    uint16_t GetCause() const;
    /**
     * Set cause function
     * @param cause the cause
     */
    void SetCause(uint16_t cause);

    /**
     * Get reset type function
     * @returns the reset type (0 = whole interface, 1 = partial)
     */
    uint8_t GetResetType() const;
    /**
     * Set reset type function
     * @param resetType the reset type (0 = whole interface, 1 = partial)
     */
    void SetResetType(uint8_t resetType);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_cause;    ///< cause
    uint8_t m_resetType; ///< reset type
};

/**
 * NrEpcXnResetResponseHeader
 *
 * RESET RESPONSE message of the Reset elementary procedure (TS 38.423 8.4.4, 9.1.3.11).
 */
class NR_EXPORT NrEpcXnResetResponseHeader : public Header
{
  public:
    NrEpcXnResetResponseHeader();
    ~NrEpcXnResetResponseHeader() override;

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
     * Get criticality diagnostics function
     * @returns the criticality diagnostics
     */
    uint16_t GetCriticalityDiagnostics() const;
    /**
     * Set criticality diagnostics function
     * @param criticalityDiagnostics the criticality diagnostics
     */
    void SetCriticalityDiagnostics(uint16_t criticalityDiagnostics);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_criticalityDiagnostics; ///< criticality diagnostics
};

/**
 * NrEpcXnErrorIndicationHeader
 *
 * ERROR INDICATION message of the Error Indication elementary procedure
 * (TS 38.423 8.4.5, 9.1.3.12).
 *
 * The 16-bit Criticality Diagnostics field stands for the Criticality Diagnostics IE (TS 38.423
 * clause 9.2.3.3). When the indication reports a not comprehended procedure code (TS 38.423
 * clause 10, which refers to TS 38.413 clause 10.3.4.1), NrEpcXn packs in it the Procedure Code
 * (bits 15..8), the Triggering Message (bits 3..2, a NrEpcXnHeader::TypeOfMessage_t value) and
 * the Procedure Criticality (bits 1..0, a NrEpcXnHeader::Criticality_t value).
 */
class NR_EXPORT NrEpcXnErrorIndicationHeader : public Header
{
  public:
    NrEpcXnErrorIndicationHeader();
    ~NrEpcXnErrorIndicationHeader() override;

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
     * Get old gNB UE Xn AP ID function
     * @returns the old gNB UE Xn AP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * Set old gNB UE Xn AP ID function
     * @param xnapId the old gNB UE Xn AP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * Get new gNB UE Xn AP ID function
     * @returns the new gNB UE Xn AP ID
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * Set new gNB UE Xn AP ID function
     * @param xnapId the new gNB UE Xn AP ID
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);

    /**
     * Get cause function
     * @returns the cause
     */
    uint16_t GetCause() const;
    /**
     * Set cause function
     * @param cause the cause
     */
    void SetCause(uint16_t cause);

    /**
     * Get criticality diagnostics function
     * @returns the criticality diagnostics
     */
    uint16_t GetCriticalityDiagnostics() const;
    /**
     * Set criticality diagnostics function
     * @param criticalityDiagnostics the criticality diagnostics
     */
    void SetCriticalityDiagnostics(uint16_t criticalityDiagnostics);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_oldGnbUeXnapId;         ///< old gNB UE Xn AP ID
    uint16_t m_newGnbUeXnapId;         ///< new gNB UE Xn AP ID
    uint16_t m_cause;                  ///< cause
    uint16_t m_criticalityDiagnostics; ///< criticality diagnostics
};

/**
 * NrEpcXnRetrieveUeContextRequestHeader
 *
 * RETRIEVE UE CONTEXT REQUEST message (TS 38.423 8.2.4, 9.1.1.8), sent by the new gNB to the
 * old gNB during RRC re-establishment to fetch the stored UE context.
 */
class NR_EXPORT NrEpcXnRetrieveUeContextRequestHeader : public Header
{
  public:
    NrEpcXnRetrieveUeContextRequestHeader();
    ~NrEpcXnRetrieveUeContextRequestHeader() override;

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
     * Get new gNB UE Xn AP ID function
     * @returns the new gNB UE Xn AP ID
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * Set new gNB UE Xn AP ID function
     * @param xnapId the new gNB UE Xn AP ID
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);

    /**
     * Get C-RNTI function
     * @returns the C-RNTI
     */
    uint16_t GetCRnti() const;
    /**
     * Set C-RNTI function
     * @param cRnti the C-RNTI
     */
    void SetCRnti(uint16_t cRnti);

    /**
     * Get source cell id function
     * @returns the source NR CGI
     */
    uint32_t GetSourceCellId() const;
    /**
     * Set source cell id function
     * @param sourceCellId the source NR CGI
     */
    void SetSourceCellId(uint32_t sourceCellId);

    /**
     * Get cause function
     * @returns the cause
     */
    uint16_t GetCause() const;
    /**
     * Set cause function
     * @param cause the cause
     */
    void SetCause(uint16_t cause);

    /**
     * @return the Integrity protection IE: the shortMAC-I of the RRCReestablishmentRequest
     */
    uint16_t GetIntegrityProtection() const;
    /**
     * @param integrityProtection the Integrity protection IE
     */
    void SetIntegrityProtection(uint16_t integrityProtection);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_newGnbUeXnapId;         ///< new gNB UE Xn AP ID
    uint16_t m_cRnti;                  ///< C-RNTI
    uint32_t m_sourceCellId;           ///< source NR CGI
    uint16_t m_cause;                  ///< cause
    uint16_t m_integrityProtection{0}; ///< Integrity protection (shortMAC-I)
};

/**
 * NrEpcXnRetrieveUeContextResponseHeader
 *
 * RETRIEVE UE CONTEXT RESPONSE message (TS 38.423 8.2.4, 9.1.1.9), returning the UE context
 * (admitted bearers) from the old gNB to the new gNB.
 */
class NR_EXPORT NrEpcXnRetrieveUeContextResponseHeader : public Header
{
  public:
    NrEpcXnRetrieveUeContextResponseHeader();
    ~NrEpcXnRetrieveUeContextResponseHeader() override;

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
     * Get old gNB UE Xn AP ID function
     * @returns the old gNB UE Xn AP ID
     */
    uint16_t GetOldGnbUeXnapId() const;
    /**
     * Set old gNB UE Xn AP ID function
     * @param xnapId the old gNB UE Xn AP ID
     */
    void SetOldGnbUeXnapId(uint16_t xnapId);

    /**
     * Get new gNB UE Xn AP ID function
     * @returns the new gNB UE Xn AP ID
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * Set new gNB UE Xn AP ID function
     * @param xnapId the new gNB UE Xn AP ID
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);

    /**
     * Get target cell id function
     * @returns the target NR CGI
     */
    uint32_t GetTargetCellId() const;
    /**
     * Set target cell id function
     * @param targetCellId the target NR CGI
     */
    void SetTargetCellId(uint32_t targetCellId);

    /**
     * Get admitted bearers function
     * @returns the admitted bearers
     */
    std::vector<NrEpcXnSap::ErabAdmittedItem> GetAdmittedBearers() const;
    /**
     * Set admitted bearers function
     * @param bearers the admitted bearers
     */
    void SetAdmittedBearers(std::vector<NrEpcXnSap::ErabAdmittedItem> bearers);

    /**
     * @return the AMF UE NGAP ID of the UE Context Information
     */
    uint64_t GetAmfUeNgapId() const;
    /**
     * @param amfUeNgapId the AMF UE NGAP ID of the UE Context Information
     */
    void SetAmfUeNgapId(uint64_t amfUeNgapId);
    /**
     * @return the PDU session resources (bearers) of the UE Context Information
     */
    std::vector<NrEpcXnSap::ErabToBeSetupItem> GetUeContextBearers() const;
    /**
     * @param bearers the PDU session resources (bearers) of the UE Context Information
     */
    void SetUeContextBearers(std::vector<NrEpcXnSap::ErabToBeSetupItem> bearers);

    /**
     * Get length of IEs function
     * @returns the length of IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * Get number of IEs function
     * @returns the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint32_t m_numberOfIes;  ///< number of IEs
    uint32_t m_headerLength; ///< header length

    uint16_t m_oldGnbUeXnapId;                                     ///< old gNB UE Xn AP ID
    uint16_t m_newGnbUeXnapId;                                     ///< new gNB UE Xn AP ID
    uint32_t m_targetCellId;                                       ///< target NR CGI
    std::vector<NrEpcXnSap::ErabAdmittedItem> m_erabsAdmittedList; ///< admitted bearers list
    uint64_t m_amfUeNgapId{0};                                     ///< AMF UE NGAP ID
    std::vector<NrEpcXnSap::ErabToBeSetupItem> m_ueContextBearers; ///< bearers of the context
};

/**
 * NrEpcXnRetrieveUeContextFailureHeader
 *
 * RETRIEVE UE CONTEXT FAILURE (TS 38.423 clauses 8.2.4.3 and 9.1.1.10): the old NG-RAN node
 * could not identify the UE context, or verify the UE, or decided not to provide the context.
 */
class NR_EXPORT NrEpcXnRetrieveUeContextFailureHeader : public Header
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
     * @return the New NG-RAN node UE XnAP ID reference
     */
    uint16_t GetNewGnbUeXnapId() const;
    /**
     * @param xnapId the New NG-RAN node UE XnAP ID reference
     */
    void SetNewGnbUeXnapId(uint16_t xnapId);
    /**
     * @return the Cause
     */
    uint16_t GetCause() const;
    /**
     * @param cause the Cause
     */
    void SetCause(uint16_t cause);
    /**
     * @return the length of the IEs
     */
    uint32_t GetLengthOfIes() const;
    /**
     * @return the number of IEs
     */
    uint32_t GetNumberOfIes() const;

  private:
    uint16_t m_newGnbUeXnapId{0}; ///< New NG-RAN node UE XnAP ID reference
    uint16_t m_cause{0};          ///< Cause
};

} // namespace ns3

#endif // NR_EPC_XN_HEADER_H
