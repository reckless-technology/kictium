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

#include "altium_export.h"

#include <board.h>
#include <footprint.h>
#include <io/altium/altium_project_file.h>
#include <lib_id.h>
#include <pcb_io/altium/altium_pcbdoc_writer.h>
#include <pcb_io/altium/altium_pcblib_writer.h>

#include <ki_exception.h>

#include <wx/datetime.h>
#include <wx/filename.h>

#include <algorithm>
#include <exception>
#include <set>


ALTIUM_EXPORT_REPORT ExportBoardToAltium( BOARD& aBoard, const wxString& aDirectory, const wxString& aProjectName,
                                          const ALTIUM_BOARD_LINKS& aLinks )
{
    ALTIUM_EXPORT_REPORT report;
    report.m_directory = aDirectory;

    wxFileName boardFile( aDirectory, aProjectName, wxS( "PcbDoc" ) );
    wxFileName libraryFile( aDirectory, aProjectName, wxS( "PcbLib" ) );
    wxFileName projectFile( aDirectory, aProjectName, wxS( "PrjPcb" ) );

    ALTIUM_PCBDOC_WRITER boardWriter;
    boardWriter.SetLinks( aLinks );

    // Two exports of one design are the same byte for byte, so the files are dated by the board they are of
    const wxFileName saved( aBoard.GetFileName() );
    const time_t     date = saved.FileExists() ? saved.GetModificationTime().GetTicks() : 0;
    boardWriter.SetDate( date );
    boardWriter.Write( boardFile.GetFullPath(), aBoard );
    report.AddFile( boardFile.GetFullPath() );
    report.AddLosses( boardWriter.GetLosses(), wxS( "PcbDoc" ) );

    // Altium says "not fitted" in a variant of the project, and none is written
    const int notPopulated = static_cast<int>( std::count_if( aBoard.Footprints().begin(), aBoard.Footprints().end(),
                                                              []( const FOOTPRINT* aFootprint )
                                                              {
                                                                  return aFootprint->IsDNP();
                                                              } ) );

    report.AddLosses(
            std::map<wxString, int>{
                    { wxS( "parts marked Do not populate (Altium is not told: it has them fitted)" ), notPopulated },
                    { wxS( "design variants (not written: nor the parts they leave unpopulated or the values they "
                           "change)" ),
                      static_cast<int>( aBoard.GetVariantNames().size() ) } },
            wxS( "PcbDoc" ) );

    // The footprints the board uses, once each by name: the library of the design. A free pad is a primitive of the
    // board, as the board document has it, and not a footprint.
    std::vector<const FOOTPRINT*> footprints = ALTIUM_PCBLIB_WRITER::FootprintsOfBoard( aBoard );

    // The board is a document of the project whatever happens to its library: the project lists it before the library
    // is tried
    std::vector<wxString> documents = { boardFile.GetFullName() };

    if( !footprints.empty() )
    {
        try
        {
            ALTIUM_PCBLIB_WRITER libraryWriter;
            libraryWriter.SetDate( date );
            libraryWriter.Write( libraryFile.GetFullPath(), footprints );
            report.AddFile( libraryFile.GetFullPath() );
            report.AddLosses( libraryWriter.GetLosses(), wxS( "PcbLib" ) );
            documents.push_back( libraryFile.GetFullName() );
        }
        catch( const std::exception& error )
        {
            // Reported as a failure, so the summary and the exit code say so; the file may be partly written
            if( libraryFile.FileExists() )
                wxRemoveFile( libraryFile.GetFullPath() );

            report.AddFailure( wxS( "PcbLib" ), wxString::FromUTF8( error.what() ) );
        }
    }

    ALTIUM_PROJECT_FILE::AddDocuments( projectFile.GetFullPath(), documents );
    return report;
}


ALTIUM_EXPORT_REPORT ExportFootprintsToAltium( const std::vector<const FOOTPRINT*>& aFootprints,
                                               const wxString&                      aFilePath )
{
    ALTIUM_EXPORT_REPORT report;
    report.m_directory = wxFileName( aFilePath ).GetPath();

    ALTIUM_PCBLIB_WRITER writer;
    writer.Write( aFilePath, aFootprints );
    report.AddFile( aFilePath );
    report.AddLosses( writer.GetLosses(), wxS( "PcbLib" ) );
    return report;
}
