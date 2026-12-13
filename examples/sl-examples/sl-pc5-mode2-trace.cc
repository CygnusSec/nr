// SPDX-License-Identifier: GPL-2.0-only
//
// nr/examples/sl-examples/sl-pc5-mode2-trace.cc
// NR Sidelink (PC5) Mode 2 - layer-by-layer packet flow log
//
// Purpose: show, at a technical level, how a packet traverses the PC5
// interface: what each layer does and which module (lte / nr) implements it.
//
//   TX UE                                              RX UE
//   APP (OnOff)                              [app]     APP (PacketSink)
//   IPv6                                     [internet]IPv6
//   NAS  (EpcUeNas: LteSlTft -> SL DRB)      [lte]     NAS
//   PDCP (LteSlPdcpHeader)                   [lte]     PDCP
//   RLC  UM (LteRlcHeader)                   [lte]     RLC UM
//   MAC  (NrSlUeMac: Mode 2, grant, HARQ)    [nr]      MAC (L2 filtering on dstL2Id)
//   PHY  (NrUePhy: PSCCH/PSSCH/PSFCH)        [nr]      PHY (decode SCI-1A -> SCI-2A -> TB)
//          =========== PC5 channel (SpectrumChannel) ===========
//
// Sidelink Mode 1 (gNB-scheduled resources) is NOT implemented in 5G-LENA v2x;
// this program runs Mode 2 only (UE-selected resources, random or sensing-based).
//
// Usage examples:
//   ./ns3 run "sl-pc5-mode2-trace"                                  # unicast, random, SPS
//   ./ns3 run "sl-pc5-mode2-trace --enableSensing=1"                # Mode 2 with sensing
//   ./ns3 run "sl-pc5-mode2-trace --castType=groupcast"             # 1 TX -> 2 RX
//   ./ns3 run "sl-pc5-mode2-trace --rri=0"                          # dynamic grant (no SPS)
//   ./ns3 run "sl-pc5-mode2-trace --traceFirst=1 --numPackets=20"   # detailed log of 1st packet

#include "ns3/antenna-module.h"
#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/lte-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/nr-module.h"
#include "ns3/spectrum-module.h"

#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("SlPc5Mode2Trace");

