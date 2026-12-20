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

#include <boost/test/unit_test.hpp>

#include <hotkey_store.h>
#include <hotkeys_basic.h>
#include <hotkey_defaults.h>
#include <pgm_base.h>
#include <settings/common_settings.h>
#include <tool/action_manager.h>
#include <tool/key_sequence_controller.h>
#include <tool/selection_tool.h>
#include <tool/tool_action.h>
#include <tool/tool_event.h>

#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>

// The default layer of hotkey resolution (docs/reckless/altium-style.md#no-profile-switch and #hotkey-layers) and the
// one user hotkey file. The tests use the Altium-style table as checked in, which for
// step 1 binds Q to toggleUnits, Home to zoomCenter and Shift+S to highContrastModeCycle.

namespace
{
/// Actions with the names and compiled keys of real ones the table binds or takes keys from, and one it never touches.
struct DEFAULTS_TEST_ACTIONS
{
    TOOL_ACTION toggleUnits = TOOL_ACTION( TOOL_ACTION_ARGS()
                                                   .Name( "common.Control.toggleUnits" )
                                                   .FriendlyName( "Switch units" )
                                                   .Scope( AS_GLOBAL )
                                                   .DefaultHotkey( MD_CTRL + 'U' ) );
    TOOL_ACTION zoomCenter = TOOL_ACTION( TOOL_ACTION_ARGS()
                                                  .Name( "common.Control.zoomCenter" )
                                                  .FriendlyName( "Center on Cursor" )
                                                  .Scope( AS_GLOBAL )
                                                  .DefaultHotkey( WXK_F4 ) );
    TOOL_ACTION highContrastModeCycle = TOOL_ACTION( TOOL_ACTION_ARGS()
                                                             .Name( "common.Control.highContrastModeCycle" )
                                                             .FriendlyName( "Inactive Layer View Mode" )
                                                             .Scope( AS_GLOBAL )
                                                             .DefaultHotkey( 'H' ) );
    /// Compiled with Q, which the table takes for toggleUnits
    TOOL_ACTION customTrackViaSize = TOOL_ACTION( TOOL_ACTION_ARGS()
                                                          .Name( "pcb.InteractiveRouter.CustomTrackViaSize" )
                                                          .FriendlyName( "Custom Track/Via Size" )
                                                          .Scope( AS_GLOBAL )
                                                          .DefaultHotkey( 'Q' ) );
    /// Compiled with Shift+S, which the table takes for highContrastModeCycle
    TOOL_ACTION magneticSnapToggle = TOOL_ACTION( TOOL_ACTION_ARGS()
                                                          .Name( "common.test.snap" )
                                                          .FriendlyName( "Snap" )
                                                          .Scope( AS_GLOBAL )
                                                          .DefaultHotkey( MD_SHIFT + 'S' ) );
    /// Compiled with Home as its alternate, which the table takes for zoomCenter; Ctrl+PgDn is a key it leaves free
    TOOL_ACTION zoomFitScreen = TOOL_ACTION( TOOL_ACTION_ARGS()
                                                     .Name( "common.Control.zoomFitScreen" )
                                                     .FriendlyName( "Zoom to Fit" )
                                                     .Scope( AS_GLOBAL )
                                                     .DefaultHotkey( int( MD_CTRL ) + int( WXK_PAGEDOWN ) )
                                                     .DefaultHotkeyAlt( WXK_HOME ) );
    TOOL_ACTION untouched = TOOL_ACTION( TOOL_ACTION_ARGS()
                                                 .Name( "common.test.untouched" )
                                                 .FriendlyName( "Untouched" )
                                                 .Scope( AS_GLOBAL )
                                                 .DefaultHotkey( 'K' )
                                                 .DefaultHotkeyAlt( 'B' ) );

    std::vector<TOOL_ACTION*> List()
    {
        return { &toggleUnits,   &zoomCenter, &highContrastModeCycle, &customTrackViaSize, &magneticSnapToggle,
                 &zoomFitScreen, &untouched };
    }
};

using KEYS = std::pair<int, int>;

/// What the keys of an action resolve to with a user file, as ACTION_MANAGER::UpdateHotKeys does.
KEYS resolve( const TOOL_ACTION& aAction, const HOTKEY_BINDING_MAP& aUserKeys = HOTKEY_BINDING_MAP() )
{
    return ACTION_MANAGER::ResolveHotKey( aAction, std::map<std::string, int>(), BuildDefaultHotKeyLayer(), aUserKeys );
}

/// A new directory for the user files of a test, removed with it
struct TEMP_DIRECTORY
{
    TEMP_DIRECTORY()
    {
        wxFileName fileName( wxFileName::CreateTempFileName( wxS( "hotkey_defaults" ) ) );
        wxRemoveFile( fileName.GetFullPath() );
        m_path = fileName.GetFullPath();
        wxFileName::Mkdir( m_path );
    }

    ~TEMP_DIRECTORY() { wxFileName::Rmdir( m_path, wxPATH_RMDIR_RECURSIVE ); }

    wxString m_path;
};

wxString readWholeFile( const wxString& aPath )
{
    wxString content;
    wxFFile  file( aPath, wxS( "rb" ) );

    if( file.IsOpened() )
        file.ReadAll( &content );

    return content;
}
} // namespace


