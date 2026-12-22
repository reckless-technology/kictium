/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2023 Jon Evans <jon@craftyjon.com>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <chrono>
#include <future>
#include <string>
#include <thread>

#include <nng/nng.h>
#include <nng/protocol/reqrep0/req.h>

#include <wx/filename.h>
#include <wx/stdpaths.h>

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <qa_utils/file_utils.h>

#include <kinng.h>

#include <import_export.h>
#include <api/common/envelope.pb.h>


namespace
{

/// A client of one server, which asks it one request at a time
class REQUEST_CLIENT
{
public:
    explicit REQUEST_CLIENT( const std::string& aUrl )
    {
        BOOST_REQUIRE_EQUAL( nng_req0_open( &m_socket ), 0 );
        m_isOpen = true;

        // The server starts listening on a thread of its own, so the first attempts may come too early
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 10 );
        int        result = nng_dial( m_socket, aUrl.c_str(), nullptr, 0 );

        while( result != 0 && std::chrono::steady_clock::now() < deadline )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
            result = nng_dial( m_socket, aUrl.c_str(), nullptr, 0 );
        }

        BOOST_REQUIRE_EQUAL( result, 0 );
    }

    ~REQUEST_CLIENT()
    {
        if( m_isOpen )
            nng_close( m_socket );
    }

    REQUEST_CLIENT( const REQUEST_CLIENT& ) = delete;
    REQUEST_CLIENT& operator=( const REQUEST_CLIENT& ) = delete;

    /// @return the reply, or nng's name for the error
    std::string Ask( const std::string& aRequest, nng_duration aTimeoutMs = 10000 )
    {
        nng_socket_set_ms( m_socket, NNG_OPT_RECVTIMEO, aTimeoutMs );

        int result = nng_send( m_socket, const_cast<char*>( aRequest.data() ), aRequest.size(), 0 );

        if( result != 0 )
            return nng_strerror( result );

        char*  buffer = nullptr;
        size_t size = 0;

        result = nng_recv( m_socket, &buffer, &size, NNG_FLAG_ALLOC );

        if( result != 0 )
            return nng_strerror( result );

        std::string reply( buffer, size );
        nng_free( buffer, size );
        return reply;
    }

private:
    nng_socket m_socket = NNG_SOCKET_INITIALIZER;
    bool       m_isOpen = false;
};

} // namespace


BOOST_AUTO_TEST_SUITE( KiNNG )

BOOST_AUTO_TEST_CASE( CreateIPCResponder )
{
    KI_TEST::SCOPED_TEMP_DIR tempDir( "kicad_qa_kinng" );

    KINNG_REQUEST_SERVER server( tempDir.Path().string() );
}


/// A request answered only after its client gave up: the next request gets its own reply (#1041)
BOOST_AUTO_TEST_CASE( LateReplyDoesNotAnswerTheNextRequest )
{
    const std::string              url = "inproc://qa_kinng_late_reply";
    std::promise<KINNG_REQUEST_ID> firstRequest;
    KINNG_REQUEST_SERVER           server( url );

    server.SetCallback(
            [&]( KINNG_REQUEST_ID aRequestId, const std::string& aRequest )
            {
                if( aRequest == "one" )
                    firstRequest.set_value( aRequestId );
                else
                    server.Reply( aRequestId, "reply to " + aRequest );
            } );

    BOOST_REQUIRE( server.Start() );

    REQUEST_CLIENT client( url );

    BOOST_CHECK_EQUAL( client.Ask( "one", 200 ), nng_strerror( NNG_ETIMEDOUT ) );

    server.Reply( firstRequest.get_future().get(), "reply to one" );

    BOOST_CHECK_EQUAL( client.Ask( "two" ), "reply to two" );
    BOOST_CHECK_EQUAL( client.Ask( "three" ), "reply to three" );
}


/// A request answered twice: the second reply is dropped, not kept for the next request (#1041)
BOOST_AUTO_TEST_CASE( SecondReplyDoesNotAnswerTheNextRequest )
{
    const std::string    url = "inproc://qa_kinng_second_reply";
    KINNG_REQUEST_ID     lastRequest = 0;
    std::future<void>    reply;
    KINNG_REQUEST_SERVER server( url );

    // As the API server does, answers from another thread after the callback has returned.  The wait gives a reply kept
    // from the request before the time to be sent in its place; it can only hide a fault, never cause a failure.
    server.SetCallback(
            [&]( KINNG_REQUEST_ID aRequestId, const std::string& aRequest )
            {
                lastRequest = aRequestId;
                reply = std::async( std::launch::async,
                                    [&server, aRequestId, aRequest]()
                                    {
                                        std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );
                                        server.Reply( aRequestId, "reply to " + aRequest );
                                    } );
            } );

    BOOST_REQUIRE( server.Start() );

    REQUEST_CLIENT client( url );

    BOOST_CHECK_EQUAL( client.Ask( "one" ), "reply to one" );

    server.Reply( lastRequest, "second reply to one" );

    BOOST_CHECK_EQUAL( client.Ask( "two" ), "reply to two" );
    BOOST_CHECK_EQUAL( client.Ask( "three" ), "reply to three" );
}


/// Two replies made before the first is sent: the first stands
BOOST_AUTO_TEST_CASE( FirstOfTwoRepliesIsSent )
{
    const std::string    url = "inproc://qa_kinng_two_replies";
    KINNG_REQUEST_SERVER server( url );

    server.SetCallback(
            [&]( KINNG_REQUEST_ID aRequestId, const std::string& aRequest )
            {
                server.Reply( aRequestId, "reply to " + aRequest );
                server.Reply( aRequestId, "second reply to " + aRequest );
            } );

    BOOST_REQUIRE( server.Start() );

    REQUEST_CLIENT client( url );

    BOOST_CHECK_EQUAL( client.Ask( "one" ), "reply to one" );
    BOOST_CHECK_EQUAL( client.Ask( "two" ), "reply to two" );
}

BOOST_AUTO_TEST_SUITE_END()


BOOST_AUTO_TEST_SUITE( MessageChecks )

/// The checks of unit_test_utils.h evaluate their condition before their message.  Boost's own leave the order to the
/// compiler, and under MSVC the message comes first, so there a failed request was printed with an older error (#1041).
BOOST_AUTO_TEST_CASE( ConditionComesBeforeMessage )
{
    std::string lastError = "an older error";

    auto request = [&]()
    {
        lastError = "this request's error";
        return true;
    };

    std::string reported;

    auto message = [&]()
    {
        reported = lastError;
        return reported;
    };

    BOOST_CHECK_MESSAGE( request(), message() );
    BOOST_CHECK_EQUAL( reported, "this request's error" );

    lastError = "an older error";
    BOOST_REQUIRE_MESSAGE( request(), message() );
    BOOST_CHECK_EQUAL( reported, "this request's error" );
}

BOOST_AUTO_TEST_SUITE_END()
