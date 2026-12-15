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
#include <memory>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <footprint.h>
#include <footprint_library_diff.h>
#include <pad.h>
#include <pcb_field.h>
#include <pcb_shape.h>
#include <units_provider.h>

// The comparison behind Update From PCB Libraries (#303, Altium's T L): what differs between a board footprint and
// its library footprint, primitive by primitive, as Altium lists it ("PCB: ..." and "Library: ..." per layer).

namespace
{

struct DIFF_FIXTURE
{
    DIFF_FIXTURE() :
            m_board( std::make_unique<BOARD>() ),
            m_units( pcbIUScale, EDA_UNITS::MM )
    {
        m_footprint = new FOOTPRINT( m_board.get() );
        m_board->Add( m_footprint );

        // A two-pad through-hole footprint with a silkscreen line, like the one the Altium capture placed
        for( int ii = 0; ii < 2; ++ii )
        {
            PAD* pad = new PAD( m_footprint );
            pad->SetNumber( wxString::Format( wxS( "%d" ), ii + 1 ) );
            pad->SetAttribute( PAD_ATTRIB::PTH );
            pad->SetLayerSet( PAD::PTHMask() );
            pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
            pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1.6 ), pcbIUScale.mmToIU( 1.6 ) ) );
            pad->SetDrillSize( VECTOR2I( pcbIUScale.mmToIU( 0.8 ), pcbIUScale.mmToIU( 0.8 ) ) );
            pad->SetFPRelativePosition( VECTOR2I( pcbIUScale.mmToIU( 2.54 * ii ), 0 ) );
            m_footprint->Add( pad );
        }

        PCB_SHAPE* line = new PCB_SHAPE( m_footprint, SHAPE_T::SEGMENT );
        line->SetLayer( F_SilkS );
        line->SetStart( VECTOR2I( pcbIUScale.mmToIU( -1 ), pcbIUScale.mmToIU( -1.5 ) ) );
        line->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 3.54 ), pcbIUScale.mmToIU( -1.5 ) ) );
        m_footprint->Add( line );

        m_footprint->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 50 ), pcbIUScale.mmToIU( 40 ) ) );

        // The library's copy is the footprint as it was placed, at the library's origin and orientation
        m_library.reset( static_cast<FOOTPRINT*>( m_footprint->Clone() ) );
        m_library->SetParent( nullptr );
        m_library->SetPosition( VECTOR2I( 0, 0 ) );
    }

    FOOTPRINT_LIBRARY_DIFF diff( const FOOTPRINT_DIFF_LAYERS& aLayers = FOOTPRINT_DIFF_LAYERS() )
    {
        return DiffFootprintWithLibrary( *m_footprint, *m_library, aLayers, m_units );
    }

    PAD* pad( const wxString& aNumber )
    {
        for( PAD* pad : m_footprint->Pads() )
        {
            if( pad->GetNumber() == aNumber )
                return pad;
        }

        return nullptr;
    }

    std::unique_ptr<BOARD>     m_board;
    FOOTPRINT*                 m_footprint;
    std::unique_ptr<FOOTPRINT> m_library;
    UNITS_PROVIDER             m_units;
};

} // namespace


BOOST_FIXTURE_TEST_SUITE( FootprintLibraryDiff, DIFF_FIXTURE )


BOOST_AUTO_TEST_CASE( AFootprintAsItsLibraryHasItMatches )
{
    BOOST_CHECK( diff().IsMatch() );
}


BOOST_AUTO_TEST_CASE( AMovedPadIsListedOnceForEachCopyOnItsLayersAndUnderPadHoles )
{
    PAD* moved = pad( wxS( "2" ) );
    moved->SetFPRelativePosition( moved->GetFPRelativePosition() + VECTOR2I( pcbIUScale.mmToIU( 0.5 ), 0 ) );

    FOOTPRINT_LIBRARY_DIFF result = diff();

    BOOST_REQUIRE_EQUAL( result.m_primitives.size(), 2u );
    BOOST_CHECK( result.m_primitives[0].m_side == FOOTPRINT_DIFF_SIDE::BOARD );
    BOOST_CHECK( result.m_primitives[1].m_side == FOOTPRINT_DIFF_SIDE::LIBRARY );

    for( const FOOTPRINT_DIFF_PRIMITIVE& primitive : result.m_primitives )
    {
        BOOST_CHECK_EQUAL( primitive.m_objectType, wxString( wxS( "Pad" ) ) );
        BOOST_CHECK_EQUAL( primitive.m_identifier, wxString( wxS( "2" ) ) );
        BOOST_CHECK( primitive.m_detail.Contains( wxS( "Multi-Layer" ) ) );
    }

    BOOST_CHECK( result.m_primitives[0].m_detail.StartsWith( wxS( "PCB: " ) ) );
    BOOST_CHECK( result.m_primitives[1].m_detail.StartsWith( wxS( "Library: " ) ) );
    BOOST_CHECK_EQUAL( result.CountOnLayer( F_Cu ), 2 );
    BOOST_CHECK_EQUAL( result.CountOnLayer( B_Cu ), 2 );
    BOOST_CHECK_EQUAL( result.CountOnLayer( F_Mask ), 2 );
    BOOST_CHECK_EQUAL( result.CountPadHoles(), 2 );
    BOOST_CHECK_EQUAL( result.CountOnLayer( F_SilkS ), 0 );
}


