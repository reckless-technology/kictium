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

#include <pcbnew_utils/board_test_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <map>

#include <board.h>
#include <board_commit.h>
#include <board_positional_reannotate.h>
#include <footprint.h>
#include <tool/tool_manager.h>
#include <wx/datetime.h>
#include <wx/ffile.h>
#include <wx/filename.h>

namespace
{
const int MIL = pcbIUScale.MilsToIU( 1 );

/// A part at a position in mils, Y pointing down as on the board: a larger Y is lower on the screen. The orders use
/// Altium's sense, in which ascending Y is up the board as seen, so the tests give lower parts a larger Y.
POSITIONAL_PART part( const wxString& aReference, int aXMils, int aYMils, bool aIsTop = true, bool aIsLocked = false )
{
    POSITIONAL_PART result;

    result.reference = aReference;
    result.position = VECTOR2I( aXMils * MIL, aYMils * MIL );
    result.isTop = aIsTop;
    result.isLocked = aIsLocked;
    return result;
}


/// A copy of a symbol on a reused sheet: its sheet suffix, and the index of the copy that numbers the shared base
POSITIONAL_PART sharedPart( const wxString& aReference, int aXMils, const wxString& aSuffix, size_t aRepresentative,
                            bool aIsTop = true, bool aIsLocked = false )
{
    POSITIONAL_PART result = part( aReference, aXMils, 0, aIsTop, aIsLocked );

    result.suffix = aSuffix;
    result.isShared = true;
    result.representative = aRepresentative;
    return result;
}


/// The designator each part ends with, by input order
std::vector<wxString> resulting( const std::vector<POSITIONAL_PART>&  aParts,
                                 const POSITIONAL_REANNOTATE_OPTIONS& aOptions )
{
    std::vector<wxString> references;

    for( const POSITIONAL_PART& each : aParts )
        references.push_back( each.reference );

    for( const POSITIONAL_CHANGE& change : ComputePositionalReannotation( aParts, aOptions ) )
        references[change.partIndex] = change.newReference;

    return references;
}


POSITIONAL_REANNOTATE_OPTIONS options( POSITIONAL_ORDER aOrder )
{
    POSITIONAL_REANNOTATE_OPTIONS result;

    result.order = aOrder;
    result.nameStep = 100 * MIL;
    return result;
}


/// Four resistors on a 2 by 2 grid, named in the order they are given, which is not any of the orders
///   (0,0) is the top left in board terms, so Y = 100 is lower on the screen
std::vector<POSITIONAL_PART> square()
{
    return { part( wxT( "R9" ), 100, 100 ), // lower right  (by input 0)
             part( wxT( "R8" ), 0, 0 ),     // upper left   (1)
             part( wxT( "R7" ), 100, 0 ),   // upper right  (2)
             part( wxT( "R6" ), 0, 100 ) }; // lower left   (3)
}
} // namespace


BOOST_AUTO_TEST_SUITE( PositionalReannotate )

BOOST_AUTO_TEST_CASE( PrefixIsTheLettersBeforeTheNumber )
{
    BOOST_CHECK_EQUAL( PositionalReannotatePrefix( wxT( "R12" ) ), wxString( wxT( "R" ) ) );
    BOOST_CHECK_EQUAL( PositionalReannotatePrefix( wxT( "TP7" ) ), wxString( wxT( "TP" ) ) );
    BOOST_CHECK_EQUAL( PositionalReannotatePrefix( wxT( "U?" ) ), wxString( wxT( "U" ) ) );
}


BOOST_AUTO_TEST_CASE( XAscendingThenYAscending )
{
    // Columns from the left, each from the bottom of the board up: lower left, upper left, lower right, upper right
    // (input 3, 1, 0, 2)
    BOOST_CHECK( resulting( square(), options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING ) )
                 == ( std::vector<wxString>{ wxT( "R3" ), wxT( "R2" ), wxT( "R4" ), wxT( "R1" ) } ) );
}


