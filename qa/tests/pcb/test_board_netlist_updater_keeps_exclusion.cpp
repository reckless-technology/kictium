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

// Updating the board from the schematic and a footprint its library keeps out of the placement file, the bill of
// materials or the assembly.  The netlist carries a bare flag, so a symbol that says nothing and one that says
// "include" read the same.

#include <board.h>
#include <footprint.h>
#include <eco/eco_change_order.h>
#include <footprint_library_adapter.h>
#include <lib_id.h>
#include <libraries/library_manager.h>
#include <libraries/library_table.h>
#include <netlist_reader/board_netlist_updater.h>
#include <netlist_reader/netlist_reader.h>
#include <netlist_reader/pcb_netlist.h>
#include <api/headless_pcb_context.h>
#include <pgm_base.h>
#include <project.h>
#include <project_pcb.h>
#include <reporter.h>
#include <settings/settings_manager.h>
#include <tool/tool_manager.h>
#include <pcb_utils/board_test_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/tokenzr.h>


namespace
{

const int ALL_THREE = FP_EXCLUDE_FROM_POS_FILES | FP_EXCLUDE_FROM_BOM | FP_DNP;


void writeFile( const wxString& aPath, const wxString& aText )
{
    wxFFile file( aPath, wxS( "wb" ) );
    BOOST_REQUIRE( file.Write( aText, wxConvUTF8 ) );
}


LIB_ID testLibId( const wxString& aName )
{
    return LIB_ID( wxS( "TestLib" ), aName );
}


/**
 * The lines of a report that speak of one of the three attributes, in the words of a real run, so that a dry run
 * and a real one can be compared.
 */
wxString attributeLines( const wxString& aReport )
{
    wxString          result;
    wxStringTokenizer lines( aReport, wxS( "\n" ) );

    while( lines.HasMoreTokens() )
    {
        wxString line = lines.GetNextToken();

        if( !line.Contains( wxS( "exclude from" ) ) && !line.Contains( wxS( "Do not place" ) ) )
            continue;

        if( line.StartsWith( wxS( "Add " ) ) )
            line = wxS( "Added " ) + line.Mid( 4 );
        else if( line.StartsWith( wxS( "Remove " ) ) )
            line = wxS( "Removed " ) + line.Mid( 7 );

        result << line << wxS( "\n" );
    }

    return result;
}


/// A project whose library TestLib holds a test point that carries all three attributes and a plain one
struct EXCLUSION_FIXTURE
{
    EXCLUSION_FIXTURE()
    {
        m_directory = wxFileName::CreateTempFileName( wxS( "kictium-exclusion" ) );
        wxRemoveFile( m_directory );
        BOOST_REQUIRE( wxFileName::Mkdir( m_directory + wxS( "/TestLib.pretty" ), 0777, wxPATH_MKDIR_FULL ) );

        writeLibraryFootprint( wxS( "TestPoint" ), wxS( "(attr exclude_from_pos_files exclude_from_bom dnp)" ) );
        writeLibraryFootprint( wxS( "Plain" ), wxS( "(attr smd)" ) );
        writeFile( m_directory + wxS( "/fp-lib-table" ),
                   wxS( "(fp_lib_table (version 7)\n  (lib (name \"TestLib\")(type \"KiCad\")(uri \"" ) + m_directory
                           + wxS( "/TestLib.pretty\")(options \"\")(descr \"\")))\n" ) );
        writeFile( m_directory + wxS( "/exclusion.kicad_pro" ), wxS( "{}\n" ) );

        m_settingsManager.LoadProject( m_directory + wxS( "/exclusion.kicad_pro" ) );
        m_board = std::make_unique<BOARD>();
        m_board->SetProject( &m_settingsManager.Prj() );
        Pgm().GetLibraryManager().LoadProjectTables( m_directory, { LIBRARY_TABLE_TYPE::FOOTPRINT } );

        FOOTPRINT_LIBRARY_ADAPTER* adapter = PROJECT_PCB::FootprintLibAdapter( &m_settingsManager.Prj() );
        adapter->AsyncLoad();
        adapter->BlockUntilLoaded();

        m_toolMgr.SetEnvironment( m_board.get(), nullptr, nullptr, nullptr, nullptr );
        m_toolMgr.RegisterTool( new KI_TEST::DUMMY_TOOL() );
    }

