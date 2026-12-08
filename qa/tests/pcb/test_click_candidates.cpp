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

#include <board.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <zone.h>
#include <tools/click_candidates.h>

namespace
{
const VECTOR2I CLICK_POINT( 0, 0 );
const int      ACCURACY = 1000;

/// Overlapping items at the origin on several layers: a top track, a bottom track, a top pour, a bottom pour, a
/// top part with a pad, and a back part whose ring is on the bottom overlay.
struct CLICK_FIXTURE
{
    CLICK_FIXTURE()
    {
        topTrack = new PCB_TRACK( &board );
        topTrack->SetLayer( F_Cu );
        topTrack->SetStart( VECTOR2I( -1000000, 0 ) );
        topTrack->SetEnd( VECTOR2I( 1000000, 0 ) );

        bottomTrack = new PCB_TRACK( &board );
        bottomTrack->SetLayer( B_Cu );
        bottomTrack->SetStart( VECTOR2I( -1000000, 0 ) );
        bottomTrack->SetEnd( VECTOR2I( 1000000, 0 ) );

        topPour = new ZONE( &board );
        topPour->SetLayer( F_Cu );
        bottomPour = new ZONE( &board );
        bottomPour->SetLayer( B_Cu );

        topPart = new FOOTPRINT( &board );
        topPart->SetLayer( F_Cu );
        topPad = new PAD( topPart );
        topPad->SetLayerSet( PAD::SMDMask() );
        topPad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( 1000000, 1000000 ) );
        topPart->Add( topPad );

        backPart = new FOOTPRINT( &board );
        backPart->SetLayer( B_Cu );
        backRing = new PCB_SHAPE( backPart, SHAPE_T::CIRCLE );
        backRing->SetLayer( B_SilkS );
        backRing->SetCenter( CLICK_POINT );
        backRing->SetEnd( VECTOR2I( 500000, 0 ) );
        backRing->SetStroke( STROKE_PARAMS( 200000 ) );
        backPart->Add( backRing );

        board.Add( topTrack );
        board.Add( bottomTrack );
        board.Add( topPour );
        board.Add( bottomPour );
        board.Add( topPart );
        board.Add( backPart );
    }

    std::vector<BOARD_ITEM*> collected() const
    {
        // the order a collector delivers: arbitrary with respect to layers and kinds
        return { bottomPour, topPour, backPart, bottomTrack, topPart, topTrack };
    }

    BOARD      board;
    PCB_TRACK* topTrack;
    PCB_TRACK* bottomTrack;
    ZONE*      topPour;
    ZONE*      bottomPour;
    FOOTPRINT* topPart;
    PAD*       topPad;
    FOOTPRINT* backPart;
    PCB_SHAPE* backRing;
};
} // namespace


BOOST_AUTO_TEST_SUITE( ClickCandidates )


BOOST_FIXTURE_TEST_CASE( TopCopperActivePrefersTopItems, CLICK_FIXTURE )
{
    std::vector<BOARD_ITEM*> ordered = CLICK_CANDIDATES::Order( collected(), F_Cu, CLICK_POINT, ACCURACY );

    // the part's pad region, then the track, before the pour; then the bottom items, track before pour
    std::vector<BOARD_ITEM*> expected = { topTrack, topPart, topPour, bottomTrack, backPart, bottomPour };
    BOOST_CHECK( ordered == expected );
}


BOOST_FIXTURE_TEST_CASE( BottomCopperActivePrefersBottomItems, CLICK_FIXTURE )
{
    std::vector<BOARD_ITEM*> ordered = CLICK_CANDIDATES::Order( collected(), B_Cu, CLICK_POINT, ACCURACY );

    std::vector<BOARD_ITEM*> expected = { bottomTrack, bottomPour, topTrack, backPart, topPart, topPour };
    BOOST_CHECK( ordered == expected );
}


BOOST_FIXTURE_TEST_CASE( BottomOverlayActiveReachesTheBackPartsRing, CLICK_FIXTURE )
{
    std::vector<BOARD_ITEM*> ordered = CLICK_CANDIDATES::Order( collected(), B_SilkS, VECTOR2I( 500000, 0 ), ACCURACY );

    // the back part is the only item with something on the bottom overlay under the point, and a part comes
    // before a pour
    BOOST_REQUIRE( !ordered.empty() );
    BOOST_CHECK( ordered.front() == backPart );
}


BOOST_FIXTURE_TEST_CASE( AnItemOnNoActiveLayerKeepsKindOrder, CLICK_FIXTURE )
{
    std::vector<BOARD_ITEM*> ordered = CLICK_CANDIDATES::Order( collected(), F_SilkS, CLICK_POINT, ACCURACY );

    // nothing is on the top overlay: the kinds decide, pads and tracks, parts, then pours
    std::vector<BOARD_ITEM*> expected = { bottomTrack, topTrack, backPart, topPart, bottomPour, topPour };
    BOOST_CHECK( ordered == expected );
}


BOOST_FIXTURE_TEST_CASE( AFootprintOnlyCountsWhereItsLayerItemLies, CLICK_FIXTURE )
{
    // away from the pad the top part has nothing on F.Cu under the click, so the top track and pour lead it
    std::vector<BOARD_ITEM*> ordered = CLICK_CANDIDATES::Order( collected(), F_Cu, VECTOR2I( 5000000, 0 ), ACCURACY );
    BOOST_REQUIRE_EQUAL( ordered.size(), 6u );
    BOOST_CHECK( ordered[0] == topTrack );
    BOOST_CHECK( ordered[1] == topPour );
}


