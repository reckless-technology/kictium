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


/**
 * @file test_annotate_ranges.cpp
 * The designator ranges of repeated sheets (#1363). The design is a root sheet with two resistors and a knob sheet used
 * three times, each copy with two resistors, a capacitor ("C") and an LED sheet of three resistors below it. The pages
 * are: root 1, knobs 2, 4 and 6, their LED sheets 3, 5 and 7.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include "eeschema_test_utils.h"

#include <refdes_tracker.h>
#include <sch_annotation_plan.h>
#include <sch_reference_list.h>
#include <sch_screen.h>
#include <sch_sheet_path.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <schematic_settings.h>
#include <wildcards_and_files_ext.h>

#include <algorithm>
#include <map>


namespace
{
class ANNOTATE_RANGES_FIXTURE : public KI_TEST::SCHEMATIC_TEST_FIXTURE
{
public:
    ANNOTATE_RANGES_FIXTURE()
    {
        LoadSchematic( wxFileName( wxString( KI_TEST::GetEeschemaTestDataDir() )
                                   + wxS( "annotate_ranges/annotate_ranges." )
                                   + FILEEXT::KiCadSchematicFileExtension ) );
        BOOST_REQUIRE_EQUAL( m_schematic->Hierarchy().size(), 7u );
    }

    /// The instance path of the sheet with this page number
    KIID_PATH Page( int aPage )
    {
        for( const SCH_SHEET_PATH& path : m_schematic->Hierarchy() )
        {
            if( path.GetPageNumberAsInt() == aPage )
                return path.Path();
        }

        BOOST_FAIL( "no such page" );
        return KIID_PATH();
    }

    /// Both sheets of each knob start where that knob does; 0 gives a knob no start
    static void Knobs( SCH_ANNOTATE_OPTIONS& aOptions, ANNOTATE_RANGES_FIXTURE& aFixture, int aFirst, int aSecond,
                       int aThird )
    {
        const int starts[] = { aFirst, aSecond, aThird };

        for( int knob = 0; knob < 3; ++knob )
        {
            if( starts[knob] == 0 )
                continue;

            aOptions.m_sheetStartIndexes[aFixture.Page( 2 * knob + 2 )] = starts[knob];
            aOptions.m_sheetStartIndexes[aFixture.Page( 2 * knob + 3 )] = starts[knob];
        }
    }

    /// Every designator, the sheets in page order and on a sheet from left to right: "R1 R2 | R3 R4 C1 | ..."
    std::string Designators( const std::vector<SCH_ANNOTATION_CHANGE>& aChanges = {} )
    {
        std::map<int, std::vector<std::pair<int, wxString>>> pages;

        for( const SCH_SHEET_PATH& path : m_schematic->Hierarchy() )
        {
            for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
            {
                SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );
                wxString    designator = symbol->GetRef( &path );

                for( const SCH_ANNOTATION_CHANGE& change : aChanges )
                {
                    if( change.m_symbolId == symbol->m_Uuid && change.m_sheetPath == path.Path() )
                        designator = change.m_proposedDesignator;
                }

                pages[path.GetPageNumberAsInt()].emplace_back( symbol->GetPosition().x, designator );
            }
        }

        std::string text;

        for( auto& [page, symbols] : pages )
        {
            std::sort( symbols.begin(), symbols.end() );
            text += text.empty() ? "" : " |";

            for( const auto& [x, designator] : symbols )
                text += ( text.empty() ? "" : " " ) + designator.ToStdString();
        }

        return text;
    }

    std::string Planned( const SCH_ANNOTATE_OPTIONS& aOptions )
    {
        return Designators( PlanAnnotation( *m_schematic, aOptions ) );
    }

    /// Annotate as placing a symbol does: AnnotateReferences(), given no options
    std::string AnnotatedAsPlacingDoes()
    {
        SCH_SHEET_LIST     sheets = m_schematic->Hierarchy();
        SCH_REFERENCE_LIST references;

        m_schematic->SetSheetNumberAndCount();
        sheets.GetSymbols( references, SYMBOL_FILTER_NON_POWER );
        AnnotateReferences( references, SCH_MULTI_UNIT_REFERENCE_MAP(), *m_schematic, ANNOTATE_ALL, SORT_BY_Y_POSITION,
                            INCREMENTAL_BY_REF, 0, false );

        return Designators();
    }
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( AnnotateDesignatorRanges, ANNOTATE_RANGES_FIXTURE )


// The proof that a design without starts is numbered as before: these are the numbers of the code before ranges
BOOST_AUTO_TEST_CASE( ADesignWithoutStartsNumbersAsBefore )
{
    for( ANNOTATE_ORDER_T order :
         { SORT_BY_Y_POSITION, SORT_BY_X_POSITION, SORT_BY_Y_POSITION_UP, SORT_BY_X_POSITION_UP } )
    {
        SCH_ANNOTATE_OPTIONS options;
        options.m_order = order;

        BOOST_CHECK_EQUAL( Planned( options ), "R1 R2 | R3 R4 C1 | R5 R6 R7 | R8 R9 C2 | R10 R11 R12 | R13 R14 C3"
                                               " | R15 R16 R17" );

        options.m_startIndex = 10;
        BOOST_CHECK_EQUAL( Planned( options ), "R10 R11 | R12 R13 C10 | R14 R15 R16 | R17 R18 C11 | R19 R20 R21"
                                               " | R22 R23 C12 | R24 R25 R26" );

        options.m_numbering = SHEET_NUMBER_X_100;
        BOOST_CHECK_EQUAL( Planned( options ), "R101 R102 | R201 R202 C201 | R301 R302 R303 | R401 R402 C401"
                                               " | R501 R502 R503 | R601 R602 C601 | R701 R702 R703" );

        options.m_numbering = SHEET_NUMBER_X_1000;
        BOOST_CHECK_EQUAL( Planned( options ), "R1001 R1002 | R2001 R2002 C2001 | R3001 R3002 R3003"
                                               " | R4001 R4002 C4001 | R5001 R5002 R5003 | R6001 R6002 C6001"
                                               " | R7001 R7002 R7003" );
    }

    BOOST_CHECK_EQUAL( AnnotatedAsPlacingDoes(), "R1 R2 | R3 R4 C1 | R5 R6 R7 | R8 R9 C2 | R10 R11 R12 | R13 R14 C3"
                                                 " | R15 R16 R17" );
}


BOOST_AUTO_TEST_CASE( EachCopyNumbersInItsOwnRange )
{
    SCH_ANNOTATE_OPTIONS options;
    Knobs( options, *this, 101, 201, 301 );

    BOOST_CHECK_EQUAL( Planned( options ), "R1 R2 | R101 R102 C101 | R103 R104 R105 | R201 R202 C201"
                                           " | R203 R204 R205 | R301 R302 C301 | R303 R304 R305" );
}


// Ranges [2,11], [12,21] and, as wide as the gap before it, [22,31]: the root sheet has R1 and then R32
BOOST_AUTO_TEST_CASE( ASheetWithoutAStartSkipsTheRanges )
{
    SCH_ANNOTATE_OPTIONS options;
    Knobs( options, *this, 2, 12, 22 );

    BOOST_CHECK_EQUAL( Planned( options ), "R1 R32 | R2 R3 C2 | R4 R5 R6 | R12 R13 C12 | R14 R15 R16"
                                           " | R22 R23 C22 | R24 R25 R26" );
}


// A single start keeps others out of a hundred numbers
BOOST_AUTO_TEST_CASE( ASingleStartIsAHundredWide )
{
    SCH_ANNOTATE_OPTIONS options;
    Knobs( options, *this, 1, 0, 0 );

    BOOST_CHECK_EQUAL( Planned( options ), "R101 R102 | R1 R2 C1 | R3 R4 R5 | R103 R104 C101 | R105 R106 R107"
                                           " | R108 R109 C102 | R110 R111 R112" );
}


// The highest range is as wide as its own parts where the gap before it is smaller: [1,2], then five for knob 3
BOOST_AUTO_TEST_CASE( TheHighestRangeIsAsWideAsItNeeds )
{
    SCH_ANNOTATE_OPTIONS options;
    options.m_sheetStartIndexes[Page( 1 )] = 1;
    Knobs( options, *this, 0, 0, 3 );

    // knob 3 has [3,7] to itself, and knobs 1 and 2 go on above it
    BOOST_CHECK_EQUAL( Planned( options ), "R1 R2 | R8 R9 C8 | R10 R11 R12 | R13 R14 C9 | R15 R16 R17"
                                           " | R3 R4 C3 | R5 R6 R7" );
}


// Knob 1 has [101,103] and five resistors: the two which do not fit stay R?, and go nowhere else
BOOST_AUTO_TEST_CASE( PartsWhichDoNotFitAreLeftUnannotated )
{
    SCH_ANNOTATE_OPTIONS options;
    options.m_sheetStartIndexes[Page( 1 )] = 1;
    Knobs( options, *this, 101, 104, 201 );

    BOOST_CHECK_EQUAL( Planned( options ), "R1 R2 | R101 R102 C101 | R103 R? R? | R104 R105 C104 | R106 R107 R108"
                                           " | R201 R202 C201 | R203 R204 R205" );
}


// The same start on two knobs: nothing is proposed
BOOST_AUTO_TEST_CASE( EqualStartsOfUnrelatedSheetsChangeNothing )
{
    SCH_ANNOTATE_OPTIONS options;
    Knobs( options, *this, 101, 101, 201 );

    BOOST_CHECK( PlanAnnotation( *m_schematic, options ).empty() );
}


// Placing and pasting give no options, and honor the project's starts
BOOST_AUTO_TEST_CASE( PlacingHonorsTheStartsOfTheProject )
{
    SCH_ANNOTATE_OPTIONS options;
    Knobs( options, *this, 101, 201, 301 );
    m_schematic->Settings().m_AnnotateSheetStartIndexes = SheetStartIndexesForProject( options.m_sheetStartIndexes );

    BOOST_CHECK_EQUAL( AnnotatedAsPlacingDoes(), "R1 R2 | R101 R102 C101 | R103 R104 R105 | R201 R202 C201"
                                                 " | R203 R204 R205 | R301 R302 C301 | R303 R304 R305" );
}


// What does not fit is named: the prefix, the count and the sheet where the parts are
BOOST_AUTO_TEST_CASE( AProblemNamesTheSheetsThePrefixAndTheCount )
{
    SCH_ANNOTATE_OPTIONS           options;
    std::vector<SCH_RANGE_PROBLEM> problems;

    options.m_sheetStartIndexes[Page( 1 )] = 1;
    Knobs( options, *this, 101, 104, 201 );
    PlanAnnotation( *m_schematic, options, &problems );

    BOOST_REQUIRE_EQUAL( problems.size(), 1u );
    BOOST_CHECK( problems[0].m_kind == SCH_RANGE_PROBLEM::KIND::DOES_NOT_FIT );
    BOOST_CHECK( problems[0].IsBlocking() );
    BOOST_CHECK_EQUAL( problems[0].m_prefix, "R" );
    BOOST_CHECK_EQUAL( problems[0].m_count, 2 );
    BOOST_CHECK_EQUAL( problems[0].m_first, 101 );
    BOOST_CHECK_EQUAL( problems[0].m_last, 103 );
    BOOST_CHECK_EQUAL( problems[0].m_sheets.size(), 1u );
}


// With reuse off, numbers used before fill the range, and the problem says so
BOOST_AUTO_TEST_CASE( RetiredNumbersFillARange )
{
    BOOST_REQUIRE( m_schematic->Settings().m_refDesTracker );
    m_schematic->Settings().m_refDesTracker->SetReuseRefDes( false );
    m_schematic->Settings().m_refDesTracker->Insert( "R101" );

    SCH_ANNOTATE_OPTIONS           options;
    std::vector<SCH_RANGE_PROBLEM> problems;

    Knobs( options, *this, 101, 106, 201 );
    PlanAnnotation( *m_schematic, options, &problems );

    BOOST_REQUIRE_EQUAL( problems.size(), 1u );
    BOOST_CHECK_EQUAL( problems[0].m_count, 1 );
    BOOST_CHECK_EQUAL( problems[0].m_retired, 1 );
}


BOOST_AUTO_TEST_CASE( ADesignatorOutsideItsRangeIsListedAndDoesNotBlock )
{
    SCH_SHEET_PATH knob;

    for( const SCH_SHEET_PATH& path : m_schematic->Hierarchy() )
    {
        if( path.Path() == Page( 2 ) )
            knob = path;
    }

    for( SCH_ITEM* item : knob.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
    {
        SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

        if( symbol->GetRef( &knob ) == wxS( "C?" ) )
            symbol->SetRef( &knob, wxS( "C50" ) );
    }

    SCH_ANNOTATE_OPTIONS           options;
    std::vector<SCH_RANGE_PROBLEM> problems;

    Knobs( options, *this, 101, 201, 301 );
    BOOST_CHECK( !PlanAnnotation( *m_schematic, options, &problems ).empty() );

    BOOST_REQUIRE_EQUAL( problems.size(), 1u );
    BOOST_CHECK( problems[0].m_kind == SCH_RANGE_PROBLEM::KIND::OUTSIDE_RANGE );
    BOOST_CHECK( !problems[0].IsBlocking() );
    BOOST_REQUIRE_EQUAL( problems[0].m_designators.size(), 1u );
    BOOST_CHECK_EQUAL( problems[0].m_designators[0], "C50" );
}


BOOST_AUTO_TEST_CASE( TwoSheetsOnOnePageNumberAreWarnedOf )
{
    for( SCH_SHEET_PATH path : m_schematic->Hierarchy() )
    {
        if( path.Path() == Page( 4 ) )
        {
            path.SetPageNumber( wxS( "2" ) );
            break;
        }
    }

    SCH_ANNOTATE_OPTIONS           options;
    std::vector<SCH_RANGE_PROBLEM> problems;

    options.m_numbering = SHEET_NUMBER_X_100;
    PlanAnnotation( *m_schematic, options, &problems );

    BOOST_REQUIRE( !problems.empty() );
    BOOST_CHECK( problems[0].m_kind == SCH_RANGE_PROBLEM::KIND::SHARED_PAGE );
    BOOST_CHECK( !problems[0].IsBlocking() );
    BOOST_CHECK( RangeProblemText( *m_schematic, problems[0] ).Contains( wxS( "Give Each Copy a Start" ) ) );
}


// Five resistors a knob: starts a hundred apart above the root sheet's two
BOOST_AUTO_TEST_CASE( EachCopyIsGivenAStart )
{
    SCH_ANNOTATE_OPTIONS expected;
    Knobs( expected, *this, 101, 201, 301 );

    const SCH_MODULE_STARTS proposal = ProposeModuleStarts( *m_schematic, SCH_ANNOTATE_OPTIONS() );

    BOOST_CHECK( proposal.m_refusal.IsEmpty() );
    BOOST_CHECK( !proposal.m_isReplacing );
    BOOST_CHECK( proposal.m_starts == expected.m_sheetStartIndexes );
}


BOOST_AUTO_TEST_CASE( StartsWhichCopiesHaveStay )
{
    SCH_ANNOTATE_OPTIONS options;
    SCH_ANNOTATE_OPTIONS expected;

    Knobs( options, *this, 501, 701, 0 );
    Knobs( expected, *this, 501, 701, 801 );

    const SCH_MODULE_STARTS proposal = ProposeModuleStarts( *m_schematic, options );

    BOOST_CHECK( !proposal.m_isReplacing );
    BOOST_CHECK( proposal.m_starts == expected.m_sheetStartIndexes );
}


BOOST_AUTO_TEST_CASE( StartsWhichCannotStayAreAllReplaced )
{
    SCH_ANNOTATE_OPTIONS options;
    SCH_ANNOTATE_OPTIONS expected;

    Knobs( options, *this, 101, 103, 0 );
    Knobs( expected, *this, 101, 201, 301 );

    const SCH_MODULE_STARTS proposal = ProposeModuleStarts( *m_schematic, options );

    BOOST_CHECK( proposal.m_isReplacing );
    BOOST_CHECK( proposal.m_starts == expected.m_sheetStartIndexes );
}


BOOST_AUTO_TEST_CASE( ReusedSheetSuffixesHaveNoStartsToGive )
{
    m_schematic->Settings().m_AnnotateReusedSheetSuffixes = true;

    BOOST_CHECK( !ProposeModuleStarts( *m_schematic, SCH_ANNOTATE_OPTIONS() ).m_refusal.IsEmpty() );
}


// The third knob as a new copy of the other two: it takes 301, and its sheet below it too
BOOST_AUTO_TEST_CASE( ANewCopyTakesTheNextStart )
{
    SCH_ANNOTATE_OPTIONS options;
    SCH_ANNOTATE_OPTIONS expected;

    Knobs( options, *this, 101, 201, 0 );
    Knobs( expected, *this, 101, 201, 301 );
    m_schematic->Settings().m_AnnotateSheetStartIndexes = SheetStartIndexesForProject( options.m_sheetStartIndexes );

    std::vector<SCH_SHEET_PATH> added;

    for( const SCH_SHEET_PATH& path : m_schematic->Hierarchy() )
    {
        if( path.Path() == Page( 6 ) || path.Path() == Page( 7 ) )
            added.push_back( path );
    }

    BOOST_CHECK( GiveNewCopiesStarts( *m_schematic, added ) );
    BOOST_CHECK( ProjectSheetStartIndexes( *m_schematic ) == expected.m_sheetStartIndexes );
}


// Knob 3 starts at 3, two above the root sheet, and needs five: with R4 retired it reaches 8, and the others keep out
// up to there
BOOST_AUTO_TEST_CASE( TheHighestRangeStepsOverRetiredNumbers )
{
    BOOST_REQUIRE( m_schematic->Settings().m_refDesTracker );
    m_schematic->Settings().m_refDesTracker->SetReuseRefDes( false );
    m_schematic->Settings().m_refDesTracker->Insert( "R4" );

    SCH_ANNOTATE_OPTIONS options;
    options.m_sheetStartIndexes[Page( 1 )] = 1;
    Knobs( options, *this, 0, 0, 3 );

    BOOST_CHECK_EQUAL( Planned( options ), "R1 R2 | R9 R10 C9 | R11 R12 R13 | R14 R15 C10 | R16 R17 R18"
                                           " | R3 R5 C3 | R6 R7 R8" );
}


BOOST_AUTO_TEST_CASE( ManyProblemsAreCutShortAndTheBlockingOnesComeFirst )
{
    SCH_RANGE_PROBLEM warning;
    warning.m_kind = SCH_RANGE_PROBLEM::KIND::SHARED_PAGE;
    warning.m_prefix = wxS( "R" );

    SCH_RANGE_PROBLEM blocking;
    blocking.m_kind = SCH_RANGE_PROBLEM::KIND::SAME_START;
    blocking.m_first = 101;

    std::vector<SCH_RANGE_PROBLEM> problems( 7, warning );
    problems.push_back( blocking );

    const wxArrayString lines = wxSplit( RangeProblemsText( *m_schematic, problems ), '\n', '\0' );

    BOOST_REQUIRE_EQUAL( lines.size(), 6u );
    BOOST_CHECK_EQUAL( lines[0], RangeProblemText( *m_schematic, blocking ) );
    BOOST_CHECK_EQUAL( lines[5], "and 3 more" );
}


// A preview which is not accepted uses up no number (#1364)
BOOST_AUTO_TEST_CASE( APreviewUsesUpNoNumber )
{
    BOOST_REQUIRE( m_schematic->Settings().m_refDesTracker );
    m_schematic->Settings().m_refDesTracker->SetReuseRefDes( false );

    const std::string first = Planned( SCH_ANNOTATE_OPTIONS() );

    BOOST_CHECK_EQUAL( Planned( SCH_ANNOTATE_OPTIONS() ), first );
}


// An accepted one does: with reuse off, the numbers stay used after a reset (#1364)
BOOST_AUTO_TEST_CASE( AnAcceptedProposalUsesUpItsNumbers )
{
    BOOST_REQUIRE( m_schematic->Settings().m_refDesTracker );
    m_schematic->Settings().m_refDesTracker->SetReuseRefDes( false );

    ApplyAnnotationChanges( *m_schematic, PlanAnnotation( *m_schematic, SCH_ANNOTATE_OPTIONS() ), nullptr, nullptr );
    ApplyAnnotationChanges( *m_schematic, PlanResetAll( *m_schematic, SCH_ANNOTATE_OPTIONS() ), nullptr, nullptr );

    BOOST_CHECK( m_schematic->Settings().m_refDesTracker->Contains( "R1" ) );
    BOOST_CHECK( Planned( SCH_ANNOTATE_OPTIONS() ).starts_with( "R18 R19 | R20 R21 C4" ) );
}


BOOST_AUTO_TEST_SUITE_END()