    ~EXCLUSION_FIXTURE() { wxFileName::Rmdir( m_directory, wxPATH_RMDIR_RECURSIVE ); }

    void writeLibraryFootprint( const wxString& aName, const wxString& aAttributes )
    {
        writeFile( m_directory + wxS( "/TestLib.pretty/" ) + aName + wxS( ".kicad_mod" ),
                   wxS( "(footprint \"" ) + aName + wxS( "\" (layer \"F.Cu\")\n  " ) + aAttributes
                           + wxS( "\n  (pad \"1\" smd circle (at 0 0) (size 1 1) (layers \"F.Cu\")))\n" ) );
    }

    FOOTPRINT* addBoardFootprint( const wxString& aReference, const wxString& aName, int aAttributes )
    {
        FOOTPRINT* footprint = new FOOTPRINT( m_board.get() );
        footprint->SetReference( aReference );
        footprint->SetValue( aName );
        footprint->SetFPID( testLibId( aName ) );
        footprint->SetAttributes( aAttributes );
        m_board->Add( footprint );
        return footprint;
    }

    /// A symbol whose footprint is aName of TestLib.  It says nothing unless aExcludes
    COMPONENT* addSymbol( const wxString& aReference, const wxString& aName, bool aExcludes = false )
    {
        COMPONENT* component =
                new COMPONENT( testLibId( aName ), aReference, aName, KIID_PATH(), std::vector<KIID>{ KIID() } );

        if( aExcludes )
        {
            component->SetProperties( { { wxS( "exclude_from_pos_files" ), wxEmptyString },
                                        { wxS( "exclude_from_bom" ), wxEmptyString },
                                        { wxS( "dnp" ), wxEmptyString } } );
        }

        m_netlist.AddComponent( component );
        return component;
    }

    wxString update( bool aIsDryRun = false, bool aReplaceFootprints = false )
    {
        WX_STRING_REPORTER    reporter;
        BOARD_NETLIST_UPDATER updater( &m_toolMgr, m_board.get() );
        updater.SetReporter( &reporter );
        updater.SetIsDryRun( aIsDryRun );
        updater.SetWillDrag( false );
        updater.SetLookupByTimestamp( false );
        updater.SetDeleteUnusedFootprints( false );
        updater.SetReplaceFootprints( aReplaceFootprints );
        updater.SetUpdateFields( true ); // as Update PCB from Schematic, netlist import and the API do

        BOOST_REQUIRE( updater.UpdateNetlist( m_netlist ) );
        return reporter.GetMessages();
    }

    /// The change order of Update PCB Document: a dry run lists, and the enabled rows are then made
    void executeWithoutReplacements()
    {
        ECO_CHANGE_ORDER order;

        auto run = [&]( bool aIsDryRun )
        {
            BOARD_NETLIST_UPDATER updater( &m_toolMgr, m_board.get() );
            updater.SetIsDryRun( aIsDryRun );
            updater.SetWillDrag( false );
            updater.SetLookupByTimestamp( false );
            updater.SetDeleteUnusedFootprints( false );
            updater.SetReplaceFootprints( true );
            updater.SetUpdateFields( true );
            updater.SetChangeOrder( &order );
            BOOST_REQUIRE( updater.UpdateNetlist( m_netlist ) );
        };

        run( true );
        order.SetKindEnabled( ECO_KIND::CHANGE_FOOTPRINT, false );
        order.Execute(
                [&]()
                {
                    run( false );
                } );
    }

    FOOTPRINT* find( const wxString& aReference )
    {
        FOOTPRINT* footprint = m_board->FindFootprintByReference( aReference );
        BOOST_REQUIRE( footprint );
        return footprint;
    }

    wxString               m_directory;
    NETLIST                m_netlist;
    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
    TOOL_MANAGER           m_toolMgr;
};


int attributesOf( const FOOTPRINT* aFootprint )
{
    return aFootprint->GetAttributes() & ALL_THREE;
}

} // namespace


BOOST_FIXTURE_TEST_SUITE( BoardNetlistUpdaterKeepsExclusion, EXCLUSION_FIXTURE )


