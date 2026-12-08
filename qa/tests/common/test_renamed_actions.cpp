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

#include <boost/test/unit_test.hpp>

#include <hotkey_defaults.h>
#include <hotkeys_basic.h>
#include <json_common.h>
#include <tool/action_manager.h>
#include <tool/renamed_action_names.h>
#include <tool/tool_action.h>
#include <tool/tool_event.h>
#include <tool/ui/toolbar_configuration.h>

#include <map>
#include <string>
#include <vector>

#include <wx/ffile.h>
#include <wx/filefn.h>
#include <wx/filename.h>

// The actions and tools of the editors were named for their programs (pcbnew.InteractiveRouter.SingleTrack) until the
// programs took the short names (pcb.InteractiveRouter.SingleTrack, #457). A user's hotkey file and a toolbar setting
// saved under the earlier names have to keep working: the names are mapped to the current ones on load.

namespace
{
using KEYS = std::pair<int, int>;
using HOTKEY_BINDING_MAP = std::map<std::string, KEYS>;


/// A scratch hotkey file that is removed with it.
struct SCRATCH_HOTKEY_FILE
{
    SCRATCH_HOTKEY_FILE() { m_path = wxFileName::CreateTempFileName( wxS( "renamed_actions" ) ); }

    ~SCRATCH_HOTKEY_FILE() { wxRemoveFile( m_path ); }

    /// The text names keys as on Linux and Windows ("Alt+"); it is written as this platform names them ("Option+" on
    /// macOS), as the default table is read
    void Write( const wxString& aText ) const
    {
        wxFFile file( m_path, wxS( "wb" ) );
        file.Write( wxString::FromUTF8( PlatformKeyNames( aText.ToStdString( wxConvUTF8 ) ) ) );
    }

    wxString Read() const
    {
        wxString content;
        wxFFile  file( m_path, wxS( "rb" ) );

        if( file.IsOpened() )
            file.ReadAll( &content );

        return content;
    }

    wxString m_path;
};
} // namespace


BOOST_AUTO_TEST_SUITE( RenamedActions )


BOOST_AUTO_TEST_CASE( EachEarlierPrefixGivesTheCurrentOne )
{
    BOOST_CHECK_EQUAL( MigrateActionName( "pcbnew.InteractiveRouter.SingleTrack" ),
                       "pcb.InteractiveRouter.SingleTrack" );
    BOOST_CHECK_EQUAL( MigrateActionName( "eeschema.EditorControl.clearHighlight" ),
                       "sch.EditorControl.clearHighlight" );
    BOOST_CHECK_EQUAL( MigrateActionName( "gerbview.Control.layerNext" ), "gbr.Control.layerNext" );
    BOOST_CHECK_EQUAL( MigrateActionName( "cvpcb.Control.nextFootprint" ), "fp.Control.nextFootprint" );
    BOOST_CHECK_EQUAL( MigrateActionName( "plEditor.InteractiveMove.move" ), "dws.InteractiveMove.move" );

    // The prefix alone, and a lowercase second part
    BOOST_CHECK_EQUAL( MigrateActionName( "pcbnew." ), "pcb." );
    BOOST_CHECK_EQUAL( MigrateActionName( "pcbnew.lengthTuner.AmplIncrease" ), "pcb.lengthTuner.AmplIncrease" );
}


BOOST_AUTO_TEST_CASE( ANameThatIsNotAnEarlierOneComesBackAsItIs )
{
    for( const std::string name : { "pcb.InteractiveRouter.SingleTrack", "sch.EditorControl.clearHighlight",
                                    "common.Control.zoomIn", "kicad.Control.newProject", "3DViewer.Control.rotateX",
                                    "pcbnewish.Control.x", "xpcbnew.Control.x", "pcbnew", "" } )
    {
        BOOST_CHECK_EQUAL( MigrateActionName( name ), name );
    }
}


