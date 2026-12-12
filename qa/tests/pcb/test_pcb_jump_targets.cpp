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

#include <memory>

#include <board.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_dimension.h>
#include <pcb_field.h>
#include <pcb_table.h>
#include <pcb_tablecell.h>
#include <pcb_text.h>
#include <pcb_textbox.h>
#include <tools/edit_tool.h>
#include <tools/pcb_jump_targets.h>
#include <widgets/pcb_heads_up_model.h>


namespace
{
/// R2 (1k), R10 (220k) and C31 with pads 1 and 2; the pad C31-1 is on VCC, R10's pad 1 on GND, R2's on GND too
struct JUMP_BOARD
{
    JUMP_BOARD()
    {
        gnd = new NETINFO_ITEM( &board, wxS( "GND" ), 1 );
        board.Add( gnd );
        vcc = new NETINFO_ITEM( &board, wxS( "VCC" ), 2 );
        board.Add( vcc );

        addFootprint( wxS( "R10" ), wxS( "220k" ), { { wxS( "1" ), gnd }, { wxS( "2" ), vcc } }, 10 );
        addFootprint( wxS( "R2" ), wxS( "1k" ), { { wxS( "1" ), gnd }, { wxS( "2" ), nullptr } }, 20 );
        addFootprint( wxS( "C31" ), wxS( "" ), { { wxS( "1" ), vcc }, { wxS( "2" ), gnd } }, 30 );
        addFootprint( wxS( "J-1" ), wxS( "conn" ), { { wxS( "A" ), nullptr }, { wxS( "3" ), nullptr } }, 40 );
    }

    FOOTPRINT* addFootprint( const wxString& aReference, const wxString& aValue,
                             const std::vector<std::pair<wxString, NETINFO_ITEM*>>& aPads, int aX )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetReference( aReference );
        footprint->SetValue( aValue );
        footprint->SetPosition( VECTOR2I( aX * 1000000, 0 ) );

        int index = 0;

        for( const auto& [number, net] : aPads )
        {
            PAD* pad = new PAD( footprint );
            pad->SetNumber( number );
            pad->SetPosition( VECTOR2I( aX * 1000000 + index * 100000, 0 ) );

            if( net )
                pad->SetNet( net );

            footprint->Add( pad );
            ++index;
        }

        board.Add( footprint );
        return footprint;
    }

    BOARD         board;
    NETINFO_ITEM* gnd;
    NETINFO_ITEM* vcc;
};
} // namespace


BOOST_AUTO_TEST_SUITE( PcbJumpTargets )


BOOST_AUTO_TEST_CASE( ADesignatorFindsItsFootprintWithoutRegardToCaseOrEdgeSpaces )
{
    JUMP_BOARD fixture;

    FOOTPRINT* found = FindFootprintByDesignator( fixture.board, wxS( " r10 " ) );

    BOOST_REQUIRE( found );
    BOOST_CHECK_EQUAL( found->GetReference(), wxS( "R10" ) );
    BOOST_CHECK( FindFootprintByDesignator( fixture.board, wxS( "R1" ) ) == nullptr );
    BOOST_CHECK( FindFootprintByDesignator( fixture.board, wxS( "" ) ) == nullptr );
}


BOOST_AUTO_TEST_CASE( ANetNameLandsOnThePadOfTheFirstDesignatorInNaturalOrder )
{
    JUMP_BOARD fixture;

    PAD* pad = FindPadOnNet( fixture.board, wxS( "GND" ) );

    BOOST_REQUIRE( pad );
    BOOST_CHECK_EQUAL( pad->GetParentFootprint()->GetReference(), wxS( "C31" ) ); // C before J before R
    BOOST_CHECK_EQUAL( pad->GetNumber(), wxS( "2" ) );

    // An exact name wins over a name that differs only in case, and the latter is found when nothing is exact
    BOOST_CHECK( FindPadOnNet( fixture.board, wxS( "gnd" ) ) == pad );
    BOOST_CHECK( FindPadOnNet( fixture.board, wxS( "NOPE" ) ) == nullptr );
    BOOST_CHECK( FindPadOnNet( fixture.board, wxS( "" ) ) == nullptr );
}


