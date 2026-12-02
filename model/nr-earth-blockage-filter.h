// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

#ifndef NR_EARTH_BLOCKAGE_FILTER_H
#define NR_EARTH_BLOCKAGE_FILTER_H

#include "ns3/nr-export.h"
#include "ns3/spectrum-transmit-filter.h"
#include "ns3/vector.h"

namespace ns3
{

class MobilityModel;

/**
 * Spectrum transmit filter for non-terrestrial networks that discards the
 * signals of the links the Earth blocks, so that the spectrum channel does
 * not compute their propagation loss and channel matrices.
 *
 * The Earth is a sphere centred at the origin. A link is blocked when its
 * line of sight passes through the sphere, or when one of its ends is
 * non-terrestrial (above the `NonTerrestrialAltitude`) and is seen from the
 * other end below the `MinElevation` angle.
 *
 * Positions are Earth-centred: they are taken from
 * GeocentricConstantPositionMobilityModel::GetGeocentricPosition() when the
 * mobility model provides it, and from MobilityModel::GetPosition() otherwise.
 *
 * @see NrHelper::EnableDormantCells
 */
class NR_EXPORT NrEarthBlockageFilter : public SpectrumTransmitFilter
{
  public:
    NrEarthBlockageFilter();

    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * @brief Whether the Earth blocks the link between two positions.
     *
     * @param a one end of the link, in Earth-centred coordinates
     * @param b the other end of the link, in Earth-centred coordinates
     * @return true if the line of sight passes through the Earth, or if the
     * higher end is non-terrestrial and below the minimum elevation angle of
     * the lower end
     */
    bool IsBlocked(const Vector& a, const Vector& b) const;

    /**
     * @brief Whether the Earth blocks the link between two nodes.
     *
     * @param a the mobility model of one end of the link
     * @param b the mobility model of the other end of the link
     * @return true if the link is blocked, see IsBlocked(const Vector&, const Vector&) const
     */
    bool IsBlocked(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const;

    /**
     * @brief Ignore the signal being received if the Earth blocks the link
     * between its transmitter and the receiver.
     *
     * @param params the parameters of the signal being received
     * @param receiverPhy the SpectrumPhy of the receiver
     * @return whether the signal being received should be ignored
     */
    bool DoFilter(Ptr<const SpectrumSignalParameters> params,
                  Ptr<const SpectrumPhy> receiverPhy) override;

  protected:
    int64_t DoAssignStreams(int64_t stream) override;

  private:
    /**
     * @brief Get the position of a node in Earth-centred coordinates.
     *
     * @param mobility the mobility model of the node
     * @return the position in Earth-centred coordinates
     */
    static Vector GetEarthCentredPosition(Ptr<const MobilityModel> mobility);

    double m_earthRadius;            ///< Radius of the Earth sphere (m)
    double m_tolerance;              ///< Depth below the surface a line of sight may reach (m)
    double m_minElevation;           ///< Minimum elevation angle of a non-terrestrial end (degrees)
    double m_nonTerrestrialAltitude; ///< Altitude above which a node is non-terrestrial (m)
};

} // namespace ns3

#endif /* NR_EARTH_BLOCKAGE_FILTER_H */
