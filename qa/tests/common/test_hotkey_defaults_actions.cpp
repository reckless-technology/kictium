/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include <boost/test/unit_test.hpp>

#include <boost/test/unit_test.hpp>

#include <algorithm>
#include <tuple>
#include <hotkeys_basic.h>
#include <hotkey_defaults.h>
#include <tool/action_manager.h>
#include <tool/tool_event.h>
#include <tool/tool_action.h>

// Every action the default table names is an action this program registers (Altium-style note, section 8). This
// file is built into each QA executable that links actions, with the action name prefixes that executable owns in
// HOTKEY_DEFAULTS_QA_PREFIXES: a table also names the other editors' actions, and they are checked where those are
// linked.

#ifndef HOTKEY_DEFAULTS_QA_PREFIXES
#error "HOTKEY_DEFAULTS_QA_PREFIXES: the action name prefixes this executable links"
#endif

BOOST_AUTO_TEST_SUITE( HotkeyDefaultsActions )

BOOST_AUTO_TEST_CASE( EveryActionInTheHotkeyTableIsRegistered )
{
    std::vector<TOOL_ACTION*> registered( ACTION_MANAGER::GetActionList().begin(),
                                          ACTION_MANAGER::GetActionList().end() );

    {
        DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

        // The default table must exist, or this test passes on nothing.
        BOOST_CHECK_MESSAGE( !layer.m_bindings.empty(), "the hotkey table is empty" );

        std::vector<std::string> unregistered =
                UnregisteredActionNames( layer, registered, { HOTKEY_DEFAULTS_QA_PREFIXES } );

        // Each name is a failure of its own, so a typo is named
        // The PCB editor registers magneticSnapToggle under common.; only an executable that links it can check it
        const std::string pcbOwnedName = "common.Control.magneticSnapToggle";
        bool              hasPcbActions = false;

        for( const std::string& prefix : std::vector<std::string>( { HOTKEY_DEFAULTS_QA_PREFIXES } ) )
            hasPcbActions = hasPcbActions || prefix == "pcbnew.";

        if( !hasPcbActions )
            unregistered.erase( std::remove( unregistered.begin(), unregistered.end(), pcbOwnedName ),
                                unregistered.end() );

        for( const std::string& name : unregistered )
            BOOST_ERROR( "default table names an action nothing registers: " << name );

        // ... and the check is on something: the table has names under this executable's prefixes
        size_t checked = 0;

        for( const auto& [name, keys] : layer.m_bindings )
        {
            for( const std::string& prefix : std::vector<std::string>( { HOTKEY_DEFAULTS_QA_PREFIXES } ) )
                checked += name.compare( 0, prefix.size(), prefix ) == 0 ? 1 : 0;
        }

        BOOST_CHECK_GE( checked, 10u );
        BOOST_TEST_MESSAGE( checked << " names of the default table checked against the registered actions" );
    }
}


BOOST_AUTO_TEST_CASE( EveryKeyOfTheAltiumTableIsSpelledTheWayTheHotkeyFileSpellsIt )
{
    std::string table = DefaultHotKeyTableText();
    size_t      keysChecked = 0;
    size_t      lineStart = 0;

    while( lineStart < table.size() )
    {
        size_t lineEnd = table.find( '\n', lineStart );

        if( lineEnd == std::string::npos )
            lineEnd = table.size();

        std::string line = table.substr( lineStart, lineEnd - lineStart );

        lineStart = lineEnd + 1;

        if( line.empty() || line[0] == '#' )
            continue;

        std::vector<std::string> fields;
        size_t                   fieldStart = 0;

        while( fieldStart <= line.size() )
        {
            size_t fieldEnd = line.find( '\t', fieldStart );

            if( fieldEnd == std::string::npos )
                fieldEnd = line.size();

            fields.push_back( line.substr( fieldStart, fieldEnd - fieldStart ) );
            fieldStart = fieldEnd + 1;
        }

        BOOST_CHECK_MESSAGE( fields.size() >= 2 && fields.size() <= 3,
                             "a line of the table has " << fields.size() << " fields: " << line );

        for( size_t i = 1; i < fields.size(); ++i )
        {
            if( fields[i].empty() )
                continue;

            // The table is read in this platform's spelling (Cmd and Option on macOS), so check that one
            const std::string spelling = PlatformKeyNames( fields[i] );
            const int         code = KeyCodeFromKeyName( wxString::FromUTF8( spelling ) );

            // KeyCodeFromKeyName() gives -1 for a name it cannot read
            BOOST_CHECK_MESSAGE( code > 0, "the key \"" << spelling << "\" of " << fields[0] << " is not a key" );
            BOOST_CHECK_MESSAGE( KeyNameFromKeyCode( code ).ToStdString() == spelling,
                                 "the key \"" << spelling << "\" of " << fields[0] << " is spelled "
                                              << KeyNameFromKeyCode( code ).ToStdString() << " by the hotkey file" );
            ++keysChecked;
        }
    }

    BOOST_CHECK_GE( keysChecked, 40u );
}