BOOST_AUTO_TEST_CASE( ASymbolThatExcludesSetsTheExclusion )
{
    FOOTPRINT* placedPlain = addBoardFootprint( wxS( "R1" ), wxS( "Plain" ), 0 );
    FOOTPRINT* placedPoint = addBoardFootprint( wxS( "TP1" ), wxS( "TestPoint" ), 0 );
    addSymbol( wxS( "R1" ), wxS( "Plain" ), true );
    addSymbol( wxS( "TP1" ), wxS( "TestPoint" ), true );
    addSymbol( wxS( "R2" ), wxS( "Plain" ), true );
    addSymbol( wxS( "TP2" ), wxS( "TestPoint" ), true );

    const wxString report = update();

    BOOST_CHECK_MESSAGE( attributesOf( placedPlain ) == ALL_THREE, report );
    BOOST_CHECK_MESSAGE( attributesOf( placedPoint ) == ALL_THREE, report );
    BOOST_CHECK_MESSAGE( attributesOf( find( wxS( "R2" ) ) ) == ALL_THREE, report );
    BOOST_CHECK_MESSAGE( attributesOf( find( wxS( "TP2" ) ) ) == ALL_THREE, report );
}


BOOST_AUTO_TEST_CASE( ASilentSymbolClearsWhereTheLibraryDoesNotExclude )
{
    FOOTPRINT* placed = addBoardFootprint( wxS( "R1" ), wxS( "Plain" ), ALL_THREE );
    addSymbol( wxS( "R1" ), wxS( "Plain" ) );
    addSymbol( wxS( "R2" ), wxS( "Plain" ) );

    const wxString dry = update( true );
    const wxString report = update();

    BOOST_CHECK_MESSAGE( attributesOf( placed ) == 0, report );
    BOOST_CHECK_MESSAGE( attributesOf( find( wxS( "R2" ) ) ) == 0, report );
    BOOST_CHECK( attributeLines( report ).Contains( wxS( "Removed R1" ) ) );
    BOOST_CHECK_EQUAL( attributeLines( dry ), attributeLines( report ) );
    BOOST_CHECK_EQUAL( attributeLines( update() ), wxString() );
}


BOOST_AUTO_TEST_CASE( ASilentSymbolLeavesALibraryExclusionAsTheBoardHasIt )
{
    FOOTPRINT* ticked = addBoardFootprint( wxS( "TP1" ), wxS( "TestPoint" ), ALL_THREE );
    FOOTPRINT* unticked = addBoardFootprint( wxS( "TP2" ), wxS( "TestPoint" ), 0 );
    addSymbol( wxS( "TP1" ), wxS( "TestPoint" ) );
    addSymbol( wxS( "TP2" ), wxS( "TestPoint" ) );
    addSymbol( wxS( "TP3" ), wxS( "TestPoint" ) );

    const wxString dry = update( true );
    const wxString report = update();

    BOOST_CHECK_MESSAGE( attributesOf( ticked ) == ALL_THREE, report );
    BOOST_CHECK_MESSAGE( attributesOf( unticked ) == 0, report );
    BOOST_CHECK_MESSAGE( attributesOf( find( wxS( "TP3" ) ) ) == ALL_THREE, report );
    BOOST_CHECK_EQUAL( attributeLines( report ), wxString() );
    BOOST_CHECK_EQUAL( attributeLines( dry ), wxString() );

    const wxString again = update();

    BOOST_CHECK_EQUAL( attributeLines( again ), wxString() );
    BOOST_CHECK_EQUAL( attributesOf( ticked ), ALL_THREE );
    BOOST_CHECK_EQUAL( attributesOf( unticked ), 0 );
}


// The library cannot be asked, so nothing is cleared, and the report says so only where something would have been
BOOST_AUTO_TEST_CASE( AFootprintThatCannotBeLoadedKeepsWhatItHas )
{
    FOOTPRINT* ticked = addBoardFootprint( wxS( "U1" ), wxS( "Gone" ), ALL_THREE );
    FOOTPRINT* unticked = addBoardFootprint( wxS( "U2" ), wxS( "Gone" ), 0 );
    addSymbol( wxS( "U1" ), wxS( "Gone" ) );
    addSymbol( wxS( "U2" ), wxS( "Gone" ) );

    const wxString dry = update( true );
    const wxString report = update();

    BOOST_CHECK_MESSAGE( attributesOf( ticked ) == ALL_THREE, report );
    BOOST_CHECK_EQUAL( attributesOf( unticked ), 0 );
    BOOST_CHECK( attributeLines( report ).Contains( wxS( "on U1:" ) ) );
    BOOST_CHECK( !attributeLines( report ).Contains( wxS( "U2" ) ) );
    BOOST_CHECK_EQUAL( attributeLines( dry ), attributeLines( report ) );
}


