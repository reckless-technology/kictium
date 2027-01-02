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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <api/python_manager.h>


BOOST_AUTO_TEST_SUITE( PythonInterpreterChoice )


// macOS without Apple's developer tools: /usr/bin/python3 only asks to install them
BOOST_AUTO_TEST_CASE( PlaceholderIsNoInterpreterWithoutDeveloperTools )
{
    auto none = []
    {
        return false;
    };

    BOOST_CHECK( !PYTHON_MANAGER::CanRunInterpreter( wxS( "/usr/bin/python3" ), none ) );
    BOOST_CHECK( !PYTHON_MANAGER::CanRunInterpreter( wxS( "/usr/bin/python" ), none ) );
    BOOST_CHECK( PYTHON_MANAGER::CanRunInterpreter( wxS( "/usr/local/bin/python3" ), none ) );

    wxArrayString found;
    found.Add( wxS( "/usr/bin/python3" ) );
    BOOST_CHECK( PYTHON_MANAGER::ChooseInterpreter( found, none ).IsEmpty() );

    found.Add( wxS( "/usr/local/bin/python3" ) );
    BOOST_CHECK( PYTHON_MANAGER::ChooseInterpreter( found, none ) == wxS( "/usr/local/bin/python3" ) );
}


BOOST_AUTO_TEST_CASE( PlaceholderRunsWithDeveloperTools )
{
    wxArrayString found;
    found.Add( wxS( "/usr/bin/python3" ) );

    BOOST_CHECK( PYTHON_MANAGER::ChooseInterpreter( found,
                                                    []
                                                    {
                                                        return true;
                                                    } )
                 == wxS( "/usr/bin/python3" ) );
}


BOOST_AUTO_TEST_SUITE_END()
