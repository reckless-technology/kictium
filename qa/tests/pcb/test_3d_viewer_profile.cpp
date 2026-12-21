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

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <3d_enums.h>
#include <3d_rendering/track_ball.h>
#include <3d_viewer/tools/eda_3d_actions.h>
#include <hotkey_defaults.h>
#include <pcbnew_settings.h>
#include <settings/json_settings_internals.h>
#include <tool/action_manager.h>
#include <tools/pcb_actions.h>
#include <tool/actions.h>
#include <tool/tool_action.h>

// The 3D viewer's part of the Altium-style profile (docs/reckless/altium-style.md#three-d-viewer; step 10 in
// altium-style-history.md#three-d-viewer-history): its actions, their keys under each profile, the camera's two new
// presets, and the live refresh setting.

namespace
{
const TOOL_ACTION* findRegistered( const std::string& aName )
{
    const auto& actions = ACTION_MANAGER::GetActionList();
    auto        found = std::find_if( actions.begin(), actions.end(),
                                      [&]( const TOOL_ACTION* aAction )
                                      {
                                   return aAction->GetName() == aName;
                                      } );

    return found == actions.end() ? nullptr : *found;
}


void expectNear( const glm::mat4& aActual, const glm::mat4& aExpected, float aTolerance )
{
    for( int column = 0; column < 4; ++column )
    {
        for( int row = 0; row < 4; ++row )
            BOOST_CHECK_SMALL( aActual[column][row] - aExpected[column][row], aTolerance );
    }
}


/// A camera that has been turned about, so that a preset is not tested from the pose it starts at.
TRACK_BALL makeTurnedCamera()
{
    TRACK_BALL camera( 2.0f );

    camera.RotateX( 0.4f );
    camera.RotateY( -0.3f );
    camera.RotateZ( 1.1f );

    return camera;
}


/// The rotation the camera ends with when a view command runs to its end.
glm::mat4 rotationAfter( TRACK_BALL& aCamera, VIEW3D_TYPE aView )
{
    aCamera.SetT0_and_T1_current_T();
    BOOST_REQUIRE( aCamera.ViewCommand_T1( aView ) );
    aCamera.Interpolate( 1.0f );

    return aCamera.GetRotationMatrix();
}
} // namespace


BOOST_AUTO_TEST_SUITE( Viewer3DProfile )


BOOST_AUTO_TEST_CASE( TheNewActionsAreRegisteredAndUnboundInStock )
{
    for( const TOOL_ACTION* action :
         { &EDA_3D_ACTIONS::showPcbEditor, &EDA_3D_ACTIONS::rotateZ90, &EDA_3D_ACTIONS::viewIsometric } )
    {
        BOOST_CHECK_MESSAGE( findRegistered( action->GetName() ) == action, action->GetName() << " is not registered" );

        // Stock KiCad gives them no key: they are reached from the menus, or by a key the user binds
        BOOST_CHECK_EQUAL( action->GetDefaultHotKey(), 0 );
        BOOST_CHECK_EQUAL( action->GetDefaultHotKeyAlt(), 0 );
    }

    // The keys that the profile binds belong to existing actions, which keep the stock keys they had
    BOOST_CHECK_EQUAL( ACTIONS::show3DViewer.GetDefaultHotKey(), MD_ALT + '3' );
    BOOST_CHECK_EQUAL( EDA_3D_ACTIONS::viewTop.GetDefaultHotKey(), 'Z' );
    BOOST_CHECK_EQUAL( EDA_3D_ACTIONS::flipView.GetDefaultHotKey(), 'F' );
}


BOOST_AUTO_TEST_CASE( TheKeyTableBindsThem )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();

    struct EXPECTATION
    {
        const TOOL_ACTION* action;
        int                key;
    };

    const EXPECTATION expectations[] = {
        { &ACTIONS::show3DViewer, '3' },         { &EDA_3D_ACTIONS::showPcbEditor, '2' },
        { &EDA_3D_ACTIONS::viewTop, '0' },       { &EDA_3D_ACTIONS::rotateZ90, '9' },
        { &EDA_3D_ACTIONS::viewIsometric, '8' }, { &EDA_3D_ACTIONS::flipView, MD_CTRL + 'F' }
    };

    for( const EXPECTATION& expectation : expectations )
    {
        const std::string name = expectation.action->GetName();

        auto binding = altium.m_bindings.find( name );

        BOOST_REQUIRE_MESSAGE( binding != altium.m_bindings.end(), name );
        BOOST_CHECK_EQUAL( binding->second.first, expectation.key );

        // Resolved the way the action manager does, in the viewer (no editor scope) under the profile
        std::pair<int, int> resolved =
                ApplyHotKeyLayer( altium, name, { expectation.action->GetDefaultHotKey(), 0 }, std::string(), false );

        BOOST_CHECK_EQUAL( resolved.first, expectation.key );
    }
}


