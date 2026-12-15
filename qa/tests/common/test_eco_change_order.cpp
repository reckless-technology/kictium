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

#include <eco/eco_change_order.h>

#include <wx/ffile.h>
#include <wx/filename.h>

// The engineering change order model of the change-order dialogs: its list, groups, enabling, validation and execution
// and the log it writes.

namespace
{
ECO_CHANGE makeDesignatorChange( const wxString& aOld, const wxString& aNew )
{
    ECO_CHANGE change;
    change.m_kind = ECO_KIND::CHANGE_DESIGNATOR;
    change.m_action = ECO_ACTION::MODIFY;
    change.m_affectedObject = aOld + wxS( " -> " ) + aNew;
    change.m_affectedDocument = wxS( "sheet.kicad_sch" );
    change.m_logParameters = { { wxS( "OldDesignator" ), aOld }, { wxS( "NewDesignator" ), aNew } };
    return change;
}


ECO_CHANGE makeValueChange( const wxString& aReference, const wxString& aValue )
{
    ECO_CHANGE change;
    change.m_kind = ECO_KIND::CHANGE_VALUE;
    change.m_affectedObject = aReference;
    change.m_affectedDocument = wxS( "sheet.kicad_sch" );
    change.m_logParameters = { { wxS( "Designator" ), aReference }, { wxS( "NewValue" ), aValue } };
    return change;
}


/// A change order with three designator changes and one value change, built the way an updater would.
ECO_CHANGE_ORDER makeOrder()
{
    ECO_CHANGE_ORDER order;
    order.Propose( makeDesignatorChange( wxS( "C1" ), wxS( "C29" ) ) );
    order.Propose( makeDesignatorChange( wxS( "C2" ), wxS( "C30" ) ) );
    order.Propose( makeDesignatorChange( wxS( "R1" ), wxS( "R7" ) ) );
    order.Propose( makeValueChange( wxS( "U1" ), wxS( "LM358" ) ) );
    return order;
}
} // namespace


BOOST_AUTO_TEST_SUITE( EcoChangeOrder )


BOOST_AUTO_TEST_CASE( ChangeListAndGroups )
{
    ECO_CHANGE_ORDER order = makeOrder();

    BOOST_CHECK_EQUAL( order.GetChanges().size(), 4u );
    BOOST_CHECK_EQUAL( order.GetCount( ECO_KIND::CHANGE_DESIGNATOR ), 3 );
    BOOST_CHECK_EQUAL( order.GetCount( ECO_KIND::CHANGE_VALUE ), 1 );
    BOOST_CHECK_EQUAL( order.GetCount( ECO_KIND::ADD_COMPONENT ), 0 );

    // Only the kinds that have rows get a group, in group order
    std::vector<ECO_KIND> kinds = order.GetKinds();
    BOOST_REQUIRE_EQUAL( kinds.size(), 2u );
    BOOST_CHECK( kinds[0] == ECO_KIND::CHANGE_DESIGNATOR );
    BOOST_CHECK( kinds[1] == ECO_KIND::CHANGE_VALUE );

    BOOST_CHECK_EQUAL( order.GetGroupTitle( ECO_KIND::CHANGE_DESIGNATOR ), wxS( "Change Component Designators (3)" ) );
    BOOST_CHECK_EQUAL( order.GetChanges()[0].m_affectedObject, wxS( "C1 -> C29" ) );
    BOOST_CHECK( order.GetChanges()[0].m_isEnabled );
    BOOST_CHECK( order.GetChanges()[0].m_isIn );

    std::vector<size_t> indexes = order.GetIndexes( ECO_KIND::CHANGE_DESIGNATOR );
    BOOST_REQUIRE_EQUAL( indexes.size(), 3u );
    BOOST_CHECK_EQUAL( indexes[2], 2u );
}


BOOST_AUTO_TEST_CASE( EnableAndDisableByKind )
{
    ECO_CHANGE_ORDER order = makeOrder();

    order.SetAllEnabled( false );
    BOOST_CHECK_EQUAL( order.GetEnabledCount(), 0 );

    order.SetKindEnabled( ECO_KIND::CHANGE_DESIGNATOR, true );
    BOOST_CHECK_EQUAL( order.GetEnabledCount(), 3 );
    BOOST_CHECK( !order.GetChanges()[3].m_isEnabled );

    order.SetEnabled( { 1 }, false );
    BOOST_CHECK( !order.GetChanges()[1].m_isEnabled );

    order.InvertEnabled( { 0, 1, 3 } );
    BOOST_CHECK( !order.GetChanges()[0].m_isEnabled );
    BOOST_CHECK( order.GetChanges()[1].m_isEnabled );
    BOOST_CHECK( order.GetChanges()[2].m_isEnabled );
    BOOST_CHECK( order.GetChanges()[3].m_isEnabled );

    order.SetAllEnabled( true );
    BOOST_CHECK_EQUAL( order.GetEnabledCount(), 4 );
}


