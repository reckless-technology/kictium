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
 * @file
 * The keys the Hierarchy panel claims (#917, route E9): Expand All and Collapse All, which have no default hotkey.
 */

#include <boost/test/unit_test.hpp>

#include <hotkeys_basic.h>
#include <key_router.h>
#include <sch_sheet_path.h>
#include <tool/actions.h>
#include <tool/tool_action.h>
#include <widgets/hierarchy_pane.h>


namespace
{
using TREE_KEY = HIERARCHY_PANE::TREE_KEY;


/// Gives an action hotkeys for one test, and its own back after it
class SCOPED_HOTKEYS
{
public:
    SCOPED_HOTKEYS( TOOL_ACTION& aAction, int aHotKey, int aHotKeyAlt = 0 ) :
            m_action( aAction ),
            m_hotKey( aAction.GetHotKey() ),
            m_hotKeyAlt( aAction.GetHotKeyAlt() )
    {
        m_action.SetHotKey( aHotKey, aHotKeyAlt );
    }

    ~SCOPED_HOTKEYS() { m_action.SetHotKey( m_hotKey, m_hotKeyAlt ); }

private:
    TOOL_ACTION& m_action;
    int          m_hotKey;
    int          m_hotKeyAlt;
};


TREE_KEY treeKeyOf( const KEY_PRESS& aKey, CONTROL_KEEPS aControlKeeps = CONTROL_KEEPS::NAVIGATION )
{
    FOCUS_FACTS focus;
    focus.controlKeeps = aControlKeeps;
    return HIERARCHY_PANE::TreeKeyOf( aKey, focus );
}


const KEY_PRESS LETTER_E = { .keyCode = 'E' };
const KEY_PRESS CTRL_E = { .keyCode = 'E', .isCtrlDown = true };
const KEY_PRESS META_E = { .keyCode = 'E', .isMetaDown = true };
const KEY_PRESS ALT_SHIFT_C = { .keyCode = 'C', .isShiftDown = true, .isAltDown = true };
} // namespace


BOOST_AUTO_TEST_SUITE( HierarchyKeyClaim )


BOOST_AUTO_TEST_CASE( BothHotkeysOfEachAction )
{
    SCOPED_HOTKEYS expand( ACTIONS::expandAll, static_cast<int>( MD_CTRL ) + 'E', static_cast<int>( MD_META ) + 'E' );
    SCOPED_HOTKEYS collapse( ACTIONS::collapseAll, static_cast<int>( MD_ALT ) + static_cast<int>( MD_SHIFT ) + 'C' );

    BOOST_CHECK( treeKeyOf( CTRL_E ) == TREE_KEY::EXPAND_ALL );
    BOOST_CHECK( treeKeyOf( META_E ) == TREE_KEY::EXPAND_ALL );
    BOOST_CHECK( treeKeyOf( ALT_SHIFT_C ) == TREE_KEY::COLLAPSE_ALL );
    BOOST_CHECK( treeKeyOf( LETTER_E ) == TREE_KEY::NONE );
}


/**
 * A character with no key code is 0, as an action with no hotkey is.
 */
BOOST_AUTO_TEST_CASE( UnboundActionsTakeNoKey )
{
    SCOPED_HOTKEYS expand( ACTIONS::expandAll, 0 );
    SCOPED_HOTKEYS collapse( ACTIONS::collapseAll, 0 );

    for( const KEY_PRESS& key : { LETTER_E, CTRL_E, KEY_PRESS() } )
        BOOST_CHECK( treeKeyOf( key ) == TREE_KEY::NONE );
}


/**
 * A sheet is renamed in the tree, in a text box.
 */
BOOST_AUTO_TEST_CASE( ASheetsNameKeepsWhatIsTyped )
{
    SCOPED_HOTKEYS expand( ACTIONS::expandAll, 'E' );

    BOOST_CHECK( treeKeyOf( LETTER_E ) == TREE_KEY::EXPAND_ALL );
    BOOST_CHECK( treeKeyOf( LETTER_E, CONTROL_KEEPS::TYPED_TEXT ) == TREE_KEY::NONE );
}


BOOST_AUTO_TEST_SUITE_END()
