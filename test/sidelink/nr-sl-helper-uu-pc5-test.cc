// SPDX-FileCopyrightText: NIST contributions are not subject to US copyright
//
// SPDX-License-Identifier: NIST-Software

/**
 * @file nr-sl-helper-uu-pc5-test.cc
 * @ingroup test
 *
 * Test that NrSlHelper::InstallUuPc5UeDevice() installs Uu and PC5 MAC, PHY
 * and spectrum PHY types on the intended bandwidth parts, and that the
 * SetUu...Attribute() and SetPc5...Attribute() settings reach only their own
 * bandwidth parts.
 */

#include "ns3/antenna-module.h"
#include "ns3/core-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/nr-module.h"
#include "ns3/spectrum-module.h"
#include "ns3/test.h"

using namespace ns3;

/**
 * @ingroup nr-test
 *
 * Install one UE with a Uu bandwidth part (index 0) and a PC5 bandwidth part
 * (index 1) and check the installed types and a MAC attribute set per interface.
 */
class NrSlHelperUuPc5TestCase : public TestCase
{
  public:
    NrSlHelperUuPc5TestCase();

  private:
    void DoRun() override;
};

NrSlHelperUuPc5TestCase::NrSlHelperUuPc5TestCase()
    : TestCase("Uu and PC5 bandwidth parts on one UE")
{
}

void
NrSlHelperUuPc5TestCase::DoRun()
{
    const double uuFrequency = 3.5e9;
    const double pc5Frequency = 5.89e9;
    const double bandwidth = 20e6;
    const uint32_t uuHarqProcesses = 7;
    const uint32_t pc5HarqProcesses = 5;

    NodeContainer ueNodes;
    ueNodes.Create(1);
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(ueNodes);

    auto channel = CreateObject<SingleModelSpectrumChannel>();
    std::vector<BandwidthPartInfoPtr> bwps;
    for (auto frequency : {uuFrequency, pc5Frequency})
    {
        auto bwpInfo = std::make_unique<BandwidthPartInfo>();
        bwpInfo->m_bwpId = bwps.size();
        bwpInfo->m_centralFrequency = frequency;
        bwpInfo->m_lowerFrequency = frequency - bandwidth / 2;
        bwpInfo->m_higherFrequency = frequency + bandwidth / 2;
        bwpInfo->SetChannel(channel);
        bwps.push_back(std::move(bwpInfo));
    }
    BandwidthPartInfoPtrVector allBwps(bwps.begin(), bwps.end());

    auto nrSlHelper = CreateObject<NrSlHelper>();
    nrSlHelper->SetUeAntennaAttribute("NumRows", UintegerValue(1));
    nrSlHelper->SetUeAntennaAttribute("NumColumns", UintegerValue(1));
    nrSlHelper->SetUeAntennaAttribute("AntennaElement",
                                      PointerValue(CreateObject<IsotropicAntennaModel>()));
    nrSlHelper->SetUuMacAttribute("NumHarqProcess", UintegerValue(uuHarqProcesses));
    nrSlHelper->SetPc5MacAttribute("NumHarqProcess", UintegerValue(pc5HarqProcesses));

    const uint8_t uuBwpId = 0;
    const uint8_t pc5BwpId = 1;
    NetDeviceContainer devs = nrSlHelper->InstallUuPc5UeDevice(ueNodes, allBwps, {pc5BwpId});
    auto ueDev = devs.Get(0)->GetObject<NrUeNetDevice>();
    NS_TEST_ASSERT_MSG_NE(ueDev, nullptr, "NrUeNetDevice not installed");

    auto uuMac = ueDev->GetMac(uuBwpId);
    auto uuPhy = ueDev->GetPhy(uuBwpId);
    NS_TEST_EXPECT_MSG_EQ(uuMac->GetInstanceTypeId(), NrUeMac::GetTypeId(), "Uu MAC type");
    NS_TEST_EXPECT_MSG_EQ(uuPhy->GetInstanceTypeId(), NrUePhy::GetTypeId(), "Uu PHY type");
    NS_TEST_EXPECT_MSG_EQ(uuPhy->GetSpectrumPhy()->GetInstanceTypeId(),
                          NrSpectrumPhy::GetTypeId(),
                          "Uu spectrum PHY type");

    auto pc5Mac = ueDev->GetMac(pc5BwpId);
    auto pc5Phy = ueDev->GetPhy(pc5BwpId);
    NS_TEST_EXPECT_MSG_EQ(pc5Mac->GetInstanceTypeId(), NrSlUeMac::GetTypeId(), "PC5 MAC type");
    NS_TEST_EXPECT_MSG_EQ(pc5Phy->GetInstanceTypeId(), NrSlUePhy::GetTypeId(), "PC5 PHY type");
    NS_TEST_EXPECT_MSG_EQ(pc5Phy->GetSpectrumPhy()->GetInstanceTypeId(),
                          NrSlSpectrumPhy::GetTypeId(),
                          "PC5 spectrum PHY type");

    UintegerValue harqProcesses;
    uuMac->GetAttribute("NumHarqProcess", harqProcesses);
    NS_TEST_EXPECT_MSG_EQ(harqProcesses.Get(), uuHarqProcesses, "Uu MAC attribute");
    pc5Mac->GetAttribute("NumHarqProcess", harqProcesses);
    NS_TEST_EXPECT_MSG_EQ(harqProcesses.Get(), pc5HarqProcesses, "PC5 MAC attribute");

    Simulator::Destroy();
}

/**
 * @ingroup nr-test
 *
 * Test suite for NrSlHelper installation of UEs with Uu and PC5 bandwidth parts
 */
class NrSlHelperUuPc5TestSuite : public TestSuite
{
  public:
    NrSlHelperUuPc5TestSuite();
};

NrSlHelperUuPc5TestSuite::NrSlHelperUuPc5TestSuite()
    : TestSuite("nr-sl-helper-uu-pc5", Type::UNIT)
{
    AddTestCase(new NrSlHelperUuPc5TestCase, TestCase::Duration::QUICK);
}

/// Static variable for test initialization
static NrSlHelperUuPc5TestSuite g_nrSlHelperUuPc5TestSuite;
