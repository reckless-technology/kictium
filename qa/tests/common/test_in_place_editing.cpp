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
 * @file test_in_place_editing.cpp
 * The decisions behind editing schematic text in place (design note, #schematic; step 11 in
 * altium-style-history.md#schematic-history) that are plain functions: the slow second click that starts the edit.
 */

#include <boost/test/unit_test.hpp>

#include <slow_click.h>

namespace
{
constexpr int    DOUBLE_CLICK_MILLISECONDS = 400;
constexpr double DRAG_THRESHOLD_PIXELS = 4.0;


bool isSlowClick( int aMillisecondsSinceLastClick, double aMotionPixels = 0.0,
                  CLICK_SELECTION_STATE aState = CLICK_SELECTION_STATE::ONLY_SELECTED )
{
    return IsSlowSecondClick( aMillisecondsSinceLastClick, DOUBLE_CLICK_MILLISECONDS, aMotionPixels,
                              DRAG_THRESHOLD_PIXELS, aState );
}
} // namespace


BOOST_AUTO_TEST_SUITE( InPlaceEditing )


BOOST_AUTO_TEST_CASE( ASlowSecondClickIsAfterTheDoubleClickTimeAndWithinTheLimit )
{
    // A click that would be a double-click is not one, and neither is the one at the double-click time itself
    BOOST_CHECK( !isSlowClick( 0 ) );
    BOOST_CHECK( !isSlowClick( 150 ) );
    BOOST_CHECK( !isSlowClick( DOUBLE_CLICK_MILLISECONDS ) );

    BOOST_CHECK( isSlowClick( DOUBLE_CLICK_MILLISECONDS + 1 ) );
    BOOST_CHECK( isSlowClick( 2000 ) );
    BOOST_CHECK( isSlowClick( SLOW_CLICK_LIMIT_MILLISECONDS ) );

    // Too long a pause is a new click, not a second one
    BOOST_CHECK( !isSlowClick( SLOW_CLICK_LIMIT_MILLISECONDS + 1 ) );
    BOOST_CHECK( !isSlowClick( 60000 ) );
}


BOOST_AUTO_TEST_CASE( ASlowSecondClickNeedsAClickBefore )
{
    BOOST_CHECK( !isSlowClick( -1 ) );
}


BOOST_AUTO_TEST_CASE( ASlowSecondClickAllowsMotionUpToTheDragThreshold )
{
    BOOST_CHECK( isSlowClick( 2000, 0.0 ) );
    BOOST_CHECK( isSlowClick( 2000, DRAG_THRESHOLD_PIXELS ) );
    BOOST_CHECK( !isSlowClick( 2000, DRAG_THRESHOLD_PIXELS + 0.5 ) );
    BOOST_CHECK( !isSlowClick( 2000, 80.0 ) );
}


BOOST_AUTO_TEST_CASE( ASlowSecondClickIsOnTheOnlySelectedItem )
{
    BOOST_CHECK( !isSlowClick( 2000, 0.0, CLICK_SELECTION_STATE::NOT_SELECTED ) );
    BOOST_CHECK( !isSlowClick( 2000, 0.0, CLICK_SELECTION_STATE::SELECTED_WITH_OTHERS ) );
    BOOST_CHECK( isSlowClick( 2000, 0.0, CLICK_SELECTION_STATE::ONLY_SELECTED ) );
}

BOOST_AUTO_TEST_SUITE_END()
