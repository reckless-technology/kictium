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
 * The pause of a pour's placement, out of DRAWING_TOOL::DrawZone (#947): what a paused pour does with each event
 * (ClassifyPausedEvent(), whose order is the behavior), and the pause itself driven through a TOOL_MANAGER by
 * KI_TEST::TOOL_EVENT_DRIVER, with a host and a panel that record what they are asked. No window: these run on every
 * platform.
 */

#include <qa_utils/tool_event_driver.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <tool/actions.h>
#include <tool/tool_interactive.h>
#include <tools/pcb_actions.h>
#include <tools/pour_placement_pause.h>

#include <string>
#include <vector>

#include <wx/string.h>


using DRIVER = KI_TEST::TOOL_EVENT_DRIVER;

namespace
{
// -- the driver's own test -------------------------------------------------------------------------------------------

/// A tool that waits twice and records the two events it is sent
class TWO_WAITS_TOOL : public TOOL_INTERACTIVE
{
public:
    TWO_WAITS_TOOL() :
            TOOL_INTERACTIVE( "test.twoWaits" )
    {
    }

    void Reset( RESET_REASON aReason [[maybe_unused]] ) override {}

    int Run( const TOOL_EVENT& aEvent [[maybe_unused]] )
    {
        // A tool that waits for events is on the manager's stack of active tools, as an interactive tool's loop is
        Activate();
        m_isRunning = true;

        for( int count = 0; count < 2; ++count )
        {
            if( TOOL_EVENT* evt = Wait() )
                m_seen.push_back( evt->Format() );
        }

        m_isRunning = false;
        return 0;
    }

    std::vector<std::string> m_seen;
    bool                     m_isRunning = false;

private:
    void setTransitions() override { Go( &TWO_WAITS_TOOL::Run, DRIVER::Start( "test.twoWaits.run" ) ); }
};


// -- the pause -------------------------------------------------------------------------------------------------------

const VECTOR2D ON_SYMBOL( 100, 100 );
const VECTOR2D OFF_SYMBOL( 500, 500 );


/// A host and a panel that record, in one list, what the pause asks of them
class RECORDING_EDITOR : public POUR_PAUSE_HOST, public PLACEMENT_PROPERTIES_HOST
{
public:
    void ClearSelection() override { m_calls.push_back( "clear selection" ); }

    bool IsPropertiesShown() const override { return m_isPropertiesShown; }

    void ToggleProperties() override
    {
        m_isPropertiesShown = !m_isPropertiesShown;
        m_calls.push_back( m_isPropertiesShown ? "open panel" : "close panel" );
    }

    void ShowPauseSymbol() override
    {
        m_isSymbolShown = true;
        m_calls.push_back( "show symbol" );
    }

    void HidePauseSymbol() override
    {
        m_isSymbolShown = false;
        m_calls.push_back( "hide symbol" );
    }

    bool IsOnPauseSymbol( const VECTOR2D& aPoint ) const override { return m_isSymbolShown && aPoint == ON_SYMBOL; }

    void RefreshCanvas() override { m_calls.push_back( "refresh" ); }

    void ShowPlacementProperties( const wxString& aTitle, PLACEMENT_ROWS, DOCUMENT_TABLE ) override
    {
        m_areRowsShown = true;
        m_calls.push_back( "show rows " + aTitle.ToStdString() );
    }

    void HidePlacementProperties() override
    {
        m_areRowsShown = false;
        m_calls.push_back( "hide rows" );
    }

    std::vector<std::string> m_calls;
    bool                     m_isPropertiesShown = false;
    bool                     m_isSymbolShown = false;
    bool                     m_areRowsShown = false;
};


/// How the test tool's placement ended
enum class ENDING
{
    RUNNING,   ///< still waiting for events
    ENDED,     ///< PAUSED_EVENT::END_PLACEMENT
    CANCELLED, ///< Esc while not paused, with nothing placed
    ACTIVATED  ///< another tool's activation
};


/**
 * A placement shaped as DrawZone's: the same paused branches in the same order, around POUR_PLACEMENT_PAUSE. What is
 * not the pause's (corners, snapping, the frame) is left out.
 */
class POUR_PAUSE_TEST_TOOL : public TOOL_INTERACTIVE
{
public:
    POUR_PAUSE_TEST_TOOL( RECORDING_EDITOR& aEditor ) :
            TOOL_INTERACTIVE( "test.pourPause" ),
            m_editor( aEditor )
    {
    }

