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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <memory>

#include <board.h>
#include <footprint.h>
#include <geometry/shape_line_chain.h>
#include <pad.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <tools/pcb_select_scopes.h>

// What Edit > Select and Edit > DeSelect pick by rule: each rule is run on a small constructed board, in internal units
// (nanometers).

namespace
{
constexpr int MM = 1000000;

struct SCOPES_BOARD
{
    SCOPES_BOARD()
    {
        // A track on the top copper layer, one on the bottom, and a through via
        topTrack = addTrack( F_Cu, VECTOR2I( 0, 0 ), VECTOR2I( 4 * MM, 0 ) );
        bottomTrack = addTrack( B_Cu, VECTOR2I( 0, 20 * MM ), VECTOR2I( 4 * MM, 20 * MM ) );

        via = new PCB_VIA( &board );
        via->SetPosition( VECTOR2I( 6 * MM, 0 ) );
        via->SetLayerPair( F_Cu, B_Cu );
        board.Add( via );

        silkLine = new PCB_SHAPE( &board, SHAPE_T::SEGMENT );
        silkLine->SetLayer( F_SilkS );
        silkLine->SetStart( VECTOR2I( 0, 10 * MM ) );
        silkLine->SetEnd( VECTOR2I( 4 * MM, 10 * MM ) );
        board.Add( silkLine );

        // R1 sits on the top side with two surface pads, one of them on the grid and one a quarter millimeter off
        topPart = addFootprint( F_Cu, VECTOR2I( 30 * MM, 30 * MM ) );
        topPadOnGrid = addPad( topPart, F_Cu, PAD_ATTRIB::SMD, VECTOR2I( 30 * MM, 30 * MM ) );
        topPadOffGrid = addPad( topPart, F_Cu, PAD_ATTRIB::SMD, VECTOR2I( 31 * MM + MM / 4, 30 * MM ) );

        // J1 sits on the bottom side with a through-hole pad, which is on the top copper layer too
        bottomPart = addFootprint( B_Cu, VECTOR2I( 50 * MM, 30 * MM ) );
        throughPad = addPad( bottomPart, B_Cu, PAD_ATTRIB::PTH, VECTOR2I( 50 * MM, 30 * MM ) );
    }

    PCB_TRACK* addTrack( PCB_LAYER_ID aLayer, const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        PCB_TRACK* track = new PCB_TRACK( &board );
        track->SetLayer( aLayer );
        track->SetStart( aStart );
        track->SetEnd( aEnd );
        track->SetWidth( 200000 );
        board.Add( track );
        return track;
    }

    FOOTPRINT* addFootprint( PCB_LAYER_ID aLayer, const VECTOR2I& aPosition )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );

        footprint->SetLayer( aLayer );
        footprint->SetPosition( aPosition );
        board.Add( footprint );
        return footprint;
    }

    PAD* addPad( FOOTPRINT* aFootprint, PCB_LAYER_ID aLayer, PAD_ATTRIB aAttribute, const VECTOR2I& aPosition )
    {
        PAD* pad = new PAD( aFootprint );

        pad->SetAttribute( aAttribute );
        pad->SetLayerSet( aAttribute == PAD_ATTRIB::PTH ? PAD::PTHMask() : LSET( { aLayer } ) );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( MM, MM ) );
        pad->SetPosition( aPosition );
        aFootprint->Add( pad );
        return pad;
    }

    static bool contains( const std::vector<BOARD_ITEM*>& aItems, const BOARD_ITEM* aItem )
    {
        return std::find( aItems.begin(), aItems.end(), aItem ) != aItems.end();
    }

    BOARD      board;
    PCB_TRACK* topTrack;
    PCB_TRACK* bottomTrack;
    PCB_VIA*   via;
    PCB_SHAPE* silkLine;
    FOOTPRINT* topPart;
    PAD*       topPadOnGrid;
    PAD*       topPadOffGrid;
    FOOTPRINT* bottomPart;
    PAD*       throughPad;
};
} // namespace


BOOST_AUTO_TEST_SUITE( PcbSelectScopes )

/// What the selection tool asks of an object: whether it is touched by the outline, through EDA_ITEM's HitTest
static bool touches( const EDA_ITEM* aItem, const SHAPE_LINE_CHAIN& aOutline )
{
    return aItem->HitTest( aOutline, false );
}


