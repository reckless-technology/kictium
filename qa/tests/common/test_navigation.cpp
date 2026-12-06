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
 * @file test_navigation.cpp
 * The Navigation preferences (Cross Probe and Cross Select Mode, #301 and #224): their defaults, what a received
 * selection does under each of them, and the conversions the highlight sliders make.
 */

#include <boost/test/unit_test.hpp>

#include <navigation.h>
#include <settings/common_settings.h>


BOOST_AUTO_TEST_SUITE( Navigation )


BOOST_AUTO_TEST_CASE( DefaultsAreAltiumsAndCrossSelectModeIsOff )
{
    COMMON_SETTINGS settings;
    settings.ResetToDefaults();

    const COMMON_SETTINGS::NAVIGATION& navigation = settings.m_Navigation;

    // Highlight Methods: Zooming on at Close, Dimming on at about 80 %
    BOOST_CHECK( navigation.highlight_zoom );
    BOOST_CHECK_EQUAL( navigation.highlight_zoom_level, 100 );
    BOOST_CHECK( navigation.highlight_dim );
    BOOST_CHECK_EQUAL( navigation.highlight_dim_percent, 80 );

    // Cross Select Mode: off, every sub-option off, all three kinds on
    BOOST_CHECK( !navigation.cross_select.enabled );
    BOOST_CHECK( !navigation.cross_select.dimming );
    BOOST_CHECK( !navigation.cross_select.zooming );
    BOOST_CHECK( !navigation.cross_select.reposition );
    BOOST_CHECK( !navigation.cross_select.focus_document );
    BOOST_CHECK( navigation.cross_select.kinds.components );
    BOOST_CHECK( navigation.cross_select.kinds.nets );
    BOOST_CHECK( navigation.cross_select.kinds.pins );

    // Autopan: on, adaptive, 1200 pixels a second
    BOOST_CHECK( settings.m_Input.auto_pan );
    BOOST_CHECK_EQUAL( settings.m_Input.auto_pan_speed, 1200 );
}


BOOST_AUTO_TEST_CASE( CrossProbeAlwaysArrivesAndZoomsAndDimsAsHighlightMethodsSay )
{
    COMMON_SETTINGS settings;
    settings.ResetToDefaults();

    SELECTION_SYNC_PLAN plan = PlanSelectionSync( SELECTION_SYNC_CONTEXT::CROSS_PROBE, settings.m_Navigation );

    // Cross Select Mode is off, and the probe still goes through
    BOOST_CHECK( plan.isAccepted );
    BOOST_CHECK( plan.doesZoom );
    BOOST_CHECK( plan.isDimmed );
    BOOST_CHECK_EQUAL( plan.dimmingPercent, 80 );
    BOOST_CHECK( !plan.doesFocusDocument );
    BOOST_CHECK( plan.mayChangeSheet );

    settings.m_Navigation.highlight_zoom = false;
    settings.m_Navigation.highlight_dim = false;

    plan = PlanSelectionSync( SELECTION_SYNC_CONTEXT::CROSS_PROBE, settings.m_Navigation );

    BOOST_CHECK( plan.isAccepted );
    BOOST_CHECK( !plan.doesZoom );
    BOOST_CHECK( !plan.isDimmed );
}


BOOST_AUTO_TEST_CASE( CrossSelectModeIsIgnoredWhileItIsOff )
{
    COMMON_SETTINGS settings;
    settings.ResetToDefaults();

    // Its sub-options do nothing without the mode
    settings.m_Navigation.cross_select.dimming = true;
    settings.m_Navigation.cross_select.zooming = true;

    const SELECTION_SYNC_PLAN plan = PlanSelectionSync( SELECTION_SYNC_CONTEXT::CROSS_SELECT, settings.m_Navigation );

    BOOST_CHECK( !plan.isAccepted );
    BOOST_CHECK( !plan.doesZoom );
    BOOST_CHECK( !plan.isDimmed );
}


BOOST_AUTO_TEST_CASE( CrossSelectModeOnMirrorsWithNoZoomNoDimAndNoSheetChange )
{
    COMMON_SETTINGS settings;
    settings.ResetToDefaults();
    settings.m_Navigation.cross_select.enabled = true;

    const SELECTION_SYNC_PLAN plan = PlanSelectionSync( SELECTION_SYNC_CONTEXT::CROSS_SELECT, settings.m_Navigation );

    BOOST_CHECK( plan.isAccepted );
    BOOST_CHECK( !plan.doesZoom );
    BOOST_CHECK( !plan.doesReposition );
    BOOST_CHECK( !plan.isDimmed );
    BOOST_CHECK( !plan.doesFocusDocument );
    BOOST_CHECK( !plan.mayChangeSheet );
}


BOOST_AUTO_TEST_CASE( CrossSelectSubOptionsEachSwitchOnWhatTheirNameSays )
{
    COMMON_SETTINGS settings;
    settings.ResetToDefaults();
    settings.m_Navigation.cross_select.enabled = true;

    settings.m_Navigation.cross_select.dimming = true;
    settings.m_Navigation.highlight_dim_percent = 60;

    SELECTION_SYNC_PLAN plan = PlanSelectionSync( SELECTION_SYNC_CONTEXT::CROSS_SELECT, settings.m_Navigation );

    BOOST_CHECK( plan.isDimmed );
    BOOST_CHECK_EQUAL( plan.dimmingPercent, 60 );
    BOOST_CHECK( !plan.doesZoom );

    settings.m_Navigation.cross_select.dimming = false;
    settings.m_Navigation.cross_select.zooming = true;
    plan = PlanSelectionSync( SELECTION_SYNC_CONTEXT::CROSS_SELECT, settings.m_Navigation );

    BOOST_CHECK( plan.doesZoom );
    BOOST_CHECK( !plan.isDimmed );

    // Reposition centers without zooming, so Zooming, which centers as well, makes it moot
    settings.m_Navigation.cross_select.reposition = true;
    plan = PlanSelectionSync( SELECTION_SYNC_CONTEXT::CROSS_SELECT, settings.m_Navigation );

    BOOST_CHECK( plan.doesZoom );
    BOOST_CHECK( !plan.doesReposition );

    settings.m_Navigation.cross_select.zooming = false;
    plan = PlanSelectionSync( SELECTION_SYNC_CONTEXT::CROSS_SELECT, settings.m_Navigation );

    BOOST_CHECK( !plan.doesZoom );
    BOOST_CHECK( plan.doesReposition );

    settings.m_Navigation.cross_select.focus_document = true;
    plan = PlanSelectionSync( SELECTION_SYNC_CONTEXT::CROSS_SELECT, settings.m_Navigation );

    BOOST_CHECK( plan.doesFocusDocument );
}


BOOST_AUTO_TEST_CASE( AnExplicitCommandAlwaysArrivesAndAsksNothingMore )
{
    COMMON_SETTINGS settings;
    settings.ResetToDefaults();

    const SELECTION_SYNC_PLAN plan = PlanSelectionSync( SELECTION_SYNC_CONTEXT::EXPLICIT, settings.m_Navigation );

    BOOST_CHECK( plan.isAccepted );
    BOOST_CHECK( !plan.doesZoom );
    BOOST_CHECK( !plan.isDimmed );
}


BOOST_AUTO_TEST_CASE( KindsAreCheckedOneByOne )
{
    COMMON_SETTINGS::CROSS_SELECT_KINDS kinds = { true, false, true };

    BOOST_CHECK( IsCrossSelectKindEnabled( kinds, CROSS_SELECT_KIND::COMPONENT ) );
    BOOST_CHECK( !IsCrossSelectKindEnabled( kinds, CROSS_SELECT_KIND::NET ) );
    BOOST_CHECK( IsCrossSelectKindEnabled( kinds, CROSS_SELECT_KIND::PIN ) );
}


BOOST_AUTO_TEST_CASE( DimmingSliderGivesTheShareAnObjectKeeps )
{
    BOOST_CHECK_CLOSE( DimmedKeepFraction( 80 ), 0.2, 1e-9 );
    BOOST_CHECK_EQUAL( DimmedKeepFraction( 0 ), 1.0 );
    BOOST_CHECK_EQUAL( DimmedKeepFraction( 100 ), 0.0 );

    // Out of range values are held to the slider's ends
    BOOST_CHECK_EQUAL( DimmedKeepFraction( -5 ), 1.0 );
    BOOST_CHECK_EQUAL( DimmedKeepFraction( 250 ), 0.0 );
}


BOOST_AUTO_TEST_CASE( ZoomSliderRunsFromCloseToFar )
{
    BOOST_CHECK_EQUAL( ZoomInflationForLevel( 100 ), 1.0 );
    BOOST_CHECK_EQUAL( ZoomInflationForLevel( 0 ), 10.0 );
    BOOST_CHECK_LT( ZoomInflationForLevel( 75 ), ZoomInflationForLevel( 25 ) );
    BOOST_CHECK_EQUAL( ZoomInflationForLevel( 500 ), 1.0 );
}


BOOST_AUTO_TEST_SUITE_END()
