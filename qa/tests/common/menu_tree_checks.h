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

#ifndef MENU_TREE_CHECKS_H
#define MENU_TREE_CHECKS_H

#include <boost/test/unit_test.hpp>

#include <algorithm>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <hotkey_defaults.h>
#include <key_sequence.h>
#include <menu_def.h>
#include <tool/action_manager.h>
#include <tool/tool_action.h>


/// A row of the Altium-style note's mapping table that is marked "=": the action exists.
struct MENU_TREE_ROW
{
    const char* m_sequence;   ///< the keys, as the note writes them: "P V N"
    const char* m_actionName; ///< the action's registered name
    bool        m_isMenuPath; ///< whether the keys name a path of entries' keys through the tree
};


/// Checks of an editor's menu tree, shared by the executables that link that editor's actions.
namespace MENU_TREE_CHECKS
{

inline const TOOL_ACTION* FindRegistered( const std::string& aName )
{
    for( const TOOL_ACTION* action : ACTION_MANAGER::GetActionList() )
    {
        if( action->GetName() == aName )
            return action;
    }

    return nullptr;
}


/// The keys of a sequence as the note writes it ("P V N"): the first letter of each word
inline std::vector<wxUniChar> SequenceKeys( const std::string& aSequence )
{
    std::vector<wxUniChar> keys;
    std::istringstream     stream( aSequence );
    std::string            key;

    while( stream >> key )
        keys.push_back( wxUniChar( key[0] ) );

    return keys;
}


/// The entry a sequence of keys selects, by the rule the key-sequence engine uses: the first key names a menu or a
/// submenu of one, the rest are the keys of entries.
inline const MENU_DEF* ResolveSequence( const MENU_DEF& aBar, const std::string& aSequence )
{
    return KEY_SEQUENCE::Resolve( aBar, SequenceKeys( aSequence ) );
}


/// Log each problem and fail when there is one. The problems come from the functions below, which are plain functions
/// so a test can also show that a faulty tree produces some.
inline void ExpectNoProblems( const std::vector<std::string>& aProblems, const char* aWhat )
{
    for( const std::string& problem : aProblems )
        BOOST_TEST_MESSAGE( problem );

    BOOST_CHECK_MESSAGE( aProblems.empty(), aProblems.size() << " problems: " << aWhat );
}


inline std::vector<std::string> ToStrings( const std::vector<wxString>& aMessages )
{
    std::vector<std::string> strings;

    for( const wxString& message : aMessages )
        strings.push_back( message.ToStdString() );

    return strings;
}


/// Every action in the tree is a registered one, and there are enough of them to make the check mean something.
inline std::vector<std::string> ActionProblems( const MENU_DEF& aBar, size_t aMinimumActions )
{
    std::vector<std::string> problems = ToStrings( aBar.UnresolvedActions( ACTION_MANAGER::GetActionList() ) );

    if( aBar.Actions().size() < aMinimumActions )
        problems.push_back( "the tree has " + std::to_string( aBar.Actions().size() ) + " actions, expected at least "
                            + std::to_string( aMinimumActions ) );

    return problems;
}


/**
 * No two entries of one menu, at any level, share a key; every menu and submenu of the bar has one; and every label
 * marks its entry's key, so the menus show the labels as written (MENU_DEF::LabelsMarkTheirKeys()).
 */
inline std::vector<std::string> KeyProblems( const MENU_DEF& aBar, size_t aMinimumMenus )
{
    std::vector<std::string> problems = ToStrings( aBar.DuplicateKeys() );
    std::vector<std::string> labels = ToStrings( aBar.LabelsMarkTheirKeys() );

    problems.insert( problems.end(), labels.begin(), labels.end() );

    if( aBar.m_children.size() < aMinimumMenus )
        problems.push_back( "the bar has " + std::to_string( aBar.m_children.size() ) + " menus, expected at least "
                            + std::to_string( aMinimumMenus ) );

    for( const MENU_DEF& menu : aBar.m_children )
    {
        if( !menu.Key() )
            problems.push_back( "menu \"" + menu.m_label.ToStdString() + "\" has no key" );

        for( const MENU_DEF& entry : menu.m_children )
        {
            if( entry.IsSubmenu() && !entry.Key() )
                problems.push_back( "submenu \"" + entry.m_label.ToStdString() + "\" of \"" + menu.m_label.ToStdString()
                                    + "\" has no key" );
        }
    }

    return problems;
}


/**
 * Every row of the note's table marked "=" has its action in the tree, or is on the list of deliberate omissions, so
 * nothing disappears without a decision. Rows that name a path of keys also resolve to their action.
 */
inline std::vector<std::string> DisappearanceProblems( const MENU_DEF&                   aBar,
                                                       const std::vector<MENU_OMISSION>& aOmissions,
                                                       const std::vector<MENU_TREE_ROW>& aRows )
{
    std::vector<std::string> problems;

    if( aRows.size() < 20 )
        problems.push_back( "the table has " + std::to_string( aRows.size() ) + " rows" );

    if( aOmissions.empty() )
        problems.push_back( "the list of omissions is empty" );

    for( const MENU_TREE_ROW& row : aRows )
    {
        const TOOL_ACTION* action = FindRegistered( row.m_actionName );

        if( !action )
        {
            problems.push_back( std::string( "row " ) + row.m_sequence + " names " + row.m_actionName
                                + ", which no program registers" );
            continue;
        }

        bool isOmitted = std::any_of( aOmissions.begin(), aOmissions.end(),
                                      [&]( const MENU_OMISSION& aOmission )
                                      {
                                          return aOmission.m_actionName
                                                 && std::string( aOmission.m_actionName ) == row.m_actionName;
                                      } );

        if( aBar.Contains( *action ) && isOmitted )
            problems.push_back( std::string( row.m_actionName ) + " is in the tree and on the list of omissions" );
        else if( !aBar.Contains( *action ) && !isOmitted )
            problems.push_back( std::string( "row " ) + row.m_sequence + " (" + row.m_actionName
                                + ") is neither in the menu tree nor on the list of omissions" );

        if( row.m_isMenuPath )
        {
            const MENU_DEF* node = ResolveSequence( aBar, row.m_sequence );

            if( !node || node->KeyAction() != action )
                problems.push_back( std::string( "the keys " ) + row.m_sequence + " do not select " + row.m_actionName
                                    + " in the tree, they select "
                                    + ( node ? "\"" + node->m_label.ToStdString() + "\"" : std::string( "nothing" ) ) );
        }
    }

    for( const MENU_OMISSION& omission : aOmissions )
    {
        if( !omission.m_reason || !*omission.m_reason )
            problems.push_back( std::string( "the omission " ) + omission.m_sequence + " has no reason" );

        // An omission that names an action must name one that exists, or the list has gone stale
        if( omission.m_actionName && !FindRegistered( omission.m_actionName ) )
            problems.push_back( std::string( "the omission " ) + omission.m_sequence + " names " + omission.m_actionName
                                + ", which no program registers" );
    }

    return problems;
}


using SEQUENCE_ROOTS = std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>;


/// Whether any entry of \a aTree gives its own key (MENU_DEF::m_key) rather than taking its label's marker.
inline bool HasGivenKeys( const MENU_DEF& aTree )
{
    bool hasGivenKey = false;

    aTree.Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& )
            {
                hasGivenKey = hasGivenKey || aNode.m_key != 0;
            } );

    return hasGivenKey;
}


