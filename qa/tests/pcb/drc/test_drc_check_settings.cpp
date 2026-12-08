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
 * The Design Rule Checker's settings (piece C6): what the batch check runs, what runs on-line, and how both are kept in
 * the project.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include <board.h>
#include <board_design_settings.h>
#include <board_loader.h>
#include <drc/drc_check_settings.h>
#include <drc/drc_item.h>
#include <json_common.h>
#include <pcb_io/pcb_io_mgr.h>
#include <qa_utils/file_utils.h>
#include <project.h>
#include <project/project_file.h>
#include <settings/settings_manager.h>

namespace fs = std::filesystem;

namespace
{

bool contains( const std::vector<DRC_RULE_KIND_ID>& aKinds, DRC_RULE_KIND_ID aKind )
{
    return std::find( aKinds.begin(), aKinds.end(), aKind ) != aKinds.end();
}


DRC_CHECK_ROW_STATE& rowOf( std::vector<DRC_CHECK_ROW_STATE>& aRows, DRC_RULE_KIND_ID aKind )
{
    const wxString name = DRC_RULE_KINDS::Get( aKind ).GetName();

    for( DRC_CHECK_ROW_STATE& row : aRows )
    {
        if( row.m_name == name )
            return row;
    }

    BOOST_FAIL( "no row for " << name.ToStdString() );
    return aRows.front();
}

} // namespace


BOOST_AUTO_TEST_SUITE( DrcCheckSettings )


BOOST_AUTO_TEST_CASE( EveryKindWithCodesAndEveryCheckRowIsOneRowOnOnePage )
{
    BOARD board;

    std::vector<DRC_CHECK_ROW_STATE> rows = DRC_CHECK_SETTINGS::BuildRows( board.GetDesignSettings() );

    std::set<wxString> names;
    std::set<int>      codes;

    for( const DRC_CHECK_ROW_STATE& row : rows )
    {
        BOOST_TEST_CONTEXT( row.m_name )
        {
            BOOST_CHECK( names.insert( row.m_name ).second );
            BOOST_CHECK( !row.m_violationCodes.empty() );

            for( int code : row.m_violationCodes )
                BOOST_CHECK( codes.insert( code ).second );
        }
    }

    // Every violation code that has a severity is on a row
    for( const RC_ITEM& item : DRC_ITEM::GetItemsWithSeverities() )
    {
        if( item.GetErrorCode() > 0 )
            BOOST_CHECK_MESSAGE( codes.count( item.GetErrorCode() ) == 1, item.GetErrorText( true ).ToStdString() );
    }

    // Pages are listed in order, so the dialog builds a page by one pass over the rows
    int previous = -1;

    for( const DRC_CHECK_ROW_STATE& row : rows )
    {
        BOOST_CHECK_GE( static_cast<int>( row.m_page ), previous );
        previous = static_cast<int>( row.m_page );
    }
}


BOOST_AUTO_TEST_CASE( TheBatchRunsTheKindsWhoseSeverityIsNotIgnore )
{
    BOARD                  board;
    BOARD_DESIGN_SETTINGS& settings = board.GetDesignSettings();

    std::vector<DRC_RULE_KIND_ID> batch = DRC_CHECK_SETTINGS::BatchKinds( settings );

    BOOST_CHECK( contains( batch, DRC_RULE_KIND_ID::CLEARANCE ) );
    BOOST_CHECK( contains( batch, DRC_RULE_KIND_ID::UNROUTED_NET ) );
    BOOST_CHECK( contains( batch, DRC_RULE_KIND_ID::HOLE_SIZE ) );

    // Unticking Batch on a kind ignores every code of it, and no other kind
    std::vector<DRC_CHECK_ROW_STATE> rows = DRC_CHECK_SETTINGS::BuildRows( settings );

    rowOf( rows, DRC_RULE_KIND_ID::CLEARANCE ).m_isBatch = false;
    DRC_CHECK_SETTINGS::Apply( rows, settings );

    BOOST_CHECK_EQUAL( settings.GetSeverity( DRCE_CLEARANCE ), RPT_SEVERITY_IGNORE );
    BOOST_CHECK_EQUAL( settings.GetSeverity( DRCE_TRACKS_CROSSING ), RPT_SEVERITY_IGNORE );

    batch = DRC_CHECK_SETTINGS::BatchKinds( settings );

    BOOST_CHECK( !contains( batch, DRC_RULE_KIND_ID::CLEARANCE ) );
    BOOST_CHECK( contains( batch, DRC_RULE_KIND_ID::UNROUTED_NET ) );
    BOOST_CHECK( contains( batch, DRC_RULE_KIND_ID::HOLE_SIZE ) );

    // Ticking it again, as a warning, brings it back with that severity
    rows = DRC_CHECK_SETTINGS::BuildRows( settings );
    BOOST_CHECK( !rowOf( rows, DRC_RULE_KIND_ID::CLEARANCE ).m_isBatch );

    rowOf( rows, DRC_RULE_KIND_ID::CLEARANCE ).m_isBatch = true;
    rowOf( rows, DRC_RULE_KIND_ID::CLEARANCE ).m_severity = RPT_SEVERITY_WARNING;
    DRC_CHECK_SETTINGS::Apply( rows, settings );

    BOOST_CHECK( contains( DRC_CHECK_SETTINGS::BatchKinds( settings ), DRC_RULE_KIND_ID::CLEARANCE ) );
    BOOST_CHECK_EQUAL( settings.GetSeverity( DRCE_CLEARANCE ), RPT_SEVERITY_WARNING );
    BOOST_CHECK_EQUAL( settings.GetSeverity( DRCE_TRACKS_CROSSING ), RPT_SEVERITY_WARNING );
}


