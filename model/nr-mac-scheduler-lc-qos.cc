// Copyright (c) 2023 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "nr-mac-scheduler-lc-qos.h"

#include "nr-phy-mac-common.h"

#include "ns3/log.h"

#include <algorithm>
#include <iostream>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrMacSchedulerLcQos");
NS_OBJECT_ENSURE_REGISTERED(NrMacSchedulerLcQos);

NrMacSchedulerLcQos::NrMacSchedulerLcQos()
    : NrMacSchedulerLcAlgorithm()
{
    NS_LOG_FUNCTION(this);
}

NrMacSchedulerLcQos::~NrMacSchedulerLcQos()
{
}

TypeId
NrMacSchedulerLcQos::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NrMacSchedulerLcQos")
                            .SetParent<NrMacSchedulerLcAlgorithm>()
                            .AddConstructor<NrMacSchedulerLcQos>();
    return tid;
}

std::vector<NrMacSchedulerLcAlgorithm::Assignation>
NrMacSchedulerLcQos::DoAssignBytesToDlLC(const std::unordered_map<uint8_t, LCGPtr>& ueLCG,
                                         uint32_t tbs,
                                         Time slotPeriod) const
{
    NS_LOG_FUNCTION(this);
    GetFirst GetLCGID;
    GetSecond GetLCG;

    std::vector<NrMacSchedulerLcAlgorithm::Assignation> ret;

    NS_LOG_INFO("To distribute: " << tbs << " bytes over " << ueLCG.size() << " LCG"
                                  << " in Qos manner");

    uint32_t bytesLeftToBeAssigned = tbs;
    uint32_t bytesAssigned = 0;
    uint64_t sumErabGueanteedBitRate = 0;

    // Bytes that each active LC can still put in this transport block, RLC and
    // MAC overheads included. This is the same information that
    // NrMacSchedulerLcRr uses, and it bounds every assignment below: bytes
    // granted to an LC beyond the size of its queue are not used by RLC and
    // are lost as padding.
    auto activeLc = RetrieveActiveLcs(ueLCG, true);
    auto remaining = [&activeLc](uint8_t lcgId, uint8_t lcId) -> uint32_t& {
        return activeLc[{lcgId, lcId}].first;
    };

    // Smallest sub-PDU worth assigning: the MAC subheader plus the smallest
    // useful RLC data PDU. Below this the receiving RLC layer cannot build a
    // PDU, so the remaining bytes are left for the next slot instead of being
    // split further. NrMacSchedulerLcRr applies the same floor.
    constexpr uint32_t kMinSubPduBytes = MAC_SUBHEADER_SIZE + 7;

    std::vector<std::pair<uint8_t, uint8_t>>
        gbrActiveLCs; // vector that stores the LCG ID and the LC ID of the gbr active LCs
    std::vector<std::pair<uint8_t, uint8_t>>
        restActiveLCs; // vector that stores the LCG ID and the LC ID of the rest active LCs

    std::vector<std::pair<uint8_t, uint32_t>>
        AssignedBytesToGbrLCsList; // vector that stores the LC ID with the bytes assigned for the
                                   // case of GBR LCs

    for (const auto& lcg : ueLCG)
    {
        std::vector<uint8_t> ueActiveLCs = GetLCG(lcg)->GetActiveLCIds();
        for (const auto lcId : ueActiveLCs)
        {
            if ((GetLCG(lcg)->GetLC(lcId)->m_resourceType ==
                     nr::LogicalChannelConfigListElement_s::QBT_DGBR ||
                 GetLCG(lcg)->GetLC(lcId)->m_resourceType ==
                     nr::LogicalChannelConfigListElement_s::QBT_GBR) &&
                GetLCG(lcg)->GetLC(lcId)->m_eRabGuaranteedBitrateDl != UINT64_MAX)
            {
                gbrActiveLCs.emplace_back(GetLCGID(lcg), lcId);
                sumErabGueanteedBitRate +=
                    (GetLCG(lcg)->GetLC(lcId)->m_eRabGuaranteedBitrateDl / 8);
            }
            restActiveLCs.emplace_back(GetLCGID(lcg), lcId);
        }
    }

    if (gbrActiveLCs.size() > 1 && sumErabGueanteedBitRate >= tbs)
    {
        uint32_t bytesPerLcGbr;

        if (bytesLeftToBeAssigned > 0)
        {
            NS_ASSERT(!gbrActiveLCs.empty());
            bytesPerLcGbr = bytesLeftToBeAssigned / gbrActiveLCs.size();

            for (auto& itGbrActiveLCs : gbrActiveLCs)
            {
                // Even share of the TBS, but never more than the LC can use.
                // What the GBR LCs leave stays in bytesLeftToBeAssigned and is
                // offered to the remaining LCs below.
                bytesAssigned = std::min({bytesPerLcGbr,
                                          remaining(itGbrActiveLCs.first, itGbrActiveLCs.second),
                                          bytesLeftToBeAssigned});

                AssignedBytesToGbrLCsList.emplace_back(itGbrActiveLCs.second, bytesAssigned);

                remaining(itGbrActiveLCs.first, itGbrActiveLCs.second) -= bytesAssigned;
                bytesLeftToBeAssigned -= bytesAssigned;
            }
        }
    }
    else if (!gbrActiveLCs.empty())
    {
        for (const auto& lcg : ueLCG)
        {
            for (auto& itGbrActiveLCs : gbrActiveLCs)
            {
                if (itGbrActiveLCs.first == GetLCGID(lcg))
                {
                    NS_ASSERT_MSG(
                        GetLCG(lcg)->GetLC(itGbrActiveLCs.second)->m_eRabGuaranteedBitrateDl !=
                            UINT64_MAX,
                        "LC is not guaranteed bit rate!");

                    uint32_t bytes = std::min(
                        static_cast<uint32_t>(
                            slotPeriod.GetSeconds() *
                            (GetLCG(lcg)->GetLC(itGbrActiveLCs.second)->m_eRabGuaranteedBitrateDl /
                             8)),
                        remaining(GetLCGID(lcg), itGbrActiveLCs.second));

                    bytesAssigned = bytes >= bytesLeftToBeAssigned ? bytesLeftToBeAssigned : bytes;

                    AssignedBytesToGbrLCsList.emplace_back(itGbrActiveLCs.second, bytesAssigned);

                    NS_ASSERT(bytesLeftToBeAssigned >= bytesAssigned); // check
                    remaining(GetLCGID(lcg), itGbrActiveLCs.second) -= bytesAssigned;
                    bytesLeftToBeAssigned -= bytesAssigned;
                }
            }
        }
    }

    uint32_t bytesPerLc;

    // Share the bytes that are left among the LCs that can still use them. An
    // LC that is served up to its queue drops out, and the bytes it would have
    // received are offered to the others in the next round, so that the
    // transport block is filled as long as any LC has data to send.
    while (bytesLeftToBeAssigned >= kMinSubPduBytes)
    {
        std::vector<std::pair<uint8_t, uint8_t>> lcsToServe;
        for (const auto& itRestActiveLCs : restActiveLCs)
        {
            if (remaining(itRestActiveLCs.first, itRestActiveLCs.second) > 0)
            {
                lcsToServe.push_back(itRestActiveLCs);
            }
        }

        if (lcsToServe.empty())
        {
            break;
        }

        bytesPerLc = bytesLeftToBeAssigned / lcsToServe.size();

        if (bytesPerLc < kMinSubPduBytes)
        {
            // What is left cannot be split into useful sub-PDUs any more, so
            // give it to a single LC instead of splitting it too thin.
            bytesPerLc = bytesLeftToBeAssigned;
        }

        for (const auto& itRestActiveLCs : lcsToServe)
        {
            bytesAssigned = std::min({bytesPerLc,
                                      remaining(itRestActiveLCs.first, itRestActiveLCs.second),
                                      bytesLeftToBeAssigned});

            if (bytesAssigned == 0)
            {
                continue;
            }

            bool erabGbrTrue = false;

            for (auto& it : AssignedBytesToGbrLCsList)
            {
                if (it.first == itRestActiveLCs.second && itRestActiveLCs.first == 1)
                {
                    it.second += bytesAssigned;
                    erabGbrTrue = true;
                    break;
                }
            }

            if (!erabGbrTrue)
            {
                NS_LOG_DEBUG("LC : " << +itRestActiveLCs.second << " bytes: " << bytesAssigned);
                ret.emplace_back(itRestActiveLCs.first, itRestActiveLCs.second, bytesAssigned);
            }

            remaining(itRestActiveLCs.first, itRestActiveLCs.second) -= bytesAssigned;
            bytesLeftToBeAssigned -= bytesAssigned;

            if (bytesLeftToBeAssigned == 0)
            {
                break;
            }
        }
    }

    for (auto& it : AssignedBytesToGbrLCsList)
    {
        NS_LOG_DEBUG("LC : " << +it.first << " bytes: " << it.second);
        ret.emplace_back(1, it.first, it.second);
    }

    return ret;
}

