// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#ifndef NR_MAC_SCHEDULER_TDD_DIRECTION_H
#define NR_MAC_SCHEDULER_TDD_DIRECTION_H

#include "ns3/nr-export.h"
#include "ns3/nstime.h"
#include "ns3/object.h"

#include <cstdint>

namespace ns3
{

/**
 * @ingroup scheduler
 * @brief Decides how the symbols of an F slot are shared between DL and UL data.
 *
 * UL is scheduled ahead of DL, so DL gets what UL leaves free. A policy tells how many of the
 * symbols available for new UL data must be left for the DL. 3GPP TS 38.213, clause 11.1, leaves
 * the direction of flexible symbols to the gNB, through its scheduling DCIs.
 */
class NR_EXPORT NrMacSchedulerTddDirection : public Object
{
  public:
    /// State of the cell when UL data of an F slot is scheduled
    struct Context
    {
        uint8_t symAvail{0};        ///< Symbols available for new UL data
        uint64_t dlBytes{0};        ///< DL backlog, including pending HARQ retransmissions
        uint64_t ulBytes{0};        ///< UL backlog known to the gNB
        uint8_t dlSymbols{0};       ///< Symbols estimated to carry the DL backlog at the UEs' MCS
        bool dlSymbolsKnown{false}; ///< Whether every UE with DL backlog has reported a CQI
        double dlUrgency{0}; ///< Largest head-of-line delay over delay budget of the DL flows
        double ulUrgency{0}; ///< Largest estimated waiting time over delay budget of the UL flows
        Time now;            ///< Current time
    };

    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * @brief Get the symbols that new UL data must leave free for the DL
     * @param context state of the cell
     * @return the number of symbols, not larger than context.symAvail
     */
    virtual uint8_t GetDlSymbolsToReserve(const Context& context) = 0;
};

/**
 * @ingroup scheduler
 * @brief New UL data can take every symbol, and the DL gets what is left.
 */
class NR_EXPORT NrMacSchedulerTddDirectionUlFirst : public NrMacSchedulerTddDirection
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    uint8_t GetDlSymbolsToReserve(const Context& context) override;
};

/**
 * @ingroup scheduler
 * @brief Each F slot is split according to the DL share of the backlog.
 *
 * The share is rounded up, and at most half of the symbols are reserved: a UE that sent a
 * scheduling request has no backlog known to the gNB, and needs a grant that fits a TB.
 */
class NR_EXPORT NrMacSchedulerTddDirectionBacklogRatio : public NrMacSchedulerTddDirection
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    uint8_t GetDlSymbolsToReserve(const Context& context) override;
};

/**
 * @ingroup scheduler
 * @brief F slots switch between DL and UL over time, according to the DL share of the backlog.
 *
 * The DL gets a turn when its share of the backlog adds up to a slot or when it waited for
 * MaxDlWait, but never two turns in a row, so that a UE waiting for a grant gets one. A turn
 * takes the whole slot, or with UseDlEstimate only the symbols estimated for the DL backlog, as
 * long as every UE with DL backlog has reported a CQI. Every F slot has a DL-UL switch for its
 * control symbols, so a whole-slot turn does not save a switching gap.
 */
class NR_EXPORT NrMacSchedulerTddDirectionSlotSwitching : public NrMacSchedulerTddDirection
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    uint8_t GetDlSymbolsToReserve(const Context& context) override;

  protected:
    /**
     * @brief Check if the DL should get a turn, besides the wait limit
     * @param context state of the cell
     * @return true if it is the turn of the DL
     */
    virtual bool IsDlTurn(const Context& context);

  private:
    Time m_maxDlWait;            ///< Longest wait of the DL for a turn (attribute)
    bool m_useDlEstimate{true};  ///< Whether a turn only takes the symbols DL needs (attribute)
    double m_dlCredit{0};        ///< Slots owed to the DL by its share of the backlog
    Time m_lastDlTurn;           ///< Time of the last turn of the DL
    bool m_lastWasDlTurn{false}; ///< Whether the last F slot was a turn of the DL
};

/**
 * @ingroup scheduler
 * @brief F slots switch to the direction closest to violating its delay budget.
 *
 * Without urgency in either direction, such as with flows without a delay budget or empty head of
 * line delays, turns follow the share of the backlog. A BSR has no delay information, so the UL
 * head of line delay is estimated at the gNB, from when the reported bytes that were not granted
 * yet first showed up in a BSR.
 */
class NR_EXPORT NrMacSchedulerTddDirectionQos : public NrMacSchedulerTddDirectionSlotSwitching
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

  protected:
    bool IsDlTurn(const Context& context) override;
};

} // namespace ns3

#endif // NR_MAC_SCHEDULER_TDD_DIRECTION_H
