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

#include <map>

#include <wx/defs.h>

#include <camera_drag_mode.h>
#include <hotkey_defaults.h>
#include <tool/tool_event.h>

// The 3D viewer's mouse (docs/reckless/altium-style.md#three-d-viewer; step 10 in
// altium-style-history.md#three-d-viewer-history) as a function of the buttons held, and the keys of the default table
// that belong to it.

BOOST_AUTO_TEST_SUITE( Viewer3DBehavior )

BOOST_AUTO_TEST_CASE( TheMouseButtonsChooseTheCameraMode )
{
    using MODE = CAMERA_DRAG_MODE;

    //                          left, middle, right, shift, middle pans, right pans
    // Left-drag orbits, with or without Shift
    for( bool shift : { false, true } )
        BOOST_CHECK( Camera3DDragMode( true, false, false, shift, false, true ) == MODE::ORBIT );

    // Right-drag pans where the setting says so, and Shift+right-drag orbits
    BOOST_CHECK( Camera3DDragMode( false, false, true, false, false, true ) == MODE::PAN );
    BOOST_CHECK( Camera3DDragMode( false, false, true, true, false, true ) == MODE::ORBIT );

    // A right button that is set to do nothing does nothing without Shift
    BOOST_CHECK( Camera3DDragMode( false, false, true, false, false, false ) == MODE::NONE );

    // The middle button follows its own setting; Shift changes nothing for it
    BOOST_CHECK( Camera3DDragMode( false, true, false, false, true, false ) == MODE::PAN );
    BOOST_CHECK( Camera3DDragMode( false, true, false, true, true, false ) == MODE::PAN );
    BOOST_CHECK( Camera3DDragMode( false, true, false, false, false, false ) == MODE::NONE );

    // No button, no drag
    BOOST_CHECK( Camera3DDragMode( false, false, false, true, true, true ) == MODE::NONE );
}


BOOST_AUTO_TEST_CASE( TheAltiumTableBindsTheThreeDKeys )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();

    const std::map<std::string, int> expected = {
        { "common.Control.show3DViewer", '3' },    { "3DViewer.Control.showPcbEditor", '2' },
        { "3DViewer.Control.viewTop", '0' },       { "3DViewer.Control.rotateZ90", '9' },
        { "3DViewer.Control.viewIsometric", '8' }, { "3DViewer.Control.flipView", MD_CTRL + 'F' },
    };

    for( const auto& [name, key] : expected )
    {
        auto binding = altium.m_bindings.find( name );

        BOOST_REQUIRE_MESSAGE( binding != altium.m_bindings.end(), name << " is not in the Altium-style table" );
        BOOST_CHECK_EQUAL( binding->second.first, key );
    }

    // PgUp and PgDn zoom the viewer through the common zoom actions the table already binds
    BOOST_CHECK_EQUAL( altium.m_bindings.at( "common.Control.zoomIn" ).first, static_cast<int>( WXK_PAGEUP ) );
    BOOST_CHECK_EQUAL( altium.m_bindings.at( "common.Control.zoomOut" ).first, static_cast<int>( WXK_PAGEDOWN ) );

    // The viewer's keys are taken in the viewer's scope only, so no editor loses a key to them. 9 and 8 are not checked
    // for the PCB editor: the router takes 9 for Continue From Other End (5.8) and 8 for the via type menu (#528), and
    // the skew tuner and the pair tuner have them bound again. 0, the viewer's top view, the PCB editor does not take.
    BOOST_CHECK( altium.m_takenKeysByScope.at( "3DViewer." ).count( '9' ) );
    BOOST_CHECK( altium.m_takenKeysByScope.at( "3DViewer." ).count( '0' ) );
    BOOST_CHECK( !altium.m_takenKeysByScope.count( "pcb." ) || !altium.m_takenKeysByScope.at( "pcb." ).count( '0' ) );
}

BOOST_AUTO_TEST_SUITE_END()
