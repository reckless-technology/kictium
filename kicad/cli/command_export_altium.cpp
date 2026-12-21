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

#include "command_export_altium.h"

#include <cli/exit_codes.h>
#include <io/altium/altium_export_report.h>
#include <jobs/job_export_altium.h>
#include <kiway.h>
#include <macros.h>
#include <wildcards_and_files_ext.h>

#include <wx/crt.h>
#include <wx/filename.h>
#include <wx/intl.h>
#include <cli_output.h>


CLI::EXPORT_ALTIUM_COMMAND::EXPORT_ALTIUM_COMMAND( SCOPE aScope ) :
        COMMAND( "altium" ),
        m_scope( aScope )
{
    if( aScope == SCOPE::SYMBOL_LIBRARY || aScope == SCOPE::FOOTPRINT_LIBRARY )
        addCommonArgs( true, true, aScope == SCOPE::SYMBOL_LIBRARY ? IO_TYPE::FILE_OR_DIRECTORY : IO_TYPE::DIRECTORY,
                       IO_TYPE::FILE );
    else
        addCommonArgs( true, true, IO_TYPE::FILE, IO_TYPE::DIRECTORY );

    switch( aScope )
    {
    case SCOPE::SCHEMATIC:
        m_argParser.add_description( UTF8STDSTR( _( "Export a schematic as Altium Designer files: a project "
                                                    "(.PrjPcb), a .SchDoc for each sheet and a .SchLib of the "
                                                    "symbols used. What cannot be kept is reported as warnings on "
                                                    "stderr." ) ) );
        break;
    case SCOPE::BOARD:
        m_argParser.add_description( UTF8STDSTR( _( "Export a board as Altium Designer files: a .PcbDoc and a "
                                                    ".PcbLib of the footprints used, listed in the project "
                                                    "(.PrjPcb). What cannot be kept is reported as warnings on "
                                                    "stderr." ) ) );
        break;
    case SCOPE::SYMBOL_LIBRARY:
        m_argParser.add_description( UTF8STDSTR( _( "Export a symbol library (a .kicad_sym file or a .kicad_symdir "
                                                    "directory) as one Altium Designer .SchLib. The output is the "
                                                    ".SchLib file, by default beside the input. What cannot be kept "
                                                    "is reported as warnings on stderr." ) ) );
        break;
    case SCOPE::FOOTPRINT_LIBRARY:
        m_argParser.add_description( UTF8STDSTR( _( "Export a footprint library (a .pretty directory) as one "
                                                    "Altium Designer .PcbLib. The output is the .PcbLib file, by "
                                                    "default beside the input. What cannot be kept is reported as "
                                                    "warnings on stderr." ) ) );
        break;
    case SCOPE::PROJECT:
        m_argParser.add_description( UTF8STDSTR( _( "Export the project's schematic and board as an Altium "
                                                    "Designer project with its libraries. The input is the "
                                                    ".kicad_pro file. What cannot be kept is reported as "
                                                    "warnings on stderr." ) ) );
        break;
    }
}


int CLI::EXPORT_ALTIUM_COMMAND::exportLibrary( KIWAY& aKiway )
{
    const bool isSymbols = m_scope == SCOPE::SYMBOL_LIBRARY;

    // A symbol library is a .kicad_sym file or a .kicad_symdir directory; a footprint library a .pretty directory
    if( isSymbols ? ( !wxFileName::FileExists( m_argInput ) && !wxFileName::DirExists( m_argInput ) )
                  : !wxFileName::DirExists( m_argInput ) )
    {
        CliPrintf( stderr, isSymbols ? _( "Symbol library does not exist or is not accessible\n" )
                                     : _( "Footprint library does not exist or is not accessible\n" ) );
        return EXIT_CODES::ERR_INVALID_INPUT_FILE;
    }

    JOB_SYM_EXPORT_ALTIUM symbolJob;
    JOB_FP_EXPORT_ALTIUM  footprintJob;
    JOB_EXPORT_ALTIUM&    job = isSymbols ? static_cast<JOB_EXPORT_ALTIUM&>( symbolJob ) : footprintJob;

    job.m_filename = m_argInput;
    job.SetConfiguredOutputPath( m_argOutput );

    int exitCode = aKiway.ProcessJob( isSymbols ? KIWAY::FACE_SCH : KIWAY::FACE_PCB, &job );

    for( const auto& [reason, count] : job.m_report.m_losses )
        CliPrintf( stderr, _( "Warning: %d not kept: %s\n" ), count, reason );

    return exitCode;
}


