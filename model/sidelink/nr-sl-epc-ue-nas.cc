// Copyright (c) 2011 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only
//
// Author: Nicola Baldo <nbaldo@cttc.es>

#include "nr-sl-epc-ue-nas.h"

#include "ns3/iana-ieee802-numbers.h"
#include "ns3/iana-internet-protocol-numbers.h"
#include "ns3/ipv4-header.h"
#include "ns3/ipv6-header.h"
#include "ns3/nr-qos-rule.h"
#include "ns3/tcp-header.h"
#include "ns3/udp-header.h"

#include <algorithm>
#include <vector>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrSlEpcUeNas");

NS_OBJECT_ENSURE_REGISTERED(NrSlEpcUeNas);

NrSlEpcUeNas::NrSlEpcUeNas()
{
    NS_LOG_FUNCTION(this);
    m_nrSlAsSapUser = new MemberNrSlAsSapUser<NrSlEpcUeNas>(this);
    m_nrSlUeSvcNasSapProvider = new MemberNrSlUeSvcNasSapProvider<NrSlEpcUeNas>(this);
}

void
NrSlEpcUeNas::DoDispose()
{
    NS_LOG_FUNCTION(this);
    delete m_nrSlAsSapUser;
    delete m_nrSlUeSvcNasSapProvider;
    NrEpcUeNas::DoDispose();
}

TypeId
NrSlEpcUeNas::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::NrSlEpcUeNas")
            .SetParent<NrEpcUeNas>()
            .SetGroupName("Nr")
            .AddConstructor<NrSlEpcUeNas>()
            .AddTraceSource("NrSlRelayRxPacketTrace",
                            "Trace fired upon reception of data packet by a UE acting as "
                            "UE-to-Network relay UE",
                            MakeTraceSourceAccessor(&NrSlEpcUeNas::m_relayRxPacketTrace),
                            "ns3::NrSlEpcUeNas::NrSlRelayNasRxPacketTracedCallback");
    return tid;
}

bool
NrSlEpcUeNas::Send(Ptr<Packet> packet, uint16_t protocolNumber)
{
    NS_LOG_FUNCTION(this << packet << protocolNumber);
    if (m_state == OFF || m_state == ACTIVE)
    {
        // Check if there is any sidelink bearer for the destination
        Ptr<Packet> pCopy = packet->Copy();
        if (protocolNumber == iana::ieee802numbers::IPV4)
        {
            Ipv4Header ipv4Header;
            pCopy->RemoveHeader(ipv4Header);
            uint16_t remotePort = GetDestinationPort(pCopy, ipv4Header);
            if (SendToMatchingBearers(packet, ipv4Header.GetDestination(), remotePort))
            {
                return true;
            }
        }
        if (protocolNumber == iana::ieee802numbers::IPV6)
        {
            Ipv6Header ipv6Header;
            pCopy->RemoveHeader(ipv6Header);
            uint16_t remotePort = GetDestinationPort(pCopy, ipv6Header.GetNextHeader());
            if (SendToMatchingBearers(packet, ipv6Header.GetDestination(), remotePort))
            {
                return true;
            }
        }
    }
    if (m_state == ACTIVE)
    {
        // No sidelink bearer matched; send on the uplink
        return NrEpcUeNas::Send(packet, protocolNumber);
    }
    // TODO:  Add drop trace?
    NS_LOG_WARN("Sidelink bearer not found, discarding packet (state = " << m_state << ")");
    return false;
}

uint16_t
NrSlEpcUeNas::GetDestinationPort(Ptr<Packet> packet, uint8_t protocol)
{
    if (protocol == iana::internetprotocolnumbers::UDP)
    {
        UdpHeader udpHeader;
        packet->RemoveHeader(udpHeader);
        return udpHeader.GetDestinationPort();
    }
    if (protocol == iana::internetprotocolnumbers::TCP)
    {
        TcpHeader tcpHeader;
        packet->RemoveHeader(tcpHeader);
        return tcpHeader.GetDestinationPort();
    }
    return 0;
}

