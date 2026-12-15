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
#include <board_commit.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_field.h>
#include <pcb_shape.h>
#include <pcb_utils/board_test_utils.h>
#include <tool/tool_manager.h>
#include <update_from_libraries_apply.h>
#include <zones.h>

// Update From PCB Libraries' Component(s) Update Options (#303, Altium's T L): what an update takes from the library
// and what the board keeps when a box is not ticked.

namespace
{

PCB_SHAPE* addLine( FOOTPRINT* aFootprint, PCB_LAYER_ID aLayer, int aY )
{
    PCB_SHAPE* line = new PCB_SHAPE( aFootprint, SHAPE_T::SEGMENT );
    line->SetLayer( aLayer );
    line->SetStart( VECTOR2I( 0, aY ) );
    line->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 3 ), aY ) );
    aFootprint->Add( line );
    return line;
}


PAD* addPad( FOOTPRINT* aFootprint )
{
    PAD* pad = new PAD( aFootprint );
    pad->SetNumber( wxS( "1" ) );
    pad->SetAttribute( PAD_ATTRIB::SMD );
    pad->SetLayerSet( PAD::SMDMask() );
    pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );
    aFootprint->Add( pad );
    return pad;
}


struct APPLY_FIXTURE
{
    APPLY_FIXTURE()
    {
        m_manager.SetEnvironment( &m_board, nullptr, nullptr, nullptr, nullptr );
        m_tool = new KI_TEST::DUMMY_TOOL();
        m_manager.RegisterTool( m_tool );

        // The board's copy: a silkscreen line at 1 mm, a fabrication line at 2 mm, a pad with overrides
        m_existing = new FOOTPRINT( &m_board );
        m_existing->SetFPID( LIB_ID( wxS( "parts" ), wxS( "part" ) ) );
        addLine( m_existing, F_SilkS, pcbIUScale.mmToIU( 1 ) );
        addLine( m_existing, F_Fab, pcbIUScale.mmToIU( 2 ) );
        PAD* pad = addPad( m_existing );
        pad->SetLocalSolderMaskMargin( pcbIUScale.mmToIU( 0.2 ) );
        pad->SetLocalZoneConnection( PADSTACK::ALL_LAYERS, ZONE_CONNECTION::FULL );
        m_board.Add( m_existing );
        m_board.BuildConnectivity();
    }

    /// The library's copy: its lines moved to 5 and 6 mm, a pad with no overrides
    FOOTPRINT* library()
    {
        FOOTPRINT* fresh = new FOOTPRINT( &m_board );
        fresh->SetFPID( m_existing->GetFPID() );
        addLine( fresh, F_SilkS, pcbIUScale.mmToIU( 5 ) );
        addLine( fresh, F_Fab, pcbIUScale.mmToIU( 6 ) );
        addPad( fresh );
        return fresh;
    }

    FOOTPRINT* update( const FOOTPRINT_UPDATE_OPTIONS& aOptions )
    {
        FOOTPRINT*   fresh = library();
        BOARD_COMMIT commit( m_tool );
        UpdateFootprintFromLibrary( m_board, m_existing, fresh, commit, FLIP_DIRECTION::TOP_BOTTOM, aOptions );
        commit.Push( wxS( "Update From PCB Libraries" ) );
        return fresh;
    }

    static int lineYOnLayer( const FOOTPRINT& aFootprint, PCB_LAYER_ID aLayer )
    {
        for( const BOARD_ITEM* item : aFootprint.GraphicalItems() )
        {
            if( item->Type() == PCB_SHAPE_T && item->GetLayer() == aLayer )
                return static_cast<const PCB_SHAPE*>( item )->GetStart().y;
        }

        return -1;
    }

    BOARD                m_board;
    TOOL_MANAGER         m_manager;
    KI_TEST::DUMMY_TOOL* m_tool;
    FOOTPRINT*           m_existing;
};

} // namespace


BOOST_FIXTURE_TEST_SUITE( UpdateFromLibrariesApply, APPLY_FIXTURE )


BOOST_AUTO_TEST_CASE( SilkscreenAndMechanicalLayersAreClassifiedApart )
{
    BOOST_CHECK( ClassifyUpdateLayer( F_SilkS ) == UPDATE_LAYER_CLASS::SILKSCREEN );
    BOOST_CHECK( ClassifyUpdateLayer( B_Fab ) == UPDATE_LAYER_CLASS::MECHANICAL );
    BOOST_CHECK( ClassifyUpdateLayer( F_CrtYd ) == UPDATE_LAYER_CLASS::MECHANICAL );
    BOOST_CHECK( ClassifyUpdateLayer( F_Cu ) == UPDATE_LAYER_CLASS::OTHER );
    BOOST_CHECK( ClassifyUpdateLayer( F_Mask ) == UPDATE_LAYER_CLASS::OTHER );
}


BOOST_AUTO_TEST_CASE( EveryBoxTickedTakesEverythingFromTheLibrary )
{
    FOOTPRINT* updated = update( FOOTPRINT_UPDATE_OPTIONS() );

    BOOST_CHECK_EQUAL( lineYOnLayer( *updated, F_SilkS ), pcbIUScale.mmToIU( 5 ) );
    BOOST_CHECK_EQUAL( lineYOnLayer( *updated, F_Fab ), pcbIUScale.mmToIU( 6 ) );

    const PAD* pad = updated->Pads().front();
    BOOST_CHECK( !pad->GetLocalSolderMaskMargin().has_value() );
    BOOST_CHECK( pad->GetLocalZoneConnection( PADSTACK::ALL_LAYERS ) != ZONE_CONNECTION::FULL );
}


BOOST_AUTO_TEST_CASE( AnUntickedLayerClassKeepsTheBoardsGraphics )
{
    FOOTPRINT_UPDATE_OPTIONS options;
    options.m_isSilkscreenUpdated = false;

    FOOTPRINT* updated = update( options );

    BOOST_CHECK_EQUAL( lineYOnLayer( *updated, F_SilkS ), pcbIUScale.mmToIU( 1 ) );
    BOOST_CHECK_EQUAL( lineYOnLayer( *updated, F_Fab ), pcbIUScale.mmToIU( 6 ) );
}


BOOST_AUTO_TEST_CASE( UntickedPadAttributesKeepTheBoardPadsOverrides )
{
    FOOTPRINT_UPDATE_OPTIONS options;
    options.m_isSolderMaskExpansionUpdated = false;
    options.m_isThermalReliefUpdated = false;

    const PAD* pad = update( options )->Pads().front();

    BOOST_REQUIRE( pad->GetLocalSolderMaskMargin().has_value() );
    BOOST_CHECK_EQUAL( pad->GetLocalSolderMaskMargin().value(), pcbIUScale.mmToIU( 0.2 ) );
    BOOST_CHECK( pad->GetLocalZoneConnection( PADSTACK::ALL_LAYERS ) == ZONE_CONNECTION::FULL );
}


BOOST_AUTO_TEST_CASE( AMovedDesignatorKeepsItsPlace )
{
    VECTOR2I moved = m_existing->Reference().GetFPRelativePosition() + VECTOR2I( pcbIUScale.mmToIU( 4 ), 0 );
    m_existing->Reference().SetFPRelativePosition( moved );

    FOOTPRINT* updated = update( FOOTPRINT_UPDATE_OPTIONS() );

    BOOST_CHECK_EQUAL( updated->Reference().GetFPRelativePosition().x, moved.x );
}


BOOST_AUTO_TEST_SUITE_END()