BOOST_AUTO_TEST_CASE( AnAddedTrackIsListedForTheBoardAlone )
{
    PCB_SHAPE* track = new PCB_SHAPE( m_footprint, SHAPE_T::SEGMENT );
    track->SetLayer( F_Cu );
    track->SetStart( m_footprint->GetPosition() );
    track->SetEnd( m_footprint->GetPosition() + VECTOR2I( pcbIUScale.mmToIU( 2.54 ), 0 ) );
    m_footprint->Add( track );

    FOOTPRINT_LIBRARY_DIFF result = diff();

    BOOST_REQUIRE_EQUAL( result.m_primitives.size(), 1u );
    BOOST_CHECK( result.m_primitives[0].m_side == FOOTPRINT_DIFF_SIDE::BOARD );
    BOOST_CHECK_EQUAL( result.m_primitives[0].m_objectType, wxString( wxS( "Track" ) ) );
    BOOST_CHECK_EQUAL( result.CountOnLayer( F_Cu ), 1 );

    std::vector<PCB_LAYER_ID> layers = result.LayersWithDifferences();
    BOOST_REQUIRE_EQUAL( layers.size(), 1u );
    BOOST_CHECK_EQUAL( layers[0], F_Cu );
}


BOOST_AUTO_TEST_CASE( AMovedDesignatorIsTheBoardsOwnAndNoDifference )
{
    PCB_FIELD& reference = m_footprint->Reference();
    reference.SetFPRelativePosition( reference.GetFPRelativePosition() + VECTOR2I( pcbIUScale.mmToIU( 3 ), 0 ) );

    BOOST_CHECK( diff().IsMatch() );
}


BOOST_AUTO_TEST_CASE( AFootprintTurnedAndFlippedOnTheBoardStillMatches )
{
    m_footprint->SetOrientation( ANGLE_90 );
    m_footprint->Flip( m_footprint->GetPosition(), FLIP_DIRECTION::TOP_BOTTOM );

    BOOST_CHECK( diff().IsMatch() );
}


BOOST_AUTO_TEST_CASE( OnlyTheIncludedLayersAreCompared )
{
    PCB_SHAPE* track = new PCB_SHAPE( m_footprint, SHAPE_T::SEGMENT );
    track->SetLayer( F_Cu );
    track->SetStart( m_footprint->GetPosition() );
    track->SetEnd( m_footprint->GetPosition() + VECTOR2I( pcbIUScale.mmToIU( 2.54 ), 0 ) );
    m_footprint->Add( track );

    FOOTPRINT_DIFF_LAYERS silkscreenOnly;
    silkscreenOnly.m_layers = LSET( { F_SilkS } );
    silkscreenOnly.m_isPadHolesIncluded = false;

    BOOST_CHECK( diff( silkscreenOnly ).IsMatch() );
}


BOOST_AUTO_TEST_CASE( ALibraryPrimitiveMissingOnTheBoardIsListedForTheLibrary )
{
    BOARD_ITEM* line = nullptr;

    for( BOARD_ITEM* item : m_footprint->GraphicalItems() )
    {
        if( item->Type() == PCB_SHAPE_T )
            line = item;
    }

    BOOST_REQUIRE( line );
    m_footprint->Remove( line );
    delete line;

    FOOTPRINT_LIBRARY_DIFF result = diff();

    BOOST_REQUIRE_EQUAL( result.m_primitives.size(), 1u );
    BOOST_CHECK( result.m_primitives[0].m_side == FOOTPRINT_DIFF_SIDE::LIBRARY );
    BOOST_CHECK_EQUAL( result.m_primitives[0].m_objectType, wxString( wxS( "Line" ) ) );
    BOOST_CHECK_EQUAL( result.CountOnLayer( F_SilkS ), 1 );
}


BOOST_AUTO_TEST_SUITE_END()
