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
 * The roots of the key sequences are taken by COMMON_CONTROL, which every frame with tools has, canvas or none (#901),
 * and only in a frame that has key sequences: there a root's key starts one, and elsewhere no tool takes the root, so
 * its key goes on as if it were not bound. The frames are built and never shown, under the window test's application;
 * the suite skips under GTK, which the test program starts without a display, so it runs on macOS and Windows only.
 */

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <base_units.h>
#include <eda_base_frame.h>
#include <frame_type.h>
#include <key_sequence.h>
#include <menu_def.h>
#include <tool/actions.h>
#include <tool/common_control.h>
#include <tool/key_sequence_controller.h>
#include <tool/tool_manager.h>

#include <memory>


namespace
{
/// A window can be made: not under GTK, which the test program starts wx without (it skips there)
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}


/// A frame with no canvas, with or without key sequences: one menu, File, whose one entry is on Z
class KEY_SEQUENCE_TEST_FRAME : public EDA_BASE_FRAME
{
public:
    explicit KEY_SEQUENCE_TEST_FRAME( bool aHasKeySequences ) :
            EDA_BASE_FRAME( nullptr, FRAME_SIMULATOR, wxT( "Key sequence test" ), wxDefaultPosition, wxSize( 400, 300 ),
                            wxDEFAULT_FRAME_STYLE, wxT( "KeySequenceTestFrame" ), nullptr, unityScale ),
            m_hasKeySequences( aHasKeySequences )
    {
    }

    wxWindow* GetToolCanvas() const override { return nullptr; }

    bool GetKeySequenceSpec( KEY_SEQUENCE_SPEC& aSpec ) const override
    {
        if( !m_hasKeySequences )
            return false;

        using M = MENU_DEF;

        aSpec.m_tree = std::make_shared<const MENU_DEF>( M::Submenu(
                wxEmptyString,
                { M::Submenu( wxT( "&File" ), { M::Item( wxT( "&Zoom In" ), ACTIONS::zoomInCenter ) } ) } ) );
        aSpec.m_roots = { { &ACTIONS::sequenceFile, 'F' } };
        return true;
    }

private:
    bool m_hasKeySequences;
};


/// What running the File root did in a frame with or without key sequences
struct ROOT_OUTCOME
{
    bool m_isHandled;
    bool m_isPending;
};


ROOT_OUTCOME runFileRoot( bool aHasKeySequences )
{
    KEY_SEQUENCE_TEST_FRAME* frame = new KEY_SEQUENCE_TEST_FRAME( aHasKeySequences );
    ROOT_OUTCOME             outcome{ false, false };

    {
        TOOL_MANAGER manager;
        manager.SetEnvironment( nullptr, nullptr, nullptr, nullptr, frame );
        manager.RegisterTool( new COMMON_CONTROL );
        manager.InitTools();

        outcome.m_isHandled = manager.RunAction( ACTIONS::sequenceFile );

        if( KEY_SEQUENCE_CONTROLLER* controller = manager.GetKeySequenceController() )
        {
            outcome.m_isPending = controller->IsPending();
            controller->Cancel();
        }
    }

    // Heap-allocated and released with Destroy(): deleting a top-level window with no event loop crashes. The
    // fixture's idle processing deletes it
    frame->Destroy();
    return outcome;
}
} // namespace


BOOST_FIXTURE_TEST_SUITE( KeySequenceRoots, KI_TEST::WINDOW_APP_FIXTURE,
                          *boost::unit_test::precondition( canRunDisplayTests ) )


BOOST_AUTO_TEST_CASE( AFrameWithKeySequencesStartsOneOnItsRoot )
{
    ROOT_OUTCOME outcome = runFileRoot( true );

    BOOST_CHECK_MESSAGE( outcome.m_isHandled, "no tool took the File root in a frame that has key sequences" );
    BOOST_CHECK_MESSAGE( outcome.m_isPending, "the File root did not open the File menu's sequence" );
}


BOOST_AUTO_TEST_CASE( AFrameWithoutKeySequencesLeavesTheRootsKeyUntaken )
{
    ROOT_OUTCOME outcome = runFileRoot( false );

    BOOST_CHECK_MESSAGE( !outcome.m_isHandled,
                         "a tool took the File root in a frame with no key sequences, so its key is swallowed there" );
    BOOST_CHECK( !outcome.m_isPending );
}

BOOST_AUTO_TEST_SUITE_END()
