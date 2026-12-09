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

#include <api/api_handler.h>
#include <api/api_server.h>
#include <pgm_base.h>


BOOST_AUTO_TEST_SUITE( ApiHandlerDeregistration )


/**
 * A frame deregisters its handlers in its destructor, and wxWidgets deletes the windows still open after the program
 * has torn its API server down (a quit from the application menu after a degraded start), so deregistering must be
 * safe when there is no server (issue 176: this dereferenced a null server and crashed).
 */
BOOST_AUTO_TEST_CASE( DeregisterWithoutServer )
{
    BOOST_REQUIRE_MESSAGE( Pgm().ApiServerOrNull() == nullptr, "the unit test program has no API server" );

    API_HANDLER      handler;
    KICAD_API_SERVER server( false );

    server.RegisterHandler( &handler );
    BOOST_CHECK( handler.apiServer() == &server );

    // the handler outlives the server it was registered with, as a frame outlives the program's server
    Pgm().DeregisterApiHandler( &handler );
    Pgm().DeregisterApiHandler( nullptr );

    BOOST_CHECK( handler.apiServer() == nullptr );
}


BOOST_AUTO_TEST_SUITE_END()
