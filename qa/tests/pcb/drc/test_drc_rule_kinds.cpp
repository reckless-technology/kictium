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

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

#include <drc/drc_item.h>
#include <pcb_utils/board_file_utils.h>
#include <drc/rule_editor/drc_rule_kinds.h>


BOOST_AUTO_TEST_SUITE( DRC_RULE_KINDS_TESTS )


BOOST_AUTO_TEST_CASE( KindNamesAndIdsAreUnique )
{
    std::set<wxString> names;
    std::set<int>      ids;

    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        BOOST_TEST_CONTEXT( kind.GetName() )
        {
            BOOST_CHECK( names.insert( kind.GetName() ).second );
            BOOST_CHECK( ids.insert( (int) kind.m_id ).second );
            BOOST_CHECK( !kind.GetLongName().IsEmpty() );
            BOOST_CHECK( !kind.GetAttributeSummary().IsEmpty() );
            BOOST_CHECK_EQUAL( DRC_RULE_KINDS::Get( kind.m_id ).m_name, kind.m_name );
            BOOST_CHECK( DRC_RULE_KINDS::FindByName( kind.GetName() ) == &kind );
        }
    }

    // The tree order is the enum order, so the tree never needs a sort
    int previous = -1;

    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        BOOST_CHECK_GT( (int) kind.m_id, previous );
        previous = (int) kind.m_id;
    }

    size_t inCategories = 0;

    for( int category = 0; category <= (int) DRC_RULE_CATEGORY::CUSTOM; ++category )
    {
        const std::vector<const DRC_RULE_KIND*> kinds = DRC_RULE_KINDS::InCategory( (DRC_RULE_CATEGORY) category );
        BOOST_CHECK( !kinds.empty() );
        BOOST_CHECK( !DRC_RULE_KINDS::CategoryName( (DRC_RULE_CATEGORY) category ).IsEmpty() );
        inCategories += kinds.size();
    }

    BOOST_CHECK_EQUAL( inCategories, DRC_RULE_KINDS::All().size() );
}