// --------------------------------------------------------------------------
// Global state used for logging
// --------------------------------------------------------------------------
namespace
{
Time g_traceStart;                       //!< start of the detailed-log window
Time g_traceEnd;                         //!< end of the detailed-log window
std::map<uint64_t, uint32_t> g_imsiToUe; //!< IMSI -> UE index
std::map<uint16_t, uint32_t> g_rntiToUe; //!< RNTI -> UE index (learned from MAC traces)
std::map<uint32_t, uint32_t> g_nodeToUe; //!< NodeId -> UE index
std::map<uint32_t, uint32_t> g_l2IdToUe; //!< srcL2Id -> UE index
uint32_t g_txPkts = 0;
uint32_t g_rxPkts = 0;
uint32_t g_psschTx = 0;
uint32_t g_psschRxOk = 0;
uint32_t g_psschRxErr = 0;
uint32_t g_harqAck = 0;
uint32_t g_harqNack = 0;
double g_delaySumUs = 0;

bool
InWindow()
{
    Time now = Simulator::Now();
    return now >= g_traceStart && now <= g_traceEnd;
}

std::string
Ue(uint32_t idx)
{
    return "UE" + std::to_string(idx);
}

std::string
UeFromRnti(uint16_t rnti)
{
    auto it = g_rntiToUe.find(rnti);
    return it == g_rntiToUe.end() ? "rnti" + std::to_string(rnti) : Ue(it->second);
}

// Print one log line: time | UE | layer [module] | message
void
Log(const std::string& ue, const std::string& layer, const std::string& module, const std::string& msg)
{
    std::cout << std::fixed << std::setprecision(6) << std::setw(10)
              << Simulator::Now().GetSeconds() << "s  " << std::left << std::setw(4) << ue << " "
              << std::setw(5) << layer << " [" << std::setw(8) << (module + "]") << " " << msg
              << std::right << std::endl;
}

std::string
SlotStr(uint32_t frame, uint32_t subframe, uint32_t slot)
{
    std::ostringstream os;
    os << "SFN(" << frame << "/" << subframe << "/" << slot << ")";
    return os.str();
}

std::string
CastStr(SidelinkInfo::CastType c)
{
    switch (c)
    {
    case SidelinkInfo::CastType::Unicast:
        return "unicast";
    case SidelinkInfo::CastType::Groupcast:
        return "groupcast";
    case SidelinkInfo::CastType::Broadcast:
        return "broadcast";
    default:
        return "invalid";
    }
}

// Map an ns-3 header name to (layer, module) to annotate the PDU dissection
std::string
AnnotateHeader(const std::string& name)
{
    if (name.find("NrSlSciF1aHeader") != std::string::npos)
        return "SCI 1-A  (PHY/MAC, nr)  -> scheduling + resource reservation";
    if (name.find("NrSlSciF2aHeader") != std::string::npos)
        return "SCI 2-A  (PHY/MAC, nr)  -> srcL2Id/dstL2Id, HARQ id, NDI, RV, cast";
    if (name.find("LteRlcHeader") != std::string::npos)
        return "RLC UM   (lte)";
    if (name.find("LteSlPdcpHeader") != std::string::npos)
        return "PDCP SL  (lte)";
    if (name.find("Ipv6Header") != std::string::npos)
        return "IPv6     (internet)";
    if (name.find("UdpHeader") != std::string::npos)
        return "UDP      (internet)";
    if (name.find("SeqTsSizeHeader") != std::string::npos)
        return "App hdr  (applications) seq/timestamp";
    if (name.find("Payload") != std::string::npos)
        return "Payload  (applications)";
    return "";
}

// Print the packet structure: one header per line, annotated with layer/module
void
DissectPacket(Ptr<const Packet> p, const std::string& indent)
{
    std::ostringstream raw;
    p->Print(raw);
    std::string s = raw.str();
    // Split on "ns3::" / "Payload (size" boundaries
    std::vector<std::string> parts;
    size_t pos = 0;
    while (pos < s.size())
    {
        size_t next = std::string::npos;
        for (const char* tok : {" ns3::", " Payload (size"})
        {
            size_t n = s.find(tok, pos + 1);
            if (n != std::string::npos && (next == std::string::npos || n < next))
                next = n;
        }
        parts.push_back(s.substr(pos, next == std::string::npos ? std::string::npos : next - pos));
        if (next == std::string::npos)
            break;
        pos = next + 1;
    }
    for (auto& part : parts)
    {
        std::string ann = AnnotateHeader(part);
        std::cout << indent << (ann.empty() ? "" : "[" + ann + "] ") << part << std::endl;
    }
}

// --------------------------------------------------------------------------
// APP
// --------------------------------------------------------------------------
void
AppTx(uint32_t ue, Ptr<const Packet> p, const Address&, const Address& to, const SeqTsSizeHeader& h)
{
    g_txPkts++;
    if (!InWindow())
        return;
    std::ostringstream os;
    os << "TX  seq=" << h.GetSeq() << " " << h.GetSize() << "B (" << p->GetSize()
       << "B payload + " << h.GetSerializedSize() << "B SeqTsSize) -> "
       << Inet6SocketAddress::ConvertFrom(to).GetIpv6();
    std::cout << std::endl;
    Log(Ue(ue), "APP", "app", os.str());
}

void
AppRx(uint32_t ue, Ptr<const Packet> p, const Address&, const Address&, const SeqTsSizeHeader& h)
{
    g_rxPkts++;
    Time delay = Simulator::Now() - h.GetTs();
    g_delaySumUs += delay.GetMicroSeconds();
    if (!InWindow())
        return;
    std::ostringstream os;
    os << "RX  seq=" << h.GetSeq() << " " << h.GetSize()
       << "B  end-to-end delay=" << delay.GetMicroSeconds() << " us";
    Log(Ue(ue), "APP", "app", os.str());
}

// --------------------------------------------------------------------------
// IPv6
// --------------------------------------------------------------------------
void
Ipv6Tx(uint32_t ue, Ptr<const Packet> p, Ptr<Ipv6>, uint32_t ifIndex)
{
    if (!InWindow() || ifIndex == 0) // skip loopback
        return;
    std::ostringstream os;
    os << "TX  " << p->GetSize() << "B down to NrUeNetDevice -> EpcUeNas matches LteSlTft"
       << " -> SL DRB (lte PDCP/RLC)";
    Log(Ue(ue), "IPv6", "internet", os.str());
}

void
Ipv6Rx(uint32_t ue, Ptr<const Packet> p, Ptr<Ipv6>, uint32_t ifIndex)
{
    if (!InWindow() || ifIndex == 0)
        return;
    std::ostringstream os;
    os << "RX  " << p->GetSize() << "B from SL PDCP -> up to UDP";
    Log(Ue(ue), "IPv6", "internet", os.str());
}

// --------------------------------------------------------------------------
// MAC (nr) - Mode 2: resource selection, grant creation, HARQ
// --------------------------------------------------------------------------
void
SensingTrace(uint32_t ue,
             const NrSlUeMac::SensingTraceReport& r,
             const std::list<SlResourceInfo>& cand,
             const std::list<SensingData>& sensing,
             const std::list<SfnSf>& history)
{
    if (!InWindow())
        return;
    std::ostringstream os;
    os << "SENSING (TS 38.214 Sec. 8.1.4) selection window [n+T1, n+T2]=[" << +r.m_t1 << ","
       << r.m_t2 << "] slots, sensing window T0=" << r.m_t0
       << " slots; initial S_A=" << r.m_initialCandidateResourcesSize
       << " -> after exclusion=" << cand.size();
    if (sensing.empty() && history.empty())
    {
        // The library skips steps 5-7 when there is nothing to exclude
        // (the RSRP threshold is not computed in that case)
        os << " (no sensing samples / transmit history yet -> S_A kept as is)";
    }
    else
    {
        os << " (RSRP threshold " << r.m_initialRsrpThreshold << "->" << r.m_finalRsrpThreshold
           << " dBm, " << sensing.size() << " sensing samples, " << history.size()
           << " own TX slots -> excluded due to half-duplex)";
    }
    Log(Ue(ue), "MAC", "nr", os.str());
}

void
GrantCreated(uint32_t ue, const NrSlUeMacScheduler::GrantInfo& g, uint16_t psfchPeriod)
{
    std::ostringstream os;
    os << "GRANT created (Mode 2, UE-selected) type="
       << (g.isDynamic ? "DYNAMIC (single TB)" : "SPS (semi-persistent)")
       << " cast=" << CastStr(g.castType) << " HARQ=" << (g.harqEnabled ? "on" : "off")
       << " harqId=" << +g.harqId;
    if (!g.isDynamic)
    {
        os << " RRI=" << g.rri.GetMilliSeconds() << "ms C_resel=" << g.cReselCounter
           << " SL_RESOURCE_RESELECTION_COUNTER=" << +g.slResoReselCounter;
    }
    os << " PSFCH period=" << psfchPeriod;
    Log(Ue(ue), "MAC", "nr", os.str());
    uint32_t i = 0;
    for (const auto& s : g.slotAllocations)
    {
        std::ostringstream a;
        a << "  TX #" << i++ << ": " << SlotStr(s.sfn.GetFrame(), s.sfn.GetSubframe(), s.sfn.GetSlot())
          << " subch[" << s.slPsschSubChStart << ".." << s.slPsschSubChStart + s.slPsschSubChLength - 1
          << "] PSCCH sym " << s.slPscchSymStart << "+" << s.slPscchSymLength << ", PSSCH sym "
          << s.slPsschSymStart << "+" << s.slPsschSymLength << " NDI=" << +s.ndi << " RV=" << +s.rv
          << " MCS=" << s.mcs << (s.slHasPsfch ? " (slot has PSFCH)" : "")
          << (s.txSci1A ? " carries SCI-1A" : "");
        for (const auto& rlc : s.slRlcPduInfo)
        {
            a << " | LCID " << +rlc.lcid << " takes " << rlc.size << "B from RLC";
        }
        Log(Ue(ue), "MAC", "nr", a.str());
        if (i >= 6)
        {
            Log(Ue(ue), "MAC", "nr", "  ... (" + std::to_string(g.slotAllocations.size() - i) +
                                         " more transmissions in this grant)");
            break;
        }
    }
}

void
PscchSched(SlPscchUeMacStatParameters p)
{
    g_rntiToUe[p.rnti] = g_imsiToUe[p.imsi];
    if (!InWindow())
        return;
    std::ostringstream os;
    os << "PSCCH scheduled " << SlotStr(p.frameNum, p.subframeNum, p.slotNum) << " sym "
       << p.symStart << "+" << p.symLength << " RB " << p.rbStart << "+" << p.rbLength
       << " | SCI-1A: prio=" << +p.priority << " RRI=" << p.slResourceReservePeriod
       << "ms subch[" << p.slPsschSubChStart << "+" << p.slPsschSubChLength << "]/"
       << p.totalSubChannels << " MCS=" << +p.mcs << " gapReTx=" << +p.gapReTx1 << ","
       << +p.gapReTx2;
    Log(Ue(g_imsiToUe[p.imsi]), "MAC", "nr", os.str());
}

void
PsschSched(SlPsschUeMacStatParameters p)
{
    g_rntiToUe[p.rnti] = g_imsiToUe[p.imsi];
    g_psschTx++;
    if (!InWindow())
        return;
    std::ostringstream os;
    os << "PSSCH scheduled " << SlotStr(p.frameNum, p.subframeNum, p.slotNum) << " sym "
       << p.symStart << "+" << p.symLength << " RB " << p.rbStart << "+" << p.rbLength
       << " | SCI-2A: src=" << p.srcL2Id << " dst=" << p.dstL2Id << " harqId=" << +p.harqId
       << " NDI=" << +p.ndi << " RV=" << +p.rv
       << (p.ndi ? " (initial transmission)" : " (HARQ retransmission)");
    Log(Ue(g_imsiToUe[p.imsi]), "MAC", "nr", os.str());
}

void
MacRxRlcPdu(uint32_t ue, uint64_t, uint16_t, uint16_t txRnti, uint8_t lcid, uint32_t bytes, double)
{
    if (!InWindow())
        return;
    std::ostringstream os;
    os << "RX  MAC PDU from " << UeFromRnti(txRnti) << " LCID " << +lcid << " " << bytes
       << "B -> L2 filter on dstL2Id OK -> up to RLC UM (lte) -> SL PDCP (lte)";
    Log(Ue(ue), "MAC", "nr", os.str());
}

void
HarqRxFeedback(uint32_t ue, const SlHarqInfo& h)
{
    h.IsReceivedOk() ? g_harqAck++ : g_harqNack++;
    if (!InWindow())
        return;
    std::ostringstream os;
    os << "HARQ feedback received on PSFCH: harqId=" << +h.m_harqProcessId << " -> "
       << (h.IsReceivedOk() ? "ACK (HARQ process released)" : "NACK (will retransmit)");
    Log(Ue(ue), "MAC", "nr", os.str());
}

// --------------------------------------------------------------------------
// PHY (nr) - receiver side
// --------------------------------------------------------------------------
void
PscchRx(uint32_t ue, SlRxCtrlPacketTraceParams p)
{
    if (!InWindow())
        return;
    std::ostringstream os;
    os << "RX  PSCCH from " << UeFromRnti(p.m_txRnti) << " RB " << p.m_rbStart << "-" << p.m_rbEnd
       << " SINR=" << std::setprecision(2) << 10 * std::log10(p.m_sinr) << "dB -> SCI-1A "
       << (p.m_corrupt ? "CORRUPTED" : "decoded OK") << " (reserves subch["
       << +p.m_indexStartSubChannel << "+" << +p.m_lengthSubChannel << "], RRI "
       << p.m_slResourceReservePeriod << "ms -> stored as sensing data)";
    Log(Ue(ue), "PHY", "nr", os.str());
}

void
PsschRx(uint32_t ue, SlRxDataPacketTraceParams p)
{
    p.m_corrupt ? g_psschRxErr++ : g_psschRxOk++;
    if (!InWindow())
        return;
    std::ostringstream os;
    os << "RX  PSSCH from " << UeFromRnti(p.m_txRnti) << " TB=" << p.m_tbSize << "B MCS="
       << +p.m_mcs << " RV=" << +p.m_rv << " SINR=" << std::setprecision(2)
       << 10 * std::log10(p.m_sinr) << "dB TBLER=" << std::setprecision(4) << p.m_tbler
       << " -> SCI-2A " << (p.m_sci2Corrupted ? "CORRUPTED" : "OK") << ", TB "
       << (p.m_corrupt ? "CORRUPTED (NACK if HARQ enabled)" : "OK (ACK if HARQ enabled)");
    Log(Ue(ue), "PHY", "nr", os.str());
}

// --------------------------------------------------------------------------
// PC5 channel: capture the actual over-the-air signals (PSCCH / PSSCH / PSFCH)
// --------------------------------------------------------------------------
void
ChannelTx(Ptr<SpectrumSignalParameters> params)
{
    if (!InWindow() || !params->txPhy || !params->txPhy->GetDevice())
        return;
    uint32_t node = params->txPhy->GetDevice()->GetNode()->GetId();
    std::string ue = Ue(g_nodeToUe[node]);
    std::ostringstream dur;
    dur << params->duration.GetMicroSeconds() << "us";

    if (auto ctrl = DynamicCast<NrSpectrumSignalParametersSlCtrlFrame>(params))
    {
        Log(ue, "PHY", "nr", "TX  PSCCH on PC5 channel (" + dur.str() + ") - structure:");
        for (const auto& p : ctrl->packetBurst->GetPackets())
            DissectPacket(p, "                                          ");
    }
    else if (auto data = DynamicCast<NrSpectrumSignalParametersSlDataFrame>(params))
    {
        Log(ue,
            "PHY",
            "nr",
            "TX  PSSCH on PC5 channel (" + dur.str() + ") - " +
                std::to_string(data->packetBurst->GetNPackets()) + " packets in burst:");
        for (const auto& p : data->packetBurst->GetPackets())
            DissectPacket(p, "                                          ");
    }
    else if (auto fb = DynamicCast<NrSpectrumSignalParametersSlFeedback>(params))
    {
        for (const auto& msg : fb->feedbackList)
        {
            SlHarqInfo h = msg->GetSlHarqFeedback();
            std::ostringstream os;
            os << "TX  PSFCH (" << dur.str() << ") HARQ feedback to " << UeFromRnti(h.m_txRnti)
               << ": harqId=" << +h.m_harqProcessId << " " << (h.IsReceivedOk() ? "ACK" : "NACK");
            Log(ue, "PHY", "nr", os.str());
        }
    }
}

} // namespace

