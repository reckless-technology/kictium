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

#include <pcbnew_utils/board_test_utils.h>
#include <tool/tool_manager.h>

#include <board.h>
#include <board_commit.h>
#include <footprint.h>
#include <hotkey_defaults.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_axis_alignment.h>
#include <tools/pcb_move_modes.h>
#include <widgets/pcb_heads_up_model.h>
#include <widgets/pcb_snap_toggles.h>

BOOST_AUTO_TEST_SUITE( PcbAxisAlignment )


namespace
{
AXIS_HOTSPOT hotspot( int aX, int aY, const wxString& aDescription = wxS( "Pad U1-1" ) )
{
    return { VECTOR2I( aX, aY ), aDescription };
}
} // namespace


BOOST_AUTO_TEST_CASE( APointNearAColumnTakesItsXAndKeepsItsY )
{
    const std::vector<AXIS_HOTSPOT> hotspots = { hotspot( 1000, 5000 ) };

    const AXIS_ALIGNMENT alignment = AlignToAxes( VECTOR2I( 1040, 9000 ), hotspots, 100 );

    BOOST_REQUIRE( alignment.xHotspot );
    BOOST_CHECK( !alignment.yHotspot );
    BOOST_CHECK( alignment.position == VECTOR2I( 1000, 9000 ) );
    BOOST_CHECK( alignment.IsAligned() );
}


BOOST_AUTO_TEST_CASE( EachAxisTakesItsOwnNearestHotspot )
{
    const std::vector<AXIS_HOTSPOT> hotspots = { hotspot( 1000, 90000, wxS( "Via" ) ),
                                                 hotspot( 1030, 90000, wxS( "Track" ) ),
                                                 hotspot( 70000, 5000, wxS( "Pad R2-1" ) ) };

    const AXIS_ALIGNMENT alignment = AlignToAxes( VECTOR2I( 1020, 5030 ), hotspots, 100 );

    // x: Track is 10 away and Via 20, so Track; y: Pad R2-1 only
    BOOST_REQUIRE( alignment.xHotspot );
    BOOST_REQUIRE( alignment.yHotspot );
    BOOST_CHECK_EQUAL( alignment.xHotspot->description, wxString( "Track" ) );
    BOOST_CHECK_EQUAL( alignment.yHotspot->description, wxString( "Pad R2-1" ) );
    BOOST_CHECK( alignment.position == VECTOR2I( 1030, 5000 ) );
}


BOOST_AUTO_TEST_CASE( OutsideTheRangeNothingAligns )
{
    const std::vector<AXIS_HOTSPOT> hotspots = { hotspot( 1000, 5000 ) };

    const AXIS_ALIGNMENT alignment = AlignToAxes( VECTOR2I( 1101, 5101 ), hotspots, 100 );

    BOOST_CHECK( !alignment.IsAligned() );
    BOOST_CHECK( alignment.position == VECTOR2I( 1101, 5101 ) );

    // The edge of the range is in it, and a range of nothing aligns nothing
    BOOST_CHECK( AlignToAxes( VECTOR2I( 1100, 9000 ), hotspots, 100 ).IsAligned() );
    BOOST_CHECK( !AlignToAxes( VECTOR2I( 1000, 5000 ), hotspots, 0 ).IsAligned() );
    BOOST_CHECK( !AlignToAxes( VECTOR2I( 1000, 5000 ), {}, 100 ).IsAligned() );
}


BOOST_AUTO_TEST_CASE( TheStatusBarNamesEachObjectInBrackets )
{
    AXIS_ALIGNMENT alignment;
    BOOST_CHECK( AxisAlignmentStatusText( alignment ).IsEmpty() );

    alignment.xHotspot = hotspot( 0, 0, wxS( "Pad R1-2" ) );
    BOOST_CHECK_EQUAL( AxisAlignmentStatusText( alignment ), wxString( "[Pad R1-2]" ) );

    alignment.yHotspot = hotspot( 5, 5, wxS( "Via" ) );
    BOOST_CHECK_EQUAL( AxisAlignmentStatusText( alignment ), wxString( "[Pad R1-2] [Via]" ) );

    // One object that took both axes is named once
    alignment.yHotspot = alignment.xHotspot;
    BOOST_CHECK_EQUAL( AxisAlignmentStatusText( alignment ), wxString( "[Pad R1-2]" ) );
}