/// A copy of \a aTree in which every entry that gives its own key is labeled "x", as a translation that shares no
/// letter with the source would be: the keys of such a tree come from the entries, never from their labels (#937).
inline MENU_DEF WithGivenKeyLabelsReplaced( const MENU_DEF& aTree )
{
    MENU_DEF copy = aTree;

    for( MENU_DEF& child : copy.m_children )
    {
        child = WithGivenKeyLabelsReplaced( child );

        if( child.m_key )
            child.m_label = wxS( "x" );
    }

    return copy;
}


/// SequenceProblems() for the tree as it is, typed once.
inline std::vector<std::string> SequenceProblemsOf( const MENU_DEF& aBar, const SEQUENCE_ROOTS& aRoots,
                                                    const std::vector<MENU_TREE_ROW>& aRows )
{
    std::vector<std::string> problems;

    if( aRows.size() < 20 )
        problems.push_back( "the table has " + std::to_string( aRows.size() ) + " rows" );

    for( const MENU_TREE_ROW& row : aRows )
    {
        std::vector<wxUniChar> keys = SequenceKeys( row.m_sequence );
        const TOOL_ACTION*     expected = FindRegistered( row.m_actionName );
        std::string            where = std::string( "the keys " ) + row.m_sequence + ": ";

        if( keys.empty() || !expected )
        {
            problems.push_back( where + "the row has no keys or names an action nothing registers" );
            continue;
        }

        const TOOL_ACTION* root = nullptr;

        for( const auto& [action, letter] : aRoots )
        {
            if( letter == keys[0] )
                root = action;
        }

        if( !root )
        {
            problems.push_back( where + "no root action opens the first key's menu" );
            continue;
        }

        KEY_SEQUENCE engine;

        engine.SetTree( std::make_shared<const MENU_DEF>( aBar ) );

        KEY_SEQUENCE_RESULT entered = engine.Enter( keys[0] );
        const TOOL_ACTION*  ran = nullptr;

        // A root that is an entry of its own (#952) runs at once, and is a row of one key
        if( entered.m_outcome == KEY_SEQUENCE_RESULT::OUTCOME::RUN_ACTION )
        {
            ran = entered.m_action;

            if( keys.size() > 1 )
                problems.push_back( where + "an action ran before the last key" );
        }
        else if( entered.m_outcome != KEY_SEQUENCE_RESULT::OUTCOME::CONSUMED )
        {
            problems.push_back( where + "the root does not open a menu of the tree or run an entry of it" );
            continue;
        }
        else if( keys.size() < 2 )
        {
            problems.push_back( where + "the root opens a menu, and the row has no second key" );
            continue;
        }

        for( size_t i = 1; !ran && i < keys.size(); ++i )
        {
            using OUTCOME = KEY_SEQUENCE_RESULT::OUTCOME;

            bool                isLast = i + 1 == keys.size();
            KEY_SEQUENCE_RESULT result = engine.HandleKey( static_cast<int>( keys[i].GetValue() ), false );

            if( result.m_outcome == OUTCOME::RUN_ACTION )
            {
                ran = result.m_action;

                if( !isLast )
                    problems.push_back( where + "an action ran before the last key" );

                break;
            }

            if( result.m_outcome != OUTCOME::CONSUMED )
            {
                problems.push_back( where + "the engine let a key through that the sequence needs" );
                break;
            }
        }

        if( ran != expected )
            problems.push_back( where + "ran " + ( ran ? ran->GetName() : std::string( "nothing" ) )
                                + ", the note says " + row.m_actionName );

        if( engine.IsPending() )
            problems.push_back( where + "the engine is still waiting for a key" );
    }

    return problems;
}


