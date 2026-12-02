// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup test
 * @file nr-test-earth-blockage.cc
 *
 * @brief Test suite `nr-earth-blockage`: NrEarthBlockageFilter blocks the links whose line of
 * sight passes through the Earth and the ones to a non-terrestrial node below the minimum
 * elevation angle, and NrHelper::EnableDormantCells() keeps dormant the gNBs whose link to
 * every UE is blocked.
 */

#include "ns3/core-module.h"
#include "ns3/geocentric-constant-position-mobility-model.h"
#include "ns3/geographic-positions.h"
#include "ns3/isotropic-antenna-model.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/nr-module.h"

using namespace ns3;

namespace
{
/// Altitude of the satellites of the tests (m)
constexpr double SATELLITE_ALTITUDE = 600e3;
} // namespace

/**
 * @ingroup nr-test
 *
 * @brief Links between positions around a spherical Earth, blocked or not.
 */
class NrEarthBlockageFilterTestCase : public TestCase
{
  public:
    NrEarthBlockageFilterTestCase();

  private:
    void DoRun() override;

    /**
     * Get a position seen from the point of the surface on the x axis.
     *
     * @param elevation the elevation angle of the position, in degrees
     * @param distance the distance to the position, in m
     * @return the position, in Earth-centred coordinates
     */
    static Vector SeenFromSurface(double elevation, double distance);
};

NrEarthBlockageFilterTestCase::NrEarthBlockageFilterTestCase()
    : TestCase("Links blocked by the Earth or below the minimum elevation")
{
}

Vector
NrEarthBlockageFilterTestCase::SeenFromSurface(double elevation, double distance)
{
    const double radians = DegreesToRadians(elevation);
    return Vector(GeographicPositions::EARTH_SPHERE_RADIUS + distance * std::sin(radians),
                  distance * std::cos(radians),
                  0);
}

void
NrEarthBlockageFilterTestCase::DoRun()
{
    const double radius = GeographicPositions::EARTH_SPHERE_RADIUS;
    Ptr<NrEarthBlockageFilter> filter = CreateObject<NrEarthBlockageFilter>();
    const Vector ground(radius, 0, 0);

    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(ground, Vector(radius + SATELLITE_ALTITUDE, 0, 0)),
                          false,
                          "a satellite at the zenith is blocked");
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(Vector(radius + SATELLITE_ALTITUDE, 0, 0), ground),
                          false,
                          "the link depends on the order of its ends");
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(ground, Vector(-radius - SATELLITE_ALTITUDE, 0, 0)),
                          true,
                          "a satellite on the other side of the Earth is not blocked");

    // The minimum elevation is 10 degrees by default
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(ground, SeenFromSurface(15, 1000e3)),
                          false,
                          "a satellite above the minimum elevation is blocked");
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(ground, SeenFromSurface(5, 1000e3)),
                          true,
                          "a satellite below the minimum elevation is not blocked");
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(SeenFromSurface(5, 1000e3), ground),
                          true,
                          "the minimum elevation depends on the order of the ends");

    // Terrestrial nodes see each other near the horizon: the minimum
    // elevation does not apply to them, only the curvature of the Earth
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(ground, SeenFromSurface(0.1, 20e3)),
                          false,
                          "a terrestrial node 20 km away is blocked");
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(ground, SeenFromSurface(-0.9, 200e3)),
                          true,
                          "a terrestrial node 200 km away, behind the horizon, is not blocked");

    filter->SetAttribute("MinElevation", DoubleValue(0));
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(ground, SeenFromSurface(5, 1000e3)),
                          false,
                          "a satellite above a minimum elevation of 0 degrees is blocked");
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(ground, Vector(-radius - SATELLITE_ALTITUDE, 0, 0)),
                          true,
                          "without a minimum elevation, the Earth does not block");

    // Geographic positions are converted to Earth-centred ones
    auto ue = CreateObject<GeocentricConstantPositionMobilityModel>();
    ue->SetGeographicPosition(Vector(0, 0, 0));
    auto satellite = CreateObject<GeocentricConstantPositionMobilityModel>();
    satellite->SetGeographicPosition(Vector(0, 0, SATELLITE_ALTITUDE));
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(ue, satellite), false, "a satellite above is blocked");
    satellite->SetGeographicPosition(Vector(0, 180, SATELLITE_ALTITUDE));
    NS_TEST_EXPECT_MSG_EQ(filter->IsBlocked(ue, satellite),
                          true,
                          "a satellite at the antipodes is not blocked");
}

/**
 * @ingroup nr-test
 *
 * @brief Two satellite gNBs at the antipodes of each other and a UE below one, then moved
 * below the other: only the gNB above the UE is awake.
 */
class NrDormantCellsTestCase : public TestCase
{
  public:
    NrDormantCellsTestCase();

  private:
    void DoRun() override;

    /**
     * Check which of the two gNBs is dormant.
     *
     * @param awakeIndex the index of the gNB expected to be awake
     */
    void CheckAwake(uint32_t awakeIndex);