BOOST_AUTO_TEST_CASE( AHotKeyFileSavedUnderTheEarlierNamesLoadsUnderTheCurrentOnes )
{
    SCRATCH_HOTKEY_FILE file;
    file.Write( wxS( "pcbnew.InteractiveRouter.SingleTrack\tX\tCtrl+Alt+K\n"
                     "eeschema.EditorControl.clearHighlight\tCtrl+Q\t\n"
                     "gerbview.Control.layerNext\t\tF5\n"
                     "cvpcb.Control.nextFootprint\tF3\t\n"
                     "plEditor.InteractiveMove.move\tM\t\n"
                     "common.Control.zoomIn\tF1\t\n" ) );

    HOTKEY_BINDING_MAP keys;
    ReadHotKeyConfig( file.m_path, keys );

    BOOST_CHECK_EQUAL( keys.size(), 6u );

    BOOST_REQUIRE( keys.count( "pcb.InteractiveRouter.SingleTrack" ) );
    BOOST_CHECK( keys["pcb.InteractiveRouter.SingleTrack"] == KEYS( 'X', MD_CTRL + MD_ALT + 'K' ) );

    BOOST_REQUIRE( keys.count( "sch.EditorControl.clearHighlight" ) );
    BOOST_CHECK( keys["sch.EditorControl.clearHighlight"] == KEYS( MD_CTRL + 'Q', 0 ) );

    BOOST_REQUIRE( keys.count( "gbr.Control.layerNext" ) );
    BOOST_CHECK( keys["gbr.Control.layerNext"] == KEYS( 0, WXK_F5 ) );

    BOOST_REQUIRE( keys.count( "fp.Control.nextFootprint" ) );
    BOOST_CHECK( keys["fp.Control.nextFootprint"] == KEYS( WXK_F3, 0 ) );

    BOOST_REQUIRE( keys.count( "dws.InteractiveMove.move" ) );
    BOOST_CHECK( keys["dws.InteractiveMove.move"] == KEYS( 'M', 0 ) );

    BOOST_REQUIRE( keys.count( "common.Control.zoomIn" ) );
    BOOST_CHECK( keys["common.Control.zoomIn"] == KEYS( WXK_F1, 0 ) );

    // Nothing is left under an earlier name
    for( const auto& [name, binding] : keys )
        BOOST_CHECK_MESSAGE( MigrateActionName( name ) == name, name );
}


BOOST_AUTO_TEST_CASE( AKeySavedUnderTheCurrentNameWinsWhateverTheOrderInTheFile )
{
    HOTKEY_BINDING_MAP currentFirst;
    ParseHotKeyConfig( wxS( "pcb.test.both\tQ\t\npcbnew.test.both\tW\t\n" ), currentFirst );

    HOTKEY_BINDING_MAP earlierFirst;
    ParseHotKeyConfig( wxS( "pcbnew.test.both\tW\t\npcb.test.both\tQ\t\n" ), earlierFirst );

    BOOST_CHECK_EQUAL( currentFirst.size(), 1u );
    BOOST_CHECK( currentFirst["pcb.test.both"] == KEYS( 'Q', 0 ) );
    BOOST_CHECK_EQUAL( earlierFirst.size(), 1u );
    BOOST_CHECK( earlierFirst["pcb.test.both"] == KEYS( 'Q', 0 ) );
}


