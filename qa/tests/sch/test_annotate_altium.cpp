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
 * @file test_annotate_altium.cpp
 * The Altium-style annotation of a schematic: the four processing orders, the proposed change list, locked
 * designators, the resets, the record file and the change order the list becomes.
 *
 * The sheet is a grid of six one-pin symbols, three columns by two rows, none annotated:
 *
 *     a b c        (top row, small Y)
 *     d e f        (bottom row)
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <qa_utils/file_utils.h>
#include "eeschema_test_utils.h"

#include <eco/eco_change_order.h>
#include <sch_annotation_plan.h>
#include <sch_screen.h>
#include <sch_sheet_path.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <wildcards_and_files_ext.h>

#include <map>
#include <set>


namespace
{
class ANNOTATE_ALTIUM_FIXTURE : public KI_TEST::SCHEMATIC_TEST_FIXTURE
{
public:
    ANNOTATE_ALTIUM_FIXTURE()
    {
        LoadSchematic( wxFileName( wxString( KI_TEST::GetEeschemaTestDataDir() )
                                   + wxS( "annotate_orders/annotate_orders." )
                                   + FILEEXT::KiCadSchematicFileExtension ) );
        m_path = m_schematic->Hierarchy().at( 0 );

        for( SCH_ITEM* item : m_path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            // The symbols are a, b, c, d, e, f by the last digit of their ids
            m_symbols[symbol->m_Uuid.AsString().Last()] = symbol;
        }

        BOOST_REQUIRE_EQUAL( m_symbols.size(), 6 );
    }

    SCH_SYMBOL* Symbol( char aName ) { return m_symbols.at( static_cast<wxUniChar>( aName - 'a' + '1' ) ); }

    wxString Designator( char aName ) { return Symbol( aName )->GetRef( &m_path ); }

    void SetDesignator( char aName, const wxString& aReference ) { Symbol( aName )->SetRef( &m_path, aReference ); }

    /// The designators the plan proposes, by symbol name, as a string like "a=TP1 b=TP2"
    std::string Proposed( const std::vector<SCH_ANNOTATION_CHANGE>& aChanges )
    {
        std::map<char, wxString> byName;

        for( const SCH_ANNOTATION_CHANGE& change : aChanges )
        {
            for( char name = 'a'; name <= 'f'; ++name )
            {
                if( Symbol( name )->m_Uuid == change.m_symbolId )
                    byName[name] = change.m_proposedDesignator;
            }
        }

        std::string text;

        for( const auto& [name, designator] : byName )
            text += ( text.empty() ? "" : " " ) + std::string( 1, name ) + "=" + designator.ToStdString();

        return text;
    }

    std::vector<SCH_ANNOTATION_CHANGE> Plan( ANNOTATE_ORDER_T aOrder )
    {
        SCH_ANNOTATE_OPTIONS options;

        options.m_order = aOrder;
        return PlanAnnotation( *m_schematic, options );
    }

    void Apply( const std::vector<SCH_ANNOTATION_CHANGE>& aChanges, ECO_CHANGE_ORDER* aOrder = nullptr )
    {
        ApplyAnnotationChanges( *m_schematic, aChanges, aOrder, nullptr );
    }

    void AnnotateAll() { Apply( Plan( SORT_BY_Y_POSITION ) ); }

