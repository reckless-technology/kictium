/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2022 Mark Roszko <mark.roszko@gmail.com>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "command_version.h"
#include <cli/exit_codes.h>
#include <wx/crt.h>
#include <build_version.h>
#include <executable_names.h>

#include <string_utils.h>
#include <build_version.h>
#include <cli_output.h>


#define ARG_FORMAT "--format"


CLI::VERSION_COMMAND::VERSION_COMMAND() :
        COMMAND( "version" )
{
    m_argParser.add_description( UTF8STDSTR( _( "Reports the version info in various formats" ) ) );

    m_argParser.add_argument( ARG_FORMAT )
            .default_value( std::string( "plain" ) )
            .help( UTF8STDSTR( _( "version info format (plain, commit, about, base)" ) ) );
}


/**
 * Print the version a script reads. It is the Kictium version, and a second line credits KiCad with the base version
 * this is built from, as a modified version must (GNU GPL version 3, section 5).
 */
static void printPlainVersion()
{
    CliPrintf( stdout, "%s\n", GetKictiumVersion() );
    CliPrintf( stdout, "%s\n", GetBasedOnKiCadNotice() );
}


int CLI::VERSION_COMMAND::doPerform( KIWAY& aKiway [[maybe_unused]] )
{
    if( !m_argParser )
    {
        // were we redirected from the --version?
        // m_argParser override for bool() returns false if we didnt parse any args normally
        // we need to exit here early because it'll exception in the later arg handling code
        // if we don't no arg provided also ends up here on the version command
        printPlainVersion();
        return EXIT_CODES::OK;
    }

    wxString format = From_UTF8( m_argParser.get<std::string>( ARG_FORMAT ).c_str() );
    if( format == wxS( "plain" ) )
    {
        printPlainVersion();
    }
    else if( format == wxS( "base" ) )
    {
        // The KiCad version this is built from, which the library and settings names go by (KICAD10_SYMBOL_DIR). A
        // Kictium build's plain version is its own, so a script that needs KiCad's reads it here.
        CliPrintf( stdout, "%s\n", GetMajorMinorPatchVersion() );
    }
    else if( format == wxS( "commit" ) )
    {
        CliPrintf( stdout, "%s\n", GetCommitHash() );
    }
    else if( format == wxS( "about" ) )
    {
        wxString msg_version = GetVersionInfoData( wxS( KICAD_CLI_PROGRAM ) );
        CliPrintf( stdout, "%s\n", msg_version );
    }
    else
    {
        CliPrintf( stderr, _( "Invalid format\n" ) );
        return EXIT_CODES::ERR_ARGS;
    }

    return EXIT_CODES::OK;
}