BOOST_AUTO_TEST_CASE( TheBindingsOfAnEarlierFileReachTheActionsAndAreSavedUnderTheCurrentNames )
{
    TOOL_ACTION route( TOOL_ACTION_ARGS()
                               .Name( "pcb.renamedTest.route" )
                               .FriendlyName( "Route" )
                               .Scope( AS_GLOBAL )
                               .DefaultHotkey( 'A' ) );
    TOOL_ACTION wire( TOOL_ACTION_ARGS()
                              .Name( "sch.renamedTest.wire" )
                              .FriendlyName( "Wire" )
                              .Scope( AS_GLOBAL )
                              .DefaultHotkey( 'B' ) );
    TOOL_ACTION untouched( TOOL_ACTION_ARGS()
                                   .Name( "pcb.renamedTest.untouched" )
                                   .FriendlyName( "Untouched" )
                                   .Scope( AS_GLOBAL )
                                   .DefaultHotkey( 'C' ) );

    SCRATCH_HOTKEY_FILE file;
    file.Write( wxS( "pcbnew.renamedTest.route\tShift+X\tAlt+Y\neeschema.renamedTest.wire\tCtrl+W\t\n" ) );

    // Loading: the bindings are the actions' own
    std::vector<TOOL_ACTION*> actions = { &route, &wire, &untouched };
    ReadHotKeyConfigIntoActions( file.m_path, actions );

    BOOST_CHECK_EQUAL( route.GetHotKey(), MD_SHIFT + 'X' );
    BOOST_CHECK_EQUAL( route.GetHotKeyAlt(), MD_ALT + 'Y' );
    BOOST_CHECK_EQUAL( wire.GetHotKey(), MD_CTRL + 'W' );
    BOOST_CHECK_EQUAL( wire.GetHotKeyAlt(), 0 );

    // The action nobody bound keeps what it resolves to without the file
    const int untouchedKey = untouched.GetHotKey();
    BOOST_CHECK( untouchedKey == 'C' || untouchedKey == 0 );

    // Saving: the file is written under the current names, and the earlier ones are gone
    BOOST_CHECK_EQUAL( WriteHotKeyConfig( actions, file.m_path ), 1 );

    const wxString saved = file.Read();
    BOOST_CHECK( saved.Contains( wxS( "pcb.renamedTest.route\t" ) ) );
    BOOST_CHECK( saved.Contains( wxS( "sch.renamedTest.wire\t" ) ) );
    BOOST_CHECK( !saved.Contains( wxS( "pcbnew." ) ) );
    BOOST_CHECK( !saved.Contains( wxS( "eeschema." ) ) );

    HOTKEY_BINDING_MAP keys;
    ReadHotKeyConfig( file.m_path, keys );
    BOOST_CHECK( keys["pcb.renamedTest.route"] == KEYS( MD_SHIFT + 'X', MD_ALT + 'Y' ) );
    BOOST_CHECK( keys["sch.renamedTest.wire"] == KEYS( MD_CTRL + 'W', 0 ) );
}


BOOST_AUTO_TEST_CASE( AnActionIsFoundUnderItsEarlierNameToo )
{
    ACTION_MANAGER manager( nullptr );

    TOOL_ACTION action( TOOL_ACTION_ARGS().Name( "pcb.renamedTest.found" ).FriendlyName( "Found" ).Scope( AS_GLOBAL ) );
    manager.RegisterAction( &action );

    BOOST_CHECK( manager.FindAction( "pcb.renamedTest.found" ) == &action );
    BOOST_CHECK( manager.FindAction( "pcbnew.renamedTest.found" ) == &action );
    BOOST_CHECK( manager.FindAction( "eeschema.renamedTest.found" ) == nullptr );
    BOOST_CHECK( manager.FindAction( "pcb.renamedTest.absent" ) == nullptr );
    BOOST_CHECK( manager.FindAction( "pcbnew.renamedTest.absent" ) == nullptr );
}


BOOST_AUTO_TEST_CASE( AToolbarSavedUnderTheEarlierNamesLoadsUnderTheCurrentOnes )
{
    const nlohmann::json saved = nlohmann::json::parse( R"json(
        { "type": "TOOL", "name": "pcbnew.Control.zoomRedraw" } )json" );

    BOOST_CHECK_EQUAL( saved.get<TOOLBAR_ITEM>().m_ActionName, "pcb.Control.zoomRedraw" );

    const nlohmann::json group = nlohmann::json::parse( R"json(
        { "type": "TB_GROUP", "group_name": "Draw",
          "group_items": [ { "type": "TOOL", "name": "eeschema.InteractiveDrawing.drawWire" },
                           { "type": "TOOL", "name": "sch.InteractiveDrawing.drawBus" } ] } )json" );

    const TOOLBAR_ITEM item = group.get<TOOLBAR_ITEM>();

    BOOST_REQUIRE_EQUAL( item.m_GroupItems.size(), 2u );
    BOOST_CHECK_EQUAL( item.m_GroupItems[0].m_ActionName, "sch.InteractiveDrawing.drawWire" );
    BOOST_CHECK_EQUAL( item.m_GroupItems[1].m_ActionName, "sch.InteractiveDrawing.drawBus" );
}


BOOST_AUTO_TEST_SUITE_END()