BOOST_AUTO_TEST_CASE( PressingOkOnARowThatWasNotChangedLeavesItsCodesAlone )
{
    BOARD                  board;
    BOARD_DESIGN_SETTINGS& settings = board.GetDesignSettings();

    // The Footprints row mixes codes the board ignores (a missing courtyard) with codes it reports
    BOOST_REQUIRE_EQUAL( settings.GetSeverity( DRCE_MISSING_COURTYARD ), RPT_SEVERITY_IGNORE );
    BOOST_REQUIRE_NE( settings.GetSeverity( DRCE_PTH_IN_COURTYARD ), RPT_SEVERITY_IGNORE );

    std::map<int, SEVERITY> before = settings.m_DRCSeverities;

    DRC_CHECK_SETTINGS::Apply( DRC_CHECK_SETTINGS::BuildRows( settings ), settings );

    BOOST_CHECK( settings.m_DRCSeverities == before );
}


BOOST_AUTO_TEST_CASE( OnlyKindsThatCanRunOnLineRunOnLine )
{
    BOARD                  board;
    BOARD_DESIGN_SETTINGS& settings = board.GetDesignSettings();

    // A kind that can run on-line is on until the person turns it off; the master switch is what ships off
    std::vector<DRC_RULE_KIND_ID> defaults = DRC_CHECK_SETTINGS::OnlineKinds( settings );

    BOOST_CHECK( contains( defaults, DRC_RULE_KIND_ID::CLEARANCE ) );
    BOOST_CHECK( contains( defaults, DRC_RULE_KIND_ID::WIDTH ) );
    BOOST_CHECK( !contains( defaults, DRC_RULE_KIND_ID::UNROUTED_NET ) );

    std::vector<DRC_CHECK_ROW_STATE> rows = DRC_CHECK_SETTINGS::BuildRows( settings );

    BOOST_CHECK( rowOf( rows, DRC_RULE_KIND_ID::CLEARANCE ).m_canRunOnline );
    BOOST_CHECK( !rowOf( rows, DRC_RULE_KIND_ID::UNROUTED_NET ).m_canRunOnline );

    for( DRC_CHECK_ROW_STATE& row : rows )
        row.m_isOnline = row.m_canRunOnline
                         && ( row.m_name == rowOf( rows, DRC_RULE_KIND_ID::CLEARANCE ).m_name
                              || row.m_name == rowOf( rows, DRC_RULE_KIND_ID::HOLE_SIZE ).m_name );

    // A kind with no scoped provider cannot be turned on, whatever the row says
    rowOf( rows, DRC_RULE_KIND_ID::UNROUTED_NET ).m_isOnline = true;

    DRC_CHECK_SETTINGS::Apply( rows, settings );

    std::vector<DRC_RULE_KIND_ID> online = DRC_CHECK_SETTINGS::OnlineKinds( settings );

    BOOST_CHECK_EQUAL( online.size(), 2u );
    BOOST_CHECK( contains( online, DRC_RULE_KIND_ID::CLEARANCE ) );
    BOOST_CHECK( contains( online, DRC_RULE_KIND_ID::HOLE_SIZE ) );
    BOOST_CHECK( !contains( online, DRC_RULE_KIND_ID::UNROUTED_NET ) );

    // The dialog reads the flags back
    rows = DRC_CHECK_SETTINGS::BuildRows( settings );

    BOOST_CHECK( rowOf( rows, DRC_RULE_KIND_ID::CLEARANCE ).m_isOnline );
    BOOST_CHECK( !rowOf( rows, DRC_RULE_KIND_ID::WIDTH ).m_isOnline );
}


BOOST_AUTO_TEST_CASE( EveryKindThatCanRunOnLineIsOnARow )
{
    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        if( DRC_CHECK_SETTINGS::CanRunOnline( kind.m_id ) )
            BOOST_CHECK_MESSAGE( !kind.m_violationCodes.empty(), kind.GetName().ToStdString() );
    }
}


BOOST_AUTO_TEST_CASE( TheBatchOptionsDefaultWithoutSettings )
{
    DRC_BATCH_OPTIONS options = DRC_BATCH_OPTIONS::FromSettings( nullptr );

    BOOST_CHECK( options.m_createViolations );
    BOOST_CHECK( !options.m_createReportFile );
    BOOST_CHECK_EQUAL( options.m_violationLimit, 500 );
}


