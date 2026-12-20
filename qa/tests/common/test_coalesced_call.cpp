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

#include <widgets/coalesced_call.h>

#include <functional>
#include <utility>
#include <vector>

// The editors' panels follow the editor through a COALESCED_CALL (#839): asked for by each change, run once the
// event has returned, once for any number of requests, and not at all while the frame closes. The scheduler here is
// a queue the test runs itself, as the event loop runs a frame's CallAfter.

namespace
{
struct QUEUE
{
    std::vector<std::function<void()>> m_calls;

    COALESCED_CALL::SCHEDULER Scheduler()
    {
        return [this]( std::function<void()> aCall )
        {
            m_calls.push_back( std::move( aCall ) );
        };
    }

    /// Run what is queued now, as one turn of the event loop would; calls queued while it runs wait for the next
    void RunOnce()
    {
        std::vector<std::function<void()>> due;
        due.swap( m_calls );

        for( std::function<void()>& call : due )
            call();
    }
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( CoalescedCall, QUEUE )


BOOST_AUTO_TEST_CASE( ManyRequestsBeforeTheRunMakeOneRun )
{
    int runs = 0;

    COALESCED_CALL call( Scheduler(), nullptr,
                         [&]()
                         {
                             ++runs;
                         } );

    BOOST_CHECK( !call.IsPending() );

    call.Request();
    call.Request();
    call.Request();

    BOOST_CHECK( call.IsPending() );
    BOOST_CHECK_EQUAL( m_calls.size(), 1u ); // one call scheduled, the others joined it
    BOOST_CHECK_EQUAL( runs, 0 );            // nothing runs inside the event that asked

    RunOnce();

    BOOST_CHECK_EQUAL( runs, 1 );
    BOOST_CHECK( !call.IsPending() );

    // A request after the run makes a run of its own
    call.Request();
    RunOnce();
    BOOST_CHECK_EQUAL( runs, 2 );
}


BOOST_AUTO_TEST_CASE( ARequestFromInsideTheRunIsAnotherRun )
{
    int            runs = 0;
    COALESCED_CALL call( Scheduler(), nullptr, nullptr );

    // A follow that changes the model again asks again, and that request is not lost in the one now running
    call = COALESCED_CALL( Scheduler(), nullptr,
                           [&]()
                           {
                               if( ++runs == 1 )
                                   call.Request();
                           } );

    call.Request();
    RunOnce();
    BOOST_CHECK_EQUAL( runs, 1 );
    BOOST_CHECK( call.IsPending() );

    RunOnce();
    BOOST_CHECK_EQUAL( runs, 2 );
    BOOST_CHECK( !call.IsPending() );
}


BOOST_AUTO_TEST_CASE( ACanceledRunIsSkippedAndTheNextRequestStillRuns )
{
    int  runs = 0;
    bool isClosing = false;

    COALESCED_CALL call(
            Scheduler(),
            [&]()
            {
                return isClosing;
            },
            [&]()
            {
                ++runs;
            } );

    // The frame starts closing between the request and the run: the run is skipped
    call.Request();
    isClosing = true;
    RunOnce();

    BOOST_CHECK_EQUAL( runs, 0 );
    BOOST_CHECK( !call.IsPending() ); // a skipped run does not leave the call stuck as pending

    // The test is made when the run is due, not when it is asked for: a close that was canceled runs again
    isClosing = false;
    call.Request();
    RunOnce();
    BOOST_CHECK_EQUAL( runs, 1 );
}


BOOST_AUTO_TEST_SUITE_END()