BOOST_AUTO_TEST_SUITE( HotkeyDefaults )


BOOST_AUTO_TEST_CASE( TableParsing )
{
    HOTKEY_BINDING_MAP bindings;

    ParseHotKeyTable( "# a comment\n\ncommon.a\tQ\tShift+W\r\ncommon.b\tHome\n", bindings );

    BOOST_CHECK_EQUAL( bindings.size(), 2u );
    BOOST_CHECK( bindings["common.a"] == KEYS( 'Q', MD_SHIFT + 'W' ) );
    BOOST_CHECK( bindings["common.b"] == KEYS( WXK_HOME, 0 ) );

    DEFAULT_HOTKEY_LAYER layer = BuildHotKeyLayerFromText( "common.a\tQ\tShift+W\n" );
    BOOST_CHECK( layer.m_takenKeys == std::set<int>( { 'Q', MD_SHIFT + 'W' } ) );
}


BOOST_AUTO_TEST_CASE( TableKeysTakeTheMacSpelling )
{
    // macOS's hotkey file says Cmd and Option, and its parser reads no Alt: the tables are rewritten before parsing
    BOOST_CHECK_EQUAL( MacKeyNames( "pcb.A\tCtrl+Alt+G\npcbnew.B\tAlt+F\tCtrl+Shift+G\n" ),
                       "pcb.A\tCmd+Option+G\npcbnew.B\tOption+F\tCmd+Shift+G\n" );
    BOOST_CHECK_EQUAL( MacKeyNames( "common.C\tShift+S\tAltGr+X\n" ), "common.C\tShift+S\tAltGr+X\n" );

#ifdef __WXMAC__
    BOOST_CHECK_EQUAL( PlatformKeyNames( "Ctrl+Alt+G" ), "Cmd+Option+G" );
    BOOST_CHECK_GT( KeyCodeFromKeyName( wxS( "Cmd+Option+G" ) ), 0 );
#else
    BOOST_CHECK_EQUAL( PlatformKeyNames( "Ctrl+Alt+G" ), "Ctrl+Alt+G" );
#endif
}


BOOST_AUTO_TEST_CASE( EmbeddedTables )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();

    BOOST_CHECK( altium.m_bindings.count( "common.Control.toggleUnits" ) );
    BOOST_CHECK( altium.m_takenKeys.count( 'Q' ) );
}


BOOST_AUTO_TEST_CASE( TheTableBindsTheAltiumStyleKeys )
{
    DEFAULTS_TEST_ACTIONS actions;

    BOOST_CHECK( resolve( actions.toggleUnits ) == KEYS( 'Q', 0 ) );
    BOOST_CHECK( resolve( actions.zoomCenter ) == KEYS( WXK_HOME, 0 ) );
    BOOST_CHECK( resolve( actions.highContrastModeCycle ) == KEYS( MD_SHIFT + 'S', 0 ) );
}


BOOST_AUTO_TEST_CASE( AKeyTheTableTakesDropsOutOfTheCompiledDefaults )
{
    DEFAULTS_TEST_ACTIONS actions;

    // Q was CustomTrackViaSize's; the table binds it to toggleUnits and gives CustomTrackViaSize Tab (step 4)
    BOOST_CHECK( resolve( actions.customTrackViaSize ) == KEYS( WXK_TAB, 0 ) );

    // Shift+S likewise
    BOOST_CHECK( resolve( actions.magneticSnapToggle ) == KEYS( 0, 0 ) );

    // A taken key is removed from the slot that held it only: the primary stays, the alternate goes
    BOOST_CHECK( resolve( actions.zoomFitScreen ) == KEYS( int( MD_CTRL ) + int( WXK_PAGEDOWN ), 0 ) );

    // An action no key of which is taken keeps its keys, alternate included
    BOOST_CHECK( resolve( actions.untouched ) == KEYS( 'K', 'B' ) );
}


BOOST_AUTO_TEST_CASE( TheUserFileWinsOverTheTable )
{
    DEFAULTS_TEST_ACTIONS actions;
    HOTKEY_BINDING_MAP    userKeys;

    userKeys["common.Control.toggleUnits"] = KEYS( 'X', 0 );
    userKeys["pcb.InteractiveRouter.CustomTrackViaSize"] = KEYS( 'Q', 0 );

    BOOST_CHECK( resolve( actions.toggleUnits, userKeys ) == KEYS( 'X', 0 ) );

    // The user may bind a key the table took, for an action the table left alone
    BOOST_CHECK( resolve( actions.customTrackViaSize, userKeys ) == KEYS( 'Q', 0 ) );
}