BOOST_AUTO_TEST_CASE( TheLineAndRingContrastWithTheCanvasOnEitherBackground )
{
    using KIGFX::COLOR4D;

    // Luminance, not hue: white on dark and black on light, whatever the canvas color is
    for( const COLOR4D& background :
         { COLOR4D( 0.0, 0.0, 0.0, 1.0 ), COLOR4D( 0.1, 0.1, 0.2, 1.0 ), COLOR4D( 0.8, 0.0, 0.0, 1.0 ),
           COLOR4D( 0.0, 0.6, 0.0, 1.0 ), COLOR4D( 1.0, 1.0, 1.0, 1.0 ), COLOR4D( 0.9, 0.9, 0.7, 1.0 ) } )
    {
        const COLOR4D line = AxisAlignmentColor( background );

        BOOST_CHECK_GE( COLOR4D::ContrastRatio( line, background ), 4.5 );
    }

    BOOST_CHECK( AxisAlignmentColor( COLOR4D( 0.0, 0.0, 0.0, 1.0 ) ) == COLOR4D::WHITE );
    BOOST_CHECK( AxisAlignmentColor( COLOR4D( 1.0, 1.0, 1.0, 1.0 ) ) == COLOR4D::BLACK );
}


namespace
{
struct AXIS_BOARD
{
    AXIS_BOARD()
    {
        net = new NETINFO_ITEM( &board, wxS( "N" ), 1 );
        board.Add( net );

        for( int index = 0; index < 2; ++index )
        {
            FOOTPRINT* footprint = new FOOTPRINT( &board );
            footprint->SetReference( index == 0 ? wxS( "R1" ) : wxS( "R2" ) );
            footprint->SetPosition( VECTOR2I( pcbIUScale.mmToIU( index * 10 ), 0 ) );

            PAD* pad = new PAD( footprint );
            pad->SetAttribute( PAD_ATTRIB::SMD );
            pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
            pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );
            pad->SetLayerSet( PAD::SMDMask() );
            pad->SetNumber( wxS( "1" ) );
            pad->SetPosition( footprint->GetPosition() );
            pad->SetNet( net );
            footprint->Add( pad );
            board.Add( footprint );
            parts.push_back( footprint );
        }
    }

    BOARD                   board;
    NETINFO_ITEM*           net;
    std::vector<FOOTPRINT*> parts;
};
} // namespace


BOOST_AUTO_TEST_CASE( HotspotsAreThePadsViasAndTrackEndsThatStay )
{
    AXIS_BOARD fixture;

    PCB_TRACK* track = new PCB_TRACK( &fixture.board );
    track->SetStart( VECTOR2I( 0, 0 ) );
    track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 10 ), 0 ) );
    track->SetLayer( F_Cu );
    track->SetNet( fixture.net );
    fixture.board.Add( track );

    PCB_VIA* via = new PCB_VIA( &fixture.board );
    via->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 5 ), pcbIUScale.mmToIU( 5 ) ) );
    via->SetViaType( VIATYPE::THROUGH );
    via->SetLayerPair( F_Cu, B_Cu );
    fixture.board.Add( via );

    // Everything stays: two pads, the track's two ends and the via
    const std::vector<AXIS_HOTSPOT> all = CollectAxisHotspots( fixture.board, {} );
    BOOST_CHECK_EQUAL( all.size(), 5u );

    // R1 moves, with its pad, and the track that goes with the part
    const std::unordered_set<const BOARD_ITEM*> moving = { fixture.parts[0], fixture.parts[0]->Pads()[0], track };
    const std::vector<AXIS_HOTSPOT>             staying = CollectAxisHotspots( fixture.board, moving );

    BOOST_REQUIRE_EQUAL( staying.size(), 2u );

    bool isPadNamed = false;

    for( const AXIS_HOTSPOT& stays : staying )
        isPadNamed |= stays.description == wxString( "Pad R2-1" );

    BOOST_CHECK( isPadNamed );
}