BOOST_AUTO_TEST_CASE( UnmatchedRowsAreNeverEnabled )
{
    ECO_CHANGE_ORDER order = makeOrder();
    order.AddUnmatched( wxS( "J1" ), wxS( "board.kicad_pcb" ), wxS( "No symbol for footprint J1" ) );

    BOOST_CHECK_EQUAL( order.GetChanges().size(), 5u );
    BOOST_CHECK_EQUAL( order.GetResolvableCount(), 4 );
    BOOST_CHECK( order.GetChanges()[4].m_check == ECO_STATUS::FAILED );

    order.SetAllEnabled( true );
    BOOST_CHECK( !order.GetChanges()[4].m_isEnabled );
    order.SetKindEnabled( ECO_KIND::UNMATCHED, true );
    BOOST_CHECK( !order.GetChanges()[4].m_isEnabled );
    order.InvertEnabled( { 4 } );
    BOOST_CHECK( !order.GetChanges()[4].m_isEnabled );
}


BOOST_AUTO_TEST_CASE( ValidateFillsCheck )
{
    ECO_CHANGE_ORDER order = makeOrder();
    order.AddUnmatched( wxS( "J1" ), wxS( "board.kicad_pcb" ), wxS( "No symbol for footprint J1" ) );

    // The world has moved on: C2 -> C30 is no longer a change, the rest are
    ECO_CHANGE_ORDER fresh;
    fresh.Propose( makeDesignatorChange( wxS( "C1" ), wxS( "C29" ) ) );
    fresh.Propose( makeDesignatorChange( wxS( "R1" ), wxS( "R7" ) ) );
    fresh.Propose( makeValueChange( wxS( "U1" ), wxS( "LM358" ) ) );

    order.ApplyValidation( fresh );

    BOOST_CHECK( order.GetChanges()[0].m_check == ECO_STATUS::OK );
    BOOST_CHECK( order.GetChanges()[1].m_check == ECO_STATUS::FAILED );
    BOOST_CHECK( order.GetChanges()[2].m_check == ECO_STATUS::OK );
    BOOST_CHECK( order.GetChanges()[3].m_check == ECO_STATUS::OK );
    BOOST_CHECK( order.GetChanges()[4].m_check == ECO_STATUS::FAILED );
    BOOST_CHECK_EQUAL( order.GetChanges()[1].m_message, wxS( "No longer applies" ) );
    BOOST_CHECK_EQUAL( order.GetErrorCount(), 2 );
}


BOOST_AUTO_TEST_CASE( ExecuteAppliesTheEnabledRows )
{
    ECO_CHANGE_ORDER order = makeOrder();
    order.SetEnabled( { 1 }, false ); // C2 -> C30 is switched off

    std::vector<wxString> applied;

    // The updater, run for real, proposes every change it would make and makes the ones that are enabled
    order.Execute(
            [&]()
            {
                BOOST_CHECK( order.GetMode() == ECO_CHANGE_ORDER::MODE::APPLY );

                for( const ECO_CHANGE& change :
                     { makeDesignatorChange( wxS( "C1" ), wxS( "C29" ) ),
                       makeDesignatorChange( wxS( "C2" ), wxS( "C30" ) ),
                       makeDesignatorChange( wxS( "R1" ), wxS( "R7" ) ), makeValueChange( wxS( "U1" ), wxS( "LM358" ) ),
                       // a change nobody was shown is not made
                       makeValueChange( wxS( "U9" ), wxS( "X" ) ) } )
                {
                    if( order.Propose( change ) )
                        applied.push_back( change.m_affectedObject );
                }
            } );

    BOOST_CHECK( order.GetMode() == ECO_CHANGE_ORDER::MODE::COLLECT );
    BOOST_CHECK( order.HasExecuted() );

    BOOST_REQUIRE_EQUAL( applied.size(), 3u );
    BOOST_CHECK_EQUAL( applied[0], wxS( "C1 -> C29" ) );
    BOOST_CHECK_EQUAL( applied[1], wxS( "R1 -> R7" ) );
    BOOST_CHECK_EQUAL( applied[2], wxS( "U1" ) );

    BOOST_CHECK( order.GetChanges()[0].m_done == ECO_STATUS::OK );
    BOOST_CHECK( order.GetChanges()[1].m_done == ECO_STATUS::NOT_RUN ); // disabled: untouched
    BOOST_CHECK( order.GetChanges()[2].m_done == ECO_STATUS::OK );
    BOOST_CHECK( order.GetChanges()[3].m_done == ECO_STATUS::OK );
    BOOST_CHECK_EQUAL( order.GetErrorCount(), 0 );
}


BOOST_AUTO_TEST_CASE( ExecuteFlagsAnEnabledRowTheUpdaterNeverReached )
{
    ECO_CHANGE_ORDER order = makeOrder();

    order.Execute(
            [&]()
            {
                order.Propose( makeDesignatorChange( wxS( "C1" ), wxS( "C29" ) ) );
            } );

    BOOST_CHECK( order.GetChanges()[0].m_done == ECO_STATUS::OK );
    BOOST_CHECK( order.GetChanges()[1].m_done == ECO_STATUS::FAILED );
    BOOST_CHECK_EQUAL( order.GetErrorCount(), 3 );
}