uint16_t
NrSlEpcUeNas::GetDestinationPort(Ptr<Packet> packet, const Ipv4Header& ipv4Header)
{
    if (ipv4Header.GetFragmentOffset() != 0)
    {
        return 0;
    }
    return GetDestinationPort(packet, ipv4Header.GetProtocol());
}

bool
NrSlEpcUeNas::IsPreferredBearer(Ptr<const NrSlTft> candidate, Ptr<const NrSlTft> current)
{
    bool candidateOnLcIdZero = (candidate->GetSidelinkInfo().m_lcId == 0);
    bool currentOnLcIdZero = (current->GetSidelinkInfo().m_lcId == 0);
    if (candidateOnLcIdZero != currentOnLcIdZero)
    {
        return currentOnLcIdZero;
    }
    return candidate->GetPrecedence() < current->GetPrecedence();
}

template <typename Address>
bool
NrSlEpcUeNas::SendToMatchingBearers(Ptr<Packet> packet, Address destination, uint16_t remotePort)
{
    // A multicast packet is replicated across destination L2 IDs (e.g., the
    // unicast links of L3 MANET routing), but within one destination L2 ID
    // only the preferred bearer carries it
    std::vector<Ptr<NrSlTft>> selected;
    for (const auto& tft : m_slBearersActivatedList)
    {
        const auto& slInfo = tft->GetSidelinkInfo();
        if (!tft->Matches(destination, remotePort))
        {
            NS_LOG_DEBUG("Did not find matching TFT for " << destination << ":" << remotePort
                                                          << " bearer dstL2Id " << slInfo.m_dstL2Id
                                                          << " LC ID " << +slInfo.m_lcId);
            continue;
        }
        auto it = selected.begin();
        if (destination.IsMulticast())
        {
            it = std::find_if(selected.begin(), selected.end(), [&slInfo](const auto& s) {
                return s->GetSidelinkInfo().m_dstL2Id == slInfo.m_dstL2Id;
            });
        }
        if (it == selected.end())
        {
            selected.push_back(tft);
        }
        else if (IsPreferredBearer(tft, *it))
        {
            *it = tft;
        }
    }
    for (const auto& tft : selected)
    {
        const auto& slInfo = tft->GetSidelinkInfo();
        NS_LOG_INFO("Found matching TFT for " << destination << ":" << remotePort
                                              << " with dstL2Id " << slInfo.m_dstL2Id << " LC ID "
                                              << +slInfo.m_lcId);
        m_nrSlAsSapProvider->SendSidelinkData(packet->Copy(), slInfo.m_dstL2Id, slInfo.m_lcId);
    }
    bool found = !selected.empty();
    if (found)
    {
        NS_LOG_DEBUG("Copied packet to " << selected.size() << " matching bearers");
    }
    return found;
}

void
NrSlEpcUeNas::DoRecvData(Ptr<Packet> packet, uint8_t qfi)
{
    NS_LOG_FUNCTION(this << packet << qfi);
    if (m_u2nRelayConfig.relaying)
    {
        ClassifyRecvPacketForU2nRelay(packet);
    }
    else
    {
        NrEpcUeNas::DoRecvData(packet, qfi);
    }
}

void
NrSlEpcUeNas::SetNrSlAsSapProvider(NrSlAsSapProvider* s)
{
    NS_LOG_FUNCTION(this << s);
    m_nrSlAsSapProvider = s;
}

NrSlAsSapUser*
NrSlEpcUeNas::GetNrSlAsSapUser()
{
    return m_nrSlAsSapUser;
}

NrSlUeSvcNasSapProvider*
NrSlEpcUeNas::GetNrSlUeSvcNasSapProvider()
{
    return m_nrSlUeSvcNasSapProvider;
}

void
NrSlEpcUeNas::SetNrSlUeSvcNasSapUser(NrSlUeSvcNasSapUser* s)
{
    NS_LOG_FUNCTION(this);
    m_nrSlUeSvcNasSapUser = s;
}

