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
 * @file test_variant_jobs.cpp
 * A job set runs every board job on one loaded board, so a job's variant must end with the job.
 */

#include <boost/test/unit_test.hpp>
#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <filesystem>

#include <cli/exit_codes.h>
#include <jobs/job_export_bom.h>
#include <jobs/job_export_pcb_gerber.h>
#include <pcbnew_jobs_handler.h>
#include <pcb_utils/board_file_utils.h>
#include <pgm_base.h>
#include <reporter.h>
#include <settings/settings_manager.h>

#include <wx/ffile.h>


BOOST_AUTO_TEST_CASE( BoardJobLeavesNoVariantForTheNext )
{
    const std::filesystem::path data = std::filesystem::path( KI_TEST::GetPcbnewTestDataDir() ) / "variant_test";
    KI_TEST::SCOPED_TEMP_DIR    output( wxS( "kictium_variant_jobs" ) );

    Pgm().GetSettingsManager().LoadProject( KI_TEST::ToWxPath( data / "variant_test.kicad_pro" ) );

    WX_STRING_REPORTER  reporter;
    PCBNEW_JOBS_HANDLER handler( nullptr );
    handler.SetReporter( &reporter );

    // A fabrication plot that crosses out what is not populated, so it shows the variant the board is left in
    auto fabrication = [&]( const char* aFile )
    {
        JOB_EXPORT_PCB_GERBER job;
        job.m_filename = KI_TEST::ToWxPath( data / "variant_test.kicad_pcb" );
        job.m_argLayers = wxString( wxS( "F.Fab,B.Fab" ) );
        job.m_crossoutDNPFPsOnFabLayers = true;
        job.SetConfiguredOutputPath( KI_TEST::ToWxPath( output.Path() / aFile ) );
        BOOST_REQUIRE_EQUAL( handler.JobExportGerber( &job ), CLI::EXIT_CODES::OK );

        wxFFile  file( KI_TEST::ToWxPath( output.Path() / aFile ), wxS( "rb" ) );
        wxString text;
        BOOST_REQUIRE( file.IsOpened() && file.ReadAll( &text ) );

        // Everything but the time stamp
        wxString kept;

        for( const wxString& line : wxSplit( text, '\n', '\0' ) )
        {
            if( !line.Contains( wxS( "Date" ) ) && !line.Contains( wxS( "date" ) ) )
                kept << line << '\n';
        }

        return kept;
    };

    const wxString before = fabrication( "before.gbr" );

    JOB_EXPORT_BOM bom;
    bom.m_filename = KI_TEST::ToWxPath( data / "variant_test.kicad_pcb" );
    bom.m_fieldsOrdered = { wxS( "Reference" ), wxS( "Value" ) };
    bom.m_fieldsLabels = bom.m_fieldsOrdered;
    bom.m_fieldDelimiter = wxS( "," );
    bom.m_stringDelimiter = wxS( "\"" );
    bom.m_refDelimiter = wxS( "," );
    bom.m_variantNames = { wxS( "Variant A" ) };
    bom.SetConfiguredOutputPath( KI_TEST::ToWxPath( output.Path() / "bom.csv" ) );
    BOOST_REQUIRE_EQUAL( handler.JobExportBom( &bom ), CLI::EXIT_CODES::OK );

    // A later job that names no variant
    BOOST_CHECK_MESSAGE( fabrication( "after.gbr" ) == before, "the plot changed after a parts list for a variant" );
}


// The command line passes an empty layer string when none is named.  That must not mean every layer in one file.
BOOST_AUTO_TEST_CASE( GerberJobWithAnEmptyLayerListPlotsNothing )
{
    const std::filesystem::path data = std::filesystem::path( KI_TEST::GetPcbnewTestDataDir() ) / "variant_test";
    KI_TEST::SCOPED_TEMP_DIR    output( wxS( "kictium_gerber_layers" ) );

    Pgm().GetSettingsManager().LoadProject( KI_TEST::ToWxPath( data / "variant_test.kicad_pro" ) );

    WX_STRING_REPORTER  reporter;
    PCBNEW_JOBS_HANDLER handler( nullptr );
    handler.SetReporter( &reporter );

    JOB_EXPORT_PCB_GERBER job;
    job.m_filename = KI_TEST::ToWxPath( data / "variant_test.kicad_pcb" );
    job.m_argLayers = wxString();
    job.m_argCommonLayers = wxString();
    job.SetConfiguredOutputPath( KI_TEST::ToWxPath( output.Path() / "one.gbr" ) );

    BOOST_CHECK_EQUAL( handler.JobExportGerber( &job ), CLI::EXIT_CODES::ERR_ARGS );
    BOOST_CHECK( !std::filesystem::exists( output.Path() / "one.gbr" ) );
}