// One warning for each library footprint, however many parts and attributes it holds back
BOOST_AUTO_TEST_CASE( AFootprintThatCannotBeLoadedIsReportedOnce )
{
    for( int i : { 10, 2, 1, 3, 4, 5, 6, 7 } )
    {
        const wxString reference = wxString::Format( wxS( "U%d" ), i );
        addBoardFootprint( reference, wxS( "Gone" ), ALL_THREE );
        addSymbol( reference, wxS( "Gone" ) );
    }

    addBoardFootprint( wxS( "V1" ), wxS( "Away" ), FP_EXCLUDE_FROM_BOM );
    addSymbol( wxS( "V1" ), wxS( "Away" ) );

    const wxString dry = update( true );
    const wxString report = update();

    BOOST_CHECK_EQUAL( attributeLines( report ),
                       wxS( "Kept 'exclude from BOM' on V1: footprint 'TestLib:Away' could not be loaded to see what "
                            "its library sets.\n"
                            "Kept 'Do not place', 'exclude from BOM', 'exclude from position files' on U1, U2, U3, U4, "
                            "U5 and 3 more: footprint 'TestLib:Gone' could not be loaded to see what its library "
                            "sets.\n" ) );
    BOOST_CHECK_EQUAL( attributeLines( dry ), attributeLines( report ) );
    BOOST_CHECK_MESSAGE( report.Contains( wxS( "Total warnings: 2," ) ), report );
}


// The user unticks a replacement: the footprint that stays still takes what its symbol says
BOOST_AUTO_TEST_CASE( AnUntickedReplacementStillTakesTheSymbolsExclusion )
{
    FOOTPRINT* footprint = addBoardFootprint( wxS( "J1" ), wxS( "Plain" ), 0 );
    addSymbol( wxS( "J1" ), wxS( "TestPoint" ), true );

    executeWithoutReplacements();

    BOOST_CHECK( footprint->GetFPID() == testLibId( wxS( "Plain" ) ) );
    BOOST_CHECK_EQUAL( attributesOf( footprint ), ALL_THREE );
}


// The dry run spoke of the new footprint and listed no removal, so none is made on the one that stays
BOOST_AUTO_TEST_CASE( AnUntickedReplacementClearsNothingTheOrderDidNotList )
{
    FOOTPRINT* footprint = addBoardFootprint( wxS( "J1" ), wxS( "Plain" ), ALL_THREE );
    addSymbol( wxS( "J1" ), wxS( "TestPoint" ) );

    executeWithoutReplacements();

    BOOST_CHECK( footprint->GetFPID() == testLibId( wxS( "Plain" ) ) );
    BOOST_CHECK_EQUAL( attributesOf( footprint ), ALL_THREE );
}


BOOST_AUTO_TEST_CASE( AReplacedFootprintAnswersForItsNewLibraryFootprint )
{
    addBoardFootprint( wxS( "J1" ), wxS( "Plain" ), ALL_THREE );
    addBoardFootprint( wxS( "J2" ), wxS( "TestPoint" ), ALL_THREE );
    addSymbol( wxS( "J1" ), wxS( "TestPoint" ) );
    addSymbol( wxS( "J2" ), wxS( "Plain" ) );

    const wxString dry = update( true, true );
    const wxString report = update( false, true );

    BOOST_CHECK_MESSAGE( attributesOf( find( wxS( "J1" ) ) ) == ALL_THREE, report );
    BOOST_CHECK_MESSAGE( attributesOf( find( wxS( "J2" ) ) ) == 0, report );
    BOOST_CHECK_EQUAL( attributeLines( dry ), attributeLines( report ) );
    BOOST_CHECK_EQUAL( attributeLines( update( false, true ) ), wxString() );
}


