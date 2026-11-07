// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "nr-mac-scheduler-tdd-direction.h"

#include "ns3/boolean.h"
#include "ns3/log.h"

#include <algorithm>
#include <cmath>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrMacSchedulerTddDirection");
NS_OBJECT_ENSURE_REGISTERED(NrMacSchedulerTddDirection);
NS_OBJECT_ENSURE_REGISTERED(NrMacSchedulerTddDirectionUlFirst);
NS_OBJECT_ENSURE_REGISTERED(NrMacSchedulerTddDirectionBacklogRatio);
NS_OBJECT_ENSURE_REGISTERED(NrMacSchedulerTddDirectionSlotSwitching);
NS_OBJECT_ENSURE_REGISTERED(NrMacSchedulerTddDirectionQos);

TypeId
NrMacSchedulerTddDirection::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::NrMacSchedulerTddDirection").SetParent<Object>().SetGroupName("nr");
    return tid;
}

TypeId
NrMacSchedulerTddDirectionUlFirst::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrMacSchedulerTddDirectionUlFirst")
                            .SetParent<NrMacSchedulerTddDirection>()
                            .SetGroupName("nr")
                            .AddConstructor<NrMacSchedulerTddDirectionUlFirst>();
    return tid;
}

uint8_t
NrMacSchedulerTddDirectionUlFirst::GetDlSymbolsToReserve(const Context&)
{
    return 0;
}

TypeId
NrMacSchedulerTddDirectionBacklogRatio::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrMacSchedulerTddDirectionBacklogRatio")
                            .SetParent<NrMacSchedulerTddDirection>()
                            .SetGroupName("nr")
                            .AddConstructor<NrMacSchedulerTddDirectionBacklogRatio>();
    return tid;
}

uint8_t
NrMacSchedulerTddDirectionBacklogRatio::GetDlSymbolsToReserve(const Context& context)
{
    if (context.dlBytes == 0)
    {
        return 0;
    }
    const auto share =
        static_cast<uint8_t>(std::ceil(static_cast<double>(context.symAvail) * context.dlBytes /
                                       (context.dlBytes + context.ulBytes)));
    return std::min<uint8_t>(share, context.symAvail / 2);
}

TypeId
NrMacSchedulerTddDirectionSlotSwitching::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::NrMacSchedulerTddDirectionSlotSwitching")
            .SetParent<NrMacSchedulerTddDirection>()
            .SetGroupName("nr")
            .AddConstructor<NrMacSchedulerTddDirectionSlotSwitching>()
            .AddAttribute("MaxDlWait",
                          "Longest time the DL waits for a turn while it has data",
                          TimeValue(MilliSeconds(1)),
                          MakeTimeAccessor(&NrMacSchedulerTddDirectionSlotSwitching::m_maxDlWait),
                          MakeTimeChecker())
            .AddAttribute(
                "UseDlEstimate",
                "Whether a turn only takes the symbols estimated for the DL backlog, when known, "
                "instead of the whole slot",
                BooleanValue(false),
                MakeBooleanAccessor(&NrMacSchedulerTddDirectionSlotSwitching::m_useDlEstimate),
                MakeBooleanChecker());
    return tid;
}

bool
NrMacSchedulerTddDirectionSlotSwitching::IsDlTurn(const Context& context)
{
    m_dlCredit += static_cast<double>(context.dlBytes) / (context.dlBytes + context.ulBytes);
    return m_dlCredit >= 1;
}

uint8_t
NrMacSchedulerTddDirectionSlotSwitching::GetDlSymbolsToReserve(const Context& context)
{
    if (context.dlBytes == 0)
    {
        m_dlCredit = 0;
        m_lastDlTurn = context.now;
        m_lastWasDlTurn = false;
        return 0;
    }

    const bool dlTurn = IsDlTurn(context) || context.now - m_lastDlTurn >= m_maxDlWait;
    if (!dlTurn || m_lastWasDlTurn)
    {
        m_lastWasDlTurn = false;
        return 0;
    }

    m_dlCredit = std::max(0.0, m_dlCredit - 1);
    m_lastDlTurn = context.now;
    m_lastWasDlTurn = true;
    return m_useDlEstimate && context.dlSymbolsKnown ? std::min(context.dlSymbols, context.symAvail)
                                                     : context.symAvail;
}

TypeId
NrMacSchedulerTddDirectionQos::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrMacSchedulerTddDirectionQos")
                            .SetParent<NrMacSchedulerTddDirectionSlotSwitching>()
                            .SetGroupName("nr")
                            .AddConstructor<NrMacSchedulerTddDirectionQos>();
    return tid;
}

bool
NrMacSchedulerTddDirectionQos::IsDlTurn(const Context& context)
{
    if (context.dlUrgency == 0 && context.ulUrgency == 0)
    {
        return NrMacSchedulerTddDirectionSlotSwitching::IsDlTurn(context);
    }
    return context.dlUrgency >= context.ulUrgency;
}

} // namespace ns3