BOOST_AUTO_TEST_CASE( NoTwoActionsInOneScopeAndToolShareAKey )
{
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();
    size_t               keysResolved = 0;

    // Each editor this executable links is a scope, with the actions of common beside its own: a key may be one thing in
    // the schematic editor and another in the PCB editor, but within one a tool's actions must not share it. A context
    // action and a global one of the same tool may: the context one runs while its tool is running, as Shift+R is
    // Component Re-route while a part moves and rotates it otherwise
    for( const std::string& scope : std::vector<std::string>( { HOTKEY_DEFAULTS_QA_PREFIXES } ) )
    {
        std::map<std::tuple<std::string, int, bool>, std::vector<std::string>> actionsByToolAndKey;

        for( const TOOL_ACTION* action : ACTION_MANAGER::GetActionList() )
        {
            std::string actionScope = HotKeyScopeOf( action->GetName() );

            if( actionScope != "common." && actionScope != scope )
                continue;

            std::pair<int, int> keys = ACTION_MANAGER::ResolveHotKey( *action, std::map<std::string, int>(), layer,
                                                                      HOTKEY_BINDING_MAP(), scope );

            for( int key : { keys.first, keys.second } )
            {
                if( key > 0 )
                {
                    actionsByToolAndKey[{ action->GetToolName(), key, action->GetScope() == AS_CONTEXT }].push_back(
                            action->GetName() );
                    ++keysResolved;
                }
            }
        }

        for( const auto& [toolAndKey, names] : actionsByToolAndKey )
        {
            // A clash between two actions the table never touched is the compiled defaults', and not the table's
            bool isTableAction = std::any_of( names.begin(), names.end(),
                                              [&]( const std::string& aName )
                                              {
                                                  return layer.m_bindings.count( aName ) > 0;
                                              } );

            if( names.size() < 2 || !isTableAction )
                continue;

            std::string list;

            for( const std::string& name : names )
                list += " " + name;

            BOOST_ERROR( scope << " tool " << std::get<0>( toolAndKey ) << ": "
                               << KeyNameFromKeyCode( std::get<1>( toolAndKey ) ) << " is the key of" << list );
        }
    }

    BOOST_CHECK_GE( keysResolved, 50u );
}


