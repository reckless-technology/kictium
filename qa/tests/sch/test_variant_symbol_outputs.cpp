/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without
 * even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not,
 * see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

/**
 * @file test_variant_symbol_outputs.cpp
 * What the schematic jobs and text variables write for a variant that swaps one symbol for another.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <schematic_utils/schematic_file_util.h>

#include <cli/exit_codes.h>
#include <eeschema_jobs_handler.h>
#include <jobs/job_export_bom.h>
#include <jobs/job_export_sch_netlist.h>
#include <libraries/library_manager.h>
#include <locale_io.h>
#include <pgm_base.h>
#include <project_sch.h>
#include <reporter.h>
#include <sch_screen.h>
#include <lib_symbol.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <libraries/symbol_library_adapter.h>
#include <settings/settings_manager.h>

#include <wx/ffile.h>
#include <wx/filename.h>


namespace
{

struct VARIANT_SYMBOL_PROJECT
{
    VARIANT_SYMBOL_PROJECT() :
            m_folder( wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() ) + wxS( "issue25868/" ) )
    {
        // The headless test program does not tell the library manager about a loaded project
        Pgm().GetSettingsManager().LoadProject( m_folder + wxS( "issue25868.kicad_pro" ) );
        Pgm().GetLibraryManager().LoadProjectTables( Pgm().GetSettingsManager().Prj().GetProjectDirectory() );
    }

    static wxString Read( const wxString& aPath )
    {
        wxFFile  file( aPath, wxS( "rb" ) );
        wxString text;

        BOOST_REQUIRE( file.IsOpened() );
        BOOST_REQUIRE( file.ReadAll( &text ) );
        file.Close();
        wxRemoveFile( aPath );
        return text;
    }

    wxString Netlist( EESCHEMA_JOBS_HANDLER& aHandler, const wxString& aVariant ) const
    {
        const wxString         path = wxFileName::CreateTempFileName( wxS( "kictium_variant_net" ) );
        JOB_EXPORT_SCH_NETLIST job;
        job.m_filename = m_folder + wxS( "issue25868.kicad_sch" );
        job.format = JOB_EXPORT_SCH_NETLIST::FORMAT::KICADXML;

        if( !aVariant.IsEmpty() )
            job.m_variantNames = { aVariant };

        job.SetConfiguredOutputPath( path );
        BOOST_REQUIRE_EQUAL( aHandler.JobExportNetlist( &job ), CLI::EXIT_CODES::OK );
        return Read( path );
    }

    wxString m_folder;
};

} // namespace


BOOST_FIXTURE_TEST_CASE( PartsListWritesTheVariantSymbol, VARIANT_SYMBOL_PROJECT )
{
    const wxString path = wxFileName::CreateTempFileName( wxS( "kictium_variant_bom" ) );
    JOB_EXPORT_BOM job;
    job.m_filename = m_folder + wxS( "issue25868.kicad_sch" );
    job.m_fieldsOrdered = { wxS( "Reference" ), wxS( "Value" ), wxS( "MPN" ) };
    job.m_fieldsLabels = job.m_fieldsOrdered;
    job.m_fieldDelimiter = wxS( "," );
    job.m_stringDelimiter = wxS( "\"" );
    job.m_refDelimiter = wxS( "," );
    job.m_variantNames = { wxS( "Alt" ) };
    job.SetConfiguredOutputPath( path );

    WX_STRING_REPORTER    reporter;
    EESCHEMA_JOBS_HANDLER handler( nullptr );
    handler.SetReporter( &reporter );

    BOOST_REQUIRE_EQUAL( handler.JobExportBom( &job ), CLI::EXIT_CODES::OK );

    const wxString bom = Read( path );
    BOOST_CHECK_MESSAGE( bom.Contains( wxS( "ALT-MPN" ) ), bom );
    BOOST_CHECK_MESSAGE( !bom.Contains( wxS( "BASE-MPN" ) ), bom );
}


BOOST_FIXTURE_TEST_CASE( NetlistJobLeavesNoVariantForTheNext, VARIANT_SYMBOL_PROJECT )
{
    WX_STRING_REPORTER    reporter;
    EESCHEMA_JOBS_HANDLER handler( nullptr );
    handler.SetReporter( &reporter );

    const wxString alternate = Netlist( handler, wxS( "Alt" ) );
    BOOST_CHECK_MESSAGE( alternate.Contains( wxS( "<value>10K</value>" ) ), alternate );

    // The same handler keeps the loaded schematic, as a job set does
    const wxString base = Netlist( handler, wxEmptyString );
    BOOST_CHECK_MESSAGE( base.Contains( wxS( "<value>100R</value>" ) ), base );
}


BOOST_FIXTURE_TEST_CASE( SymbolTextVariablesFollowTheVariantSymbol, VARIANT_SYMBOL_PROJECT )
{
    LOCALE_IO                  locale;
    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> schematic;

    KI_TEST::LoadSchematic( settings, "issue25868/issue25868", schematic );

    SYMBOL_LIBRARY_ADAPTER* adapter = PROJECT_SCH::SymbolLibAdapter( &schematic->Project() );
    BOOST_REQUIRE( adapter );
    Pgm().GetLibraryManager().LoadProjectTables( schematic->Project().GetProjectDirectory() );
    adapter->AsyncLoad();
    adapter->BlockUntilLoaded();

    const SCH_SHEET_PATH path = schematic->Hierarchy().at( 0 );
    SCH_SYMBOL*          symbol = nullptr;

    for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        symbol = static_cast<SCH_SYMBOL*>( item );

    BOOST_REQUIRE( symbol );

    auto resolve = [&]( const wxString& aToken )
    {
        wxString token = aToken;
        BOOST_CHECK( symbol->ResolveTextVar( &path, &token, wxS( "Alt" ), 0 ) );
        return token;
    };

    BOOST_CHECK_EQUAL( resolve( wxS( "SYMBOL_NAME" ) ), wxString( wxS( "R_ALT" ) ) );
    BOOST_CHECK_EQUAL( resolve( wxS( "SYMBOL_DESCRIPTION" ) ), wxString( wxS( "Alternate (filled circle with X)" ) ) );
}


BOOST_FIXTURE_TEST_CASE( VariantValueIsShownAsAFieldWouldBe, VARIANT_SYMBOL_PROJECT )
{
    LOCALE_IO                  locale;
    SETTINGS_MANAGER           settings;
    std::unique_ptr<SCHEMATIC> schematic;

    KI_TEST::LoadSchematic( settings, "issue25868/issue25868", schematic );

    const SCH_SHEET_PATH path = schematic->Hierarchy().at( 0 );
    SCH_SYMBOL*          symbol = nullptr;

    for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        symbol = static_cast<SCH_SYMBOL*>( item );

    BOOST_REQUIRE( symbol );

    symbol->SetFieldText( wxS( "Value" ), wxS( "literal \\${REFERENCE}" ), &path, wxS( "Alt" ) );

    BOOST_CHECK_EQUAL( symbol->GetValue( &path, FOR_GUI, wxS( "Alt" ) ), wxString( wxS( "literal ${REFERENCE}" ) ) );
}


BOOST_AUTO_TEST_CASE( LibrarySymbolKeywordsShowAnEscapedVariableAsWritten )
{
    LIB_SYMBOL symbol( wxS( "keyed" ) );
    symbol.SetKeyWords( wxS( "literal \\${VALUE}" ) );

    BOOST_CHECK_EQUAL( symbol.GetShownKeyWords( FOR_GUI ), wxString( wxS( "literal ${VALUE}" ) ) );
}
