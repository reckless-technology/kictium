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
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <widgets/list_sort_indicator.h>

// The sort arrow of a list header (#745): which column shows which arrow, and the arrow's picture. The header itself
// is checked by the SCH Library UI case: a test window made here leaves GTK's display to crash the module at exit.

BOOST_AUTO_TEST_SUITE( ListSortIndicator )

using ARROW = LIST_SORT_INDICATOR::ARROW;


BOOST_AUTO_TEST_CASE( OnlyTheSortedColumnShowsAnArrowAndItPointsByTheDirection )
{
    BOOST_CHECK( LIST_SORT_INDICATOR::ArrowFor( 1, 1, true ) == ARROW::UP );
    BOOST_CHECK( LIST_SORT_INDICATOR::ArrowFor( 1, 1, false ) == ARROW::DOWN );
    BOOST_CHECK( LIST_SORT_INDICATOR::ArrowFor( 0, 1, true ) == ARROW::NONE );
    BOOST_CHECK( LIST_SORT_INDICATOR::ArrowFor( 2, 1, false ) == ARROW::NONE );
}


BOOST_AUTO_TEST_CASE( ANegativeSortColumnClearsEveryArrow )
{
    for( int column = 0; column < 3; ++column )
    {
        BOOST_CHECK( LIST_SORT_INDICATOR::ArrowFor( column, -1, true ) == ARROW::NONE );
        BOOST_CHECK( LIST_SORT_INDICATOR::ArrowFor( column, -1, false ) == ARROW::NONE );
    }
}


BOOST_AUTO_TEST_CASE( TheArrowIsInTheColorWithAGapAroundItAndPointsTheRightWay )
{
    const int      arrowWidth = 9;
    const int      arrowHeight = 5;
    const int      gap = 5;
    const unsigned color = 0x9c9483;

    wxImage up = LIST_SORT_INDICATOR::MakeArrow( true, arrowWidth, arrowHeight, gap, color );
    wxImage down = LIST_SORT_INDICATOR::MakeArrow( false, arrowWidth, arrowHeight, gap, color );

    BOOST_REQUIRE( up.IsOk() && down.IsOk() );
    BOOST_CHECK_EQUAL( up.GetWidth(), arrowWidth + 2 * gap );
    BOOST_CHECK_EQUAL( up.GetHeight(), arrowHeight );

    // The gap either side is fully transparent
    for( int y = 0; y < arrowHeight; ++y )
    {
        for( int x = 0; x < gap; ++x )
        {
            BOOST_CHECK_EQUAL( static_cast<int>( up.GetAlpha( x, y ) ), 0 );
            BOOST_CHECK_EQUAL( static_cast<int>( up.GetAlpha( up.GetWidth() - 1 - x, y ) ), 0 );
        }
    }

    // The widest row of the triangle is its base: the bottom of an up arrow and the top of a down one, and it is
    // opaque in the middle, where the opposite row's apex is only partly covered
    const int middle = gap + arrowWidth / 2;

    BOOST_CHECK_EQUAL( static_cast<int>( up.GetAlpha( middle, arrowHeight - 1 ) ), 255 );
    BOOST_CHECK_EQUAL( static_cast<int>( down.GetAlpha( middle, 0 ) ), 255 );
    BOOST_CHECK_LT( static_cast<int>( up.GetAlpha( gap, 0 ) ), 255 );
    BOOST_CHECK_LT( static_cast<int>( up.GetAlpha( gap + 1, 0 ) ), static_cast<int>( up.GetAlpha( gap + 1, 4 ) ) );
    BOOST_CHECK_GT( static_cast<int>( down.GetAlpha( gap + 1, 0 ) ), static_cast<int>( down.GetAlpha( gap + 1, 4 ) ) );

    // Wherever it has any coverage it is the color
    BOOST_CHECK_EQUAL( static_cast<int>( up.GetRed( middle, 2 ) ), 0x9c );
    BOOST_CHECK_EQUAL( static_cast<int>( up.GetGreen( middle, 2 ) ), 0x94 );
    BOOST_CHECK_EQUAL( static_cast<int>( up.GetBlue( middle, 2 ) ), 0x83 );
}

BOOST_AUTO_TEST_SUITE_END()
