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
#include <set>
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <symbol_editor/destination_library.h>


BOOST_AUTO_TEST_SUITE( DestinationLibrary )


BOOST_AUTO_TEST_CASE( TheSourceAndReadOnlyLibrariesAreNotOffered )
{
    std::vector<wxString> libraries = { wxS( "power" ), wxS( "Mine" ), wxS( "source" ), wxS( "analog" ),
                                        wxS( "Locked" ) };
    std::set<wxString>    readOnly = { wxS( "Locked" ) };

    std::vector<DESTINATION_LIBRARY> destinations = DestinationLibraries(
            libraries, wxS( "source" ),
            [&]( const wxString& aLibrary )
            {
                return readOnly.count( aLibrary ) > 0;
            },
            []( const wxString& aLibrary )
            {
                return wxS( "/libraries/" ) + aLibrary + wxS( ".kicad_sym" );
            } );

    std::vector<wxString> names;

    for( const DESTINATION_LIBRARY& destination : destinations )
        names.push_back( destination.m_name );

    std::vector<wxString> expected = { wxS( "analog" ), wxS( "Mine" ), wxS( "power" ) };
    BOOST_CHECK_EQUAL_COLLECTIONS( names.begin(), names.end(), expected.begin(), expected.end() );
    BOOST_REQUIRE( !destinations.empty() );
    BOOST_CHECK_EQUAL( destinations.front().m_path, wxString( wxS( "/libraries/analog.kicad_sym" ) ) );
}


BOOST_AUTO_TEST_CASE( MoveNamesTheComponentAndBothLibraries )
{
    wxString prompt = MoveComponentPrompt( wxS( "LM358" ), wxS( "analog" ), wxS( "Mine" ), false );

    BOOST_CHECK( prompt.StartsWith( wxS( "Move component [LM358] from library analog to library Mine?" ) ) );
    BOOST_CHECK( prompt.Contains( wxS( "removed from analog" ) ) );
    BOOST_CHECK( !prompt.Contains( wxS( "unsaved changes" ) ) );
}


BOOST_AUTO_TEST_CASE( MoveSaysTheDestinationsUnsavedChangesAreSavedWithIt )
{
    wxString prompt = MoveComponentPrompt( wxS( "LM358" ), wxS( "analog" ), wxS( "Mine" ), true );

    BOOST_CHECK( prompt.Contains( wxS( "Library Mine has unsaved changes, which will be saved with it." ) ) );
}


BOOST_AUTO_TEST_SUITE_END()