BOOST_AUTO_TEST_CASE( TheOneUserFileHoldsTheUsersKeysOverTheDefaults )
{
    TEMP_DIRECTORY directory;

    wxString userFile = UserHotKeyFilePath( directory.m_path );

    // The name is the literal the user's settings folder holds, so renaming it fails here unless the rename brings its
    // own migration, as #899 did for the earlier name
    BOOST_CHECK_EQUAL( wxFileName( userFile ).GetFullName(), "user.kictium.hotkeys" );
    BOOST_CHECK_EQUAL( UserHotKeyFileName(), "user.kictium.hotkeys" );
    BOOST_CHECK_EQUAL( EarlierUserHotKeyFileName(), "user.altium.hotkeys" );

    DEFAULTS_TEST_ACTIONS     actions;
    std::vector<TOOL_ACTION*> list = actions.List();

    // The user's overrides are written to it and read back from it
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    // (the editor starts every action from the table's defaults)
    for( TOOL_ACTION* action : list )
    {
        KEYS defaults = ResolveDefaultHotKeys( *action, layer, LEGACY_HOTKEY_MAPS() );
        action->SetHotKey( defaults.first, defaults.second );
    }

    actions.untouched.SetHotKey( 'A', 'B' );
    WriteUserHotKeyConfig( list, layer, LEGACY_HOTKEY_MAPS(), userFile );

    HOTKEY_BINDING_MAP userKeys;
    ReadHotKeyConfig( userFile, userKeys );
    BOOST_CHECK( userKeys["common.test.untouched"] == KEYS( 'A', 'B' ) );

    // Loading the file into actions reads it over the default table's defaults: the override wins, the rest is the table's
    ReadHotKeyConfigIntoActions( userFile, list );
    BOOST_CHECK_EQUAL( actions.untouched.GetHotKey(), 'A' );
    BOOST_CHECK_EQUAL( actions.untouched.GetHotKeyAlt(), 'B' );
    BOOST_CHECK_EQUAL( actions.toggleUnits.GetHotKey(), 'Q' );
}


/// Set every action to the default table's defaults, as the editor does when it loads the defaults
void setToDefaults( DEFAULTS_TEST_ACTIONS& aActions, const DEFAULT_HOTKEY_LAYER& aLayer )
{
    for( TOOL_ACTION* action : aActions.List() )
    {
        KEYS keys = ResolveDefaultHotKeys( *action, aLayer, LEGACY_HOTKEY_MAPS() );
        action->SetHotKey( keys.first, keys.second );
    }
}


// The user's file under its name before #899 is read while there is none under the present name. A save writes the
// present name, keeping what the earlier file bound for actions the saving editor does not have, and leaves the
// earlier file in place for an earlier build to find. Once the present file exists, it is the one read.
BOOST_AUTO_TEST_CASE( TheUserFileUnderItsEarlierNameIsReadUntilASaveWritesThePresentOne )
{
    TEMP_DIRECTORY directory;
    const wxString present = UserHotKeyFilePath( directory.m_path );
    const wxString earlier = wxFileName( directory.m_path, EarlierUserHotKeyFileName() ).GetFullPath();
    const wxString earlierText = wxS( "common.test.untouched\tJ\t\npcb.test.elsewhere\tL\t\n" );

    auto readKeys = [&]()
    {
        HOTKEY_BINDING_MAP keys;
        ReadHotKeyConfig( present, keys );
        return keys;
    };

    // Neither file: the present name, and nothing to read
    BOOST_CHECK_EQUAL( UserHotKeyFileToRead( directory.m_path ), present );
    BOOST_CHECK( readKeys().empty() );

    // The earlier file only: it is read, through the present name and through the default (empty) name alike
    {
        wxFFile file( earlier, wxS( "wb" ) );
        file.Write( earlierText );
    }

    BOOST_CHECK_EQUAL( UserHotKeyFileToRead( directory.m_path ), earlier );
    BOOST_CHECK( readKeys()["common.test.untouched"] == KEYS( 'J', 0 ) );
    BOOST_CHECK( readKeys()["pcb.test.elsewhere"] == KEYS( 'L', 0 ) );

    // A save writes the present file: the change, and what the earlier file bound for another editor's action
    DEFAULTS_TEST_ACTIONS actions;
    DEFAULT_HOTKEY_LAYER  layer = BuildDefaultHotKeyLayer();

    setToDefaults( actions, layer );
    actions.untouched.SetHotKey( 'K', 0 );
    WriteUserHotKeyConfig( actions.List(), layer, LEGACY_HOTKEY_MAPS(), present );

    BOOST_REQUIRE( wxFileName::FileExists( present ) );
    BOOST_CHECK_EQUAL( readWholeFile( earlier ), earlierText );

    // Both files: the present one wins
    BOOST_CHECK_EQUAL( UserHotKeyFileToRead( directory.m_path ), present );
    BOOST_CHECK( readKeys()["common.test.untouched"] == KEYS( 'K', 0 ) );
    BOOST_CHECK( readKeys()["pcb.test.elsewhere"] == KEYS( 'L', 0 ) );

    // The present file only
    wxRemoveFile( earlier );
    BOOST_CHECK_EQUAL( UserHotKeyFileToRead( directory.m_path ), present );
    BOOST_CHECK( readKeys()["common.test.untouched"] == KEYS( 'K', 0 ) );
}


BOOST_AUTO_TEST_CASE( TheUserFileHoldsOnlyWhatTheUserChanged )
{
    TEMP_DIRECTORY        directory;
    wxString              file = UserHotKeyFilePath( directory.m_path );
    DEFAULTS_TEST_ACTIONS actions;
    DEFAULT_HOTKEY_LAYER  layer = BuildDefaultHotKeyLayer();

    // Saved with nothing changed, the file holds nothing
    setToDefaults( actions, layer );
    WriteUserHotKeyConfig( actions.List(), layer, LEGACY_HOTKEY_MAPS(), file );

    HOTKEY_BINDING_MAP written;
    ReadHotKeyConfig( file, written );
    BOOST_CHECK( written.empty() );

    // One action changed: only it is written
    actions.untouched.SetHotKey( 'K', 0 );
    WriteUserHotKeyConfig( actions.List(), layer, LEGACY_HOTKEY_MAPS(), file );

    ReadHotKeyConfig( file, written );
    BOOST_CHECK_EQUAL( written.size(), 1u );
    BOOST_CHECK( written["common.test.untouched"] == KEYS( 'K', 0 ) );
}