BOOST_AUTO_TEST_CASE( PageUpAndPageDownZoomTheViewerUnderTheProfile )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();

    // The viewer runs the common zoom actions, which the table gives PgUp and PgDn in every editor
    BOOST_CHECK_EQUAL( ApplyHotKeyLayer( altium, ACTIONS::zoomIn.GetName(), { ACTIONS::zoomIn.GetDefaultHotKey(), 0 },
                                         std::string(), false )
                               .first,
                       static_cast<int>( WXK_PAGEUP ) );
    BOOST_CHECK_EQUAL( ApplyHotKeyLayer( altium, ACTIONS::zoomOut.GetName(), { ACTIONS::zoomOut.GetDefaultHotKey(), 0 },
                                         std::string(), false )
                               .first,
                       static_cast<int>( WXK_PAGEDOWN ) );
}


BOOST_AUTO_TEST_CASE( TheTunerHasItsOwnKeysAndIdleThreeIsTheViewer )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();

    // Idle, 3 is the show-3D-viewer action, a global one
    BOOST_CHECK_EQUAL( altium.m_bindings.at( ACTIONS::show3DViewer.GetName() ).first, '3' );
    BOOST_CHECK( ACTIONS::show3DViewer.GetScope() == AS_GLOBAL );

    // While tuning, the tuner's keys are context aliases of the drawing tool that runs the tuner, forwarding to the
    // stock actions (Kictium moved them to the comma and period for the amplitude, and 3 and 4 for the spacing);
    // RunHotKey prefers a context action of a tool on the stack to a global one
    struct ALIAS
    {
        const TOOL_ACTION& alias;
        const TOOL_ACTION& target;
        int                key;
    };

    for( const ALIAS& entry : { ALIAS{ PCB_ACTIONS::amplDecreaseWhileTuning, PCB_ACTIONS::amplDecrease, ',' },
                                ALIAS{ PCB_ACTIONS::amplIncreaseWhileTuning, PCB_ACTIONS::amplIncrease, '.' },
                                ALIAS{ PCB_ACTIONS::spacingDecreaseWhileTuning, PCB_ACTIONS::spacingDecrease, '3' },
                                ALIAS{ PCB_ACTIONS::spacingIncreaseWhileTuning, PCB_ACTIONS::spacingIncrease, '4' },
                                ALIAS{ PCB_ACTIONS::miterDecreaseWhileTuning, PCB_ACTIONS::miterDecrease, '1' },
                                ALIAS{ PCB_ACTIONS::miterIncreaseWhileTuning, PCB_ACTIONS::miterIncrease, '2' } } )
    {
        BOOST_TEST_CONTEXT( entry.alias.GetName() )
        {
            BOOST_CHECK( entry.alias.GetScope() == AS_CONTEXT );
            BOOST_CHECK( entry.alias.GetForwardTarget() == &entry.target );
            BOOST_CHECK_EQUAL( entry.alias.GetToolName(), "pcb.InteractiveDrawing" );
            BOOST_CHECK_EQUAL( altium.m_bindings.at( entry.alias.GetName() ).first, entry.key );

            // A context alias is never stripped of its key
            BOOST_CHECK_EQUAL( ApplyHotKeyLayer( altium, entry.alias.GetName(), { 0, 0 }, "pcb.", true ).first,
                               entry.key );
        }
    }

    // The tuner's own tool is the one that handles the forwarded action
    BOOST_CHECK_EQUAL( PCB_ACTIONS::amplIncrease.GetName(), "pcb.lengthTuner.AmplIncrease" );

    // The stock tuner actions keep no key of their own under the profile: 3 is the viewer's, and the others are the
    // router's, the comma's and the period's
    for( const TOOL_ACTION* stockAction : { &PCB_ACTIONS::spacingIncrease, &PCB_ACTIONS::spacingDecrease,
                                            &PCB_ACTIONS::amplIncrease, &PCB_ACTIONS::amplDecrease } )
    {
        BOOST_CHECK_EQUAL( ApplyHotKeyLayer( altium, stockAction->GetName(), { stockAction->GetDefaultHotKey(), 0 },
                                             "pcb.", false )
                                   .first,
                           0 );
    }
}