    SCH_SHEET_PATH                   m_path;
    std::map<wxUniChar, SCH_SYMBOL*> m_symbols;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( AnnotateAltium, ANNOTATE_ALTIUM_FIXTURE )


BOOST_AUTO_TEST_CASE( AcrossThenDown )
{
    // Rows from the top, each from left to right
    BOOST_CHECK_EQUAL( Proposed( Plan( SORT_BY_Y_POSITION ) ), "a=TP1 b=TP2 c=TP3 d=TP4 e=TP5 f=TP6" );
}


BOOST_AUTO_TEST_CASE( ByDesignatorLocationOrdersByWhereTheDesignatorsAre )
{
    // a's designator moved past f, and f's before a: by part location nothing changes, by designator location a and f
    // trade places in the order (#230)
    const VECTOR2I offset( schIUScale.mmToIU( 1 ), schIUScale.mmToIU( 1 ) );

    Symbol( 'a' )->GetField( FIELD_T::REFERENCE )->SetPosition( Symbol( 'f' )->GetPosition() + offset );
    Symbol( 'f' )->GetField( FIELD_T::REFERENCE )->SetPosition( Symbol( 'a' )->GetPosition() - offset );

    SCH_ANNOTATE_OPTIONS options;
    options.m_order = SORT_BY_Y_POSITION;

    // Part location is the default, as annotation was before
    BOOST_CHECK( !options.m_isByDesignatorLocation );
    BOOST_CHECK_EQUAL( Proposed( PlanAnnotation( *m_schematic, options ) ), "a=TP1 b=TP2 c=TP3 d=TP4 e=TP5 f=TP6" );

    options.m_isByDesignatorLocation = true;
    BOOST_CHECK_EQUAL( Proposed( PlanAnnotation( *m_schematic, options ) ), "a=TP6 b=TP2 c=TP3 d=TP4 e=TP5 f=TP1" );

    // The other order goes by the designators too: down each column from the left
    options.m_order = SORT_BY_X_POSITION;
    SCH_ANNOTATE_OPTIONS byPartOptions;
    byPartOptions.m_order = SORT_BY_X_POSITION;
    const std::string byPart = Proposed( PlanAnnotation( *m_schematic, byPartOptions ) );
    BOOST_CHECK_NE( Proposed( PlanAnnotation( *m_schematic, options ) ), byPart );
}


BOOST_AUTO_TEST_CASE( AcrossThenUp )
{
    // Rows from the bottom, each from left to right
    BOOST_CHECK_EQUAL( Proposed( Plan( SORT_BY_Y_POSITION_UP ) ), "a=TP4 b=TP5 c=TP6 d=TP1 e=TP2 f=TP3" );
}


BOOST_AUTO_TEST_CASE( DownThenAcross )
{
    // Columns from the left, each from top to bottom
    BOOST_CHECK_EQUAL( Proposed( Plan( SORT_BY_X_POSITION ) ), "a=TP1 b=TP3 c=TP5 d=TP2 e=TP4 f=TP6" );
}


BOOST_AUTO_TEST_CASE( UpThenAcross )
{
    // Columns from the left, each from bottom to top
    BOOST_CHECK_EQUAL( Proposed( Plan( SORT_BY_X_POSITION_UP ) ), "a=TP2 b=TP4 c=TP6 d=TP1 e=TP3 f=TP5" );
}


BOOST_AUTO_TEST_CASE( PlanLeavesTheSchematicAlone )
{
    BOOST_CHECK_EQUAL( Plan( SORT_BY_Y_POSITION ).size(), 6 );

    for( char name = 'a'; name <= 'f'; ++name )
        BOOST_CHECK_EQUAL( Designator( name ), "TP?" );
}


BOOST_AUTO_TEST_CASE( StartIndex )
{
    SCH_ANNOTATE_OPTIONS options;

    options.m_startIndex = 10;
    BOOST_CHECK_EQUAL( Proposed( PlanAnnotation( *m_schematic, options ) ),
                       "a=TP10 b=TP11 c=TP12 d=TP13 e=TP14 f=TP15" );
}


BOOST_AUTO_TEST_CASE( AnnotationKeepsWhatIsThereAndNumbersTheRest )
{
    SetDesignator( 'e', wxS( "TP2" ) );

    // e keeps TP2, so the others skip it and nothing is proposed for e
    BOOST_CHECK_EQUAL( Proposed( Plan( SORT_BY_Y_POSITION ) ), "a=TP1 b=TP3 c=TP4 d=TP5 f=TP6" );

    AnnotateAll();
    BOOST_CHECK_EQUAL( Designator( 'e' ), "TP2" );
    BOOST_CHECK_EQUAL( Designator( 'f' ), "TP6" );
    BOOST_CHECK( Plan( SORT_BY_Y_POSITION ).empty() );
}


BOOST_AUTO_TEST_CASE( LockedDesignatorIsKeptAndNotTaken )
{
    SetDesignator( 'c', wxS( "TP1" ) );
    Symbol( 'c' )->SetLocked( true );

    SCH_ANNOTATE_OPTIONS options;

    BOOST_CHECK_EQUAL( Proposed( PlanAnnotation( *m_schematic, options ) ), "a=TP2 b=TP3 d=TP4 e=TP5 f=TP6" );

    // Not protecting, c is numbered too, but it is annotated, so it still keeps TP1
    options.m_isProtectingLocked = false;
    BOOST_CHECK_EQUAL( Proposed( PlanAnnotation( *m_schematic, options ) ), "a=TP2 b=TP3 d=TP4 e=TP5 f=TP6" );
}


BOOST_AUTO_TEST_CASE( SheetsLeftAloneAreNotAnnotated )
{
    SCH_ANNOTATE_OPTIONS options;

    options.m_ignoredSheets.insert( m_path.Path() );
    BOOST_CHECK( PlanAnnotation( *m_schematic, options ).empty() );
}


BOOST_AUTO_TEST_CASE( SheetsLeftOutAreRememberedByThePathOfEach )
{
    // The project keeps the sheets left out, and finds them again in the schematic (#230)
    const KIID_PATH     kept = m_path.Path();
    KIID_PATH           deleted = kept;
    std::set<KIID_PATH> ignored = { kept };

    deleted.push_back( KIID() );
    ignored.insert( deleted );

    const std::vector<wxString> stored = IgnoredSheetsForProject( ignored );
    BOOST_CHECK_EQUAL( stored.size(), 2u );

    // A sheet no longer in the schematic is dropped; the one still there is left out again
    const std::set<KIID_PATH> restored = IgnoredSheetsFromProject( stored, { kept } );
    BOOST_CHECK_EQUAL( restored.size(), 1u );
    BOOST_CHECK( restored.contains( kept ) );

    // And annotation leaves it alone, as the dialog's run would
    SCH_ANNOTATE_OPTIONS options;
    options.m_ignoredSheets = restored;
    BOOST_CHECK( PlanAnnotation( *m_schematic, options ).empty() );

    // Nothing kept, nothing left out
    BOOST_CHECK( IgnoredSheetsFromProject( {}, { kept } ).empty() );
    BOOST_CHECK( IgnoredSheetsForProject( {} ).empty() );
}


BOOST_AUTO_TEST_CASE( ResetAllClearsEveryDesignatorButTheLocked )
{
    AnnotateAll();
    BOOST_CHECK_EQUAL( Designator( 'a' ), "TP1" );

    SCH_ANNOTATE_OPTIONS options;

    std::vector<SCH_ANNOTATION_CHANGE> changes = PlanResetAll( *m_schematic, options );

    BOOST_CHECK_EQUAL( changes.size(), 6 );
    BOOST_CHECK_EQUAL( Proposed( changes ), "a=TP? b=TP? c=TP? d=TP? e=TP? f=TP?" );

    Symbol( 'd' )->SetLocked( true );
    changes = PlanResetAll( *m_schematic, options );
    BOOST_CHECK_EQUAL( changes.size(), 5 );

    Apply( changes );
    BOOST_CHECK_EQUAL( Designator( 'a' ), "TP?" );
    BOOST_CHECK_EQUAL( Designator( 'd' ), "TP4" );

    // Nothing left to reset but the locked one
    BOOST_CHECK( PlanResetAll( *m_schematic, options ).empty() );
}


BOOST_AUTO_TEST_CASE( ResetDuplicatesKeepsTheFirst )
{
    SetDesignator( 'a', wxS( "TP1" ) );
    SetDesignator( 'b', wxS( "TP1" ) );
    SetDesignator( 'c', wxS( "TP2" ) );

    SCH_ANNOTATE_OPTIONS options;

    BOOST_CHECK_EQUAL( Proposed( PlanResetDuplicates( *m_schematic, options ) ), "b=TP?" );

    // A locked symbol is first of all, whatever its place
    Symbol( 'b' )->SetLocked( true );
    BOOST_CHECK_EQUAL( Proposed( PlanResetDuplicates( *m_schematic, options ) ), "a=TP?" );

    Apply( PlanResetDuplicates( *m_schematic, options ) );
    BOOST_CHECK_EQUAL( Designator( 'a' ), "TP?" );
    BOOST_CHECK_EQUAL( Designator( 'b' ), "TP1" );
    BOOST_CHECK( PlanResetDuplicates( *m_schematic, options ).empty() );
}


BOOST_AUTO_TEST_CASE( BackAnnotationFromARecord )
{
    AnnotateAll();

    std::vector<std::pair<wxString, wxString>> record =
            ParseAnnotationRecord( wxS( "TP1 TP2\r\nTP2 TP1\r\nTP9 TP3\r\n" ) );

    BOOST_REQUIRE_EQUAL( record.size(), 3 );

    std::vector<wxString>              skipped;
    std::vector<SCH_ANNOTATION_CHANGE> changes = PlanBackAnnotationFromRecord( *m_schematic, record, &skipped );

    // The two are swapped at once, and TP9 is on no symbol
    BOOST_CHECK_EQUAL( Proposed( changes ), "a=TP2 b=TP1" );
    BOOST_CHECK_EQUAL( skipped.size(), 1 );

    Apply( changes );
    BOOST_CHECK_EQUAL( Designator( 'a' ), "TP2" );
    BOOST_CHECK_EQUAL( Designator( 'b' ), "TP1" );
}


BOOST_AUTO_TEST_CASE( ChangeOrderRowsAndEnabling )
{
    std::vector<SCH_ANNOTATION_CHANGE> changes = Plan( SORT_BY_Y_POSITION );
    ECO_CHANGE_ORDER                   order = BuildAnnotationChangeOrder( changes );

    BOOST_REQUIRE_EQUAL( order.GetChanges().size(), 6 );
    BOOST_CHECK( order.GetChanges()[0].m_kind == ECO_KIND::CHANGE_DESIGNATOR );
    BOOST_CHECK_EQUAL( order.GetChanges()[0].m_affectedObject, "TP? -> TP1" );
    BOOST_CHECK_EQUAL( order.GetChanges()[0].m_affectedDocument, "annotate_orders.kicad_sch" );
    BOOST_CHECK_EQUAL( ECO_CHANGE_ORDER::FormatLogLine( order.GetChanges()[0] ),
                       "Change Component Designator: OldDesignator=TP? NewDesignator=TP1" );

    // Execute makes only the enabled rows: the second, b, is switched off and stays unannotated
    order.SetEnabled( { 1 }, false );
    order.Execute(
            [&]()
            {
                Apply( changes, &order );
            } );

    BOOST_CHECK_EQUAL( Designator( 'a' ), "TP1" );
    BOOST_CHECK_EQUAL( Designator( 'b' ), "TP?" );
    BOOST_CHECK_EQUAL( Designator( 'c' ), "TP3" );
    BOOST_CHECK_EQUAL( order.GetErrorCount(), 0 );
}


BOOST_AUTO_TEST_SUITE_END()


namespace
{
/**
 * A two-unit LM2903 spread over two sheets: U1 unit A annotated on the root sheet, unit B unannotated beside it, and
 * unit C unannotated on the sub-sheet. Symbols 1, 2 and 3 by the last digit of their ids.
 */
class COMPLETE_PACKAGES_FIXTURE : public KI_TEST::SCHEMATIC_TEST_FIXTURE
{
public:
    COMPLETE_PACKAGES_FIXTURE()
    {
        LoadSchematic( wxFileName( wxString( KI_TEST::GetEeschemaTestDataDir() )
                                   + wxS( "annotate_complete_packages/annotate_complete_packages." )
                                   + FILEEXT::KiCadSchematicFileExtension ) );
    }

