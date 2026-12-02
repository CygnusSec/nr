// Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @file
 * @ingroup utils
 * Shift the automatically assigned random variable streams of ns-3.
 *
 * This file is not part of the nr library. When nr is configured with
 * -DNR_RANDOM_STREAM_RESILIENCE=ON, it is linked as the first object of the
 * ns-3 core library, which is then linked with --allow-multiple-definition,
 * so that the definitions below replace the ones of rng-seed-manager.cc
 * without touching any ns-3 source or header (and therefore without
 * invalidating the compilation cache).
 *
 * Automatic stream indices then start at an offset instead of at zero, also
 * after every reset done by the test runner or by the tests themselves, which
 * is what happens to existing streams when a model starts creating a new
 * random variable before them. Random variables with an assigned stream are
 * not affected, so a test or example whose results change with the offset
 * relies on a random variable that has no stream assigned.
 *
 * The offset is 1 by default and can be set at run time with the
 * NR_RANDOM_STREAM_SHIFT environment variable (0 restores the ns-3
 * behavior). Setting NR_RANDOM_STREAM_SHIFT_VERBOSE makes the first use
 * print the offset to the standard error.
 */

#include "ns3/rng-seed-manager.h"

#include <cstdlib>
#include <iostream>

namespace
{

/**
 * Get the offset applied to the automatically assigned stream indices.
 *
 * @return The offset.
 */
uint64_t
GetStreamShift()
{
    static const uint64_t shift = [] {
        const char* value = std::getenv("NR_RANDOM_STREAM_SHIFT");
        uint64_t result = value ? std::strtoull(value, nullptr, 10) : 1;
        if (std::getenv("NR_RANDOM_STREAM_SHIFT_VERBOSE"))
        {
            std::cerr << "random-stream-shifter: automatic streams shifted by " << result
                      << std::endl;
        }
        return result;
    }();
    return shift;
}

/**
 * Get the counter of automatically assigned stream indices.
 *
 * @return The next stream index to assign.
 */
uint64_t&
NextStreamIndex()
{
    static uint64_t next = GetStreamShift();
    return next;
}

} // namespace

namespace ns3
{

uint64_t
RngSeedManager::GetNextStreamIndex()
{
    return NextStreamIndex()++;
}

void
RngSeedManager::ResetNextStreamIndex()
{
    NextStreamIndex() = GetStreamShift();
}

} // namespace ns3