    NetDeviceContainer m_gnbDevices; ///< the gNB devices
};

NrDormantCellsTestCase::NrDormantCellsTestCase()
    : TestCase("gNBs below the horizon of every UE are dormant")
{
}

void
NrDormantCellsTestCase::CheckAwake(uint32_t awakeIndex)
{
    for (uint32_t i = 0; i < m_gnbDevices.GetN(); ++i)
    {
        NS_TEST_EXPECT_MSG_EQ(NrHelper::GetGnbPhy(m_gnbDevices.Get(i), 0)->IsDormant(),
                              i != awakeIndex,
                              "unexpected state of gNB " << i << " at "
                                                         << Simulator::Now().As(Time::MS));
    }
}

void
NrDormantCellsTestCase::DoRun()
{
    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    nrHelper->SetUeAntennaTypeId(IsotropicAntennaModel::GetTypeId().GetName());
    nrHelper->SetGnbAntennaTypeId(IsotropicAntennaModel::GetTypeId().GetName());
    Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>();
    channelHelper->SetAttribute(
        "AddFilters",
        UintegerValue(NrChannelHelper::CSIRS | NrChannelHelper::EARTH_BLOCKAGE));
    channelHelper->ConfigurePropagationFactory(FriisPropagationLossModel::GetTypeId());

    NodeContainer gnbNodes;
    gnbNodes.Create(2);
    NodeContainer ueNodes;
    ueNodes.Create(1);
    const std::array<double, 2> longitudes{0, 180};
    for (uint32_t i = 0; i < 2; ++i)
    {
        auto mobility = CreateObject<GeocentricConstantPositionMobilityModel>();
        mobility->SetGeographicPosition(Vector(0, longitudes[i], SATELLITE_ALTITUDE));
        gnbNodes.Get(i)->AggregateObject(mobility);
    }
    auto ueMobility = CreateObject<GeocentricConstantPositionMobilityModel>();
    ueMobility->SetGeographicPosition(Vector(0, longitudes[0], 0));
    ueNodes.Get(0)->AggregateObject(ueMobility);

    CcBwpCreator ccBwpCreator;
    CcBwpCreator::SimpleOperationBandConf bandConf(2e9, 10e6, static_cast<uint8_t>(1));
    OperationBandInfo band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);
    channelHelper->AssignChannelsToBands({band});
    BandwidthPartInfoPtrVector allBwps = CcBwpCreator::GetAllBwps({band});
    m_gnbDevices = nrHelper->InstallGnbDevice(gnbNodes, allBwps);
    NetDeviceContainer ueDevices = nrHelper->InstallUeDevice(ueNodes, allBwps);

    bool filterInstalled = false;
    auto channel =
        NrHelper::GetGnbPhy(m_gnbDevices.Get(0), 0)->GetSpectrumPhy()->GetSpectrumChannel();
    for (Ptr<const SpectrumTransmitFilter> filter = channel->GetSpectrumTransmitFilter(); filter;
         filter = filter->GetNext())
    {
        filterInstalled = filterInstalled || DynamicCast<const NrEarthBlockageFilter>(filter);
    }
    NS_TEST_ASSERT_MSG_EQ(filterInstalled,
                          true,
                          "no NrEarthBlockageFilter on the spectrum channel");

    nrHelper->EnableDormantCells(m_gnbDevices, ueDevices, MilliSeconds(100));

    Simulator::Schedule(MilliSeconds(50), &NrDormantCellsTestCase::CheckAwake, this, 0);
    Simulator::Schedule(MilliSeconds(150),
                        &GeocentricConstantPositionMobilityModel::SetGeographicPosition,
                        ueMobility,
                        Vector(0, longitudes[1], 0));
    // Not before the update at 200 ms
    Simulator::Schedule(MilliSeconds(190), &NrDormantCellsTestCase::CheckAwake, this, 0);
    Simulator::Schedule(MilliSeconds(250), &NrDormantCellsTestCase::CheckAwake, this, 1);

    Simulator::Stop(MilliSeconds(300));
    Simulator::Run();
    m_gnbDevices = NetDeviceContainer();
    Simulator::Destroy();
}

/**
 * @ingroup nr-test
 *
 * @brief Test suite of the Earth blockage filter and of the dormant gNBs that follow it.
 */
class NrEarthBlockageTestSuite : public TestSuite
{
  public:
    NrEarthBlockageTestSuite();
};

NrEarthBlockageTestSuite::NrEarthBlockageTestSuite()
    : TestSuite("nr-earth-blockage", Type::UNIT)
{
    AddTestCase(new NrEarthBlockageFilterTestCase(), Duration::QUICK);
    AddTestCase(new NrDormantCellsTestCase(), Duration::QUICK);
}

/**
 * @ingroup nr-test
 * Static variable for test initialization.
 */
static NrEarthBlockageTestSuite g_nrEarthBlockageTestSuiteInstance;
