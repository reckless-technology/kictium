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


BOOST_AUTO_TEST_SUITE_END()
