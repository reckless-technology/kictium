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
 * @file test_zone_new_pour.cpp
 *
 * The Polygon Pour Manager's New Polygon from... (#298): a pour copied from the selected one, and a pour that follows
 * the board's outline, and the manager's list taking a new pour as the one of lowest priority.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <netinfo.h>
#include <pcb_shape.h>
#include <zone.h>
#include <zone_manager/zone_new_pour.h>
#include <zone_pour_state.h>
#include <zone_settings_bag.h>

#include <memory>


namespace
{

int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// A 20 mm square board with a round cut-out 4 mm across in its middle, and the net GND
struct NEW_POUR_BOARD
{
    BOARD         m_board;
    NETINFO_ITEM* m_gnd = nullptr;

    NEW_POUR_BOARD()
    {
        PCB_SHAPE* edge = new PCB_SHAPE( &m_board, SHAPE_T::RECTANGLE );
        edge->SetLayer( Edge_Cuts );
        edge->SetStart( VECTOR2I( 0, 0 ) );
        edge->SetEnd( VECTOR2I( mm( 20 ), mm( 20 ) ) );
        m_board.Add( edge );

        PCB_SHAPE* cutout = new PCB_SHAPE( &m_board, SHAPE_T::CIRCLE );
        cutout->SetLayer( Edge_Cuts );
        cutout->SetCenter( VECTOR2I( mm( 10 ), mm( 10 ) ) );
        cutout->SetEnd( VECTOR2I( mm( 12 ), mm( 10 ) ) );
        m_board.Add( cutout );

        m_gnd = new NETINFO_ITEM( &m_board, wxS( "GND" ), 1 );
        m_board.Add( m_gnd );
    }

    ZONE* addPour( PCB_LAYER_ID aLayer, const wxString& aName, unsigned aPriority )
    {
        ZONE* zone = new ZONE( &m_board );
        zone->SetLayer( aLayer );
        zone->SetNet( m_gnd );
        zone->SetZoneName( aName );
        zone->SetAssignedPriority( aPriority );
        zone->AppendCorner( VECTOR2I( mm( 2 ), mm( 2 ) ), -1 );
        zone->AppendCorner( VECTOR2I( mm( 8 ), mm( 2 ) ), -1 );
        zone->AppendCorner( VECTOR2I( mm( 8 ), mm( 8 ) ), -1 );
        zone->AppendCorner( VECTOR2I( mm( 2 ), mm( 8 ) ), -1 );
        m_board.Add( zone );
        return zone;
    }
};

} // namespace


BOOST_AUTO_TEST_SUITE( NewPourFrom )


// Selected Polygon: the same outline, layer, net, settings and class, as a new pour of its own id that is unpoured,
// neither shelved nor locked, and so listed as modified
BOOST_AUTO_TEST_CASE( ACopyOfAPourIsANewUnpouredPourWithItsSettings )
{
    NEW_POUR_BOARD board;
    ZONE*          pour = board.addPour( B_Cu, wxS( "GND Bottom" ), 3 );

    pour->SetLocalClearance( mm( 0.3 ) );
    pour->SetPourClass( wxS( "Analog" ) );
    pour->SetFilledPolysList( B_Cu, *pour->Outline() );
    pour->SetIsFilled( true );
    pour->SetNeedRefill( false );
    pour->SetLocked( true );
    pour->SetShelved( true );

    std::unique_ptr<ZONE> copy = POLYGON_POURS::NewPourFromPour( *pour );

    BOOST_CHECK( copy->m_Uuid != pour->m_Uuid );
    BOOST_CHECK( copy->GetLayerSet() == pour->GetLayerSet() );
    BOOST_CHECK_EQUAL( copy->GetNetCode(), board.m_gnd->GetNetCode() );
    BOOST_CHECK_EQUAL( copy->GetLocalClearance().value_or( 0 ), mm( 0.3 ) );
    BOOST_CHECK_EQUAL( copy->GetPourClass(), wxS( "Analog" ) );
    BOOST_CHECK_EQUAL( copy->Outline()->Area(), pour->Outline()->Area() );
    BOOST_CHECK( !copy->IsFilled() );
    BOOST_CHECK( !copy->IsLocked() );
    BOOST_CHECK( !copy->IsShelved() );
    BOOST_CHECK( POLYGON_POURS::IsModified( *copy ) );

    // The pour copied from is left as it was
    BOOST_CHECK( pour->IsFilled() );
    BOOST_CHECK( pour->IsShelved() );
}