BOOST_AUTO_TEST_CASE( LogLineFormat )
{
    BOOST_CHECK_EQUAL( ECO_CHANGE_ORDER::FormatLogLine( makeDesignatorChange( wxS( "C1" ), wxS( "C29" ) ) ),
                       wxS( "Change Component Designator: OldDesignator=C1 NewDesignator=C29" ) );

    ECO_CHANGE_ORDER order = makeOrder();
    order.SetEnabled( { 1 }, false );
    order.Execute(
            [&]()
            {
                order.Propose( makeDesignatorChange( wxS( "C1" ), wxS( "C29" ) ) );
                order.Propose( makeValueChange( wxS( "U1" ), wxS( "LM358" ) ) );
            } );

    // One line per change that was made, and none for the rows that were off or not reached
    std::vector<wxString> lines = order.GetLogLines();
    BOOST_REQUIRE_EQUAL( lines.size(), 2u );
    BOOST_CHECK_EQUAL( lines[0], wxS( "Change Component Designator: OldDesignator=C1 NewDesignator=C29" ) );
    BOOST_CHECK_EQUAL( lines[1], wxS( "Change Component Value: Designator=U1 NewValue=LM358" ) );
}


BOOST_AUTO_TEST_CASE( LogFileNameAndAppend )
{
    wxDateTime time( 29, wxDateTime::Nov, 2026, 14, 2, 33 );

    BOOST_CHECK_EQUAL( ECO_CHANGE_ORDER::GetLogFileName( wxS( "demo" ), true, time ),
                       wxS( "demo SCH ECO 2026-11-29 14-02-33.LOG" ) );
    BOOST_CHECK_EQUAL( ECO_CHANGE_ORDER::GetLogFileName( wxS( "demo" ), false, time ),
                       wxS( "demo PCB ECO 2026-11-29 14-02-33.LOG" ) );

    wxString path = wxFileName::CreateTempFileName( wxS( "eco" ) );
    BOOST_REQUIRE( ECO_CHANGE_ORDER::AppendToLog( path, { wxS( "first" ), wxS( "second" ) } ) );
    BOOST_REQUIRE( ECO_CHANGE_ORDER::AppendToLog( path, { wxS( "third" ) } ) );

    wxFFile  file( path, wxS( "rb" ) );
    wxString content;
    BOOST_REQUIRE( file.ReadAll( &content ) );
    file.Close();
    wxRemoveFile( path );

    BOOST_CHECK_EQUAL( content, wxS( "first\r\nsecond\r\nthird\r\n" ) );
}


BOOST_AUTO_TEST_CASE( ReportListsGroupsAndFiltersErrors )
{
    ECO_CHANGE_ORDER order = makeOrder();
    order.SetEnabled( { 1 }, false );
    order.GetChanges()[2].m_check = ECO_STATUS::FAILED;
    order.GetChanges()[2].m_message = wxS( "No longer applies" );

    wxString report = order.FormatReport( wxS( "Title" ) );
    BOOST_CHECK( report.StartsWith( wxS( "Title\n" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Change Component Designators (3)\n" ) ) );
    BOOST_CHECK( report.Contains( wxS( "[x] Modify | C1 -> C29 | In | sheet.kicad_sch" ) ) );
    BOOST_CHECK( report.Contains( wxS( "[ ] Modify | C2 -> C30" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Change Component Values (1)" ) ) );

    wxString errors = order.FormatReport( wxS( "Title" ), true );
    BOOST_CHECK( errors.Contains( wxS( "R1 -> R7" ) ) );
    BOOST_CHECK( !errors.Contains( wxS( "C1 -> C29" ) ) );
    BOOST_CHECK( !errors.Contains( wxS( "Change Component Values" ) ) );
}


BOOST_AUTO_TEST_CASE( AFootprintUpdatedFromItsLibraryIsAChangePhysicalFootprintsRow )
{
    // Update From PCB Libraries (#303): Altium's group is "Change Physical Footprints", one Modify row per component
    ECO_CHANGE change;
    change.m_kind = ECO_KIND::CHANGE_PHYSICAL_FOOTPRINT;
    change.m_action = ECO_ACTION::MODIFY;
    change.m_affectedObject = wxS( "Designator1" );
    change.m_affectedDocument = wxS( "board.kicad_pcb" );
    change.m_logParameters = { { wxS( "Designator" ), wxS( "Designator1" ) }, { wxS( "Footprint" ), wxS( "TO-92" ) } };

    ECO_CHANGE_ORDER order;
    order.Propose( change );

    BOOST_CHECK_EQUAL( order.GetGroupTitle( ECO_KIND::CHANGE_PHYSICAL_FOOTPRINT ),
                       wxString( wxS( "Change Physical Footprints (1)" ) ) );
    BOOST_CHECK_EQUAL( ECO_CHANGE_ORDER::FormatLogLine( change ),
                       wxString( wxS( "Change Physical Footprint: Designator=Designator1 Footprint=TO-92" ) ) );
}


BOOST_AUTO_TEST_SUITE_END()