BOOST_AUTO_TEST_CASE( XAscendingThenYDescending )
{
    // Columns from the left, each from the top down: upper left, lower left, upper right, lower right
    BOOST_CHECK( resulting( square(), options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_DESCENDING ) )
                 == ( std::vector<wxString>{ wxT( "R4" ), wxT( "R1" ), wxT( "R3" ), wxT( "R2" ) } ) );
}


BOOST_AUTO_TEST_CASE( YAscendingThenXAscending )
{
    // Rows from the bottom, each from the left: lower left, lower right, upper left, upper right
    BOOST_CHECK( resulting( square(), options( POSITIONAL_ORDER::Y_ASCENDING_THEN_X_ASCENDING ) )
                 == ( std::vector<wxString>{ wxT( "R2" ), wxT( "R3" ), wxT( "R4" ), wxT( "R1" ) } ) );
}


BOOST_AUTO_TEST_CASE( YDescendingThenXAscending )
{
    // Rows from the top, each from the left: upper left, upper right, lower left, lower right
    BOOST_CHECK( resulting( square(), options( POSITIONAL_ORDER::Y_DESCENDING_THEN_X_ASCENDING ) )
                 == ( std::vector<wxString>{ wxT( "R4" ), wxT( "R1" ), wxT( "R2" ), wxT( "R3" ) } ) );
}


BOOST_AUTO_TEST_CASE( ThresholdMakesNearlyAlignedPartsOneColumn )
{
    // The second column is slightly slanted: without a threshold X decides, with one Y does
    std::vector<POSITIONAL_PART> parts = { part( wxT( "R1" ), 0, 0 ), part( wxT( "R2" ), 3, 100 ),
                                           part( wxT( "R3" ), 5, 200 ), part( wxT( "R4" ), 100, 0 ) };

    POSITIONAL_REANNOTATE_OPTIONS strict = options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_DESCENDING );
    POSITIONAL_REANNOTATE_OPTIONS loose = strict;

    loose.comparisonThreshold = 10 * MIL;

    // The first column runs down the board from R3 at the top to R1 at the bottom
    parts[0].position.y = 200 * MIL;
    parts[2].position.y = 0;
    parts[1].position.y = 100 * MIL;

    // Strict: X alone orders 0, 3, 5, 100 -> R1, R2, R3, R4 stay as they are
    BOOST_CHECK( resulting( parts, strict )
                 == ( std::vector<wxString>{ wxT( "R1" ), wxT( "R2" ), wxT( "R3" ), wxT( "R4" ) } ) );

    // Loose: the first three are one column, ordered top down: R3 (y 0), R2 (y 100), R1 (y 200)
    BOOST_CHECK( resulting( parts, loose )
                 == ( std::vector<wxString>{ wxT( "R3" ), wxT( "R2" ), wxT( "R1" ), wxT( "R4" ) } ) );
}


BOOST_AUTO_TEST_CASE( BottomSideIsNumberedFromBelowAndFollowsTheTop )
{
    // Two on top and two on the bottom, left and right as seen from the top in both rows. Seen from below the
    // bottom part with the larger X is on the left.
    std::vector<POSITIONAL_PART> parts = { part( wxT( "R1" ), 0, 0, false ), part( wxT( "R2" ), 100, 0, false ),
                                           part( wxT( "R3" ), 0, 0 ), part( wxT( "R4" ), 100, 0 ) };

    POSITIONAL_REANNOTATE_OPTIONS rows = options( POSITIONAL_ORDER::Y_ASCENDING_THEN_X_ASCENDING );

    // Top first: R3 left (R1), R4 right (R2); then the bottom from below: the part at X 100 reads first (R3), then
    // the part at X 0 (R4)
    BOOST_CHECK( resulting( parts, rows )
                 == ( std::vector<wxString>{ wxT( "R4" ), wxT( "R3" ), wxT( "R1" ), wxT( "R2" ) } ) );
}