BOOST_AUTO_TEST_CASE( ADesignatorAndPadAreSplitAtEveryDashFromTheLast )
{
    std::vector<JUMP_PAD_REFERENCE> splits = SplitPadReference( wxS( "C31-1" ) );

    BOOST_REQUIRE_EQUAL( splits.size(), 1u );
    BOOST_CHECK_EQUAL( splits[0].m_designator, wxS( "C31" ) );
    BOOST_CHECK_EQUAL( splits[0].m_padNumber, wxS( "1" ) );

    splits = SplitPadReference( wxS( "J-1-A" ) );

    BOOST_REQUIRE_EQUAL( splits.size(), 2u );
    BOOST_CHECK_EQUAL( splits[0].m_designator, wxS( "J-1" ) );
    BOOST_CHECK_EQUAL( splits[0].m_padNumber, wxS( "A" ) );
    BOOST_CHECK_EQUAL( splits[1].m_designator, wxS( "J" ) );
    BOOST_CHECK_EQUAL( splits[1].m_padNumber, wxS( "1-A" ) );

    BOOST_CHECK( SplitPadReference( wxS( "C31" ) ).empty() );
    BOOST_CHECK( SplitPadReference( wxS( "-1" ) ).empty() );
    BOOST_CHECK( SplitPadReference( wxS( "C31-" ) ).empty() );
}


BOOST_AUTO_TEST_CASE( ADesignatorDashPadNamesThatPad )
{
    JUMP_BOARD fixture;

    PAD* pad = FindPadByReference( fixture.board, wxS( "c31-1" ) );

    BOOST_REQUIRE( pad );
    BOOST_CHECK_EQUAL( pad->GetParentFootprint()->GetReference(), wxS( "C31" ) );
    BOOST_CHECK_EQUAL( pad->GetNumber(), wxS( "1" ) );

    // A designator with a dash of its own: J-1 pad A, found through the second split
    pad = FindPadByReference( fixture.board, wxS( "J-1-A" ) );

    BOOST_REQUIRE( pad );
    BOOST_CHECK_EQUAL( pad->GetParentFootprint()->GetReference(), wxS( "J-1" ) );

    BOOST_CHECK( FindPadByReference( fixture.board, wxS( "C31-9" ) ) == nullptr );
    BOOST_CHECK( FindPadByReference( fixture.board, wxS( "X1-1" ) ) == nullptr );
    BOOST_CHECK( FindPadByReference( fixture.board, wxS( "C31" ) ) == nullptr );
}


BOOST_AUTO_TEST_CASE( TheFilterTakesWildcardsAndOtherwiseMatchesAnywhere )
{
    BOOST_CHECK( MatchesJumpFilter( wxS( "R40 (220k)" ), wxS( "" ) ) );
    BOOST_CHECK( MatchesJumpFilter( wxS( "R40 (220k)" ), wxS( "r4" ) ) );
    BOOST_CHECK( MatchesJumpFilter( wxS( "R40 (220k)" ), wxS( "R4*" ) ) );
    BOOST_CHECK( MatchesJumpFilter( wxS( "R40" ), wxS( "R?0" ) ) );
    BOOST_CHECK( !MatchesJumpFilter( wxS( "R400" ), wxS( "R?0" ) ) );
    BOOST_CHECK( MatchesJumpFilter( wxS( "R40 (220k)" ), wxS( "*220K*" ) ) );
    BOOST_CHECK( !MatchesJumpFilter( wxS( "R40 (220k)" ), wxS( "C*" ) ) );
}


BOOST_AUTO_TEST_CASE( TheComponentsPlacedRowsReadDesignatorAndValueInNaturalOrder )
{
    JUMP_BOARD fixture;

    std::vector<JUMP_COMPONENT_ROW> rows = ComponentRows( fixture.board, wxS( "" ) );

    BOOST_REQUIRE_EQUAL( rows.size(), 4u );
    BOOST_CHECK_EQUAL( rows[0].m_text, wxS( "C31" ) ); // no value, no parentheses
    BOOST_CHECK_EQUAL( rows[1].m_text, wxS( "J-1 (conn)" ) );
    BOOST_CHECK_EQUAL( rows[2].m_text, wxS( "R2 (1k)" ) );
    BOOST_CHECK_EQUAL( rows[3].m_text, wxS( "R10 (220k)" ) ); // R2 before R10, not after

    rows = ComponentRows( fixture.board, wxS( "r*" ) );

    BOOST_REQUIRE_EQUAL( rows.size(), 2u );
    BOOST_CHECK_EQUAL( rows[0].m_footprint->GetReference(), wxS( "R2" ) );

    // The value filters too: 220k is R10's
    rows = ComponentRows( fixture.board, wxS( "220k" ) );

    BOOST_REQUIRE_EQUAL( rows.size(), 1u );
    BOOST_CHECK_EQUAL( rows[0].m_text, wxS( "R10 (220k)" ) );

    BOOST_CHECK( ComponentRows( fixture.board, wxS( "zzz" ) ).empty() );
}