BOOST_AUTO_TEST_CASE( TheContextAliasesAreBoundOnlyByTheTable )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();
    size_t               aliases = 0;
    size_t               expected = 0;

    for( const std::string& prefix : std::vector<std::string>( { HOTKEY_DEFAULTS_QA_PREFIXES } ) )
    {
        // The schematic editor's move and placement loops have five aliases each, the PCB editor's six for moving (rotate both ways, flip, mirror both ways, properties) and four for placing, the length
        // tuner six (amplitude, spacing and miter, down and up) and the router five (the router mode, the next track width and
        // via size, and the next and previous layer)
        expected += prefix == "eeschema." ? 10 : prefix == "pcbnew." ? 21 : 0;
    }

    for( const TOOL_ACTION* alias : ACTION_MANAGER::GetActionList() )
    {
        if( !alias->GetForwardTarget() )
            continue;

        ++aliases;

        BOOST_TEST_CONTEXT( alias->GetName() )
        {
            // An alias belongs to the tool whose loop runs, forwards to a real action and has no key of its own
            BOOST_CHECK( alias->GetScope() == AS_CONTEXT );
            BOOST_CHECK_EQUAL( alias->GetDefaultHotKey(), 0 );
            BOOST_CHECK_EQUAL( alias->GetDefaultHotKeyAlt(), 0 );
            BOOST_CHECK( alias->GetForwardTarget()->GetScope() == AS_GLOBAL );
            BOOST_CHECK( alias->GetForwardTarget()->GetForwardTarget() == nullptr );

            const std::string scope = HotKeyScopeOf( alias->GetName() );

            // The compiled defaults never reach it by a key
            std::pair<int, int> compiledKeys = ACTION_MANAGER::ResolveHotKey(
                    *alias, std::map<std::string, int>(), DEFAULT_HOTKEY_LAYER(), HOTKEY_BINDING_MAP(), scope );

            BOOST_CHECK_EQUAL( compiledKeys.first, 0 );
            BOOST_CHECK_EQUAL( compiledKeys.second, 0 );

            // The Altium-style table binds it
            std::pair<int, int> keys = ACTION_MANAGER::ResolveHotKey( *alias, std::map<std::string, int>(), altium,
                                                                      HOTKEY_BINDING_MAP(), scope );

            BOOST_CHECK_MESSAGE( keys.first > 0, "the Altium-style table binds no key to " << alias->GetName() );
        }
    }

    BOOST_CHECK_EQUAL( aliases, expected );
}


BOOST_AUTO_TEST_CASE( TabIsPropertiesInTheLoopsAndNoLongerNextItemOrSkip )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();

    // Whoever links these actions: Tab is not what the compiled defaults made it
    for( const TOOL_ACTION* action : ACTION_MANAGER::GetActionList() )
    {
        const std::string& name = action->GetName();

        if( name != "eeschema.EditorControl.nextNetItem" && name != "pcbnew.InteractiveEdit.skip" )
            continue;

        std::pair<int, int> compiled =
                ACTION_MANAGER::ResolveHotKey( *action, std::map<std::string, int>(), DEFAULT_HOTKEY_LAYER(),
                                               HOTKEY_BINDING_MAP(), HotKeyScopeOf( name ) );
        std::pair<int, int> tabled = ACTION_MANAGER::ResolveHotKey( *action, std::map<std::string, int>(), altium,
                                                                    HOTKEY_BINDING_MAP(), HotKeyScopeOf( name ) );

        BOOST_CHECK_MESSAGE( compiled.first == WXK_TAB, name << " holds Tab in the compiled defaults" );
        BOOST_CHECK_MESSAGE( tabled.first == 0 && tabled.second == 0, name << " keeps Tab in the table" );
    }
}