// A variant that states a value keeps it, and one that does not follows the footprint
BOOST_AUTO_TEST_CASE( VariantsFollowAFootprintLeftAsItWas )
{
    FOOTPRINT* footprint = addBoardFootprint( wxS( "TP1" ), wxS( "TestPoint" ), ALL_THREE );
    COMPONENT* component = addSymbol( wxS( "TP1" ), wxS( "TestPoint" ) );

    m_netlist.AddVariant( wxS( "Fitted" ) );
    m_netlist.AddVariant( wxS( "Silent" ) );

    COMPONENT_VARIANT fitted( wxS( "Fitted" ) );
    fitted.m_excludedFromPosFiles = false;
    fitted.m_hasExcludedFromPosFiles = true;
    component->AddVariant( fitted );
    component->AddVariant( COMPONENT_VARIANT( wxS( "Silent" ) ) );

    update();

    BOOST_CHECK_EQUAL( attributesOf( footprint ), ALL_THREE );
    BOOST_CHECK( !footprint->GetExcludedFromPosFilesForVariant( wxS( "Fitted" ) ) );
    BOOST_CHECK( footprint->GetExcludedFromPosFilesForVariant( wxS( "Silent" ) ) );
    BOOST_CHECK_EQUAL( attributeLines( update() ), wxString() );
}


// The netlist file that Import Netlist and the API read, matched by reference
BOOST_AUTO_TEST_CASE( AnImportedNetlistFileSaysNothingEither )
{
    FOOTPRINT* ticked = addBoardFootprint( wxS( "TP1" ), wxS( "TestPoint" ), ALL_THREE );
    FOOTPRINT* plain = addBoardFootprint( wxS( "R1" ), wxS( "Plain" ), ALL_THREE );

    const wxString netlistPath = m_directory + wxS( "/exclusion.net" );
    writeFile( netlistPath, wxS( "(export (version \"E\")\n"
                                 "  (components\n"
                                 "    (comp (ref \"TP1\") (value \"TestPoint\") (footprint \"TestLib:TestPoint\")\n"
                                 "      (tstamps \"11111111-1111-1111-1111-111111111111\"))\n"
                                 "    (comp (ref \"R1\") (value \"Plain\") (footprint \"TestLib:Plain\")\n"
                                 "      (tstamps \"22222222-2222-2222-2222-222222222222\"))))\n" ) );

    std::unique_ptr<NETLIST_READER> netlistReader(
            NETLIST_READER::GetNetlistReader( &m_netlist, netlistPath, wxEmptyString ) );
    BOOST_REQUIRE( netlistReader );
    netlistReader->LoadNetlist();

    const wxString report = update( false, true );

    BOOST_CHECK_MESSAGE( attributesOf( ticked ) == ALL_THREE, report );
    BOOST_CHECK_MESSAGE( attributesOf( plain ) == 0, report );
}


// The context the API's netlist import runs in without an editor: its reader and its updater
BOOST_AUTO_TEST_CASE( TheHeadlessApiContextKeepsALibraryExclusion )
{
    addBoardFootprint( wxS( "TP1" ), wxS( "TestPoint" ), ALL_THREE );

    const wxString netlistPath = m_directory + wxS( "/exclusion.net" );
    writeFile( netlistPath, wxS( "(export (version \"E\")\n"
                                 "  (components\n"
                                 "    (comp (ref \"TP1\") (value \"TestPoint\") (footprint \"TestLib:TestPoint\")\n"
                                 "      (tstamps \"11111111-1111-1111-1111-111111111111\"))))\n" ) );

    HEADLESS_PCB_CONTEXT context( std::move( m_board ), &m_settingsManager.Prj(), nullptr );
    WX_STRING_REPORTER   reporter;
    BOOST_REQUIRE( context.ReadNetlistFromFile( netlistPath, m_netlist, reporter ) );

    std::unique_ptr<BOARD_NETLIST_UPDATER> updater = context.MakeNetlistUpdater();
    updater->SetReporter( &reporter );
    updater->SetWillDrag( false );
    updater->SetLookupByTimestamp( false );
    updater->SetReplaceFootprints( true );
    updater->SetUpdateFields( true );
    BOOST_REQUIRE( updater->UpdateNetlist( m_netlist ) );

    FOOTPRINT* footprint = context.GetBoard()->FindFootprintByReference( wxS( "TP1" ) );
    BOOST_REQUIRE( footprint );
    BOOST_CHECK_MESSAGE( attributesOf( footprint ) == ALL_THREE, reporter.GetMessages() );
}


BOOST_AUTO_TEST_SUITE_END()