BOOST_AUTO_TEST_CASE( XAndYMirrorTextAndGraphicsButNeverAFootprintInPlace )
{
    BOOST_CHECK( !EDIT_TOOL::CanMirrorInPlace( PCB_FOOTPRINT_T ) );
    BOOST_CHECK( EDIT_TOOL::CanMirrorInPlace( PCB_TEXT_T ) );
    BOOST_CHECK( EDIT_TOOL::CanMirrorInPlace( PCB_SHAPE_T ) );
    BOOST_CHECK( EDIT_TOOL::CanMirrorInPlace( PCB_TRACE_T ) );

    // The message says what to do instead
    const wxString message = EDIT_TOOL::FootprintMirrorRefusedMessage();

    BOOST_CHECK( message.Contains( wxS( "cannot be mirrored in place" ) ) );
    BOOST_CHECK( message.Contains( wxS( "L" ) ) );

    // and the heads-up display's version is two rows, which its panel is wide enough for
    const wxString notice = EDIT_TOOL::FootprintMirrorRefusedNotice();

    BOOST_CHECK( notice.Contains( wxS( "cannot be mirrored in place" ) ) );
    BOOST_CHECK( notice.Contains( wxS( "Press L" ) ) );
    BOOST_CHECK_EQUAL( notice.Freq( '\n' ), 1u );
}


BOOST_AUTO_TEST_CASE( TheMoveLinesSayWhatAMoveHasAndNothingItHasNot )
{
    HEADS_UP_MOVE prompt;
    prompt.prompt = wxS( "Moving Component" );

    std::vector<wxString> lines = BuildHeadsUpMoveLines( prompt, EDA_UNITS::MM );

    BOOST_REQUIRE_EQUAL( lines.size(), 1u );
    BOOST_CHECK_EQUAL( lines[0], wxS( "Moving Component" ) );

    HEADS_UP_MOVE move;
    move.objectCount = 1;
    move.offset = VECTOR2D( 2540000, -1270000 );

    lines = BuildHeadsUpMoveLines( move, EDA_UNITS::MM );

    BOOST_REQUIRE_EQUAL( lines.size(), 2u ); // no rotation or side for a selection that is not one footprint
    BOOST_CHECK_EQUAL( lines[0], wxS( "Moving 1 Object(s)" ) );
    BOOST_CHECK( lines[1].Contains( wxS( "dX 2.54" ) ) );
    BOOST_CHECK( lines[1].Contains( wxS( "dY -1.27" ) ) );

    move.rotationDegrees = 90.0;
    move.isOnBackSide = true;

    lines = BuildHeadsUpMoveLines( move, EDA_UNITS::MM );

    BOOST_REQUIRE_EQUAL( lines.size(), 3u );
    BOOST_CHECK_EQUAL( lines[2], wxS( "Rotation 90.0 deg  Side Bottom" ) );

    move.notice = EDIT_TOOL::FootprintMirrorRefusedNotice();
    BOOST_CHECK_EQUAL( BuildHeadsUpMoveLines( move, EDA_UNITS::MM ).size(), 5u );
    move.notice.clear();

    // With no push, re-route or net-line field built, none is shown as a placeholder
    for( const wxString& line : lines )
    {
        BOOST_CHECK( !line.Contains( wxS( "Push" ) ) );
        BOOST_CHECK( !line.Contains( wxS( "Re-route" ) ) );
        BOOST_CHECK( !line.Contains( wxS( "Net Line" ) ) );
    }
}


namespace
{
constexpr int MM = 1000000;

/// A text on the board, or in a footprint when one is given, with its anchor in millimeters
PCB_TEXT* addText( BOARD& aBoard, const wxString& aText, int aX, int aY, FOOTPRINT* aFootprint = nullptr )
{
    PCB_TEXT* text = new PCB_TEXT( aFootprint ? static_cast<BOARD_ITEM*>( aFootprint ) : &aBoard );
    text->SetText( aText );
    text->SetTextPos( VECTOR2I( aX * MM, aY * MM ) );

    if( aFootprint )
        aFootprint->Add( text );
    else
        aBoard.Add( text );

    return text;
}


std::vector<wxString> foundTexts( const BOARD& aBoard, const wxString& aPattern )
{
    std::vector<wxString> texts;

    for( const JUMP_STRING& found : FindJumpStrings( aBoard, aPattern ) )
        texts.push_back( found.m_text );

    return texts;
}
} // namespace