int CLI::EXPORT_ALTIUM_COMMAND::doPerform( KIWAY& aKiway )
{
    if( m_scope == SCOPE::SYMBOL_LIBRARY || m_scope == SCOPE::FOOTPRINT_LIBRARY )
        return exportLibrary( aKiway );

    wxFileName input( m_argInput );
    wxString   directory = m_argOutput;

    if( directory.IsEmpty() )
    {
        wxFileName defaultDirectory( input.GetPath(), wxEmptyString );
        defaultDirectory.AppendDir( input.GetName() + wxS( "-altium" ) );
        directory = defaultDirectory.GetPath();
    }

    wxFileName schematic( input );
    wxFileName board( input );

    if( m_scope == SCOPE::PROJECT )
    {
        schematic.SetExt( FILEEXT::KiCadSchematicFileExtension );
        board.SetExt( FILEEXT::KiCadPcbFileExtension );
    }

    if( !input.FileExists() )
    {
        CliPrintf( stderr, _( "Input file does not exist or is not accessible: %s\n" ), m_argInput );
        return EXIT_CODES::ERR_INVALID_INPUT_FILE;
    }

    ALTIUM_EXPORT_REPORT report;
    report.m_directory = directory;

    // The schematic first: it makes the project file, and the board adds itself to it. A job that failed still has
    // what it wrote and lost in its report, so every writer's account is kept and the other half is still tried.
    auto run = [&]( KIWAY::FACE_T aFace, JOB_EXPORT_ALTIUM& aJob, const wxFileName& aFile ) -> int
    {
        aJob.m_filename = aFile.GetFullPath();
        aJob.m_projectName = input.GetName();
        aJob.SetConfiguredOutputPath( directory );

        int jobExitCode = aKiway.ProcessJob( aFace, &aJob );
        report.Merge( aJob.m_report );
        return jobExitCode;
    };

    int exitCode = EXIT_CODES::SUCCESS;

    if( m_scope == SCOPE::SCHEMATIC || ( m_scope == SCOPE::PROJECT && schematic.FileExists() ) )
    {
        JOB_EXPORT_SCH_ALTIUM job;
        exitCode = run( KIWAY::FACE_SCH, job, m_scope == SCOPE::SCHEMATIC ? input : schematic );
    }

    if( m_scope == SCOPE::BOARD || ( m_scope == SCOPE::PROJECT && board.FileExists() ) )
    {
        JOB_EXPORT_PCB_ALTIUM job;
        int                   boardExitCode = run( KIWAY::FACE_PCB, job, m_scope == SCOPE::BOARD ? input : board );

        if( exitCode == EXIT_CODES::SUCCESS )
            exitCode = boardExitCode;
    }

    // What could not be kept is a warning, not a failure
    for( const auto& [reason, count] : report.m_losses )
        CliPrintf( stderr, _( "Warning: %d not kept: %s\n" ), count, reason );

    if( exitCode != EXIT_CODES::SUCCESS )
        return exitCode;

    if( report.m_filesWritten.empty() )
    {
        CliPrintf( stderr, _( "The project has no schematic or board file to export\n" ) );
        return EXIT_CODES::ERR_INVALID_INPUT_FILE;
    }

    return EXIT_CODES::SUCCESS;
}
