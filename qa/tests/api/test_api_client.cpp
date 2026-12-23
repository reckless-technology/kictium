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

#include <chrono>
#include <string>

#include <boost/test/unit_test.hpp>

#include <nng/nng.h>
#include <nng/protocol/reqrep0/rep.h>
#include <wx/filename.h>
#include <wx/string.h>
#include <wx/utils.h>

#include <api/api_client.h>
#include <api/common/commands/base_commands.pb.h>
#include <api/common/envelope.pb.h>


namespace
{

/**
 * Takes connections and requests, and never replies, so that a client always runs into its timeout.
 */
class SILENT_SERVER
{
public:
    SILENT_SERVER()
    {
        static int serverCount = 0;

        const wxString name =
                wxString::Format( wxS( "kicad-api-client-%lu-%d.sock" ), wxGetProcessId(), ++serverCount );

#ifdef _WIN32
        const wxString path = wxFileName::GetTempDir() + wxFileName::GetPathSeparator() + name;
#else
        // Short enough for a socket's path, which the system limits to about a hundred characters
        const wxString path = wxS( "/tmp/" ) + name;
#endif

        m_url = wxS( "ipc://" ) + path;
        BOOST_REQUIRE_EQUAL( nng_rep0_open( &m_socket ), 0 );
        BOOST_REQUIRE_EQUAL( nng_listen( m_socket, m_url.ToStdString().c_str(), nullptr, 0 ), 0 );
    }

    ~SILENT_SERVER() { nng_close( m_socket ); }

    const wxString& Url() const { return m_url; }

private:
    nng_socket m_socket = NNG_SOCKET_INITIALIZER;
    wxString   m_url;
};


/**
 * Send a request that gets no reply, and check that the client gives up on it.
 *
 * @return how long the client waited.
 */
std::chrono::milliseconds waitForNoReply( KICAD_API_CLIENT& aClient )
{
    kiapi::common::commands::Ping ping;
    kiapi::common::ApiResponse    response;

    const auto start = std::chrono::steady_clock::now();
    BOOST_CHECK( !aClient.Send( ping, response, "kicad.qa" ) );
    const auto waited = std::chrono::steady_clock::now() - start;

    BOOST_CHECK_MESSAGE( aClient.GetLastError().Contains( wxS( "nng_recv failed" ) ),
                         "unexpected error: " + aClient.GetLastError() );

    return std::chrono::duration_cast<std::chrono::milliseconds>( waited );
}

} // namespace


BOOST_AUTO_TEST_SUITE( ApiClient )


/**
 * A client made anew by Disconnect() used to wait 10 s for a reply, whatever it was made with (#1046).
 */
BOOST_AUTO_TEST_CASE( DisconnectKeepsTheTimeout )
{
    SILENT_SERVER    server;
    KICAD_API_CLIENT client( 200 );

    BOOST_REQUIRE_MESSAGE( client.Connect( server.Url() ), client.GetLastError() );
    client.Disconnect();
    BOOST_REQUIRE_MESSAGE( client.Connect( server.Url() ), client.GetLastError() );

    const std::chrono::milliseconds waited = waitForNoReply( client );
    BOOST_CHECK_GE( waited.count(), 150 );
    BOOST_CHECK_LT( waited.count(), 9000 );
}


/**
 * The timeout can be raised for one request, a job's, and holds through Disconnect() as well.
 */
BOOST_AUTO_TEST_CASE( TheReceiveTimeoutCanBeSet )
{
    SILENT_SERVER    server;
    KICAD_API_CLIENT client( 100 );

    BOOST_REQUIRE_MESSAGE( client.Connect( server.Url() ), client.GetLastError() );
    client.SetReceiveTimeout( 600 );
    BOOST_CHECK_GE( waitForNoReply( client ).count(), 500 );

    client.Disconnect();
    BOOST_REQUIRE_MESSAGE( client.Connect( server.Url() ), client.GetLastError() );
    BOOST_CHECK_GE( waitForNoReply( client ).count(), 500 );
}


BOOST_AUTO_TEST_SUITE_END()