BOOST_AUTO_TEST_CASE( AllOnLayerTakesWhatIsOnTheLayerAndNothingElse )
{
    SCOPES_BOARD fixture;

    std::vector<BOARD_ITEM*> top = PCB_SELECT_SCOPES::ItemsOnLayer( fixture.board, F_Cu );

    BOOST_CHECK( fixture.contains( top, fixture.topTrack ) );
    BOOST_CHECK( fixture.contains( top, fixture.via ) );
    BOOST_CHECK( !fixture.contains( top, fixture.bottomTrack ) );
    BOOST_CHECK( !fixture.contains( top, fixture.silkLine ) );

    // R1 is on the top side, so it counts as a whole and its pads do not count again
    BOOST_CHECK( fixture.contains( top, fixture.topPart ) );
    BOOST_CHECK( !fixture.contains( top, fixture.topPadOnGrid ) );

    // J1 is on the bottom side, but its through-hole pad reaches the top copper
    BOOST_CHECK( !fixture.contains( top, fixture.bottomPart ) );
    BOOST_CHECK( fixture.contains( top, fixture.throughPad ) );
}


BOOST_AUTO_TEST_CASE( AllOnLayerForALayerNothingIsOnIsEmpty )
{
    SCOPES_BOARD fixture;

    BOOST_CHECK( PCB_SELECT_SCOPES::ItemsOnLayer( fixture.board, Cmts_User ).empty() );

    std::vector<BOARD_ITEM*> silk = PCB_SELECT_SCOPES::ItemsOnLayer( fixture.board, F_SilkS );

    // the line, and the reference text of the part on the top side
    BOOST_CHECK( fixture.contains( silk, fixture.silkLine ) );
    BOOST_CHECK( fixture.contains( silk, &fixture.topPart->Reference() ) );
    BOOST_CHECK( !fixture.contains( silk, fixture.topTrack ) );
    BOOST_CHECK( !fixture.contains( silk, fixture.topPadOnGrid ) );
}


BOOST_AUTO_TEST_CASE( FreeObjectsAreThoseOfNoFootprint )
{
    SCOPES_BOARD fixture;

    std::vector<BOARD_ITEM*> free = PCB_SELECT_SCOPES::FreeItems( fixture.board );

    BOOST_CHECK_EQUAL( free.size(), 4u ); // two tracks, the via and the silk line
    BOOST_CHECK( fixture.contains( free, fixture.topTrack ) );
    BOOST_CHECK( fixture.contains( free, fixture.bottomTrack ) );
    BOOST_CHECK( fixture.contains( free, fixture.via ) );
    BOOST_CHECK( fixture.contains( free, fixture.silkLine ) );
    BOOST_CHECK( !fixture.contains( free, fixture.topPart ) );
    BOOST_CHECK( !fixture.contains( free, fixture.throughPad ) );
}


BOOST_AUTO_TEST_CASE( AllLockedCountsALockedFootprintOnceAndAnObjectLockedByItself )
{
    SCOPES_BOARD fixture;

    BOOST_CHECK( PCB_SELECT_SCOPES::LockedItems( fixture.board ).empty() );

    fixture.bottomTrack->SetLocked( true );
    fixture.topPart->SetLocked( true );
    fixture.throughPad->SetLocked( true );

    std::vector<BOARD_ITEM*> locked = PCB_SELECT_SCOPES::LockedItems( fixture.board );

    BOOST_CHECK( fixture.contains( locked, fixture.bottomTrack ) );
    BOOST_CHECK( !fixture.contains( locked, fixture.topTrack ) );
    BOOST_CHECK( fixture.contains( locked, fixture.topPart ) );
    BOOST_CHECK( !fixture.contains( locked, fixture.topPadOnGrid ) ); // its footprint stands for it
    BOOST_CHECK( fixture.contains( locked, fixture.throughPad ) );    // locked by itself, in a footprint that is not
    BOOST_CHECK( !fixture.contains( locked, fixture.bottomPart ) );
}


BOOST_AUTO_TEST_CASE( OffGridPadsAreThoseWhoseCentersAreNotOnTheGrid )
{
    SCOPES_BOARD fixture;

    // A half-millimeter grid from the origin: 30 mm is on it, 31.25 mm is not
    std::vector<PAD*> pads =
            PCB_SELECT_SCOPES::OffGridPads( fixture.board, VECTOR2D( MM / 2, MM / 2 ), VECTOR2D( 0, 0 ) );

    BOOST_REQUIRE_EQUAL( pads.size(), 1u );
    BOOST_CHECK( pads.front() == fixture.topPadOffGrid );

    // Move the grid's origin a quarter millimeter and the pads swap sides
    pads = PCB_SELECT_SCOPES::OffGridPads( fixture.board, VECTOR2D( MM / 2, MM / 2 ), VECTOR2D( MM / 4, 0 ) );

    BOOST_CHECK_EQUAL( pads.size(), 2u );
    BOOST_CHECK( std::find( pads.begin(), pads.end(), fixture.topPadOffGrid ) == pads.end() );

    // A grid of a quarter millimeter holds every pad
    BOOST_CHECK(
            PCB_SELECT_SCOPES::OffGridPads( fixture.board, VECTOR2D( MM / 4, MM / 4 ), VECTOR2D( 0, 0 ) ).empty() );
}


