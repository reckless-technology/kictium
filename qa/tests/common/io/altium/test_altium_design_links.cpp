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

#include <io/altium/altium_design_links.h>
#include <io/altium/altium_project_file.h>

#include <set>


BOOST_AUTO_TEST_SUITE( AltiumDesignLinks )


BOOST_AUTO_TEST_CASE( AnIdKeptInAKiidIsReadBack )
{
    for( const wxString& id : { wxS( "AAAAAAAA" ), wxS( "IXYOWUJE" ), wxS( "ZZZZZZZZ" ) } )
    {
        std::optional<std::string> back = AltiumIdOfKiid( AltiumIdToKiid( id ) );

        BOOST_REQUIRE( back );
        BOOST_CHECK_EQUAL( *back, std::string( id.utf8_str() ) );
    }

    BOOST_CHECK( !AltiumIdOfKiid( KIID() ) );
    BOOST_CHECK( !IsAltiumId( wxS( "ABCDEFG" ) ) );
    BOOST_CHECK( !IsAltiumId( wxS( "abcdefgh" ) ) );
}


BOOST_AUTO_TEST_CASE( NoTwoObjectsHaveOneId )
{
    const KIID first( "11111111-1111-1111-1111-111111111111" );
    const KIID second( "22222222-2222-2222-2222-222222222222" );

    // the second was imported with the id the first would have been given
    const std::string wanted = ALTIUM_PROJECT_FILE::UniqueId( std::string( first.AsString().utf8_str() ) );
    const KIID        imported = AltiumIdToKiid( wanted );

    ALTIUM_UNIQUE_IDS ids( { first, second, imported } );

    BOOST_CHECK_EQUAL( ids.IdOf( imported ), wanted );
    BOOST_CHECK( ids.IdOf( first ) != wanted );
    BOOST_CHECK( IsAltiumId( ids.IdOf( first ) ) );

    const std::set<std::string> different = { ids.IdOf( first ), ids.IdOf( second ), ids.IdOf( imported ) };
    BOOST_CHECK_EQUAL( different.size(), 3 );

    // and the same ones whatever order the objects come in
    ALTIUM_UNIQUE_IDS again( { imported, second, first } );
    BOOST_CHECK_EQUAL( again.IdOf( first ), ids.IdOf( first ) );
    BOOST_CHECK_EQUAL( again.IdOf( second ), ids.IdOf( second ) );
}


BOOST_AUTO_TEST_CASE( AFootprintPathOfSeveralLevelsKeepsEach )
{
    const KIID_PATH path = AltiumFootprintPath( wxS( "\\IXYOWUJE\\BKEQJYHV" ), wxS( "unused" ) );

    BOOST_REQUIRE_EQUAL( path.size(), 2 );
    BOOST_CHECK( path[0] == AltiumIdToKiid( wxS( "IXYOWUJE" ) ) );
    BOOST_CHECK( path[1] == AltiumIdToKiid( wxS( "BKEQJYHV" ) ) );
}


BOOST_AUTO_TEST_CASE( AnAnnotationFileIsReadAsWritten )
{
    ALTIUM_ANNOTATION_ENTRY entry;
    entry.m_logicalDesignator = wxS( "C365" );
    entry.m_unit = 2;
    entry.m_documentName = wxS( "port.SchDoc" );
    entry.m_channelName = wxS( "PORT0" );
    entry.m_uniqueId = wxS( "\\IXYOWUJE\\BKEQJYHV" );
    entry.m_physicalDesignator = wxS( "C60" );

    const std::string text = AltiumAnnotationText( { entry, entry } );

    BOOST_CHECK( text.find( "UniqueID1=\\IXYOWUJE\\BKEQJYHV\r\n" ) != std::string::npos );

    const std::vector<ALTIUM_ANNOTATION_ENTRY> read = ParseAltiumAnnotation( wxString::FromUTF8( text.c_str() ) );

    BOOST_REQUIRE_EQUAL( read.size(), 2 );
    BOOST_CHECK_EQUAL( read[1].m_logicalDesignator, entry.m_logicalDesignator );
    BOOST_CHECK_EQUAL( read[1].m_unit, 2 );
    BOOST_CHECK_EQUAL( read[1].m_channelName, entry.m_channelName );
    BOOST_CHECK_EQUAL( read[1].m_uniqueId, entry.m_uniqueId );
    BOOST_CHECK_EQUAL( read[1].m_physicalDesignator, entry.m_physicalDesignator );
}


BOOST_AUTO_TEST_SUITE_END()
