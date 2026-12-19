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

#include <tool/actions.h>
#include <tool/tool_event.h>
#include <tools/pcb_actions.h>
#include <tools/pointer_snap_event.h>

BOOST_AUTO_TEST_SUITE( PointerSnapEvent )


BOOST_AUTO_TEST_CASE( PointerEventsSnap )
{
    BOOST_CHECK( IsPointerSnapEvent( TOOL_EVENT( TC_MOUSE, TA_MOUSE_MOTION, 0 ) ) );
    BOOST_CHECK( IsPointerSnapEvent( TOOL_EVENT( TC_MOUSE, TA_MOUSE_CLICK, BUT_LEFT ) ) );
    BOOST_CHECK( IsPointerSnapEvent( TOOL_EVENT( TC_MOUSE, TA_MOUSE_DBLCLICK, BUT_LEFT ) ) );
    BOOST_CHECK( IsPointerSnapEvent( TOOL_EVENT( TC_MOUSE, TA_MOUSE_DRAG, BUT_LEFT ) ) );
}


BOOST_AUTO_TEST_CASE( ActionsThatStandForTheCursorSnap )
{
    BOOST_CHECK( IsPointerSnapEvent( ACTIONS::cursorClick.MakeEvent() ) );
    BOOST_CHECK( IsPointerSnapEvent( ACTIONS::cursorDblClick.MakeEvent() ) );
    BOOST_CHECK( IsPointerSnapEvent( ACTIONS::refreshPreview.MakeEvent() ) );
    BOOST_CHECK( IsPointerSnapEvent( PCB_ACTIONS::closeOutline.MakeEvent() ) );
}


/// What a tool is sent after Esc closes a pour: none of it may put the snap guides back (#788)
BOOST_AUTO_TEST_CASE( HousekeepingEventsDoNotSnap )
{
    BOOST_CHECK( !IsPointerSnapEvent( TOOL_EVENT( TC_COMMAND, TA_CANCEL_TOOL ) ) );
    BOOST_CHECK( !IsPointerSnapEvent( TOOL_EVENT( TC_MESSAGE, TA_ACTION, "common.Interactive.cleared" ) ) );
    BOOST_CHECK( !IsPointerSnapEvent( PCB_ACTIONS::hideLocalRatsnest.MakeEvent() ) );
    BOOST_CHECK( !IsPointerSnapEvent( PCB_ACTIONS::properties.MakeEvent() ) );
    BOOST_CHECK( !IsPointerSnapEvent( ACTIONS::undo.MakeEvent() ) );
}


/// A tool that is started again for each item must not snap for the refresh it posts as it finishes one (#792)
BOOST_AUTO_TEST_CASE( PreviewRefreshSnapsOnlyWhereAsked )
{
    const POINTER_SNAP snapsForRefresh;
    const POINTER_SNAP doesNotSnapForRefresh( false );

    BOOST_CHECK( snapsForRefresh.DoesSnap( ACTIONS::refreshPreview.MakeEvent() ) );
    BOOST_CHECK( !doesNotSnapForRefresh.DoesSnap( ACTIONS::refreshPreview.MakeEvent() ) );

    for( const POINTER_SNAP* snap : { &snapsForRefresh, &doesNotSnapForRefresh } )
    {
        BOOST_CHECK( snap->DoesSnap( TOOL_EVENT( TC_MOUSE, TA_MOUSE_MOTION, 0 ) ) );
        BOOST_CHECK( snap->DoesSnap( TOOL_EVENT( TC_MOUSE, TA_PRIME, BUT_LEFT ) ) );
        BOOST_CHECK( snap->DoesSnap( ACTIONS::cursorClick.MakeEvent() ) );
        BOOST_CHECK( !snap->DoesSnap( TOOL_EVENT( TC_MESSAGE, TA_ACTION, "common.Interactive.cleared" ) ) );
        BOOST_CHECK( !snap->DoesSnap( PCB_ACTIONS::hideLocalRatsnest.MakeEvent() ) );
    }
}


BOOST_AUTO_TEST_SUITE_END()