    /// The designators the plan proposes, as "2=U1B 3=U1C", with the symbols whose designators it keeps left out
    std::string Proposed( PACKAGE_COMPLETION aCompletion )
    {
        SCH_ANNOTATE_OPTIONS options;
        options.m_packageCompletion = aCompletion;
        return Proposed( options );
    }

    std::string Proposed( const SCH_ANNOTATE_OPTIONS& options )
    {
        std::map<wxUniChar, wxString> byName;

        for( const SCH_ANNOTATION_CHANGE& change : PlanAnnotation( *m_schematic, options ) )
            byName[change.m_symbolId.AsString().Last()] = change.m_proposedDesignator;

        std::string text;

        for( const auto& [name, designator] : byName )
            text += ( text.empty() ? "" : " " ) + wxString( name ).ToStdString() + "=" + designator.ToStdString();

        return text;
    }

    KIID_PATH RootSheet() { return m_schematic->Hierarchy().at( 0 ).Path(); }
    KIID_PATH SubSheet() { return m_schematic->Hierarchy().at( 1 ).Path(); }
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( AnnotateCompletePackages, COMPLETE_PACKAGES_FIXTURE )


// KiCad's own behavior and the default: a new unit joins any package with its unit free
BOOST_AUTO_TEST_CASE( WholeProjectCompletesThePackageOnAnotherSheet )
{
    BOOST_CHECK( SCH_ANNOTATE_OPTIONS().m_packageCompletion == PACKAGE_COMPLETION::WHOLE_PROJECT );
    BOOST_CHECK_EQUAL( Proposed( PACKAGE_COMPLETION::WHOLE_PROJECT ), "2=U1B 3=U1C" );
}


// U1 lies wholly on the root sheet: unit B beside it joins it, unit C on the sub-sheet starts a package of its own
BOOST_AUTO_TEST_CASE( PerSheetCompletesOnlyThePackageOnItsSheet )
{
    BOOST_CHECK_EQUAL( Proposed( PACKAGE_COMPLETION::PER_SHEET ), "2=U1B 3=U2C" );
}


// U1 is left as it is; the two new units make a new package together
BOOST_AUTO_TEST_CASE( NoneLeavesExistingPackagesAlone )
{
    BOOST_CHECK_EQUAL( Proposed( PACKAGE_COMPLETION::NONE ), "2=U2B 3=U2C" );
}


BOOST_AUTO_TEST_SUITE_END()


// Altium's per-sheet Start Index, beside the numbering method: the method fills each sheet's start, and a sheet's own
// start wins (#230)
BOOST_FIXTURE_TEST_SUITE( AnnotateSheetStartIndexes, COMPLETE_PACKAGES_FIXTURE )


BOOST_AUTO_TEST_CASE( ASheetStartsItsNumbersWhereItsStartIndexSays )
{
    SCH_ANNOTATE_OPTIONS options;

    // From 50 on the sub-sheet, unit C cannot join U1 and starts U50
    options.m_sheetStartIndexes[SubSheet()] = 50;
    BOOST_CHECK_EQUAL( Proposed( options ), "2=U1B 3=U50C" );
}


// A sheet without a start of its own numbers exactly as the method would. Continuously, that is the lowest unused
// number from the start index: from 10 on the root sheet, unit B takes U10, and the sub-sheet's unit C takes U1, whose
// unit C is free, as it does with no starts at all.
BOOST_AUTO_TEST_CASE( ASheetWithoutAStartNumbersAsTheMethodWould )
{
    SCH_ANNOTATE_OPTIONS options;

    BOOST_CHECK_EQUAL( Proposed( options ), "2=U1B 3=U1C" );

    options.m_sheetStartIndexes[RootSheet()] = 10;
    BOOST_CHECK_EQUAL( Proposed( options ), "2=U10B 3=U1C" );

    // By sheet number x 100, the sub-sheet keeps its 201 while the root sheet starts at 7
    options.m_numbering = SHEET_NUMBER_X_100;
    options.m_sheetStartIndexes[RootSheet()] = 7;
    BOOST_CHECK_EQUAL( Proposed( options ), "2=U7B 3=U201C" );
}


BOOST_AUTO_TEST_CASE( ASheetsOwnStartWinsOverTheNumberingMethod )
{
    SCH_ANNOTATE_OPTIONS options;
    options.m_numbering = SHEET_NUMBER_X_100;

    // The method alone: sheet 1 from 101, sheet 2 from 201
    BOOST_CHECK_EQUAL( Proposed( options ), "2=U101B 3=U201C" );

    // The sub-sheet's own start wins, and the root sheet keeps out of its range, a hundred wide (#1363)
    options.m_sheetStartIndexes[SubSheet()] = 7;
    BOOST_CHECK_EQUAL( Proposed( options ), "2=U107B 3=U7C" );
}


// Starts that overlap, or that send a sheet below numbers another has taken, never give a designator twice
BOOST_AUTO_TEST_CASE( NoDesignatorIsGivenTwice )
{
    for( PACKAGE_COMPLETION completion :
         { PACKAGE_COMPLETION::NONE, PACKAGE_COMPLETION::PER_SHEET, PACKAGE_COMPLETION::WHOLE_PROJECT } )
    {
        for( int rootStart : { 1, 10 } )
        {
            for( int subStart : { 0, 1, 10 } )
            {
                SCH_ANNOTATE_OPTIONS options;
                options.m_packageCompletion = completion;
                options.m_sheetStartIndexes[RootSheet()] = rootStart;

                if( subStart > 0 )
                    options.m_sheetStartIndexes[SubSheet()] = subStart;

                // Every symbol's designator with its unit, the proposed one where the plan changes it
                std::map<KIID, wxString> designators;

                for( const SCH_SHEET_PATH& path : m_schematic->Hierarchy() )
                {
                    for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
                    {
                        SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );
                        designators[symbol->m_Uuid] =
                                symbol->GetRef( &path ) + symbol->SubReference( symbol->GetUnitSelection( &path ) );
                    }
                }

                for( const SCH_ANNOTATION_CHANGE& change : PlanAnnotation( *m_schematic, options ) )
                    designators[change.m_symbolId] = change.m_proposedDesignator;

                std::set<wxString> seen;

                for( const auto& [id, designator] : designators )
                {
                    BOOST_CHECK_MESSAGE( !designator.Contains( wxS( "?" ) ), designator << " is unannotated" );
                    BOOST_CHECK_MESSAGE( seen.insert( designator ).second,
                                         designator << " given twice, completion " << static_cast<int>( completion )
                                                    << ", root from " << rootStart << ", sub from " << subStart );
                }
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( TheProjectKeepsTheStartsOfTheSheetsStillThere )
{
    std::map<KIID_PATH, int> starts{ { RootSheet(), 10 }, { SubSheet(), 300 } };

    std::vector<wxString> stored = SheetStartIndexesForProject( starts );
    BOOST_CHECK_EQUAL( stored.size(), 2u );

    // A sheet gone from the hierarchy, and a broken entry, are dropped
    stored.push_back( wxS( "/00000000-0000-0000-0000-000000000099 5" ) );
    stored.push_back( wxS( "nonsense" ) );

    const std::map<KIID_PATH, int> read = SheetStartIndexesFromProject( stored, { RootSheet(), SubSheet() } );
    BOOST_CHECK( read == starts );
}


BOOST_AUTO_TEST_SUITE_END()