int
main(int argc, char* argv[])
{
    std::string castType = "unicast";
    bool enableSensing = false;
    bool harqEnabled = true;
    uint16_t rriMs = 100; // 0 -> dynamic grant
    uint16_t psfchPeriod = 4;
    uint16_t numerologyBwpSl = 2;
    uint16_t slSubchannelSize = 10; // RBs
    uint16_t mcs = 14;
    uint16_t t1 = 2;
    uint16_t t2 = 33;
    double interUeDistance = 20; // m
    uint32_t numPackets = 5;
    uint32_t traceFirst = 2; // number of first packets logged in detail
    uint32_t udpPacketSize = 200;
    DataRate dataRate("16kbps"); // 200 B every 100 ms
    double centralFrequencyBandSl = 5.89e9;
    uint16_t bandwidthBandSl = 400; // x100 kHz = 40 MHz
    double txPower = 23;

    CommandLine cmd(__FILE__);
    cmd.AddValue("castType", "unicast | groupcast | broadcast", castType);
    cmd.AddValue("enableSensing", "Mode 2: true=sensing-based, false=random selection", enableSensing);
    cmd.AddValue("harqEnabled", "Enable HARQ feedback over PSFCH", harqEnabled);
    cmd.AddValue("rri", "Resource reservation interval (ms); 0 = dynamic grant", rriMs);
    cmd.AddValue("psfchPeriod", "PSFCH period in slots: 0, 1, 2 or 4", psfchPeriod);
    cmd.AddValue("numerology", "Numerology of the sidelink BWP", numerologyBwpSl);
    cmd.AddValue("subchannelSize", "Subchannel size (RBs)", slSubchannelSize);
    cmd.AddValue("mcs", "Fixed MCS for PSSCH", mcs);
    cmd.AddValue("t1", "T1 (slots)", t1);
    cmd.AddValue("t2", "T2 (slots)", t2);
    cmd.AddValue("distance", "Inter-UE distance (m)", interUeDistance);
    cmd.AddValue("numPackets", "Number of application packets", numPackets);
    cmd.AddValue("traceFirst", "Number of first packets logged layer by layer", traceFirst);
    cmd.Parse(argc, argv);

    NS_ABORT_UNLESS(castType == "unicast" || castType == "groupcast" || castType == "broadcast");
    NS_ABORT_UNLESS(rriMs == 0 || rriMs == 100);

    Packet::EnablePrinting(); // needed to dissect headers when printing PDUs
    Packet::EnableChecking();
    Config::SetDefault("ns3::LteRlcUm::MaxTxBufferSize", UintegerValue(999999999));

    // ---------------- Timing ----------------
    Time bearerTime = Seconds(1.91);
    Time pktInterval = Seconds(udpPacketSize * 8.0 / dataRate.GetBitRate());
    Time simTime = bearerTime + pktInterval * (numPackets + 1) + MilliSeconds(100);
    g_traceStart = bearerTime;
    g_traceEnd = bearerTime + pktInterval * (traceFirst + 1) - MilliSeconds(1);

    // ---------------- Nodes & positions ----------------
    uint16_t ueNum = (castType == "unicast") ? 2 : 3;
    NodeContainer ues;
    ues.Create(ueNum);
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    auto pos = CreateObject<ListPositionAllocator>();
    pos->Add(Vector(0, 0, 1.5));
    pos->Add(Vector(interUeDistance, 0, 1.5));
    if (ueNum == 3)
        pos->Add(Vector(interUeDistance / 2, 0.866025 * interUeDistance, 1.5));
    mobility.SetPositionAllocator(pos);
    mobility.Install(ues);

    // ---------------- NR (MAC/PHY) ----------------
    auto epcHelper = CreateObject<NrPointToPointEpcHelper>();
    auto nrHelper = CreateObject<NrHelper>();
    nrHelper->SetEpcHelper(epcHelper);
    epcHelper->SetAttribute("S1uLinkDelay", TimeValue(MilliSeconds(0)));

    CcBwpCreator ccBwpCreator;
    CcBwpCreator::SimpleOperationBandConf bandConf(centralFrequencyBandSl,
                                                   bandwidthBandSl,
                                                   1,
                                                   BandwidthPartInfo::RMa_LoS);
    OperationBandInfo bandSl = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);
    Config::SetDefault("ns3::ThreeGppChannelModel::UpdatePeriod", TimeValue(MilliSeconds(100)));
    nrHelper->SetChannelConditionModelAttribute("UpdatePeriod", TimeValue(MilliSeconds(0)));
    nrHelper->SetPathlossAttribute("ShadowingEnabled", BooleanValue(false));
    nrHelper->InitializeOperationBand(&bandSl);
    BandwidthPartInfoPtrVector allBwps = CcBwpCreator::GetAllBwps({bandSl});

    nrHelper->SetUeAntennaAttribute("NumRows", UintegerValue(1));
    nrHelper->SetUeAntennaAttribute("NumColumns", UintegerValue(2));
    nrHelper->SetUeAntennaAttribute("AntennaElement",
                                    PointerValue(CreateObject<IsotropicAntennaModel>()));
    nrHelper->SetUePhyAttribute("TxPower", DoubleValue(txPower));

    // Sidelink MAC: Mode 2
    nrHelper->SetUeMacTypeId(NrSlUeMac::GetTypeId());
    nrHelper->SetUeMacAttribute("EnableSensing", BooleanValue(enableSensing));
    nrHelper->SetUeMacAttribute("T1", UintegerValue(t1));
    nrHelper->SetUeMacAttribute("T2", UintegerValue(t2));
    nrHelper->SetUeMacAttribute("ActivePoolId", UintegerValue(0));

    uint8_t slBwpId = 0;
    nrHelper->SetBwpManagerTypeId(TypeId::LookupByName("ns3::NrSlBwpManagerUe"));
    nrHelper->SetUeBwpManagerAlgorithmAttribute("GBR_MC_PUSH_TO_TALK", UintegerValue(slBwpId));
    std::set<uint8_t> bwpIds{slBwpId};

    NetDeviceContainer ueDevs = nrHelper->InstallUeDevice(ues, allBwps);
    for (auto it = ueDevs.Begin(); it != ueDevs.End(); ++it)
        DynamicCast<NrUeNetDevice>(*it)->UpdateConfig();

    // ---------------- Sidelink (glue between lte <-> nr) ----------------
    auto nrSlHelper = CreateObject<NrSlHelper>();
    nrSlHelper->SetEpcHelper(epcHelper);
    nrSlHelper->SetSlErrorModel("ns3::NrEesmIrT1");
    nrSlHelper->SetUeSlAmcAttribute("AmcModel", EnumValue(NrAmc::ErrorModel));
    nrSlHelper->SetNrSlSchedulerTypeId(NrSlUeMacSchedulerFixedMcs::GetTypeId());
    nrSlHelper->SetUeSlSchedulerAttribute("Mcs", UintegerValue(mcs));
    // Creates NrSlUeRrc (lte), wires the RRC<->BWPM<->MAC<->PHY SAPs, error model and AMC
    nrSlHelper->PrepareUeForSidelink(ueDevs, bwpIds);

    // Resource pool (SL-ResourcePool, TS 38.331)
    auto poolFactory = Create<NrSlCommResourcePoolFactory>();
    std::vector<std::bitset<1>> slBitmap = {1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 1, 1};
    poolFactory->SetSlTimeResources(slBitmap);
    poolFactory->SetSlSensingWindow(100);
    poolFactory->SetSlSelectionWindow(5);
    poolFactory->SetSlFreqResourcePscch(10);
    poolFactory->SetSlSubchannelSize(slSubchannelSize);
    poolFactory->SetSlMaxNumPerReserve(3);
    poolFactory->SetSlPsfchPeriod(psfchPeriod);
    poolFactory->SetSlMinTimeGapPsfch(3);
    std::list<uint16_t> rriList = {0, 100}; // ms
    poolFactory->SetSlResourceReservePeriodList(rriList);
    LteRrcSap::SlResourcePoolNr pool = poolFactory->CreatePool();

    LteRrcSap::SlResourcePoolConfigNr poolCfg;
    poolCfg.haveSlResourcePoolConfigNr = true;
    poolCfg.slResourcePoolId.id = 0;
    poolCfg.slResourcePool = pool;
    LteRrcSap::SlBwpPoolConfigCommonNr bwpPoolCfg;
    bwpPoolCfg.slTxPoolSelectedNormal[0] = poolCfg;

    LteRrcSap::Bwp bwp;
    bwp.numerology = numerologyBwpSl;
    bwp.symbolsPerSlots = 14;
    bwp.rbPerRbg = 1;
    bwp.bandwidth = bandwidthBandSl;
    LteRrcSap::SlBwpGeneric bwpGeneric;
    bwpGeneric.bwp = bwp;
    bwpGeneric.slLengthSymbols = LteRrcSap::GetSlLengthSymbolsEnum(14);
    bwpGeneric.slStartSymbol = LteRrcSap::GetSlStartSymbolEnum(0);
    LteRrcSap::SlBwpConfigCommonNr bwpCfg;
    bwpCfg.haveSlBwpGeneric = true;
    bwpCfg.slBwpGeneric = bwpGeneric;
    bwpCfg.haveSlBwpPoolConfigCommonNr = true;
    bwpCfg.slBwpPoolConfigCommonNr = bwpPoolCfg;
    LteRrcSap::SlFreqConfigCommonNr freqCfg;
    freqCfg.slBwpList[slBwpId] = bwpCfg;

    LteRrcSap::SlPreconfigGeneralNr general;
    general.slTddConfig.tddPattern = "DL|DL|DL|F|UL|UL|UL|UL|UL|UL|";
    LteRrcSap::SlUeSelectedConfig ueSelected; // Mode 2 = "UE selected"
    ueSelected.slProbResourceKeep = 0;
    LteRrcSap::SlPsschTxParameters psschParams;
    psschParams.slMaxTxTransNumPssch = 5;
    ueSelected.slPsschTxConfigList.slPsschTxParameters[0] = psschParams;

    LteRrcSap::SidelinkPreconfigNr preconfig; // SL-PreconfigurationNR (out of coverage)
    preconfig.slPreconfigGeneral = general;
    preconfig.slUeSelectedPreConfig = ueSelected;
    preconfig.slPreconfigFreqInfoList[0] = freqCfg;
    nrSlHelper->InstallNrSlPreConfiguration(ueDevs, preconfig);

    int64_t stream = 1;
    stream += nrHelper->AssignStreams(ueDevs, stream);
    stream += nrSlHelper->AssignStreams(ueDevs, stream);

    // ---------------- IP & sidelink bearers ----------------
    InternetStackHelper internet;
    internet.Install(ues);
    Ipv6InterfaceContainer ueIf = epcHelper->AssignUeIpv6Address(ueDevs);
    Ipv6StaticRoutingHelper routing;
    for (uint32_t u = 0; u < ues.GetN(); ++u)
    {
        routing.GetStaticRouting(ues.Get(u)->GetObject<Ipv6>())
            ->SetDefaultRoute(epcHelper->GetUeDefaultGatewayAddress6(), 1);
    }

    uint32_t groupDstL2Id = 224;
    Ipv6Address groupAddr("ff0e::1");
    uint16_t port = 8000;
    SidelinkInfo slInfo;
    slInfo.m_castType = castType == "unicast"     ? SidelinkInfo::CastType::Unicast
                        : castType == "groupcast" ? SidelinkInfo::CastType::Groupcast
                                                  : SidelinkInfo::CastType::Broadcast;
    slInfo.m_harqEnabled = harqEnabled;
    slInfo.m_pdb = Seconds(0);
    slInfo.m_dstL2Id = groupDstL2Id;
    slInfo.m_rri = MilliSeconds(rriMs);
    slInfo.m_dynamic = (rriMs == 0);

    Address remote;
    if (castType == "unicast")
    {
        remote = Inet6SocketAddress(ueIf.GetAddress(1, 1), port);
        auto tft =
            Create<LteSlTft>(LteSlTft::Direction::BIDIRECTIONAL, ueIf.GetAddress(1, 1), slInfo);
        nrSlHelper->ActivateNrSlBearer(bearerTime, ueDevs, tft);
    }
    else
    {
        remote = Inet6SocketAddress(groupAddr, port);
        NetDeviceContainer txDevs(ueDevs.Get(0));
        NetDeviceContainer rxDevs;
        rxDevs.Add(ueDevs.Get(1));
        rxDevs.Add(ueDevs.Get(2));
        nrSlHelper->ActivateNrSlBearer(
            bearerTime,
            txDevs,
            Create<LteSlTft>(LteSlTft::Direction::TRANSMIT, groupAddr, slInfo));
        nrSlHelper->ActivateNrSlBearer(
            bearerTime,
            rxDevs,
            Create<LteSlTft>(LteSlTft::Direction::RECEIVE, groupAddr, slInfo));
        for (uint32_t u = 0; u < ues.GetN(); ++u)
            ues.Get(u)->GetObject<Ipv6L3Protocol>()->AddMulticastAddress(groupAddr);
    }

    // ---------------- Applications ----------------
    OnOffHelper client("ns3::UdpSocketFactory", remote);
    client.SetAttribute("EnableSeqTsSizeHeader", BooleanValue(true));
    client.SetAttribute("MaxBytes", UintegerValue(numPackets * udpPacketSize));
    client.SetConstantRate(dataRate, udpPacketSize);
    ApplicationContainer clientApps = client.Install(ues.Get(0));
    clientApps.Start(bearerTime + MilliSeconds(1));
    clientApps.Stop(simTime);

    PacketSinkHelper sink("ns3::UdpSocketFactory", Inet6SocketAddress(Ipv6Address::GetAny(), port));
    sink.SetAttribute("EnableSeqTsSizeHeader", BooleanValue(true));
    NodeContainer sinkNodes;
    for (uint32_t u = 1; u < ues.GetN(); ++u)
        sinkNodes.Add(ues.Get(u));
    ApplicationContainer sinkApps = sink.Install(sinkNodes);
    sinkApps.Start(Seconds(1.0));

    // ---------------- Identifier maps ----------------
    for (uint32_t u = 0; u < ues.GetN(); ++u)
    {
        auto dev = DynamicCast<NrUeNetDevice>(ueDevs.Get(u));
        g_imsiToUe[dev->GetImsi()] = u;
        g_nodeToUe[ues.Get(u)->GetId()] = u;
        g_l2IdToUe[dev->GetImsi() & 0xFFFFFF] = u;
    }

    // ---------------- Trace hookups ----------------
    for (uint32_t u = 0; u < ues.GetN(); ++u)
    {
        uint32_t nid = ues.Get(u)->GetId();
        std::string dev = "/NodeList/" + std::to_string(nid) +
                          "/DeviceList/*/$ns3::NrUeNetDevice/ComponentCarrierMapUe/*/";
        std::string mac = dev + "NrUeMac/$ns3::NrSlUeMac/";
        std::string phy = dev + "NrUePhy/SpectrumPhy/";

        Config::ConnectWithoutContextFailSafe(
            "/NodeList/" + std::to_string(nid) + "/$ns3::Ipv6L3Protocol/Tx",
            MakeBoundCallback(&Ipv6Tx, u));
        Config::ConnectWithoutContextFailSafe(
            "/NodeList/" + std::to_string(nid) + "/$ns3::Ipv6L3Protocol/Rx",
            MakeBoundCallback(&Ipv6Rx, u));
        Config::ConnectWithoutContext(mac + "SensingAlgorithm", MakeBoundCallback(&SensingTrace, u));
        Config::ConnectWithoutContext(mac + "NrSlUeMacScheduler/GrantCreated",
                                      MakeBoundCallback(&GrantCreated, u));
        Config::ConnectWithoutContext(mac + "RxRlcPduWithTxRnti", MakeBoundCallback(&MacRxRlcPdu, u));
        Config::ConnectWithoutContext(mac + "NrSlUeMacHarq/RxHarqFeedback",
                                      MakeBoundCallback(&HarqRxFeedback, u));
        Config::ConnectWithoutContext(phy + "RxPscchTraceUe", MakeBoundCallback(&PscchRx, u));
        Config::ConnectWithoutContext(phy + "RxPsschTraceUe", MakeBoundCallback(&PsschRx, u));
    }
    Config::ConnectWithoutContext(
        "/NodeList/*/DeviceList/*/$ns3::NrUeNetDevice/ComponentCarrierMapUe/*/NrUeMac/"
        "$ns3::NrSlUeMac/SlPscchScheduling",
        MakeCallback(&PscchSched));
    Config::ConnectWithoutContext(
        "/NodeList/*/DeviceList/*/$ns3::NrUeNetDevice/ComponentCarrierMapUe/*/NrUeMac/"
        "$ns3::NrSlUeMac/SlPsschScheduling",
        MakeCallback(&PsschSched));
    Config::ConnectWithoutContext("/ChannelList/*/$ns3::SpectrumChannel/TxSigParams",
                                  MakeCallback(&ChannelTx));
    Config::ConnectWithoutContext("/NodeList/" + std::to_string(ues.Get(0)->GetId()) +
                                      "/ApplicationList/0/$ns3::OnOffApplication/TxWithSeqTsSize",
                                  MakeBoundCallback(&AppTx, 0u));
    for (uint32_t u = 1; u < ues.GetN(); ++u)
    {
        Config::ConnectWithoutContext("/NodeList/" + std::to_string(ues.Get(u)->GetId()) +
                                          "/ApplicationList/0/$ns3::PacketSink/RxWithSeqTsSize",
                                      MakeBoundCallback(&AppRx, u));
    }

    // ---------------- Print PC5 configuration ----------------
    double slotMs = 1.0 / (1 << numerologyBwpSl);
    std::cout << "==================== NR SIDELINK (PC5) - MODE 2 ====================\n"
              << "Scenario      : " << ueNum << " UEs out of coverage (no gNB), cast=" << castType
              << ", inter-UE distance " << interUeDistance << " m\n"
              << "Resource alloc: Mode 2 (UE-selected) - "
              << (enableSensing ? "SENSING-based (TS 38.214 Sec. 8.1.4)" : "RANDOM (no sensing)")
              << ", grant " << (rriMs ? "SPS RRI=" + std::to_string(rriMs) + "ms" : "DYNAMIC")
              << ", HARQ "
              << (harqEnabled ? "on (PSFCH every " + std::to_string(psfchPeriod) + " slots)"
                              : "off")
              << "\n"
              << "SL BWP        : f=" << centralFrequencyBandSl / 1e9 << " GHz, BW="
              << bandwidthBandSl / 10.0 << " MHz, numerology mu=" << numerologyBwpSl << " (SCS "
              << 15 * (1 << numerologyBwpSl) << " kHz, slot " << slotMs << " ms)\n"
              << "Resource pool : slot bitmap {111111000111}, subchannel=" << slSubchannelSize
              << " RBs, PSCCH=10 RBs x 1 sym (sym 0), PSSCH on remaining syms, T1=" << t1
              << " T2=" << t2 << " slots, MCS=" << mcs << "\n"
              << "Identifiers   :";
    for (uint32_t u = 0; u < ues.GetN(); ++u)
    {
        auto dev = DynamicCast<NrUeNetDevice>(ueDevs.Get(u));
        std::cout << " " << Ue(u) << "(IMSI " << dev->GetImsi() << ", srcL2Id "
                  << (dev->GetImsi() & 0xFFFFFF) << ")";
    }
    std::cout << (castType == "unicast" ? "" : ", group dstL2Id=" + std::to_string(groupDstL2Id))
              << "\nProtocol stack: APP/UDP/IPv6 [internet] -> NAS/RRC/PDCP/RLC [lte] -> "
                 "MAC/PHY [nr] -> PC5 channel\n"
              << "Detailed log  : first " << traceFirst << " packet(s) ("
              << g_traceStart.GetSeconds() << "s - " << g_traceEnd.GetSeconds() << "s)\n"
              << "=====================================================================\n"
              << "      time  UE   layer [module]  event\n";

    Simulator::Stop(simTime);
    Simulator::Run();

    std::cout << "\n==================== SUMMARY ====================\n"
              << "App packets   : TX " << g_txPkts << ", RX " << g_rxPkts << " (PRR "
              << std::setprecision(1)
              << (g_txPkts ? 100.0 * g_rxPkts / (g_txPkts * (ueNum - 1)) : 0) << "%)\n"
              << "PSSCH         : " << g_psschTx << " transmissions (incl. retx), RX OK "
              << g_psschRxOk << ", corrupted " << g_psschRxErr << "\n"
              << "HARQ (PSFCH)  : ACK " << g_harqAck << ", NACK " << g_harqNack << "\n"
              << "E2E delay     : " << std::setprecision(1)
              << (g_rxPkts ? g_delaySumUs / g_rxPkts : 0) << " us (average)\n";

    Simulator::Destroy();
    return 0;
}