/**
 * Type each row's sequence into the engine as the program does (the root action first, then one key at a time) and
 * check that the action the note names is the one that runs, and that nothing else does on the way. A row that is not
 * a path of keys is typed too: the engine is the only way to a sequence. A tree whose entries give their keys is typed
 * again with those labels replaced (WithGivenKeyLabelsReplaced()), so a key that still comes from a label fails.
 */
inline std::vector<std::string> SequenceProblems( const MENU_DEF& aBar, const SEQUENCE_ROOTS& aRoots,
                                                  const std::vector<MENU_TREE_ROW>& aRows )
{
    std::vector<std::string> problems = SequenceProblemsOf( aBar, aRoots, aRows );

    if( HasGivenKeys( aBar ) )
    {
        for( const std::string& problem : SequenceProblemsOf( WithGivenKeyLabelsReplaced( aBar ), aRoots, aRows ) )
            problems.push_back( "with the labels replaced, " + problem );
    }

    return problems;
}


/**
 * The roots: every root action is registered, its menu (or the one entry its frame lends the letter to, #952) is in
 * the tree, and the profile's table binds it to the letter it opens (so the key the user types is the one the tree
 * reads). Every letter that starts a row has a root.
 */
inline std::vector<std::string> RootProblems( const MENU_DEF& aBar, const SEQUENCE_ROOTS& aRoots,
                                              const DEFAULT_HOTKEY_LAYER&       aTable,
                                              const std::vector<MENU_TREE_ROW>& aRows )
{
    std::vector<std::string> problems;

    if( aRoots.size() < 10 )
        problems.push_back( "the editor has " + std::to_string( aRoots.size() ) + " roots" );

    for( const auto& [action, letter] : aRoots )
    {
        std::string name = action ? action->GetName() : std::string( "(null)" );

        if( !action || !FindRegistered( name ) )
        {
            problems.push_back( "root " + name + " is not registered" );
            continue;
        }

        // A root opens a menu of the tree, or runs the one entry its frame lends the letter to (#952)
        const MENU_DEF* menu = KEY_SEQUENCE::FindRoot( aBar, letter );

        if( !menu || ( !menu->IsSubmenu() && !menu->KeyAction() ) )
            problems.push_back( "root " + name + " opens no menu of the tree and runs no entry of it" );

        auto binding = aTable.m_bindings.find( name );

        if( binding == aTable.m_bindings.end() )
            problems.push_back( "root " + name + " has no key in the profile's table" );
        else if( binding->second.first != static_cast<int>( letter.GetValue() ) )
            problems.push_back( "root " + name + " is bound to a key other than "
                                + std::string( 1, (char) letter.GetValue() ) );
    }

    for( const MENU_TREE_ROW& row : aRows )
    {
        wxUniChar first = SequenceKeys( row.m_sequence ).at( 0 );
        bool      hasRoot = std::any_of( aRoots.begin(), aRoots.end(),
                                         [&]( const auto& aRoot )
                                         {
                                        return aRoot.second == first;
                                         } );

        if( !hasRoot )
            problems.push_back( std::string( "the row " ) + row.m_sequence + " starts with a letter no root has" );
    }

    return problems;
}