BOOST_AUTO_TEST_CASE( ADeliberatelyUnboundActionIsWrittenWithEmptyKeys )
{
    TEMP_DIRECTORY        directory;
    wxString              file = UserHotKeyFilePath( directory.m_path );
    DEFAULTS_TEST_ACTIONS actions;
    DEFAULT_HOTKEY_LAYER  layer = BuildDefaultHotKeyLayer();

    setToDefaults( actions, layer );
    actions.toggleUnits.SetHotKey( 0, 0 );
    WriteUserHotKeyConfig( actions.List(), layer, LEGACY_HOTKEY_MAPS(), file );

    BOOST_CHECK( readWholeFile( file ).Contains( wxS( "common.Control.toggleUnits\t\t" ) ) );

    // Read back, it overrides the default table's binding: the action stays unbound
    HOTKEY_BINDING_MAP written;
    ReadHotKeyConfig( file, written );
    BOOST_REQUIRE( written.count( "common.Control.toggleUnits" ) );
    BOOST_CHECK( resolve( actions.toggleUnits, written ) == KEYS( 0, 0 ) );
}


BOOST_AUTO_TEST_CASE( AnActionSetBackToTheDefaultDropsOutOfTheFile )
{
    TEMP_DIRECTORY        directory;
    wxString              file = UserHotKeyFilePath( directory.m_path );
    DEFAULTS_TEST_ACTIONS actions;
    DEFAULT_HOTKEY_LAYER  layer = BuildDefaultHotKeyLayer();

    setToDefaults( actions, layer );
    actions.toggleUnits.SetHotKey( 'X', 0 );
    actions.untouched.SetHotKey( 'K', 0 );
    WriteUserHotKeyConfig( actions.List(), layer, LEGACY_HOTKEY_MAPS(), file );

    HOTKEY_BINDING_MAP written;
    ReadHotKeyConfig( file, written );
    BOOST_CHECK_EQUAL( written.size(), 2u );

    // toggleUnits goes back to the default table's Q
    actions.toggleUnits.SetHotKey( 'Q', 0 );
    WriteUserHotKeyConfig( actions.List(), layer, LEGACY_HOTKEY_MAPS(), file );

    written.clear();
    ReadHotKeyConfig( file, written );
    BOOST_CHECK_EQUAL( written.size(), 1u );
    BOOST_CHECK( !written.count( "common.Control.toggleUnits" ) );
    BOOST_CHECK( written.count( "common.test.untouched" ) );
}


BOOST_AUTO_TEST_CASE( ChangingTheTableAfterASaveReachesWhatTheUserNeverTouched )
{
    TEMP_DIRECTORY        directory;
    wxString              file = UserHotKeyFilePath( directory.m_path );
    DEFAULTS_TEST_ACTIONS actions;

    // A first version of the default table, and a save in which the user changed one action only
    DEFAULT_HOTKEY_LAYER firstTable = BuildHotKeyLayerFromText( "common.Control.toggleUnits\tQ\n" );

    setToDefaults( actions, firstTable );
    actions.untouched.SetHotKey( 'K', 0 );
    WriteUserHotKeyConfig( actions.List(), firstTable, LEGACY_HOTKEY_MAPS(), file );

    // The table then changes, as it does when step 3 fills it in
    DEFAULT_HOTKEY_LAYER laterTable = BuildHotKeyLayerFromText( "common.Control.toggleUnits\tT\n" );

    HOTKEY_BINDING_MAP userKeys;
    ReadHotKeyConfig( file, userKeys );

    auto resolveWith = [&]( const TOOL_ACTION& aAction, const DEFAULT_HOTKEY_LAYER& aLayer )
    {
        return ACTION_MANAGER::ResolveHotKey( aAction, std::map<std::string, int>(), aLayer, userKeys );
    };

    BOOST_CHECK( resolveWith( actions.toggleUnits, firstTable ) == KEYS( 'Q', 0 ) );
    BOOST_CHECK( resolveWith( actions.toggleUnits, laterTable ) == KEYS( 'T', 0 ) );
    BOOST_CHECK( resolveWith( actions.untouched, laterTable ) == KEYS( 'K', 0 ) );
}