// Board Outline: the board's outer outline, its cut-out left out, on the current layer with the board's default
// settings and no net; or, with a pour selected, on its layers with its net and class
BOOST_AUTO_TEST_CASE( ABoardOutlinePourFollowsTheBoard )
{
    NEW_POUR_BOARD board;

    std::unique_ptr<ZONE> plain = POLYGON_POURS::NewPourFromBoardOutline( board.m_board, In1_Cu, nullptr );

    BOOST_REQUIRE( plain );
    BOOST_CHECK_EQUAL( plain->Outline()->OutlineCount(), 1 );
    BOOST_CHECK_EQUAL( plain->Outline()->HoleCount( 0 ), 0 );
    BOOST_CHECK_CLOSE( plain->Outline()->Area(), static_cast<double>( mm( 20 ) ) * mm( 20 ), 0.01 );
    BOOST_CHECK( plain->GetLayerSet() == LSET( { In1_Cu } ) );
    BOOST_CHECK_EQUAL( plain->GetNetCode(), 0 );
    BOOST_CHECK( !plain->GetIsRuleArea() );
    BOOST_CHECK( POLYGON_POURS::IsModified( *plain ) );

    ZONE* pour = board.addPour( B_Cu, wxS( "GND Bottom" ), 0 );
    pour->SetPourClass( wxS( "Analog" ) );

    std::unique_ptr<ZONE> fromPour = POLYGON_POURS::NewPourFromBoardOutline( board.m_board, In1_Cu, pour );

    BOOST_REQUIRE( fromPour );
    BOOST_CHECK( fromPour->GetLayerSet() == LSET( { B_Cu } ) );
    BOOST_CHECK_EQUAL( fromPour->GetNetCode(), board.m_gnd->GetNetCode() );
    BOOST_CHECK_EQUAL( fromPour->GetPourClass(), wxS( "Analog" ) );
    BOOST_CHECK_CLOSE( fromPour->Outline()->Area(), static_cast<double>( mm( 20 ) ) * mm( 20 ), 0.01 );

    // A board with no outline has none to follow
    BOARD empty;
    BOOST_CHECK( !POLYGON_POURS::NewPourFromBoardOutline( empty, F_Cu, nullptr ) );
}


// The manager's list takes a new pour as the one of lowest priority, each other pour moving up one, and OK gives the
// board's pours those priorities
BOOST_AUTO_TEST_CASE( TheManagerTakesANewPourAsTheLowestPriority )
{
    NEW_POUR_BOARD board;
    ZONE*          high = board.addPour( F_Cu, wxS( "High" ), 1 );
    ZONE*          low = board.addPour( F_Cu, wxS( "Low" ), 0 );

    ZONE_SETTINGS_BAG bag( &board.m_board );

    std::unique_ptr<ZONE> copy = POLYGON_POURS::NewPourFromPour( *low );
    ZONE*                 added = copy.release();

    board.m_board.Add( added, ADD_MODE::APPEND, true );

    ZONE* clone = bag.AddZone( added );

    BOOST_REQUIRE( clone );
    BOOST_CHECK_EQUAL( bag.GetClonedZoneList().size(), 3u );
    BOOST_CHECK( bag.GetZonesCloneMap().at( added ).get() == clone );

    bag.UpdateClonedZones();

    BOOST_CHECK_EQUAL( clone->GetAssignedPriority(), 0u );
    BOOST_CHECK_EQUAL( bag.GetZonesCloneMap().at( high )->GetAssignedPriority(), 2u );
    BOOST_CHECK_EQUAL( bag.GetZonesCloneMap().at( low )->GetAssignedPriority(), 1u );
    BOOST_CHECK( bag.GetZonesCloneMap().at( low )->HigherPriority( clone ) );
}


BOOST_AUTO_TEST_SUITE_END()