BOOST_AUTO_TEST_CASE( ScopeLimitsWhichPartsChange )
{
    std::vector<POSITIONAL_PART> parts = { part( wxT( "R5" ), 0, 0 ), part( wxT( "R6" ), 100, 0 ),
                                           part( wxT( "R7" ), 0, 0, false ), part( wxT( "R8" ), 100, 0, false ) };

    POSITIONAL_REANNOTATE_OPTIONS topOnly = options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING );

    topOnly.scope = POSITIONAL_SCOPE::TOP_ONLY;

    // The bottom parts keep R7 and R8, and the top parts count from 1 without taking either
    BOOST_CHECK( resulting( parts, topOnly )
                 == ( std::vector<wxString>{ wxT( "R1" ), wxT( "R2" ), wxT( "R7" ), wxT( "R8" ) } ) );

    topOnly.startIndex = 6;
    BOOST_CHECK( resulting( parts, topOnly )
                 == ( std::vector<wxString>{ wxT( "R6" ), wxT( "R9" ), wxT( "R7" ), wxT( "R8" ) } ) );

    POSITIONAL_REANNOTATE_OPTIONS bottomOnly = options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING );

    bottomOnly.scope = POSITIONAL_SCOPE::BOTTOM_ONLY;

    // Seen from below X is mirrored: R8 at X 100 comes first
    BOOST_CHECK( resulting( parts, bottomOnly )
                 == ( std::vector<wxString>{ wxT( "R5" ), wxT( "R6" ), wxT( "R2" ), wxT( "R1" ) } ) );

    POSITIONAL_REANNOTATE_OPTIONS selected = options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING );

    selected.scope = POSITIONAL_SCOPE::SELECTED_ONLY;
    parts[1].isSelected = true;
    parts[3].isSelected = true;

    // The selected R6 and R8 are numbered in turn, around the unselected R5 and R7 that keep theirs
    BOOST_CHECK( resulting( parts, selected )
                 == ( std::vector<wxString>{ wxT( "R5" ), wxT( "R1" ), wxT( "R7" ), wxT( "R2" ) } ) );
}


BOOST_AUTO_TEST_CASE( LockedPartsKeepTheirDesignatorsWhenProtected )
{
    std::vector<POSITIONAL_PART> parts = { part( wxT( "R5" ), 0, 0 ), part( wxT( "R6" ), 100, 0, true, true ),
                                           part( wxT( "R7" ), 200, 0 ) };

    POSITIONAL_REANNOTATE_OPTIONS protectedRun = options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING );

    protectedRun.startIndex = 6;

    // R6 is locked and stays; the others count from 6 and skip it
    BOOST_CHECK( resulting( parts, protectedRun )
                 == ( std::vector<wxString>{ wxT( "R7" ), wxT( "R6" ), wxT( "R8" ) } ) );

    protectedRun.isProtectingLocked = false;
    BOOST_CHECK( resulting( parts, protectedRun )
                 == ( std::vector<wxString>{ wxT( "R6" ), wxT( "R7" ), wxT( "R8" ) } ) );
}