BOOST_AUTO_TEST_CASE( ResetGivesTheTablesDefaults )
{
    DEFAULTS_TEST_ACTIONS actions;

    HOTKEY_STORE store;
    store.Init( actions.List(), false );

    auto keysOf = [&]( const TOOL_ACTION& aAction ) -> KEYS
    {
        for( HOTKEY_SECTION& section : store.GetSections() )
        {
            for( HOTKEY& hotkey : section.m_HotKeys )
            {
                if( hotkey.m_Actions[0] == &aAction )
                    return KEYS( hotkey.m_EditKeycode, hotkey.m_EditKeycodeAlt );
            }
        }

        return KEYS( -1, -1 );
    };

    store.ResetAllHotkeysToDefault();
    BOOST_CHECK( keysOf( actions.toggleUnits ) == KEYS( 'Q', 0 ) );
    BOOST_CHECK( keysOf( actions.customTrackViaSize ) == KEYS( WXK_TAB, 0 ) );
    BOOST_CHECK( keysOf( actions.untouched ) == KEYS( 'K', 'B' ) );

    // A key edited in the store goes back to the default
    store.GetSections()[0].m_HotKeys[0].m_EditKeycode = 'J';
    store.ResetAllHotkeysToDefault();
    BOOST_CHECK( keysOf( actions.toggleUnits ) == KEYS( 'Q', 0 ) );
    BOOST_CHECK( keysOf( actions.zoomCenter ) == KEYS( WXK_HOME, 0 ) );
}


BOOST_AUTO_TEST_CASE( ConflictChecksRunOnTheResolvedSet )
{
    DEFAULTS_TEST_ACTIONS actions;

    HOTKEY_STORE store;
    store.Init( actions.List(), false );
    HOTKEY* conflict = nullptr;

    // H is free, and Q is toggleUnits', which the router's action can no longer take
    store.ResetAllHotkeysToDefault();
    BOOST_CHECK( !store.CheckKeyConflicts( &actions.untouched, 'H', &conflict ) );
    BOOST_CHECK( store.CheckKeyConflicts( &actions.customTrackViaSize, 'Q', &conflict ) );
    BOOST_CHECK( conflict && conflict->m_Actions[0] == &actions.toggleUnits );
}


BOOST_AUTO_TEST_CASE( ActionNamesInATableAreChecked )
{
    DEFAULTS_TEST_ACTIONS actions;
    DEFAULT_HOTKEY_LAYER  layer = BuildHotKeyLayerFromText(
            "common.Control.toggleUnits\tQ\ncommon.Control.noSuchAction\tW\npcbnew.other.noSuchAction\tE\n" );

    std::vector<std::string> unregistered = UnregisteredActionNames( layer, actions.List(), { "common." } );

    // Only the prefix asked for is checked, and only a name nothing registers is reported
    BOOST_CHECK( unregistered == std::vector<std::string>( { "common.Control.noSuchAction" } ) );
}


BOOST_AUTO_TEST_CASE( AKeyIsTakenInTheScopeOfTheActionThatBindsIt )
{
    // common binds Q, the schematic editor W, the PCB editor W and E
    DEFAULT_HOTKEY_LAYER layer =
            BuildHotKeyLayerFromText( "common.test.a\tQ\neeschema.test.b\tW\npcbnew.test.c\tW\npcbnew.test.d\tE\n" );

    BOOST_CHECK( layer.m_takenKeysByScope.at( "common." ) == std::set<int>( { 'Q' } ) );
    BOOST_CHECK( layer.m_takenKeysByScope.at( "sch." ) == std::set<int>( { 'W' } ) );
    BOOST_CHECK( layer.m_takenKeysByScope.at( "pcb." ) == std::set<int>( { 'W', 'E' } ) );
    BOOST_CHECK( layer.m_takenKeys == std::set<int>( { 'Q', 'W', 'E' } ) );

    auto keyOf = [&]( const char* aName, int aKey, const char* aEditor )
    {
        return ApplyHotKeyLayer( layer, aName, KEYS( aKey, 0 ), aEditor ).first;
    };

    // A key a common action binds is taken in every editor, from every action
    BOOST_CHECK_EQUAL( keyOf( "sch.test.x", 'Q', "sch." ), 0 );
    BOOST_CHECK_EQUAL( keyOf( "pcb.test.x", 'Q', "pcb." ), 0 );
    BOOST_CHECK_EQUAL( keyOf( "common.test.x", 'Q', "sch." ), 0 );
    BOOST_CHECK_EQUAL( keyOf( "common.test.x", 'Q', "pcb." ), 0 );
    BOOST_CHECK_EQUAL( keyOf( "common.test.x", 'Q', "" ), 0 );

    // A key an editor's action binds is taken in that editor only
    BOOST_CHECK_EQUAL( keyOf( "sch.test.x", 'W', "sch." ), 0 );
    BOOST_CHECK_EQUAL( keyOf( "pcb.test.x", 'W', "pcb." ), 0 );
    BOOST_CHECK_EQUAL( keyOf( "sch.test.x", 'E', "sch." ), 'E' ); // only the PCB editor binds E
    BOOST_CHECK_EQUAL( keyOf( "pcb.test.x", 'E', "pcb." ), 0 );

    // An action that is in every editor loses the keys of the editor it is resolved for
    BOOST_CHECK_EQUAL( keyOf( "common.test.x", 'E', "sch." ), 'E' );
    BOOST_CHECK_EQUAL( keyOf( "common.test.x", 'E', "pcb." ), 0 );
    BOOST_CHECK_EQUAL( keyOf( "common.test.x", 'W', "sch." ), 0 );

    // ... and the keys of every editor when the editor is not known (a hotkey editor that lists several)
    BOOST_CHECK_EQUAL( keyOf( "common.test.x", 'E', "" ), 0 );

    // An action of a program with no table of its own loses only what common takes
    BOOST_CHECK_EQUAL( keyOf( "kicad.test.x", 'W', "" ), 'W' );
    BOOST_CHECK_EQUAL( keyOf( "kicad.test.x", 'Q', "" ), 0 );

    // The table's own binding wins over all of it, and a key nobody binds is untouched
    BOOST_CHECK( ApplyHotKeyLayer( layer, "pcb.test.c", KEYS( 'Q', 0 ), "pcb." ) == KEYS( 'W', 0 ) );
    BOOST_CHECK_EQUAL( keyOf( "pcb.test.x", 'K', "pcb." ), 'K' );

    // The alternate key is scoped the same way
    BOOST_CHECK( ApplyHotKeyLayer( layer, "sch.test.x", KEYS( 'W', 'E' ), "sch." ) == KEYS( 0, 'E' ) );
    BOOST_CHECK( ApplyHotKeyLayer( layer, "pcb.test.x", KEYS( 'E', 'W' ), "pcb." ) == KEYS( 0, 0 ) );

    // The scope of a name
    BOOST_CHECK_EQUAL( HotKeyScopeOf( "sch.Sequence.zoom" ), "sch." );
    BOOST_CHECK_EQUAL( HotKeyScopeOf( "nodots" ), "" );

    // An inactive layer changes nothing in any scope
    BOOST_CHECK( ApplyHotKeyLayer( DEFAULT_HOTKEY_LAYER(), "pcb.test.x", KEYS( 'E', 'W' ), "pcb." )
                 == KEYS( 'E', 'W' ) );
}


