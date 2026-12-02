// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#ifndef NR_CONDITIONAL_HANDOVER_ALGORITHM_H
#define NR_CONDITIONAL_HANDOVER_ALGORITHM_H

#include "nr-handover-algorithm.h"
#include "nr-handover-management-sap.h"
#include "nr-rrc-sap.h"

#include "ns3/nstime.h"
#include "ns3/ptr.h"

#include <vector>

namespace ns3
{

/**
 * @ingroup nr
 *
 * Handover algorithm of the source gNB that decides to use conditional handover (CHO, TS
 * 38.300 clause 9.2.3.4.2, step 2) and with which candidate cells.
 *
 * The algorithm configures two kinds of measurements in the UEs:
 *
 * - An Event A4 measurement report (TS 38.331 clause 5.5.4.5) with the PreparationThreshold:
 *   a neighbour cell reported above that threshold becomes a CHO candidate. On each report the
 *   strongest reported neighbours are requested, up to MaxCandidates candidates per UE.
 * - One or two conditional events (reportType condTriggerConfig of TS 38.331 clause 6.3.2:
 *   CondEvent, SecondCondEvent and their parameters), which are the execution condition
 *   (condExecutionCond) of every candidate. These produce no measurement report: the UE
 *   evaluates them itself (TS 38.331 clause 5.3.5.13.4).
 *
 * For each candidate the algorithm calls NrHandoverManagementSapUser::TriggerConditionalHandover
 * and the gNB RRC does the rest: HANDOVER REQUEST with the Conditional Handover Information
 * Request IE to the candidate (TS 38.423 clause 8.2.1), RRCReconfiguration with the
 * conditionalReconfiguration to the UE once acknowledged (TS 38.331 clause 5.3.5.13). The UE
 * stores the candidates; it does not evaluate the execution condition nor execute the
 * handover yet.
 *
 * Reference: 3GPP TS 38.300 clause 9.2.3.4 and TS 38.331 clause 5.3.5.13 (Rel-16
 * conditional handover), with the events of TS 38.331 clauses 5.5.4.4 to 5.5.4.6.
 *
 * @note The parameters of the conditional events are signalled with the granularity of the
 * RRC information elements: 0.5 dB for the a3-Offset and the hysteresis, 1 dB for the
 * thresholds, and the enumerated values of TimeToTrigger (the configured value is rounded up
 * to the next one). The measurement object and cell specific offsets (Ofn, Ocn, Ofp, Ocp) are
 * zero. Each candidate reserves a UE context and a dedicated random access preamble in its
 * cell until the conditional handover is executed or cancelled, so MaxCandidates trades the
 * robustness of the handover against the resources of the neighbour cells.
 */
class NR_EXPORT NrConditionalHandoverAlgorithm : public NrHandoverAlgorithm
{
  public:
    NrConditionalHandoverAlgorithm();
    ~NrConditionalHandoverAlgorithm() override;

    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /// The conditional event of an execution condition, or none
    enum CondEvent
    {
        NONE,          ///< no (second) conditional event
        COND_EVENT_A3, ///< condEventA3 (TS 38.331 clause 5.5.4.4)
        COND_EVENT_A4, ///< condEventA4 (TS 38.331 clause 5.5.4.5, Rel-17)
        COND_EVENT_A5, ///< condEventA5 (TS 38.331 clause 5.5.4.6)
    };

    // inherited from NrHandoverAlgorithm
    void SetNrHandoverManagementSapUser(NrHandoverManagementSapUser* s) override;
    NrHandoverManagementSapProvider* GetNrHandoverManagementSapProvider() override;

    /// let the forwarder class access the protected and private members
    friend class MemberNrHandoverManagementSapProvider<NrConditionalHandoverAlgorithm>;

    /**
     * Round a time-to-trigger up to the next value of the TimeToTrigger information element
     * (TS 38.331 clause 6.3.2).
     *
     * @param timeToTrigger the time-to-trigger
     * @return the smallest enumerated value, in ms, that is not shorter
     */
    static uint16_t QuantizeTimeToTrigger(Time timeToTrigger);

  protected:
    void DoInitialize() override;
    void DoDispose() override;

    // inherited from NrHandoverAlgorithm
    void DoReportUeMeas(uint16_t rnti, NrRrcSap::MeasResults measResults) override;

  private:
    /**
     * Build the report configuration (reportType condTriggerConfig) of a conditional event
     * from the attributes.
     *
     * @param event the conditional event (not NONE)
     * @return the report configuration
     */
    NrRrcSap::ReportConfigEutra MakeCondTriggerConfig(CondEvent event) const;

    std::vector<uint8_t> m_measIds; ///< measurement identities of the preparation reports
    /// For each conditional event of the execution condition, its measurement identities
    std::vector<std::vector<uint8_t>> m_condMeasIds;

    CondEvent m_condEvent;            ///< the conditional event of the execution condition
    CondEvent m_secondCondEvent;      ///< the optional second conditional event
    double m_a3OffsetDb;              ///< a3-Offset of condEventA3 in dB
    double m_a4ThresholdDbm;          ///< a4-Threshold of condEventA4 in dBm
    double m_a5Threshold1Dbm;         ///< a5-Threshold1 of condEventA5 in dBm
    double m_a5Threshold2Dbm;         ///< a5-Threshold2 of condEventA5 in dBm
    double m_hysteresisDb;            ///< hysteresis of the conditional events in dB
    Time m_timeToTrigger;             ///< timeToTrigger of the conditional events
    double m_preparationThresholdDbm; ///< RSRP above which a neighbour is prepared, in dBm
    uint8_t m_maxCandidates;          ///< largest number of candidate cells per UE
    bool m_attemptCondReconfig;       ///< whether attemptCondReconfig is configured

    NrHandoverManagementSapUser* m_handoverManagementSapUser; ///< handover management SAP user
    NrHandoverManagementSapProvider*
        m_handoverManagementSapProvider; ///< handover management SAP provider
};

} // namespace ns3

#endif // NR_CONDITIONAL_HANDOVER_ALGORITHM_H