BOOST_AUTO_TEST_CASE( TheAlignKeysAndCtrlBAndCtrlHAreBoundAsAltiumHasThem )
{
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    struct EXPECTED_KEY
    {
        std::string m_name;
        int         m_key;
    };

    // Shift+Ctrl+L, R, T, B, H and V align and distribute in the PCB editor, B (and D, to grid) in the schematic editor;
    // Ctrl+H and Ctrl+B select connected copper and the board in the PCB editor (#225)
    const std::vector<EXPECTED_KEY> expected = {
        { "pcbnew.AlignAndDistribute.alignLeft", MD_CTRL + MD_SHIFT + 'L' },
        { "pcbnew.AlignAndDistribute.alignRight", MD_CTRL + MD_SHIFT + 'R' },
        { "pcbnew.AlignAndDistribute.alignTop", MD_CTRL + MD_SHIFT + 'T' },
        { "pcbnew.AlignAndDistribute.alignBottom", MD_CTRL + MD_SHIFT + 'B' },
        { "pcbnew.AlignAndDistribute.distributeHorizontallyGaps", MD_CTRL + MD_SHIFT + 'H' },
        { "pcbnew.AlignAndDistribute.distributeVerticallyGaps", MD_CTRL + MD_SHIFT + 'V' },
        { "pcbnew.InteractiveSelection.SelectConnectedCopper", MD_CTRL + 'H' },
        { "pcbnew.InteractiveSelection.SelectBoard", MD_CTRL + 'B' },
        { "eeschema.Align.alignBottom", MD_CTRL + MD_SHIFT + 'B' },
        { "eeschema.AlignToGrid", MD_CTRL + MD_SHIFT + 'D' },
    };

    const std::vector<std::string> prefixes( { HOTKEY_DEFAULTS_QA_PREFIXES } );
    size_t                         checked = 0;

    for( const EXPECTED_KEY& entry : expected )
    {
        std::string scope = HotKeyScopeOf( entry.m_name );

        if( std::find( prefixes.begin(), prefixes.end(), scope ) == prefixes.end() )
            continue;

        const TOOL_ACTION* action = nullptr;

        for( const TOOL_ACTION* candidate : ACTION_MANAGER::GetActionList() )
        {
            if( candidate->GetName() == entry.m_name )
                action = candidate;
        }

        BOOST_REQUIRE_MESSAGE( action, entry.m_name << " is not registered" );

        std::pair<int, int> keys = ACTION_MANAGER::ResolveHotKey( *action, std::map<std::string, int>(), layer,
                                                                  HOTKEY_BINDING_MAP(), scope );

        BOOST_CHECK_MESSAGE( keys.first == entry.m_key, entry.m_name << " is on " << keys.first << ", not on "
                                                                     << KeyNameFromKeyCode( entry.m_key ) );
        ++checked;

        // No other action of the editor, nor of common, holds the key, as primary or alternate
        for( const TOOL_ACTION* other : ACTION_MANAGER::GetActionList() )
        {
            std::string otherScope = HotKeyScopeOf( other->GetName() );

            if( other == action || ( otherScope != "common." && otherScope != scope ) )
                continue;

            std::pair<int, int> otherKeys = ACTION_MANAGER::ResolveHotKey( *other, std::map<std::string, int>(), layer,
                                                                           HOTKEY_BINDING_MAP(), scope );

            BOOST_CHECK_MESSAGE( otherKeys.first != entry.m_key && otherKeys.second != entry.m_key,
                                 other->GetName() << " also holds " << KeyNameFromKeyCode( entry.m_key )
                                                  << ", the key of " << entry.m_name );
        }
    }

    BOOST_CHECK_EQUAL( checked, std::count_if( expected.begin(), expected.end(),
                                               [&]( const EXPECTED_KEY& aEntry )
                                               {
                                                   return std::find( prefixes.begin(), prefixes.end(),
                                                                     HotKeyScopeOf( aEntry.m_name ) )
                                                          != prefixes.end();
                                               } ) );
}


BOOST_AUTO_TEST_CASE( FullScreenIsOnAltF5InEveryEditorAndNothingElseHoldsIt )
{
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();
    const int            altF5 = static_cast<int>( MD_ALT ) + static_cast<int>( WXK_F5 );

    const TOOL_ACTION* fullScreen = nullptr;

    for( const TOOL_ACTION* action : ACTION_MANAGER::GetActionList() )
    {
        if( action->GetName() == "common.Control.fullScreen" )
            fullScreen = action;
    }

    BOOST_REQUIRE( fullScreen );

    for( const std::string& scope : std::vector<std::string>( { HOTKEY_DEFAULTS_QA_PREFIXES } ) )
    {
        BOOST_CHECK_EQUAL( ACTION_MANAGER::ResolveHotKey( *fullScreen, std::map<std::string, int>(), layer,
                                                          HOTKEY_BINDING_MAP(), scope )
                                   .first,
                           altF5 );

        for( const TOOL_ACTION* other : ACTION_MANAGER::GetActionList() )
        {
            std::string otherScope = HotKeyScopeOf( other->GetName() );

            if( other == fullScreen || ( otherScope != "common." && otherScope != scope ) )
                continue;

            std::pair<int, int> keys = ACTION_MANAGER::ResolveHotKey( *other, std::map<std::string, int>(), layer,
                                                                      HOTKEY_BINDING_MAP(), scope );

            BOOST_CHECK_MESSAGE( keys.first != altF5 && keys.second != altF5, other->GetName()
                                                                                      << " also holds Alt+F5" );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()
