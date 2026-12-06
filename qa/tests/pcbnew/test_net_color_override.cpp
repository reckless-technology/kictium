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
 * @file test_net_color_override.cpp
 * Net color override (#223): F5 switches it on and off, the painter draws a net in its own color only while it is on
 * and not switched off for that net, and the highlight line of the heads-up display says the net's name, length and
 * pad count.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <hotkey_defaults.h>
#include <project/board_project_settings.h>
#include <board.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_painter.h>
#include <pcb_track.h>
#include <settings/color_settings.h>
#include <base_units.h>
#include <widgets/pcb_heads_up_model.h>
#include <tool/action_manager.h>
#include <tools/pcb_actions.h>


namespace
{
const KIGFX::COLOR4D layerColor( 0.5, 0.5, 0.5, 1.0 );
const KIGFX::COLOR4D netColor( 1.0, 0.25, 0.0, 1.0 );


struct OVERRIDE_BOARD
{
    OVERRIDE_BOARD()
    {
        board.SetCopperLayerCount( 2 );

        net = new NETINFO_ITEM( &board, wxS( "SIG" ), 1 );
        board.Add( net );

        track = new PCB_TRACK( &board );
        track->SetStart( VECTOR2I( 0, 0 ) );
        track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 10 ), 0 ) );
        track->SetWidth( pcbIUScale.mmToIU( 0.4 ) );
        track->SetLayer( F_Cu );
        track->SetNet( net );
        board.Add( track );

        for( int i = 0; i < PCB_LAYER_ID_COUNT; i++ )
            colors.SetColor( i, layerColor );

        settings.LoadColors( &colors );
        settings.GetNetColorMap()[net->GetNetCode()] = netColor;
    }

    BOARD                      board;
    NETINFO_ITEM*              net;
    PCB_TRACK*                 track;
    COLOR_SETTINGS             colors;
    KIGFX::PCB_RENDER_SETTINGS settings;
};
} // namespace


BOOST_AUTO_TEST_SUITE( NetColorOverride )


BOOST_AUTO_TEST_CASE( F5TogglesTheOverrideOnAndOff )
{
    BOOST_CHECK( ToggledNetColorOverride( NET_COLOR_MODE::RATSNEST ) == NET_COLOR_MODE::ALL );
    BOOST_CHECK( ToggledNetColorOverride( NET_COLOR_MODE::OFF ) == NET_COLOR_MODE::ALL );
    BOOST_CHECK( ToggledNetColorOverride( NET_COLOR_MODE::ALL ) == NET_COLOR_MODE::RATSNEST );

    // Twice is where it started
    BOOST_CHECK( ToggledNetColorOverride( ToggledNetColorOverride( NET_COLOR_MODE::RATSNEST ) )
                 == NET_COLOR_MODE::RATSNEST );
}


BOOST_AUTO_TEST_CASE( F5IsTheTogglesKeyAndNothingElseHoldsIt )
{
    BOOST_CHECK_EQUAL( PCB_ACTIONS::netColorOverrideToggle.GetName(), "pcbnew.Control.netColorOverrideToggle" );

    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    BOOST_CHECK_EQUAL( layer.m_bindings.at( "pcbnew.Control.netColorOverrideToggle" ).first,
                       static_cast<int>( WXK_F5 ) );

    for( const auto& [name, keys] : layer.m_bindings )
    {
        if( name != "pcbnew.Control.netColorOverrideToggle" && name.starts_with( "pcbnew." ) )
            BOOST_CHECK_MESSAGE( keys.first != WXK_F5 && keys.second != WXK_F5, name << " also holds F5" );
    }
}


BOOST_FIXTURE_TEST_CASE( ThePainterUsesTheNetsColorOnlyWhileTheOverrideIsOn, OVERRIDE_BOARD )
{
    settings.SetNetColorMode( NET_COLOR_MODE::RATSNEST );
    BOOST_CHECK( settings.GetColor( track, F_Cu ) == layerColor );

    settings.SetNetColorMode( ToggledNetColorOverride( settings.GetNetColorMode() ) );
    BOOST_CHECK( settings.GetColor( track, F_Cu ) == netColor );

    settings.SetNetColorMode( ToggledNetColorOverride( settings.GetNetColorMode() ) );
    BOOST_CHECK( settings.GetColor( track, F_Cu ) == layerColor );
}


BOOST_FIXTURE_TEST_CASE( ANetSwitchedOffKeepsTheLayersColorWhileTheOverrideIsOn, OVERRIDE_BOARD )
{
    settings.SetNetColorMode( NET_COLOR_MODE::ALL );
    BOOST_CHECK( settings.IsNetColorOverrideApplied( 1 ) );

    settings.GetNetsWithoutColorOverride().insert( 1 );
    BOOST_CHECK( !settings.IsNetColorOverrideApplied( 1 ) );
    BOOST_CHECK( settings.GetColor( track, F_Cu ) == layerColor );

    settings.GetNetsWithoutColorOverride().erase( 1 );
    BOOST_CHECK( settings.GetColor( track, F_Cu ) == netColor );

    // The color is the one Appearance > Nets keeps: no second store was made
    BOOST_CHECK( settings.GetNetColorMap().at( 1 ) == netColor );
}


BOOST_FIXTURE_TEST_CASE( TheHeadsUpHighlightGivesNameLengthAndNodeCount, OVERRIDE_BOARD )
{
    for( VECTOR2I position : { VECTOR2I( 0, 0 ), VECTOR2I( pcbIUScale.mmToIU( 10 ), 0 ) } )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetPosition( position );

        PAD* pad = new PAD( footprint );
        pad->SetPosition( position );
        pad->SetSize( F_Cu, VECTOR2I( pcbIUScale.mmToIU( 0.4 ), pcbIUScale.mmToIU( 0.4 ) ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( net );
        footprint->Add( pad );
        board.Add( footprint );
    }

    std::optional<HEADS_UP_HIGHLIGHT> found = HeadsUpHighlight( board, 1 );

    BOOST_REQUIRE( found );
    BOOST_CHECK_EQUAL( found->netName, wxS( "SIG" ) );
    BOOST_CHECK_EQUAL( found->nodeCount, 2 );
    BOOST_CHECK_EQUAL( found->length, pcbIUScale.mmToIU( 10 ) );

    BOOST_CHECK( !HeadsUpHighlight( board, 99 ) );

    HEADS_UP_STATE state;
    state.highlight = found;

    const std::vector<HEADS_UP_LINE> lines = BuildHeadsUpLines( state );

    bool isSaid = false;

    for( const HEADS_UP_LINE& line : lines )
        isSaid |= line.text.Contains( wxS( "SIG" ) ) && line.text.Contains( wxS( "Nodes 2" ) )
                  && line.text.Contains( wxS( "Length" ) );

    BOOST_CHECK( isSaid );
}


BOOST_AUTO_TEST_SUITE_END()