BOOST_AUTO_TEST_CASE( CopiesOnReusedSheetsKeepTheirSuffixAndShareANumber )
{
    // Two instances (_A and _B) of a sheet with a resistor 7 and a resistor 3 each, and one resistor on its own. The
    // copies on _A are on the first page, so they are the representatives and place the numbers.
    std::vector<POSITIONAL_PART> parts = { sharedPart( wxT( "R7_A" ), 100, wxT( "_A" ), 0 ),
                                           sharedPart( wxT( "R7_B" ), 500, wxT( "_B" ), 0 ),
                                           sharedPart( wxT( "R3_A" ), 0, wxT( "_A" ), 2 ),
                                           sharedPart( wxT( "R3_B" ), 400, wxT( "_B" ), 2 ),
                                           part( wxT( "R9" ), 200, 0 ) };

    POSITIONAL_REANNOTATE_OPTIONS run = options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING );

    // Left to right by the representatives alone: R3_A first (R1), then R7_A (R2), then R9 (R3). Each copy keeps its
    // suffix and both copies of a symbol take the same number, whatever the second one's own position.
    BOOST_CHECK(
            resulting( parts, run )
            == ( std::vector<wxString>{ wxT( "R2_A" ), wxT( "R2_B" ), wxT( "R1_A" ), wxT( "R1_B" ), wxT( "R3" ) } ) );

    // A locked copy holds its whole group, whose number nothing else takes
    parts[1].isLocked = true;
    BOOST_CHECK(
            resulting( parts, run )
            == ( std::vector<wxString>{ wxT( "R7_A" ), wxT( "R7_B" ), wxT( "R1_A" ), wxT( "R1_B" ), wxT( "R2" ) } ) );
    parts[1].isLocked = false;

    // One copy in scope renumbers the group, though the other is on the other side
    parts[1].isTop = false;
    run.scope = POSITIONAL_SCOPE::BOTTOM_ONLY;
    BOOST_CHECK(
            resulting( parts, run )
            == ( std::vector<wxString>{ wxT( "R1_A" ), wxT( "R1_B" ), wxT( "R3_A" ), wxT( "R3_B" ), wxT( "R9" ) } ) );
}


BOOST_AUTO_TEST_CASE( SuffixedAndUnknownDesignatorsAreNotTakenByOthers )
{
    // A designator with text after its number that no sheet accounts for is left alone, and its number is not given
    // out to another part
    std::vector<POSITIONAL_PART> parts = { part( wxT( "R5" ), 0, 0 ), part( wxT( "R4A" ), 100, 0 ),
                                           sharedPart( wxT( "R9_2" ), 200, wxT( "_2" ), 2 ) };

    parts[1].hasUnknownSuffix = true;

    POSITIONAL_REANNOTATE_OPTIONS run = options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING );

    run.startIndex = 4;

    // Counting from 4, the R5 is first and skips 4 for R4A, so it stays R5, and the suffixed copy takes R6
    BOOST_CHECK( resulting( parts, run ) == ( std::vector<wxString>{ wxT( "R5" ), wxT( "R4A" ), wxT( "R6_2" ) } ) );
}


BOOST_AUTO_TEST_CASE( StartIndexAppliesPerPrefix )
{
    std::vector<POSITIONAL_PART> parts = { part( wxT( "R1" ), 0, 0 ), part( wxT( "C1" ), 100, 0 ),
                                           part( wxT( "R2" ), 200, 0 ), part( wxT( "C2" ), 300, 0 ) };

    POSITIONAL_REANNOTATE_OPTIONS run = options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING );

    run.startIndex = 10;
    BOOST_CHECK( resulting( parts, run )
                 == ( std::vector<wxString>{ wxT( "R10" ), wxT( "C10" ), wxT( "R11" ), wxT( "C11" ) } ) );

    run.startIndexByPrefix[wxT( "C" )] = 100;
    BOOST_CHECK( resulting( parts, run )
                 == ( std::vector<wxString>{ wxT( "R10" ), wxT( "C100" ), wxT( "R11" ), wxT( "C101" ) } ) );
}


BOOST_AUTO_TEST_CASE( NameFromPositionCountsHundredMilStepsFromTheLowerLeft )
{
    // The board's lower left corner is at X 1000 mils, Y 2000 mils (Y pointing down)
    POSITIONAL_REANNOTATE_OPTIONS run = options( POSITIONAL_ORDER::NAME_FROM_POSITION );

    run.lowerLeft = VECTOR2I( 1000 * MIL, 2000 * MIL );

    std::vector<POSITIONAL_PART> parts = { part( wxT( "R1" ), 1000, 2000 ), // the corner itself
                                           part( wxT( "C4" ), 1300, 1800 ), // 3 across, 2 up
                                           part( wxT( "U2" ), 2040, 1160 ), // 10.4 across, 8.4 up: rounds to 10, 8
                                           part( wxT( "Q3" ), 1000, 2000, false ) };

    BOOST_CHECK( resulting( parts, run )
                 == ( std::vector<wxString>{ wxT( "R000_000" ), wxT( "C003_002" ), wxT( "U010_008" ),
                                             wxT( "Q000_000" ) } ) );

    // A part that is already named for its place is not a change
    parts[0].reference = wxT( "R000_000" );
    BOOST_CHECK_EQUAL( ComputePositionalReannotation( parts, run ).size(), 3 );
}


