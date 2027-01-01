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

#include <drawing_sheet/ds_data_model.h>
#include <io/altium/altium_project_file.h>
#include <eeschema_settings.h>
#include <project.h>
#include <settings/settings_manager.h>
#include <pgm_base.h>
#include <schematic_settings.h>
#include <lib_symbol.h>
#include <lib_id.h>
#include <ki_exception.h>
#include <sch_screen.h>
#include <sch_sheet_path.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <sch_io/altium/altium_schdoc_writer.h>
#include <sch_io/altium/altium_schlib_writer.h>
#include <sch_io/altium/altium_sheet_nets.h>

#include <wx/filefn.h>
#include <wx/filename.h>

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <wx/intl.h>


/// What an omission of the sheet writer is called in the report
static wxString omissionName( const std::string& aKind )
{
    static const std::map<std::string, wxString> names = {
        { "image", wxS( "images (not written)" ) },
        { "table", wxS( "tables (not written)" ) },
        { "group", wxS( "groups (not written)" ) },
        { "ruleArea", wxS( "rule areas (not written)" ) },
        { "busToBusEntry", wxS( "bus to bus entries (not written)" ) },
        { "directiveLabel", wxS( "directive labels (not written)" ) },
        { "pin.hidden", wxS( "hidden pins (written as pins of no length, as Altium connects nothing to a hidden "
                             "pin)" ) },
        { "field.renamed", wxS( "fields named Comment or Designator (written as KiCad_<name>, as Altium keeps those "
                                "names)" ) },
        { "drawingSheet.image", wxS( "drawing sheet images, such as a logo (not written)" ) },
        { "drawingSheet.shape", wxS( "drawing sheet shapes (not written)" ) },
        { "harness.busEntry", wxS( "bus entries of group buses (not drawn: their nets are joined by name at a "
                                   "signal harness connector)" ) },
        { "symbol.withoutLibrarySymbol", wxS( "symbols with no library symbol (not written)" ) },
        { "symbol.offBoard", wxS( "parts excluded from the board (written as mechanical or graphical parts: their pins "
                                  "are in none of Altium's nets)" ) },
    };

    auto found = names.find( aKind );
    return found == names.end() ? wxString::FromUTF8( aKind.c_str() ) : found->second;
}