BOOST_AUTO_TEST_CASE( VariantsNameARealKindAndOwnNothing )
{
    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        BOOST_TEST_CONTEXT( kind.GetName() )
        {
            const DRC_RULE_KIND& parent = DRC_RULE_KINDS::Get( kind.m_variantOf );

            BOOST_CHECK( !parent.IsVariant() );

            if( kind.IsVariant() )
            {
                BOOST_CHECK( kind.m_ownedConstraints.empty() );
                BOOST_CHECK( kind.m_category == parent.m_category || kind.m_category == DRC_RULE_CATEGORY::PLANE
                             || kind.m_category == DRC_RULE_CATEGORY::MANUFACTURING );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( EveryConstraintIsOwnedByExactlyOneKind )
{
    for( int constraint = NULL_CONSTRAINT + 1; constraint <= HOLE_ASPECT_RATIO_CONSTRAINT; ++constraint )
    {
        int owners = 0;

        for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
        {
            owners += std::count( kind.m_ownedConstraints.begin(), kind.m_ownedConstraints.end(),
                                  (DRC_CONSTRAINT_T) constraint );
        }

        BOOST_TEST_CONTEXT( "constraint " << constraint )
        {
            BOOST_CHECK_EQUAL( owners, 1 );
            BOOST_CHECK( !DRC_RULE_KINDS::ForConstraint( (DRC_CONSTRAINT_T) constraint ).IsVariant() );
        }
    }

    // What a kind only shares belongs to some other kind
    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        for( DRC_CONSTRAINT_T shared : kind.m_sharedConstraints )
        {
            BOOST_TEST_CONTEXT( kind.GetName() << " shares " << (int) shared )
            {
                BOOST_CHECK( std::find( kind.m_ownedConstraints.begin(), kind.m_ownedConstraints.end(), shared )
                             == kind.m_ownedConstraints.end() );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( EveryPanelTypeBelongsToExactlyOneKind )
{
    for( int panel = 0; panel <= (int) CUSTOM_RULE; ++panel )
    {
        int owners = 0;

        for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
        {
            owners += std::count( kind.m_panelTypes.begin(), kind.m_panelTypes.end(),
                                  (DRC_RULE_EDITOR_CONSTRAINT_NAME) panel );
        }

        BOOST_TEST_CONTEXT( "panel " << panel )
        {
            BOOST_CHECK_EQUAL( owners, 1 );
        }
    }
}


BOOST_AUTO_TEST_CASE( EveryViolationCodeWithASeverityIsInExactlyOneKindOrCheckRow )
{
    std::set<int>              codesWithSeverity;
    std::map<int, std::string> codeNames;

    for( const RC_ITEM& item : DRC_ITEM::GetItemsWithSeverities() )
    {
        if( item.GetErrorCode() != 0 )
        {
            codesWithSeverity.insert( item.GetErrorCode() );
            codeNames[item.GetErrorCode()] = item.GetSettingsKey().ToStdString();
        }
    }

    BOOST_REQUIRE( !codesWithSeverity.empty() );

    for( int code : codesWithSeverity )
    {
        int homes = 0;

        for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
            homes += std::count( kind.m_violationCodes.begin(), kind.m_violationCodes.end(), code );

        for( const DRC_CHECK_ROW& row : DRC_RULE_KINDS::CheckRows() )
            homes += std::count( row.m_violationCodes.begin(), row.m_violationCodes.end(), code );

        BOOST_TEST_CONTEXT( "violation code " << code << " " << codeNames[code] )
        {
            BOOST_CHECK_EQUAL( homes, 1 );
            BOOST_CHECK( ( DRC_RULE_KINDS::ForViolationCode( code ) != nullptr )
                         != ( DRC_RULE_KINDS::CheckRowForViolationCode( code ) != nullptr ) );
        }
    }

    // Nothing in the catalog names a code that does not exist
    auto isKnown = [&]( int aCode )
    {
        return aCode >= DRCE_FIRST && aCode <= DRCE_LAST;
    };

    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        for( int code : kind.m_violationCodes )
            BOOST_CHECK_MESSAGE( isKnown( code ), kind.GetName() << " names unknown code " << code );
    }

    for( const DRC_CHECK_ROW& row : DRC_RULE_KINDS::CheckRows() )
    {
        for( int code : row.m_violationCodes )
            BOOST_CHECK_MESSAGE( isKnown( code ), row.GetName() << " names unknown code " << code );
    }
}


namespace
{

/// The quoted names in a source file that match a pattern's first group
std::set<std::string> namesIn( const std::filesystem::path& aFile, const std::regex& aPattern )
{
    std::set<std::string> names;
    std::ifstream         stream( aFile );
    std::stringstream     text;
    text << stream.rdbuf();

    const std::string content = text.str();

    for( std::sregex_iterator it( content.begin(), content.end(), aPattern ), end; it != end; ++it )
        names.insert( ( *it )[1].str() );

    return names;
}

} // namespace


BOOST_AUTO_TEST_CASE( AltiumImporterAndExporterKindsAreInTheCatalog )
{
    const std::filesystem::path root = std::filesystem::path( KI_TEST::GetPcbnewTestDataDir() ) / ".." / ".." / "..";
    const std::filesystem::path importer = root / "pcb" / "pcb_io" / "altium" / "altium_design_rules.cpp";
    // The exporter's RULE_RECORDS, with its kindNumber table, is in the rule records' header since #867
    const std::filesystem::path exporter = root / "pcb" / "pcb_io" / "altium" / "altium_pcb_rule_records.h";

    if( !std::filesystem::exists( importer ) || !std::filesystem::exists( exporter ) )
    {
        BOOST_WARN_MESSAGE( false, "The Altium sources are not beside the test data; the kind names are not compared" );
        return;
    }

    // `kind == wxT( "Clearance" )` in translate(), and `{ "Clearance", 0 }` in the exporter's kindNumber table
    std::set<std::string> names = namesIn( importer, std::regex( "kind == wxT\\( \"([A-Za-z]+)\" \\)" ) );
    std::set<std::string> exported = namesIn( exporter, std::regex( "\\{ \"([A-Za-z]+)\", [0-9]+ \\}" ) );

    BOOST_CHECK_GT( names.size(), 15u );
    BOOST_CHECK_GT( exported.size(), 10u );

    names.insert( exported.begin(), exported.end() );

    const std::vector<wxString>& unsupported = DRC_RULE_KINDS::UnsupportedAltiumRecordNames();

    for( const std::string& name : names )
    {
        wxString record = wxString::FromUTF8( name );

        BOOST_TEST_CONTEXT( name )
        {
            bool isKind = DRC_RULE_KINDS::FindByAltiumRecordName( record ) != nullptr;
            bool isListedAsUnsupported =
                    std::find( unsupported.begin(), unsupported.end(), record ) != unsupported.end();

            BOOST_CHECK_MESSAGE( isKind != isListedAsUnsupported,
                                 name << " is in the catalog or in the unsupported list, and in one only" );
        }
    }

    // A record name belongs to one kind
    std::set<wxString> seen;

    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        if( wxString( kind.m_altiumRecordName ).IsEmpty() )
            continue;

        BOOST_CHECK_MESSAGE( seen.insert( kind.m_altiumRecordName ).second, kind.GetName() );
    }
}


BOOST_AUTO_TEST_CASE( ViolationClassTextAndRuleNameStem )
{
    const DRC_RULE_KIND* clearance = DRC_RULE_KINDS::FindByName( wxS( "Clearance" ) );
    const DRC_RULE_KIND* viaStyle = DRC_RULE_KINDS::FindByName( wxS( "Routing Via Style" ) );
    const DRC_RULE_KIND* shortCircuit = DRC_RULE_KINDS::FindByName( wxS( "Short-Circuit" ) );

    BOOST_REQUIRE( clearance && viaStyle && shortCircuit );

    BOOST_CHECK_EQUAL( DRC_RULE_KINDS::ViolationClassText( *clearance ), wxS( "Clearance Constraint Violation" ) );
    BOOST_CHECK_EQUAL( DRC_RULE_KINDS::RuleNameStem( *viaStyle ), wxS( "RoutingViaStyle" ) );
    BOOST_CHECK_EQUAL( DRC_RULE_KINDS::RuleNameStem( *shortCircuit ), wxS( "ShortCircuit" ) );

    BOOST_CHECK( DRC_RULE_KINDS::ForViolationCode( DRCE_CLEARANCE ) == clearance );
    BOOST_CHECK( DRC_RULE_KINDS::ForViolationCode( DRCE_SHORTING_ITEMS ) == shortCircuit );
    BOOST_CHECK( DRC_RULE_KINDS::ForViolationCode( DRCE_MISSING_FOOTPRINT ) == nullptr );
    BOOST_CHECK( DRC_RULE_KINDS::CheckRowForViolationCode( DRCE_MISSING_FOOTPRINT ) != nullptr );
}


BOOST_AUTO_TEST_SUITE_END()
