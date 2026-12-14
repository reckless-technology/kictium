/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.TXT for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file test_coroutine.cpp
 * Test suite for coroutines.
 *
 * See also the coroutine utility in qa/common_tools for a command line
 * test utility.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <tool/coroutine.h>

#include <common.h>

#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>


/**
 * An event in a simple coroutine harness.
 */
struct COROUTINE_TEST_EVENT
{
    enum class TYPE
    {
        START,
        CALL,
        YIELD,
        RETURNED,
        END,
    };

    TYPE m_type;
    int  m_value;

    bool operator==( const COROUTINE_TEST_EVENT& aOther ) const
    {
        return m_type == aOther.m_type && m_value == aOther.m_value;
    }

    bool operator!=( const COROUTINE_TEST_EVENT& aOther ) const { return !operator==( aOther ); }
};


/**
 * Define a stream function for logging this type.
 */
std::ostream& boost_test_print_type( std::ostream& os, const COROUTINE_TEST_EVENT& aObj )
{
    os << "COROUTINE_TEST_EVENT[ type: " << (int) aObj.m_type << ", value: " << aObj.m_value << " ]";
    return os;
}


/**
 * Simple coroutine harness that runs a coroutine that increments a number up
 * to a pre-set limit, spitting out coroutine events as it goes.
 *
 * This can then be used to ensure the events are occurring as expected.
 */
class COROUTINE_INCREMENTING_HARNESS
{
public:
    /**
     * The coroutine test take ints and returns them
     */
    using TEST_COROUTINE = COROUTINE<int, int>;

    using EVT_HANDLER = std::function<void( const COROUTINE_TEST_EVENT& )>;

    COROUTINE_INCREMENTING_HARNESS( EVT_HANDLER aHandler, int aCount ) :
            m_handler( aHandler ),
            m_count( aCount )
    {
    }

    int CountTo( int n )
    {
        m_handler( { COROUTINE_TEST_EVENT::TYPE::START, 0 } );

        for( int i = 1; i <= n; i++ )
        {
            m_handler( { COROUTINE_TEST_EVENT::TYPE::YIELD, i } );
            m_cofunc->KiYield( i );
        }

        return 0;
    }

    void Run()
    {
        m_cofunc = std::make_unique<TEST_COROUTINE>( this, &COROUTINE_INCREMENTING_HARNESS::CountTo );
        m_handler( { COROUTINE_TEST_EVENT::TYPE::CALL, m_count } );
        m_cofunc->Call( m_count );

        int ret_val = 0;

        while( m_cofunc->Running() )
        {
            ret_val = m_cofunc->ReturnValue();
            m_handler( { COROUTINE_TEST_EVENT::TYPE::RETURNED, ret_val } );
            m_cofunc->Resume();
        }

        m_handler( { COROUTINE_TEST_EVENT::TYPE::END, ret_val } );
    }

    EVT_HANDLER                     m_handler;
    std::unique_ptr<TEST_COROUTINE> m_cofunc;
    int                             m_count;
};

/**
 * Declare the test suite
 */
BOOST_AUTO_TEST_SUITE( Coroutine )


/**
 * A basic test to repeatedly call a coroutine and check that it yields
 * values as expected.
 */
BOOST_AUTO_TEST_CASE( Increment )
{
    const int count = 2;

    const std::vector<COROUTINE_TEST_EVENT> exp_events = {
        { COROUTINE_TEST_EVENT::TYPE::CALL, count }, { COROUTINE_TEST_EVENT::TYPE::START, 0 },
        { COROUTINE_TEST_EVENT::TYPE::YIELD, 1 },    { COROUTINE_TEST_EVENT::TYPE::RETURNED, 1 },
        { COROUTINE_TEST_EVENT::TYPE::YIELD, 2 },    { COROUTINE_TEST_EVENT::TYPE::RETURNED, 2 },
        { COROUTINE_TEST_EVENT::TYPE::END, 2 },
    };

    std::vector<COROUTINE_TEST_EVENT> received_events;

    auto handler = [&]( const COROUTINE_TEST_EVENT& aEvent )
    {
        received_events.push_back( aEvent );
    };

    COROUTINE_INCREMENTING_HARNESS harness( handler, count );

    harness.Run();

    BOOST_CHECK_EQUAL_COLLECTIONS( received_events.begin(), received_events.end(), exp_events.begin(),
                                   exp_events.end() );
}


/**
 * A tool's coroutine that runs a long step as a coroutine of its own, nested in the tool's, the way the router is to
 * spread one step over several frames (#628). The step yields to the tool after each slice of work; the tool yields
 * to the main stack, which stands for the event loop, and resumes the step on its next turn. A step can be abandoned
 * when it is resumed, and an exception it throws is carried to the tool.
 */
class NESTED_STEP_HARNESS
{
public:
    using TEST_COROUTINE = COROUTINE<int, int>;

    /// Counts its own destruction, to show that an abandoned step's stack unwinds.
    struct GUARD
    {
        explicit GUARD( int& aCount ) :
                m_count( aCount )
        {
        }

        ~GUARD() { ++m_count; }

        int& m_count;
    };

    /// The step: \a aSlices slices of work, yielding to the tool after each, unless abandoned.
    int Step( int aSlices )
    {
        GUARD guard( m_guardsDestroyed );

        for( int slice = 1; slice <= aSlices; ++slice )
        {
            m_log.push_back( "step " + std::to_string( m_stepNumber ) + " slice " + std::to_string( slice ) );

            if( m_doesThrowAtSlice == slice )
                throw std::runtime_error( "step failed" );

            if( slice < aSlices )
            {
                m_step->KiYield();

                if( m_isAbandoned )
                {
                    m_log.push_back( "step " + std::to_string( m_stepNumber ) + " abandoned" );
                    return -1;
                }
            }
        }

        return m_stepNumber;
    }