BOOST_AUTO_TEST_CASE( JumpToStringFindsTextsInReadingOrder )
{
    JUMP_BOARD fixture;
    BOARD&     board = fixture.board;

    // Three free texts out of reading order, and one that does not match
    addText( board, wxS( "Test point B" ), 50, 20 );
    addText( board, wxS( "TEST POINT A" ), 10, 20 );
    addText( board, wxS( "Test point top" ), 90, 5 );
    addText( board, wxS( "Mounting hole" ), 0, 0 );
    addText( board, wxS( "Test\npoint across lines" ), 0, 30 );

    // Top to bottom, then left to right; a pattern with no wildcard is found inside the text, case ignored
    const std::vector<wxString> expected = { wxS( "Test point top" ), wxS( "TEST POINT A" ), wxS( "Test point B" ),
                                             wxS( "Test point across lines" ) }; // a line break taken as a space
    BOOST_CHECK( foundTexts( board, wxS( "test point" ) ) == expected );

    // Wildcards as the other jumps take them, and an anchor that is the text's own
    const std::vector<JUMP_STRING> found = FindJumpStrings( board, wxS( "* A" ) );
    BOOST_REQUIRE_EQUAL( found.size(), 1u );
    BOOST_CHECK_EQUAL( found[0].m_anchor, VECTOR2I( 10 * MM, 20 * MM ) );

    BOOST_CHECK( FindJumpStrings( board, wxS( "" ) ).empty() );
    BOOST_CHECK( FindJumpStrings( board, wxS( "nothing like it" ) ).empty() );
}


BOOST_AUTO_TEST_CASE( JumpToStringTakesBoxesCellsAndFootprintTextsButNoFieldOrDimension )
{
    JUMP_BOARD fixture;
    BOARD&     board = fixture.board;
    FOOTPRINT* footprint = board.Footprints().front();

    // A footprint's own text, which shows its designator through a variable
    addText( board, wxS( "label ${REFERENCE}" ), 3, 3, footprint );

    PCB_TEXTBOX* box = new PCB_TEXTBOX( &board );
    box->SetText( wxS( "label in a box" ) );
    box->SetPosition( VECTOR2I( 1 * MM, 1 * MM ) );
    board.Add( box );

    PCB_TABLE* table = new PCB_TABLE( &board, 100000 );
    table->SetColCount( 1 );
    PCB_TABLECELL* cell = new PCB_TABLECELL( table );
    cell->SetText( wxS( "label in a cell" ) );
    cell->SetPosition( VECTOR2I( 2 * MM, 2 * MM ) );
    table->AddCell( cell );
    board.Add( table );

    PCB_DIM_ALIGNED* dimension = new PCB_DIM_ALIGNED( &board );
    dimension->SetOverrideText( wxS( "label on a dimension" ) );
    dimension->SetOverrideTextEnabled( true );
    board.Add( dimension );

    // The footprint's designator and value fields are left out: J C finds designators
    footprint->SetValue( wxS( "label value" ) );

    const std::vector<wxString> texts = foundTexts( board, wxS( "label" ) );
    const wxString              designator = footprint->GetReference();

    BOOST_REQUIRE_EQUAL( texts.size(), 3u );
    BOOST_CHECK_EQUAL( texts[0], wxS( "label in a box" ) );
    BOOST_CHECK_EQUAL( texts[1], wxS( "label in a cell" ) );
    BOOST_CHECK_EQUAL( texts[2], wxS( "label " ) + designator ); // the text as shown, the variable expanded
}


BOOST_AUTO_TEST_CASE( JumpToStringAgainStepsToTheNextAndWraps )
{
    BOOST_CHECK_EQUAL( NextJumpStringIndex( 3, std::nullopt ), 0u );
    BOOST_CHECK_EQUAL( NextJumpStringIndex( 3, 0 ), 1u );
    BOOST_CHECK_EQUAL( NextJumpStringIndex( 3, 2 ), 0u );
    BOOST_CHECK_EQUAL( NextJumpStringIndex( 1, 0 ), 0u );
    BOOST_CHECK_EQUAL( NextJumpStringIndex( 0, 5 ), 0u );
}


BOOST_AUTO_TEST_SUITE_END()
