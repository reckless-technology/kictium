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

#include <build_version.h>
#include <i18n_utility.h>

#include <wx/intl.h>
#include <wx/regex.h>
#include <wx/string.h>


BOOST_AUTO_TEST_SUITE( ProductName )


BOOST_AUTO_TEST_CASE( NameIsKictium )
{
    BOOST_CHECK_EQUAL( GetProductName(), wxString( wxS( "Kictium" ) ) );
}


BOOST_AUTO_TEST_CASE( TokenIsReplacedWhereverItStands )
{
    const wxString name = GetProductName();

    BOOST_CHECK_EQUAL( SubstituteProductName( wxS( "{product}" ) ), name );
    BOOST_CHECK_EQUAL( SubstituteProductName( wxS( "{product} Schematic Editor" ) ),
                       name + wxS( " Schematic Editor" ) );
    BOOST_CHECK_EQUAL( SubstituteProductName( wxS( "Welcome to {product} %s" ) ),
                       wxS( "Welcome to " ) + name + wxS( " %s" ) );
    BOOST_CHECK_EQUAL( SubstituteProductName( wxS( "{product} and {product}" ) ), name + wxS( " and " ) + name );
    BOOST_CHECK_EQUAL( SubstituteProductName( wxS( "No token here, not even KiCad" ) ),
                       wxString( wxS( "No token here, not even KiCad" ) ) );
}


BOOST_AUTO_TEST_CASE( TranslationMacroSubstitutes )
{
    // No translation catalog is loaded in the tests, so the macro returns the English text, with the name put in.
    BOOST_CHECK_EQUAL( _PRODUCT( "About {product}" ), wxS( "About " ) + GetProductName() );
}


BOOST_AUTO_TEST_CASE( BaseVersionIsNeverTheProductVersion )
{
    // The KiCad base version is the one in KiCadVersion.cmake whatever the option and whatever git tags exist.
    BOOST_CHECK( GetBaseVersion().StartsWith( GetMajorMinorPatchVersion() ) );
    BOOST_CHECK( !GetBaseVersion().StartsWith( wxS( "v" ) ) );
    BOOST_CHECK( GetBuildVersion().StartsWith( GetBaseVersion() ) );
    BOOST_CHECK( GetSemanticVersion().StartsWith( GetMajorMinorVersion() ) );
}


BOOST_AUTO_TEST_CASE( ProductVersionIsKictiums )
{
    wxRegEx format( wxS( "^[0-9]+\\.[0-9]+\\.[0-9]+(-untagged|-unknown)?$" ) );
    BOOST_REQUIRE( format.IsValid() );

    BOOST_CHECK_MESSAGE( format.Matches( GetKictiumVersion() ), GetKictiumVersion() );
    BOOST_CHECK( GetKictiumVersion().StartsWith( GetKictiumMajorMinorVersion() + wxS( "." ) ) );
    BOOST_CHECK_EQUAL( GetProductMajorMinorVersion(), GetKictiumMajorMinorVersion() );
    BOOST_CHECK_EQUAL( GetKictiumVersionFull(), wxS( "Kictium " ) + GetKictiumVersion() + wxS( " (based on KiCad " )
                                                        + GetBaseVersion() + wxS( ")" ) );
    BOOST_CHECK_EQUAL( GetProductBuildVersion(), GetKictiumVersionFull() );
    BOOST_CHECK_NE( GetProductMajorMinorVersion(), GetMajorMinorVersion() );
}


BOOST_AUTO_TEST_CASE( BugTrackerIsKictiums )
{
    BOOST_CHECK_EQUAL( GetBugTrackerUrl(), wxString( wxS( "https://github.com/reckless-technology/kictium/issues" ) ) );
    BOOST_CHECK_EQUAL( GetBugReportUrl( wxS( "a%20b" ) ),
                       wxString( wxS( "https://github.com/reckless-technology/kictium/issues/new?body=a%20b" ) ) );
    BOOST_CHECK( GetBugReportUrl( wxEmptyString ).StartsWith( GetBugTrackerUrl() + wxS( "/new?body=" ) ) );
}


BOOST_AUTO_TEST_CASE( BugReportBodyCarriesBothVersions )
{
    // The text that fills a bug report names the build; a Kictium build names its own and the KiCad base version.
    const wxString report = GetVersionInfoData( wxS( "Test" ), false, true );

    BOOST_CHECK_MESSAGE( report.Contains( GetBaseVersion() ), report );
    BOOST_CHECK_MESSAGE( report.Contains( wxS( "Kictium " ) + GetKictiumVersion() ), report );
}


BOOST_AUTO_TEST_CASE( GeneratorTextNamesTheProductAndKeepsTheKiCadToken )
{
    // What an exported file says about the program that wrote it, and a tool that looks for "KiCad" still finds.
    BOOST_CHECK( GetGeneratorText().StartsWith( GetProductName() + wxS( " " ) ) );
    BOOST_CHECK_EQUAL( GetGeneratorText(), GetProductName() + wxS( " " ) + GetGeneratorVersion() );
    BOOST_CHECK( GetGeneratorText().Contains( wxS( "KiCad" ) ) );
    BOOST_CHECK( GetProductNameWithBase().Contains( wxS( "KiCad" ) ) );
    BOOST_CHECK( GetProductNameWithBase().StartsWith( GetProductName() ) );

    BOOST_CHECK_EQUAL( GetGeneratorText(), GetKictiumVersionFull() );
    BOOST_CHECK_EQUAL( GetGeneratorVersion(),
                       GetKictiumVersion() + wxS( " (based on KiCad " ) + GetBaseVersion() + wxS( ")" ) );
    BOOST_CHECK_EQUAL( GetProductNameWithBase(), wxString( wxS( "Kictium (based on KiCad)" ) ) );

    // The characters a Gerber attribute or a comment cannot carry.
    for( const wxString& text : { GetGeneratorVersion(), GetGeneratorText() } )
    {
        BOOST_CHECK( !text.Contains( wxS( "," ) ) );
        BOOST_CHECK( !text.Contains( wxS( "*" ) ) );
        BOOST_CHECK( !text.Contains( wxS( "%" ) ) );
        BOOST_CHECK( !text.Contains( wxS( "\"" ) ) );
    }
}


BOOST_AUTO_TEST_SUITE_END()