    void Reset( RESET_REASON aReason [[maybe_unused]] ) override {}

    int Place( const TOOL_EVENT& aEvent [[maybe_unused]] )
    {
        Activate();

        POUR_PLACEMENT_PAUSE pourPause( m_editor, &m_editor );
        m_pause = &pourPause;
        m_ending = ENDING::RUNNING;

        pourPause.SetOnResume(
                [this]()
                {
                    m_editor.m_calls.push_back( "keep pour on board" );
                } );

        while( TOOL_EVENT* evt = Wait() )
        {
            const PAUSED_EVENT paused = pourPause.IsPaused()
                                                ? ClassifyPausedEvent( *evt,
                                                                       [&pourPause]( const VECTOR2D& aPoint )
                                                                       {
                                                                           return pourPause.IsOnSymbol( aPoint );
                                                                       } )
                                                : PAUSED_EVENT::UNPAUSED;

            if( paused == PAUSED_EVENT::SWALLOW )
            {
                continue;
            }
            else if( paused == PAUSED_EVENT::END_PLACEMENT )
            {
                pourPause.End();
                evt->SetPassEvent( false );
                m_ending = ENDING::ENDED;
                break;
            }
            else if( paused == PAUSED_EVENT::RESUME_CLOSING_PANEL )
            {
                pourPause.Resume( true );
                evt->SetPassEvent( false );
                continue;
            }
            else if( evt->IsCancelInteractive() )
            {
                evt->SetPassEvent( false );
                m_ending = ENDING::CANCELLED;
                break;
            }
            else if( evt->IsActivate() )
            {
                m_ending = ENDING::ACTIVATED;
                break;
            }
            else if( paused == PAUSED_EVENT::RESUME )
            {
                pourPause.Resume( false );
            }
            else if( paused == PAUSED_EVENT::REFRESH )
            {
                m_editor.RefreshCanvas();
            }
            else if( paused == PAUSED_EVENT::PASS )
            {
                evt->SetPassEvent();
            }
            else if( pourPause.CanPause() && evt->IsAction( &PCB_ACTIONS::properties ) )
            {
                pourPause.Pause(
                        [&pourPause]()
                        {
                            pourPause.Rows().Show( wxS( "Polygon Pour" ),
                                                   []()
                                                   {
                                                       return DOCUMENT_PROPERTIES();
                                                   } );
                        } );
            }
        }

        // As DrawZone does on its way out; the pause's own rows session does it too, on any other way
        pourPause.HideRows();
        m_pause = nullptr;
        return 0;
    }

    POUR_PLACEMENT_PAUSE* m_pause = nullptr; ///< while the placement runs
    ENDING                m_ending = ENDING::RUNNING;

private:
    void setTransitions() override { Go( &POUR_PAUSE_TEST_TOOL::Place, DRIVER::Start( "test.pourPause.place" ) ); }

    RECORDING_EDITOR& m_editor;
};


/// A placement under way, paused with Tab or not
struct PLACEMENT_FIXTURE
{
    PLACEMENT_FIXTURE() :
            m_tool( m_driver.Register( new POUR_PAUSE_TEST_TOOL( m_editor ) ) )
    {
        m_driver.Send( DRIVER::Start( "test.pourPause.place" ) );
    }

    void pause()
    {
        m_driver.Send( DRIVER::Action( PCB_ACTIONS::properties ) );
        m_editor.m_calls.clear();
    }

    bool isPaused() const { return m_tool->m_pause && m_tool->m_pause->IsPaused(); }