BOOST_AUTO_TEST_CASE( PartsWithoutADesignatorAreLeftAlone )
{
    std::vector<POSITIONAL_PART> parts = { part( wxT( "#PWR1" ), 0, 0 ), part( wxT( "" ), 50, 0 ),
                                           part( wxT( "R9" ), 100, 0 ) };

    BOOST_CHECK( resulting( parts, options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING ) )
                 == ( std::vector<wxString>{ wxT( "#PWR1" ), wxT( "" ), wxT( "R1" ) } ) );
}


BOOST_AUTO_TEST_CASE( RecordFileNameMatchesAltiums )
{
    wxDateTime morning( 5, wxDateTime::Nov, 2026, 9, 4, 7 );
    wxDateTime afternoon( 29, wxDateTime::Nov, 2026, 15, 30, 59 );
    wxDateTime midnight( 1, wxDateTime::Jan, 2027, 0, 0, 0 );
    wxDateTime noon( 1, wxDateTime::Jan, 2027, 12, 1, 2 );

    BOOST_CHECK_EQUAL( PositionalReannotateRecordFileName( wxT( "Board" ), morning ),
                       wxString( wxT( "Board 11-05-2026 09-04-07 AM.WAS" ) ) );
    BOOST_CHECK_EQUAL( PositionalReannotateRecordFileName( wxT( "Board" ), afternoon ),
                       wxString( wxT( "Board 11-29-2026 03-30-59 PM.WAS" ) ) );
    BOOST_CHECK_EQUAL( PositionalReannotateRecordFileName( wxT( "Board" ), midnight ),
                       wxString( wxT( "Board 01-01-2027 12-00-00 AM.WAS" ) ) );
    BOOST_CHECK_EQUAL( PositionalReannotateRecordFileName( wxT( "Board" ), noon ),
                       wxString( wxT( "Board 01-01-2027 12-01-02 PM.WAS" ) ) );
}


BOOST_AUTO_TEST_CASE( RecordTextIsOldNewLinesGroupedByOldPrefixWithCrlf )
{
    std::vector<POSITIONAL_CHANGE> changes = { { 0, wxT( "R10" ), wxT( "R2" ) },
                                               { 1, wxT( "C3" ), wxT( "C1" ) },
                                               { 2, wxT( "R2" ), wxT( "R1" ) },
                                               { 3, wxT( "C1" ), wxT( "C2" ) } };

    BOOST_CHECK_EQUAL( PositionalReannotateRecordText( changes ), "C1 C2\r\nC3 C1\r\nR2 R1\r\nR10 R2\r\n" );
    BOOST_CHECK_EQUAL( PositionalReannotateRecordText( {} ), "" );
}