/**
 * Every slot of the bar is reached by its keys: typed from the root that opens its top-level menu, they answer the slot
 * and nothing before it (#975). A generated slot has no key. A slot in a menu no root opens is typed only once that
 * menu is open; \a aUnrooted is how many of those there are.
 */
inline std::vector<std::string> SlotProblems( const MENU_DEF& aBar, const SEQUENCE_ROOTS& aRoots, size_t aSlotCount,
                                              size_t aUnrooted = 0 )
{
    using OUTCOME = KEY_SEQUENCE_RESULT::OUTCOME;

    std::vector<std::string> problems;
    size_t                   typed = 0;
    size_t                   unrooted = 0;
    auto                     tree = std::make_shared<const MENU_DEF>( aBar );

    std::function<void( const MENU_DEF&, const std::vector<wxUniChar>& )> visit =
            [&]( const MENU_DEF& aMenu, const std::vector<wxUniChar>& aKeys )
    {
        for( const MENU_DEF& entry : aMenu.m_children )
        {
            if( entry.IsSeparator() || entry.m_isGenerated )
                continue;

            std::vector<wxUniChar> keys = aKeys;
            keys.push_back( entry.Key() );

            if( !entry.IsSlot() )
            {
                visit( entry, keys );
                continue;
            }

            const bool hasRoot = std::any_of( aRoots.begin(), aRoots.end(),
                                              [&]( const auto& aRoot )
                                              {
                                                  return aRoot.second == keys[0];
                                              } );

            if( !hasRoot )
            {
                unrooted++;
                continue;
            }

            KEY_SEQUENCE        engine;
            KEY_SEQUENCE_RESULT result;

            engine.SetTree( tree );
            result = engine.Enter( keys[0] );

            for( size_t i = 1; i < keys.size() && result.m_outcome == OUTCOME::CONSUMED; ++i )
                result = engine.HandleKey( static_cast<int>( keys[i].GetValue() ), false );

            if( result.m_outcome != OUTCOME::RUN_SLOT || !result.m_node || result.m_node->m_slot != entry.m_slot )
                problems.push_back( "the keys of the slot " + entry.m_slot + " do not reach it" );

            typed++;
        }
    };

    visit( aBar, {} );

    if( typed != aSlotCount || unrooted != aUnrooted )
        problems.push_back( std::to_string( typed ) + " slots were typed and " + std::to_string( unrooted )
                            + " have no root, expected " + std::to_string( aSlotCount ) + " and "
                            + std::to_string( aUnrooted ) );

    return problems;
}

} // namespace MENU_TREE_CHECKS

#endif // MENU_TREE_CHECKS_H