    RECORDING_EDITOR      m_editor;
    DRIVER                m_driver;
    POUR_PAUSE_TEST_TOOL* m_tool;
};


PAUSED_EVENT classify( const TOOL_EVENT& aEvent )
{
    return ClassifyPausedEvent( aEvent,
                                []( const VECTOR2D& aPoint )
                                {
                                    return aPoint == ON_SYMBOL;
                                } );
}


std::string nameOf( PAUSED_EVENT aOutcome )
{
    switch( aOutcome )
    {
    case PAUSED_EVENT::SWALLOW: return "SWALLOW";
    case PAUSED_EVENT::END_PLACEMENT: return "END_PLACEMENT";
    case PAUSED_EVENT::RESUME_CLOSING_PANEL: return "RESUME_CLOSING_PANEL";
    case PAUSED_EVENT::UNPAUSED: return "UNPAUSED";
    case PAUSED_EVENT::RESUME: return "RESUME";
    case PAUSED_EVENT::REFRESH: return "REFRESH";
    case PAUSED_EVENT::PASS: return "PASS";
    }

    return "?";
}
} // namespace


BOOST_AUTO_TEST_SUITE( ToolEventDriver )


BOOST_AUTO_TEST_CASE( AToolWaitsForEachEventItIsSent )
{
    DRIVER          driver;
    TWO_WAITS_TOOL* tool = driver.Register( new TWO_WAITS_TOOL() );

    driver.Send( DRIVER::Start( "test.twoWaits.run" ) );
    BOOST_CHECK( tool->m_isRunning );
    BOOST_CHECK( tool->m_seen.empty() );

    driver.Send( DRIVER::Escape() );
    BOOST_CHECK( tool->m_isRunning );
    BOOST_REQUIRE_EQUAL( tool->m_seen.size(), 1u );

    driver.Send( DRIVER::Click( VECTOR2D( 1, 2 ) ) );
    BOOST_CHECK( !tool->m_isRunning );
    BOOST_REQUIRE_EQUAL( tool->m_seen.size(), 2u );

    BOOST_CHECK_EQUAL( tool->m_seen[0], DRIVER::Escape().Format() );
    BOOST_CHECK_EQUAL( tool->m_seen[1], DRIVER::Click( VECTOR2D( 1, 2 ) ).Format() );
}

BOOST_AUTO_TEST_SUITE_END()


BOOST_AUTO_TEST_SUITE( PourPlacementPause )


/// Every way a paused pour ends, resumes or goes on today, as an event a test can make (the PR's map, #947)
BOOST_AUTO_TEST_CASE( EachEventHasTheOutcomeItHadInDrawZone )
{
    const VECTOR2D middle( 300, 300 );

    const std::vector<std::tuple<const char*, TOOL_EVENT, PAUSED_EVENT>> rows = {
        { "right-click's cancel", DRIVER::RightClickCancel(), PAUSED_EVENT::SWALLOW },
        { "board reload or revert (ResetTools)", DRIVER::ToolReset(), PAUSED_EVENT::END_PLACEMENT },
        { "document tab switch (DeactivateTool)", DRIVER::ToolReset(), PAUSED_EVENT::END_PLACEMENT },
        { "Esc", DRIVER::Escape(), PAUSED_EVENT::RESUME_CLOSING_PANEL },
        { "the cancel action", DRIVER::Action( ACTIONS::cancelInteractive ), PAUSED_EVENT::RESUME_CLOSING_PANEL },
        { "another tool's activation", DRIVER::Activation(), PAUSED_EVENT::UNPAUSED },
        { "a layer change", DRIVER::Action( PCB_ACTIONS::layerChanged ), PAUSED_EVENT::UNPAUSED },
        { "Tab (the Properties action)", DRIVER::Action( PCB_ACTIONS::properties ), PAUSED_EVENT::RESUME },
        { "a click on the symbol", DRIVER::Click( ON_SYMBOL ), PAUSED_EVENT::RESUME },
        { "a click away from the symbol", DRIVER::Click( OFF_SYMBOL ), PAUSED_EVENT::REFRESH },
        { "a double click", DRIVER::DoubleClick( middle ), PAUSED_EVENT::REFRESH },
        { "a right click that does not cancel", DRIVER::Click( middle, BUT_RIGHT ), PAUSED_EVENT::REFRESH },
        { "a motion", DRIVER::Motion( middle ), PAUSED_EVENT::REFRESH },
        { "a drag", TOOL_EVENT( TC_MOUSE, TA_MOUSE_DRAG, BUT_LEFT ), PAUSED_EVENT::REFRESH },
        { "another action (zoom)", DRIVER::Action( ACTIONS::zoomInCenter ), PAUSED_EVENT::PASS },
    };

    for( const auto& [what, event, expected] : rows )
    {
        BOOST_CHECK_MESSAGE( classify( event ) == expected,
                             what << ": " << nameOf( classify( event ) ) << ", was " << nameOf( expected ) );
    }
}