BOOST_AUTO_TEST_CASE( AxesIsASwitchOfItsOwnAndStartsOff )
{
    for( const SNAP_TOGGLE& toggle : SnapToggles() )
    {
        if( toggle.m_id != SNAP_TOGGLE_ID::AXES )
            continue;

        BOOST_CHECK( toggle.m_isSupported );
        BOOST_CHECK( !toggle.m_isOnByDefault );
    }

    SNAP_TOGGLE_SETTINGS settings;
    BOOST_CHECK( !IsSnapToggleOn( SNAP_TOGGLE_ID::AXES, settings ) );

    BOOST_CHECK( SetSnapToggle( SNAP_TOGGLE_ID::AXES, true, settings ) );
    BOOST_CHECK( IsSnapToggleOn( SNAP_TOGGLE_ID::AXES, settings ) );
    BOOST_CHECK( settings.m_isAxisAlignment );
}


BOOST_AUTO_TEST_CASE( ShiftRTogglesComponentRerouteWhileMoving )
{
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    BOOST_CHECK( layer.m_bindings.at( "pcbnew.InteractiveEdit.toggleComponentRerouteWhileMoving" ).first
                 == MD_SHIFT + 'R' );
    BOOST_CHECK( PCB_ACTIONS::toggleComponentRerouteWhileMoving.GetScope() == AS_CONTEXT );
}


BOOST_AUTO_TEST_CASE( TheDisplayNamesTheRerouteMode )
{
    HEADS_UP_MOVE move;
    move.objectCount = 1;

    for( const wxString& line : BuildHeadsUpMoveLines( move, EDA_UNITS::MM ) )
        BOOST_CHECK( !line.Contains( "Re-route" ) );

    move.isComponentRerouteOn = false;

    std::vector<wxString> lines = BuildHeadsUpMoveLines( move, EDA_UNITS::MM );
    BOOST_REQUIRE_GE( lines.size(), 2u );
    BOOST_CHECK_EQUAL( lines[1], wxString( "Moving [Component Re-route : Off]" ) );

    move.isComponentRerouteOn = true;
    lines = BuildHeadsUpMoveLines( move, EDA_UNITS::MM );
    BOOST_CHECK_EQUAL( lines[1], wxString( "Moving [Component Re-route : On]" ) );
}


/// With re-route off the move is the plain one: the part goes and the track stays, and one revert (an undo) puts both
/// back as they were picked up
BOOST_AUTO_TEST_CASE( APlainMoveLeavesTheTrackAndOneRevertRestoresTheBoard )
{
    AXIS_BOARD           fixture;
    TOOL_MANAGER         manager;
    KI_TEST::DUMMY_TOOL* tool = new KI_TEST::DUMMY_TOOL();

    manager.SetEnvironment( &fixture.board, nullptr, nullptr, nullptr, nullptr );
    manager.RegisterTool( tool );

    PCB_TRACK* track = new PCB_TRACK( &fixture.board );
    track->SetStart( fixture.parts[0]->GetPosition() );
    track->SetEnd( fixture.parts[1]->GetPosition() );
    track->SetLayer( F_Cu );
    track->SetNet( fixture.net );
    fixture.board.Add( track );

    FOOTPRINT*     moved = fixture.parts[0];
    const VECTOR2I before = moved->GetPosition();
    const VECTOR2I carried( pcbIUScale.mmToIU( 2 ), pcbIUScale.mmToIU( 1 ) );

    BOARD_COMMIT commit( tool );
    commit.Modify( moved, nullptr, RECURSE_MODE::RECURSE );

    moved->Move( carried );

    BOOST_CHECK( moved->Pads()[0]->GetPosition() == before + carried );
    BOOST_CHECK( track->GetStart() == before ); // the track is where it was: no longer on the pad
    BOOST_CHECK( track->GetStart() != moved->Pads()[0]->GetPosition() );

    commit.Revert();

    BOOST_CHECK( moved->GetPosition() == before );
    BOOST_CHECK( moved->Pads()[0]->GetPosition() == before );
    BOOST_CHECK( track->GetStart() == moved->Pads()[0]->GetPosition() );
}


BOOST_AUTO_TEST_SUITE_END()