void
NrSlEpcUeNas::ActivateNrSlBearer(Ptr<NrSlTft> tft)
{
    NS_LOG_FUNCTION(this << tft->GetSidelinkInfo().m_lcId << tft->GetSidelinkInfo().m_dynamic);
    // regardless of the state we need to request RRC to setup the bearer
    // for in coverage case, it will trigger communication with the gNodeb
    // for out of coverage, it will trigger the use of preconfiguration
    NS_ASSERT_MSG(m_nrSlAsSapProvider,
                  "NrSlAsSapProvider not set; was PrepareUeForSidelink called?");
    m_pendingSlBearersList.push_back(tft);
    m_nrSlAsSapProvider->ActivateNrSlRadioBearer(tft->IsTransmit(),
                                                 tft->IsReceive(),
                                                 tft->GetSidelinkInfo());
    NS_LOG_DEBUG("Activating NR SL bearer to " << tft->GetSidelinkInfo().m_dstL2Id << " LCID "
                                               << +tft->GetSidelinkInfo().m_lcId);
}

void
NrSlEpcUeNas::DoNotifyNrSlRadioBearerActivated(const struct SidelinkInfo& slInfo)
{
    NS_LOG_FUNCTION(this << slInfo.m_dstL2Id << +slInfo.m_lcId);

    auto it = m_pendingSlBearersList.begin();
    while (it != m_pendingSlBearersList.end())
    {
        if ((*it)->GetSidelinkInfo().m_dstL2Id == slInfo.m_dstL2Id)
        {
            // Found sidelink
            NS_LOG_LOGIC("Found pending SL bearer for dstL2Id " << slInfo.m_dstL2Id << " lcId "
                                                                << +slInfo.m_lcId);
            for (const auto& pfIt : (*it)->GetPacketFilters())
            {
                NS_LOG_LOGIC("SL bearer packet filter: " << pfIt);
            }
            (*it)->SetSidelinkInfoLcId(slInfo.m_lcId);

            // Only keep in the NAS bearers used for packet sending
            if ((*it)->IsTransmit())
            {
                m_slBearersActivatedList.push_front(*it);
                NS_LOG_DEBUG("SL TX bearer activated");
            }
            else
            {
                NS_LOG_DEBUG("SL bearer activated");
            }
            if (m_nrSlUeSvcNasSapUser)
            {
                m_nrSlUeSvcNasSapUser->NotifySvcNrSlDataRadioBearerActivated(slInfo.m_dstL2Id);
            }
            it = m_pendingSlBearersList.erase(it);
        }
        else
        {
            it++;
        }
    }
}

void
NrSlEpcUeNas::DeleteNrSlBearer(Ptr<NrSlTft> tft)
{
    NS_LOG_FUNCTION(this);
    m_nrSlAsSapProvider->DeleteNrSlRadioBearer(tft->IsTransmit(),
                                               tft->IsReceive(),
                                               tft->GetSidelinkInfo());
}

void
NrSlEpcUeNas::DoNotifyNrSlRadioBearerRemoved(const struct SidelinkInfo& slInfo)
{
    NS_LOG_FUNCTION(this << slInfo.m_dstL2Id << +slInfo.m_lcId);

    auto it = m_slBearersActivatedList.begin();
    while (it != m_slBearersActivatedList.end())
    {
        if ((*it)->GetSidelinkInfo().m_dstL2Id == slInfo.m_dstL2Id)
        {
            // Found sidelink
            it = m_slBearersActivatedList.erase(it);

            // Notify the service layer if present
            if (m_nrSlUeSvcNasSapUser != nullptr)
            {
                m_nrSlUeSvcNasSapUser->NotifySvcNrSlDataRadioBearerRemoved(slInfo.m_dstL2Id);
            }
        }
        else
        {
            it++;
        }
    }

    // Remove from inactive too
    it = m_slBearersInactiveList.begin();
    while (it != m_slBearersInactiveList.end())
    {
        if ((*it)->GetSidelinkInfo().m_dstL2Id == slInfo.m_dstL2Id)
        {
            it = m_slBearersInactiveList.erase(it);
            if (m_nrSlUeSvcNasSapUser != nullptr)
            {
                m_nrSlUeSvcNasSapUser->NotifySvcNrSlDataRadioBearerRemoved(slInfo.m_dstL2Id);
            }
        }
        else
        {
            it++;
        }
    }
}