BOOST_AUTO_TEST_CASE( OffGridPadsAllowAUnitOfRounding )
{
    SCOPES_BOARD fixture;

    fixture.topPadOnGrid->SetPosition( VECTOR2I( 30 * MM + 1, 30 * MM ) );
    BOOST_CHECK_EQUAL(
            PCB_SELECT_SCOPES::OffGridPads( fixture.board, VECTOR2D( MM / 2, MM / 2 ), VECTOR2D( 0, 0 ) ).size(), 1u );

    fixture.topPadOnGrid->SetPosition( VECTOR2I( 30 * MM + 3, 30 * MM ) );
    BOOST_CHECK_EQUAL(
            PCB_SELECT_SCOPES::OffGridPads( fixture.board, VECTOR2D( MM / 2, MM / 2 ), VECTOR2D( 0, 0 ) ).size(), 2u );
}


BOOST_AUTO_TEST_CASE( OutsideAreaTakesWhatNoPartOfTouches )
{
    SCOPES_BOARD fixture;

    // From a millimeter before the origin to 6.25 mm: it holds the top track and the via, the silk line is below it and
    // neither footprint is there
    BOX2I area( VECTOR2I( -MM, -MM ), VECTOR2I( 7 * MM + MM / 4, 3 * MM ) );

    std::vector<BOARD_ITEM*> outside = PCB_SELECT_SCOPES::ItemsOutsideArea( fixture.board, area );

    BOOST_CHECK( !fixture.contains( outside, fixture.topTrack ) );
    BOOST_CHECK( !fixture.contains( outside, fixture.via ) ); // its edge is in the area
    BOOST_CHECK( fixture.contains( outside, fixture.silkLine ) );
    BOOST_CHECK( fixture.contains( outside, fixture.bottomTrack ) );
    BOOST_CHECK( fixture.contains( outside, fixture.topPart ) );
    BOOST_CHECK( fixture.contains( outside, fixture.bottomPart ) );

    // An object that reaches into the area from outside is not outside it
    BOX2I crossing( VECTOR2I( 3 * MM, -MM ), VECTOR2I( 7 * MM, 3 * MM ) );

    outside = PCB_SELECT_SCOPES::ItemsOutsideArea( fixture.board, crossing );
    BOOST_CHECK( !fixture.contains( outside, fixture.topTrack ) );
    BOOST_CHECK( !fixture.contains( outside, fixture.via ) );
}


BOOST_AUTO_TEST_CASE( OutsideAreaOfTheWholeBoardIsEmptyAndOfNowhereIsEverything )
{
    SCOPES_BOARD fixture;

    BOX2I everything( VECTOR2I( -100 * MM, -100 * MM ), VECTOR2I( 300 * MM, 300 * MM ) );

    BOOST_CHECK( PCB_SELECT_SCOPES::ItemsOutsideArea( fixture.board, everything ).empty() );

    BOX2I nowhere( VECTOR2I( 500 * MM, 500 * MM ), VECTOR2I( MM, MM ) );

    // four free objects and two footprints
    BOOST_CHECK_EQUAL( PCB_SELECT_SCOPES::ItemsOutsideArea( fixture.board, nowhere ).size(), 6u );
}


BOOST_AUTO_TEST_CASE( ALineTouchesWhatItCrossesAndNothingElse )
{
    SCOPES_BOARD fixture;

    // Across the top track and the via, along y = 0
    SHAPE_LINE_CHAIN across = PCB_SELECT_SCOPES::LineOutline( VECTOR2I( 2 * MM, -3 * MM ), VECTOR2I( 2 * MM, 3 * MM ) );

    BOOST_CHECK( across.IsClosed() );
    BOOST_CHECK( touches( fixture.topTrack, across ) );
    BOOST_CHECK( !touches( fixture.via, across ) );
    BOOST_CHECK( !touches( fixture.silkLine, across ) );

    // Along y = 10 mm: the silk line only
    SHAPE_LINE_CHAIN along = PCB_SELECT_SCOPES::LineOutline( VECTOR2I( -MM, 10 * MM ), VECTOR2I( 8 * MM, 10 * MM ) );

    BOOST_CHECK( touches( fixture.silkLine, along ) );
    BOOST_CHECK( !touches( fixture.topTrack, along ) );
    BOOST_CHECK( !touches( fixture.bottomTrack, along ) );

    // A line of no length is still a point that can be touched
    SHAPE_LINE_CHAIN point = PCB_SELECT_SCOPES::LineOutline( VECTOR2I( 2 * MM, 0 ), VECTOR2I( 2 * MM, 0 ) );

    BOOST_CHECK( touches( fixture.topTrack, point ) );
}

BOOST_AUTO_TEST_SUITE_END()