BOOST_AUTO_TEST_CASE( TheEditorsOwnKeysAreResolvedPerEditorByTheActionManager )
{
    // The same key means a different action in each editor, because two editor-prefixed actions bind it
    DEFAULT_HOTKEY_LAYER layer = BuildHotKeyLayerFromText( "sch.test.wire\tCtrl+W\npcbnew.test.track\tCtrl+W\n" );

    TOOL_ACTION stockWire = TOOL_ACTION( TOOL_ACTION_ARGS()
                                                 .Name( "common.test.closeWindow" )
                                                 .FriendlyName( "Close" )
                                                 .Scope( AS_GLOBAL )
                                                 .DefaultHotkey( MD_CTRL + 'W' ) );
    TOOL_ACTION schWire = TOOL_ACTION( TOOL_ACTION_ARGS().Name( "sch.test.wire" ).Scope( AS_GLOBAL ) );
    TOOL_ACTION pcbTrack = TOOL_ACTION( TOOL_ACTION_ARGS().Name( "pcb.test.track" ).Scope( AS_GLOBAL ) );

    auto keys = [&]( const TOOL_ACTION& aAction, const char* aEditor )
    {
        return ACTION_MANAGER::ResolveHotKey( aAction, std::map<std::string, int>(), layer, HOTKEY_BINDING_MAP(),
                                              aEditor );
    };

    BOOST_CHECK( keys( schWire, "sch." ) == KEYS( MD_CTRL + 'W', 0 ) );
    BOOST_CHECK( keys( pcbTrack, "pcb." ) == KEYS( MD_CTRL + 'W', 0 ) );

    // A common action that has Ctrl+W loses it in each editor, because each binds it
    BOOST_CHECK( keys( stockWire, "sch." ) == KEYS( 0, 0 ) );
    BOOST_CHECK( keys( stockWire, "pcb." ) == KEYS( 0, 0 ) );

    // In an editor that does not bind it, it keeps it
    BOOST_CHECK( keys( stockWire, "gbr." ) == KEYS( MD_CTRL + 'W', 0 ) );
    BOOST_CHECK( ACTION_MANAGER::EditorScopeOf( KICAD_MAIN_FRAME_T ).empty() );
    BOOST_CHECK_EQUAL( ACTION_MANAGER::EditorScopeOf( FRAME_SCH ), "sch." );
    BOOST_CHECK_EQUAL( ACTION_MANAGER::EditorScopeOf( FRAME_PCB_EDITOR ), "pcb." );
}


BOOST_AUTO_TEST_CASE( TheKeySequenceHintDelayHasADefaultARangeAndOldFilesLoadTheDefault )
{
    COMMON_SETTINGS settings;

    settings.Load();
    BOOST_CHECK_EQUAL( settings.m_Input.key_sequence_hint_delay_ms, 300 );

    // Round trip, including 0 ("show the menu at once") and the ends of the range
    for( int delay : { 0, 1, 750, 5000 } )
    {
        settings.m_Input.key_sequence_hint_delay_ms = delay;
        settings.Store();
        settings.m_Input.key_sequence_hint_delay_ms = 17;
        settings.Load();
        BOOST_CHECK_EQUAL( settings.m_Input.key_sequence_hint_delay_ms, delay );
    }

    // A file from before the setting existed has no such entry, and a file with a value outside the range has a
    // bad one: both load the default, whatever was in memory
    TEMP_DIRECTORY directory;

    settings.m_Input.key_sequence_hint_delay_ms = 750;
    settings.Store();
    BOOST_REQUIRE( settings.SaveToFile( directory.m_path, true ) );

    wxFileName  fileName( directory.m_path, settings.GetFullFilename() );
    std::string written = readWholeFile( fileName.GetFullPath() ).ToStdString();

    BOOST_REQUIRE_MESSAGE( written.find( "\"key_sequence_hint_delay_ms\": 750" ) != std::string::npos,
                           "the setting is not in the file the settings wrote" );

    auto loadWith = [&]( const std::string& aReplacement )
    {
        std::string text = written;
        size_t      at = text.find( "\"key_sequence_hint_delay_ms\": 750," );

        BOOST_REQUIRE( at != std::string::npos );
        text.replace( at, std::string( "\"key_sequence_hint_delay_ms\": 750," ).size(), aReplacement );

        wxFFile file( fileName.GetFullPath(), wxS( "wb" ) );
        file.Write( text.data(), text.size() );
        file.Close();

        settings.m_Input.key_sequence_hint_delay_ms = 750;
        BOOST_REQUIRE( settings.LoadFromFile( directory.m_path ) );
        return settings.m_Input.key_sequence_hint_delay_ms;
    };

    BOOST_CHECK_EQUAL( loadWith( "" ), 300 );
    BOOST_CHECK_EQUAL( loadWith( "\"key_sequence_hint_delay_ms\": -5," ), 300 );
    BOOST_CHECK_EQUAL( loadWith( "\"key_sequence_hint_delay_ms\": 99999," ), 300 );
    BOOST_CHECK_EQUAL( loadWith( "\"key_sequence_hint_delay_ms\": 0," ), 0 );
    BOOST_CHECK_EQUAL( loadWith( "\"key_sequence_hint_delay_ms\": 750," ), 750 );
}