void
NrSlEpcUeNas::DoActivateSvcNrSlDataRadioBearer(Ptr<NrSlTft> tft)
{
    NS_LOG_FUNCTION(this << tft);

    // Move to active if inactive
    auto it = m_slBearersInactiveList.begin();
    while (it != m_slBearersInactiveList.end())
    {
        if (((*it)->GetSidelinkInfo().m_dstL2Id == tft->GetSidelinkInfo().m_dstL2Id) &&
            CheckTftFilterMatch(*it, tft))
        {
            m_slBearersActivatedList.push_front(*it);
            m_slBearersInactiveList.erase(it);
            return;
        }
        it++;
    }

    // Activate it otherwise
    m_pendingSlBearersList.push_back(tft);
    m_nrSlAsSapProvider->ActivateNrSlRadioBearer(tft->IsTransmit(),
                                                 tft->IsReceive(),
                                                 tft->GetSidelinkInfo());
}

void
NrSlEpcUeNas::DoDeactivateSvcNrSlDataRadioBearer(Ptr<NrSlTft> tft)
{
    NS_LOG_FUNCTION(this << tft);

    // Move to inactive.  A bearer may only be deactivated by a TFT of the
    // same kind (default or custom), so that a custom TFT whose filter takes
    // the same form as a generic destination filter cannot deactivate the
    // default bearer
    auto it = m_slBearersActivatedList.begin();
    while (it != m_slBearersActivatedList.end())
    {
        if (((*it)->GetSidelinkInfo().m_dstL2Id == tft->GetSidelinkInfo().m_dstL2Id) &&
            ((*it)->IsDefaultBearer() == tft->IsDefaultBearer()) && CheckTftFilterMatch(*it, tft))
        {
            NS_LOG_INFO("Deactivating bearer with LCID " << +(*it)->GetSidelinkInfo().m_lcId);
            m_slBearersInactiveList.push_back(*it);
            m_slBearersActivatedList.erase(it);
            return;
        }
        it++;
    }
    NS_LOG_WARN("Could not find bearer to deactivate");
}

bool
NrSlEpcUeNas::CheckTftFilterMatch(Ptr<NrSlTft> tft1, Ptr<NrSlTft> tft2)
{
    NS_LOG_FUNCTION(this << tft1 << tft2);

    const auto& filters1 = tft1->GetPacketFilters();
    const auto& filters2 = tft2->GetPacketFilters();

    for (const auto& pf1 : filters1)
    {
        for (const auto& pf2 : filters2)
        {
            if (pf1 == pf2)
            {
                NS_LOG_INFO("Found exact matching packet filter:" << pf2);
                return true;
            }
        }
    }
    return false;
}

void
NrSlEpcUeNas::DoDeleteSvcNrSlDataRadioBearer(Ptr<NrSlTft> tft)
{
    NS_LOG_FUNCTION(this << tft);
    m_nrSlAsSapProvider->DeleteNrSlRadioBearer(tft->IsTransmit(),
                                               tft->IsReceive(),
                                               tft->GetSidelinkInfo());
}

