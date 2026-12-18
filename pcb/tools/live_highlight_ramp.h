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

#ifndef LIVE_HIGHLIGHT_RAMP_H
#define LIVE_HIGHLIGHT_RAMP_H

#include <cstdint>

#include <gal/color4d.h>

/**
 * The timing of Altium's live net highlighting (#222), with no window and no clock of its own: the caller passes the
 * time in milliseconds, so a test can drive it.
 *
 * The highlight ramps in over #RAMP_IN_MILLISECONDS and out over #RAMP_OUT_MILLISECONDS, measured on a recording of
 * the original. What it keeps is a progress from 0 to 1 that moves at a constant rate towards its target, and
 * Level() eases that progress with a smoothstep, so the displayed level starts and ends gently. Because the
 * progress is what moves, a change of target part way continues from where the level is (no jump), and a ramp out
 * from half way takes half of the out time.
 */
class LIVE_HIGHLIGHT_RAMP
{
public:
    static constexpr int64_t RAMP_IN_MILLISECONDS = 250;
    static constexpr int64_t RAMP_OUT_MILLISECONDS = 850;

    /**
     * Aim for fully on or fully off from \a aNowMilliseconds. Does nothing when the aim is unchanged, so it can be
     * called on every event.
     * @return true if the aim changed (a ramp began or reversed).
     */
    bool SetTarget( bool aIsOn, int64_t aNowMilliseconds );

    /// The displayed level, 0 to 1, at \a aNowMilliseconds
    double Level( int64_t aNowMilliseconds ) const;

    /// The progress, 0 to 1, before the easing: linear in time
    double Progress( int64_t aNowMilliseconds ) const;

    /// True while the level is still moving towards the aim, so a timer is needed
    bool IsAnimating( int64_t aNowMilliseconds ) const;

    /// The aim last set
    bool IsTargetOn() const { return m_isTargetOn; }

    /// Jump to the aim at once, with no ramp
    void Snap( bool aIsOn );

    /// The easing: a smoothstep of a progress held to 0 to 1
    static double Ease( double aProgress );

private:
    double  m_startProgress = 0.0;
    int64_t m_startMilliseconds = 0;
    bool    m_isTargetOn = false;
};


/**
 * The share of its brightness an item that is not highlighted keeps at a level of the live highlight: all of it at
 * level 0 and \a aKeptAtFull at level 1.
 */
double LiveHighlightKeptBrightness( double aLevel, double aKeptAtFull );

/**
 * The color of the casing drawn under the outline: black or white, whichever has more contrast with the outline, so
 * that a pale outline on a light board still has a dark edge to read against. The outline's own contrast with the
 * canvas does not matter then, because the casing carries it.
 */
KIGFX::COLOR4D LiveHighlightCasingColor( const KIGFX::COLOR4D& aOutline );

/// A timer tick this much later than the last one is a candidate for ending a ramp at once
constexpr int64_t LIVE_HIGHLIGHT_SLOW_TICK_MILLISECONDS = 100;

/// ... and only if the interface thread also used at least this much processor time since: frames that cost
constexpr int64_t LIVE_HIGHLIGHT_BUSY_TICK_MILLISECONDS = 50;

/**
 * Whether a ramp should end at once because drawing its frames costs more than the ramp can show. A late tick alone is
 * not that: on a machine another job keeps busy the editor is starved of a processor, its timer fires late and its
 * frames are cheap, and ending the ramp then would snap the highlight away with no ramp at all (#754). The cost
 * shows in the processor time the interface thread used between the ticks (not the process's, whose drawing threads
 * spin while they wait for a processor): a late tick that used little of it only waited.
 * @param aTickLateMilliseconds The wall time since the last tick.
 * @param aProcessorMilliseconds The processor time the interface thread used over the same wall time.
 */
bool LiveHighlightIsFrameCostly( int64_t aTickLateMilliseconds, int64_t aProcessorMilliseconds );

#endif // LIVE_HIGHLIGHT_RAMP_H
