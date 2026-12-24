/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not, see
 * <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

#ifndef LENGTH_JUDGMENT_H
#define LENGTH_JUDGMENT_H

#include <cstdlib>

#include <core/minoptmax.h>
#include <math/util.h>

/**
 * DRC's verdicts on a net's length and on a skew, in one place so that the routing line says what DRC will say (#519).
 * The values are lengths in internal units, or delays where the rule is in the time domain.
 */

/// Where a net's length stands against a length rule's limits
enum class LENGTH_JUDGMENT
{
    SHORT,    ///< below the minimum
    IN_RANGE, ///< within the limits, or there are none
    LONG      ///< above the maximum
};

/// As DRC's length check judges it: below the minimum is short, and only otherwise above the maximum is long
inline LENGTH_JUDGMENT JudgeLength( const MINOPTMAX<int>& aLimits, double aValue )
{
    if( aLimits.HasMin() && aValue < aLimits.Min() )
        return LENGTH_JUDGMENT::SHORT;

    if( aLimits.HasMax() && aValue > aLimits.Max() )
        return LENGTH_JUDGMENT::LONG;

    return LENGTH_JUDGMENT::IN_RANGE;
}

/// A net's skew as DRC's skew check computes it: its length less the longest of its group, rounded
inline int SkewAgainstLongest( double aValue, double aLongest )
{
    return KiROUND( aValue - aLongest );
}

/// Where a skew stands against a skew rule's limits
enum class SKEW_JUDGMENT
{
    TOO_SMALL, ///< below the minimum, which the group's longest net is never held to
    IN_RANGE,
    TOO_LARGE ///< above the maximum
};

/**
 * As DRC's skew check judges it: over the maximum is too large, and only otherwise under the minimum too small.
 *
 * @param aIsLongest the net is the group's longest, its reference, which is compared with itself.
 */
inline SKEW_JUDGMENT JudgeSkew( const MINOPTMAX<int>& aLimits, int aSkew, bool aIsLongest )
{
    if( aLimits.HasMax() && std::abs( aSkew ) > aLimits.Max() )
        return SKEW_JUDGMENT::TOO_LARGE;

    if( aLimits.HasMin() && !aIsLongest && std::abs( aSkew ) < aLimits.Min() )
        return SKEW_JUDGMENT::TOO_SMALL;

    return SKEW_JUDGMENT::IN_RANGE;
}

#endif // LENGTH_JUDGMENT_H
