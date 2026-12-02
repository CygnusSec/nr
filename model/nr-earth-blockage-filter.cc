// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#include "nr-earth-blockage-filter.h"

#include "ns3/angles.h"
#include "ns3/double.h"
#include "ns3/geocentric-constant-position-mobility-model.h"
#include "ns3/geographic-positions.h"
#include "ns3/log.h"
#include "ns3/spectrum-phy.h"
#include "ns3/spectrum-signal-parameters.h"

#include <algorithm>
#include <cmath>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("NrEarthBlockageFilter");

NS_OBJECT_ENSURE_REGISTERED(NrEarthBlockageFilter);

NrEarthBlockageFilter::NrEarthBlockageFilter()
{
    NS_LOG_FUNCTION(this);
}

TypeId
NrEarthBlockageFilter::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::NrEarthBlockageFilter")
            .SetParent<SpectrumTransmitFilter>()
            .AddConstructor<NrEarthBlockageFilter>()
            .AddAttribute("EarthRadius",
                          "Radius of the spherical Earth (m). The default is the mean radius "
                          "of GeographicPositions::EARTH_SPHERE_RADIUS.",
                          DoubleValue(GeographicPositions::EARTH_SPHERE_RADIUS),
                          MakeDoubleAccessor(&NrEarthBlockageFilter::m_earthRadius),
                          MakeDoubleChecker<double>(0))
            .AddAttribute("Tolerance",
                          "How deep below the surface of the sphere a line of sight may pass "
                          "and still be kept (m), so that the links between terrestrial nodes "
                          "a few tens of km apart are not blocked. The default is a modelling "
                          "choice, not a 3GPP value: it is the depth reached by the line of "
                          "sight of two nodes on the surface about 70 km apart.",
                          DoubleValue(100.0),
                          MakeDoubleAccessor(&NrEarthBlockageFilter::m_tolerance),
                          MakeDoubleChecker<double>(0))
            .AddAttribute("MinElevation",
                          "Minimum elevation angle (degrees) of a non-terrestrial node, seen "
                          "from the other end of the link, below which the link is blocked. "
                          "The default is the minimum elevation of the service link in "
                          "3GPP TR 38.821, Table 4.2-2.",
                          DoubleValue(10.0),
                          MakeDoubleAccessor(&NrEarthBlockageFilter::m_minElevation),
                          MakeDoubleChecker<double>(0, 90))
            .AddAttribute("NonTerrestrialAltitude",
                          "Altitude above the surface of the sphere (m) from which a node is "
                          "non-terrestrial, and the minimum elevation angle applies to it. "
                          "The default is the lowest altitude of the NTN platforms of "
                          "3GPP TR 38.821, Table 4.1-1 (UAS platforms, from 8 km).",
                          DoubleValue(8000.0),
                          MakeDoubleAccessor(&NrEarthBlockageFilter::m_nonTerrestrialAltitude),
                          MakeDoubleChecker<double>(0));
    return tid;
}

Vector
NrEarthBlockageFilter::GetEarthCentredPosition(Ptr<const MobilityModel> mobility)
{
    auto geocentric = DynamicCast<const GeocentricConstantPositionMobilityModel>(mobility);
    return geocentric ? geocentric->GetGeocentricPosition() : mobility->GetPosition();
}

bool
NrEarthBlockageFilter::IsBlocked(const Vector& a, const Vector& b) const
{
    // The point of the segment from a to b closest to the centre of the Earth
    const Vector ab = b - a;
    const double lengthSquared = ab * ab;
    const double t = lengthSquared > 0 ? std::clamp(-(a * ab) / lengthSquared, 0.0, 1.0) : 0.0;
    const Vector closest = a + ab * t;
    if (closest.GetLength() < m_earthRadius - m_tolerance)
    {
        return true;
    }

    const bool aIsLower = a.GetLength() < b.GetLength();
    const Vector& lower = aIsLower ? a : b;
    const Vector& higher = aIsLower ? b : a;
    if (higher.GetLength() < m_earthRadius + m_nonTerrestrialAltitude)
    {
        return false;
    }
    const Vector toHigher = higher - lower;
    const double norm = lower.GetLength() * toHigher.GetLength();
    if (norm == 0)
    {
        return false;
    }
    // The local vertical of the lower end points away from the centre of the Earth
    const double sinElevation = std::clamp((lower * toHigher) / norm, -1.0, 1.0);
    return RadiansToDegrees(std::asin(sinElevation)) < m_minElevation;
}

bool
NrEarthBlockageFilter::IsBlocked(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const
{
    return IsBlocked(GetEarthCentredPosition(a), GetEarthCentredPosition(b));
}

bool
NrEarthBlockageFilter::DoFilter(Ptr<const SpectrumSignalParameters> params,
                                Ptr<const SpectrumPhy> receiverPhy)
{
    NS_LOG_FUNCTION(this << params << receiverPhy);

    auto txMobility = params->txPhy->GetMobility();
    auto rxMobility = receiverPhy->GetMobility();
    if (!txMobility || !rxMobility)
    {
        return false;
    }
    return IsBlocked(txMobility, rxMobility);
}

int64_t
NrEarthBlockageFilter::DoAssignStreams(int64_t stream)
{
    return 0;
}

} // namespace ns3
