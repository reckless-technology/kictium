/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "qa_utils/mock_utils.h"

#include <filesystem>
#include <memory>
#include <system_error>

#include <wx/filename.h>
#include <wx/utils.h>

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>


void KI_TEST::SetMockConfigDir()
{
    if( !wxGetEnv( wxT( "KICAD_CONFIG_HOME" ), nullptr ) && !wxGetEnv( wxT( "KICTIUM_CONFIG_HOME" ), nullptr ) )
    {
        wxString path( GetTestDataRootDir() );
        path += wxT( "/config/" );

        const std::filesystem::path committed = ToFsPath( path );
        wxString                    configHome = path;

        if( std::error_code error; std::filesystem::is_directory( committed, error ) )
        {
            // The suites read the committed settings but must never write them: a suite that saves a settings file
            // would rewrite a tracked file.  Work on a copy that is removed when the process exits.
            static std::unique_ptr<SCOPED_TEMP_DIR> s_configCopy;

            s_configCopy = std::make_unique<SCOPED_TEMP_DIR>( wxT( "kicad_qa_config" ) );

            const std::filesystem::path copy = s_configCopy->Path() / "config";
            std::filesystem::copy( committed, copy, std::filesystem::copy_options::recursive, error );

            if( !error )
                configHome = ToWxPath( copy ) + wxT( "/" );

            // Keep implicit migration writes out of the copy too, so each run starts from the same files
            wxSetEnv( wxT( "KICAD_INHIBIT_SETTINGS_WRITES" ), wxT( "1" ) );
        }

        wxSetEnv( wxT( "KICAD_CONFIG_HOME" ), configHome );
        wxSetEnv( wxT( "KICAD_CONFIG_HOME_IS_QA" ), wxT( "1" ) );
    }
}