void
NrSlEpcUeNas::DoConfigureNrSlDataRadioBearersForU2nRelay(
    uint32_t peerL2Id,
    enum NrSlUeProseDirLnkSapUser::U2nRole role,
    NrSlUeProseDirLnkSapUser::DirectLinkIpInfo ipInfo,
    uint8_t relayDrbId,
    const struct SidelinkInfo& slInfo)
{
    NS_LOG_FUNCTION(this << peerL2Id << role << ipInfo.peerIpv4Addr << +relayDrbId
                         << slInfo.m_srcL2Id << slInfo.m_dstL2Id);
    uint16_t nReconfigPfs = 0;

    switch (role)
    {
    case NrSlUeProseDirLnkSapUser::RemoteUe:
        NS_LOG_INFO("Role: Remote UE. Peer UE (Relay UE) L2ID: " << peerL2Id);

        // For each active UL bearer
        //(The active UL bearers info is stored in m_qosFlowsToBeActivatedListForReconnection)
        for (auto itBe = m_qosFlowsToBeActivatedListForReconnection.begin();
             itBe != m_qosFlowsToBeActivatedListForReconnection.end();
             itBe++)
        {
            std::list<NrQosRule::PacketFilter> pfList = itBe->rule->GetPacketFilters();
            for (auto itPf = pfList.begin(); itPf != pfList.end(); ++itPf)
            {
                // Currently, we can only reconfigure UL DRBs with configured remoteAddress
                // in the packet filter (as NrSlTft do the match by destination address)
                // It is important to configure this in the scenario
                if (!itPf->remoteAddress.IsAny())
                {
                    nReconfigPfs++;
                    if (nReconfigPfs > 1)
                    {
                        NS_FATAL_ERROR(
                            "Currently supporting only one SL data radio bearer per Remote UE. "
                            "Hence only one bearer/tft/packet filter/remoteAddress should be "
                            "configured in the scenario for the Remote UEs.");
                    }

                    // Create an SL bearer for this traffic
                    auto slTft =
                        Create<NrSlTft>(NrSlTft::BearerType::TRANSMIT, itPf->remoteAddress, slInfo);
                    DoActivateSvcNrSlDataRadioBearer(slTft);

                    NS_LOG_INFO(
                        "Reconfigured UL data bearer with remoteAddress: " << itPf->remoteAddress);
                }
            }
        }
        if (nReconfigPfs == 0)
        {
            NS_FATAL_ERROR(
                "No bearer/tft/packet filter was reconfigured. Check Remote UE UL data bearer "
                "configuration. "
                "Did you forget to configure the remoteAddress on the UL NrQosRule::PacketFilter?");
        }
        break;
    case NrSlUeProseDirLnkSapUser::RelayUe:
        NS_LOG_INFO("Role: Relay UE. Peer UE (Remote UE) L2ID: " << peerL2Id);

        // Configure U2N Relay values used for packet classification upon reception
        if (!m_u2nRelayConfig.relaying)
        {
            // First time configuration
            m_u2nRelayConfig.relaying = true;
            m_u2nRelayConfig.selfIpv4Addr = ipInfo.selfIpv4Addr;
            m_u2nRelayConfig.relayDrbId = relayDrbId;
        }

        // Ask RRC to create and activate an SL data bearer to transmit to the Remote UE
        {
            auto slTft =
                Create<NrSlTft>(NrSlTft::BearerType::TRANSMIT, ipInfo.peerIpv4Addr, slInfo);
            DoActivateSvcNrSlDataRadioBearer(slTft);
        }
        break;
    default:
        NS_FATAL_ERROR("Invalid role " << role);
    }
}

void
NrSlEpcUeNas::DoRemoveNrSlDataRadioBearersForU2nRelay(
    uint32_t peerL2Id,
    enum NrSlUeProseDirLnkSapUser::U2nRole role,
    NrSlUeProseDirLnkSapUser::DirectLinkIpInfo ipInfo,
    uint8_t relayDrbId)
{
    NS_LOG_FUNCTION(this << peerL2Id << role << ipInfo.peerIpv4Addr << +relayDrbId);

    switch (role)
    {
    case NrSlUeProseDirLnkSapUser::RemoteUe:
        NS_LOG_INFO("Role: Remote UE. Peer UE (Relay UE) L2ID: " << peerL2Id);

        break;
    case NrSlUeProseDirLnkSapUser::RelayUe:
        NS_LOG_INFO("Role: Relay UE. Peer UE (Remote UE) L2ID: " << peerL2Id);

        // Delete U2N relay values to help with packet classification upon reception
        if (m_u2nRelayConfig.relaying)
        {
            m_u2nRelayConfig.relaying = false;
            m_u2nRelayConfig.selfIpv4Addr = Ipv4Address::GetZero();
            m_u2nRelayConfig.relayDrbId = 0;
        }

        break;
    default:
        NS_FATAL_ERROR("Invalid role " << role);
    }

    SidelinkInfo slInfo;
    slInfo.m_castType = SidelinkInfo::CastType::Unicast;
    slInfo.m_dstL2Id = peerL2Id;
    auto slTft = Create<NrSlTft>(NrSlTft::BearerType::TRANSMIT, ipInfo.peerIpv4Addr, slInfo);
    DoDeleteSvcNrSlDataRadioBearer(slTft);
}

