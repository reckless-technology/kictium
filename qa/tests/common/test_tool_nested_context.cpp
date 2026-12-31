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

// A tool whose handler starts another handler of the same tool, and then returns first (#1173).

#include <boost/test/unit_test.hpp>

#include <tool/tool_event.h>
#include <tool/tool_interactive.h>
#include <tool/tool_manager.h>


namespace
{

const TOOL_EVENT OUTER_EVENT( TC_COMMAND, TA_ACTION, std::string( "test.nesting.outer" ) );
const TOOL_EVENT INNER_EVENT( TC_COMMAND, TA_ACTION, std::string( "test.nesting.inner" ) );


class NESTING_TOOL : public TOOL_INTERACTIVE
{
public:
    NESTING_TOOL() :
            TOOL_INTERACTIVE( "test.nesting" )
    {
    }

    void Reset( RESET_REASON aReason [[maybe_unused]] ) override {}

    /// Starts the inner handler on a click and returns while that handler still waits
    int Outer( const TOOL_EVENT& aEvent [[maybe_unused]] )
    {
        Activate();

        while( TOOL_EVENT* evt = Wait() )
        {
            if( evt->IsClick( BUT_LEFT ) )
            {
                m_toolMgr->ProcessEvent( INNER_EVENT );
                break;
            }
        }

        return 0;
    }

    int Inner( const TOOL_EVENT& aEvent [[maybe_unused]] )
    {
        // Stands for what a handler keeps on its stack and has registered elsewhere, such as a grid helper
        struct ON_THE_STACK
        {
            bool& m_destroyed;
            ~ON_THE_STACK() { m_destroyed = true; }
        } onTheStack{ m_wasInnerUnwound };

        while( TOOL_EVENT* evt = Wait() )
        {
            if( evt->IsDblClick( BUT_LEFT ) )
            {
                m_didInnerFinish = true;
                break;
            }
        }

        return 0;
    }

    bool m_wasInnerUnwound = false;
    bool m_didInnerFinish = false;

private:
    void setTransitions() override
    {
        Go( &NESTING_TOOL::Outer, OUTER_EVENT );
        Go( &NESTING_TOOL::Inner, INNER_EVENT );
    }
};

} // namespace


BOOST_AUTO_TEST_SUITE( ToolManagerNestedContext )


BOOST_AUTO_TEST_CASE( OuterHandlerEndingLeavesTheInnerOneRunning )
{
    TOOL_MANAGER  mgr;
    NESTING_TOOL* tool = new NESTING_TOOL();

    mgr.SetEnvironment( nullptr, nullptr, nullptr, nullptr, nullptr );
    mgr.RegisterTool( tool );
    mgr.ResetTools( TOOL_BASE::RUN );

    mgr.ProcessEvent( OUTER_EVENT );
    mgr.ProcessEvent( TOOL_EVENT( TC_MOUSE, TA_MOUSE_CLICK, BUT_LEFT ) );
    BOOST_CHECK( !tool->m_wasInnerUnwound );

    mgr.ProcessEvent( TOOL_EVENT( TC_MOUSE, TA_MOUSE_DBLCLICK, BUT_LEFT ) );
    BOOST_CHECK( tool->m_didInnerFinish );
    BOOST_CHECK( tool->m_wasInnerUnwound );

    // The outer handler's ended context is dropped with the inner one, and does not leave the tool active
    BOOST_CHECK( !mgr.IsToolActive( tool->GetId() ) );
}


BOOST_AUTO_TEST_SUITE_END()