/// Where an event matches two branches, the first in the loop's order decides; each such pair is pinned here
BOOST_AUTO_TEST_CASE( TheOrderOfTheBranchesIsPinned )
{
    // A right-click's cancel is also a cancel and an interactive cancel: it is swallowed, not read as Esc
    TOOL_EVENT rightClick = DRIVER::RightClickCancel();
    BOOST_REQUIRE( rightClick.IsCancel() && rightClick.IsCancelInteractive() );
    BOOST_CHECK( classify( rightClick ) == PAUSED_EVENT::SWALLOW );

    // The tool reset is an interactive cancel too: it ends the placement, not read as Esc
    TOOL_EVENT reset = DRIVER::ToolReset();
    BOOST_REQUIRE( reset.IsCancelInteractive() && !reset.GetCommandId() );
    BOOST_CHECK( classify( reset ) == PAUSED_EVENT::END_PLACEMENT );

    // A right-click's cancel has a command id, so it can never end the placement, whatever the order of the first two
    BOOST_CHECK( rightClick.GetCommandId() );

    // A click on the symbol is a left click too: it resumes, not only refreshes
    TOOL_EVENT onSymbol = DRIVER::Click( ON_SYMBOL );
    BOOST_REQUIRE( onSymbol.IsClick( BUT_LEFT ) );
    BOOST_CHECK( classify( onSymbol ) == PAUSED_EVENT::RESUME );

    // Tab and a click on the symbol both resume, and no event is both an action and a click. The symbol is asked about
    // a left click only: Tab is read first, and never asks
    int  askedCount = 0;
    auto counting = [&]( const VECTOR2D& )
    {
        ++askedCount;
        return true;
    };

    BOOST_CHECK( ClassifyPausedEvent( DRIVER::Action( PCB_ACTIONS::properties ), counting ) == PAUSED_EVENT::RESUME );
    BOOST_CHECK_EQUAL( askedCount, 0 );
    BOOST_CHECK( ClassifyPausedEvent( DRIVER::Motion( ON_SYMBOL ), counting ) == PAUSED_EVENT::REFRESH );
    BOOST_CHECK_EQUAL( askedCount, 0 );

    // Another tool's activation and a layer change go to the placement's own branches before the paused rest, which
    // would pass a layer change (an action) on to other tools
    BOOST_CHECK( classify( DRIVER::Activation() ) == PAUSED_EVENT::UNPAUSED );
    BOOST_CHECK( classify( DRIVER::Action( PCB_ACTIONS::layerChanged ) ) == PAUSED_EVENT::UNPAUSED );
}


BOOST_FIXTURE_TEST_CASE( TabPausesAndShowsTheRowsOnAPanelItOpens, PLACEMENT_FIXTURE )
{
    BOOST_REQUIRE( m_tool->m_pause );
    BOOST_CHECK( !isPaused() );

    m_driver.Send( DRIVER::Action( PCB_ACTIONS::properties ) );

    BOOST_CHECK( isPaused() );
    BOOST_CHECK( m_tool->m_pause->IsPanelOpenedByPause() );

    const std::vector<std::string> expected = { "clear selection", "open panel", "show rows Polygon Pour",
                                                "show symbol", "refresh" };
    BOOST_CHECK_EQUAL_COLLECTIONS( m_editor.m_calls.begin(), m_editor.m_calls.end(), expected.begin(), expected.end() );
}


