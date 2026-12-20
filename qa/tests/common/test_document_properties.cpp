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

#include <base_units.h>
#include <widgets/document_properties.h>

#include <wx/string.h>

// The Properties panel finds a document row by its key, so every key in one set must be unique (#806). The row sets the
// editors build are checked in their own suites: PcbDocumentProperties, PourFillProperties and SchDocumentProperties.

namespace
{
DOCUMENT_PROPERTY infoRow( const wxString& aKey )
{
    return DOCUMENT_PROPERTY::Info( wxS( "General" ), aKey, aKey,
                                    []()
                                    {
                                        return wxString();
                                    } );
}
} // namespace


BOOST_AUTO_TEST_SUITE( DocumentProperties )


BOOST_AUTO_TEST_CASE( UniqueKeysReportNoDuplicate )
{
    BOOST_CHECK( FirstDuplicateDocumentKey( {} ).IsEmpty() );
    BOOST_CHECK( FirstDuplicateDocumentKey( { infoRow( wxS( "units" ) ) } ).IsEmpty() );
    BOOST_CHECK( FirstDuplicateDocumentKey(
                         { infoRow( wxS( "units" ) ), infoRow( wxS( "grid" ) ), infoRow( wxS( "Units" ) ) } )
                         .IsEmpty() );
}


BOOST_AUTO_TEST_CASE( TheFirstKeyUsedTwiceIsReported )
{
    BOOST_CHECK_EQUAL( FirstDuplicateDocumentKey(
                               { infoRow( wxS( "units" ) ), infoRow( wxS( "grid" ) ), infoRow( wxS( "units" ) ) } ),
                       wxS( "units" ) );

    // Two duplicates: the one whose second use comes first
    BOOST_CHECK_EQUAL( FirstDuplicateDocumentKey( { infoRow( wxS( "a" ) ), infoRow( wxS( "b" ) ), infoRow( wxS( "b" ) ),
                                                    infoRow( wxS( "a" ) ) } ),
                       wxS( "b" ) );
}


// A LENGTH row reads what is typed as a length in the user's units, a unit after the number overriding them (#879)
BOOST_AUTO_TEST_CASE( ALengthIsReadInTheUsersUnitsOrTheUnitTyped )
{
    auto read = []( EDA_UNITS aUnits, const wxString& aText )
    {
        return DocumentLengthFromString( pcbIUScale, aUnits, aText );
    };

    BOOST_CHECK( read( EDA_UNITS::MM, wxS( "1.5" ) ) == 1500000LL );
    BOOST_CHECK( read( EDA_UNITS::MM, wxS( "  2 " ) ) == 2000000LL );
    BOOST_CHECK( read( EDA_UNITS::MM, wxS( "-0.25" ) ) == -250000LL );
    BOOST_CHECK( read( EDA_UNITS::MM, wxS( "+3" ) ) == 3000000LL );
    BOOST_CHECK( read( EDA_UNITS::MILS, wxS( "10" ) ) == 254000LL );
    BOOST_CHECK( read( EDA_UNITS::MM, wxS( "10mil" ) ) == 254000LL );
    BOOST_CHECK( read( EDA_UNITS::MILS, wxS( "1 mm" ) ) == 1000000LL );
    BOOST_CHECK( read( EDA_UNITS::MM, wxS( "0" ) ) == 0LL );

    // The largest a row can store, an int's range of nanometers, about 2.1 m either way
    BOOST_CHECK( read( EDA_UNITS::MM, wxS( "2000" ) ) == 2000000000LL );
    BOOST_CHECK( read( EDA_UNITS::MM, wxS( "-2000" ) ) == -2000000000LL );
}


// A text that starts with no number is no length: it used to read as 0 and set the length to 0 (#879)
BOOST_AUTO_TEST_CASE( ATextWithNoNumberIsNoLength )
{
    for( const wxString& text :
         { wxString( wxS( "abc" ) ), wxString( wxS( "x5" ) ), wxString( wxEmptyString ), wxString( wxS( "   " ) ),
           wxString( wxS( "mm" ) ), wxString( wxS( "-" ) ), wxString( wxS( "." ) ), wxString( wxS( "+-." ) ) } )
    {
        BOOST_TEST_CONTEXT( "'" << text << "'" )
        {
            BOOST_CHECK( !DocumentLengthFromString( pcbIUScale, EDA_UNITS::MM, text ) );
        }
    }
}


// Outside an int's range, where every LENGTH row stores its value, a length is refused as the board editor's own
// fields refuse it, rather than clamped (#879)
BOOST_AUTO_TEST_CASE( ALengthARowCannotStoreIsRefused )
{
    BOOST_CHECK( !DocumentLengthFromString( pcbIUScale, EDA_UNITS::MM, wxS( "3000" ) ) );
    BOOST_CHECK( !DocumentLengthFromString( pcbIUScale, EDA_UNITS::MM, wxS( "-3000" ) ) );
    BOOST_CHECK( !DocumentLengthFromString( pcbIUScale, EDA_UNITS::MILS, wxS( "100000" ) ) );
    BOOST_CHECK( DocumentLengthFromString( pcbIUScale, EDA_UNITS::MILS, wxS( "80000" ) ) == 2032000000LL );
}


BOOST_AUTO_TEST_CASE( TheTextFactoryMakesAnEditableTextRow )
{
    wxString          value = wxS( "first" );
    DOCUMENT_PROPERTY row = DOCUMENT_PROPERTY::Text(
            wxS( "Group" ), wxS( "key" ), wxS( "Label" ),
            [&value]()
            {
                return value;
            },
            [&value]( const wxString& aValue )
            {
                value = aValue;
            } );

    BOOST_CHECK( row.kind == DOCUMENT_PROPERTY::KIND::TEXT );
    BOOST_CHECK( row.group == wxS( "Group" ) && row.key == wxS( "key" ) && row.label == wxS( "Label" ) );
    BOOST_CHECK( !row.IsReadOnly() );
    BOOST_CHECK( row.getText() == wxS( "first" ) );
    row.setText( wxS( "second" ) );
    BOOST_CHECK( value == wxS( "second" ) );
}


BOOST_AUTO_TEST_SUITE_END()