ALTIUM_EXPORT_REPORT ExportSchematicToAltium( SCHEMATIC& aSchematic, const wxString& aDirectory,
                                              const wxString& aProjectName )
{
    ALTIUM_EXPORT_REPORT report;
    report.m_directory = aDirectory;

    SCH_SHEET* root = aSchematic.GetTopLevelSheet();

    if( !root || !root->GetScreen() )
        THROW_IO_ERROR( _( "The schematic has no root sheet" ) );

    wxFileName rootFile( aDirectory, aProjectName, wxS( "SchDoc" ) );
    wxFileName projectFile( rootFile );
    projectFile.SetExt( wxS( "PrjPcb" ) );

    // The project file is made again: the documents of an earlier export that are not schematics stay listed
    std::vector<wxString> keptDocuments;

    for( const wxString& document : ALTIUM_PROJECT_FILE::ReadDocuments( projectFile.GetFullPath() ) )
    {
        wxFileName name( document );

        if( name.GetExt().CmpNoCase( wxS( "SchDoc" ) ) != 0 && name.GetExt().CmpNoCase( wxS( "SchLib" ) ) != 0
            && name.GetExt().CmpNoCase( wxS( "Harness" ) ) != 0 && name.GetExt().CmpNoCase( wxS( "Annotation" ) ) != 0 )
            keptDocuments.push_back( document );
    }

    // The drawing sheet the design is set up with is what its documents get as their border and title block
    {
        wxString message;

        if( !DS_DATA_MODEL::GetTheInstance().LoadFromName( aSchematic.Settings().m_SchDrawingSheetFileName,
                                                           aSchematic.Project().GetProjectPath(), &aSchematic.Project(),
                                                           { aSchematic.GetEmbeddedFiles() }, &message ) )
        {
            report.AddLosses( std::map<wxString, int>{ { message, 1 } }, wxS( "SchDoc" ) );
        }
    }

    ALTIUM_SCHDOC_WRITER::OPTIONS options;
    options.m_isDrawingSheetWritten = true;

    // KiCad keeps no grid visibility in a schematic: the editor's own setting is the nearest thing the source has
    if( EESCHEMA_SETTINGS* settings = GetAppSettings<EESCHEMA_SETTINGS>( "sch" ) )
        options.m_isGridVisible = settings->m_Window.grid.show;

    ALTIUM_SCHDOC_WRITER::OMISSIONS omissions;
    ALTIUM_HARNESS_TYPES            harnessTypes; // one file of them for the whole project

    std::vector<ALTIUM_ANNOTATION_ENTRY> annotations; // and one of these

    std::vector<wxString> written = ALTIUM_SCHDOC_WRITER( options ).WriteHierarchy(
            rootFile.GetFullPath(), root, aSchematic, &omissions, &harnessTypes, &annotations );

    // A project can have several top-level sheets: each is written with its own hierarchy beside the first. The
    // project file is the first sheet's, and lists them all below.
    std::set<wxString> usedRootNames = { rootFile.GetName().Lower() };

    for( SCH_SHEET* topLevel : aSchematic.GetTopLevelSheets() )
    {
        if( topLevel == root || !topLevel->GetScreen() )
            continue;

        wxString stem = wxFileName( topLevel->GetScreen()->GetFileName() ).GetName();

        if( stem.IsEmpty() )
            stem = wxS( "sheet" );

        wxString candidate = stem;

        for( int suffix = 1; usedRootNames.count( candidate.Lower() ); suffix++ )
            candidate = wxString::Format( wxS( "%s_%d" ), stem, suffix );

        usedRootNames.insert( candidate.Lower() );

        wxFileName otherRoot( aDirectory, candidate, wxS( "SchDoc" ) );
        wxFileName otherProject( otherRoot );
        otherProject.SetExt( wxS( "PrjPcb" ) );

        for( const wxString& file : ALTIUM_SCHDOC_WRITER( options ).WriteHierarchy(
                     otherRoot.GetFullPath(), topLevel, aSchematic, &omissions, &harnessTypes, &annotations ) )
        {
            // Nor its harness and annotation files, which are written for the whole project below
            if( wxFileName( file ).GetExt().CmpNoCase( wxS( "Harness" ) ) == 0
                || wxFileName( file ).GetExt().CmpNoCase( wxS( "Annotation" ) ) == 0 )
            {
                wxRemoveFile( file );
                continue;
            }

            // Its project file is not wanted: the one project lists every document
            if( wxFileName( file ).GetExt().CmpNoCase( wxS( "PrjPcb" ) ) == 0 )
            {
                if( !wxFileName( file ).SameAs( projectFile ) )
                    wxRemoveFile( file );

                continue;
            }

            if( std::find( written.begin(), written.end(), file ) == written.end() )
                written.push_back( file );
        }
    }

    // a component that names no footprint is none of the board's to Altium, whatever its id
    std::set<wxString> withoutFootprint;

    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
    {
        for( const SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL& symbol = static_cast<const SCH_SYMBOL&>( *item );
            const wxString    reference = symbol.GetRef( &path, false );

            if( !reference.StartsWith( wxS( "#" ) ) && !symbol.GetExcludedFromBoard()
                && symbol.GetField( FIELD_T::FOOTPRINT )->GetText().IsEmpty() )
            {
                withoutFootprint.insert( reference );
            }
        }
    }

    if( !withoutFootprint.empty() )
    {
        const wxString what = wxS( "parts that name no footprint (Altium lists them as extra on the board)" );
        report.AddLosses( std::map<wxString, int>{ { what, static_cast<int>( withoutFootprint.size() ) } },
                          wxS( "SchDoc" ) );
    }

    if( !harnessTypes.IsEmpty() )
    {
        wxFileName harnessFile( rootFile );
        harnessFile.SetExt( wxS( "Harness" ) );
        ALTIUM_SCHDOC_WRITER::WriteHarnessFile( harnessFile.GetFullPath(), harnessTypes );

        if( std::find( written.begin(), written.end(), harnessFile.GetFullPath() ) == written.end() )
            written.push_back( harnessFile.GetFullPath() );
    }

    if( !annotations.empty() )
    {
        wxFileName annotationFile( rootFile );
        annotationFile.SetExt( wxS( "Annotation" ) );
        ALTIUM_SCHDOC_WRITER::WriteAnnotationFile( annotationFile.GetFullPath(), annotations );

        if( std::find( written.begin(), written.end(), annotationFile.GetFullPath() ) == written.end() )
            written.push_back( annotationFile.GetFullPath() );
    }

    for( const wxString& file : written )
        report.AddFile( file );

    std::map<wxString, int> named;

    for( const auto& [kind, count] : omissions )
        named[omissionName( kind )] += count;

    report.AddLosses( named, wxS( "SchDoc" ) );

    // The symbols the sheets use, once each: the library of the design
    std::vector<std::unique_ptr<LIB_SYMBOL>> symbols;
    std::set<wxString>                       keys;
    std::set<wxString>                       names;

    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
    {
        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

            if( !symbol->GetLibSymbolRef() || !keys.insert( symbol->GetLibId().Format() ).second )
                continue;

            auto     copy = std::make_unique<LIB_SYMBOL>( *symbol->GetLibSymbolRef() );
            wxString name = symbol->GetLibId().GetLibItemName();

            if( !names.insert( name.Lower() ).second )
            {
                name = symbol->GetLibId().GetLibNickname().wx_str() + wxS( "_" ) + name;
                names.insert( name.Lower() );
            }

            copy->SetName( name );
            symbols.push_back( std::move( copy ) );
        }
    }

    std::vector<wxString> documents;

    for( const wxString& file : written )
    {
        wxFileName name( file );

        if( name.GetExt().CmpNoCase( wxS( "PrjPcb" ) ) != 0 )
            documents.push_back( name.GetFullName() );
    }

    if( !symbols.empty() )
    {
        std::vector<const LIB_SYMBOL*> pointers;

        for( const std::unique_ptr<LIB_SYMBOL>& symbol : symbols )
            pointers.push_back( symbol.get() );

        wxFileName libraryFile( rootFile );
        libraryFile.SetExt( wxS( "SchLib" ) );
        ALTIUM_SCHLIB_WRITER libraryWriter;

        try
        {
            libraryWriter.Write( libraryFile.GetFullPath(), pointers );
            report.AddFile( libraryFile.GetFullPath() );
            report.AddLosses( libraryWriter.GetLosses(), wxS( "SchLib" ) );
            documents.push_back( libraryFile.GetFullName() );
        }
        catch( const IO_ERROR& ioe )
        {
            // The schematic is written whatever happens to its library, and the report says what is missing
            if( libraryFile.FileExists() )
                wxRemoveFile( libraryFile.GetFullPath() );

            report.AddFailure( wxS( "SchLib" ), ioe.What() );
        }
    }

    ALTIUM_PROJECT_FILE::AddDocuments( projectFile.GetFullPath(), keptDocuments );
    ALTIUM_PROJECT_FILE::AddDocuments( projectFile.GetFullPath(), documents );

    return report;
}


ALTIUM_EXPORT_REPORT ExportSymbolsToAltium( const std::vector<const LIB_SYMBOL*>& aSymbols, const wxString& aFilePath )
{
    ALTIUM_EXPORT_REPORT report;
    report.m_directory = wxFileName( aFilePath ).GetPath();

    ALTIUM_SCHLIB_WRITER writer;
    writer.Write( aFilePath, aSymbols );
    report.AddFile( aFilePath );
    report.AddLosses( writer.GetLosses(), wxS( "SchLib" ) );

    return report;
}