    /// The step's entry point: any exception is kept for the tool to rethrow, as it may not leave a coroutine.
    int StepEntry( int aSlices )
    {
        try
        {
            return Step( aSlices );
        }
        catch( ... )
        {
            m_stepException = std::current_exception();
            return -1;
        }
    }

    /// Start step \a aNumber nested in the tool's coroutine; true while it is suspended.
    bool StartStep( int aNumber, int aSlices )
    {
        m_stepNumber = aNumber;
        m_isAbandoned = false;
        m_step = std::make_unique<TEST_COROUTINE>( this, &NESTED_STEP_HARNESS::StepEntry );
        return m_step->Call( *m_tool, aSlices );
    }

    /// The tool: \a aPlan says, for each of its turns after the first, whether the step is resumed (true) or
    /// abandoned for a new one (false).
    int Tool( int aSlices )
    {
        bool isSuspended = StartStep( 1, aSlices );

        for( size_t turn = 0; isSuspended; ++turn )
        {
            m_log.push_back( "tool yields" );
            m_tool->KiYield();

            if( turn < m_plan.size() && !m_plan[turn] )
            {
                m_isAbandoned = true;
                m_step->Resume( *m_tool );
                m_log.push_back( "tool starts step " + std::to_string( m_stepNumber + 1 ) );
                isSuspended = StartStep( m_stepNumber + 1, aSlices );
            }
            else
            {
                isSuspended = m_step->Resume( *m_tool );
            }
        }

        // Nor may an exception leave the tool's coroutine, so the tool handles what the step threw
        if( m_stepException )
        {
            try
            {
                std::rethrow_exception( m_stepException );
            }
            catch( const std::runtime_error& error )
            {
                m_log.push_back( std::string( "tool caught: " ) + error.what() );
                return -1;
            }
        }

        m_log.push_back( "step " + std::to_string( m_step->ReturnValue() ) + " done" );
        return m_step->ReturnValue();
    }

    /// The main stack: each Resume() is a new turn of the event loop.
    void Run( int aSlices )
    {
        m_tool = std::make_unique<TEST_COROUTINE>( this, &NESTED_STEP_HARNESS::Tool );
        m_tool->Call( aSlices );

        while( m_tool->Running() )
        {
            m_log.push_back( "frame" );
            m_tool->Resume();
        }
    }

    std::vector<bool>               m_plan;
    int                             m_doesThrowAtSlice = 0;
    std::vector<std::string>        m_log;
    int                             m_guardsDestroyed = 0;
    int                             m_stepNumber = 0;
    bool                            m_isAbandoned = false;
    std::exception_ptr              m_stepException;
    std::unique_ptr<TEST_COROUTINE> m_tool;
    std::unique_ptr<TEST_COROUTINE> m_step;
};


/**
 * A step nested in the tool's coroutine yields to the tool, not to the main stack, and the tool resumes it after the
 * main stack has resumed the tool again, from a later turn of the event loop.
 */
BOOST_AUTO_TEST_CASE( NestedStepYieldsToTheTool )
{
    NESTED_STEP_HARNESS harness;
    harness.Run( 3 );

    const std::vector<std::string> expected = { "step 1 slice 1", "tool yields", "frame",          "step 1 slice 2",
                                                "tool yields",    "frame",       "step 1 slice 3", "step 1 done" };

    BOOST_CHECK_EQUAL_COLLECTIONS( harness.m_log.begin(), harness.m_log.end(), expected.begin(), expected.end() );
    BOOST_CHECK_EQUAL( harness.m_guardsDestroyed, 1 );
}


/**
 * A step abandoned when it is resumed returns through its own code, so its stack unwinds before the next step
 * starts, and the next step runs as if the first had never been.
 */
BOOST_AUTO_TEST_CASE( AbandonedStepUnwindsBeforeTheNext )
{
    NESTED_STEP_HARNESS harness;
    harness.m_plan = { false };
    harness.Run( 2 );

    const std::vector<std::string> expected = {
        "step 1 slice 1", "tool yields", "frame", "step 1 abandoned", "tool starts step 2",
        "step 2 slice 1", "tool yields", "frame", "step 2 slice 2",   "step 2 done"
    };

    BOOST_CHECK_EQUAL_COLLECTIONS( harness.m_log.begin(), harness.m_log.end(), expected.begin(), expected.end() );
    BOOST_CHECK_EQUAL( harness.m_guardsDestroyed, 2 );
}


/**
 * An exception a step throws after it has yielded reaches the tool, which handles it on its own stack.
 */
BOOST_AUTO_TEST_CASE( StepExceptionReachesTheTool )
{
    NESTED_STEP_HARNESS harness;
    harness.m_doesThrowAtSlice = 2;
    harness.Run( 3 );

    const std::vector<std::string> expected = { "step 1 slice 1", "tool yields", "frame", "step 1 slice 2",
                                                "tool caught: step failed" };

    BOOST_CHECK_EQUAL_COLLECTIONS( harness.m_log.begin(), harness.m_log.end(), expected.begin(), expected.end() );
    BOOST_CHECK_EQUAL( harness.m_guardsDestroyed, 1 );
}

BOOST_AUTO_TEST_SUITE_END()
