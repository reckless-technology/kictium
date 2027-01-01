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


#include <qa_utils/env_var_utils.h>
#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <dialogs/dialog_configure_paths.h>
#include <env_vars.h>
#include <libraries/library_manager.h>
#include <mock_pgm_base.h>
#include <pgm_base.h>
#include <project.h>
#include <settings/settings_manager.h>

#include <wx/ffile.h>


// Disabled in the run of all of qa_common, and run by name in a process of its own (qa_common_dialog_paths): it has to
// open a display and leave it open, which would wake the later tests that skip themselves for want of one
BOOST_AUTO_TEST_SUITE( DialogConfigurePaths, *boost::unit_test::disabled() )


/// A variable which only a library table names is shown with what it resolves to now.  Saving that would pin it to a
/// path which goes stale when KiCad moves, so a row the user did not change is not saved (#1298).
BOOST_AUTO_TEST_CASE( AnUntouchedLibraryTableVariableIsNotSaved )
{
    // Opened once and never closed: the dialog's grid has GTK's renderer make widgets which it keeps, and wx crashes
    // destroying them at exit if their display has gone
    static const KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "no display: skipped" );
        return;
    }

    KI_TEST::WINDOW_APP_FIXTURE app;

    // An old name resolves to what the current one holds in the process environment
    KI_TEST::SCOPED_PROCESS_ENV_VAR process( ENV_VAR::GetVersionedEnvVarName( wxS( "FOOTPRINT_DIR" ) ),
                                             wxString( wxS( "/qa/footprints" ) ) );
    KI_TEST::SCOPED_TEMP_PROJECT    project( Pgm().GetSettingsManager(), wxS( "paths" ), wxS( "paths" ) );

    {
        wxFFile table( project.DirStr() + wxS( "/fp-lib-table" ), wxS( "wb" ) );
        BOOST_REQUIRE(
                table.Write( wxS( "(fp_lib_table\n (lib (name \"old\")(type \"KiCad\")"
                                  "(uri \"${KICAD8_FOOTPRINT_DIR}/old.pretty\")(options \"\")(descr \"\")))\n" ) ) );
    }

    Pgm().GetLibraryManager().LoadProjectTables( project.DirStr() );

    const wxString obsolete = wxS( "KICAD8_FOOTPRINT_DIR" );
    const bool     wasDefined = Pgm().GetLocalEnvVariables().count( obsolete );
    BOOST_REQUIRE( !wasDefined );

    // The dialog publishes the variables to the process, which the test's program does not do
    MOCK_EXPECT( static_cast<MOCK_PGM_BASE&>( Pgm() ).SetLocalEnvVariables );

    DIALOG_CONFIGURE_PATHS dialog( nullptr );
    BOOST_REQUIRE( dialog.TransferDataToWindow() );
    BOOST_REQUIRE( dialog.TransferDataFromWindow() );

    BOOST_CHECK_MESSAGE( !Pgm().GetLocalEnvVariables().count( obsolete ),
                         "saved as " << Pgm().GetLocalEnvVariables()[obsolete].GetValue() );

    Pgm().GetLocalEnvVariables().erase( obsolete );
}


BOOST_AUTO_TEST_SUITE_END()
