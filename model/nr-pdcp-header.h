// Copyright (c) 2011 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only
//
// Author: Manuel Requena <manuel.requena@cttc.es>

#ifndef NR_PDCP_HEADER_H
#define NR_PDCP_HEADER_H

#include "ns3/header.h"
#include "ns3/nr-export.h"

#include <list>

namespace ns3
{

/**
 * @ingroup nr
 * @brief The packet header for the Packet Data Convergence Protocol (PDCP) packets
 *
 * This class has fields corresponding to those in an PDCP header as well as
 * methods for serialization to and deserialization from a byte buffer.
 * It follows the PDCP Data PDU of a DRB of 3GPP TS 38.323 (clauses 6.2.2.2 and 6.2.2.3): the D/C
 * bit, the reserved bits and a SN of 12 bits (2 bytes) or 18 bits (3 bytes). The SN length must
 * be set before deserializing. The MAC-I of the SRBs (clause 6.3.4) is not modeled.
 */
class NR_EXPORT NrPdcpHeader : public Header
{
  public:
    /**
     * @brief Constructor
     *
     * Creates a null header
     */
    NrPdcpHeader();
    ~NrPdcpHeader() override;

    /**
     * @brief Set DC bit
     *
     * @param dcBit DC bit to set
     */
    void SetDcBit(uint8_t dcBit);
    /**
     * @brief Set sequence number
     *
     * @param sequenceNumber sequence number
     */
    void SetSequenceNumber(uint32_t sequenceNumber);

    /**
     * @brief Set the length of the SN, which sets the size of the header
     *
     * @param bits 12 or 18
     */
    void SetSnLength(uint8_t bits);

    /**
     * @brief Get the length of the SN
     *
     * @returns 12 or 18
     */
    uint8_t GetSnLength() const;

    /**
     * @brief Get DC bit
     *
     * @returns DC bit
     */
    uint8_t GetDcBit() const;
    /**
     * @brief Get sequence number
     *
     * @returns sequence number
     */
    uint32_t GetSequenceNumber() const;

    /// DcBit_t typedef
    enum
    {
        CONTROL_PDU = 0,
        DATA_PDU = 1
    } DcBit_t; ///< DcBit_t typedef

    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    TypeId GetInstanceTypeId() const override;
    void Print(std::ostream& os) const override;
    uint32_t GetSerializedSize() const override;
    void Serialize(Buffer::Iterator start) const override;
    uint32_t Deserialize(Buffer::Iterator start) override;

  private:
    uint8_t m_dcBit;           ///< the DC bit
    uint32_t m_sequenceNumber; ///< the sequence number
    uint8_t m_snLength{12};    ///< the length of the SN, in bits
};

} // namespace ns3

#endif // NR_PDCP_HEADER_H
