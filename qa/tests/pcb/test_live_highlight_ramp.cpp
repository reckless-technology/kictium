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

/**
 * @file test_live_highlight_ramp.cpp
 * The timing of live net highlighting (#222) without a window: the ramp's curve, its two durations, an interrupt part
 * way, and the colors that make the outline read by luminance.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <cmath>

#include <gal/color4d.h>
#include <pcbnew_settings.h>
#include <tools/live_highlight_ramp.h>

BOOST_AUTO_TEST_SUITE( LiveHighlightRamp )

BOOST_AUTO_TEST_CASE( StartsOffAndStaysOffWithNoTarget )
{
    LIVE_HIGHLIGHT_RAMP ramp;

    BOOST_CHECK_EQUAL( ramp.Level( 0 ), 0.0 );
    BOOST_CHECK_EQUAL( ramp.Level( 100000 ), 0.0 );
    BOOST_CHECK( !ramp.IsAnimating( 0 ) );
    BOOST_CHECK( !ramp.IsTargetOn() );
}


BOOST_AUTO_TEST_CASE( RampsInOverAQuarterSecond )
{
    LIVE_HIGHLIGHT_RAMP ramp;

    BOOST_CHECK( ramp.SetTarget( true, 1000 ) );
    BOOST_CHECK_EQUAL( LIVE_HIGHLIGHT_RAMP::RAMP_IN_MILLISECONDS, 250 );

    BOOST_CHECK_EQUAL( ramp.Level( 1000 ), 0.0 );
    BOOST_CHECK( ramp.IsAnimating( 1000 ) );
    BOOST_CHECK( ramp.IsAnimating( 1249 ) );

    // The smoothstep is half way at half the time
    BOOST_CHECK_SMALL( ramp.Level( 1125 ) - 0.5, 1e-9 );

    BOOST_CHECK_EQUAL( ramp.Level( 1250 ), 1.0 );
    BOOST_CHECK( !ramp.IsAnimating( 1250 ) );
    BOOST_CHECK_EQUAL( ramp.Level( 9000 ), 1.0 );
}


BOOST_AUTO_TEST_CASE( RampsOutOverMostOfASecond )
{
    LIVE_HIGHLIGHT_RAMP ramp;

    ramp.SetTarget( true, 0 );
    BOOST_REQUIRE_EQUAL( ramp.Level( 5000 ), 1.0 );

    BOOST_CHECK( ramp.SetTarget( false, 5000 ) );
    BOOST_CHECK_EQUAL( LIVE_HIGHLIGHT_RAMP::RAMP_OUT_MILLISECONDS, 850 );

    BOOST_CHECK_EQUAL( ramp.Level( 5000 ), 1.0 );
    BOOST_CHECK_SMALL( ramp.Level( 5425 ) - 0.5, 1e-9 );
    BOOST_CHECK( ramp.IsAnimating( 5849 ) );
    BOOST_CHECK_EQUAL( ramp.Level( 5850 ), 0.0 );
    BOOST_CHECK( !ramp.IsAnimating( 5850 ) );
}


BOOST_AUTO_TEST_CASE( TheLevelNeverLeavesZeroToOneAndNeverFallsWhileRamping )
{
    LIVE_HIGHLIGHT_RAMP ramp;

    ramp.SetTarget( true, 0 );

    double previous = -1.0;

    for( int64_t time = -50; time <= 400; ++time )
    {
        const double level = ramp.Level( time );

        BOOST_CHECK_GE( level, 0.0 );
        BOOST_CHECK_LE( level, 1.0 );
        BOOST_CHECK_GE( level, previous );
        previous = level;
    }
}


BOOST_AUTO_TEST_CASE( InterruptingAnInRampTurnsBackFromWhereItIs )
{
    LIVE_HIGHLIGHT_RAMP ramp;

    ramp.SetTarget( true, 0 );

    // Half way in (progress 0.5), then Shift is let go
    const double before = ramp.Level( 125 );

    ramp.SetTarget( false, 125 );

    // No jump at the instant of the change
    BOOST_CHECK_SMALL( ramp.Level( 125 ) - before, 1e-12 );

    // Going out from half way takes half of the out time, not all of it
    BOOST_CHECK( ramp.IsAnimating( 125 + 424 ) );
    BOOST_CHECK_EQUAL( ramp.Level( 125 + 425 ), 0.0 );
    BOOST_CHECK( !ramp.IsAnimating( 125 + 425 ) );
}


BOOST_AUTO_TEST_CASE( InterruptingAnOutRampTurnsBackIn )
{
    LIVE_HIGHLIGHT_RAMP ramp;

    ramp.SetTarget( true, 0 );
    ramp.SetTarget( false, 1000 );

    // 85 ms out is a tenth of the way down: progress 0.9
    const double before = ramp.Level( 1085 );

    BOOST_CHECK_SMALL( before - LIVE_HIGHLIGHT_RAMP::Ease( 0.9 ), 1e-9 );

    ramp.SetTarget( true, 1085 );

    BOOST_CHECK_SMALL( ramp.Level( 1085 ) - before, 1e-12 );

    // Back to full in the 10 % of the in time that is left, 25 ms
    BOOST_CHECK( ramp.IsAnimating( 1085 + 24 ) );
    BOOST_CHECK_EQUAL( ramp.Level( 1085 + 25 ), 1.0 );
}


BOOST_AUTO_TEST_CASE( RepeatedTargetsChangeNothing )
{
    LIVE_HIGHLIGHT_RAMP ramp;

    BOOST_CHECK( ramp.SetTarget( true, 0 ) );
    BOOST_CHECK( !ramp.SetTarget( true, 100 ) );

    // The repeated call did not restart the ramp
    BOOST_CHECK_SMALL( ramp.Level( 125 ) - 0.5, 1e-9 );
}


BOOST_AUTO_TEST_CASE( SnapJumpsWithNoRamp )
{
    LIVE_HIGHLIGHT_RAMP ramp;

    ramp.Snap( true );
    BOOST_CHECK_EQUAL( ramp.Level( 0 ), 1.0 );
    BOOST_CHECK( !ramp.IsAnimating( 0 ) );

    ramp.Snap( false );
    BOOST_CHECK_EQUAL( ramp.Level( 0 ), 0.0 );
    BOOST_CHECK( !ramp.IsAnimating( 0 ) );
}


BOOST_AUTO_TEST_CASE( ALateTickThatOnlyWaitedDoesNotEndTheRamp )
{
    // A tick on time is never costly, whatever the processor did
    BOOST_CHECK( !LiveHighlightIsFrameCostly( 16, 500 ) );
    BOOST_CHECK( !LiveHighlightIsFrameCostly( LIVE_HIGHLIGHT_SLOW_TICK_MILLISECONDS, 500 ) );

    // Late, with the processor idle: the editor waited for a processor on a busy machine (#754), so the ramp goes on
    BOOST_CHECK( !LiveHighlightIsFrameCostly( 150, 0 ) );
    BOOST_CHECK( !LiveHighlightIsFrameCostly( 400, LIVE_HIGHLIGHT_BUSY_TICK_MILLISECONDS - 1 ) );

    // Late, with the processor busy: the frames cost, so the ramp ends at once
    BOOST_CHECK( LiveHighlightIsFrameCostly( LIVE_HIGHLIGHT_SLOW_TICK_MILLISECONDS + 1,
                                             LIVE_HIGHLIGHT_BUSY_TICK_MILLISECONDS ) );
    BOOST_CHECK( LiveHighlightIsFrameCostly( 400, 380 ) );
}


BOOST_AUTO_TEST_CASE( TheDimLeavesAllAtZeroAndTheKeptShareAtOne )
{
    BOOST_CHECK_EQUAL( LiveHighlightKeptBrightness( 0.0, 0.6 ), 1.0 );
    BOOST_CHECK_CLOSE( LiveHighlightKeptBrightness( 1.0, 0.6 ), 0.6, 1e-9 );
    BOOST_CHECK_CLOSE( LiveHighlightKeptBrightness( 0.5, 0.6 ), 0.8, 1e-9 );
    BOOST_CHECK_CLOSE( LiveHighlightKeptBrightness( 7.0, 0.6 ), 0.6, 1e-9 );
}


static double contrastRatio( const KIGFX::COLOR4D& aFirst, const KIGFX::COLOR4D& aSecond )
{
    auto luminance = []( const KIGFX::COLOR4D& aColor )
    {
        auto channel = []( double aValue )
        {
            return aValue <= 0.04045 ? aValue / 12.92 : std::pow( ( aValue + 0.055 ) / 1.055, 2.4 );
        };

        return 0.2126 * channel( aColor.r ) + 0.7152 * channel( aColor.g ) + 0.0722 * channel( aColor.b );
    };

    const double first = luminance( aFirst );
    const double second = luminance( aSecond );

    return ( std::max( first, second ) + 0.05 ) / ( std::min( first, second ) + 0.05 );
}


BOOST_AUTO_TEST_CASE( ThePaleOutlineGetsADarkCasingAndADarkOneALightCasing )
{
    const KIGFX::COLOR4D paleYellow( 1.0, 0.96, 0.62, 1.0 );

    BOOST_CHECK( LiveHighlightCasingColor( paleYellow ) == KIGFX::COLOR4D::BLACK );
    BOOST_CHECK( LiveHighlightCasingColor( KIGFX::COLOR4D( 0.1, 0.1, 0.4, 1.0 ) ) == KIGFX::COLOR4D::WHITE );

    // Whatever the outline, its casing is at least 4.5 to 1 against it, so the edge always reads by luminance
    for( double red = 0.0; red <= 1.0; red += 0.25 )
    {
        for( double green = 0.0; green <= 1.0; green += 0.25 )
        {
            for( double blue = 0.0; blue <= 1.0; blue += 0.25 )
            {
                const KIGFX::COLOR4D outline( red, green, blue, 1.0 );

                BOOST_CHECK_GE( contrastRatio( outline, LiveHighlightCasingColor( outline ) ), 4.5 );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( TheSettingsDefaultToAltiumsCapture )
{
    PCBNEW_SETTINGS settings;

    // Altium has live highlighting on, but on the OpenGL canvas a large net (GND on a 25k-item board) stalls the
    // window for seconds on each Shift press and release, so it ships off until the dim costs nothing per item
    BOOST_CHECK( !settings.m_IsLiveHighlightOn );
    BOOST_CHECK( settings.m_IsLiveHighlightShiftOnly );

    // Pale yellow: bright, and more red and green than blue
    const KIGFX::COLOR4D color = settings.m_LiveHighlightOutlineColor;

    BOOST_CHECK_GT( color.r, 0.9 );
    BOOST_CHECK_GT( color.g, 0.9 );
    BOOST_CHECK_LT( color.b, color.g );
    BOOST_CHECK_GT( color.b, 0.4 );
}

BOOST_AUTO_TEST_SUITE_END()