void
NrSlEpcUeNas::ClassifyRecvPacketForU2nRelay(Ptr<Packet> packet)
{
    NS_LOG_FUNCTION(this);

    bool classified = false;
    Ptr<Packet> pCopy = packet->Copy();
    Ipv4Header ipv4Header;
    pCopy->RemoveHeader(ipv4Header);
    uint16_t remotePort = GetDestinationPort(pCopy, ipv4Header);

    NS_LOG_DEBUG("My IPv4 address: " << m_u2nRelayConfig.selfIpv4Addr
                                     << ", Packet IPv4 destination address : "
                                     << ipv4Header.GetDestination() << ":" << remotePort
                                     << " Packet IPv4 source address: " << ipv4Header.GetSource());

    // Check for SL involvement - iterate over the active SL data radio bearers
    Ptr<NrSlTft> slTft;
    for (const auto& tft : m_slBearersActivatedList)
    {
        if (tft->Matches(ipv4Header.GetDestination(), remotePort) &&
            (!slTft || IsPreferredBearer(tft, slTft)))
        {
            slTft = tft;
        }
    }
    if (slTft)
    {
        // U2N relay case - Downward packet - From network to the Remote UE - Send on the SL
        NS_LOG_INFO("Relaying packet to SL");
        m_relayRxPacketTrace(m_u2nRelayConfig.selfIpv4Addr,
                             ipv4Header.GetSource(),
                             ipv4Header.GetDestination(),
                             "DL",
                             "SL",
                             packet);
        m_nrSlAsSapProvider->SendSidelinkData(packet,
                                              slTft->GetSidelinkInfo().m_dstL2Id,
                                              slTft->GetSidelinkInfo().m_lcId);
        return;
    }
    for (auto it = m_slBearersActivatedList.begin(); it != m_slBearersActivatedList.end(); it++)
    {
        if ((*it)->Matches(ipv4Header.GetSource()))
        {
            if (ipv4Header.GetDestination() != m_u2nRelayConfig.selfIpv4Addr)
            {
                // U2N relay case - Upward packet -> From the Remote UE to the network - Send on the
                // UL
                if (m_u2nRelayConfig.relayDrbId != 0)
                {
                    NS_LOG_INFO("Relaying packet to UL");
                    m_relayRxPacketTrace(m_u2nRelayConfig.selfIpv4Addr,
                                         ipv4Header.GetSource(),
                                         ipv4Header.GetDestination(),
                                         "SL",
                                         "UL",
                                         packet);
                    m_asSapProvider->SendData(packet, m_u2nRelayConfig.relayDrbId);
                    return;
                }
                else
                {
                    NS_FATAL_ERROR(
                        "UL data bearer ID of bearer used for U2N relay has not been configured");
                }
            }
            else
            {
                // SL Unicast only case - Packet directed to this UE - Pass to upper layer
                NS_LOG_INFO("Passing packet to upper layer");
                m_forwardUpCallback(packet, 0);
                return;
            }
        }
    }

    // At this point SL is not involved, should be DL
    if (ipv4Header.GetDestination() == m_u2nRelayConfig.selfIpv4Addr)
    {
        // DL case - Packet directed to this UE - Pass to upper layer
        NS_LOG_INFO("Passing packet to upper layer");
        m_forwardUpCallback(packet, 0);
        return;
    }

    if (!classified)
    {
        NS_FATAL_ERROR("Unable to classify packet for U2N relay. Missing a case to handle? ");
    }
}