std::vector<NrMacSchedulerLcAlgorithm::Assignation>
NrMacSchedulerLcQos::DoAssignBytesToUlLC(const std::unordered_map<uint8_t, LCGPtr>& ueLCG,
                                         uint32_t tbs) const
{
    NS_LOG_FUNCTION(this);
    GetFirst GetLCGID;
    GetSecond GetLCG;

    std::vector<NrMacSchedulerLcAlgorithm::Assignation> ret;

    uint32_t activeLc = 0;
    for (const auto& lcg : ueLCG)
    {
        std::vector<uint8_t> lcs = GetLCG(lcg)->GetLCId();
        for (const auto& lcId : lcs)
        {
            if (GetLCG(lcg)->GetTotalSizeOfLC(lcId) > 0)
            {
                ++activeLc;
            }
        }
    }

    if (activeLc == 0)
    {
        return ret;
    }

    uint32_t amountPerLC = tbs / activeLc;
    NS_LOG_INFO("Total LC: " << activeLc << " each one will receive " << amountPerLC << " bytes");

    for (const auto& lcg : ueLCG)
    {
        std::vector<uint8_t> lcs = GetLCG(lcg)->GetLCId();
        for (const auto& lcId : lcs)
        {
            if (GetLCG(lcg)->GetTotalSizeOfLC(lcId) > 0)
            {
                NS_LOG_INFO("Assigned to LCID " << static_cast<uint32_t>(lcId) << " inside LCG "
                                                << static_cast<uint32_t>(GetLCGID(lcg))
                                                << " an amount of " << amountPerLC << " B");
                ret.emplace_back(GetLCGID(lcg), lcId, amountPerLC);
            }
        }
    }

    return ret;
}

} // namespace ns3