BOOST_AUTO_TEST_CASE( ThePopupReadsTheDelayAtEachKeyWithoutARestart )
{
    // The Preferences page stores the control's value in the program's common settings, and the controller reads that
    // object each time it arms the popup, so a change shows at once in every open frame
    COMMON_SETTINGS* settings = Pgm().GetCommonSettings();

    BOOST_REQUIRE( settings );

    const int original = settings->m_Input.key_sequence_hint_delay_ms;

    for( int delay : { 0, 50, 650, 2000 } )
    {
        settings->m_Input.key_sequence_hint_delay_ms = delay;
        BOOST_CHECK_EQUAL( KEY_SEQUENCE_CONTROLLER::HintDelayMilliseconds(), delay );
    }

    settings->m_Input.key_sequence_hint_delay_ms = original;
}


BOOST_AUTO_TEST_CASE( TheRightClickSettingIsOnUnlessSetExplicitly )
{
    COMMON_SETTINGS settings;

    settings.ResetToDefaults();

    // A configuration with no such key cancels the command on a right-click, as does -1 from an older file
    BOOST_CHECK_EQUAL( settings.m_Input.right_click_cancels, 1 );

    // Round trip, and a file from before the setting has no key
    for( int value : { 0, 1, -1 } )
    {
        settings.m_Input.right_click_cancels = value;
        settings.Store();
        settings.m_Input.right_click_cancels = 7;
        settings.Load();
        BOOST_CHECK_EQUAL( settings.m_Input.right_click_cancels, value );
    }
}


BOOST_AUTO_TEST_CASE( ShiftCtrlClickAddsANetToTheHighlight )
{
    // Ctrl+click highlighting on, as the default table's preset sets it
    BOOST_CHECK( SELECTION_TOOL::IsHighlightAddModifier( true, true, true ) );

    // With Ctrl+click highlighting off, Shift+Ctrl+click keeps the subtractive selection it always gave
    BOOST_CHECK( !SELECTION_TOOL::IsHighlightAddModifier( true, true, false ) );

    // Neither Ctrl alone nor Shift alone
    BOOST_CHECK( !SELECTION_TOOL::IsHighlightAddModifier( true, false, true ) );
    BOOST_CHECK( !SELECTION_TOOL::IsHighlightAddModifier( false, true, true ) );
}


BOOST_AUTO_TEST_CASE( AnExistingConfigurationGetsTheMousePresetOnceAndNeverAgain )
{
    COMMON_SETTINGS settings;

    settings.ResetToDefaults();

    COMMON_SETTINGS::INPUT& input = settings.m_Input;

    // An existing configuration that has not had the preset, with KiCad's own mouse settings
    input.touchpad_mode = TOUCHPAD_MODE::NATIVE_GESTURES;
    input.scroll_modifier_zoom = 0;
    input.scroll_modifier_pan_h = WXK_CONTROL;
    input.scroll_modifier_pan_v = WXK_SHIFT;
    input.horizontal_pan = false;
    input.drag_middle = MOUSE_DRAG_ACTION::NONE;
    input.drag_right = MOUSE_DRAG_ACTION::NONE;
    input.is_mouse_preset_applied = false;

    // The wheel scrolls, Shift+wheel scrolls sideways, Ctrl+wheel zooms, right-drag pans and middle-drag zooms, and
    // the user is told, which is what a true result means
    BOOST_CHECK( settings.ApplyMousePresetOnce() );
    BOOST_CHECK( input.touchpad_mode == TOUCHPAD_MODE::SCROLL_GESTURES );
    BOOST_CHECK_EQUAL( input.scroll_modifier_zoom, (int) WXK_CONTROL );
    BOOST_CHECK_EQUAL( input.scroll_modifier_pan_h, (int) WXK_SHIFT );
    BOOST_CHECK_EQUAL( input.scroll_modifier_pan_v, 0 );
    BOOST_CHECK( input.horizontal_pan );
    BOOST_CHECK( input.drag_right == MOUSE_DRAG_ACTION::PAN );
    BOOST_CHECK( input.drag_middle == MOUSE_DRAG_ACTION::ZOOM );
    BOOST_CHECK( input.is_mouse_preset_applied );

    // Never again, and what the user changes afterwards stays changed
    input.scroll_modifier_zoom = 0;
    input.drag_middle = MOUSE_DRAG_ACTION::PAN;
    BOOST_CHECK( !settings.ApplyMousePresetOnce() );
    BOOST_CHECK_EQUAL( input.scroll_modifier_zoom, 0 );
    BOOST_CHECK( input.drag_middle == MOUSE_DRAG_ACTION::PAN );

    // ... across a restart
    settings.Store();
    input.is_mouse_preset_applied = false;
    settings.Load();
    BOOST_CHECK( input.is_mouse_preset_applied );
    BOOST_CHECK( !settings.ApplyMousePresetOnce() );
    BOOST_CHECK_EQUAL( input.scroll_modifier_zoom, 0 );
}


