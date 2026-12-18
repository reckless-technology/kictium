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

#include "live_highlight_ramp.h"

#include <algorithm>
#include <cmath>


namespace
{
double linearized( double aChannel )
{
    return aChannel <= 0.04045 ? aChannel / 12.92 : std::pow( ( aChannel + 0.055 ) / 1.055, 2.4 );
}


double luminanceOf( const KIGFX::COLOR4D& aColor )
{
    return 0.2126 * linearized( aColor.r ) + 0.7152 * linearized( aColor.g ) + 0.0722 * linearized( aColor.b );
}
} // namespace


double LIVE_HIGHLIGHT_RAMP::Progress( int64_t aNowMilliseconds ) const
{
    const int64_t elapsed = std::max<int64_t>( aNowMilliseconds - m_startMilliseconds, 0 );
    const double  duration = static_cast<double>( m_isTargetOn ? RAMP_IN_MILLISECONDS : RAMP_OUT_MILLISECONDS );
    const double  moved = static_cast<double>( elapsed ) / duration;

    return std::clamp( m_isTargetOn ? m_startProgress + moved : m_startProgress - moved, 0.0, 1.0 );
}


double LIVE_HIGHLIGHT_RAMP::Ease( double aProgress )
{
    const double p = std::clamp( aProgress, 0.0, 1.0 );

    return p * p * ( 3.0 - 2.0 * p );
}


double LIVE_HIGHLIGHT_RAMP::Level( int64_t aNowMilliseconds ) const
{
    return Ease( Progress( aNowMilliseconds ) );
}


bool LIVE_HIGHLIGHT_RAMP::IsAnimating( int64_t aNowMilliseconds ) const
{
    const double progress = Progress( aNowMilliseconds );

    return m_isTargetOn ? progress < 1.0 : progress > 0.0;
}


bool LIVE_HIGHLIGHT_RAMP::SetTarget( bool aIsOn, int64_t aNowMilliseconds )
{
    if( aIsOn == m_isTargetOn )
        return false;

    // Carry on from where the level is, in the other direction
    m_startProgress = Progress( aNowMilliseconds );
    m_startMilliseconds = aNowMilliseconds;
    m_isTargetOn = aIsOn;

    return true;
}


void LIVE_HIGHLIGHT_RAMP::Snap( bool aIsOn )
{
    m_startProgress = aIsOn ? 1.0 : 0.0;
    m_startMilliseconds = 0;
    m_isTargetOn = aIsOn;
}


double LiveHighlightKeptBrightness( double aLevel, double aKeptAtFull )
{
    return 1.0 - std::clamp( aLevel, 0.0, 1.0 ) * ( 1.0 - aKeptAtFull );
}


KIGFX::COLOR4D LiveHighlightCasingColor( const KIGFX::COLOR4D& aOutline )
{
    const double outline = luminanceOf( aOutline );

    // WCAG contrast with black is ( L + 0.05 ) / 0.05 and with white 1.05 / ( L + 0.05 )
    const double againstBlack = ( outline + 0.05 ) / 0.05;
    const double againstWhite = 1.05 / ( outline + 0.05 );

    return againstBlack >= againstWhite ? KIGFX::COLOR4D::BLACK : KIGFX::COLOR4D::WHITE;
}


bool LiveHighlightIsFrameCostly( int64_t aTickLateMilliseconds, int64_t aProcessorMilliseconds )
{
    return aTickLateMilliseconds > LIVE_HIGHLIGHT_SLOW_TICK_MILLISECONDS
           && aProcessorMilliseconds >= LIVE_HIGHLIGHT_BUSY_TICK_MILLISECONDS;
}