/// A copy of a project, opened as the board editor opens it
struct DRC_CHECK_SETTINGS_PROJECT_FIXTURE
{
    DRC_CHECK_SETTINGS_PROJECT_FIXTURE() :
            m_temp( "kicad_qa_drc_check_settings" ),
            m_dir( m_temp.Path() )
    {
        fs::path source = fs::path( KI_TEST::GetTestDataRootDir() ) / "common" / "git" / "mdw_ctrl_board";

        for( const char* name : { "ctrl-board.kicad_pro", "ctrl-board.kicad_pcb" } )
            fs::copy_file( source / name, m_dir / name );

        m_proPath = m_dir / "ctrl-board.kicad_pro";
    }

    ~DRC_CHECK_SETTINGS_PROJECT_FIXTURE() { close(); }

    void open( SETTINGS_MANAGER& aManager, std::unique_ptr<BOARD>& aBoard )
    {
        BOOST_REQUIRE( aManager.LoadProject( wxString::FromUTF8( m_proPath.string() ) ) );

        aBoard = BOARD_LOADER::Load( wxString::FromUTF8( ( m_dir / "ctrl-board.kicad_pcb" ).string() ),
                                     PCB_IO_MGR::KICAD_SEXP, &aManager.Prj() );

        BOOST_REQUIRE( aBoard );
    }

    void close() {}

    static std::string readFile( const fs::path& aPath )
    {
        std::ifstream     in( aPath, std::ios::binary );
        std::stringstream buffer;
        buffer << in.rdbuf();
        return buffer.str();
    }

    KI_TEST::SCOPED_TEMP_DIR m_temp;
    fs::path                 m_dir;
    fs::path                 m_proPath;
};


BOOST_FIXTURE_TEST_CASE( TheOnLineFlagsAndSeveritiesRoundTripThroughTheProject, DRC_CHECK_SETTINGS_PROJECT_FIXTURE )
{
    {
        SETTINGS_MANAGER       manager;
        std::unique_ptr<BOARD> board;

        open( manager, board );

        BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();

        std::vector<DRC_CHECK_ROW_STATE> rows = DRC_CHECK_SETTINGS::BuildRows( settings );

        // A flag that was on and is turned off is kept as off, not dropped; one left at its default is not stored
        rowOf( rows, DRC_RULE_KIND_ID::WIDTH ).m_isOnline = true;
        DRC_CHECK_SETTINGS::Apply( rows, settings );

        rowOf( rows, DRC_RULE_KIND_ID::CLEARANCE ).m_isOnline = false;
        rowOf( rows, DRC_RULE_KIND_ID::HOLE_SIZE ).m_isBatch = false;
        rowOf( rows, DRC_RULE_KIND_ID::MINIMUM_ANNULAR_RING ).m_severity = RPT_SEVERITY_WARNING;

        DRC_CHECK_SETTINGS::Apply( rows, settings );

        BOOST_REQUIRE( manager.SaveProject() );

        board.reset();
        manager.UnloadProject( &manager.Prj(), false );
    }

    // What the file holds: the flags that were set, by the kind's key
    nlohmann::json        saved = nlohmann::json::parse( readFile( m_proPath ) );
    const nlohmann::json& online = saved["board"]["design_settings"]["rule_online"];

    BOOST_REQUIRE( online.contains( "Clearance" ) );
    BOOST_CHECK( !online["Clearance"].get<bool>() );
    BOOST_CHECK( !online.contains( "Width" ) );
    BOOST_CHECK( !online.contains( "UnRoutedNet" ) );

    // A new session reads them back
    SETTINGS_MANAGER       manager;
    std::unique_ptr<BOARD> board;

    open( manager, board );

    BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();

    BOOST_CHECK( !settings.IsRuleOnline( "Clearance" ) );
    BOOST_CHECK( !settings.IsRuleOnline( "NoSuchKind" ) );

    std::vector<DRC_CHECK_ROW_STATE> rows = DRC_CHECK_SETTINGS::BuildRows( settings );

    BOOST_CHECK( !rowOf( rows, DRC_RULE_KIND_ID::CLEARANCE ).m_isOnline );
    BOOST_CHECK( rowOf( rows, DRC_RULE_KIND_ID::WIDTH ).m_isOnline );
    BOOST_CHECK( !rowOf( rows, DRC_RULE_KIND_ID::HOLE_SIZE ).m_isBatch );
    BOOST_CHECK_EQUAL( rowOf( rows, DRC_RULE_KIND_ID::MINIMUM_ANNULAR_RING ).m_severity, RPT_SEVERITY_WARNING );
    BOOST_CHECK( !contains( DRC_CHECK_SETTINGS::BatchKinds( settings ), DRC_RULE_KIND_ID::HOLE_SIZE ) );

    manager.UnloadProject( &manager.Prj(), false );
}


BOOST_AUTO_TEST_SUITE_END()