bool
NrSlEpcUeNas::AddDestinationToPacketFilters(uint32_t dstL2Id, const Ipv4Address& dest)
{
    NS_LOG_FUNCTION(this << dstL2Id << dest);
    bool found = false;
    bool defaultBearerFound = false;
    // Generic destination filters are confined to the default bearer so that
    // custom bearers keep only the specific filters they were created with
    for (const auto& it : m_slBearersActivatedList)
    {
        if (it->GetSidelinkInfo().m_dstL2Id == dstL2Id && it->IsDefaultBearer())
        {
            defaultBearerFound = true;
            NS_LOG_DEBUG("Found TFT for bearer to next hop L2 ID "
                         << dstL2Id << " LC ID " << +it->GetSidelinkInfo().m_lcId << "; add "
                         << dest << " to packet filter");
            bool foundInBearer = false;
            for (auto& itPf : it->GetPacketFilters())
            {
                if (itPf.remoteAddress == dest)
                {
                    NS_LOG_DEBUG("Found existing PacketFilter entry for "
                                 << dest << " to next hop L2Id " << dstL2Id);
                    foundInBearer = true;
                    found = true;
                }
            }
            if (!foundInBearer)
            {
                NS_LOG_INFO("Adding new PacketFilter entry towards "
                            << dest << " to TFT for the bearer with dstL2Id "
                            << it->GetSidelinkInfo().m_dstL2Id << " LC ID "
                            << +it->GetSidelinkInfo().m_lcId);
                NrQosRule::PacketFilter f;
                f.remoteAddress = dest;
                f.remoteMask = Ipv4Mask("255.255.255.255");
                it->Add(f);
            }
        }
    }
    if (!defaultBearerFound)
    {
        NS_LOG_WARN("No active default bearer toward dstL2Id " << dstL2Id << "; packet filter for "
                                                               << dest << " not added");
    }
    return defaultBearerFound && !found;
}

bool
NrSlEpcUeNas::RemoveDestinationFromPacketFilters(uint32_t dstL2Id, const Ipv4Address& dest)
{
    NS_LOG_FUNCTION(this << dstL2Id << dest);

    NrQosRule::PacketFilter f;
    f.remoteAddress = dest;
    f.remoteMask = Ipv4Mask("255.255.255.255");
    bool found = false;
    // Only default bearers hold generic destination filters; skipping custom
    // bearers here also protects a custom bearer whose own filter happens to
    // take the same form as the generic filter
    for (const auto& it : m_slBearersActivatedList)
    {
        if (it->GetSidelinkInfo().m_dstL2Id == dstL2Id && it->IsDefaultBearer())
        {
            for (auto& itPf : it->GetPacketFilters())
            {
                if (itPf.remoteAddress == dest)
                {
                    NS_LOG_INFO("Removing PacketFilter entry towards "
                                << dest << " from TFT for the active bearer to dstL2Id "
                                << it->GetSidelinkInfo().m_dstL2Id << " LC ID "
                                << +it->GetSidelinkInfo().m_lcId);
                    found = it->Remove(f) || found;
                }
            }
        }
    }
    for (const auto& it : m_slBearersInactiveList)
    {
        if (it->GetSidelinkInfo().m_dstL2Id == dstL2Id && it->IsDefaultBearer())
        {
            for (auto& itPf : it->GetPacketFilters())
            {
                if (itPf.remoteAddress == dest)
                {
                    NS_LOG_INFO("Removing PacketFilter entry towards "
                                << dest << " from TFT for the inactive bearer to dstL2Id "
                                << it->GetSidelinkInfo().m_dstL2Id << " LC ID "
                                << +it->GetSidelinkInfo().m_lcId);
                    found = it->Remove(f) || found;
                }
            }
        }
    }
    if (!found)
    {
        NS_LOG_DEBUG("Didn't find existing PacketFilter entry for " << dest << " to next hop L2 ID "
                                                                    << dstL2Id);
    }
    return found;
}

} // namespace ns3