BOOST_AUTO_TEST_CASE( RecordIsWrittenBesideTheBoardAndNeverOverwritten )
{
    wxFileName directory( wxFileName::GetTempDir(), wxEmptyString );

    directory.AppendDir( wxString::Format( wxT( "positional_reannotate_%ld" ), wxGetProcessId() ) );
    BOOST_REQUIRE( wxFileName::Mkdir( directory.GetPath(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL ) );

    std::vector<POSITIONAL_CHANGE> changes = { { 0, wxT( "R2" ), wxT( "R1" ) } };
    wxDateTime                     when( 5, wxDateTime::Nov, 2026, 9, 4, 7 );

    wxString first = WritePositionalReannotateRecord( directory.GetPath(), wxT( "Board" ), when, changes );
    wxString second = WritePositionalReannotateRecord( directory.GetPath(), wxT( "Board" ), when, changes );

    BOOST_CHECK_EQUAL( wxFileName( first ).GetFullName(), wxString( wxT( "Board 11-05-2026 09-04-07 AM.WAS" ) ) );
    BOOST_CHECK_EQUAL( wxFileName( second ).GetFullName(), wxString( wxT( "Board 11-05-2026 09-04-08 AM.WAS" ) ) );

    // The bytes on disk: ASCII, CRLF, no header
    wxFFile  file( first, wxT( "rb" ) );
    wxString content;
    BOOST_CHECK( file.ReadAll( &content, wxConvISO8859_1 ) );
    BOOST_CHECK_EQUAL( content, wxString( "R2 R1\r\n" ) );

    wxRemoveFile( first );
    wxRemoveFile( second );
    wxFileName::Rmdir( directory.GetPath() );
}


/// A commit that lets a test read what a frame would store as the undo step
class RECORDING_COMMIT : public BOARD_COMMIT
{
public:
    using BOARD_COMMIT::BOARD_COMMIT;

    /// Revert every staged footprint the way the frame does when it undoes the step
    size_t Undo()
    {
        for( COMMIT_LINE& entry : m_entries )
            static_cast<FOOTPRINT*>( entry.m_item )->SwapItemData( static_cast<FOOTPRINT*>( entry.m_copy ) );

        return m_entries.size();
    }
};


BOOST_AUTO_TEST_CASE( OneUndoRestoresEveryDesignator )
{
    BOARD board;

    const std::vector<std::pair<wxString, VECTOR2I>> placed = { { wxT( "R9" ), VECTOR2I( 100 * MIL, 100 * MIL ) },
                                                                { wxT( "R8" ), VECTOR2I( 0, 0 ) },
                                                                { wxT( "R7" ), VECTOR2I( 100 * MIL, 0 ) },
                                                                { wxT( "R6" ), VECTOR2I( 0, 100 * MIL ) } };

    for( const auto& [reference, position] : placed )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );

        footprint->SetReference( reference );
        footprint->SetPosition( position );
        board.Add( footprint );
    }

    TOOL_MANAGER mgr;
    mgr.SetEnvironment( &board, nullptr, nullptr, nullptr, nullptr );
    KI_TEST::DUMMY_TOOL* dummyTool = new KI_TEST::DUMMY_TOOL();
    mgr.RegisterTool( dummyTool );

    POSITIONAL_REANNOTATE_OPTIONS run = options( POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING );
    std::vector<POSITIONAL_PART>  parts = CollectPositionalParts( board, {} );
    auto                          changes = ComputePositionalReannotation( parts, run );

    BOOST_REQUIRE_EQUAL( changes.size(), 4 );

    RECORDING_COMMIT commit( dummyTool );

    ApplyPositionalReannotation( board, changes, commit );

    // The board keeps its footprints in an order of its own, so read each one's before and after in that order
    std::map<wxString, wxString> afterByOldReference;

    for( const FOOTPRINT* footprint : board.Footprints() )
    {
        for( const auto& [reference, position] : placed )
        {
            if( footprint->GetPosition() == position )
                afterByOldReference[reference] = footprint->GetReference();
        }
    }

    BOOST_CHECK( afterByOldReference
                 == ( std::map<wxString, wxString>{ { wxT( "R9" ), wxT( "R3" ) },
                                                    { wxT( "R8" ), wxT( "R2" ) },
                                                    { wxT( "R7" ), wxT( "R4" ) },
                                                    { wxT( "R6" ), wxT( "R1" ) } } ) );

    // All four changes are in the one commit, and undoing it puts all four back
    BOOST_CHECK_EQUAL( commit.Undo(), 4 );

    for( const FOOTPRINT* footprint : board.Footprints() )
    {
        for( const auto& [reference, position] : placed )
        {
            if( footprint->GetPosition() == position )
                BOOST_CHECK_EQUAL( footprint->GetReference(), reference );
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