BOOST_AUTO_TEST_CASE( AQuarterTurnIsExactlyNinetyDegreesAboutZ )
{
    TRACK_BALL camera = makeTurnedCamera();

    const glm::mat4 before = camera.GetRotationMatrix();
    const glm::mat4 after = rotationAfter( camera, VIEW3D_TYPE::VIEW3D_ROTATE_Z_90 );

    // The board is turned about its own Z, not by the configured rotation increment
    expectNear( after, before * glm::rotate( glm::mat4( 1.0f ), -glm::half_pi<float>(), glm::vec3( 0, 0, 1 ) ), 1e-5f );
    BOOST_CHECK_CLOSE( CAMERA::QuarterTurnAboutZ(), -glm::half_pi<float>(), 1e-4 );

    // Four of them are a whole turn
    for( int i = 0; i < 3; ++i )
        rotationAfter( camera, VIEW3D_TYPE::VIEW3D_ROTATE_Z_90 );

    expectNear( camera.GetRotationMatrix(), before, 1e-4f );
}


BOOST_AUTO_TEST_CASE( TheIsometricViewForeshortensAllThreeAxesEqually )
{
    TRACK_BALL fresh( 2.0f );
    TRACK_BALL turned = makeTurnedCamera();

    const glm::mat4 fromFresh = rotationAfter( fresh, VIEW3D_TYPE::VIEW3D_ISOMETRIC );
    const glm::mat4 fromTurned = rotationAfter( turned, VIEW3D_TYPE::VIEW3D_ISOMETRIC );

    // The preset is a place to be, not a turn from where the camera was
    expectNear( fromTurned, fromFresh, 1e-4f );

    // Every board axis makes the same angle with the line of sight: a z of 1 over the root of three
    const float expectedDepth = 1.0f / std::sqrt( 3.0f );

    for( const glm::vec3& axis : { glm::vec3( 1, 0, 0 ), glm::vec3( 0, 1, 0 ), glm::vec3( 0, 0, 1 ) } )
    {
        const glm::vec4 viewed = fromFresh * glm::vec4( axis, 0.0f );

        BOOST_CHECK_SMALL( std::abs( viewed.z ) - expectedDepth, 1e-4f );
    }

    // Seen from above: the board's top faces the viewer
    BOOST_CHECK_GT( ( fromFresh * glm::vec4( 0, 0, 1, 0 ) ).z, 0.0f );

    // And the preset sits between the front view and the right view, 45 degrees from each about Z
    const SFVEC3F isometric = CAMERA::IsometricRotation();

    BOOST_CHECK_CLOSE( isometric.z, -glm::quarter_pi<float>(), 1e-4 );
    BOOST_CHECK_SMALL( isometric.y, 1e-6f );
    BOOST_CHECK_CLOSE( isometric.x, -( glm::half_pi<float>() - std::atan( 1.0f / std::sqrt( 2.0f ) ) ), 1e-4 );
}


BOOST_AUTO_TEST_CASE( TheLiveRefreshSettingStartsOn )
{
    PCBNEW_SETTINGS settings;

    // On by default, whatever the older switch says
    BOOST_CHECK_EQUAL( settings.m_Display.m_Live3DRefreshMode, 1 );
    BOOST_CHECK( settings.IsLive3DRefreshOn() );

    // It is stored under its own key, beside the older switch
    settings.Store();

    BOOST_CHECK_EQUAL( settings.Internals()->Get<int>( "pcb_display.live_3d_refresh_mode" ), 1 );
    BOOST_CHECK_EQUAL( settings.Internals()->Get<bool>( "pcb_display.live_3d_refresh" ), false );

    settings.m_Display.m_Live3DRefreshMode = 0;
    settings.Store();

    BOOST_CHECK_EQUAL( settings.Internals()->Get<int>( "pcb_display.live_3d_refresh_mode" ), 0 );
}


BOOST_AUTO_TEST_SUITE_END()