BOOST_AUTO_TEST_CASE( AFreshConfigurationStartsWithTheMousePresetAndSaysNothing )
{
    COMMON_SETTINGS settings;

    settings.ResetToDefaults();

    COMMON_SETTINGS::INPUT& input = settings.m_Input;

    // The defaults are the preset's values, so the preset changes nothing and there is nothing to tell the user
    BOOST_CHECK( input.touchpad_mode == TOUCHPAD_MODE::SCROLL_GESTURES );
    BOOST_CHECK_EQUAL( input.scroll_modifier_zoom, (int) WXK_CONTROL );
    BOOST_CHECK_EQUAL( input.scroll_modifier_pan_h, (int) WXK_SHIFT );
    BOOST_CHECK_EQUAL( input.scroll_modifier_pan_v, 0 );
    BOOST_CHECK( input.horizontal_pan );
    BOOST_CHECK( input.drag_right == MOUSE_DRAG_ACTION::PAN );
    BOOST_CHECK( input.drag_middle == MOUSE_DRAG_ACTION::ZOOM );

    BOOST_CHECK( !input.is_mouse_preset_applied );
    BOOST_CHECK( !settings.ApplyMousePresetOnce() );
    BOOST_CHECK( input.is_mouse_preset_applied );
}


BOOST_AUTO_TEST_CASE( AnExistingConfigurationThatHadThePresetIsLeftAlone )
{
    COMMON_SETTINGS settings;

    settings.ResetToDefaults();

    COMMON_SETTINGS::INPUT& input = settings.m_Input;

    // The user took the preset once and then chose their own wheel and buttons
    input.is_mouse_preset_applied = true;
    input.touchpad_mode = TOUCHPAD_MODE::NATIVE_GESTURES;
    input.scroll_modifier_zoom = 0;
    input.drag_middle = MOUSE_DRAG_ACTION::NONE;

    BOOST_CHECK( !settings.ApplyMousePresetOnce() );
    BOOST_CHECK( input.touchpad_mode == TOUCHPAD_MODE::NATIVE_GESTURES );
    BOOST_CHECK_EQUAL( input.scroll_modifier_zoom, 0 );
    BOOST_CHECK( input.drag_middle == MOUSE_DRAG_ACTION::NONE );
}


BOOST_AUTO_TEST_CASE( AContextActionKeepsItsKeyWhereARootTakesItAndAGlobalOneLosesIt )
{
    // F is the root of the File sequences. In a command it is still the router's "finish": a context action of the
    // active tool wins its letter, which is Altium's rule that in-command keys win (note, #key-sequences)
    DEFAULT_HOTKEY_LAYER layer = BuildHotKeyLayerFromText( "common.Sequence.file\tF\n" );

    TOOL_ACTION finish = TOOL_ACTION(
            TOOL_ACTION_ARGS().Name( "pcb.InteractiveRouter.AttemptFinish" ).Scope( AS_CONTEXT ).DefaultHotkey( 'F' ) );
    TOOL_ACTION flip = TOOL_ACTION( TOOL_ACTION_ARGS()
                                            .Name( "pcb.InteractiveEdit.flip" )
                                            .FriendlyName( "Flip" )
                                            .Scope( AS_GLOBAL )
                                            .DefaultHotkey( 'F' ) );

    auto keys = [&]( const TOOL_ACTION& aAction )
    {
        return ACTION_MANAGER::ResolveHotKey( aAction, std::map<std::string, int>(), layer, HOTKEY_BINDING_MAP(),
                                              "pcb." );
    };

    BOOST_CHECK( keys( finish ) == KEYS( 'F', 0 ) );
    BOOST_CHECK( keys( flip ) == KEYS( 0, 0 ) );

    // The user's own file still wins over both, and a context action the table names gets the table's key
    DEFAULT_HOTKEY_LAYER named =
            BuildHotKeyLayerFromText( "common.Sequence.file\tF\npcbnew.InteractiveRouter.AttemptFinish\tShift+F\n" );

    BOOST_CHECK(
            ACTION_MANAGER::ResolveHotKey( finish, std::map<std::string, int>(), named, HOTKEY_BINDING_MAP(), "pcb." )
            == KEYS( MD_SHIFT + 'F', 0 ) );
}

BOOST_AUTO_TEST_SUITE_END()