BOOST_FIXTURE_TEST_CASE( AClickOnAPartsPadSelectsThePart, CLICK_FIXTURE )
{
    // the collector delivers the pad, the part and the part's pour-side neighbors
    std::vector<BOARD_ITEM*> items = { topPour, topPad, topPart };
    std::vector<BOARD_ITEM*> ordered = CLICK_CANDIDATES::Order( items, F_Cu, CLICK_POINT, ACCURACY );

    // a part over a pour gets the part first, and the pad is not a candidate of its own
    std::vector<BOARD_ITEM*> expected = { topPart, topPour };
    BOOST_CHECK( ordered == expected );

    // the pad alone still leads to its part
    ordered = CLICK_CANDIDATES::Order( { topPour, topPad }, F_Cu, CLICK_POINT, ACCURACY );
    BOOST_CHECK( ordered == expected );

    // cycling visits the part, then the pour, then wraps
    CLICK_CYCLE cycle;
    BOOST_CHECK( cycle.Next( CLICK_POINT, ordered, 100 ) == topPart );
    BOOST_CHECK( cycle.Next( CLICK_POINT, ordered, 100 ) == topPour );
    BOOST_CHECK( cycle.Next( CLICK_POINT, ordered, 100 ) == topPart );
}


BOOST_FIXTURE_TEST_CASE( APartsChildOnTheActiveLayerMakesThePartActive, CLICK_FIXTURE )
{
    // the click is off the part's own hit area, so only the child's layer can put it ahead of the bottom track
    std::vector<BOARD_ITEM*> ordered =
            CLICK_CANDIDATES::Order( { bottomTrack, backRing }, B_SilkS, VECTOR2I( 5000000, 0 ), ACCURACY );
    std::vector<BOARD_ITEM*> expected = { backPart, bottomTrack };
    BOOST_CHECK( ordered == expected );
}


BOOST_FIXTURE_TEST_CASE( AFreePadIsSelectedAsAPad, CLICK_FIXTURE )
{
    PAD* freePad = new PAD( static_cast<FOOTPRINT*>( nullptr ) ); // no parent footprint
    freePad->SetLayerSet( PAD::SMDMask() );

    std::vector<BOARD_ITEM*> ordered =
            CLICK_CANDIDATES::Order( { topPour, topPart, freePad }, F_Cu, CLICK_POINT, ACCURACY );
    std::vector<BOARD_ITEM*> expected = { freePad, topPart, topPour };
    BOOST_CHECK( ordered == expected );
    delete freePad;
}


BOOST_FIXTURE_TEST_CASE( TheFootprintEditorKeepsPadsAsObjects, CLICK_FIXTURE )
{
    std::vector<BOARD_ITEM*> ordered =
            CLICK_CANDIDATES::Order( { topPour, topPart, topPad }, F_Cu, CLICK_POINT, ACCURACY, false );
    std::vector<BOARD_ITEM*> expected = { topPad, topPart, topPour };
    BOOST_CHECK( ordered == expected );
}


BOOST_AUTO_TEST_CASE( OrderingIsStableAndHandlesEmpty )
{
    BOOST_CHECK( CLICK_CANDIDATES::Order( {}, F_Cu, CLICK_POINT, ACCURACY ).empty() );

    BOARD      board;
    PCB_TRACK* first = new PCB_TRACK( &board );
    PCB_TRACK* second = new PCB_TRACK( &board );
    first->SetLayer( F_Cu );
    second->SetLayer( F_Cu );

    std::vector<BOARD_ITEM*> ordered = CLICK_CANDIDATES::Order( { second, first }, F_Cu, CLICK_POINT, ACCURACY );
    BOOST_CHECK( ordered[0] == second && ordered[1] == first );
    delete first;
    delete second;
}


BOOST_FIXTURE_TEST_CASE( RepeatedClicksCycleAndWrap, CLICK_FIXTURE )
{
    std::vector<BOARD_ITEM*> ordered = CLICK_CANDIDATES::Order( collected(), F_Cu, CLICK_POINT, ACCURACY );
    CLICK_CYCLE              cycle;
    BOOST_CHECK_EQUAL( cycle.Index(), -1 );

    for( size_t turn = 0; turn < ordered.size() * 2; ++turn )
    {
        BOARD_ITEM* taken = cycle.Next( CLICK_POINT, ordered, 100 );
        BOOST_CHECK( taken == ordered[turn % ordered.size()] );
    }
}


BOOST_FIXTURE_TEST_CASE( AMovedClickOrAnotherSetStartsOver, CLICK_FIXTURE )
{
    std::vector<BOARD_ITEM*> ordered = CLICK_CANDIDATES::Order( collected(), F_Cu, CLICK_POINT, ACCURACY );
    CLICK_CYCLE              cycle;

    BOOST_CHECK( cycle.Next( CLICK_POINT, ordered, 100 ) == ordered[0] );
    BOOST_CHECK( cycle.Next( VECTOR2I( 50, 50 ), ordered, 100 ) == ordered[1] ); // within slop: same spot

    BOOST_CHECK( cycle.Next( VECTOR2I( 5000, 0 ), ordered, 100 ) == ordered[0] ); // moved away

    BOOST_CHECK( cycle.Next( VECTOR2I( 5000, 0 ), ordered, 100 ) == ordered[1] );
    std::vector<BOARD_ITEM*> other = CLICK_CANDIDATES::Order( collected(), B_Cu, CLICK_POINT, ACCURACY );
    BOOST_CHECK( cycle.Next( VECTOR2I( 5000, 0 ), other, 100 ) == other[0] ); // layer changed: other order

    cycle.Next( VECTOR2I( 5000, 0 ), other, 100 );
    cycle.Reset();
    BOOST_CHECK( cycle.Next( VECTOR2I( 5000, 0 ), other, 100 ) == other[0] );
    BOOST_CHECK_EQUAL( cycle.Index(), 0 );
}


BOOST_AUTO_TEST_SUITE_END()