BOOST_FIXTURE_TEST_CASE( EscResumesAndClosesOnlyAPanelThePauseOpened, PLACEMENT_FIXTURE )
{
    pause();
    m_driver.Send( DRIVER::Escape() );

    BOOST_CHECK( !isPaused() );
    BOOST_CHECK( m_tool->m_ending == ENDING::RUNNING );

    const std::vector<std::string> expected = { "keep pour on board", "hide symbol", "hide rows", "refresh",
                                                "close panel" };
    BOOST_CHECK_EQUAL_COLLECTIONS( m_editor.m_calls.begin(), m_editor.m_calls.end(), expected.begin(), expected.end() );

    // A panel that was open before the pause stays open
    m_editor.m_isPropertiesShown = true;
    pause();
    BOOST_CHECK( !m_tool->m_pause->IsPanelOpenedByPause() );
    m_driver.Send( DRIVER::Escape() );
    BOOST_CHECK( !isPaused() );
    BOOST_CHECK( m_editor.m_isPropertiesShown );
}


BOOST_FIXTURE_TEST_CASE( TabAgainOrAClickOnTheSymbolResumesLeavingThePanel, PLACEMENT_FIXTURE )
{
    pause();
    m_driver.Send( DRIVER::Click( OFF_SYMBOL ) );
    BOOST_CHECK( isPaused() );

    const std::vector<std::string> refreshed = { "refresh" };
    BOOST_CHECK_EQUAL_COLLECTIONS( m_editor.m_calls.begin(), m_editor.m_calls.end(), refreshed.begin(),
                                   refreshed.end() );

    m_editor.m_calls.clear();
    m_driver.Send( DRIVER::Click( ON_SYMBOL ) );
    BOOST_CHECK( !isPaused() );
    BOOST_CHECK( m_editor.m_isPropertiesShown );

    const std::vector<std::string> resumed = { "keep pour on board", "hide symbol", "hide rows", "refresh" };
    BOOST_CHECK_EQUAL_COLLECTIONS( m_editor.m_calls.begin(), m_editor.m_calls.end(), resumed.begin(), resumed.end() );

    pause();
    m_driver.Send( DRIVER::Action( PCB_ACTIONS::properties ) );
    BOOST_CHECK( !isPaused() );
}


BOOST_FIXTURE_TEST_CASE( ARightClickNeitherResumesNorEnds, PLACEMENT_FIXTURE )
{
    pause();
    m_driver.Send( DRIVER::RightClickCancel() );

    BOOST_CHECK( isPaused() );
    BOOST_CHECK( m_tool->m_ending == ENDING::RUNNING );
    BOOST_CHECK( m_editor.m_calls.empty() );
}


BOOST_FIXTURE_TEST_CASE( AToolResetEndsThePlacementAndTakesItsRowsOff, PLACEMENT_FIXTURE )
{
    pause();
    m_driver.Send( DRIVER::ToolReset() );

    BOOST_CHECK( m_tool->m_ending == ENDING::ENDED );
    BOOST_CHECK( !m_tool->m_pause );
    BOOST_CHECK( !m_editor.m_areRowsShown );
    BOOST_CHECK( !m_editor.m_isSymbolShown );
    BOOST_CHECK( !m_editor.m_isPropertiesShown );

    // Ended at once: no resume, so the pour is not kept on a board it no longer belongs to (#907)
    const std::vector<std::string> expected = { "hide symbol", "hide rows", "close panel" };
    BOOST_CHECK_EQUAL_COLLECTIONS( m_editor.m_calls.begin(), m_editor.m_calls.end(), expected.begin(), expected.end() );
}


BOOST_FIXTURE_TEST_CASE( AnotherToolTakesTheRowsOffOnItsWayOut, PLACEMENT_FIXTURE )
{
    pause();
    m_driver.Send( DRIVER::Activation() );

    // Through the placement's own activation branch: the rows go as the placement leaves (#810); the panel the pause
    // opened stays, as it did in DrawZone
    BOOST_CHECK( m_tool->m_ending == ENDING::ACTIVATED );
    BOOST_CHECK( !m_editor.m_areRowsShown );
    BOOST_CHECK( m_editor.m_isPropertiesShown );
}

BOOST_AUTO_TEST_SUITE_END()
