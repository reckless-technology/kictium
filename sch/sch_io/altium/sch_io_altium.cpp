/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2020 Thomas Pointhuber <thomas.pointhuber@gmx.at>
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

#include <io/altium/altium_component_kind.h>
#include <algorithm>
#include <core/kicad_algo.h>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>

#include "altium_parser_sch.h"
#include <io/io_utils.h>
#include <io/altium/altium_binary_parser.h>
#include <io/altium/altium_ascii_parser.h>
#include <io/altium/altium_parser_utils.h>
#include <io/altium/altium_design_links.h>
#include <io/altium/altium_project_variants.h>
#include <sch_io/altium/sch_io_altium.h>

#include <progress_reporter.h>
#include <schematic.h>
#include <project_sch.h>
#include <project/project_file.h>
#include <project/net_settings.h>
#include <libraries/symbol_library_adapter.h>

#include <lib_id.h>
#include <sch_pin.h>
#include <sch_bitmap.h>
#include <sch_bus_entry.h>
#include <connection_graph.h>
#include <sch_connection.h>
#include <sch_symbol.h>
#include <sch_junction.h>
#include <sch_line.h>
#include <sch_shape.h>
#include <sch_no_connect.h>
#include <sch_screen.h>
#include <sch_label.h>
#include <sch_sheet.h>
#include <sch_sheet_pin.h>
#include <sch_textbox.h>

#include <bezier_curves.h>
#include <compoundfilereader.h>
#include <font/font.h>
#include <font/fontconfig.h>
#include <font/outline_font.h>
#include <bitmap_base.h>
#include <drawing_sheet/ds_data_item.h>
#include <drawing_sheet/ds_data_model.h>
#include <embedded_files.h>
#include <reporter.h>
#include <geometry/ellipse.h>
#include <geometry/shape_utils.h>
#include <string_utils.h>
#include <sch_edit_frame.h>
#include <wildcards_and_files_ext.h>
#include <wx/fileconf.h>
#include <wx/intl.h>
#include <wx/log.h>
#include <wx/crt.h>
#include <wx/dir.h>
#include <wx/mstream.h>
#include <wx/zstream.h>
#include <wx/convauto.h>
#include <wx/ffile.h>
#include <wx/wfstream.h>
#include <magic_enum.hpp>
#include "sch_io_altium.h"
#include <import_proj_properties.h>
#include "altium_protel2_schlib.h"
#include "altium_schdoc_writer.h"
#include "altium_schlib_writer.h"


// Harness port object itself does not contain color information about itself
// It seems altium is drawing harness ports using these colors
#define HARNESS_PORT_COLOR_DEFAULT_BACKGROUND                                                                          \
    COLOR4D( 0.92941176470588238, 0.94901960784313721, 0.98431372549019602, 1.0 )

#define HARNESS_PORT_COLOR_DEFAULT_OUTLINE COLOR4D( 0.56078431372549020, 0.61960784313725492, 0.78823529411764703, 1.0 )


// Pure label/name transforms shared with the QA suite; see AltiumWrapBusLabel and
// AltiumDeriveSheetName below.
wxString AltiumWrapBusLabel( const wxString& aText );
wxString AltiumDeriveSheetName( const wxString& aFilename, const std::set<wxString>& aExistingNames );


// Normalized parse-stack key so a cycle through a dotted relative or differently-cased path
// still matches
static wxString AltiumParseKey( const wxFileName& aFileName )
{
    wxFileName fn = aFileName;
    fn.Normalize( wxPATH_NORM_ABSOLUTE | wxPATH_NORM_DOTS | wxPATH_NORM_TILDE | wxPATH_NORM_CASE );
    return fn.GetFullPath();
}


// Ref-counted RAII entry in m_parsingFiles so a block holds every sibling member open and a
// member cross-referencing a sibling or itself reads as recursion
struct PARSE_FILE_GUARD
{
    PARSE_FILE_GUARD( SCH_IO_ALTIUM* aOwner, const wxString& aKey ) :
            PARSE_FILE_GUARD( aOwner, std::vector<wxString>{ aKey } )
    {
    }

    PARSE_FILE_GUARD( SCH_IO_ALTIUM* aOwner, std::vector<wxString> aKeys ) :
            m_owner( aOwner ),
            m_keys( std::move( aKeys ) )
    {
        for( const wxString& key : m_keys )
            m_owner->m_parsingFiles[key]++;
    }

    ~PARSE_FILE_GUARD()
    {
        for( const wxString& key : m_keys )
        {
            auto it = m_owner->m_parsingFiles.find( key );

            if( it != m_owner->m_parsingFiles.end() && --it->second <= 0 )
                m_owner->m_parsingFiles.erase( it );
        }
    }

    PARSE_FILE_GUARD( const PARSE_FILE_GUARD& ) = delete;
    PARSE_FILE_GUARD& operator=( const PARSE_FILE_GUARD& ) = delete;

    SCH_IO_ALTIUM*        m_owner;
    std::vector<wxString> m_keys;
};


static const VECTOR2I GetRelativePosition( const VECTOR2I& aPosition, const SCH_SYMBOL* aSymbol )
{
    TRANSFORM t = aSymbol->GetTransform().InverseTransform();
    return t.TransformCoordinate( aPosition - aSymbol->GetPosition() );
}


static COLOR4D GetColorFromInt( int color )
{
    int red = color & 0x0000FF;
    int green = ( color & 0x00FF00 ) >> 8;
    int blue = ( color & 0xFF0000 ) >> 16;

    return COLOR4D().FromCSSRGBA( red, green, blue, 1.0 );
}


static LINE_STYLE GetPlotDashType( const ASCH_POLYLINE_LINESTYLE linestyle )
{
    switch( linestyle )
    {
    case ASCH_POLYLINE_LINESTYLE::SOLID: return LINE_STYLE::SOLID;
    case ASCH_POLYLINE_LINESTYLE::DASHED: return LINE_STYLE::DASH;
    case ASCH_POLYLINE_LINESTYLE::DOTTED: return LINE_STYLE::DOT;
    case ASCH_POLYLINE_LINESTYLE::DASH_DOTTED: return LINE_STYLE::DASHDOT;
    default: return LINE_STYLE::DEFAULT;
    }
}


static void SetSchShapeLine( const ASCH_BORDER_INTERFACE& elem, SCH_SHAPE* shape )
{
    shape->SetStroke( STROKE_PARAMS( elem.LineWidth, LINE_STYLE::SOLID, GetColorFromInt( elem.Color ) ) );
}

static void SetSchShapeFillAndColor( const ASCH_FILL_INTERFACE& elem, SCH_SHAPE* shape )
{
    if( !elem.IsSolid )
    {
        shape->SetFillMode( FILL_T::NO_FILL );
    }
    else
    {
        shape->SetFillMode( FILL_T::FILLED_WITH_COLOR );
        shape->SetFillColor( GetColorFromInt( elem.AreaColor ) );
    }

    // Fixup small circles that had their widths set to 0
    if( shape->GetShape() == SHAPE_T::CIRCLE && shape->GetStroke().GetWidth() == 0
        && shape->GetRadius() <= schIUScale.MilsToIU( 10 ) )
    {
        shape->SetFillMode( FILL_T::FILLED_SHAPE );
    }
}


// A symbol's graphic takes Altium's line width and colour, so the symbol looks as Altium draws it
static void SetLibShapeLine( const ASCH_BORDER_INTERFACE& elem, SCH_SHAPE* shape,
                             ALTIUM_SCH_RECORD aType [[maybe_unused]] )
{
    shape->SetStroke( STROKE_PARAMS( elem.LineWidth, LINE_STYLE::SOLID, GetColorFromInt( elem.Color ) ) );
}


// A solid closed shape in a symbol is filled with Altium's area colour, or left open where Altium
// draws it transparent
static void SetLibShapeFillAndColor( const ASCH_FILL_INTERFACE& elem, SCH_SHAPE* shape, ALTIUM_SCH_RECORD aType,
                                     int aStrokeColor [[maybe_unused]] )
{
    bool closedShape = false;

    switch( aType )
    {
    case ALTIUM_SCH_RECORD::RECTANGLE:
    case ALTIUM_SCH_RECORD::ROUND_RECTANGLE:
    case ALTIUM_SCH_RECORD::POLYGON:
    case ALTIUM_SCH_RECORD::ELLIPSE:
    case ALTIUM_SCH_RECORD::ELLIPTICAL_ARC:
    case ALTIUM_SCH_RECORD::BEZIER:
    case ALTIUM_SCH_RECORD::PIECHART: closedShape = true; break;

    default: break;
    }

    if( !elem.IsSolid || ( closedShape && elem.IsTransparent ) )
    {
        shape->SetFillMode( FILL_T::NO_FILL );
    }
    else
    {
        shape->SetFillMode( FILL_T::FILLED_WITH_COLOR );
        shape->SetFillColor( GetColorFromInt( elem.AreaColor ) );
    }
}


SCH_IO_ALTIUM::SCH_IO_ALTIUM() :
        SCH_IO( wxS( "Altium" ) )
{
    m_isIntLib = false;
    m_hasPorts = false;
    m_hasSheetEntries = false;
    m_rootSheet = nullptr;
    m_schematic = nullptr;
    m_harnessOwnerIndexOffset = 0;
    m_harnessEntryParent = 0;

    m_reporter = &WXLOG_REPORTER::GetInstance();
}


SCH_IO_ALTIUM::~SCH_IO_ALTIUM()
{
    for( auto& [libName, lib] : m_libCache )
    {
        for( auto& [name, symbol] : lib )
            delete symbol;
    }
}


int SCH_IO_ALTIUM::GetModifyHash() const
{
    return 0;
}


bool SCH_IO_ALTIUM::isBinaryFile( const wxString& aFileName )
{
    // Compound File Binary Format header
    return IO_UTILS::fileHasBinaryHeader( aFileName, IO_UTILS::COMPOUND_FILE_HEADER );
}


bool SCH_IO_ALTIUM::isASCIIFile( const wxString& aFileName )
{
    // ASCII file format
    return IO_UTILS::fileStartsWithPrefix( aFileName, wxS( "|HEADER=" ), false );
}


bool SCH_IO_ALTIUM::checkFileHeader( const wxString& aFileName )
{
    return isBinaryFile( aFileName ) || isASCIIFile( aFileName );
}


bool SCH_IO_ALTIUM::CanReadSchematicFile( const wxString& aFileName ) const
{
    if( !SCH_IO::CanReadSchematicFile( aFileName ) )
        return false;

    return checkFileHeader( aFileName );
}


bool SCH_IO_ALTIUM::CanReadLibrary( const wxString& aFileName ) const
{
    if( !SCH_IO::CanReadLibrary( aFileName ) )
        return false;

    return checkFileHeader( aFileName ) || ALTIUM_PROTEL2_SCHLIB::IsProtel2SchLib( aFileName );
}


int SCH_IO_ALTIUM::pinTextSize() const
{
    if( !m_altiumSheet || m_altiumSheet->fonts.empty() )
        return 0;

    int fontId = m_altiumSheet->systemFontId;

    if( fontId <= 0 || fontId > static_cast<int>( m_altiumSheet->fonts.size() ) )
        fontId = 1;

    // The size the system font's text would take, not its face: KiCad draws pins in its default font
    EDA_TEXT sized( schIUScale );
    SetTextFont( &sized, fontId );

    return sized.GetTextHeight();
}


namespace
{
/**
 * Show a part in Altium's normal display mode when it has nothing in the one it was placed in.
 *
 * Altium draws a part placed in an alternate display mode in its normal mode when the library part
 * has no graphics for that part in the alternate one.  Such an instance would otherwise show the
 * empty body style KiCad writes for it, with no pins.
 */
void useNormalBodyStyleWhenEmpty( SCH_SYMBOL* aSymbol, LIB_SYMBOL* aLibSymbol )
{
    if( aSymbol->GetBodyStyle() <= 1 )
        return;

    if( aLibSymbol->GetUnitDrawItems( aSymbol->GetUnit(), aSymbol->GetBodyStyle() ).empty() )
        aSymbol->SetBodyStyle( 1 );
}
} // namespace


void SCH_IO_ALTIUM::fixupSymbolPinNameNumbers( SYMBOL* aSymbol )
{
    std::vector<SCH_PIN*> pins;

    if( aSymbol->Type() == SCH_SYMBOL_T )
        pins = static_cast<SCH_SYMBOL*>( aSymbol )->GetPins( nullptr );
    else if( aSymbol->Type() == LIB_SYMBOL_T )
        pins = static_cast<LIB_SYMBOL*>( aSymbol )->GetGraphicalPins( 0, 0 );


    bool names_visible = false;
    bool numbers_visible = false;

    for( SCH_PIN* pin : pins )
    {
        if( pin->GetNameTextSize() > 0 && !pin->GetName().empty() )
            names_visible = true;

        if( pin->GetNumberTextSize() > 0 && !pin->GetNumber().empty() )
            numbers_visible = true;
    }

    // Hidden pin text keeps the system font's size where there is one
    int pinSize = pinTextSize();

    if( !names_visible )
    {
        for( SCH_PIN* pin : pins )
            pin->SetNameTextSize( pinSize > 0 ? pinSize : schIUScale.MilsToIU( DEFAULT_PINNAME_SIZE ) );

        aSymbol->SetShowPinNames( false );
    }
    else
    {
        // Altium prints a pin name 70 mil inside the body's edge
        aSymbol->SetPinNameOffset( schIUScale.MilsToIU( 70 ) );
    }

    if( !numbers_visible )
    {
        for( SCH_PIN* pin : pins )
            pin->SetNumberTextSize( pinSize > 0 ? pinSize : schIUScale.MilsToIU( DEFAULT_PINNUM_SIZE ) );

        aSymbol->SetShowPinNumbers( false );
    }
}


wxString SCH_IO_ALTIUM::getLibName()
{
    if( m_libName.IsEmpty() )
    {
        // Try to come up with a meaningful name
        m_libName = m_schematic->Project().GetProjectName();

        if( m_libName.IsEmpty() )
        {
            wxFileName fn( m_rootSheet->GetFileName() );
            m_libName = fn.GetName();
        }

        if( m_libName.IsEmpty() )
            m_libName = "noname";

        m_libName += "-altium-import";
        m_libName = LIB_ID::FixIllegalChars( m_libName, true ).wx_str();
    }

    return m_libName;
}


bool SCH_IO_ALTIUM::isForeignSymbolLibrary( const wxString& aNickname )
{
    if( auto it = m_foreignSymbolLibs.find( aNickname ); it != m_foreignSymbolLibs.end() )
        return it->second;

    SYMBOL_LIBRARY_ADAPTER* adapter = nullptr;

    if( m_schematic )
        adapter = PROJECT_SCH::SymbolLibAdapter( &m_schematic->Project() );

    bool isForeign = adapter && adapter->GetRow( aNickname ).has_value();

    // A source library is registered in the project's table before the import. One the Altium project lists but
    // does not have is not there, and another table's library of that name is not it
    if( isForeign && m_sourceSymbolLibs.count( aNickname ) )
        isForeign = !adapter->GetRow( aNickname, LIBRARY_TABLE_SCOPE::PROJECT ).has_value();

    m_foreignSymbolLibs[aNickname] = isForeign;
    return isForeign;
}


wxFileName SCH_IO_ALTIUM::getLibFileName()
{
    wxFileName fn( m_schematic->Project().GetProjectPath(), getLibName(), FILEEXT::KiCadSymbolLibFileExtension );

    return fn;
}


/**
 * The sheet which our export puts above the top-level sheets of a design that has several, as Altium compiles one top
 * sheet only: the id of each of its sheet symbols by the lower case name of its document, or nothing for any other
 * sheet. It holds sheet symbols with ids of ours and nothing of a design; one that was drawn on since is kept.
 */
static std::map<wxString, wxString> addedTopSheetSymbols( const wxString& aFileName )
{
    std::map<wxString, wxString> symbols;
    wxString                     id;

    try
    {
        ALTIUM_COMPOUND_FILE            file( aFileName );
        const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "FileHeader" } );

        if( !entry )
            return {};

        ALTIUM_BINARY_PARSER reader( file, entry );
        int                  index = -1; // of a record among those after the header
        int                  templateIndex = -1;

        while( reader.GetRemainingBytes() > 0 )
        {
            const std::map<wxString, wxString> properties = reader.ReadProperties();

            // the header has no record number
            if( !properties.count( wxS( "RECORD" ) ) )
                continue;

            index++;

            // the border and title block are the template's, not a drawing
            if( templateIndex >= 0
                && ALTIUM_PROPS_UTILS::ReadInt( properties, wxS( "OWNERINDEX" ), -1 ) == templateIndex )
            {
                continue;
            }

            switch( static_cast<ALTIUM_SCH_RECORD>( ALTIUM_PROPS_UTILS::ReadInt( properties, wxS( "RECORD" ), 0 ) ) )
            {
            case ALTIUM_SCH_RECORD::SHEET_SYMBOL:
                id = ALTIUM_PROPS_UTILS::ReadString( properties, wxS( "UNIQUEID" ), wxEmptyString );

                if( !IsAltiumTopSheetId( id ) )
                    return {};

                break;

            case ALTIUM_SCH_RECORD::FILE_NAME:
                symbols[wxFileName( ALTIUM_PROPS_UTILS::ReadString( properties, wxS( "TEXT" ), wxEmptyString ),
                                    wxPATH_WIN )
                                .GetFullName()
                                .Lower()] = id;
                break;

            case ALTIUM_SCH_RECORD::TEMPLATE: templateIndex = index; break;

            // what a document has besides a drawing: its own settings and parameters
            case ALTIUM_SCH_RECORD::SHEET:
            case ALTIUM_SCH_RECORD::SHEET_NAME:
            case ALTIUM_SCH_RECORD::PARAMETER: break;

            default: return {};
            }
        }
    }
    catch( const std::exception& )
    {
        // no compound file is none of ours; the parser says what is wrong with it
        return {};
    }

    return symbols;
}


SCH_SHEET* SCH_IO_ALTIUM::LoadSchematicProject( SCHEMATIC*                         aSchematic [[maybe_unused]],
                                                const std::map<std::string, UTF8>* aProperties )
{
    int x = 1;
    int y = 1;
    int page = 1;

    std::map<wxString, SCH_SHEET*> sheets;
    wxFileName                     project( aProperties->at( "project_file" ) );

    for( auto& [key, filestring] : *aProperties )
    {
        if( key.starts_with( "sch" ) )
            m_projectDocuments.emplace_back( filestring );
    }

    // the ids of the symbols on the sheet our export added, which is not read
    std::map<wxString, wxString> topSymbols;

    for( auto& [key, filestring] : *aProperties )
    {
        if( !key.starts_with( "sch" ) )
            continue;

        wxFileName fn( filestring );

        if( std::map<wxString, wxString> added = addedTopSheetSymbols( fn.GetFullPath() ); !added.empty() )
        {
            topSymbols.merge( added );
            continue;
        }

        // Check if this file was already loaded as a subsheet of another sheet.
        // This can happen when the project file lists sheets in an order where a parent
        // sheet is processed before its subsheets. We need to handle potential case
        // differences in filenames (e.g., LVDS.SCHDOC vs LVDS.SchDoc).
        // The sources are compared, as a sheet file can take a suffix its source does not have
        if( std::ranges::any_of( m_parsedFiles,
                                 [&]( const wxString& aParsed )
                                 {
                                     return aParsed.IsSameAs( AltiumParseKey( fn ), false );
                                 } ) )
        {
            continue;
        }

        VECTOR2I pos = VECTOR2I( x * schIUScale.MilsToIU( 1000 ), y * schIUScale.MilsToIU( 1000 ) );

        std::unique_ptr<SCH_SHEET> sheet = std::make_unique<SCH_SHEET>( m_rootSheet, pos );
        SCH_SCREEN*                screen = new SCH_SCREEN( m_schematic );
        sheet->SetScreen( screen );

        // The file uuid becomes the top-level sheet uuid on load, so instance paths must start with it
        sheet->SyncUuidToScreen();

        wxFileName kicad_fn( claimSheetFile( fn.GetName() ) );

        // Sheet uses relative filename, screen uses full path
        sheet->SetFileName( kicad_fn.GetFullName() );
        screen->SetFileName( kicad_fn.GetFullPath() );

        wxCHECK2( sheet && screen, continue );

        wxString pageNo = wxString::Format( wxT( "%d" ), page++ );

        m_sheetPath.push_back( sheet.get() );

        // Parse from the original Altium file location
        ParseAltiumSch( fn.GetFullPath() );

        // A parent read later shows this screen rather than a second copy, so the cleanup below finds both
        m_loadedScreens.emplace( std::vector<wxString>{ AltiumParseKey( fn ) }, screen );

        // Sheets created here won't have names set by ParseSheetName (which only applies
        // to sheet symbols within a parent). Derive a name from the Altium filename.
        if( sheet->GetName().Trim().empty() )
        {
            std::set<wxString> existingNames;

            for( auto& [path, existing] : sheets )
                existingNames.insert( existing->GetName() );

            sheet->SetName( AltiumDeriveSheetName( fn.GetFullPath(), existingNames ) );
        }

        m_sheetPath.SetPageNumber( pageNo );
        m_sheetPath.pop_back();

        SCH_SCREEN* currentScreen = m_rootSheet->GetScreen();

        wxCHECK2( currentScreen, continue );

        sheet->SetParent( m_sheetPath.Last() );
        SCH_SHEET* sheetPtr = sheet.release();
        currentScreen->Append( sheetPtr );

        sheets[AltiumParseKey( fn ).Lower()] = sheetPtr;

        x += 2;

        if( x > 10 ) // Start next row of sheets.
        {
            x = 1;
            y += 2;
        }
    }

    // If any of the sheets in the project is a subsheet, then remove the sheet from the root sheet.
    // The root sheet only contains sheets that are not referenced by any other sheet in a
    // pseudo-flat structure.
    for( auto& [sourceKey, sheet] : sheets )
    {
        if( m_subsheetFiles.contains( sourceKey ) )
            getCurrentScreen()->Remove( sheet );

        // the annotation file names the parts below through the symbol which is not read
        if( auto id = topSymbols.find( wxFileName( sourceKey ).GetFullName().Lower() ); id != topSymbols.end() )
            m_altiumSheetToUid[sheet] = id->second;
    }

    return m_rootSheet;
}


SCH_SHEET* SCH_IO_ALTIUM::LoadSchematicFile( const wxString& aFileName, SCHEMATIC* aSchematic, SCH_SHEET* aAppendToMe,
                                             const std::map<std::string, UTF8>* aProperties )
{
    wxCHECK( ( !aFileName.IsEmpty() || !aProperties->empty() ) && aSchematic, nullptr );

    wxFileName fileName( aFileName );
    fileName.SetExt( FILEEXT::KiCadSchematicFileExtension );
    m_schematic = aSchematic;

    // Importer may be reused so reset per-import state or freed pointers leak into the new hierarchy
    m_parsingFiles.clear();
    m_loadedScreens.clear();
    m_drawingSheets.clear();
    m_sheetParameters.clear();
    m_missingScreens.clear();
    m_projectDocuments.clear();
    m_sheetFiles.clear();
    m_parsedFiles.clear();
    m_subsheetFiles.clear();
    m_rootSheetFile.clear();
    m_sheetSpecialStrings.clear();
    m_unsetSheetParams.clear();
    m_sheets.clear();
    m_hasPorts = false;
    m_hasSheetEntries = false;
    m_netNameRanks.clear();
    m_hostItems.clear();
    m_hostAliases.clear();

    if( aAppendToMe )
        noteHostNames( *aSchematic );

    m_sheetPath = SCH_SHEET_PATH();
    m_rootFilepath.clear();
    m_altiumSymbolToUid.clear();
    m_altiumSheetToUid.clear();
    m_usedAltiumIds.clear();
    m_annotation.clear();

    // The designators of each copy of a sheet used more than once, where the project keeps them
    if( aProperties && aProperties->count( "annotation_file" ) )
    {
        wxFFile  file( aProperties->at( "annotation_file" ).wx_str(), wxS( "rb" ) );
        wxString text;

        if( file.IsOpened() && file.ReadAll( &text, wxConvAuto() ) )
        {
            for( const ALTIUM_ANNOTATION_ENTRY& entry : ParseAltiumAnnotation( text ) )
                m_annotation[entry.m_uniqueId] = entry.m_physicalDesignator;
        }
    }

    // The root, or the first sheet of a project, is saved as the project's schematic
    if( !m_schematic->Project().GetProjectName().IsEmpty() )
    {
        m_rootSheetFile = wxFileName( m_schematic->Project().GetProjectPath(), m_schematic->Project().GetProjectName(),
                                      FILEEXT::KiCadSchematicFileExtension )
                                  .GetFullPath();
    }

    // Only the source libraries the project import registers may lend their nicknames
    wxString              symbolCacheNickname;
    std::vector<wxString> sourceSymbolLibs;
    IMPORT_PROJ_PROPS::ReadSymbolProps( aProperties, symbolCacheNickname, sourceSymbolLibs );
    m_sourceSymbolLibs = std::set<wxString>( sourceSymbolLibs.begin(), sourceSymbolLibs.end() );
    m_foreignSymbolLibs.clear();

    // Collect the font substitution warnings (RAII - automatically reset on scope exit)
    FONTCONFIG_REPORTER_SCOPE fontconfigScope( &LOAD_INFO_REPORTER::GetInstance() );

    if( aAppendToMe )
    {
        wxCHECK_MSG( aSchematic->IsValid(), nullptr, "Can't append to a schematic with no root!" );
        m_rootSheet = aAppendToMe;

        // The appended sheets must not take a file the host schematic already saves to
        SCH_SCREENS hostScreens( aSchematic->Root() );

        for( SCH_SCREEN* screen = hostScreens.GetFirst(); screen; screen = hostScreens.GetNext() )
        {
            wxFileName saved( screen->GetFileName() );
            saved.SetExt( FILEEXT::KiCadSchematicFileExtension );
            m_sheetFiles.insert( saved.GetFullPath().Lower() );
        }
    }
    else
    {
        m_rootSheet = new SCH_SHEET( aSchematic );
        m_rootSheet->SetFileName( fileName.GetFullPath() );

        // For project imports (empty filename), the root sheet becomes the virtual root
        // container. Don't call SetTopLevelSheets yet - that will happen after
        // LoadSchematicProject populates the sheet hierarchy.
        if( aFileName.empty() )
        {
            const_cast<KIID&>( m_rootSheet->m_Uuid ) = niluuid;
        }
        else
        {
            // For single-file imports, set as top-level sheet immediately and assign
            // a placeholder page number that will be updated if we find a pageNumber record.
            aSchematic->SetTopLevelSheets( { m_rootSheet } );

            SCH_SHEET_PATH sheetpath;
            sheetpath.push_back( m_rootSheet );
            sheetpath.SetPageNumber( "#" );
        }
    }

    if( !m_rootSheet->GetScreen() )
    {
        SCH_SCREEN* screen = new SCH_SCREEN( m_schematic );
        screen->SetFileName( aFileName );
        m_rootSheet->SetScreen( screen );

        // For single-file import, use the screen's UUID for the root sheet
        if( !aFileName.empty() )
            m_rootSheet->SyncUuidToScreen();
    }

    m_sheetPath.push_back( m_rootSheet );

    SCH_SCREEN* rootScreen = m_rootSheet->GetScreen();
    wxCHECK( rootScreen, nullptr );

    SCH_SHEET_INSTANCE sheetInstance;

    sheetInstance.m_Path = m_sheetPath.Path();
    sheetInstance.m_PageNumber = wxT( "#" );

    rootScreen->m_sheetInstances.emplace_back( sheetInstance );

    if( aFileName.empty() )
        LoadSchematicProject( aSchematic, aProperties );
    else
        ParseAltiumSch( aFileName );

    // Only now is every page where it stays: the pages of one sheet are read at the same coordinates and placed
    // one below another, and a pass between them would join and cut wires of different pages. It comes before
    // net labels are made global, which would make them count as ports
    SCH_SCREENS parsedSheets( m_rootSheet );

    for( SCH_SCREEN* screen = parsedSheets.GetFirst(); screen; screen = parsedSheets.GetNext() )
        AddAutomaticJunctions( screen );

    if( aFileName.empty() )
    {
        std::vector<SCH_SHEET*> topLevelSheets;

        for( SCH_ITEM* item : rootScreen->Items().OfType( SCH_SHEET_T ) )
        {
            SCH_SHEET* sheet = static_cast<SCH_SHEET*>( item );

            // Skip the temporary root sheet itself if it somehow ended up in its own screen
            if( sheet != m_rootSheet )
                topLevelSheets.push_back( sheet );
        }

        // Remove sheets from the temporary root screen before transferring ownership
        // to the schematic. Otherwise the screen destructor will delete them.
        for( SCH_SHEET* sheet : topLevelSheets )
            rootScreen->Remove( sheet );

        if( !topLevelSheets.empty() )
            aSchematic->SetTopLevelSheets( topLevelSheets );

        m_rootSheet = &aSchematic->Root();

        wxString projectFile;

        if( aProperties->count( "project_file" ) )
            projectFile = aProperties->at( "project_file" ).wx_str();

        ApplyNetScope( projectFile, topLevelSheets );
    }

    // How Altium orders the names of a net: without a project, as with the option off
    const bool isPowerPortFirst = aProperties && aProperties->count( "project_file" )
                                  && AltiumPowerPortNamesTakePriority( aProperties->at( "project_file" ) );

    // Once what joins what is known
    unifyNetNameCase( aAppendToMe, isPowerPortFirst );

    if( !aAppendToMe )
    {
        NormalizeRepeatedSheetInstances();
        OrderSheetPinIdentities();
        EnsureSymbolInstancesOnHierarchy();
        ApplyAnnotation();
    }

    if( m_reporter )
    {
        for( auto& [msg, severity] : m_errorMessages )
            m_reporter->Report( msg, severity );
    }

    m_errorMessages.clear();

    std::map<wxString, wxString> projectParameters;

    if( aProperties && aProperties->count( "project_file" ) )
    {
        projectParameters = ParseAltiumProjectParameters( aProperties->at( "project_file" ) );

        ApplyAltiumProjectParametersToProject( &m_schematic->Project(), projectParameters );

        // A sheet without a date of its own takes the project's, so the title block carries the
        // document's date rather than none
        wxString projectDate;

        for( const char* name : { "DATE", "DOCUMENTDATE" } )
        {
            auto it = projectParameters.find( wxString( name ) );

            if( projectDate.IsEmpty() && it != projectParameters.end() && it->second != wxS( "*" ) )
                projectDate = it->second;
        }

        if( !projectDate.IsEmpty() )
        {
            SCH_SCREENS screens( m_rootSheet );

            for( SCH_SCREEN* screen = screens.GetFirst(); screen; screen = screens.GetNext() )
            {
                if( screen->GetTitleBlock().GetDate().IsEmpty() )
                {
                    TITLE_BLOCK titleBlock = screen->GetTitleBlock();
                    titleBlock.SetDate( projectDate );
                    screen->SetTitleBlock( titleBlock );
                }
            }
        }
    }

    FillTitleBlocks( projectParameters );

    if( !aAppendToMe )
        EmbedDrawingSheet();

    // anything still undefined has no value, which Altium shows as nothing, and a sheet parameter that
    // Altium leaves as "*" is undefined unless the project gives it a value
    for( const wxString& name : m_sheetSpecialStrings )
        m_schematic->Project().GetTextVars().emplace( name, wxString() );

    for( const wxString& name : m_unsetSheetParams )
        m_schematic->Project().GetTextVars().emplace( name, wxString() );

    SCH_SCREENS allSheets( m_rootSheet );

    // a Comment naming a parameter the component lacks shows empty in Altium
    std::map<SCH_SYMBOL*, bool> resolves;

    for( const SCH_SHEET_PATH& path : SCH_SHEET_LIST( m_rootSheet ) )
    {
        SCH_SCREEN* screen = path.LastScreen();

        if( !screen )
            continue;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL*     symbol = static_cast<SCH_SYMBOL*>( item );
            const wxString& text = symbol->GetField( FIELD_T::VALUE )->GetText();

            // only a Comment that is nothing but one variable reference
            if( !text.StartsWith( wxS( "${" ) ) || !text.EndsWith( wxS( "}" ) )
                || text.find( '}', 2 ) != text.length() - 1 || text.find( wxS( "${" ), 2 ) != wxString::npos )
            {
                continue;
            }

            wxString name = text.Mid( 2, text.length() - 3 );
            bool     known = m_schematic->Project().GetTextVars().count( name ) > 0;

            for( const SCH_FIELD& field : symbol->GetFields() )
                known |= field.GetName().IsSameAs( name, false );

            known |= symbol->ResolveTextVar( &path, &name, wxEmptyString );
            resolves[symbol] |= known;
        }
    }

    for( const auto& [symbol, known] : resolves )
    {
        if( !known )
            symbol->GetField( FIELD_T::VALUE )->SetText( wxEmptyString );
    }

    // Each symbol keeps the definition drawn in the design.  Linking to the libraries would swap in whatever a source
    // library of the project holds under the name now, which may have changed since the part was placed, so only
    // the screens' own copies are made
    for( SCH_SCREEN* screen = allSheets.GetFirst(); screen; screen = allSheets.GetNext() )
    {
        std::vector<SCH_SYMBOL*> symbols;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
            symbols.push_back( static_cast<SCH_SYMBOL*>( item ) );

        for( SCH_SYMBOL* symbol : symbols )
        {
            screen->Remove( symbol );
            screen->Append( symbol );
        }
    }

    allSheets.ClearEditFlags();

    // Apply Altium project variants to schematic symbols
    if( aProperties && aProperties->count( "project_file" ) )
    {
        const wxString& projectFile = aProperties->at( "project_file" );

        auto variants = ParseAltiumProjectVariants( projectFile );

        if( !variants.empty() )
        {
            // Build lookups keyed by both UniqueId and designator. UniqueId is preferred
            // because repeated-channel designs can have multiple components sharing a
            // designator but with distinct UniqueIds.
            using ENTRY_LIST = std::vector<std::pair<wxString, const ALTIUM_VARIANT_ENTRY*>>;

            std::map<wxString, ENTRY_LIST> variantsByUid;
            std::map<wxString, ENTRY_LIST> variantsByDesignator;

            for( const ALTIUM_PROJECT_VARIANT& pv : variants )
            {
                m_schematic->AddVariant( pv.name );

                if( !pv.description.empty() && pv.description != pv.name )
                    m_schematic->SetVariantDescription( pv.name, pv.description );

                for( const ALTIUM_VARIANT_ENTRY& entry : pv.variations )
                {
                    if( !entry.uniqueId.empty() )
                        variantsByUid[entry.uniqueId].push_back( { pv.name, &entry } );

                    variantsByDesignator[entry.designator].push_back( { pv.name, &entry } );
                }
            }

            SCH_SHEET_LIST sheetList( m_rootSheet );

            for( const SCH_SHEET_PATH& path : sheetList )
            {
                SCH_SCREEN* screen = path.LastScreen();

                if( !screen )
                    continue;

                for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
                {
                    SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

                    ENTRY_LIST applicable;

                    const ENTRY_LIST* uidEntries = nullptr;
                    auto              symUidIt = m_altiumSymbolToUid.find( symbol );

                    if( symUidIt != m_altiumSymbolToUid.end() )
                    {
                        auto varIt = variantsByUid.find( symUidIt->second );

                        if( varIt != variantsByUid.end() )
                            uidEntries = &varIt->second;
                    }

                    if( uidEntries && uidEntries->size() == 1 )
                    {
                        applicable = *uidEntries;
                    }
                    else if( uidEntries )
                    {
                        // A unique id shared by several variations (repeated channels) is
                        // ambiguous; disambiguate with the per-channel designator.
                        wxString ref = symbol->GetRef( &path );

                        for( const auto& namedEntry : *uidEntries )
                        {
                            if( namedEntry.second->designator == ref )
                                applicable.push_back( namedEntry );
                        }
                    }
                    else
                    {
                        wxString ref = symbol->GetRef( &path );
                        auto     varIt = variantsByDesignator.find( ref );

                        if( varIt != variantsByDesignator.end() )
                            applicable = varIt->second;
                    }

                    if( applicable.empty() )
                        continue;

                    for( const auto& [variantName, entry] : applicable )
                    {
                        SCH_SYMBOL_VARIANT variant( variantName );
                        variant.InitializeAttributes( *symbol );

                        if( entry->kind == 1 )
                        {
                            variant.m_DNP = true;
                            variant.m_ExcludedFromBOM = true;
                            variant.m_ExcludedFromPosFiles = true;
                        }
                        else if( entry->kind == 0 )
                        {
                            for( const auto& [key, value] : entry->alternateFields )
                            {
                                if( key.CmpNoCase( wxS( "LibReference" ) ) == 0 )
                                    variant.m_Fields[wxS( "Value" )] = value;
                                else if( key.CmpNoCase( wxS( "Description" ) ) == 0 )
                                    variant.m_Fields[wxS( "Description" )] = value;
                                else if( key.CmpNoCase( wxS( "Footprint" ) ) == 0 )
                                    variant.m_Fields[wxS( "Footprint" )] = value;
                            }
                        }

                        symbol->AddVariant( path, variant );
                    }
                }
            }
        }
    }

    if( aProperties && aProperties->count( "project_file" ) && !isPowerPortFirst )
    {
        NameNetsAfterNetLabels();
    }

    // Set up the default netclass wire & bus width based on imported wires & buses.
    //

    int minWireWidth = std::numeric_limits<int>::max();
    int minBusWidth = std::numeric_limits<int>::max();

    for( SCH_SCREEN* screen = allSheets.GetFirst(); screen != nullptr; screen = allSheets.GetNext() )
    {
        std::vector<SCH_MARKER*> markers;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_LINE_T ) )
        {
            SCH_LINE* line = static_cast<SCH_LINE*>( item );

            if( line->IsWire() && line->GetLineWidth() > 0 )
                minWireWidth = std::min( minWireWidth, line->GetLineWidth() );

            if( line->IsBus() && line->GetLineWidth() > 0 )
                minBusWidth = std::min( minBusWidth, line->GetLineWidth() );
        }
    }

    std::shared_ptr<NET_SETTINGS>& netSettings = m_schematic->Project().GetProjectFile().NetSettings();

    if( minWireWidth < std::numeric_limits<int>::max() )
        netSettings->GetDefaultNetclass()->SetWireWidth( minWireWidth );

    if( minBusWidth < std::numeric_limits<int>::max() )
        netSettings->GetDefaultNetclass()->SetBusWidth( minBusWidth );

    // Altium draws a net label with its descender line on the wire. KiCad draws a label's
    // baseline the text offset above it, less the descent and the pen, so set the offset that puts
    // the commonest label font's descender on the wire
    if( !m_netLabelFonts.empty() )
    {
        auto commonest = std::max_element( m_netLabelFonts.begin(), m_netLabelFonts.end(),
                                           []( const auto& a, const auto& b )
                                           {
                                               return a.second < b.second;
                                           } );

        const auto& [face, bold, italic] = commonest->first;
        KIFONT::FONT* kifont = face.IsEmpty() ? nullptr : KIFONT::FONT::GetFont( face, bold, italic );

        if( kifont && kifont->IsOutline() )
        {
            double ascent = 0.0;
            double descent = 0.0;
            static_cast<KIFONT::OUTLINE_FONT*>( kifont )->GetAscentAndDescent( ascent, descent );

            // in text sizes: the descent, the stroke font's own offset of 0.17, and half the pen
            double descentInSizes = KIFONT::OUTLINE_FONT::GetEmHeightPerTextSize() * descent;
            double pen = bold ? 0.2 : 0.125;
            double ratio = std::max( 0.0, descentInSizes - 0.17 - pen );

            m_schematic->Settings().m_TextOffsetRatio = std::round( ratio * 10000.0 ) / 10000.0;
        }

        m_netLabelFonts.clear();
    }

    // Net classes named by parameter sets. Settings left unset are the Default class's, and the
    // board's import or rules may give the class its own
    for( const wxString& className : m_parameterSetNetClasses )
    {
        if( className == NETCLASS::Default || netSettings->HasNetclass( className ) )
            continue;

        std::shared_ptr<NETCLASS> netclass = std::make_shared<NETCLASS>( className, false );
        netSettings->SetNetclass( className, netclass );
    }

    m_parameterSetNetClasses.clear();

    return m_rootSheet;
}


SCH_SCREEN* SCH_IO_ALTIUM::getCurrentScreen()
{
    return m_sheetPath.LastScreen();
}


SCH_SHEET* SCH_IO_ALTIUM::getCurrentSheet()
{
    return m_sheetPath.Last();
}


void SCH_IO_ALTIUM::CreateAliases()
{
    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    std::vector<SCH_LINE*>                     busLines;
    std::map<VECTOR2I, std::vector<SCH_LINE*>> busLineMap;

    for( SCH_ITEM* elem : screen->Items().OfType( SCH_LINE_T ) )
    {
        SCH_LINE* line = static_cast<SCH_LINE*>( elem );

        if( line->IsBus() )
        {
            busLines.push_back( line );
            busLineMap[line->GetStartPoint()].push_back( line );
            busLineMap[line->GetEndPoint()].push_back( line );
        }
    }

    std::function<SCH_LABEL*( VECTOR2I, std::set<SCH_LINE*>& )> walkBusLine =
            [&]( const VECTOR2I& aStart, std::set<SCH_LINE*>& aVisited ) -> SCH_LABEL*
    {
        auto it = busLineMap.find( aStart );

        if( it == busLineMap.end() )
            return nullptr;

        for( SCH_LINE* line : it->second )
        {
            // Skip lines we've already checked to avoid cycles
            if( aVisited.count( line ) )
                continue;

            aVisited.insert( line );

            for( SCH_ITEM* elem : screen->Items().Overlapping( SCH_LABEL_T, line->GetBoundingBox() ) )
            {
                SCH_LABEL* label = static_cast<SCH_LABEL*>( elem );

                if( line->HitTest( label->GetPosition() ) )
                    return label;
            }

            SCH_LABEL* result = walkBusLine( KIGEOM::GetOtherEnd( line->GetSeg(), aStart ), aVisited );

            if( result )
                return result;
        }

        return nullptr;
    };

    for( auto& [_, harness] : m_altiumHarnesses )
    {
        std::shared_ptr<BUS_ALIAS> alias = std::make_shared<BUS_ALIAS>();
        alias->SetName( harness.m_name );

        for( HARNESS::HARNESS_PORT& port : harness.m_ports )
            alias->AddMember( port.m_name );

        screen->AddBusAlias( alias );

        VECTOR2I  pos;
        BOX2I     box( harness.m_location, harness.m_size );
        SCH_LINE* busLine = nullptr;

        for( SCH_ITEM* elem : screen->Items().Overlapping( SCH_LINE_T, box ) )
        {
            SCH_LINE* line = static_cast<SCH_LINE*>( elem );

            if( !line->IsBus() )
                continue;

            busLine = line;

            for( const VECTOR2I& pt : line->GetConnectionPoints() )
            {
                if( box.Contains( pt ) )
                {
                    pos = pt;
                    break;
                }
            }
        }

        if( !busLine )
        {
            auto labels = screen->Items().Overlapping( SCH_HIER_LABEL_T, box );

            if( auto it = labels.begin(); it != labels.end() )
            {
                SCH_HIERLABEL* label = static_cast<SCH_HIERLABEL*>( *it );

                pos = label->GetPosition();
                VECTOR2I center = box.GetCenter();
                int      delta_x = center.x - pos.x;
                int      delta_y = center.y - pos.y;

                if( std::abs( delta_x ) > std::abs( delta_y ) )
                {
                    busLine = new SCH_LINE( pos, SCH_LAYER_ID::LAYER_BUS );
                    busLine->SetEndPoint( VECTOR2I( center.x, pos.y ) );
                    busLine->SetFlags( IS_NEW );
                    screen->Append( busLine );
                }
                else
                {
                    busLine = new SCH_LINE( pos, SCH_LAYER_ID::LAYER_BUS );
                    busLine->SetEndPoint( VECTOR2I( pos.x, center.y ) );
                    busLine->SetFlags( IS_NEW );
                    screen->Append( busLine );
                }
            }
        }

        if( !busLine )
            continue;

        std::set<SCH_LINE*> visited;
        SCH_LABEL*          label = walkBusLine( pos, visited );

        // Altium supports two different naming conventions for harnesses.  If there is a specific
        // harness name, then the nets inside the harness will be named harnessname.netname.
        // However, if there is no harness name, the nets will be named just netname.

        // KiCad bus labels need some special handling to be recognized as bus labels
        if( label && !label->GetText().StartsWith( wxT( "{" ) ) )
            label->SetText( label->GetText() + wxT( "{" ) + harness.m_name + wxT( "}" ) );

        if( !label )
        {
            label = new SCH_LABEL( busLine->GetStartPoint(), wxT( "{" ) + harness.m_name + wxT( "}" ) );
            label->SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );

            if( busLine->GetEndPoint().x < busLine->GetStartPoint().x )
                label->SetHorizJustify( GR_TEXT_H_ALIGN_RIGHT );
            else
                label->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );

            screen->Append( label );
        }

        if( harness.m_ports.empty() )
            continue;

        // Draw the bus line from the individual ports to the harness

        bool isVertical = true;

        if( harness.m_ports.size() > 1 )
        {
            VECTOR2I first = harness.m_ports.front().m_location;
            VECTOR2I last = harness.m_ports.back().m_location;

            if( first.y == last.y )
                isVertical = false;
        }

        if( isVertical )
        {
            VECTOR2I bottom = harness.m_ports.front().m_entryLocation;
            VECTOR2I top = harness.m_ports.front().m_entryLocation;
            int      delta_space = EDA_UNIT_UTILS::Mils2IU( schIUScale, 100 );

            for( HARNESS::HARNESS_PORT& port : harness.m_ports )
            {
                if( port.m_entryLocation.y > bottom.y )
                    bottom = port.m_entryLocation;

                if( port.m_entryLocation.y < top.y )
                    top = port.m_entryLocation;
            }

            VECTOR2I  last_pt;
            SCH_LINE* line = new SCH_LINE( bottom, SCH_LAYER_ID::LAYER_BUS );
            line->SetStartPoint( bottom );
            line->SetEndPoint( top );
            line->SetLineWidth( busLine->GetLineWidth() );
            line->SetLineColor( busLine->GetLineColor() );
            screen->Append( line );

            last_pt = ( busLine->GetStartPoint() - line->GetEndPoint() ).SquaredEuclideanNorm()
                                      < ( busLine->GetStartPoint() - line->GetStartPoint() ).SquaredEuclideanNorm()
                              ? line->GetEndPoint()
                              : line->GetStartPoint();

            // If the busline is not on the save y coordinate as the bus/wire connectors, add a short
            // hop to bring the bus down to the level of the connectors
            if( last_pt.y != busLine->GetStartPoint().y )
            {
                line = new SCH_LINE( last_pt, SCH_LAYER_ID::LAYER_BUS );
                line->SetStartPoint( last_pt );

                if( alg::signbit( busLine->GetStartPoint().x - last_pt.x ) )
                    line->SetEndPoint( last_pt + VECTOR2I( -delta_space, 0 ) );
                else
                    line->SetEndPoint( last_pt + VECTOR2I( delta_space, 0 ) );

                line->SetLineWidth( busLine->GetLineWidth() );
                line->SetLineColor( busLine->GetLineColor() );
                screen->Append( line );
                last_pt = line->GetEndPoint();

                line = new SCH_LINE( last_pt, SCH_LAYER_ID::LAYER_BUS );
                line->SetStartPoint( last_pt );
                line->SetEndPoint( last_pt + VECTOR2I( 0, busLine->GetStartPoint().y - last_pt.y ) );
                line->SetLineWidth( busLine->GetLineWidth() );
                line->SetLineColor( busLine->GetLineColor() );
                screen->Append( line );
                last_pt = line->GetEndPoint();
            }

            line = new SCH_LINE( last_pt, SCH_LAYER_ID::LAYER_BUS );
            line->SetStartPoint( last_pt );
            line->SetEndPoint( busLine->GetStartPoint() );
            line->SetLineWidth( busLine->GetLineWidth() );
            line->SetLineColor( busLine->GetLineColor() );
            screen->Append( line );
        }
    }
}


wxString AltiumWrapBusLabel( const wxString& aText )
{
    // Altium marks bus membership by geometry alone (a scalar label placed on a bus line);
    // KiCad needs the same label expressed as a single-member bus group to make the
    // connection.  Already-formatted bus labels are left untouched.
    if( SCH_CONNECTION::IsBusLabel( aText ) )
        return aText;

    // Spaces and commas separate members inside a bus group, so a multi-word net name would
    // otherwise fan out into several members.  Quote such names so the bus-group reader in
    // NET_SETTINGS::ParseBusGroup keeps the whole name as a single member.
    if( aText.Contains( wxT( " " ) ) || aText.Contains( wxT( "," ) ) )
        return wxT( "{\"" ) + EscapeString( aText, CTX_QUOTED_STR ) + wxT( "\"}" );

    return wxT( "{" ) + aText + wxT( "}" );
}


wxString AltiumDeriveSheetName( const wxString& aFilename, const std::set<wxString>& aExistingNames )
{
    wxString baseName = wxFileName( aFilename ).GetName();
    baseName.Replace( wxT( "/" ), wxT( "_" ) );

    if( baseName.Trim().empty() )
        baseName = wxT( "Sheet" );

    wxString sheetName = baseName;

    for( int ii = 1; aExistingNames.count( sheetName ); ++ii )
        sheetName = baseName + wxString::Format( wxT( "_%d" ), ii );

    return sheetName;
}


/**
 * A signal harness which only passes through a sheet has no connector on it, so its type is told by the port or sheet
 * entry at its end alone.  A net label on such a harness names the harness, and takes the type from them.
 */
void SCH_IO_ALTIUM::NameHarnessLabels()
{
    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    // The type of a harness's port or sheet entry, as "{type}", read from the end of its text
    auto typeOf = []( const wxString& aText )
    {
        return aText.EndsWith( wxS( "}" ) ) && aText.Find( '{' ) > 0 ? aText.Mid( aText.Find( '{' ) ) : wxString();
    };

    std::vector<std::pair<VECTOR2I, wxString>> typed;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_HIER_LABEL_T ) )
    {
        SCH_HIERLABEL* port = static_cast<SCH_HIERLABEL*>( item );

        if( wxString type = typeOf( port->GetText() ); !type.IsEmpty() )
            typed.emplace_back( port->GetPosition(), type );
    }

    for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
    {
        for( SCH_SHEET_PIN* pin : static_cast<SCH_SHEET*>( item )->GetPins() )
        {
            if( wxString type = typeOf( pin->GetText() ); !type.IsEmpty() )
                typed.emplace_back( pin->GetPosition(), type );
        }
    }

    // Two segments of one harness meet where either ends on the other
    auto touch = []( const SCH_LINE* aFirst, const SCH_LINE* aSecond )
    {
        return aFirst->HitTest( aSecond->GetStartPoint() ) || aFirst->HitTest( aSecond->GetEndPoint() )
               || aSecond->HitTest( aFirst->GetStartPoint() ) || aSecond->HitTest( aFirst->GetEndPoint() );
    };

    std::set<SCH_LINE*> visited;

    for( SCH_LINE* first : m_signalHarnessLines )
    {
        if( !visited.insert( first ).second )
            continue;

        std::vector<SCH_LINE*> harness = { first };

        for( size_t ii = 0; ii < harness.size(); ++ii )
        {
            for( SCH_LINE* line : m_signalHarnessLines )
            {
                if( !visited.count( line ) && touch( harness[ii], line ) )
                {
                    visited.insert( line );
                    harness.push_back( line );
                }
            }
        }

        auto isOnHarness = [&]( const VECTOR2I& aPosition )
        {
            return std::any_of( harness.begin(), harness.end(),
                                [&]( const SCH_LINE* aLine )
                                {
                                    return aLine->HitTest( aPosition );
                                } );
        };

        auto end = std::find_if( typed.begin(), typed.end(),
                                 [&]( const std::pair<VECTOR2I, wxString>& aEnd )
                                 {
                                     return isOnHarness( aEnd.first );
                                 } );

        if( end == typed.end() )
            continue;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_LABEL_T ) )
        {
            SCH_LABEL* label = static_cast<SCH_LABEL*>( item );

            if( !SCH_CONNECTION::IsBusLabel( label->GetText() ) && isOnHarness( label->GetPosition() ) )
                label->SetText( label->GetText() + end->second );
        }
    }
}


void SCH_IO_ALTIUM::PostProcessBusLabels()
{
    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    bool hasBusLines = false;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_LINE_T ) )
    {
        SCH_LINE* line = static_cast<SCH_LINE*>( item );

        if( line->IsBus() )
        {
            hasBusLines = true;
            break;
        }
    }

    if( !hasBusLines )
        return;

    // Collect labels that need wrapping, then modify them after iteration to avoid
    // modifying the R-tree during traversal.
    std::vector<SCH_LABEL*> labelsToWrap;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_LABEL_T ) )
    {
        SCH_LABEL* label = static_cast<SCH_LABEL*>( item );

        if( SCH_CONNECTION::IsBusLabel( label->GetText() ) )
            continue;

        for( SCH_ITEM* busItem : screen->Items().Overlapping( SCH_LINE_T, label->GetBoundingBox() ) )
        {
            SCH_LINE* busLine = static_cast<SCH_LINE*>( busItem );

            if( busLine->IsBus() && busLine->HitTest( label->GetPosition() ) )
            {
                labelsToWrap.push_back( label );
                break;
            }
        }
    }

    for( SCH_LABEL* label : labelsToWrap )
        label->SetText( AltiumWrapBusLabel( label->GetText() ) );
}


void SCH_IO_ALTIUM::EnsureSheetSymbolNames()
{
    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    std::set<wxString> existingNames;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
    {
        SCH_SHEET* sheet = static_cast<SCH_SHEET*>( item );

        if( !sheet->GetName().Trim().empty() )
            existingNames.insert( sheet->GetName() );
    }

    for( auto& [idx, sheet] : m_sheets )
    {
        if( !sheet->GetName().Trim().empty() )
            continue;

        SCH_FIELD* filenameField = sheet->GetField( FIELD_T::SHEET_FILENAME );
        wxString   filename = filenameField ? filenameField->GetText() : wxString();
        wxString   sheetName = AltiumDeriveSheetName( filename, existingNames );

        sheet->SetName( sheetName );
        existingNames.insert( sheetName );
    }
}


// Altium's junction dot: 60 mil across, in its default dark blue
static void SetAltiumJunctionStyle( SCH_JUNCTION* aJunction )
{
    aJunction->SetDiameter( schIUScale.MilsToIU( 60 ) );
    aJunction->SetColor( COLOR4D( 0.0, 0.0, 128.0 / 255.0, 1.0 ) );
}


void SCH_IO_ALTIUM::AddAutomaticJunctions( SCH_SCREEN* aScreen )
{
    SCH_SCREEN* screen = aScreen;
    wxCHECK( screen, /* void */ );

    // What ends at each point. Wires and buses are apart: neither joins the other except by a bus entry.
    // A pin connects only to a wire, a port or a sheet entry to a wire or a bus, whichever passes there
    struct ENDS
    {
        int m_wires = 0;
        int m_buses = 0;
        int m_pins = 0;
        int m_portsAndSheetEntries = 0;
    };

    std::map<std::pair<int, int>, ENDS> ends;

    auto endsAt = [&]( const VECTOR2I& aPoint ) -> ENDS&
    {
        return ends[{ aPoint.x, aPoint.y }];
    };

    for( SCH_ITEM* item : screen->Items() )
    {
        switch( item->Type() )
        {
        case SCH_LINE_T:
        {
            SCH_LINE* line = static_cast<SCH_LINE*>( item );

            if( !line->IsWire() && !line->IsBus() )
                break;

            for( const VECTOR2I& point : { line->GetStartPoint(), line->GetEndPoint() } )
            {
                if( line->IsWire() )
                    endsAt( point ).m_wires++;
                else
                    endsAt( point ).m_buses++;
            }

            break;
        }

        case SCH_SYMBOL_T: // components and power ports
            for( const VECTOR2I& point : static_cast<SCH_SYMBOL*>( item )->GetConnectionPoints() )
                endsAt( point ).m_pins++;

            break;

        case SCH_SHEET_T:
            for( SCH_SHEET_PIN* pin : static_cast<SCH_SHEET*>( item )->GetPins() )
                endsAt( pin->GetPosition() ).m_portsAndSheetEntries++;

            break;

        case SCH_HIER_LABEL_T: // ports
        case SCH_GLOBAL_LABEL_T: endsAt( item->GetPosition() ).m_portsAndSheetEntries++; break;

        default: break;
        }
    }

    for( const auto& [key, at] : ends )
    {
        const VECTOR2I         point( key.first, key.second );
        std::vector<SCH_LINE*> throughWires;
        std::vector<SCH_LINE*> throughBuses;

        for( SCH_LINE* line : screen->GetBusesAndWires( point, true ) )
        {
            if( line->IsWire() )
                throughWires.push_back( line );
            else if( line->IsBus() )
                throughBuses.push_back( line );
        }

        const int  wireCount = at.m_wires + at.m_pins + at.m_portsAndSheetEntries;
        const int  busCount = at.m_buses + at.m_portsAndSheetEntries;
        const bool isWireJunction =
                ( at.m_wires || !throughWires.empty() ) && wireCount + 2 * static_cast<int>( throughWires.size() ) >= 3;
        const bool isBusJunction =
                ( at.m_buses || !throughBuses.empty() ) && busCount + 2 * static_cast<int>( throughBuses.size() ) >= 3;

        if( !isWireJunction && !isBusJunction )
            continue;

        if( screen->GetItem( point, 0, SCH_JUNCTION_T ) )
            continue;

        SCH_JUNCTION* junction = new SCH_JUNCTION( point );
        SetAltiumJunctionStyle( junction );
        junction->SetFlags( IS_NEW );

        if( !isWireJunction )
            junction->SetLayer( LAYER_BUS_JUNCTION );

        screen->Append( junction );

        for( SCH_LINE* line : isWireJunction ? throughWires : throughBuses )
        {
            SCH_LINE* newSegment = line->NonGroupAware_BreakAt( point );
            screen->Update( line, false );
            screen->Append( newSegment );
        }
    }
}


wxFileName SCH_IO_ALTIUM::ResolveSheetFileName( const wxString& aParentPath, const wxString& aSheetFileName ) const
{
    wxString sheetFileName = aSheetFileName;
    sheetFileName.Replace( wxS( "\\" ), wxS( "/" ) );

    wxFileName loadAltiumFileName( sheetFileName );
    loadAltiumFileName.MakeAbsolute( aParentPath );

    if( loadAltiumFileName.IsFileReadable() )
        return loadAltiumFileName;

    if( !loadAltiumFileName.HasExt() )
    {
        wxFileName withExt( loadAltiumFileName );
        withExt.SetExt( wxT( "SchDoc" ) );

        if( withExt.IsFileReadable() )
            return withExt;
    }

    bool extensionless = !loadAltiumFileName.HasExt();

    wxArrayString files;
    wxDir::GetAllFiles( loadAltiumFileName.GetPath(), &files, wxEmptyString, wxDIR_FILES | wxDIR_HIDDEN );

    for( const wxString& candidate : files )
    {
        wxFileName candidateFname( candidate );

        if( candidateFname.GetFullName().IsSameAs( loadAltiumFileName.GetFullName(), false )
            || ( extensionless && !loadAltiumFileName.GetName().empty()
                 && candidateFname.GetName().IsSameAs( loadAltiumFileName.GetName(), false )
                 && candidateFname.GetExt().IsSameAs( wxT( "SchDoc" ), false ) ) )
        {
            return candidateFname;
        }
    }

    // Altium finds a sheet symbol's file among the project documents by name, wherever either is
    for( const wxFileName& document : m_projectDocuments )
    {
        if( document.IsFileReadable()
            && ( document.GetFullName().IsSameAs( loadAltiumFileName.GetFullName(), false )
                 || ( extensionless && document.GetName().IsSameAs( loadAltiumFileName.GetName(), false ) ) ) )
        {
            return document;
        }
    }

    return loadAltiumFileName;
}


wxString SCH_IO_ALTIUM::annotationKey( const SCH_SHEET_PATH& aSheet, const SCH_SYMBOL& aSymbol ) const
{
    auto symbol = m_altiumSymbolToUid.find( &aSymbol );

    if( symbol == m_altiumSymbolToUid.end() )
        return wxEmptyString;

    wxString key;

    // the top sheets have no sheet symbol, and so no id
    for( size_t level = 0; level < aSheet.size(); level++ )
    {
        if( auto sheet = m_altiumSheetToUid.find( aSheet.at( level ) ); sheet != m_altiumSheetToUid.end() )
            key << '\\' << sheet->second;
    }

    return key << '\\' << symbol->second;
}


bool SCH_IO_ALTIUM::isAnnotatedSheet( const SCH_SHEET_PATH& aSheet ) const
{
    for( const SCH_ITEM* item : aSheet.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
    {
        const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

        if( !symbol->GetField( FIELD_T::REFERENCE )->GetText().StartsWith( wxT( "#" ) )
            && !m_annotation.count( annotationKey( aSheet, *symbol ) ) )
        {
            return false;
        }
    }

    return true;
}


void SCH_IO_ALTIUM::ApplyAnnotation()
{
    wxCHECK( m_schematic, /* void */ );

    if( m_annotation.empty() )
        return;

    for( SCH_SHEET_PATH& sheetPath : m_schematic->Hierarchy() )
    {
        if( !sheetPath.LastScreen() )
            continue;

        for( SCH_ITEM* item : sheetPath.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( auto found = m_annotation.find( annotationKey( sheetPath, *symbol ) ); found != m_annotation.end() )
                symbol->SetRef( &sheetPath, found->second );
        }
    }
}


void SCH_IO_ALTIUM::NormalizeRepeatedSheetInstances()
{
    wxCHECK( m_schematic, /* void */ );

    m_schematic->RefreshHierarchy();

    SCH_SHEET_LIST sheetList = m_schematic->Hierarchy();

    // Identifiers are new on every import, so the groups are ordered by where their sheet symbols are: that order
    // decides the page numbers and the suffixes. The parent's path comes last, to keep two parents in one place apart
    using PLACE = std::vector<std::tuple<int, int, wxString>>;
    std::map<std::tuple<PLACE, wxString, wxString>, std::vector<SCH_SHEET_PATH>> pathsByFile;

    for( const SCH_SHEET_PATH& sheetPath : sheetList )
    {
        if( sheetPath.size() < 2 || !sheetPath.LastScreen() )
            continue;

        wxString sheetFileName = sheetPath.Last()->GetFileName().Lower();

        if( sheetFileName.IsEmpty() )
            continue;

        PLACE parent;

        for( size_t ii = 0; ii + 1 < sheetPath.size(); ++ii )
        {
            const SCH_SHEET* sheet = sheetPath.at( ii );
            parent.emplace_back( sheet->GetPosition().y, sheet->GetPosition().x, sheet->GetName() );
        }

        SCH_SHEET_PATH parentPath = sheetPath;
        parentPath.pop_back();

        pathsByFile[{ parent, sheetFileName, parentPath.Path().AsString() }].push_back( sheetPath );
    }

    // Channels of one file share a screen, where each suffix must be unique
    std::map<wxString, std::set<wxString>> suffixesByFile;
    bool                                   suffixed = false;

    for( auto& [groupKey, sheetPaths] : pathsByFile )
    {
        if( sheetPaths.size() < 2 )
            continue;

        std::sort( sheetPaths.begin(), sheetPaths.end(),
                   []( const SCH_SHEET_PATH& aFirst, const SCH_SHEET_PATH& aSecond )
                   {
                       const VECTOR2I& firstPos = aFirst.Last()->GetPosition();
                       const VECTOR2I& secondPos = aSecond.Last()->GetPosition();

                       if( firstPos.y != secondPos.y )
                           return firstPos.y < secondPos.y;

                       return firstPos.x < secondPos.x;
                   } );

        long basePage = 0;

        for( const SCH_SHEET_PATH& sheetPath : sheetPaths )
        {
            long page = 0;

            if( sheetPath.GetPageNumber().ToLong( &page ) && page > 0 )
                basePage = basePage == 0 ? page : std::min( basePage, page );
        }

        if( basePage == 0 )
        {
            wxString nextPage = sheetList.GetNextPageNumber();
            nextPage.ToLong( &basePage );
        }

        if( basePage == 0 )
            basePage = 1;

        // Copies whose parts the project names one by one need no suffix to tell them apart
        const bool isAnnotated = std::all_of( sheetPaths.begin(), sheetPaths.end(),
                                              [&]( const SCH_SHEET_PATH& aSheet )
                                              {
                                                  return isAnnotatedSheet( aSheet );
                                              } );

        for( size_t ii = 0; ii < sheetPaths.size(); ++ii )
        {
            SCH_SHEET_PATH& sheetPath = sheetPaths[ii];
            SCH_SHEET*      sheet = sheetPath.Last();

            sheetPath.SetPageNumber( wxString::Format( wxT( "%ld" ), basePage + (long) ii ) );

            if( isAnnotated )
                continue;

            // Altium names a channel's parts after its sheet, as R1_CH2, so the channels share one base
            wxString channel = wxT( "_" ) + sheet->GetName();

            for( const wxString reserved : { wxT( " " ), wxT( "?" ), wxT( "," ) } )
                channel.Replace( reserved, wxT( "_" ) );

            std::set<wxString>& used = suffixesByFile[sheet->GetFileName().Lower()];
            wxString            suffix = channel;

            for( int n = 2; !used.insert( suffix ).second; ++n )
                suffix = wxString::Format( wxT( "%s_%d" ), channel, n );

            SCH_FIELD* suffixField = sheet->GetField( FIELD_T::SHEET_REF_SUFFIX );

            if( !suffixField )
                suffixField = sheet->AddField( SCH_FIELD( sheet, FIELD_T::SHEET_REF_SUFFIX ) );

            suffixField->SetText( suffix );
            suffixField->SetVisible( false );
            suffixed = true;

            for( SCH_ITEM* item : sheetPath.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
            {
                SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );
                wxString    baseRef = symbol->GetField( FIELD_T::REFERENCE )->GetText();

                if( baseRef.StartsWith( wxT( "#" ) ) )
                {
                    symbol->AddSheetPathReferenceEntryIfMissing( sheetPath.Path() );
                    continue;
                }

                if( !baseRef.IsEmpty() )
                    symbol->SetRef( &sheetPath, baseRef );
            }
        }
    }

    m_schematic->RefreshHierarchy();

    // Suffix annotation stops at any other reused sheet whose instances share a suffix
    if( suffixed )
    {
        // The collision scan reads suffixes through the suffix numbering gate, so turn it on first
        m_schematic->Settings().m_AnnotateReusedSheetSuffixes = true;

        if( !m_schematic->RefSuffixCollisions( true ).empty() )
            m_schematic->Settings().m_AnnotateReusedSheetSuffixes = false;
    }
}


/**
 * Nets which only their sheet pins name, and name alike, are told apart by a suffix, handed out in the order of the
 * pins' identifiers.  An import makes those anew each time, so they are shared out again by where the pins are drawn.
 */
void SCH_IO_ALTIUM::OrderSheetPinIdentities()
{
    wxCHECK( m_schematic, /* void */ );

    std::set<SCH_SCREEN*> seen;

    for( const SCH_SHEET_PATH& sheetPath : m_schematic->Hierarchy() )
    {
        SCH_SCREEN* screen = sheetPath.LastScreen();

        if( !screen || !seen.insert( screen ).second )
            continue;

        std::vector<std::pair<std::tuple<int, int, int, int, wxString>, SCH_SHEET_PIN*>> pins;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
        {
            SCH_SHEET* sheet = static_cast<SCH_SHEET*>( item );

            for( SCH_SHEET_PIN* pin : sheet->GetPins() )
            {
                pins.emplace_back( std::make_tuple( sheet->GetPosition().y, sheet->GetPosition().x,
                                                    pin->GetPosition().y, pin->GetPosition().x, pin->GetText() ),
                                   pin );
            }
        }

        std::sort( pins.begin(), pins.end(),
                   []( const auto& aFirst, const auto& aSecond )
                   {
                       return aFirst.first < aSecond.first;
                   } );

        std::vector<KIID> ids;

        for( const auto& [place, pin] : pins )
            ids.push_back( pin->m_Uuid );

        std::sort( ids.begin(), ids.end() );

        for( size_t ii = 0; ii < pins.size(); ++ii )
            const_cast<KIID&>( pins[ii].second->m_Uuid ) = ids[ii];
    }
}


void SCH_IO_ALTIUM::EnsureSymbolInstancesOnHierarchy()
{
    wxCHECK( m_schematic, /* void */ );

    m_schematic->RefreshHierarchy();

    for( const SCH_SHEET_PATH& sheetPath : m_schematic->Hierarchy() )
    {
        SCH_SCREEN* screen = sheetPath.LastScreen();

        if( !screen )
            continue;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL*         symbol = static_cast<SCH_SYMBOL*>( item );
            SCH_SYMBOL_INSTANCE existing;

            if( symbol->GetInstance( existing, sheetPath.Path() ) || symbol->GetInstances().empty() )
                continue;

            // The designator was recorded under the path the sheet was parsed on
            const SCH_SYMBOL_INSTANCE& parsed = symbol->GetInstances().front();

            symbol->AddHierarchicalReference( sheetPath.Path(), parsed.m_Reference, parsed.m_Unit );
        }
    }
}


// Net code of every connected item on every sheet, a promoted label standing in for its original
using ITEM_NET_CODES = std::map<std::pair<KIID_PATH, const SCH_ITEM*>, int>;

static ITEM_NET_CODES itemNetCodes( const CONNECTION_GRAPH&                           aGraph,
                                    const std::map<const SCH_ITEM*, const SCH_ITEM*>& aOriginals )
{
    ITEM_NET_CODES codes;

    for( const auto& [key, subgraphs] : aGraph.GetNetMap() )
    {
        for( const CONNECTION_SUBGRAPH* subgraph : subgraphs )
        {
            for( const SCH_ITEM* item : subgraph->GetItems() )
            {
                auto original = aOriginals.find( item );

                codes[{ subgraph->GetSheet().Path(), original != aOriginals.end() ? original->second : item }] =
                        key.Netcode;
            }
        }
    }

    return codes;
}


static bool sameNets( const ITEM_NET_CODES& aBefore, const ITEM_NET_CODES& aAfter )
{
    if( aBefore.size() != aAfter.size() )
        return false;

    std::map<int, int> forward;
    std::map<int, int> backward;

    for( const auto& [pin, code] : aBefore )
    {
        auto it = aAfter.find( pin );

        if( it == aAfter.end() )
            return false;

        if( forward.emplace( code, it->second ).first->second != it->second
            || backward.emplace( it->second, code ).first->second != code )
        {
            return false;
        }
    }

    return true;
}


void SCH_IO_ALTIUM::NameNetsAfterNetLabels()
{
    SCH_SHEET_LIST    hierarchy = m_schematic->Hierarchy();
    CONNECTION_GRAPH* graph = m_schematic->ConnectionGraph();

    graph->Recalculate( hierarchy, true );

    struct NET_IDENTIFIERS
    {
        wxString             name;
        bool                 hasGlobalLabel = false;
        bool                 hasGlobalPower = false;
        std::set<wxString>   labelNames;
        std::set<SCH_LABEL*> labels;
    };

    std::map<int, NET_IDENTIFIERS>      nets;
    std::map<wxString, std::set<int>>   globalNameNets;
    std::map<SCH_LABEL*, std::set<int>> labelNets;

    for( const auto& [key, subgraphs] : graph->GetNetMap() )
    {
        NET_IDENTIFIERS& net = nets[key.Netcode];
        net.name = key.Name;

        for( CONNECTION_SUBGRAPH* subgraph : subgraphs )
        {
            for( SCH_ITEM* item : subgraph->GetItems() )
            {
                if( item->Type() == SCH_GLOBAL_LABEL_T )
                {
                    net.hasGlobalLabel = true;
                    globalNameNets[subgraph->GetNameForDriver( item )].insert( key.Netcode );
                }
                else if( item->Type() == SCH_PIN_T && static_cast<SCH_PIN*>( item )->IsGlobalPower() )
                {
                    net.hasGlobalPower = true;
                    globalNameNets[subgraph->GetNameForDriver( item )].insert( key.Netcode );
                }
                else if( item->Type() == SCH_LABEL_T
                         && !wxString( static_cast<SCH_LABEL*>( item )->GetText() ).Trim().IsEmpty() )
                {
                    SCH_LABEL* label = static_cast<SCH_LABEL*>( item );

                    net.labelNames.insert( label->GetText() );
                    net.labels.insert( label );
                    labelNets[label].insert( key.Netcode );
                }
            }
        }
    }

    std::map<wxString, std::vector<int>> candidates;

    for( const auto& [code, net] : nets )
    {
        // Altium's choice among several labels on one net is undocumented, so leave those alone
        if( net.hasGlobalLabel || !net.hasGlobalPower || net.labelNames.size() != 1 )
            continue;

        const wxString& text = *net.labelNames.begin();
        wxString        name = EscapeString( text, CTX_NETNAME );

        if( name == net.name || text.Contains( wxS( "${" ) ) )
            continue;

        // A global label joins every global net of its name
        if( auto it = globalNameNets.find( name ); it != globalNameNets.end()
                                                   && std::any_of( it->second.begin(), it->second.end(),
                                                                   [code]( int aCode )
                                                                   {
                                                                       return aCode != code;
                                                                   } ) )
        {
            continue;
        }

        // A label on a screen shared by several instances must sit on this net in all of them
        if( std::all_of( net.labels.begin(), net.labels.end(),
                         [&]( SCH_LABEL* aLabel )
                         {
                             return labelNets[aLabel].size() == 1;
                         } ) )
        {
            candidates[name].push_back( code );
        }
    }

    std::vector<std::pair<SCH_LABEL*, SCH_GLOBALLABEL*>> converted;
    std::vector<wxString>                                promoted;

    for( const auto& [name, codes] : candidates )
    {
        // Two power nets labelled alike would merge once the label is global
        if( codes.size() != 1 )
            continue;

        promoted.push_back( name );

        for( SCH_LABEL* label : nets[codes.front()].labels )
        {
            SCH_GLOBALLABEL* globalLabel = new SCH_GLOBALLABEL( label->GetPosition(), label->GetText() );

            globalLabel->SetShape( LABEL_FLAG_SHAPE::L_UNSPECIFIED );
            globalLabel->SetAttributes( *label, false );
            globalLabel->SetSpinStyle( label->GetSpinStyle() );
            globalLabel->GetField( FIELD_T::INTERSHEET_REFS )->SetVisible( false );

            // Same mirroring as the change-label-type tool so the text keeps its side
            if( label->GetSpinStyle() == SPIN_STYLE::SPIN::UP || label->GetSpinStyle() == SPIN_STYLE::SPIN::BOTTOM )
            {
                globalLabel->MirrorVertically( label->GetPosition().y );
            }
            else
            {
                globalLabel->MirrorHorizontally( label->GetPosition().x );
            }

            converted.emplace_back( label, globalLabel );
        }
    }

    if( converted.empty() )
        return;

    auto screenOf = []( SCH_ITEM* aItem )
    {
        return static_cast<SCH_SCREEN*>( aItem->GetParent() );
    };

    std::map<const SCH_ITEM*, const SCH_ITEM*> originals;

    for( const auto& [label, globalLabel] : converted )
        originals[globalLabel] = label;

    ITEM_NET_CODES before = itemNetCodes( *graph, {} );

    for( auto& [label, globalLabel] : converted )
    {
        SCH_SCREEN* screen = screenOf( label );
        screen->Remove( label );
        screen->Append( globalLabel );
    }

    graph->Recalculate( hierarchy, true );

    if( sameNets( before, itemNetCodes( *graph, originals ) ) )
    {
        for( auto& [label, globalLabel] : converted )
            delete label;

        if( m_reporter )
        {
            for( const wxString& name : promoted )
            {
                m_reporter->Report( wxString::Format( _( "Net label '%s' made global so it names its net "
                                                         "ahead of the power port, as in Altium." ),
                                                      UnescapeString( name ) ),
                                    RPT_SEVERITY_INFO );
            }
        }

        return;
    }

    for( auto& [label, globalLabel] : converted )
    {
        SCH_SCREEN* screen = screenOf( globalLabel );
        screen->Remove( globalLabel );
        screen->Append( label );
        delete globalLabel;
    }

    graph->Recalculate( hierarchy, true );

    if( m_reporter )
        m_reporter->Report( wxS( "Net labels kept local, a global label would have changed connectivity" ),
                            RPT_SEVERITY_DEBUG );
}


// Altium's colour for a text record: its COLOR, or Altium's default dark blue
static COLOR4D AltiumTextColor( const std::map<wxString, wxString>& aProperties )
{
    return GetColorFromInt( ALTIUM_PROPS_UTILS::ReadInt( aProperties, "COLOR", 0x800000 ) );
}


// Altium emboldens a face that has no bold weight itself, strongly, widening each character a
// little. KiCad's own emboldening of such a face barely shows, so its bold text is drawn in a
// sibling face of the same design that has a bold weight, squeezed to the width Altium draws.
// Add faces here as they are met.
static const std::map<wxString, wxString> boldSiblingFaces = {
    { wxS( "Cambria Math" ), wxS( "Cambria" ) },
};

// Altium's synthetic bold adds this much to each character's advance, in ems (the median over
// 263 bold Cambria Math texts in 18 Altium PDFs; it varies a little between Altium versions)
static constexpr double SYNTHETIC_BOLD_EXTRA_EM = 0.0111;


// The face KiCad draws an Altium font in
static wxString kicadFace( const wxString& aFace, bool aBold )
{
    if( aBold )
    {
        if( auto it = boldSiblingFaces.find( aFace ); it != boldSiblingFaces.end() )
            return it->second;
    }

    return aFace;
}


void SCH_IO_ALTIUM::SetTextFont( EDA_TEXT* aText, int aFontId ) const
{
    if( !m_altiumSheet || m_altiumSheet->fonts.empty() )
        return;

    if( aFontId <= 0 || aFontId > static_cast<int>( m_altiumSheet->fonts.size() ) )
        aFontId = 1;

    const ASCH_SHEET_FONT& font = m_altiumSheet->fonts.at( aFontId - 1 );

    SetTextFont( aText, font.FontName, font.Size, font.Bold, font.Italic );
}


void SCH_IO_ALTIUM::SetTextFont( EDA_TEXT* aText, const wxString& aFace, int aCellHeight, bool aBold, bool aItalic )
{
    KIFONT::FONT* kifont = nullptr;

    // Missing faces are substituted by fontconfig; the Altium name is kept for the file
    if( !aFace.IsEmpty() )
        kifont = KIFONT::FONT::GetFont( aFace, aBold, aItalic );

    int size = aCellHeight / 2;
    int width = size;

    if( kifont && kifont->IsOutline() )
    {
        // Sized by the Altium face, which sets the cell, but drawn in the face KiCad draws it in
        size = KiROUND( static_cast<KIFONT::OUTLINE_FONT*>( kifont )->GetTextSizeForAscentPlusDescent( aCellHeight ) );
        width = size;

        wxString face = kicadFace( aFace, aBold );

        if( face != aFace )
        {
            KIFONT::FONT* sibling = KIFONT::FONT::GetFont( face, aBold, aItalic );
            KIFONT::FONT* regular = KIFONT::FONT::GetFont( aFace, false, aItalic );
            wxString      text = aText->GetText();

            if( sibling && sibling->IsOutline() && regular && regular->IsOutline() && !text.IsEmpty() )
            {
                double wanted = static_cast<KIFONT::OUTLINE_FONT*>( regular )->GetAdvanceInEms( text )
                                + SYNTHETIC_BOLD_EXTRA_EM * text.length();
                double have = static_cast<KIFONT::OUTLINE_FONT*>( sibling )->GetAdvanceInEms( text );

                if( have > 0.0 )
                    width = KiROUND( size * wanted / have );

                kifont = sibling;
            }
        }

        aText->SetFont( kifont );
    }

    aText->SetTextSize( { width, size } );

    // Must come after SetTextSize()
    aText->SetBold( aBold );
    aText->SetItalic( aItalic );
}


bool SCH_IO_ALTIUM::AltiumTextPosition( TEXT_KIND aKind, const VECTOR2I& aAnchor, int aFontId,
                                        ASCH_LABEL_JUSTIFICATION aJustification, ASCH_RECORD_ORIENTATION aOrientation,
                                        VECTOR2I& aPosition ) const
{
    if( !m_altiumSheet || m_altiumSheet->fonts.empty() )
        return false;

    if( aFontId <= 0 || aFontId > static_cast<int>( m_altiumSheet->fonts.size() ) )
        aFontId = 1;

    const ASCH_SHEET_FONT& font = m_altiumSheet->fonts.at( aFontId - 1 );

    return AltiumTextPosition( aKind, aAnchor, font.FontName, font.Size, font.Bold, font.Italic, aJustification,
                               aOrientation, aPosition );
}


bool SCH_IO_ALTIUM::AltiumTextPosition( TEXT_KIND aKind, const VECTOR2I& aAnchor, const wxString& aFace,
                                        int aCellHeight, bool aBold, bool aItalic,
                                        ASCH_LABEL_JUSTIFICATION aJustification, ASCH_RECORD_ORIENTATION aOrientation,
                                        VECTOR2I& aPosition )
{
    if( aFace.IsEmpty() )
        return false;

    KIFONT::FONT* kifont = KIFONT::FONT::GetFont( aFace, aBold, aItalic );

    if( !kifont || !kifont->IsOutline() )
        return false;

    double ascent = 0.0;
    double descent = 0.0;
    static_cast<KIFONT::OUTLINE_FONT*>( kifont )->GetAscentAndDescent( ascent, descent );

    // The face KiCad draws in sets how KiCad places the baseline; the Altium face, the cell
    double drawnAscent = ascent;
    double drawnDescent = descent;

    if( wxString face = kicadFace( aFace, aBold ); face != aFace )
    {
        KIFONT::FONT* sibling = KIFONT::FONT::GetFont( face, aBold, aItalic );

        if( sibling && sibling->IsOutline() )
            static_cast<KIFONT::OUTLINE_FONT*>( sibling )->GetAscentAndDescent( drawnAscent, drawnDescent );
    }

    const double emPerSize = KIFONT::OUTLINE_FONT::GetEmHeightPerTextSize();
    const double cell = aCellHeight; // descender line to ascender line
    const double em = cell / ( ascent + descent );
    const double size = em / emPerSize;                                   // the size SetTextFont() gives
    const double faceHeight = emPerSize * ( drawnAscent + drawnDescent ); // in text sizes

    // KiCad never draws text upside down, so Altium's 180 and 270 degree text is drawn upright
    // in the same cell, its anchor on the opposite side
    int  justification = static_cast<int>( aJustification );
    int  vertical = std::min( justification / 3, 2 ); // 0 bottom, 1 centre, 2 top
    bool upsideDown =
            aOrientation == ASCH_RECORD_ORIENTATION::LEFTWARDS || aOrientation == ASCH_RECORD_ORIENTATION::DOWNWARDS;

    if( upsideDown )
        vertical = 2 - vertical;

    // The baseline's distance above the anchor, along the glyphs' up direction
    double baselineUp = em * descent - cell * vertical / 2.0;

    // ... and how far below its anchor KiCad draws the baseline, in text sizes
    static const double edgeBeta[3] = { -0.17, 0.415, 1.0 };
    double              beta = edgeBeta[vertical];
    const double        textConstant = schIUScale.mmToIU( 0.25 );

    switch( aKind )
    {
    case TEXT_KIND::SYMBOL_FIELD: beta = 0.415 + 0.33 * faceHeight * ( vertical - 1 ); break;

    case TEXT_KIND::FREE_TEXT: beta += -0.4 * ( faceHeight - 1.0 ) - textConstant / size; break;

    case TEXT_KIND::SHEET_FIELD: break;
    }

    const double offsetUp = baselineUp + beta * size;
    VECTOR2D     position( aAnchor );

    if( aOrientation == ASCH_RECORD_ORIENTATION::UPWARDS || aOrientation == ASCH_RECORD_ORIENTATION::DOWNWARDS )
    {
        // Text reading upwards has its tops towards -x
        position.x -= offsetUp;

        // KiCad raises free text by a fixed amount towards the top of the page even when the
        // text is turned; undo that
        if( aKind == TEXT_KIND::FREE_TEXT )
        {
            position.x -= textConstant;
            position.y += textConstant;
        }
    }
    else
    {
        position.y -= offsetUp;
    }

    aPosition = VECTOR2I( KiROUND( position.x ), KiROUND( position.y ) );
    return true;
}


void SetFieldPositioning( SCH_FIELD* aField, ASCH_LABEL_JUSTIFICATION aJustification,
                          ASCH_RECORD_ORIENTATION aOrientation );


void SCH_IO_ALTIUM::StyleLibraryText( EDA_TEXT* aText, TEXT_KIND aKind, const VECTOR2I& aLocation, int aFontId,
                                      ASCH_LABEL_JUSTIFICATION aJustification, ASCH_RECORD_ORIENTATION aOrientation,
                                      const std::map<wxString, wxString>& aProperties ) const
{
    SetTextFont( aText, aFontId );
    aText->SetTextColor( AltiumTextColor( aProperties ) );

    if( aKind == TEXT_KIND::SYMBOL_FIELD )
        SetFieldPositioning( static_cast<SCH_FIELD*>( aText ), aJustification, aOrientation );
    else if( aOrientation == ASCH_RECORD_ORIENTATION::LEFTWARDS || aOrientation == ASCH_RECORD_ORIENTATION::DOWNWARDS )
        aText->SetVertJustify( EDA_TEXT::MapVertJustify( -aText->GetVertJustify() ) );

    VECTOR2I position;

    if( AltiumTextPosition( aKind, aLocation, aFontId, aJustification, aOrientation, position ) )
        aText->SetTextPos( position );
}


// A sheet's ports as global labels, which join by name across the design, but as net labels, which keep to the
// sheet, those of the names given
static void replaceHierLabels( SCH_SCREEN* aScreen, const std::set<wxString>& aLocalNames,
                               const std::function<void( const SCH_ITEM&, const SCH_ITEM& )>& aReplaced )
{
    std::vector<SCH_HIERLABEL*> hierLabels;

    for( SCH_ITEM* item : aScreen->Items().OfType( SCH_HIER_LABEL_T ) )
        hierLabels.push_back( static_cast<SCH_HIERLABEL*>( item ) );

    for( SCH_HIERLABEL* hierLabel : hierLabels )
    {
        SCH_LABEL_BASE* label;

        if( !aLocalNames.count( hierLabel->GetText().Upper() ) )
        {
            SCH_GLOBALLABEL* globalLabel = new SCH_GLOBALLABEL( hierLabel->GetPosition(), hierLabel->GetText() );
            globalLabel->GetField( FIELD_T::INTERSHEET_REFS )->SetVisible( false );
            globalLabel->SetShape( hierLabel->GetShape() );
            label = globalLabel;
        }
        else
        {
            label = new SCH_LABEL( hierLabel->GetPosition(), hierLabel->GetText() );
        }

        aReplaced( *hierLabel, *label );
        label->SetSpinStyle( hierLabel->GetSpinStyle() );

        aScreen->Remove( hierLabel );
        aScreen->Append( label );
        delete hierLabel;
    }
}


// Make a power symbol's net keep to its sheet
static void makePowerLocal( SCH_SYMBOL& aSymbol )
{
    LIB_SYMBOL* libSymbol = aSymbol.GetLibSymbolRef().get();

    libSymbol->SetLocalPower();
    libSymbol->SetDescription( wxString::Format( _( "Power symbol creates a local label with name '%s'" ),
                                                 aSymbol.GetField( FIELD_T::VALUE )->GetText() ) );
}


// A part's hidden power input joins the global net of its name, whatever the net scope
static bool hasHiddenPowerPin( const SCH_SYMBOL& aSymbol )
{
    const std::vector<SCH_PIN*> pins = aSymbol.GetLibSymbolRef()->GetGraphicalPins();

    return std::any_of( pins.begin(), pins.end(),
                        []( const SCH_PIN* aPin )
                        {
                            return aPin->IsGlobalPower();
                        } );
}


static wxString hiddenPowerPinWarning()
{
    return _( "The project's net scope is Strict Hierarchical, but the hidden power pins of parts still join their "
              "nets across all sheets." );
}


void SCH_IO_ALTIUM::ApplyNetScope( const wxString& aProjectFile, const std::vector<SCH_SHEET*>& aTopLevelSheets )
{
    // Altium's Net Identifier Scope, which the project keeps as HierarchyMode
    enum NET_SCOPE
    {
        AUTOMATIC = 0,
        FLAT = 1,
        HIERARCHICAL = 2,
        GLOBAL = 3,
        STRICT_HIERARCHICAL = 4
    };

    long scope = AUTOMATIC;

    if( !aProjectFile.IsEmpty() )
    {
        wxFileConfig config( wxEmptyString, wxEmptyString, wxEmptyString, aProjectFile,
                             wxCONFIG_USE_NO_ESCAPE_CHARACTERS );
        scope = config.ReadLong( wxS( "Design/HierarchyMode" ), AUTOMATIC );
    }

    if( scope == AUTOMATIC )
        scope = m_hasSheetEntries ? HIERARCHICAL : m_hasPorts ? FLAT : GLOBAL;

    const bool isHierarchical = !aProjectFile.IsEmpty() && ( scope == HIERARCHICAL || scope == STRICT_HIERARCHICAL );

    // Before the ports change, as they tell which power objects are local
    if( isHierarchical )
    {
        localizePowerSymbols( scope == STRICT_HIERARCHICAL );
        renamePortsApartFromLabels();
    }

    // A top-level sheet has no parent, so its hierarchical labels cannot stay.  In the hierarchical scopes a port
    // joins only the sheet entry above it, and there is none, so where a global label would join it to another net by
    // its name it becomes a net label of its own sheet
    std::set<wxString> localNames;

    const auto portReplaced = [this]( const SCH_ITEM& aPort, const SCH_ITEM& aLabel )
    {
        noteReplaced( aPort, aLabel, ALTIUM_NET_SPELLING::PORT );
    };

    if( isHierarchical )
        localNames = namesTopPortsMustNotJoin( aTopLevelSheets );

    for( SCH_SHEET* sheet : aTopLevelSheets )
    {
        if( SCH_SCREEN* screen = sheet->GetScreen() )
            replaceHierLabels( screen, localNames, portReplaced );
    }

    // The scope is the project's, so a caller without a project file has none to follow
    if( aProjectFile.IsEmpty() )
        return;

    // In the Flat and Global scopes the ports of every sheet join by name.  A sheet placed more than once is one
    // sheet to Altium in these scopes; its copies here keep their ports apart, on their sheet entries
    if( scope == FLAT || scope == GLOBAL )
    {
        std::map<SCH_SCREEN*, int> placed;

        for( const SCH_SHEET_PATH& path : m_schematic->Hierarchy() )
            placed[path.LastScreen()]++;

        for( const auto& [screen, count] : placed )
        {
            if( screen && count == 1 )
            {
                replaceHierLabels( screen, {}, portReplaced );
            }
            else if( screen )
            {
                m_errorMessages.emplace(
                        wxString::Format( _( "Sheet file '%s' is used more than once.  Altium loads it once in a "
                                             "Flat or Global net scope; here each use is a sheet of its own, and its "
                                             "ports join only their sheet entries." ),
                                          wxFileName( screen->GetFileName() ).GetName() ),
                        RPT_SEVERITY_WARNING );
            }
        }
    }

    if( scope == GLOBAL )
        JoinNetLabelsAcrossSheets();
}


// A bus's name "D[0..7]" as its prefix and the rest; false where it is none
static bool splitBusName( const wxString& aName, wxString& aPrefix, wxString& aRest )
{
    const int open = aName.Find( '[', true );

    if( open <= 0 || !aName.Mid( open ).Contains( wxS( ".." ) ) || !aName.Mid( open ).Contains( wxS( "]" ) ) )
        return false;

    aPrefix = aName.Left( open );
    aRest = aName.Mid( open );
    return true;
}


void SCH_IO_ALTIUM::unifyNetNameCase( const SCH_SHEET* aAppendedTo, bool aIsPowerPortFirst )
{
    // With an appended import, what was in the schematic joins it by name too
    SCH_SCREENS              all( aAppendedTo ? &m_schematic->Root() : m_rootSheet );
    std::vector<SCH_SCREEN*> screens;

    for( SCH_SCREEN* screen = all.GetFirst(); screen; screen = all.GetNext() )
        screens.push_back( screen );

    unifyHarnessNameCase( screens );

    struct NAME
    {
        SCH_SCREEN*               screen;
        SCH_ITEM*                 item;
        wxString                  base;   ///< what has one spelling
        wxString                  suffix; ///< the rest of the item's text, a bus's range or a member's number
        ALTIUM_NET_SPELLING::RANK rank;
        bool                      isGlobal;
        bool                      isHost; ///< was in the schematic before the import
    };

    std::vector<NAME>                          names;
    std::set<std::pair<SCH_SCREEN*, wxString>> buses; ///< a null screen stands for the whole design

    for( SCH_SCREEN* screen : screens )
    {
        for( SCH_ITEM* item : screen->Items() )
        {
            switch( item->Type() )
            {
            case SCH_LABEL_T:
            case SCH_GLOBAL_LABEL_T:
            case SCH_HIER_LABEL_T:
            {
                auto       rank = m_netNameRanks.find( item->m_Uuid );
                const bool isPort = item->Type() != SCH_LABEL_T;

                names.push_back( { screen, item, static_cast<SCH_LABEL_BASE*>( item )->GetText(), wxEmptyString,
                                   rank != m_netNameRanks.end() ? rank->second
                                   : isPort                     ? ALTIUM_NET_SPELLING::PORT
                                                                : ALTIUM_NET_SPELLING::LABEL,
                                   item->Type() == SCH_GLOBAL_LABEL_T, m_hostItems.contains( item->m_Uuid ) } );
                break;
            }

            case SCH_SHEET_T:
                for( SCH_SHEET_PIN* pin : static_cast<SCH_SHEET*>( item )->GetPins() )
                {
                    names.push_back( { screen, pin, pin->GetText(), wxEmptyString, ALTIUM_NET_SPELLING::ENTRY, false,
                                       m_hostItems.contains( pin->m_Uuid ) } );
                }

                break;

            case SCH_SYMBOL_T:
            {
                SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

                if( symbol->IsPower() )
                {
                    names.push_back( { screen, item, symbol->GetField( FIELD_T::VALUE )->GetText(), wxEmptyString,
                                       ALTIUM_NET_SPELLING::POWER,
                                       symbol->GetLibSymbolRef() && symbol->GetLibSymbolRef()->IsGlobalPower(),
                                       m_hostItems.contains( item->m_Uuid ) } );
                }

                break;
            }

            default: break;
            }
        }
    }

    for( NAME& name : names )
    {
        wxString prefix;
        wxString rest;

        if( splitBusName( name.base, prefix, rest ) )
        {
            name.base = prefix;
            name.suffix = rest;
            buses.insert( { name.screen, prefix.Upper() } );

            if( name.isGlobal )
                buses.insert( { nullptr, prefix.Upper() } );
        }
    }

    // A bus's member takes the bus's spelling
    for( NAME& name : names )
    {
        size_t digits = 0;

        while( digits < name.base.length() && wxIsdigit( name.base[name.base.length() - 1 - digits] ) )
            ++digits;

        const wxString prefix = name.base.Left( name.base.length() - digits );

        if( name.suffix.IsEmpty() && digits > 0
            && ( buses.contains( { name.screen, prefix.Upper() } )
                 || ( name.isGlobal && buses.contains( { nullptr, prefix.Upper() } ) ) ) )
        {
            name.suffix = name.base.Mid( prefix.length() );
            name.base = prefix;
        }
    }

    // The names which Altium takes for one: those of one sheet, those which join across sheets, and those of a sheet
    // entry and the port below it
    std::map<std::pair<SCH_SCREEN*, wxString>, size_t> nodes;
    std::vector<size_t>                                parents;

    auto find = [&]( size_t aNode )
    {
        while( parents[aNode] != aNode )
            aNode = parents[aNode] = parents[parents[aNode]];

        return aNode;
    };

    auto node = [&]( SCH_SCREEN* aScreen, const wxString& aName )
    {
        const auto [it, isNew] = nodes.try_emplace( { aScreen, aName.Upper() }, parents.size() );

        if( isNew )
            parents.push_back( it->second );

        return find( it->second );
    };

    auto join = [&]( size_t aFirst, size_t aSecond )
    {
        parents[find( aFirst )] = find( aSecond );
    };

    for( const NAME& name : names )
    {
        const size_t own = node( name.screen, name.base );

        if( name.isGlobal )
            join( own, node( nullptr, name.base ) );

        if( name.item->Type() == SCH_SHEET_PIN_T )
        {
            SCH_SCREEN* below = static_cast<SCH_SHEET_PIN*>( name.item )->GetParent()->GetScreen();

            if( below )
                join( node( name.screen, name.base ), node( below, name.base ) );
        }
    }

    // A harness names its members, as "name.ENTRY" or, without a name, "ENTRY"; a label of one takes the entry's
    // spelling, as KiCad joins it to the harness by that alone
    std::map<std::pair<SCH_SCREEN*, wxString>, wxString> members;

    for( const NAME& name : names )
    {
        const wxString text = name.base + name.suffix;
        const int      open = text.Find( '{', true );

        if( open == wxNOT_FOUND || !text.EndsWith( wxS( "}" ) ) )
            continue;

        if( const std::shared_ptr<BUS_ALIAS> alias =
                    m_schematic->GetBusAlias( text.Mid( open + 1, text.length() - open - 2 ) ) )
        {
            const wxString prefix = text.Left( open );

            for( const wxString& member : alias->Members() )
            {
                const wxString full = prefix.IsEmpty() ? member : prefix + wxS( "." ) + member;

                members.try_emplace( { name.screen, full.Upper() }, full );

                if( name.isGlobal )
                    members.try_emplace( { nullptr, full.Upper() }, full );
            }
        }
    }

    // What was in the schematic before keeps its names, and what is imported takes them
    std::map<size_t, ALTIUM_NET_SPELLING> nets;
    std::map<size_t, ALTIUM_NET_SPELLING> hostNets;

    for( const NAME& name : names )
    {
        const size_t net = node( name.screen, name.base );

        nets[net].Add( name.base, name.rank );

        if( name.isHost )
            hostNets[net].Add( name.base, name.rank );
    }

    for( const NAME& name : names )
    {
        if( name.isHost )
            continue;

        const size_t net = node( name.screen, name.base );
        const auto   host = hostNets.find( net );
        wxString     chosen = host != hostNets.end() ? host->second.Chosen( aIsPowerPortFirst )
                                                     : nets[net].Chosen( aIsPowerPortFirst );

        if( name.suffix.IsEmpty() )
        {
            auto member = members.find( { name.screen, name.base.Upper() } );

            if( member == members.end() )
                member = members.find( { nullptr, name.base.Upper() } );

            if( member != members.end() )
            {
                chosen = member->second;
                nets[net].Add( chosen, ALTIUM_NET_SPELLING::LABEL );
            }
        }

        if( name.base == chosen )
            continue;

        m_errorMessages.emplace( wxString( _( "Altium ignores case in net names, so these are one net: " ) )
                                         << nets[net].Quoted() << _( ".  It is written " ) << wxS( "\"" ) << chosen
                                         << wxS( "\"." ),
                                 RPT_SEVERITY_WARNING );

        const wxString text = chosen + name.suffix;

        if( name.item->Type() == SCH_SYMBOL_T )
            static_cast<SCH_SYMBOL*>( name.item )->SetValueFieldText( text );
        else if( name.item->Type() == SCH_SHEET_PIN_T )
            static_cast<SCH_SHEET_PIN*>( name.item )->SetText( text );
        else
            static_cast<SCH_LABEL_BASE*>( name.item )->SetText( text );

        if( name.item->Type() != SCH_SHEET_PIN_T )
            name.screen->Update( name.item );
    }
}


void SCH_IO_ALTIUM::unifyHarnessNameCase( const std::vector<SCH_SCREEN*>& aScreens )
{
    // A harness's type names its bus, whose members are the entries.  The aliases which the schematic had before the
    // import keep their names.
    const auto isHost = [&]( const BUS_ALIAS& aAlias )
    {
        return std::ranges::any_of( m_hostAliases,
                                    [&]( const std::shared_ptr<BUS_ALIAS>& aHost )
                                    {
                                        return aHost->GetName() == aAlias.GetName()
                                               && aHost->Members() == aAlias.Members();
                                    } );
    };

    struct SPELLINGS
    {
        ALTIUM_NET_SPELLING all;
        ALTIUM_NET_SPELLING host;

        void Add( const wxString& aSpelling, bool aIsHost )
        {
            all.Add( aSpelling, ALTIUM_NET_SPELLING::LABEL );

            if( aIsHost )
                host.Add( aSpelling, ALTIUM_NET_SPELLING::LABEL );
        }

        wxString Chosen() const { return host.IsEmpty() ? all.Chosen() : host.Chosen(); }
    };

    std::map<wxString, SPELLINGS>                      types;
    std::map<std::pair<wxString, wxString>, SPELLINGS> entries;

    for( const std::shared_ptr<BUS_ALIAS>& alias : m_schematic->GetAllBusAliases() )
    {
        const wxString key = alias->GetName().Upper();
        const bool     isFromHost = isHost( *alias );

        types[key].Add( alias->GetName(), isFromHost );

        for( const wxString& member : alias->Members() )
            entries[{ key, member.Upper() }].Add( member, isFromHost );
    }

    // The schematic's own aliases first, then those of the import in the chosen spellings.  Where a type was spelt in
    // two ways, its aliases become one, which has every entry of them.
    std::vector<std::shared_ptr<BUS_ALIAS>>        aliases;
    std::map<wxString, std::shared_ptr<BUS_ALIAS>> merged;
    bool                                           isChanged = false;

    for( bool isHostTurn : { true, false } )
    {
        for( const std::shared_ptr<BUS_ALIAS>& alias : m_schematic->GetAllBusAliases() )
        {
            if( isHost( *alias ) != isHostTurn )
                continue;

            const wxString             key = alias->GetName().Upper();
            const SPELLINGS&           type = types.at( key );
            std::shared_ptr<BUS_ALIAS> renamed = alias->Clone();

            if( !isHostTurn )
            {
                std::vector<wxString> members;

                for( const wxString& member : alias->Members() )
                {
                    const SPELLINGS& entry = entries.at( { key, member.Upper() } );

                    members.push_back( entry.Chosen() );

                    if( members.back() != member )
                    {
                        m_errorMessages.emplace(
                                wxString( _( "Altium ignores case in harness entries, so these are one: " ) )
                                        << entry.all.Quoted() << _( ".  It is written " ) << wxS( "\"" )
                                        << members.back() << wxS( "\"." ),
                                RPT_SEVERITY_WARNING );
                        isChanged = true;
                    }
                }

                if( type.Chosen() != alias->GetName() )
                {
                    m_errorMessages.emplace( wxString( _( "Altium ignores case in harness types, so these are one: " ) )
                                                     << type.all.Quoted() << _( ".  It is written " ) << wxS( "\"" )
                                                     << type.Chosen() << wxS( "\"." ),
                                             RPT_SEVERITY_WARNING );
                    isChanged = true;
                }

                renamed->SetName( type.Chosen() );
                renamed->SetMembers( members );
            }

            if( !type.all.HasSeveral() )
            {
                aliases.push_back( renamed );
                continue;
            }

            auto [into, isFirst] = merged.try_emplace( key, renamed );

            if( isFirst )
            {
                aliases.push_back( renamed );
                continue;
            }

            std::vector<wxString> members = into->second->Members();

            for( const wxString& member : renamed->Members() )
            {
                if( !alg::contains( members, member ) )
                    members.push_back( member );
            }

            into->second->SetMembers( members );
            isChanged = true;
        }
    }

    if( isChanged )
        m_schematic->SetBusAliases( aliases );

    // "name{TYPE}" as it is written with the chosen type
    const auto retype = [&]( const wxString& aText )
    {
        const int open = aText.Find( '{', true );

        if( open == wxNOT_FOUND || !aText.EndsWith( wxS( "}" ) ) )
            return aText;

        const auto type = types.find( aText.Mid( open + 1, aText.length() - open - 2 ).Upper() );

        return type == types.end() ? aText : aText.Left( open + 1 ) + type->second.Chosen() + wxS( "}" );
    };

    for( SCH_SCREEN* screen : aScreens )
    {
        for( SCH_ITEM* item : screen->Items() )
        {
            if( SCH_LABEL_BASE* label = dynamic_cast<SCH_LABEL_BASE*>( item ) )
            {
                if( !m_hostItems.contains( label->m_Uuid ) )
                    label->SetText( retype( label->GetText() ) );
            }
            else if( item->Type() == SCH_SHEET_T )
            {
                for( SCH_SHEET_PIN* pin : static_cast<SCH_SHEET*>( item )->GetPins() )
                {
                    if( !m_hostItems.contains( pin->m_Uuid ) )
                        pin->SetText( retype( pin->GetText() ) );
                }
            }
        }
    }
}


void SCH_IO_ALTIUM::noteHostNames( SCHEMATIC& aSchematic )
{
    SCH_SCREENS screens( &aSchematic.Root() );

    for( SCH_SCREEN* screen = screens.GetFirst(); screen; screen = screens.GetNext() )
    {
        for( SCH_ITEM* item : screen->Items() )
        {
            m_hostItems.insert( item->m_Uuid );

            if( item->Type() == SCH_SHEET_T )
            {
                for( SCH_SHEET_PIN* pin : static_cast<SCH_SHEET*>( item )->GetPins() )
                    m_hostItems.insert( pin->m_Uuid );
            }
        }
    }

    for( const std::shared_ptr<BUS_ALIAS>& alias : aSchematic.GetAllBusAliases() )
        m_hostAliases.push_back( alias->Clone() );
}


void SCH_IO_ALTIUM::noteReplaced( const SCH_ITEM& aOld, const SCH_ITEM& aNew, ALTIUM_NET_SPELLING::RANK aRank )
{
    m_netNameRanks.erase( aOld.m_Uuid );
    m_netNameRanks[aNew.m_Uuid] = aRank;

    if( m_hostItems.erase( aOld.m_Uuid ) )
        m_hostItems.insert( aNew.m_Uuid );
}


std::set<wxString> SCH_IO_ALTIUM::namesTopPortsMustNotJoin( const std::vector<SCH_SHEET*>& aTopLevelSheets ) const
{
    std::set<wxString> names;
    std::set<wxString> onEarlierSheets;

    // Names which ports of several top-level sheets have
    for( SCH_SHEET* sheet : aTopLevelSheets )
    {
        std::set<wxString> here;

        if( !sheet->GetScreen() )
            continue;

        for( SCH_ITEM* item : sheet->GetScreen()->Items().OfType( SCH_HIER_LABEL_T ) )
            here.insert( static_cast<SCH_HIERLABEL*>( item )->GetText().Upper() );

        for( const wxString& name : here )
        {
            if( !onEarlierSheets.insert( name ).second )
                names.insert( name );
        }
    }

    // and the names of power objects, which a port does not join by name either
    SCH_SCREENS screens( m_rootSheet );

    for( SCH_SCREEN* screen = screens.GetFirst(); screen; screen = screens.GetNext() )
    {
        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->IsPower() )
                names.insert( symbol->GetField( FIELD_T::VALUE )->GetText().Upper() );
        }
    }

    return names;
}


void SCH_IO_ALTIUM::renamePortsApartFromLabels()
{
    SCH_SHEET_LIST sheets = m_schematic->Hierarchy();
    m_schematic->ConnectionGraph()->Recalculate( sheets, true );

    // The names on one wire or bus: its ports, and its net labels and power objects, which join by name
    struct WIRE_NAMES
    {
        std::vector<SCH_HIERLABEL*> ports;
        std::set<wxString>          portNames;
        std::set<wxString>          netNames;
    };

    std::set<SCH_SCREEN*> done;

    for( const SCH_SHEET_PATH& path : sheets )
    {
        SCH_SCREEN* screen = path.LastScreen();

        if( !done.insert( screen ).second )
            continue;

        std::vector<WIRE_NAMES> wires;
        std::set<SCH_ITEM*>     seen;
        std::set<wxString>      portNames;
        std::set<wxString>      labelNames;

        for( SCH_ITEM* first : screen->Items() )
        {
            if( first->Type() != SCH_HIER_LABEL_T && first->Type() != SCH_LABEL_T && first->Type() != SCH_SYMBOL_T )
                continue;

            std::vector<SCH_ITEM*> drawn;

            if( first->Type() == SCH_SYMBOL_T )
            {
                if( !static_cast<SCH_SYMBOL*>( first )->IsPower() )
                    continue;

                for( SCH_PIN* pin : static_cast<SCH_SYMBOL*>( first )->GetPins( &path ) )
                    drawn.push_back( pin );
            }
            else
            {
                drawn.push_back( first );
            }

            if( drawn.empty() || !seen.insert( drawn.front() ).second )
                continue;

            WIRE_NAMES wire;

            for( size_t ii = 0; ii < drawn.size(); ++ii )
            {
                SCH_ITEM* item = drawn[ii];

                if( item->Type() == SCH_HIER_LABEL_T )
                {
                    SCH_HIERLABEL* port = static_cast<SCH_HIERLABEL*>( item );
                    wire.ports.push_back( port );
                    wire.portNames.insert( port->GetText().Upper() );
                    portNames.insert( port->GetText().Upper() );
                }
                else if( item->Type() == SCH_LABEL_T )
                {
                    wire.netNames.insert( static_cast<SCH_LABEL*>( item )->GetText().Upper() );
                    labelNames.insert( static_cast<SCH_LABEL*>( item )->GetText().Upper() );
                }
                else if( item->Type() == SCH_PIN_T && static_cast<SCH_PIN*>( item )->IsPower() )
                {
                    SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( static_cast<SCH_PIN*>( item )->GetParentSymbol() );
                    wire.netNames.insert( symbol->GetField( FIELD_T::VALUE )->GetText().Upper() );
                }

                for( SCH_ITEM* next : item->ConnectedItems( path ) )
                {
                    if( seen.insert( next ).second )
                        drawn.push_back( next );
                }
            }

            wires.push_back( std::move( wire ) );
        }

        for( const wxString& name : portNames )
        {
            wxString prefix;
            wxString rest;

            // A bus port's name makes the names of its members, which a suffix would change
            if( !labelNames.count( name ) || splitBusName( name, prefix, rest ) )
                continue;

            // The port's net in Altium: its wires, and those which net labels or ports join to them by name
            std::set<wxString>             ports{ name };
            std::set<wxString>             netNames;
            std::vector<const WIRE_NAMES*> joined;
            std::set<const WIRE_NAMES*>    taken;
            bool                           grown = true;

            const auto shares = []( const std::set<wxString>& aNames, const std::set<wxString>& aOthers )
            {
                return std::any_of( aNames.begin(), aNames.end(),
                                    [&]( const wxString& aName )
                                    {
                                        return aOthers.count( aName ) > 0;
                                    } );
            };

            while( grown )
            {
                grown = false;

                for( const WIRE_NAMES& wire : wires )
                {
                    if( !taken.count( &wire )
                        && ( shares( wire.portNames, ports ) || shares( wire.netNames, netNames ) ) )
                    {
                        taken.insert( &wire );
                        joined.push_back( &wire );
                        ports.insert( wire.portNames.begin(), wire.portNames.end() );
                        netNames.insert( wire.netNames.begin(), wire.netNames.end() );
                        grown = true;
                    }
                }
            }

            // A label of the name on the port's net joins every other of the name to it
            if( netNames.count( name ) )
                continue;

            wxString oldName;
            wxString newName;

            for( const WIRE_NAMES* wire : joined )
            {
                for( SCH_HIERLABEL* port : wire->ports )
                {
                    if( port->GetText().Upper() != name )
                        continue;

                    if( newName.IsEmpty() )
                    {
                        oldName = port->GetText();
                        newName = oldName + wxS( "_port" );

                        for( int ii = 2; labelNames.count( newName.Upper() ) || portNames.count( newName.Upper() );
                             ++ii )
                            newName = oldName + wxString::Format( wxS( "_port%d" ), ii );
                    }

                    port->SetText( newName );
                }
            }

            if( newName.IsEmpty() )
                continue;

            // The sheet entries above the sheet take the name with the port
            for( const SCH_SHEET_PATH& parent : sheets )
            {
                for( SCH_ITEM* item : parent.LastScreen()->Items().OfType( SCH_SHEET_T ) )
                {
                    SCH_SHEET* sheet = static_cast<SCH_SHEET*>( item );

                    if( sheet->GetScreen() != screen )
                        continue;

                    for( SCH_SHEET_PIN* pin : sheet->GetPins() )
                    {
                        if( pin->GetText().Upper() == name )
                            pin->SetText( newName );
                    }
                }
            }

            m_errorMessages.emplace(
                    wxString::Format( _( "Port '%s' of sheet '%s' is not on the net of the net labels of its name, "
                                         "which Altium keeps apart, so it is named '%s' here." ),
                                      oldName, wxFileName( screen->GetFileName() ).GetName(), newName ),
                    RPT_SEVERITY_WARNING );
        }
    }
}


void SCH_IO_ALTIUM::localizePowerSymbols( bool aAreAllLocal )
{
    // The names of the power objects of each sheet which have a port on their own wire.  A net label which joins that
    // wire to another with a port does not count, so this follows what is drawn touching, not the nets
    std::map<SCH_SCREEN*, std::set<wxString>> localNames;

    if( !aAreAllLocal )
    {
        SCH_SHEET_LIST sheets = m_schematic->Hierarchy();
        m_schematic->ConnectionGraph()->Recalculate( sheets, true );

        for( const SCH_SHEET_PATH& sheet : sheets )
        {
            std::vector<SCH_ITEM*> drawn;
            std::set<SCH_ITEM*>    seen;

            for( SCH_ITEM* item : sheet.LastScreen()->Items().OfType( SCH_HIER_LABEL_T ) )
                drawn.push_back( item );

            seen.insert( drawn.begin(), drawn.end() );

            for( size_t ii = 0; ii < drawn.size(); ++ii )
            {
                if( drawn[ii]->Type() == SCH_PIN_T && static_cast<SCH_PIN*>( drawn[ii] )->IsGlobalPower() )
                {
                    SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( drawn[ii]->GetParentSymbol() );
                    localNames[sheet.LastScreen()].insert( symbol->GetField( FIELD_T::VALUE )->GetText().Upper() );
                }

                for( SCH_ITEM* next : drawn[ii]->ConnectedItems( sheet ) )
                {
                    if( seen.insert( next ).second )
                        drawn.push_back( next );
                }
            }
        }
    }

    SCH_SCREENS screens( m_rootSheet );

    for( SCH_SCREEN* screen = screens.GetFirst(); screen; screen = screens.GetNext() )
    {
        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            // Every object of the name on the sheet, as they are one net there
            if( symbol->IsPower() )
            {
                if( aAreAllLocal || localNames[screen].count( symbol->GetField( FIELD_T::VALUE )->GetText().Upper() ) )
                    makePowerLocal( *symbol );
            }
            else if( aAreAllLocal && hasHiddenPowerPin( *symbol ) )
            {
                m_errorMessages.emplace( hiddenPowerPinWarning(), RPT_SEVERITY_WARNING );
            }
        }
    }
}


void SCH_IO_ALTIUM::JoinNetLabelsAcrossSheets()
{
    SCH_SCREENS                               screens( m_rootSheet );
    std::map<wxString, std::set<SCH_SCREEN*>> labelScreens;
    std::set<wxString>                        powerNets;

    for( SCH_SCREEN* screen = screens.GetFirst(); screen; screen = screens.GetNext() )
    {
        for( SCH_ITEM* item : screen->Items().OfType( SCH_LABEL_T ) )
            labelScreens[static_cast<SCH_LABEL*>( item )->GetText().Upper()].insert( screen );

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->IsPower() )
                powerNets.insert( symbol->GetField( FIELD_T::VALUE )->GetText().Upper() );
        }
    }

    bool madeGlobal = false;

    for( SCH_SCREEN* screen = screens.GetFirst(); screen; screen = screens.GetNext() )
    {
        std::vector<SCH_LABEL*> sharedLabels;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_LABEL_T ) )
        {
            SCH_LABEL*     label = static_cast<SCH_LABEL*>( item );
            const wxString name = label->GetText().Upper();

            if( labelScreens[name].size() > 1 || powerNets.count( name ) )
                sharedLabels.push_back( label );
        }

        for( SCH_LABEL* label : sharedLabels )
        {
            SCH_GLOBALLABEL* globalLabel = new SCH_GLOBALLABEL( label->GetPosition(), label->GetText() );
            globalLabel->SetShape( LABEL_FLAG_SHAPE::L_UNSPECIFIED );
            globalLabel->SetAttributes( *label, false );
            globalLabel->SetSpinStyle( label->GetSpinStyle() );
            globalLabel->GetField( FIELD_T::INTERSHEET_REFS )->SetVisible( false );

            screen->Remove( label );
            screen->Append( globalLabel );
            noteReplaced( *label, *globalLabel, ALTIUM_NET_SPELLING::LABEL );
            delete label;
            madeGlobal = true;
        }
    }

    // Altium's net labels often sit 100 mil apart; KiCad's default margin round a global label's
    // text would make neighbouring frames overlap
    if( madeGlobal )
        m_schematic->Settings().m_LabelSizeRatio = 0.1;
}


void SCH_IO_ALTIUM::ParseAltiumSch( const wxString& aFileName )
{
    // Load path may be different from the project path.
    wxFileName parentFileName( aFileName );

    // Mark on the parse stack so a sheet referencing an ancestor or itself reads as recursion
    PARSE_FILE_GUARD selfGuard( this, AltiumParseKey( parentFileName ) );
    m_parsedFiles.insert( AltiumParseKey( parentFileName ) );

    // A sub-sheet is read inside its parent's call, so the name of the file being read is restored
    struct SOURCE_NAME_SCOPE
    {
        wxString& m_slot;
        wxString  m_saved;

        SOURCE_NAME_SCOPE( wxString& aSlot, const wxString& aName ) :
                m_slot( aSlot ),
                m_saved( aSlot )
        {
            m_slot = aName;
        }

        ~SOURCE_NAME_SCOPE() { m_slot = m_saved; }
    } sourceNameScope( m_sourceSheetName, parentFileName.GetFullName().Lower() );

    // Fresh per-file owner-index map so a stale entry from a pruned sheet is not dereferenced
    // map insert keeps a dangling entry rather than replacing it
    m_sheets.clear();

    if( m_rootFilepath.IsEmpty() )
        m_rootFilepath = parentFileName.GetPath();

    if( m_progressReporter )
    {
        wxFileName relative = parentFileName;
        relative.MakeRelativeTo( m_rootFilepath );

        m_progressReporter->Report( wxString::Format( _( "Importing %s" ), relative.GetFullPath() ) );

        if( !m_progressReporter->KeepRefreshing() )
            THROW_IO_CANCELLED();
    }

    if( isBinaryFile( aFileName ) )
    {
        ALTIUM_COMPOUND_FILE altiumSchFile( aFileName );

        try
        {
            ParseStorage( altiumSchFile ); // we need this before parsing the FileHeader
            ParseFileHeader( altiumSchFile );

            // Parse "Additional" because sheet is set up during "FileHeader" parsing.
            ParseAdditional( altiumSchFile );
        }
        catch( const CFB::CFBException& exception )
        {
            THROW_IO_ERROR( exception.what() );
        }
        catch( const std::exception& exc )
        {
            THROW_IO_ERROR( wxString::Format( _( "Error parsing Altium schematic: %s" ), exc.what() ) );
        }
    }
    else // ASCII
    {
        ParseASCIISchematic( aFileName );
    }

    FinishParameterSets();
    FinishDrawingSheet();

    SCH_SCREEN* currentScreen = getCurrentScreen();
    wxCHECK( currentScreen, /* void */ );

    // Descend the hierarchy. One symbol may list several semicolon-separated files (pages of a
    // multi-page block) merged into one screen; refs to a parse-stack file are cycles pruned later
    std::vector<SCH_SHEET*> cyclicSheets;

    for( SCH_ITEM* item : currentScreen->Items().OfType( SCH_SHEET_T ) )
    {
        SCH_SHEET* sheet = dynamic_cast<SCH_SHEET*>( item );

        wxCHECK2( sheet, continue );

        // Already given a screen by an earlier member pass
        if( sheet->GetScreen() )
            continue;

        wxArrayString           tokens = wxSplit( sheet->GetFileName(), ';' );
        std::vector<wxFileName> members;
        std::set<wxString>      memberKeySet;
        bool                    skippedForRecursion = false;

        for( wxString token : tokens )
        {
            token.Trim( true ).Trim( false );

            if( token.IsEmpty() )
                continue;

            wxFileName resolved = ResolveSheetFileName( parentFileName.GetPath(), token );

            if( resolved.GetFullName().IsEmpty() || !resolved.IsFileReadable() )
                continue;

            wxString key = AltiumParseKey( resolved );

            if( m_parsingFiles.count( key ) )
            {
                skippedForRecursion = true;
                continue;
            }

            // Dedup so a page listed twice is not parsed and tiled twice
            if( memberKeySet.insert( key ).second )
                members.push_back( resolved );
        }

        if( members.empty() )
        {
            // Only parse-stack files means a cross-page or self reference to prune
            // otherwise an unresolved Altium signal harness
            if( skippedForRecursion )
            {
                cyclicSheets.push_back( sheet );
            }
            else
            {
                wxString missingFile;

                for( wxString token : tokens )
                {
                    if( !token.Trim( true ).Trim( false ).IsEmpty() )
                    {
                        missingFile = token;
                        break;
                    }
                }

                if( missingFile.IsEmpty() )
                {
                    m_errorMessages.emplace( wxString::Format( _( "The file name for sheet %s is undefined, "
                                                                  "this is probably an Altium signal harness "
                                                                  "that got converted to a sheet." ),
                                                               sheet->GetName() ),
                                             SEVERITY::RPT_SEVERITY_INFO );
                }
                else
                {
                    m_errorMessages.emplace( wxString::Format( _( "The file %s of sheet %s was not found; the "
                                                                  "sheet is empty." ),
                                                               missingFile, sheet->GetName() ),
                                             SEVERITY::RPT_SEVERITY_WARNING );
                }

                attachEmptySheetScreen( sheet, missingFile );
            }

            continue;
        }

        // Repeated channels save one file so they must share one screen. Keyed on the sources, as
        // distinct sources can share a destination name, and set only once parsed so no ancestor matches
        std::vector<wxString> loadKey;

        for( const wxFileName& member : members )
        {
            loadKey.push_back( AltiumParseKey( member ) );
            m_subsheetFiles.insert( loadKey.back().Lower() );
        }

        SCH_SCREEN* loadedScreen = nullptr;

        if( auto it = m_loadedScreens.find( loadKey ); it != m_loadedScreens.end() )
            loadedScreen = it->second;

        if( loadedScreen )
        {
            sheet->SetScreen( loadedScreen );
            sheet->SetFileName( wxFileName( loadedScreen->GetFileName() ).GetFullName() );

            // Sub-sheets already loaded
            continue;
        }

        sheet->SetScreen( new SCH_SCREEN( m_schematic ) );
        SCH_SCREEN* screen = sheet->GetScreen();

        wxCHECK2( screen, continue );

        if( sheet->GetName().Trim().empty() )
        {
            std::set<wxString> sheetNames;

            for( EDA_ITEM* otherItem : currentScreen->Items().OfType( SCH_SHEET_T ) )
                sheetNames.insert( static_cast<SCH_SHEET*>( otherItem )->GetName() );

            sheet->SetName( AltiumDeriveSheetName( members[0].GetFullName(), sheetNames ) );
        }

        // Hold every block member on the parse stack so a page cross-referencing a sibling or
        // itself reads as recursion below
        PARSE_FILE_GUARD blockGuard( this, std::vector<wxString>( memberKeySet.begin(), memberKeySet.end() ) );

        m_sheetPath.push_back( sheet );

        std::optional<int> nextPageTop;

        for( const wxFileName& member : members )
        {
            // Moved in the screen's order, not by address: moving an item reorders the screen's tree
            std::vector<SCH_ITEM*> read;

            for( SCH_ITEM* screenItem : screen->Items() )
                read.push_back( screenItem );

            const std::set<SCH_ITEM*> before( read.begin(), read.end() );

            // Every file is drawn about the same origin, and reading one looks at what lies where its ports and net
            // labels are, so the files already read stand far aside meanwhile
            const VECTOR2I aside( schIUScale.MilsToIU( 1000000 ), 0 );

            auto moveRead = [&]( const VECTOR2I& aBy )
            {
                for( SCH_ITEM* readItem : read )
                {
                    readItem->Move( aBy );
                    screen->Update( readItem );
                }
            };

            moveRead( aside );
            ParseAltiumSch( member.GetFullPath() );
            moveRead( -aside );

            std::vector<SCH_ITEM*> added;
            BOX2I                  addedBox;

            for( SCH_ITEM* screenItem : screen->Items() )
            {
                if( !before.count( screenItem ) )
                {
                    added.push_back( screenItem );
                    addedBox.Merge( screenItem->GetBoundingBox() );
                }
            }

            if( added.empty() )
                continue;

            // Tile each later page below the merged ones so shared source coordinates do not overlap
            if( nextPageTop )
            {
                VECTOR2I shift( 0, *nextPageTop - addedBox.GetTop() );

                for( SCH_ITEM* addedItem : added )
                {
                    addedItem->Move( shift );
                    screen->Update( addedItem );
                }

                addedBox.Offset( shift );
            }

            nextPageTop = addedBox.GetBottom() + schIUScale.MilsToIU( 500 );
        }

        m_sheetPath.pop_back();

        wxFileName claimed( claimSheetFile( members[0].GetName() ) );

        sheet->SetFileName( claimed.GetFullName() );
        screen->SetFileName( claimed.GetFullPath() );
        m_loadedScreens.emplace( std::move( loadKey ), screen );
    }

    pruneCyclicSheets( cyclicSheets, currentScreen );
}


void SCH_IO_ALTIUM::attachEmptySheetScreen( SCH_SHEET* aSheet, const wxString& aMissingFile )
{
    wxString stem = aMissingFile;
    stem.Replace( wxS( "\\" ), wxS( "/" ) );
    stem = stem.IsEmpty() ? aSheet->GetName() : wxFileName( stem ).GetName();
    ReplaceIllegalFileNameChars( stem, '_' );

    if( stem.IsEmpty() )
        stem = aSheet->m_Uuid.AsString();

    // A screen with no file name is saved as ".kicad_sch", which every such sheet would then share
    wxFileName missing( m_schematic->Project().GetProjectPath(), stem, FILEEXT::KiCadSchematicFileExtension );

    if( auto it = m_missingScreens.find( missing.GetFullPath() ); it != m_missingScreens.end() )
    {
        aSheet->SetScreen( it->second );
    }
    else
    {
        SCH_SCREEN* screen = new SCH_SCREEN( m_schematic );

        aSheet->SetScreen( screen );
        screen->SetFileName( claimSheetFile( stem ) );
        m_missingScreens.emplace( missing.GetFullPath(), screen );
    }

    aSheet->SetFileName( wxFileName( aSheet->GetScreen()->GetFileName() ).GetFullName() );
}


wxString SCH_IO_ALTIUM::claimSheetFile( const wxString& aStem )
{
    wxFileName fn( m_schematic->Project().GetProjectPath(), aStem, FILEEXT::KiCadSchematicFileExtension );

    for( int n = 1;
         fn.GetFullPath().IsSameAs( m_rootSheetFile, false ) || !m_sheetFiles.insert( fn.GetFullPath().Lower() ).second;
         n++ )
    {
        fn.SetName( wxString::Format( wxS( "%s_%d" ), aStem, n ) );
    }

    return fn.GetFullPath();
}


void SCH_IO_ALTIUM::pruneCyclicSheets( const std::vector<SCH_SHEET*>& aCyclicSheets, SCH_SCREEN* aScreen )
{
    SCH_SCREEN* rootScreen = m_rootSheet->GetScreen();

    for( SCH_SHEET* sheet : aCyclicSheets )
    {
        // Deleting the sheet drops its pins leaving wires dangling. Replace each pin with a hier
        // label at its location so the wire connects by name to the merged page port
        for( SCH_SHEET_PIN* pin : sheet->GetPins() )
        {
            SCH_HIERLABEL* label = new SCH_HIERLABEL( pin->GetPosition(), pin->GetText() );

            label->SetShape( pin->GetShape() );
            label->SetSpinStyle( pin->GetSpinStyle() );
            aScreen->Append( label );
        }

        // Drop the sheet-instance record on the root screen
        if( rootScreen )
        {
            std::erase_if( rootScreen->m_sheetInstances,
                           [&]( const SCH_SHEET_INSTANCE& aInstance )
                           {
                               return !aInstance.m_Path.empty() && aInstance.m_Path.back() == sheet->m_Uuid;
                           } );
        }

        aScreen->DeleteItem( sheet );
    }
}


void SCH_IO_ALTIUM::ParseStorage( const ALTIUM_COMPOUND_FILE& aAltiumSchFile )
{
    const CFB::COMPOUND_FILE_ENTRY* file = aAltiumSchFile.FindStream( { "Storage" } );

    if( file == nullptr )
        return;

    ALTIUM_BINARY_PARSER reader( aAltiumSchFile, file );

    std::map<wxString, wxString> properties = reader.ReadProperties();
    ALTIUM_PROPS_UTILS::ReadString( properties, "HEADER", "" );
    int weight = ALTIUM_PROPS_UTILS::ReadInt( properties, "WEIGHT", 0 );

    if( weight < 0 )
        THROW_IO_ERROR( "Storage weight is negative!" );

    for( int i = 0; i < weight; i++ )
        m_altiumStorage.emplace_back( reader );

    if( reader.HasParsingError() )
        THROW_IO_ERROR( "stream was not parsed correctly!" );

    // TODO pointhi: is it possible to have multiple headers in one Storage file? Otherwise
    // throw IO Error.
    if( reader.GetRemainingBytes() != 0 )
    {
        m_errorMessages.emplace( wxString::Format( _( "Storage file not fully parsed (%d bytes remaining)." ),
                                                   reader.GetRemainingBytes() ),
                                 RPT_SEVERITY_ERROR );
    }
}


void SCH_IO_ALTIUM::ParseAdditional( const ALTIUM_COMPOUND_FILE& aAltiumSchFile )
{
    wxString streamName = wxS( "Additional" );

    const CFB::COMPOUND_FILE_ENTRY* file = aAltiumSchFile.FindStream( { streamName.ToStdString() } );

    if( file == nullptr )
        return;

    ALTIUM_BINARY_PARSER reader( aAltiumSchFile, file );

    if( reader.GetRemainingBytes() <= 0 )
    {
        THROW_IO_ERROR( "Additional section does not contain any data" );
    }
    else
    {
        std::map<wxString, wxString> properties = reader.ReadProperties();

        int               recordId = ALTIUM_PROPS_UTILS::ReadInt( properties, "RECORD", 0 );
        ALTIUM_SCH_RECORD record = static_cast<ALTIUM_SCH_RECORD>( recordId );

        if( record != ALTIUM_SCH_RECORD::HEADER )
            THROW_IO_ERROR( "Header expected" );
    }

    for( int index = 0; reader.GetRemainingBytes() > 0; index++ )
    {
        std::map<wxString, wxString> properties = reader.ReadProperties();

        ParseRecord( index, properties, streamName );
    }

    // Handle harness Ports
    for( const ASCH_PORT& port : m_altiumHarnessPortsCurrentSheet )
        ParseHarnessPort( port );

    CreateAliases();
    NameHarnessLabels();

    // Wrap any remaining net labels sitting on bus lines in curly braces
    PostProcessBusLabels();

    if( reader.HasParsingError() )
        THROW_IO_ERROR( "stream was not parsed correctly!" );

    if( reader.GetRemainingBytes() != 0 )
        THROW_IO_ERROR( "stream is not fully parsed" );

    m_altiumHarnesses.clear();
    m_signalHarnessLines.clear();
    m_altiumHarnessPortsCurrentSheet.clear();
}


void SCH_IO_ALTIUM::ParseFileHeader( const ALTIUM_COMPOUND_FILE& aAltiumSchFile )
{
    wxString streamName = wxS( "FileHeader" );

    const CFB::COMPOUND_FILE_ENTRY* file = aAltiumSchFile.FindStream( { streamName.ToStdString() } );

    if( file == nullptr )
        THROW_IO_ERROR( "FileHeader not found" );

    ALTIUM_BINARY_PARSER reader( aAltiumSchFile, file );

    if( reader.GetRemainingBytes() <= 0 )
    {
        THROW_IO_ERROR( "FileHeader does not contain any data" );
    }
    else
    {
        std::map<wxString, wxString> properties = reader.ReadProperties();

        wxString libtype = ALTIUM_PROPS_UTILS::ReadString( properties, "HEADER", "" );

        if( libtype.CmpNoCase( "Protel for Windows - Schematic Capture Binary File Version 5.0" ) )
            THROW_IO_ERROR( _( "Expected Altium Schematic file version 5.0" ) );
    }

    // Prepare some local variables
    wxCHECK( m_altiumPortsCurrentSheet.empty(), /* void */ );
    wxCHECK( !m_currentTitleBlock, /* void */ );

    m_currentTitleBlock = std::make_unique<TITLE_BLOCK>();

    // index is required to resolve OWNERINDEX
    for( int index = 0; reader.GetRemainingBytes() > 0; index++ )
    {
        std::map<wxString, wxString> properties = reader.ReadProperties();

        ParseRecord( index, properties, streamName );
    }

    if( reader.HasParsingError() )
        THROW_IO_ERROR( "stream was not parsed correctly!" );

    if( reader.GetRemainingBytes() != 0 )
        THROW_IO_ERROR( "stream is not fully parsed" );

    // assign LIB_SYMBOL -> COMPONENT
    for( std::pair<const int, SCH_SYMBOL*>& symbol : m_symbols )
    {
        auto libSymbolIt = m_libSymbols.find( symbol.first );

        if( libSymbolIt == m_libSymbols.end() )
            THROW_IO_ERROR( "every symbol should have a symbol attached" );

        fixupSymbolPinNameNumbers( symbol.second );
        fixupSymbolPinNameNumbers( libSymbolIt->second );
        useNormalBodyStyleWhenEmpty( symbol.second, libSymbolIt->second );

        restorePowerFlag( symbol.first, *symbol.second, *libSymbolIt->second );
        applyComponentKind( symbol.first, *symbol.second, *libSymbolIt->second );
        symbol.second->SetLibSymbol( libSymbolIt->second );
    }

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    // Handle title blocks
    screen->SetTitleBlock( *m_currentTitleBlock );
    m_currentTitleBlock.reset();

    // Handle Ports
    for( const ASCH_PORT& port : m_altiumPortsCurrentSheet )
        ParsePort( port );

    // Bus labels are wrapped in ParseAdditional() after CreateAliases() has had a chance to
    // append harness suffixes; doing it here would prematurely mark labels as bus groups.

    // Assign default names to any sheet symbols that didn't get a SHEET_NAME record
    EnsureSheetSymbolNames();

    m_altiumPortsCurrentSheet.clear();
    m_altiumComponents.clear();
    m_altiumTemplates.clear();
    m_altiumImplementationList.clear();

    m_symbols.clear();
    m_libSymbols.clear();

    // Otherwise we cannot save the imported sheet?
    SCH_SHEET* sheet = getCurrentSheet();

    wxCHECK( sheet, /* void */ );

    sheet->SetModified();
}


void SCH_IO_ALTIUM::ParseASCIISchematic( const wxString& aFileName )
{
    // Read storage content first
    {
        ALTIUM_ASCII_PARSER storageReader( aFileName );

        while( storageReader.CanRead() )
        {
            std::map<wxString, wxString> properties = storageReader.ReadProperties();

            // Binary data
            if( properties.find( wxS( "BINARY" ) ) != properties.end() )
                m_altiumStorage.emplace_back( properties );
        }
    }

    // Read other data
    ALTIUM_ASCII_PARSER reader( aFileName );

    if( !reader.CanRead() )
    {
        THROW_IO_ERROR( "FileHeader does not contain any data" );
    }
    else
    {
        std::map<wxString, wxString> properties = reader.ReadProperties();

        wxString libtype = ALTIUM_PROPS_UTILS::ReadString( properties, "HEADER", "" );

        if( libtype.CmpNoCase( "Protel for Windows - Schematic Capture Ascii File Version 5.0" ) )
            THROW_IO_ERROR( _( "Expected Altium Schematic file version 5.0" ) );
    }

    // Prepare some local variables
    wxCHECK( m_altiumPortsCurrentSheet.empty(), /* void */ );
    wxCHECK( !m_currentTitleBlock, /* void */ );

    m_currentTitleBlock = std::make_unique<TITLE_BLOCK>();

    // index is required to resolve OWNERINDEX
    int index = 0;

    while( reader.CanRead() )
    {
        std::map<wxString, wxString> properties = reader.ReadProperties();

        // Reset index at headers
        if( properties.find( wxS( "HEADER" ) ) != properties.end() )
        {
            index = 0;
            continue;
        }

        if( properties.find( wxS( "RECORD" ) ) != properties.end() )
            ParseRecord( index, properties, aFileName );

        index++;
    }

    if( reader.HasParsingError() )
        THROW_IO_ERROR( "stream was not parsed correctly!" );

    if( reader.CanRead() )
        THROW_IO_ERROR( "stream is not fully parsed" );

    // assign LIB_SYMBOL -> COMPONENT
    for( std::pair<const int, SCH_SYMBOL*>& symbol : m_symbols )
    {
        auto libSymbolIt = m_libSymbols.find( symbol.first );

        if( libSymbolIt == m_libSymbols.end() )
            THROW_IO_ERROR( "every symbol should have a symbol attached" );

        fixupSymbolPinNameNumbers( symbol.second );
        fixupSymbolPinNameNumbers( libSymbolIt->second );
        useNormalBodyStyleWhenEmpty( symbol.second, libSymbolIt->second );

        restorePowerFlag( symbol.first, *symbol.second, *libSymbolIt->second );
        applyComponentKind( symbol.first, *symbol.second, *libSymbolIt->second );
        symbol.second->SetLibSymbol( libSymbolIt->second );
    }

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    // Handle title blocks
    screen->SetTitleBlock( *m_currentTitleBlock );
    m_currentTitleBlock.reset();

    // Handle harness Ports
    for( const ASCH_PORT& port : m_altiumHarnessPortsCurrentSheet )
        ParseHarnessPort( port );

    // Handle Ports
    for( const ASCH_PORT& port : m_altiumPortsCurrentSheet )
        ParsePort( port );

    // Add the aliases used for harnesses
    CreateAliases();
    NameHarnessLabels();

    // Wrap net labels sitting on bus lines in curly braces so KiCad recognizes them
    PostProcessBusLabels();

    // Assign default names to any sheet symbols that didn't get a SHEET_NAME record
    EnsureSheetSymbolNames();

    m_altiumHarnesses.clear();
    m_signalHarnessLines.clear();
    m_altiumPortsCurrentSheet.clear();
    m_altiumComponents.clear();
    m_altiumTemplates.clear();
    m_altiumImplementationList.clear();

    m_symbols.clear();
    m_libSymbols.clear();

    // Otherwise we cannot save the imported sheet?
    SCH_SHEET* sheet = getCurrentSheet();

    wxCHECK( sheet, /* void */ );

    sheet->SetModified();
}


void SCH_IO_ALTIUM::ParseRecord( int index, std::map<wxString, wxString>& properties, const wxString& aSectionName )
{
    int               recordId = ALTIUM_PROPS_UTILS::ReadInt( properties, "RECORD", -1 );
    ALTIUM_SCH_RECORD record = static_cast<ALTIUM_SCH_RECORD>( recordId );

    // The sheet's template is drawn by its drawing sheet
    if( AddTemplateRecord( record, properties ) )
        return;

    // see: https://github.com/vadmium/python-altium/blob/master/format.md
    switch( record )
    {
        // FileHeader section

    case ALTIUM_SCH_RECORD::HEADER: THROW_IO_ERROR( "Header already parsed" );

    case ALTIUM_SCH_RECORD::COMPONENT: ParseComponent( index, properties ); break;

    case ALTIUM_SCH_RECORD::PIN: ParsePin( properties ); break;

    case ALTIUM_SCH_RECORD::IEEE_SYMBOL:
        m_errorMessages.emplace( _( "Record 'IEEE_SYMBOL' not handled." ), RPT_SEVERITY_INFO );
        break;

    case ALTIUM_SCH_RECORD::LABEL: ParseLabel( properties ); break;

    case ALTIUM_SCH_RECORD::BEZIER: ParseBezier( properties ); break;

    case ALTIUM_SCH_RECORD::POLYLINE: ParsePolyline( properties ); break;

    case ALTIUM_SCH_RECORD::POLYGON: ParsePolygon( properties ); break;

    case ALTIUM_SCH_RECORD::ELLIPSE: ParseEllipse( properties ); break;

    case ALTIUM_SCH_RECORD::PIECHART: ParsePieChart( properties ); break;

    case ALTIUM_SCH_RECORD::ROUND_RECTANGLE: ParseRoundRectangle( properties ); break;

    case ALTIUM_SCH_RECORD::ELLIPTICAL_ARC:
    case ALTIUM_SCH_RECORD::ARC: ParseArc( properties ); break;

    case ALTIUM_SCH_RECORD::LINE: ParseLine( properties ); break;

    case ALTIUM_SCH_RECORD::RECTANGLE: ParseRectangle( properties ); break;

    case ALTIUM_SCH_RECORD::SHEET_SYMBOL: ParseSheetSymbol( index, properties ); break;

    case ALTIUM_SCH_RECORD::SHEET_ENTRY:
        m_hasSheetEntries = true;
        ParseSheetEntry( properties );
        break;

    case ALTIUM_SCH_RECORD::POWER_PORT: ParsePowerPort( properties ); break;

    case ALTIUM_SCH_RECORD::PORT:
        // Ports are parsed after the sheet was parsed
        // This is required because we need all electrical connection points before placing.
        m_hasPorts = true;
        m_altiumPortsCurrentSheet.emplace_back( properties );
        break;

    case ALTIUM_SCH_RECORD::NO_ERC: ParseNoERC( properties ); break;

    case ALTIUM_SCH_RECORD::NET_LABEL: ParseNetLabel( properties ); break;

    case ALTIUM_SCH_RECORD::BUS: ParseBus( properties ); break;

    case ALTIUM_SCH_RECORD::WIRE: ParseWire( properties ); break;

    case ALTIUM_SCH_RECORD::TEXT_FRAME: ParseTextFrame( properties ); break;

    case ALTIUM_SCH_RECORD::JUNCTION: ParseJunction( properties ); break;

    case ALTIUM_SCH_RECORD::IMAGE: ParseImage( properties ); break;

    case ALTIUM_SCH_RECORD::SHEET: ParseSheet( properties ); break;

    case ALTIUM_SCH_RECORD::SHEET_NAME: ParseSheetName( properties ); break;

    case ALTIUM_SCH_RECORD::FILE_NAME: ParseFileName( properties ); break;

    case ALTIUM_SCH_RECORD::DESIGNATOR: ParseDesignator( properties ); break;

    case ALTIUM_SCH_RECORD::BUS_ENTRY: ParseBusEntry( properties ); break;

    case ALTIUM_SCH_RECORD::TEMPLATE: ParseTemplate( index, properties ); break;

    case ALTIUM_SCH_RECORD::PARAMETER: ParseParameter( properties ); break;

    case ALTIUM_SCH_RECORD::PARAMETER_SET: ParseParameterSet( index, properties ); break;

    case ALTIUM_SCH_RECORD::IMPLEMENTATION_LIST: ParseImplementationList( index, properties ); break;

    case ALTIUM_SCH_RECORD::IMPLEMENTATION: ParseImplementation( properties ); break;

    case ALTIUM_SCH_RECORD::MAP_DEFINER_LIST: break;

    case ALTIUM_SCH_RECORD::MAP_DEFINER: break;

    case ALTIUM_SCH_RECORD::IMPL_PARAMS: break;

    case ALTIUM_SCH_RECORD::NOTE: ParseNote( properties ); break;

    case ALTIUM_SCH_RECORD::COMPILE_MASK:
        m_errorMessages.emplace( _( "Compile mask not currently supported." ), RPT_SEVERITY_ERROR );
        break;

    case ALTIUM_SCH_RECORD::HYPERLINK:
        break;

        // Additional section

    case ALTIUM_SCH_RECORD::HARNESS_CONNECTOR: ParseHarnessConnector( index, properties ); break;

    case ALTIUM_SCH_RECORD::HARNESS_ENTRY: ParseHarnessEntry( properties ); break;

    case ALTIUM_SCH_RECORD::HARNESS_TYPE: ParseHarnessType( properties ); break;

    case ALTIUM_SCH_RECORD::SIGNAL_HARNESS: ParseSignalHarness( properties ); break;

    case ALTIUM_SCH_RECORD::BLANKET:
        m_errorMessages.emplace( _( "Blanket not currently supported." ), RPT_SEVERITY_ERROR );
        break;

    default:
        m_errorMessages.emplace(
                wxString::Format( _( "Unknown or unexpected record id %d found in %s." ), recordId, aSectionName ),
                RPT_SEVERITY_ERROR );
        break;
    }

    SCH_IO_ALTIUM::m_harnessOwnerIndexOffset = index;
}


const ASCH_STORAGE_FILE* SCH_IO_ALTIUM::GetFileFromStorage( const wxString& aFilename ) const
{
    const ASCH_STORAGE_FILE* nonExactMatch = nullptr;

    for( const ASCH_STORAGE_FILE& file : m_altiumStorage )
    {
        if( file.filename.IsSameAs( aFilename ) )
            return &file;

        if( file.filename.EndsWith( aFilename ) )
            nonExactMatch = &file;
    }

    return nonExactMatch;
}


void SCH_IO_ALTIUM::ParseComponent( int aIndex, const std::map<wxString, wxString>& aProperties )
{
    SCH_SHEET* currentSheet = m_sheetPath.Last();
    wxCHECK( currentSheet, /* void */ );

    wxString sheetName = currentSheet->GetName();

    if( sheetName.IsEmpty() )
        sheetName = wxT( "root" );

    ASCH_SYMBOL altiumSymbol( aProperties );

    if( m_altiumComponents.count( aIndex ) )
    {
        const ASCH_SYMBOL& currentSymbol = m_altiumComponents.at( aIndex );

        m_errorMessages.emplace( wxString::Format( _( "Symbol '%s' in sheet '%s' at index %d "
                                                      "replaced with symbol \"%s\"." ),
                                                   currentSymbol.libreference, sheetName, aIndex,
                                                   altiumSymbol.libreference ),
                                 RPT_SEVERITY_ERROR );
    }

    auto               pair = m_altiumComponents.insert( { aIndex, altiumSymbol } );
    const ASCH_SYMBOL& elem = pair.first->second;

    wxString name;
    LIB_ID   libId;

    if( !elem.sourcelibraryname.IsEmpty() && !elem.libreference.IsEmpty() )
    {
        // The part comes from an Altium library that project import registers in the symbol
        // library table, so address it by its real library id and let the placement transform
        // ride on the SCH_SYMBOL rather than baking it into a unique name. Altium stores Windows
        // paths, so split the source library name accordingly.
        wxString nickname = wxFileName( elem.sourcelibraryname, wxPATH_WIN ).GetName();

        // Unless another library already has that nickname: its part of the same name would
        // replace this one when the symbol links are updated, so take the project's own
        if( isForeignSymbolLibrary( nickname ) )
            nickname = getLibName();

        name = elem.libreference;
        libId = AltiumToKiCadLibID( nickname, name );
    }
    else
    {
        // TODO: this is a hack until we correctly apply all transformations to every element
        name = wxString::Format( "%s_%d%s_%s_%s", sheetName, elem.orientation, elem.isMirrored ? "_mirrored" : "",
                                 elem.libreference, elem.sourcelibraryname );

        libId = AltiumToKiCadLibID( getLibName(), name );
    }

    LIB_SYMBOL* ksymbol = new LIB_SYMBOL( wxEmptyString );
    ksymbol->SetName( name );
    ksymbol->SetDescription( elem.componentdescription );
    ksymbol->SetLibId( libId );

    // Altium PARTCOUNT is one more than the actual unit count. The property may be missing
    // (defaults to 0) or otherwise nonsensical, so clamp to a minimum of 1 unit.
    ksymbol->SetUnitCount( std::max( 1, elem.partcount - 1 ), true );

    if( elem.displaymodecount > 1 )
    {
        std::vector<wxString> bodyStyleNames;

        for( int i = 0; i < elem.displaymodecount; i++ )
            bodyStyleNames.push_back( wxString::Format( "Display %d", i + 1 ) );

        ksymbol->SetBodyStyleNames( bodyStyleNames );
    }

    m_libSymbols.insert( { aIndex, ksymbol } );

    // each component has its own symbol for now
    SCH_SYMBOL* symbol = new SCH_SYMBOL();

    symbol->SetPosition( elem.location + m_sheetOffset );

    for( SCH_FIELD& field : symbol->GetFields() )
        field.SetVisible( false );

    int orientation = SYMBOL_ORIENTATION_T::SYM_ORIENT_0;

    // Altium encodes symbol rotation as quarter turns CCW, matching KiCad's SYM_ORIENT_* angles
    // one for one. The stored value must equal the Altium angle so a later "Update Symbols from
    // Library" against a canonical upright symbol does not rotate the placement.
    switch( elem.orientation )
    {
    case 0: orientation = SYMBOL_ORIENTATION_T::SYM_ORIENT_0; break;
    case 1: orientation = SYMBOL_ORIENTATION_T::SYM_ORIENT_90; break;
    case 2: orientation = SYMBOL_ORIENTATION_T::SYM_ORIENT_180; break;
    case 3: orientation = SYMBOL_ORIENTATION_T::SYM_ORIENT_270; break;
    default: break;
    }

    if( elem.isMirrored )
        orientation += SYMBOL_ORIENTATION_T::SYM_MIRROR_Y;

    symbol->SetOrientation( orientation );

    symbol->SetLibId( libId );

    if( ksymbol->GetUnitCount() > 1 )
        symbol->SetUnit( std::max( 1, elem.currentpartid ) );
    else
        symbol->SetUnit( 1 );

    if( elem.displaymodecount > 1 )
        symbol->SetBodyStyle( elem.displaymode + 1 );

    symbol->GetField( FIELD_T::DESCRIPTION )->SetText( elem.componentdescription );

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    if( !elem.uniqueid.empty() )
    {
        // A symbol's id is random unless it is made from what names the component in Altium, and
        // the net names of the pins of a part with no reference are made from it: two imports of one
        // project would otherwise name those nets differently
        wxString symbolKey = m_sourceSheetName + wxS( "/" ) + elem.uniqueid;

        if( int repeat = m_symbolNameCounts[symbolKey]++; repeat > 0 )
            symbolKey << wxS( "#" ) << repeat;

        const_cast<KIID&>( symbol->m_Uuid ) = KIID::FromDeterministicString( wxS( "altium-symbol/" ) + symbolKey );

        // The Altium id is kept in the KIID, where no other has it: the board names its part by it, and an export
        // writes it again
        if( IsAltiumId( elem.uniqueid ) && m_usedAltiumIds.insert( elem.uniqueid ).second )
            const_cast<KIID&>( symbol->m_Uuid ) = AltiumIdToKiid( elem.uniqueid );
    }

    screen->Append( symbol );

    m_symbols.insert( { aIndex, symbol } );

    if( !elem.uniqueid.empty() )
        m_altiumSymbolToUid[symbol] = elem.uniqueid;
}


void SCH_IO_ALTIUM::ParseTemplate( int aIndex, const std::map<wxString, wxString>& aProperties )
{
    SCH_SHEET* currentSheet = m_sheetPath.Last();
    wxCHECK( currentSheet, /* void */ );

    wxString sheetName = currentSheet->GetName();

    if( sheetName.IsEmpty() )
        sheetName = wxT( "root" );

    ASCH_TEMPLATE altiumTemplate( aProperties );

    // Extract base name from path
    wxString baseName = altiumTemplate.filename.AfterLast( '\\' ).BeforeLast( '.' );

    if( baseName.IsEmpty() )
        baseName = wxS( "Template" );

    m_altiumTemplates.insert( { aIndex, altiumTemplate } );

    if( m_drawingSheetTemplate.IsEmpty() )
        m_drawingSheetTemplate = altiumTemplate.filename;
    // No need to create a symbol - graphics is put on the sheet
}


void SCH_IO_ALTIUM::ParsePin( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol )
{
    ASCH_PIN elem( aProperties );

    LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
    SCH_SYMBOL* schSymbol = nullptr;

    if( !symbol )
    {
        const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

        if( libSymbolIt == m_libSymbols.end() )
        {
            // TODO: e.g. can depend on Template (RECORD=39
            m_errorMessages.emplace( wxString::Format( wxT( "Pin's owner (%d) not found." ), elem.ownerindex ),
                                     RPT_SEVERITY_DEBUG );
            return;
        }

        schSymbol = m_symbols.at( libSymbolIt->first );
        symbol = libSymbolIt->second;
    }

    SCH_PIN* pin = new SCH_PIN( symbol );

    // Make sure that these are visible when initializing the symbol
    // This may be overriden by the file data but not by the pin defaults
    pin->SetNameTextSize( schIUScale.MilsToIU( DEFAULT_PINNAME_SIZE ) );
    pin->SetNumberTextSize( schIUScale.MilsToIU( DEFAULT_PINNUM_SIZE ) );

    symbol->AddDrawItem( pin, false );

    pin->SetUnit( std::max( 0, elem.ownerpartid ) );

    if( symbol->GetBodyStyleCount() > 1 )
    {
        if( !aSymbol.empty() )
        {
            pin->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
        }
        else
        {
            const auto& compIt = m_altiumComponents.find( elem.ownerindex );

            if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                pin->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
        }
    }

    pin->SetName( AltiumPinNamesToKiCad( elem.name ) );
    pin->SetNumber( AltiumPinDesignatorToKiCad( elem.designator ) );
    pin->SetLength( elem.pinlength );

    if( elem.hidden )
        pin->SetVisible( false );

    // Altium draws pin names and numbers in the sheet's system font, or a library's first font
    if( pinTextSize() > 0 )
    {
        pin->SetNameTextSize( pinTextSize() );
        pin->SetNumberTextSize( pinTextSize() );
    }

    if( !elem.showDesignator )
        pin->SetNumberTextSize( 0 );

    if( !elem.showPinName )
        pin->SetNameTextSize( 0 );

    // Altium gives the pin body end location (elem.location) and the pre-computed
    // electrical connection point (elem.kicadLocation) which accounts for pin length
    // with combined integer+fractional arithmetic to avoid rounding errors.
    VECTOR2I bodyEnd = elem.location;
    VECTOR2I pinLocation = elem.kicadLocation;

    switch( elem.orientation )
    {
    case ASCH_RECORD_ORIENTATION::RIGHTWARDS: pin->SetOrientation( PIN_ORIENTATION::PIN_LEFT ); break;

    case ASCH_RECORD_ORIENTATION::UPWARDS: pin->SetOrientation( PIN_ORIENTATION::PIN_DOWN ); break;

    case ASCH_RECORD_ORIENTATION::LEFTWARDS: pin->SetOrientation( PIN_ORIENTATION::PIN_RIGHT ); break;

    case ASCH_RECORD_ORIENTATION::DOWNWARDS: pin->SetOrientation( PIN_ORIENTATION::PIN_UP ); break;

    default: m_errorMessages.emplace( _( "Pin has unexpected orientation." ), RPT_SEVERITY_WARNING ); break;
    }

    if( schSymbol )
    {
        // Both points are in absolute schematic coordinates.  Transform them to library-local
        // space, then derive the pin orientation from the resulting direction vector.
        pinLocation = GetRelativePosition( pinLocation + m_sheetOffset, schSymbol );
        bodyEnd = GetRelativePosition( bodyEnd + m_sheetOffset, schSymbol );

        VECTOR2I dir = bodyEnd - pinLocation;

        if( std::abs( dir.x ) >= std::abs( dir.y ) )
            pin->SetOrientation( dir.x > 0 ? PIN_ORIENTATION::PIN_RIGHT : PIN_ORIENTATION::PIN_LEFT );
        else
            pin->SetOrientation( dir.y > 0 ? PIN_ORIENTATION::PIN_DOWN : PIN_ORIENTATION::PIN_UP );
    }

    pin->SetPosition( pinLocation );

    switch( elem.electrical )
    {
    case ASCH_PIN_ELECTRICAL::PIN_INPUT: pin->SetType( ELECTRICAL_PINTYPE::PT_INPUT ); break;

    case ASCH_PIN_ELECTRICAL::BIDI: pin->SetType( ELECTRICAL_PINTYPE::PT_BIDI ); break;

    case ASCH_PIN_ELECTRICAL::OUTPUT: pin->SetType( ELECTRICAL_PINTYPE::PT_OUTPUT ); break;

    case ASCH_PIN_ELECTRICAL::OPEN_COLLECTOR: pin->SetType( ELECTRICAL_PINTYPE::PT_OPENCOLLECTOR ); break;

    case ASCH_PIN_ELECTRICAL::PASSIVE: pin->SetType( ELECTRICAL_PINTYPE::PT_PASSIVE ); break;

    case ASCH_PIN_ELECTRICAL::TRISTATE: pin->SetType( ELECTRICAL_PINTYPE::PT_TRISTATE ); break;

    case ASCH_PIN_ELECTRICAL::OPEN_EMITTER: pin->SetType( ELECTRICAL_PINTYPE::PT_OPENEMITTER ); break;

    case ASCH_PIN_ELECTRICAL::POWER: pin->SetType( ELECTRICAL_PINTYPE::PT_POWER_IN ); break;

    case ASCH_PIN_ELECTRICAL::UNKNOWN:
    default:
        pin->SetType( ELECTRICAL_PINTYPE::PT_UNSPECIFIED );
        m_errorMessages.emplace( _( "Pin has unexpected electrical type." ), RPT_SEVERITY_WARNING );
        break;
    }

    if( elem.symbolOuterEdge == ASCH_PIN_SYMBOL::UNKNOWN )
        m_errorMessages.emplace( _( "Pin has unexpected outer edge type." ), RPT_SEVERITY_WARNING );

    if( elem.symbolInnerEdge == ASCH_PIN_SYMBOL::UNKNOWN )
        m_errorMessages.emplace( _( "Pin has unexpected inner edge type." ), RPT_SEVERITY_WARNING );

    if( elem.symbolOuterEdge == ASCH_PIN_SYMBOL::NEGATED )
    {
        switch( elem.symbolInnerEdge )
        {
        case ASCH_PIN_SYMBOL::CLOCK: pin->SetShape( GRAPHIC_PINSHAPE::INVERTED_CLOCK ); break;

        default: pin->SetShape( GRAPHIC_PINSHAPE::INVERTED ); break;
        }
    }
    else if( elem.symbolOuterEdge == ASCH_PIN_SYMBOL::LOW_INPUT )
    {
        switch( elem.symbolInnerEdge )
        {
        case ASCH_PIN_SYMBOL::CLOCK: pin->SetShape( GRAPHIC_PINSHAPE::CLOCK_LOW ); break;

        default: pin->SetShape( GRAPHIC_PINSHAPE::INPUT_LOW ); break;
        }
    }
    else if( elem.symbolOuterEdge == ASCH_PIN_SYMBOL::LOW_OUTPUT )
    {
        pin->SetShape( GRAPHIC_PINSHAPE::OUTPUT_LOW );
    }
    else
    {
        switch( elem.symbolInnerEdge )
        {
        case ASCH_PIN_SYMBOL::CLOCK: pin->SetShape( GRAPHIC_PINSHAPE::CLOCK ); break;

        default:
            pin->SetShape( GRAPHIC_PINSHAPE::LINE ); // nothing to do
            break;
        }
    }
}


void SetTextPositioning( EDA_TEXT* text, ASCH_LABEL_JUSTIFICATION justification, ASCH_RECORD_ORIENTATION orientation )
{
    int       vjustify, hjustify;
    EDA_ANGLE angle = ANGLE_HORIZONTAL;

    switch( justification )
    {
    default:
    case ASCH_LABEL_JUSTIFICATION::UNKNOWN:
    case ASCH_LABEL_JUSTIFICATION::BOTTOM_LEFT:
    case ASCH_LABEL_JUSTIFICATION::BOTTOM_CENTER:
    case ASCH_LABEL_JUSTIFICATION::BOTTOM_RIGHT: vjustify = GR_TEXT_V_ALIGN_BOTTOM; break;

    case ASCH_LABEL_JUSTIFICATION::CENTER_LEFT:
    case ASCH_LABEL_JUSTIFICATION::CENTER_CENTER:
    case ASCH_LABEL_JUSTIFICATION::CENTER_RIGHT: vjustify = GR_TEXT_V_ALIGN_CENTER; break;

    case ASCH_LABEL_JUSTIFICATION::TOP_LEFT:
    case ASCH_LABEL_JUSTIFICATION::TOP_CENTER:
    case ASCH_LABEL_JUSTIFICATION::TOP_RIGHT: vjustify = GR_TEXT_V_ALIGN_TOP; break;
    }

    switch( justification )
    {
    default:
    case ASCH_LABEL_JUSTIFICATION::UNKNOWN:
    case ASCH_LABEL_JUSTIFICATION::BOTTOM_LEFT:
    case ASCH_LABEL_JUSTIFICATION::CENTER_LEFT:
    case ASCH_LABEL_JUSTIFICATION::TOP_LEFT: hjustify = GR_TEXT_H_ALIGN_LEFT; break;

    case ASCH_LABEL_JUSTIFICATION::BOTTOM_CENTER:
    case ASCH_LABEL_JUSTIFICATION::CENTER_CENTER:
    case ASCH_LABEL_JUSTIFICATION::TOP_CENTER: hjustify = GR_TEXT_H_ALIGN_CENTER; break;

    case ASCH_LABEL_JUSTIFICATION::BOTTOM_RIGHT:
    case ASCH_LABEL_JUSTIFICATION::CENTER_RIGHT:
    case ASCH_LABEL_JUSTIFICATION::TOP_RIGHT: hjustify = GR_TEXT_H_ALIGN_RIGHT; break;
    }

    switch( orientation )
    {
    case ASCH_RECORD_ORIENTATION::RIGHTWARDS: angle = ANGLE_HORIZONTAL; break;

    case ASCH_RECORD_ORIENTATION::LEFTWARDS:
        hjustify *= -1;
        angle = ANGLE_HORIZONTAL;
        break;

    case ASCH_RECORD_ORIENTATION::UPWARDS: angle = ANGLE_VERTICAL; break;

    case ASCH_RECORD_ORIENTATION::DOWNWARDS:
        hjustify *= -1;
        angle = ANGLE_VERTICAL;
        break;
    }

    text->SetVertJustify( static_cast<GR_TEXT_V_ALIGN_T>( vjustify ) );
    text->SetHorizJustify( static_cast<GR_TEXT_H_ALIGN_T>( hjustify ) );
    text->SetTextAngle( angle );
}


// Altium text orientation and justification are in absolute (page) coordinates. KiCad stores a
// symbol field's angle and justification relative to the symbol and derives the displayed ones
// from the symbol's rotation and mirroring, always drawing the text upright. This function stores
// the angle and justification that display as Altium's. The field must already have its parent
// symbol, with that symbol's orientation, its position and its text.
void SetFieldPositioning( SCH_FIELD* aField, ASCH_LABEL_JUSTIFICATION aJustification,
                          ASCH_RECORD_ORIENTATION aOrientation )
{
    SetTextPositioning( aField, aJustification, aOrientation );

    GR_TEXT_H_ALIGN_T hJustify = aField->GetHorizJustify();
    GR_TEXT_V_ALIGN_T vJustify = aField->GetVertJustify();
    EDA_ANGLE         angle = aField->GetTextAngle();

    // Text Altium turns upside down is drawn upright in the same box, so its anchor is at the
    // opposite corner: SetTextPositioning() has swapped the sides, this swaps top and bottom.
    if( aOrientation == ASCH_RECORD_ORIENTATION::LEFTWARDS || aOrientation == ASCH_RECORD_ORIENTATION::DOWNWARDS )
    {
        vJustify = EDA_TEXT::MapVertJustify( -vJustify );
    }

    // A symbol turned a quarter turn turns its fields with it
    if( aField->GetParent() && aField->GetParent()->Type() == SCH_SYMBOL_T
        && static_cast<SCH_SYMBOL*>( aField->GetParent() )->GetTransform().y1 )
    {
        angle = angle.IsHorizontal() ? ANGLE_VERTICAL : ANGLE_HORIZONTAL;
    }

    aField->SetTextAngle( angle );
    aField->SetEffectiveHorizJustify( hJustify );
    aField->SetEffectiveVertJustify( vJustify );
}


// Altium text in symbols uses absolute orientation, but KiCad applies the symbol's transform
// to library body items via OrientAndMirrorSymbolItems at render time. This function pre-
// compensates the stored text angle and justification so that after the render-time transform,
// the final appearance matches the original Altium layout. Position is not adjusted here
// since GetRelativePosition already handles the positional component.
void AdjustTextForSymbolOrientation( SCH_TEXT* aText, const ASCH_SYMBOL& aSymbol )
{
    int nRenderRotations = aSymbol.orientation % 4;

    // Undo mirror first (reverse of render-time application order).
    // MirrorHorizontally on LAYER_DEVICE text flips H-justify when horizontal
    // and V-justify when vertical.
    if( aSymbol.isMirrored )
    {
        if( aText->GetTextAngle().IsHorizontal() )
            aText->FlipHJustify();
        else
            aText->SetVertJustify( static_cast<GR_TEXT_V_ALIGN_T>( -aText->GetVertJustify() ) );
    }

    // The render pipeline applies Rotate90(false) N times; undo with N inverse rotations.
    for( int i = 0; i < nRenderRotations; i++ )
        aText->Rotate90( true );
}


bool SCH_IO_ALTIUM::ShouldPutItemOnSheet( int aOwnerindex )
{
    // No component assigned -> Put on sheet
    if( aOwnerindex == ALTIUM_COMPONENT_NONE )
        return true;

    // For a template -> Put on sheet so we can resolve variables
    if( m_altiumTemplates.find( aOwnerindex ) != m_altiumTemplates.end() )
        return true;

    return false;
}


void SCH_IO_ALTIUM::ParseLabel( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol,
                                std::vector<int>& aFontSizes )
{
    ASCH_LABEL elem( aProperties );

    // TODO: fill in replacements from variant, sheet and project
    static const std::map<wxString, wxString> variableMap = {
        { "SHEETNUMBER", "#" },
        { "SHEETTOTAL", "##" },
        { "TITLE", "TITLE" },       // including 1:1 maps makes it easier
        { "REVISION", "REVISION" }, //   to see that the list is complete
        { "DATE", "ISSUE_DATE" },
        { "CURRENTDATE", "ISSUE_DATE" }, // the document's date, not today's
        { "CURRENTTIME", "CURRENT_TIME_LOCALE" },
        { "COMPANYNAME", "COMPANY" },
        { "DOCUMENTNAME", "FILENAME" },
        { "DOCUMENTFULLPATHANDNAME", "FILEPATH" },
        { "PROJECTNAME", "PROJECTNAME" },
    };

    std::set<wxString> unmapped;
    wxString           kicadText = AltiumSchSpecialStringsToKiCadVariables( elem.text, variableMap, &unmapped );

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_TEXT* textItem = new SCH_TEXT( elem.location + m_sheetOffset, kicadText );

        // a name outside the map is Altium's own, KiCad cannot resolve it
        std::set<wxString> kicadNames;

        for( const auto& [altiumName, kicadName] : variableMap )
            kicadNames.insert( kicadName );

        for( const wxString& name : unmapped )
        {
            if( !kicadNames.count( name ) )
                m_sheetSpecialStrings.insert( name );
        }

        SetTextPositioning( textItem, elem.justification, elem.orientation );
        SetTextFont( textItem, elem.fontId );
        textItem->SetTextColor( AltiumTextColor( aProperties ) );

        VECTOR2I position;

        if( AltiumTextPosition( TEXT_KIND::FREE_TEXT, elem.location + m_sheetOffset, elem.fontId, elem.justification,
                                elem.orientation, position ) )
        {
            // Text Altium turns upside down is drawn upright in the same cell
            if( elem.orientation == ASCH_RECORD_ORIENTATION::LEFTWARDS
                || elem.orientation == ASCH_RECORD_ORIENTATION::DOWNWARDS )
            {
                textItem->SetVertJustify( EDA_TEXT::MapVertJustify( -textItem->GetVertJustify() ) );
            }

            textItem->SetPosition( position );
        }

        textItem->SetFlags( IS_NEW );

        SCH_SCREEN* screen = getCurrentScreen();
        wxCHECK( screen, /* void */ );

        screen->Append( textItem );
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace( wxString::Format( wxT( "Label's owner (%d) not found." ), elem.ownerindex ),
                                         RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        VECTOR2I  pos = elem.location;
        SCH_TEXT* textItem = new SCH_TEXT( { 0, 0 }, kicadText, LAYER_DEVICE );
        symbol->AddDrawItem( textItem, false );

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                textItem->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    textItem->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
        }

        /// Handle labels that are in a library symbol, not on schematic
        if( schsym )
            pos = GetRelativePosition( elem.location + m_sheetOffset, schsym );

        textItem->SetPosition( pos );
        textItem->SetUnit( std::max( 0, elem.ownerpartid ) );
        SetTextPositioning( textItem, elem.justification, elem.orientation );

        if( schsym )
        {
            const auto& altiumSymIt = m_altiumComponents.find( elem.ownerindex );

            if( altiumSymIt != m_altiumComponents.end() )
                AdjustTextForSymbolOrientation( textItem, altiumSymIt->second );
        }

        size_t fontId = elem.fontId;

        if( m_altiumSheet )
        {
            SetTextFont( textItem, elem.fontId );
            textItem->SetTextColor( AltiumTextColor( aProperties ) );

            // Where the symbol is neither turned nor mirrored, also the anchor that puts the glyphs
            // where Altium draws them
            bool unturned = true;

            if( schsym )
            {
                const auto& altiumSymIt = m_altiumComponents.find( elem.ownerindex );

                unturned = altiumSymIt != m_altiumComponents.end() && altiumSymIt->second.orientation == 0
                           && !altiumSymIt->second.isMirrored;
            }

            VECTOR2I anchor = schsym ? elem.location + m_sheetOffset : elem.location;
            VECTOR2I position;

            if( unturned
                && AltiumTextPosition( TEXT_KIND::FREE_TEXT, anchor, elem.fontId, elem.justification, elem.orientation,
                                       position ) )
            {
                if( elem.orientation == ASCH_RECORD_ORIENTATION::LEFTWARDS
                    || elem.orientation == ASCH_RECORD_ORIENTATION::DOWNWARDS )
                {
                    textItem->SetVertJustify( EDA_TEXT::MapVertJustify( -textItem->GetVertJustify() ) );
                }

                textItem->SetPosition( schsym ? GetRelativePosition( position, schsym ) : position );
            }
        }
        else if( fontId > 0 && fontId <= aFontSizes.size() )
        {
            int size = aFontSizes[fontId - 1];
            textItem->SetTextSize( { size, size } );
        }
    }
}


void SCH_IO_ALTIUM::ParseTextFrame( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol,
                                    std::vector<int>& aFontSizes )
{
    ASCH_TEXT_FRAME elem( aProperties );

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
        AddTextBox( &elem );
    else
        AddLibTextBox( &elem, aSymbol, aFontSizes );
}


void SCH_IO_ALTIUM::ParseNote( const std::map<wxString, wxString>& aProperties )
{
    ASCH_NOTE elem( aProperties );
    AddTextBox( static_cast<ASCH_TEXT_FRAME*>( &elem ) );

    // TODO: need some sort of property system for storing author....
}


void SCH_IO_ALTIUM::AddTextBox( const ASCH_TEXT_FRAME* aElem )
{
    SCH_TEXTBOX* textBox = new SCH_TEXTBOX();

    VECTOR2I sheetTopRight = aElem->TopRight + m_sheetOffset;
    VECTOR2I sheetBottomLeft = aElem->BottomLeft + m_sheetOffset;

    // From the top left corner, so the text flows down from the top as in Altium
    textBox->SetStart( VECTOR2I( std::min( sheetTopRight.x, sheetBottomLeft.x ),
                                 std::min( sheetTopRight.y, sheetBottomLeft.y ) ) );
    textBox->SetEnd( VECTOR2I( std::max( sheetTopRight.x, sheetBottomLeft.x ),
                               std::max( sheetTopRight.y, sheetBottomLeft.y ) ) );

    // Altium's margin on every side, and its text from the top
    textBox->SetMarginLeft( aElem->TextMargin );
    textBox->SetMarginTop( aElem->TextMargin );
    textBox->SetMarginRight( aElem->TextMargin );
    textBox->SetMarginBottom( aElem->TextMargin );
    textBox->SetVertJustify( GR_TEXT_V_ALIGN_TOP );

    textBox->SetText( AltiumEscapeTextVars( aElem->Text ) );

    textBox->SetFillColor( GetColorFromInt( aElem->AreaColor ) );

    if( aElem->isSolid )
        textBox->SetFillMode( FILL_T::FILLED_WITH_COLOR );
    else
        textBox->SetFilled( false );

    if( aElem->ShowBorder )
        textBox->SetStroke(
                STROKE_PARAMS( aElem->BorderWidth, LINE_STYLE::SOLID, GetColorFromInt( aElem->BorderColor ) ) );
    else
        textBox->SetStroke( STROKE_PARAMS( -1, LINE_STYLE::DEFAULT, GetColorFromInt( aElem->BorderColor ) ) );

    switch( aElem->Alignment )
    {
    default:
    case ASCH_TEXT_FRAME_ALIGNMENT::LEFT: textBox->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT ); break;
    case ASCH_TEXT_FRAME_ALIGNMENT::CENTER: textBox->SetHorizJustify( GR_TEXT_H_ALIGN_CENTER ); break;
    case ASCH_TEXT_FRAME_ALIGNMENT::RIGHT: textBox->SetHorizJustify( GR_TEXT_H_ALIGN_RIGHT ); break;
    }

    SetTextFont( textBox, aElem->FontID );
    textBox->SetTextColor( GetColorFromInt( aElem->TextColor ) );

    textBox->SetFlags( IS_NEW );

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    screen->Append( textBox );
}


void SCH_IO_ALTIUM::AddLibTextBox( const ASCH_TEXT_FRAME* aElem, std::vector<LIB_SYMBOL*>& aSymbol,
                                   std::vector<int>& aFontSizes )
{
    LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
    SCH_SYMBOL* schsym = nullptr;

    if( !symbol )
    {
        const auto& libSymbolIt = m_libSymbols.find( aElem->ownerindex );

        if( libSymbolIt == m_libSymbols.end() )
        {
            // TODO: e.g. can depend on Template (RECORD=39
            m_errorMessages.emplace( wxString::Format( wxT( "Label's owner (%d) not found." ), aElem->ownerindex ),
                                     RPT_SEVERITY_DEBUG );
            return;
        }

        symbol = libSymbolIt->second;
        schsym = m_symbols.at( libSymbolIt->first );
    }

    SCH_TEXTBOX* textBox = new SCH_TEXTBOX( LAYER_DEVICE );

    textBox->SetUnit( std::max( 0, aElem->ownerpartid ) );
    symbol->AddDrawItem( textBox, false );

    if( symbol->GetBodyStyleCount() > 1 )
    {
        if( !aSymbol.empty() )
        {
            textBox->SetBodyStyle( aElem->ownerpartdisplaymode + 1 );
        }
        else
        {
            const auto& compIt = m_altiumComponents.find( aElem->ownerindex );

            if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                textBox->SetBodyStyle( aElem->ownerpartdisplaymode + 1 );
        }
    }

    /// Handle text frames that are in a library symbol, not on schematic
    if( !schsym )
    {
        textBox->SetStart( aElem->TopRight );
        textBox->SetEnd( aElem->BottomLeft );
    }
    else
    {
        textBox->SetStart( GetRelativePosition( aElem->TopRight + m_sheetOffset, schsym ) );
        textBox->SetEnd( GetRelativePosition( aElem->BottomLeft + m_sheetOffset, schsym ) );
    }

    textBox->SetText( AltiumEscapeTextVars( aElem->Text ) );

    textBox->SetFillColor( GetColorFromInt( aElem->AreaColor ) );

    if( aElem->isSolid )
        textBox->SetFillMode( FILL_T::FILLED_WITH_COLOR );
    else
        textBox->SetFilled( false );

    if( aElem->ShowBorder )
        textBox->SetStroke( STROKE_PARAMS( 0, LINE_STYLE::DEFAULT, GetColorFromInt( aElem->BorderColor ) ) );
    else
        textBox->SetStroke( STROKE_PARAMS( -1 ) );

    switch( aElem->Alignment )
    {
    default:
    case ASCH_TEXT_FRAME_ALIGNMENT::LEFT: textBox->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT ); break;
    case ASCH_TEXT_FRAME_ALIGNMENT::CENTER: textBox->SetHorizJustify( GR_TEXT_H_ALIGN_CENTER ); break;
    case ASCH_TEXT_FRAME_ALIGNMENT::RIGHT: textBox->SetHorizJustify( GR_TEXT_H_ALIGN_RIGHT ); break;
    }

    if( aElem->FontID > 0 && aElem->FontID <= static_cast<int>( aFontSizes.size() ) )
    {
        int size = aFontSizes[aElem->FontID - 1];
        textBox->SetTextSize( { size, size } );
    }
}


void SCH_IO_ALTIUM::ParseBezier( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol )
{
    ASCH_BEZIER elem( aProperties );

    if( elem.points.size() < 2 )
    {
        m_errorMessages.emplace( wxString::Format( _( "Bezier has %d control points. At least 2 are expected." ),
                                                   static_cast<int>( elem.points.size() ) ),
                                 RPT_SEVERITY_WARNING );
        return;
    }

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* currentScreen = getCurrentScreen();
        wxCHECK( currentScreen, /* void */ );

        for( size_t i = 0; i + 1 < elem.points.size(); i += 3 )
        {
            if( i + 2 == elem.points.size() )
            {
                // special case: single line
                SCH_LINE* line = new SCH_LINE( elem.points.at( i ) + m_sheetOffset, SCH_LAYER_ID::LAYER_NOTES );

                line->SetEndPoint( elem.points.at( i + 1 ) + m_sheetOffset );
                line->SetStroke( STROKE_PARAMS( elem.LineWidth, LINE_STYLE::SOLID ) );

                line->SetFlags( IS_NEW );

                currentScreen->Append( line );
            }
            else
            {
                // simulate Bezier using line segments
                std::vector<VECTOR2I> bezierPoints;
                std::vector<VECTOR2I> polyPoints;

                for( size_t j = i; j < elem.points.size() && j < i + 4; j++ )
                    bezierPoints.push_back( elem.points.at( j ) );

                BEZIER_POLY converter( bezierPoints );
                converter.GetPoly( polyPoints );

                for( size_t k = 0; k + 1 < polyPoints.size(); k++ )
                {
                    SCH_LINE* line = new SCH_LINE( polyPoints.at( k ) + m_sheetOffset, SCH_LAYER_ID::LAYER_NOTES );

                    line->SetEndPoint( polyPoints.at( k + 1 ) + m_sheetOffset );
                    line->SetStroke( STROKE_PARAMS( elem.LineWidth, LINE_STYLE::SOLID ) );

                    line->SetFlags( IS_NEW );
                    currentScreen->Append( line );
                }
            }
        }
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace( wxString::Format( wxT( "Bezier's owner (%d) not found." ), elem.ownerindex ),
                                         RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        int bodyStyle = 0;

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                bodyStyle = elem.ownerpartdisplaymode + 1;
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    bodyStyle = elem.ownerpartdisplaymode + 1;
            }
        }

        for( size_t i = 0; i + 1 < elem.points.size(); i += 3 )
        {
            if( i + 2 == elem.points.size() )
            {
                // special case: single line
                SCH_SHAPE* line = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
                symbol->AddDrawItem( line, false );

                line->SetUnit( std::max( 0, elem.ownerpartid ) );

                if( bodyStyle > 0 )
                    line->SetBodyStyle( bodyStyle );

                for( size_t j = i; j < elem.points.size() && j < i + 2; j++ )
                {
                    VECTOR2I pos = elem.points.at( j );

                    if( schsym )
                        pos = GetRelativePosition( pos + m_sheetOffset, schsym );

                    line->AddPoint( pos );
                }

                SetLibShapeLine( elem, line, ALTIUM_SCH_RECORD::BEZIER );
            }
            else if( i + 3 == elem.points.size() )
            {
                // TODO: special case of a single line with an extra point?
                // I haven't a clue what this is all about, but the sample document we have in
                // https://gitlab.com/kicad/code/kicad/-/issues/8974 responds best by treating it
                // as another single line special case.
                SCH_SHAPE* line = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
                symbol->AddDrawItem( line, false );

                line->SetUnit( std::max( 0, elem.ownerpartid ) );

                if( bodyStyle > 0 )
                    line->SetBodyStyle( bodyStyle );

                for( size_t j = i; j < elem.points.size() && j < i + 2; j++ )
                {
                    VECTOR2I pos = elem.points.at( j );

                    if( schsym )
                        pos = GetRelativePosition( pos + m_sheetOffset, schsym );

                    line->AddPoint( pos );
                }

                SetLibShapeLine( elem, line, ALTIUM_SCH_RECORD::BEZIER );
            }
            else
            {
                // Bezier always has exactly 4 control points
                SCH_SHAPE* bezier = new SCH_SHAPE( SHAPE_T::BEZIER, LAYER_DEVICE );
                symbol->AddDrawItem( bezier, false );

                bezier->SetUnit( std::max( 0, elem.ownerpartid ) );

                if( bodyStyle > 0 )
                    bezier->SetBodyStyle( bodyStyle );

                for( size_t j = i; j < elem.points.size() && j < i + 4; j++ )
                {
                    VECTOR2I pos = elem.points.at( j );

                    if( schsym )
                        pos = GetRelativePosition( pos + m_sheetOffset, schsym );

                    switch( j - i )
                    {
                    case 0: bezier->SetStart( pos ); break;
                    case 1: bezier->SetBezierC1( pos ); break;
                    case 2: bezier->SetBezierC2( pos ); break;
                    case 3: bezier->SetEnd( pos ); break;
                    default: break; // Can't get here but silence warnings
                    }
                }

                SetLibShapeLine( elem, bezier, ALTIUM_SCH_RECORD::BEZIER );
                bezier->RebuildBezierToSegmentsPointsList( schIUScale.mmToIU( ARC_LOW_DEF_MM ) );
            }
        }
    }
}


void SCH_IO_ALTIUM::ParsePolyline( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol )
{
    ASCH_POLYLINE elem( aProperties );

    if( elem.Points.size() < 2 )
        return;

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* screen = getCurrentScreen();
        wxCHECK( screen, /* void */ );

        for( size_t i = 1; i < elem.Points.size(); i++ )
        {
            SCH_LINE* line = new SCH_LINE;

            line->SetStartPoint( elem.Points[i - 1] + m_sheetOffset );
            line->SetEndPoint( elem.Points[i] + m_sheetOffset );

            line->SetStroke(
                    STROKE_PARAMS( elem.LineWidth, GetPlotDashType( elem.LineStyle ), GetColorFromInt( elem.Color ) ) );

            line->SetFlags( IS_NEW );

            screen->Append( line );
        }
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace( wxString::Format( wxT( "Polyline's owner (%d) not found." ), elem.ownerindex ),
                                         RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        SCH_SHAPE* line = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        symbol->AddDrawItem( line, false );

        line->SetUnit( std::max( 0, elem.ownerpartid ) );

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                line->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    line->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
        }

        for( VECTOR2I point : elem.Points )
        {
            if( schsym )
                point = GetRelativePosition( point + m_sheetOffset, schsym );

            line->AddPoint( point );
        }

        SetLibShapeLine( elem, line, ALTIUM_SCH_RECORD::POLYLINE );
        STROKE_PARAMS stroke = line->GetStroke();
        stroke.SetLineStyle( GetPlotDashType( elem.LineStyle ) );

        line->SetStroke( stroke );
    }
}


void SCH_IO_ALTIUM::ParsePolygon( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol )
{
    ASCH_POLYGON elem( aProperties );

    if( elem.points.empty() )
    {
        m_errorMessages.emplace( _( "Polygon has no vertices." ), RPT_SEVERITY_WARNING );
        return;
    }

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* screen = getCurrentScreen();
        wxCHECK( screen, /* void */ );

        SCH_SHAPE* poly = new SCH_SHAPE( SHAPE_T::POLY );

        for( VECTOR2I& point : elem.points )
            poly->AddPoint( point + m_sheetOffset );
        poly->AddPoint( elem.points.front() + m_sheetOffset );

        SetSchShapeLine( elem, poly );
        SetSchShapeFillAndColor( elem, poly );
        poly->SetFlags( IS_NEW );

        screen->Append( poly );
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace( wxString::Format( wxT( "Polygon's owner (%d) not found." ), elem.ownerindex ),
                                         RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        SCH_SHAPE* line = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );

        symbol->AddDrawItem( line, false );
        line->SetUnit( std::max( 0, elem.ownerpartid ) );

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                line->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    line->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
        }

        for( VECTOR2I point : elem.points )
        {
            if( schsym )
                point = GetRelativePosition( point + m_sheetOffset, schsym );

            line->AddPoint( point );
        }

        VECTOR2I point = elem.points.front();

        if( schsym )
            point = GetRelativePosition( elem.points.front() + m_sheetOffset, schsym );

        line->AddPoint( point );

        SetLibShapeLine( elem, line, ALTIUM_SCH_RECORD::POLYGON );
        SetLibShapeFillAndColor( elem, line, ALTIUM_SCH_RECORD::POLYGON, elem.Color );
    }
}


void SCH_IO_ALTIUM::ParseRoundRectangle( const std::map<wxString, wxString>& aProperties,
                                         std::vector<LIB_SYMBOL*>&           aSymbol )
{
    ASCH_ROUND_RECTANGLE elem( aProperties );

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* screen = getCurrentScreen();
        wxCHECK( screen, /* void */ );

        // TODO: misses rounded edges
        SCH_SHAPE* rect = new SCH_SHAPE( SHAPE_T::RECTANGLE );

        rect->SetPosition( elem.TopRight + m_sheetOffset );
        rect->SetEnd( elem.BottomLeft + m_sheetOffset );
        SetSchShapeLine( elem, rect );
        SetSchShapeFillAndColor( elem, rect );
        rect->SetFlags( IS_NEW );

        screen->Append( rect );
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace(
                        wxString::Format( wxT( "Rounded rectangle's owner (%d) not found." ), elem.ownerindex ),
                        RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        SCH_SHAPE* rect = nullptr;

        int width = std::abs( elem.TopRight.x - elem.BottomLeft.x );
        int height = std::abs( elem.TopRight.y - elem.BottomLeft.y );

        // If it is a circle, make it a circle
        if( std::abs( elem.CornerRadius.x ) >= width / 2 && std::abs( elem.CornerRadius.y ) >= height / 2 )
        {
            rect = new SCH_SHAPE( SHAPE_T::CIRCLE, LAYER_DEVICE );

            VECTOR2I center = ( elem.TopRight + elem.BottomLeft ) / 2;
            int      radius = std::min( width / 2, height / 2 );

            if( schsym )
                center = GetRelativePosition( center + m_sheetOffset, schsym );

            rect->SetPosition( center );
            rect->SetEnd( VECTOR2I( rect->GetPosition().x + radius, rect->GetPosition().y ) );
        }
        else
        {
            rect = new SCH_SHAPE( SHAPE_T::RECTANGLE, LAYER_DEVICE );

            if( !schsym )
            {
                rect->SetPosition( elem.TopRight );
                rect->SetEnd( elem.BottomLeft );
            }
            else
            {
                rect->SetPosition( GetRelativePosition( elem.TopRight + m_sheetOffset, schsym ) );
                rect->SetEnd( GetRelativePosition( elem.BottomLeft + m_sheetOffset, schsym ) );
            }

            rect->Normalize();
        }

        SetLibShapeLine( elem, rect, ALTIUM_SCH_RECORD::ROUND_RECTANGLE );
        SetLibShapeFillAndColor( elem, rect, ALTIUM_SCH_RECORD::ROUND_RECTANGLE, elem.Color );

        symbol->AddDrawItem( rect, false );
        rect->SetUnit( std::max( 0, elem.ownerpartid ) );

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                rect->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    rect->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
        }
    }
}


void SCH_IO_ALTIUM::ParseArc( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol )
{
    ASCH_ARC elem( aProperties );

    int       arc_radius = elem.m_Radius;
    VECTOR2I  center = elem.m_Center;
    EDA_ANGLE startAngle( elem.m_EndAngle, DEGREES_T );
    EDA_ANGLE endAngle( elem.m_StartAngle, DEGREES_T );
    VECTOR2I  startOffset = KiROUND( arc_radius * startAngle.Cos(), -( arc_radius * startAngle.Sin() ) );
    VECTOR2I  endOffset = KiROUND( arc_radius * endAngle.Cos(), -( arc_radius * endAngle.Sin() ) );

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* currentScreen = getCurrentScreen();
        wxCHECK( currentScreen, /* void */ );

        if( elem.m_StartAngle == 0 && ( elem.m_EndAngle == 0 || elem.m_EndAngle == 360 ) )
        {
            SCH_SHAPE* circle = new SCH_SHAPE( SHAPE_T::CIRCLE );

            circle->SetPosition( elem.m_Center + m_sheetOffset );
            circle->SetEnd( circle->GetPosition() + VECTOR2I( arc_radius, 0 ) );

            SetSchShapeLine( elem, circle );
            SetSchShapeFillAndColor( elem, circle );

            currentScreen->Append( circle );
        }
        else
        {
            SCH_SHAPE* arc = new SCH_SHAPE( SHAPE_T::ARC );

            arc->SetCenter( elem.m_Center + m_sheetOffset );
            arc->SetStart( elem.m_Center + startOffset + m_sheetOffset );
            arc->SetEnd( elem.m_Center + endOffset + m_sheetOffset );

            SetSchShapeLine( elem, arc );
            SetSchShapeFillAndColor( elem, arc );

            currentScreen->Append( arc );
        }
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace( wxString::Format( wxT( "Arc's owner (%d) not found." ), elem.ownerindex ),
                                         RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        int bodyStyle = 0;

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                bodyStyle = elem.ownerpartdisplaymode + 1;
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    bodyStyle = elem.ownerpartdisplaymode + 1;
            }
        }

        if( elem.m_StartAngle == 0 && ( elem.m_EndAngle == 0 || elem.m_EndAngle == 360 ) )
        {
            SCH_SHAPE* circle = new SCH_SHAPE( SHAPE_T::CIRCLE, LAYER_DEVICE );
            symbol->AddDrawItem( circle, false );

            circle->SetUnit( std::max( 0, elem.ownerpartid ) );

            if( bodyStyle > 0 )
                circle->SetBodyStyle( bodyStyle );

            if( schsym )
                center = GetRelativePosition( center + m_sheetOffset, schsym );

            circle->SetPosition( center );

            circle->SetEnd( circle->GetPosition() + VECTOR2I( arc_radius, 0 ) );
            SetLibShapeLine( elem, circle, ALTIUM_SCH_RECORD::ARC );
            SetLibShapeFillAndColor( elem, circle, ALTIUM_SCH_RECORD::ARC, elem.Color );
        }
        else
        {
            SCH_SHAPE* arc = new SCH_SHAPE( SHAPE_T::ARC, LAYER_DEVICE );
            symbol->AddDrawItem( arc, false );
            arc->SetUnit( std::max( 0, elem.ownerpartid ) );

            if( bodyStyle > 0 )
                arc->SetBodyStyle( bodyStyle );

            if( schsym )
            {
                center = GetRelativePosition( elem.m_Center + m_sheetOffset, schsym );
                startOffset = GetRelativePosition( elem.m_Center + startOffset + m_sheetOffset, schsym ) - center;
                endOffset = GetRelativePosition( elem.m_Center + endOffset + m_sheetOffset, schsym ) - center;

                // Placed mirrored, the arc runs the other way about its centre, and its ends change places
                const TRANSFORM& placement = schsym->GetTransform();

                if( placement.x1 * placement.y2 - placement.x2 * placement.y1 < 0 )
                    std::swap( startOffset, endOffset );
            }

            arc->SetCenter( center );
            arc->SetStart( center + startOffset );
            arc->SetEnd( center + endOffset );

            SetLibShapeLine( elem, arc, ALTIUM_SCH_RECORD::ARC );
            SetLibShapeFillAndColor( elem, arc, ALTIUM_SCH_RECORD::ARC, elem.Color );
        }
    }
}


void SCH_IO_ALTIUM::ParseEllipticalArc( const std::map<wxString, wxString>& aProperties,
                                        std::vector<LIB_SYMBOL*>&           aSymbol )
{
    ASCH_ARC elem( aProperties );

    if( elem.m_Radius == elem.m_SecondaryRadius && elem.m_StartAngle == 0
        && ( elem.m_EndAngle == 0 || elem.m_EndAngle == 360 ) )
    {
        ParseCircle( aProperties, aSymbol );
        return;
    }

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* currentScreen = getCurrentScreen();
        wxCHECK( currentScreen, /* void */ );

        ELLIPSE<int> ellipse( elem.m_Center + m_sheetOffset, elem.m_Radius, KiROUND( elem.m_SecondaryRadius ), ANGLE_0,
                              EDA_ANGLE( elem.m_StartAngle, DEGREES_T ), EDA_ANGLE( elem.m_EndAngle, DEGREES_T ) );
        std::vector<BEZIER<int>> beziers;

        TransformEllipseToBeziers( ellipse, beziers );

        for( const BEZIER<int>& bezier : beziers )
        {
            SCH_SHAPE* schbezier = new SCH_SHAPE( SHAPE_T::BEZIER );
            schbezier->SetStart( bezier.Start );
            schbezier->SetBezierC1( bezier.C1 );
            schbezier->SetBezierC2( bezier.C2 );
            schbezier->SetEnd( bezier.End );
            schbezier->SetStroke( STROKE_PARAMS( elem.LineWidth, LINE_STYLE::SOLID ) );
            schbezier->RebuildBezierToSegmentsPointsList( schIUScale.mmToIU( ARC_LOW_DEF_MM ) );

            currentScreen->Append( schbezier );
        }
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace(
                        wxString::Format( wxT( "Elliptical Arc's owner (%d) not found." ), elem.ownerindex ),
                        RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        int bodyStyle = 0;

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                bodyStyle = elem.ownerpartdisplaymode + 1;
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    bodyStyle = elem.ownerpartdisplaymode + 1;
            }
        }

        ELLIPSE<int> ellipse( elem.m_Center, elem.m_Radius, KiROUND( elem.m_SecondaryRadius ), ANGLE_0,
                              EDA_ANGLE( elem.m_StartAngle, DEGREES_T ), EDA_ANGLE( elem.m_EndAngle, DEGREES_T ) );
        std::vector<BEZIER<int>> beziers;

        TransformEllipseToBeziers( ellipse, beziers );

        for( const BEZIER<int>& bezier : beziers )
        {
            SCH_SHAPE* schbezier = new SCH_SHAPE( SHAPE_T::BEZIER, LAYER_DEVICE );
            symbol->AddDrawItem( schbezier, false );

            schbezier->SetUnit( std::max( 0, elem.ownerpartid ) );

            if( bodyStyle > 0 )
                schbezier->SetBodyStyle( bodyStyle );

            if( schsym )
            {
                schbezier->SetStart( GetRelativePosition( bezier.Start + m_sheetOffset, schsym ) );
                schbezier->SetBezierC1( GetRelativePosition( bezier.C1 + m_sheetOffset, schsym ) );
                schbezier->SetBezierC2( GetRelativePosition( bezier.C2 + m_sheetOffset, schsym ) );
                schbezier->SetEnd( GetRelativePosition( bezier.End + m_sheetOffset, schsym ) );
            }
            else
            {
                schbezier->SetStart( bezier.Start );
                schbezier->SetBezierC1( bezier.C1 );
                schbezier->SetBezierC2( bezier.C2 );
                schbezier->SetEnd( bezier.End );
            }

            SetLibShapeLine( elem, schbezier, ALTIUM_SCH_RECORD::ELLIPTICAL_ARC );
            schbezier->RebuildBezierToSegmentsPointsList( schIUScale.mmToIU( ARC_LOW_DEF_MM ) );
        }
    }
}


void SCH_IO_ALTIUM::ParsePieChart( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol )
{
    ParseArc( aProperties, aSymbol );

    ASCH_PIECHART elem( aProperties );

    int       arc_radius = elem.m_Radius;
    VECTOR2I  center = elem.m_Center;
    EDA_ANGLE startAngle( elem.m_EndAngle, DEGREES_T );
    EDA_ANGLE endAngle( elem.m_StartAngle, DEGREES_T );
    VECTOR2I  startOffset = KiROUND( arc_radius * startAngle.Cos(), -( arc_radius * startAngle.Sin() ) );
    VECTOR2I  endOffset = KiROUND( arc_radius * endAngle.Cos(), -( arc_radius * endAngle.Sin() ) );

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* screen = getCurrentScreen();
        wxCHECK( screen, /* void */ );

        // close polygon
        SCH_LINE* line = new SCH_LINE( center + m_sheetOffset, SCH_LAYER_ID::LAYER_NOTES );
        line->SetEndPoint( center + startOffset + m_sheetOffset );
        line->SetStroke( STROKE_PARAMS( elem.LineWidth, LINE_STYLE::SOLID ) );

        line->SetFlags( IS_NEW );
        screen->Append( line );

        line = new SCH_LINE( center + m_sheetOffset, SCH_LAYER_ID::LAYER_NOTES );
        line->SetEndPoint( center + endOffset + m_sheetOffset );
        line->SetStroke( STROKE_PARAMS( elem.LineWidth, LINE_STYLE::SOLID ) );

        line->SetFlags( IS_NEW );
        screen->Append( line );
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace( wxString::Format( wxT( "Piechart's owner (%d) not found." ), elem.ownerindex ),
                                         RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        SCH_SHAPE* line = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        symbol->AddDrawItem( line, false );

        line->SetUnit( std::max( 0, elem.ownerpartid ) );

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                line->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    line->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
        }

        if( !schsym )
        {
            line->AddPoint( center + startOffset );
            line->AddPoint( center );
            line->AddPoint( center + endOffset );
        }
        else
        {
            line->AddPoint( GetRelativePosition( center + startOffset + m_sheetOffset, schsym ) );
            line->AddPoint( GetRelativePosition( center + m_sheetOffset, schsym ) );
            line->AddPoint( GetRelativePosition( center + endOffset + m_sheetOffset, schsym ) );
        }

        SetLibShapeLine( elem, line, ALTIUM_SCH_RECORD::LINE );
    }
}


void SCH_IO_ALTIUM::ParseEllipse( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol )
{
    ASCH_ELLIPSE elem( aProperties );

    if( elem.Radius == elem.SecondaryRadius )
    {
        ParseCircle( aProperties, aSymbol );
        return;
    }

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* screen = getCurrentScreen();
        wxCHECK( screen, /* void */ );

        COLOR4D fillColor = GetColorFromInt( elem.AreaColor );

        if( elem.IsTransparent )
            fillColor = fillColor.WithAlpha( 0.5 );

        FILL_T fillMode = elem.IsSolid ? FILL_T::FILLED_WITH_COLOR : FILL_T::NO_FILL;

        ELLIPSE<int> ellipse( elem.Center + m_sheetOffset, elem.Radius, KiROUND( elem.SecondaryRadius ), ANGLE_0 );

        std::vector<BEZIER<int>> beziers;
        std::vector<VECTOR2I>    polyPoints;

        TransformEllipseToBeziers( ellipse, beziers );

        for( const BEZIER<int>& bezier : beziers )
        {
            SCH_SHAPE* schbezier = new SCH_SHAPE( SHAPE_T::BEZIER );
            schbezier->SetStart( bezier.Start );
            schbezier->SetBezierC1( bezier.C1 );
            schbezier->SetBezierC2( bezier.C2 );
            schbezier->SetEnd( bezier.End );
            schbezier->SetStroke( STROKE_PARAMS( elem.LineWidth, LINE_STYLE::SOLID ) );
            schbezier->SetFillColor( fillColor );
            schbezier->SetFillMode( fillMode );

            schbezier->RebuildBezierToSegmentsPointsList( schIUScale.mmToIU( ARC_LOW_DEF_MM ) );
            screen->Append( schbezier );

            polyPoints.push_back( bezier.Start );
        }

        if( fillMode != FILL_T::NO_FILL )
        {
            SCH_SHAPE* schpoly = new SCH_SHAPE( SHAPE_T::POLY );
            schpoly->SetFillColor( fillColor );
            schpoly->SetFillMode( fillMode );
            schpoly->SetWidth( -1 );

            for( const VECTOR2I& point : polyPoints )
                schpoly->AddPoint( point );

            schpoly->AddPoint( polyPoints[0] );

            screen->Append( schpoly );
        }
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace( wxString::Format( wxT( "Ellipse's owner (%d) not found." ), elem.ownerindex ),
                                         RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        int bodyStyle = 0;

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                bodyStyle = elem.ownerpartdisplaymode + 1;
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    bodyStyle = elem.ownerpartdisplaymode + 1;
            }
        }

        ELLIPSE<int> ellipse( elem.Center, elem.Radius, KiROUND( elem.SecondaryRadius ), ANGLE_0 );

        std::vector<BEZIER<int>> beziers;
        std::vector<VECTOR2I>    polyPoints;

        TransformEllipseToBeziers( ellipse, beziers );

        for( const BEZIER<int>& bezier : beziers )
        {
            SCH_SHAPE* libbezier = new SCH_SHAPE( SHAPE_T::BEZIER, LAYER_DEVICE );
            symbol->AddDrawItem( libbezier, false );
            libbezier->SetUnit( std::max( 0, elem.ownerpartid ) );

            if( bodyStyle > 0 )
                libbezier->SetBodyStyle( bodyStyle );

            if( !schsym )
            {
                libbezier->SetStart( bezier.Start );
                libbezier->SetBezierC1( bezier.C1 );
                libbezier->SetBezierC2( bezier.C2 );
                libbezier->SetEnd( bezier.End );
            }
            else
            {
                libbezier->SetStart( GetRelativePosition( bezier.Start + m_sheetOffset, schsym ) );
                libbezier->SetBezierC1( GetRelativePosition( bezier.C1 + m_sheetOffset, schsym ) );
                libbezier->SetBezierC2( GetRelativePosition( bezier.C2 + m_sheetOffset, schsym ) );
                libbezier->SetEnd( GetRelativePosition( bezier.End + m_sheetOffset, schsym ) );
            }

            SetLibShapeLine( elem, libbezier, ALTIUM_SCH_RECORD::ELLIPSE );
            SetLibShapeFillAndColor( elem, libbezier, ALTIUM_SCH_RECORD::ELLIPSE, elem.Color );
            libbezier->RebuildBezierToSegmentsPointsList( schIUScale.mmToIU( ARC_LOW_DEF_MM ) );

            polyPoints.push_back( libbezier->GetStart() );
        }

        // A series of beziers won't fill the center, so if this is meant to be fully filled,
        // Add a polygon to fill the center
        if( elem.IsSolid )
        {
            SCH_SHAPE* libline = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            symbol->AddDrawItem( libline, false );
            libline->SetUnit( std::max( 0, elem.ownerpartid ) );

            if( bodyStyle > 0 )
                libline->SetBodyStyle( bodyStyle );

            for( const VECTOR2I& point : polyPoints )
                libline->AddPoint( point );

            libline->AddPoint( polyPoints[0] );

            libline->SetWidth( -1 );
            SetLibShapeFillAndColor( elem, libline, ALTIUM_SCH_RECORD::ELLIPSE, elem.Color );
        }
    }
}


void SCH_IO_ALTIUM::ParseCircle( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol )
{
    ASCH_ELLIPSE elem( aProperties );

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* screen = getCurrentScreen();
        wxCHECK( screen, /* void */ );

        SCH_SHAPE* circle = new SCH_SHAPE( SHAPE_T::CIRCLE );

        circle->SetPosition( elem.Center + m_sheetOffset );
        circle->SetEnd( circle->GetPosition() + VECTOR2I( elem.Radius, 0 ) );
        circle->SetStroke( STROKE_PARAMS( 1, LINE_STYLE::SOLID ) );

        circle->SetFillColor( GetColorFromInt( elem.AreaColor ) );

        if( elem.IsSolid )
            circle->SetFillMode( FILL_T::FILLED_WITH_COLOR );
        else
            circle->SetFilled( false );

        screen->Append( circle );
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace( wxString::Format( wxT( "Ellipse's owner (%d) not found." ), elem.ownerindex ),
                                         RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        VECTOR2I   center = elem.Center;
        SCH_SHAPE* circle = new SCH_SHAPE( SHAPE_T::CIRCLE, LAYER_DEVICE );
        symbol->AddDrawItem( circle, false );

        circle->SetUnit( std::max( 0, elem.ownerpartid ) );

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                circle->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    circle->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
        }

        if( schsym )
            center = GetRelativePosition( center + m_sheetOffset, schsym );

        circle->SetPosition( center );
        circle->SetEnd( circle->GetPosition() + VECTOR2I( elem.Radius, 0 ) );

        SetLibShapeLine( elem, circle, ALTIUM_SCH_RECORD::ELLIPSE );
        SetLibShapeFillAndColor( elem, circle, ALTIUM_SCH_RECORD::ELLIPSE, elem.Color );
    }
}


void SCH_IO_ALTIUM::ParseLine( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol )
{
    ASCH_LINE elem( aProperties );

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* screen = getCurrentScreen();
        wxCHECK( screen, /* void */ );

        // close polygon
        SCH_LINE* line = new SCH_LINE( elem.point1 + m_sheetOffset, SCH_LAYER_ID::LAYER_NOTES );
        line->SetEndPoint( elem.point2 + m_sheetOffset );
        line->SetStroke(
                STROKE_PARAMS( elem.LineWidth, GetPlotDashType( elem.LineStyle ), GetColorFromInt( elem.Color ) ) );

        line->SetFlags( IS_NEW );
        screen->Append( line );
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace( wxString::Format( wxT( "Line's owner (%d) not found." ), elem.ownerindex ),
                                         RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        SCH_SHAPE* line = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        symbol->AddDrawItem( line, false );

        line->SetUnit( std::max( 0, elem.ownerpartid ) );

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                line->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    line->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
        }

        if( !schsym )
        {
            line->AddPoint( elem.point1 );
            line->AddPoint( elem.point2 );
        }
        else
        {
            line->AddPoint( GetRelativePosition( elem.point1 + m_sheetOffset, schsym ) );
            line->AddPoint( GetRelativePosition( elem.point2 + m_sheetOffset, schsym ) );
        }

        SetLibShapeLine( elem, line, ALTIUM_SCH_RECORD::LINE );
        line->SetLineStyle( GetPlotDashType( elem.LineStyle ) );
    }
}


void SCH_IO_ALTIUM::ParseSignalHarness( const std::map<wxString, wxString>& aProperties )
{
    ASCH_SIGNAL_HARNESS elem( aProperties );

    if( ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* screen = getCurrentScreen();
        wxCHECK( screen, /* void */ );

        for( size_t ii = 0; ii + 1 < elem.points.size(); ii++ )
        {
            SCH_LINE* line = new SCH_LINE( elem.points[ii] + m_sheetOffset, SCH_LAYER_ID::LAYER_BUS );
            line->SetEndPoint( elem.points[ii + 1] + m_sheetOffset );
            line->SetStroke( STROKE_PARAMS( elem.lineWidth, LINE_STYLE::SOLID, GetColorFromInt( elem.color ) ) );

            line->SetFlags( IS_NEW );
            screen->Append( line );
            m_signalHarnessLines.push_back( line );
        }
    }
    else
    {
        // No clue if this situation can ever exist
        m_errorMessages.emplace( wxT( "Signal harness, belonging to the part is not currently supported." ),
                                 RPT_SEVERITY_DEBUG );
    }
}


void SCH_IO_ALTIUM::ParseHarnessConnector( int aIndex, const std::map<wxString, wxString>& aProperties )
{
    ASCH_HARNESS_CONNECTOR elem( aProperties );

    if( ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        m_harnessEntryParent = aIndex + m_harnessOwnerIndexOffset;
        auto [it, _] = m_altiumHarnesses.insert( { m_harnessEntryParent, HARNESS() } );

        HARNESS&               harness = it->second;
        HARNESS::HARNESS_PORT& port = harness.m_entry;
        harness.m_location = elem.m_location + m_sheetOffset;
        harness.m_size = elem.m_size;

        VECTOR2I pos = elem.m_location + m_sheetOffset;
        VECTOR2I size = elem.m_size;

        switch( elem.m_harnessConnectorSide )
        {
        default:
        case ASCH_SHEET_ENTRY_SIDE::LEFT: port.m_location = { pos.x, pos.y + elem.m_primaryConnectionPosition }; break;
        case ASCH_SHEET_ENTRY_SIDE::RIGHT:
            port.m_location = { pos.x + size.x, pos.y + elem.m_primaryConnectionPosition };
            break;
        case ASCH_SHEET_ENTRY_SIDE::TOP: port.m_location = { pos.x + elem.m_primaryConnectionPosition, pos.y }; break;
        case ASCH_SHEET_ENTRY_SIDE::BOTTOM:
            port.m_location = { pos.x + elem.m_primaryConnectionPosition, pos.y + size.y };
            break;
        }
    }
    else
    {
        // I have no clue if this situation can ever exist
        m_errorMessages.emplace( wxT( "Harness connector, belonging to the part is not currently supported." ),
                                 RPT_SEVERITY_DEBUG );
    }
}


void SCH_IO_ALTIUM::ParseHarnessEntry( const std::map<wxString, wxString>& aProperties )
{
    ASCH_HARNESS_ENTRY elem( aProperties );

    auto harnessIt = m_altiumHarnesses.find( m_harnessEntryParent );

    if( harnessIt == m_altiumHarnesses.end() )
    {
        m_errorMessages.emplace( wxString::Format( wxT( "Harness entry's parent (%d) not found." ),
                                                   SCH_IO_ALTIUM::m_harnessEntryParent ),
                                 RPT_SEVERITY_DEBUG );
        return;
    }

    HARNESS&              harness = harnessIt->second;
    HARNESS::HARNESS_PORT port;
    port.m_name = elem.Name;
    port.m_harnessConnectorSide = elem.Side;
    port.m_primaryConnectionPosition = 0;

    VECTOR2I pos = harness.m_location;
    VECTOR2I size = harness.m_size;
    int      quadrant = 1;

    switch( elem.Side )
    {
    default:
    case ASCH_SHEET_ENTRY_SIDE::LEFT: port.m_location = { pos.x, pos.y + elem.DistanceFromTop }; break;
    case ASCH_SHEET_ENTRY_SIDE::RIGHT:
        quadrant = 4;
        port.m_location = { pos.x + size.x, pos.y + elem.DistanceFromTop };
        break;
    case ASCH_SHEET_ENTRY_SIDE::TOP: port.m_location = { pos.x + elem.DistanceFromTop, pos.y }; break;
    case ASCH_SHEET_ENTRY_SIDE::BOTTOM:
        quadrant = 2;
        port.m_location = { pos.x + elem.DistanceFromTop, pos.y + size.y };
        break;
    }


    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    SCH_BUS_WIRE_ENTRY* entry = new SCH_BUS_WIRE_ENTRY( port.m_location, quadrant );
    port.m_entryLocation = entry->GetPosition() + entry->GetSize();
    entry->SetFlags( IS_NEW );
    screen->Append( entry );
    harness.m_ports.emplace_back( port );
}


void SCH_IO_ALTIUM::ParseHarnessType( const std::map<wxString, wxString>& aProperties )
{
    ASCH_HARNESS_TYPE elem( aProperties );

    auto harnessIt = m_altiumHarnesses.find( m_harnessEntryParent );

    if( harnessIt == m_altiumHarnesses.end() )
    {
        m_errorMessages.emplace(
                wxString::Format( wxT( "Harness type's parent (%d) not found." ), SCH_IO_ALTIUM::m_harnessEntryParent ),
                RPT_SEVERITY_DEBUG );
        return;
    }

    // TODO: fill in replacements from variant, sheet and project
    static const std::map<wxString, wxString> variableMap = {};

    wxString kicadText = AltiumSchSpecialStringsToKiCadVariables( elem.Text, variableMap );

    HARNESS& harness = harnessIt->second;
    harness.m_name = kicadText;
}


void SCH_IO_ALTIUM::ParseRectangle( const std::map<wxString, wxString>& aProperties, std::vector<LIB_SYMBOL*>& aSymbol )
{
    ASCH_RECTANGLE elem( aProperties );

    VECTOR2I sheetTopRight = elem.TopRight + m_sheetOffset;
    VECTOR2I sheetBottomLeft = elem.BottomLeft + m_sheetOffset;

    if( aSymbol.empty() && ShouldPutItemOnSheet( elem.ownerindex ) )
    {
        SCH_SCREEN* screen = getCurrentScreen();
        wxCHECK( screen, /* void */ );

        SCH_SHAPE* rect = new SCH_SHAPE( SHAPE_T::RECTANGLE );

        rect->SetPosition( sheetTopRight );
        rect->SetEnd( sheetBottomLeft );
        SetSchShapeLine( elem, rect );
        SetSchShapeFillAndColor( elem, rect );
        rect->SetFlags( IS_NEW );

        screen->Append( rect );
    }
    else
    {
        LIB_SYMBOL* symbol = aSymbol.empty() ? nullptr : aSymbol[0];
        SCH_SYMBOL* schsym = nullptr;

        if( !symbol )
        {
            const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

            if( libSymbolIt == m_libSymbols.end() )
            {
                // TODO: e.g. can depend on Template (RECORD=39
                m_errorMessages.emplace(
                        wxString::Format( wxT( "Rectangle's owner (%d) not found." ), elem.ownerindex ),
                        RPT_SEVERITY_DEBUG );
                return;
            }

            symbol = libSymbolIt->second;
            schsym = m_symbols.at( libSymbolIt->first );
        }

        SCH_SHAPE* rect = new SCH_SHAPE( SHAPE_T::RECTANGLE, LAYER_DEVICE );
        symbol->AddDrawItem( rect, false );

        rect->SetUnit( std::max( 0, elem.ownerpartid ) );

        if( symbol->GetBodyStyleCount() > 1 )
        {
            if( !aSymbol.empty() )
            {
                rect->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
            else
            {
                const auto& compIt = m_altiumComponents.find( elem.ownerindex );

                if( compIt != m_altiumComponents.end() && compIt->second.displaymodecount > 1 )
                    rect->SetBodyStyle( elem.ownerpartdisplaymode + 1 );
            }
        }

        if( !schsym )
        {
            rect->SetPosition( sheetTopRight );
            rect->SetEnd( sheetBottomLeft );
        }
        else
        {
            rect->SetPosition( GetRelativePosition( sheetTopRight, schsym ) );
            rect->SetEnd( GetRelativePosition( sheetBottomLeft, schsym ) );
        }

        SetLibShapeLine( elem, rect, ALTIUM_SCH_RECORD::RECTANGLE );
        SetLibShapeFillAndColor( elem, rect, ALTIUM_SCH_RECORD::RECTANGLE, elem.Color );
    }
}


void SCH_IO_ALTIUM::ParseSheetSymbol( int aIndex, const std::map<wxString, wxString>& aProperties )
{
    ASCH_SHEET_SYMBOL elem( aProperties );

    SCH_SHEET* sheet = new SCH_SHEET( getCurrentSheet(), elem.location + m_sheetOffset, elem.size );

    sheet->SetBorderColor( GetColorFromInt( elem.color ) );

    if( elem.isSolid )
        sheet->SetBackgroundColor( GetColorFromInt( elem.areacolor ) );

    sheet->SetFlags( IS_NEW );

    // as for a symbol: before anything refers to the sheet by its KIID
    if( IsAltiumId( elem.uniqueid ) && m_usedAltiumIds.insert( elem.uniqueid ).second )
        const_cast<KIID&>( sheet->m_Uuid ) = AltiumIdToKiid( elem.uniqueid );

    if( !elem.uniqueid.IsEmpty() )
        m_altiumSheetToUid[sheet] = elem.uniqueid;

    SCH_SCREEN* currentScreen = getCurrentScreen();
    wxCHECK( currentScreen, /* void */ );
    currentScreen->Append( sheet );

    SCH_SHEET_PATH sheetpath = m_sheetPath;
    sheetpath.push_back( sheet );

    // We'll update later if we find a pageNumber record for it.
    sheetpath.SetPageNumber( "#" );

    SCH_SCREEN* rootScreen = m_rootSheet->GetScreen();
    wxCHECK( rootScreen, /* void */ );

    SCH_SHEET_INSTANCE sheetInstance;

    sheetInstance.m_Path = sheetpath.Path();
    sheetInstance.m_PageNumber = wxT( "#" );

    rootScreen->m_sheetInstances.emplace_back( sheetInstance );
    m_sheets.insert( { aIndex, sheet } );
}


void SCH_IO_ALTIUM::ParseSheetEntry( const std::map<wxString, wxString>& aProperties )
{
    ASCH_SHEET_ENTRY elem( aProperties );

    const auto& sheetIt = m_sheets.find( elem.ownerindex );

    if( sheetIt == m_sheets.end() )
    {
        m_errorMessages.emplace( wxString::Format( wxT( "Sheet entry's owner (%d) not found." ), elem.ownerindex ),
                                 RPT_SEVERITY_DEBUG );
        return;
    }

    SCH_SHEET_PIN* sheetPin = new SCH_SHEET_PIN( sheetIt->second );
    sheetIt->second->AddPin( sheetPin );

    wxString pinName = elem.name;

    if( !elem.harnessType.IsEmpty() )
        pinName += wxT( "{" ) + elem.harnessType + wxT( "}" );

    sheetPin->SetText( pinName );
    sheetPin->SetShape( LABEL_FLAG_SHAPE::L_UNSPECIFIED );
    SetTextFont( sheetPin, elem.fontId );
    sheetPin->SetTextColor( GetColorFromInt( elem.textColor ) );
    //sheetPin->SetSpinStyle( getSpinStyle( term.OrientAngle, false ) );
    //sheetPin->SetPosition( getKiCadPoint( term.Position ) );

    VECTOR2I pos = sheetIt->second->GetPosition();
    VECTOR2I size = sheetIt->second->GetSize();

    switch( elem.side )
    {
    default:
    case ASCH_SHEET_ENTRY_SIDE::LEFT:
        sheetPin->SetPosition( { pos.x, pos.y + elem.distanceFromTop } );
        sheetPin->SetSpinStyle( SPIN_STYLE::LEFT );
        sheetPin->SetSide( SHEET_SIDE::LEFT );
        break;

    case ASCH_SHEET_ENTRY_SIDE::RIGHT:
        sheetPin->SetPosition( { pos.x + size.x, pos.y + elem.distanceFromTop } );
        sheetPin->SetSpinStyle( SPIN_STYLE::RIGHT );
        sheetPin->SetSide( SHEET_SIDE::RIGHT );
        break;

    case ASCH_SHEET_ENTRY_SIDE::TOP:
        sheetPin->SetPosition( { pos.x + elem.distanceFromTop, pos.y } );
        sheetPin->SetSpinStyle( SPIN_STYLE::UP );
        sheetPin->SetSide( SHEET_SIDE::TOP );
        break;

    case ASCH_SHEET_ENTRY_SIDE::BOTTOM:
        sheetPin->SetPosition( { pos.x + elem.distanceFromTop, pos.y + size.y } );
        sheetPin->SetSpinStyle( SPIN_STYLE::BOTTOM );
        sheetPin->SetSide( SHEET_SIDE::BOTTOM );
        break;
    }

    switch( elem.iotype )
    {
    default:
    case ASCH_PORT_IOTYPE::UNSPECIFIED: sheetPin->SetShape( LABEL_FLAG_SHAPE::L_UNSPECIFIED ); break;

    case ASCH_PORT_IOTYPE::OUTPUT: sheetPin->SetShape( LABEL_FLAG_SHAPE::L_OUTPUT ); break;

    case ASCH_PORT_IOTYPE::IO_INPUT: sheetPin->SetShape( LABEL_FLAG_SHAPE::L_INPUT ); break;

    case ASCH_PORT_IOTYPE::BIDI: sheetPin->SetShape( LABEL_FLAG_SHAPE::L_BIDI ); break;
    }
}


VECTOR2I HelperGeneratePowerPortGraphics( LIB_SYMBOL* aKsymbol, ASCH_POWER_PORT_STYLE aStyle, REPORTER* aReporter )
{
    if( aStyle == ASCH_POWER_PORT_STYLE::CIRCLE || aStyle == ASCH_POWER_PORT_STYLE::ARROW )
    {
        SCH_SHAPE* line1 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line1->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line1->AddPoint( { 0, 0 } );
        line1->AddPoint( { 0, schIUScale.MilsToIU( 50 ) } );
        aKsymbol->AddDrawItem( line1, false );

        if( aStyle == ASCH_POWER_PORT_STYLE::CIRCLE )
        {
            SCH_SHAPE* circle = new SCH_SHAPE( SHAPE_T::CIRCLE, LAYER_DEVICE );
            circle->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 5 ), LINE_STYLE::SOLID ) );
            circle->SetPosition( { schIUScale.MilsToIU( 0 ), schIUScale.MilsToIU( 75 ) } );
            circle->SetEnd( circle->GetPosition() + VECTOR2I( schIUScale.MilsToIU( 25 ), 0 ) );
            aKsymbol->AddDrawItem( circle, false );
        }
        else
        {
            SCH_SHAPE* line2 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            line2->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
            line2->AddPoint( { schIUScale.MilsToIU( -25 ), schIUScale.MilsToIU( 50 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( 25 ), schIUScale.MilsToIU( 50 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( 0 ), schIUScale.MilsToIU( 100 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( -25 ), schIUScale.MilsToIU( 50 ) } );
            aKsymbol->AddDrawItem( line2, false );
        }

        return { 0, schIUScale.MilsToIU( 150 ) };
    }
    else if( aStyle == ASCH_POWER_PORT_STYLE::WAVE )
    {
        SCH_SHAPE* line = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line->AddPoint( { 0, 0 } );
        line->AddPoint( { 0, schIUScale.MilsToIU( 72 ) } );
        aKsymbol->AddDrawItem( line, false );

        SCH_SHAPE* bezier = new SCH_SHAPE( SHAPE_T::BEZIER, LAYER_DEVICE );
        bezier->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 5 ), LINE_STYLE::SOLID ) );
        bezier->SetStart( { schIUScale.MilsToIU( 30 ), schIUScale.MilsToIU( 50 ) } );
        bezier->SetBezierC1( { schIUScale.MilsToIU( 30 ), schIUScale.MilsToIU( 87 ) } );
        bezier->SetBezierC2( { schIUScale.MilsToIU( -30 ), schIUScale.MilsToIU( 63 ) } );
        bezier->SetEnd( { schIUScale.MilsToIU( -30 ), schIUScale.MilsToIU( 100 ) } );
        aKsymbol->AddDrawItem( bezier, false );

        return { 0, schIUScale.MilsToIU( 150 ) };
    }
    else if( aStyle == ASCH_POWER_PORT_STYLE::POWER_GROUND || aStyle == ASCH_POWER_PORT_STYLE::SIGNAL_GROUND
             || aStyle == ASCH_POWER_PORT_STYLE::EARTH || aStyle == ASCH_POWER_PORT_STYLE::GOST_ARROW )
    {
        SCH_SHAPE* line1 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line1->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line1->AddPoint( { 0, 0 } );
        line1->AddPoint( { 0, schIUScale.MilsToIU( 100 ) } );
        aKsymbol->AddDrawItem( line1, false );

        if( aStyle == ASCH_POWER_PORT_STYLE::POWER_GROUND )
        {
            SCH_SHAPE* line2 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            line2->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
            line2->AddPoint( { schIUScale.MilsToIU( -100 ), schIUScale.MilsToIU( 100 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( 100 ), schIUScale.MilsToIU( 100 ) } );
            aKsymbol->AddDrawItem( line2, false );

            SCH_SHAPE* line3 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            line3->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
            line3->AddPoint( { schIUScale.MilsToIU( -70 ), schIUScale.MilsToIU( 130 ) } );
            line3->AddPoint( { schIUScale.MilsToIU( 70 ), schIUScale.MilsToIU( 130 ) } );
            aKsymbol->AddDrawItem( line3, false );

            SCH_SHAPE* line4 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            line4->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
            line4->AddPoint( { schIUScale.MilsToIU( -40 ), schIUScale.MilsToIU( 160 ) } );
            line4->AddPoint( { schIUScale.MilsToIU( 40 ), schIUScale.MilsToIU( 160 ) } );
            aKsymbol->AddDrawItem( line4, false );

            SCH_SHAPE* line5 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            line5->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
            line5->AddPoint( { schIUScale.MilsToIU( -10 ), schIUScale.MilsToIU( 190 ) } );
            line5->AddPoint( { schIUScale.MilsToIU( 10 ), schIUScale.MilsToIU( 190 ) } );
            aKsymbol->AddDrawItem( line5, false );
        }
        else if( aStyle == ASCH_POWER_PORT_STYLE::SIGNAL_GROUND )
        {
            SCH_SHAPE* line2 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            line2->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
            line2->AddPoint( { schIUScale.MilsToIU( -100 ), schIUScale.MilsToIU( 100 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( 100 ), schIUScale.MilsToIU( 100 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( 0 ), schIUScale.MilsToIU( 200 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( -100 ), schIUScale.MilsToIU( 100 ) } );
            aKsymbol->AddDrawItem( line2, false );
        }
        else if( aStyle == ASCH_POWER_PORT_STYLE::EARTH )
        {
            SCH_SHAPE* line2 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            line2->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
            line2->AddPoint( { schIUScale.MilsToIU( -150 ), schIUScale.MilsToIU( 200 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( -100 ), schIUScale.MilsToIU( 100 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( 100 ), schIUScale.MilsToIU( 100 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( 50 ), schIUScale.MilsToIU( 200 ) } );
            aKsymbol->AddDrawItem( line2, false );

            SCH_SHAPE* line3 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            line3->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
            line3->AddPoint( { schIUScale.MilsToIU( 0 ), schIUScale.MilsToIU( 100 ) } );
            line3->AddPoint( { schIUScale.MilsToIU( -50 ), schIUScale.MilsToIU( 200 ) } );
            aKsymbol->AddDrawItem( line3, false );
        }
        else // ASCH_POWER_PORT_STYLE::GOST_ARROW
        {
            SCH_SHAPE* line2 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            line2->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
            line2->AddPoint( { schIUScale.MilsToIU( -25 ), schIUScale.MilsToIU( 50 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( 0 ), schIUScale.MilsToIU( 100 ) } );
            line2->AddPoint( { schIUScale.MilsToIU( 25 ), schIUScale.MilsToIU( 50 ) } );
            aKsymbol->AddDrawItem( line2, false );

            return { 0, schIUScale.MilsToIU( 150 ) }; // special case
        }

        return { 0, schIUScale.MilsToIU( 250 ) };
    }
    else if( aStyle == ASCH_POWER_PORT_STYLE::GOST_POWER_GROUND || aStyle == ASCH_POWER_PORT_STYLE::GOST_EARTH )
    {
        SCH_SHAPE* line1 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line1->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line1->AddPoint( { 0, 0 } );
        line1->AddPoint( { 0, schIUScale.MilsToIU( 160 ) } );
        aKsymbol->AddDrawItem( line1, false );

        SCH_SHAPE* line2 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line2->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line2->AddPoint( { schIUScale.MilsToIU( -100 ), schIUScale.MilsToIU( 160 ) } );
        line2->AddPoint( { schIUScale.MilsToIU( 100 ), schIUScale.MilsToIU( 160 ) } );
        aKsymbol->AddDrawItem( line2, false );

        SCH_SHAPE* line3 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line3->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line3->AddPoint( { schIUScale.MilsToIU( -60 ), schIUScale.MilsToIU( 200 ) } );
        line3->AddPoint( { schIUScale.MilsToIU( 60 ), schIUScale.MilsToIU( 200 ) } );
        aKsymbol->AddDrawItem( line3, false );

        SCH_SHAPE* line4 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line4->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line4->AddPoint( { schIUScale.MilsToIU( -20 ), schIUScale.MilsToIU( 240 ) } );
        line4->AddPoint( { schIUScale.MilsToIU( 20 ), schIUScale.MilsToIU( 240 ) } );
        aKsymbol->AddDrawItem( line4, false );

        if( aStyle == ASCH_POWER_PORT_STYLE::GOST_POWER_GROUND )
            return { 0, schIUScale.MilsToIU( -300 ) };

        SCH_SHAPE* circle = new SCH_SHAPE( SHAPE_T::CIRCLE, LAYER_DEVICE );
        circle->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        circle->SetPosition( { schIUScale.MilsToIU( 0 ), schIUScale.MilsToIU( 160 ) } );
        circle->SetEnd( circle->GetPosition() + VECTOR2I( schIUScale.MilsToIU( 120 ), 0 ) );
        aKsymbol->AddDrawItem( circle, false );

        return { 0, schIUScale.MilsToIU( 350 ) };
    }
    else if( aStyle == ASCH_POWER_PORT_STYLE::GOST_BAR )
    {
        SCH_SHAPE* line1 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line1->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line1->AddPoint( { 0, 0 } );
        line1->AddPoint( { 0, schIUScale.MilsToIU( 200 ) } );
        aKsymbol->AddDrawItem( line1, false );

        SCH_SHAPE* line2 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line2->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line2->AddPoint( { schIUScale.MilsToIU( -100 ), schIUScale.MilsToIU( 200 ) } );
        line2->AddPoint( { schIUScale.MilsToIU( 100 ), schIUScale.MilsToIU( 200 ) } );
        aKsymbol->AddDrawItem( line2, false );

        return { 0, schIUScale.MilsToIU( 250 ) };
    }
    else
    {
        if( aStyle != ASCH_POWER_PORT_STYLE::BAR )
        {
            aReporter->Report( _( "Power Port with unknown style imported as 'Bar' type." ), RPT_SEVERITY_WARNING );
        }

        SCH_SHAPE* line1 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line1->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line1->AddPoint( { 0, 0 } );
        line1->AddPoint( { 0, schIUScale.MilsToIU( 100 ) } );
        aKsymbol->AddDrawItem( line1, false );

        SCH_SHAPE* line2 = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
        line2->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID ) );
        line2->AddPoint( { schIUScale.MilsToIU( -50 ), schIUScale.MilsToIU( 100 ) } );
        line2->AddPoint( { schIUScale.MilsToIU( 50 ), schIUScale.MilsToIU( 100 ) } );
        aKsymbol->AddDrawItem( line2, false );

        return { 0, schIUScale.MilsToIU( 150 ) };
    }
}


void SCH_IO_ALTIUM::ParsePowerPort( const std::map<wxString, wxString>& aProperties )
{
    ASCH_POWER_PORT elem( aProperties );

    // TODO: fill in replacements from variant, sheet and project
    static const std::map<wxString, wxString> variableMap = {};

    wxString kicadText = AltiumSchSpecialStringsToKiCadVariables( elem.text, variableMap );

    wxString    symName( kicadText );
    std::string styleName( magic_enum::enum_name<ASCH_POWER_PORT_STYLE>( elem.style ) );

    if( !styleName.empty() )
        symName << '_' << styleName;

    LIB_ID      libId = AltiumToKiCadLibID( getLibName(), symName );
    LIB_SYMBOL* libSymbol = nullptr;

    const auto& powerSymbolIt = m_powerSymbols.find( symName );

    if( powerSymbolIt != m_powerSymbols.end() )
    {
        libSymbol = powerSymbolIt->second; // cache hit
    }
    else
    {
        libSymbol = new LIB_SYMBOL( wxEmptyString );
        libSymbol->SetGlobalPower();
        libSymbol->SetName( symName );
        libSymbol->GetReferenceField().SetText( "#PWR" );
        libSymbol->GetReferenceField().SetVisible( false );
        libSymbol->GetValueField().SetText( kicadText );
        libSymbol->GetValueField().SetVisible( true );
        libSymbol->SetDescription(
                wxString::Format( _( "Power symbol creates a global label with name '%s'" ), elem.text ) );
        libSymbol->SetKeyWords( "power-flag" );
        libSymbol->SetLibId( libId );

        // generate graphic
        SCH_PIN* pin = new SCH_PIN( libSymbol );
        libSymbol->AddDrawItem( pin, false );

        pin->SetName( kicadText );
        pin->SetPosition( { 0, 0 } );
        pin->SetLength( 0 );
        pin->SetType( ELECTRICAL_PINTYPE::PT_POWER_IN );
        pin->SetVisible( false );

        VECTOR2I valueFieldPos = HelperGeneratePowerPortGraphics( libSymbol, elem.style, m_reporter );

        libSymbol->GetValueField().SetPosition( valueFieldPos );

        // this has to be done after parsing the LIB_SYMBOL!
        m_powerSymbols.insert( { symName, libSymbol } );
    }

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    SCH_SYMBOL* symbol = new SCH_SYMBOL();
    symbol->SetRef( &m_sheetPath, "#PWR?" );
    symbol->GetField( FIELD_T::REFERENCE )->SetVisible( false );
    symbol->SetValueFieldText( kicadText );
    symbol->SetLibId( libId );
    symbol->SetLibSymbol( new LIB_SYMBOL( *libSymbol ) );

    SCH_FIELD* valueField = symbol->GetField( FIELD_T::VALUE );
    valueField->SetVisible( elem.showNetName );
    valueField->SetPosition( libSymbol->GetValueField().GetPosition() );
    SetTextFont( valueField, elem.fontId );
    valueField->SetTextColor( AltiumTextColor( aProperties ) );

    symbol->SetPosition( elem.location + m_sheetOffset );

    switch( elem.orientation )
    {
    case ASCH_RECORD_ORIENTATION::RIGHTWARDS:
        symbol->SetOrientation( SYMBOL_ORIENTATION_T::SYM_ORIENT_90 );
        valueField->SetTextAngle( ANGLE_VERTICAL );
        valueField->SetHorizJustify( GR_TEXT_H_ALIGN_RIGHT );
        break;

    case ASCH_RECORD_ORIENTATION::UPWARDS:
        symbol->SetOrientation( SYMBOL_ORIENTATION_T::SYM_ORIENT_180 );
        valueField->SetTextAngle( ANGLE_HORIZONTAL );
        valueField->SetHorizJustify( GR_TEXT_H_ALIGN_CENTER );
        break;

    case ASCH_RECORD_ORIENTATION::LEFTWARDS:
        symbol->SetOrientation( SYMBOL_ORIENTATION_T::SYM_ORIENT_270 );
        valueField->SetTextAngle( ANGLE_VERTICAL );
        valueField->SetHorizJustify( GR_TEXT_H_ALIGN_RIGHT );
        break;

    case ASCH_RECORD_ORIENTATION::DOWNWARDS:
        symbol->SetOrientation( SYMBOL_ORIENTATION_T::SYM_ORIENT_0 );
        valueField->SetTextAngle( ANGLE_HORIZONTAL );
        valueField->SetHorizJustify( GR_TEXT_H_ALIGN_CENTER );
        break;

    default: m_errorMessages.emplace( _( "Pin has unexpected orientation." ), RPT_SEVERITY_WARNING ); break;
    }

    // Altium draws the net name a fixed distance beyond the port's end, in 10 mil units, at the
    // edge or corner facing the port
    struct NAME_PLACE
    {
        int                      dx;
        int                      dy;
        ASCH_LABEL_JUSTIFICATION justification;
    };

    static const std::map<ASCH_RECORD_ORIENTATION, NAME_PLACE> namePlaces = {
        { ASCH_RECORD_ORIENTATION::RIGHTWARDS, { 12, 0, ASCH_LABEL_JUSTIFICATION::CENTER_LEFT } },
        { ASCH_RECORD_ORIENTATION::UPWARDS, { 0, 10, ASCH_LABEL_JUSTIFICATION::BOTTOM_CENTER } },
        { ASCH_RECORD_ORIENTATION::LEFTWARDS, { -12, 0, ASCH_LABEL_JUSTIFICATION::CENTER_RIGHT } },
        { ASCH_RECORD_ORIENTATION::DOWNWARDS, { 0, -10, ASCH_LABEL_JUSTIFICATION::TOP_CENTER } },
    };

    if( auto it = namePlaces.find( elem.orientation ); it != namePlaces.end() && valueField->IsVisible() )
    {
        const NAME_PLACE& place = it->second;
        VECTOR2I anchor = elem.location + m_sheetOffset
                          + VECTOR2I( schIUScale.MilsToIU( place.dx * 10 ), -schIUScale.MilsToIU( place.dy * 10 ) );
        VECTOR2I position;

        if( AltiumTextPosition( TEXT_KIND::SYMBOL_FIELD, anchor, elem.fontId, place.justification,
                                ASCH_RECORD_ORIENTATION::RIGHTWARDS, position ) )
        {
            valueField->SetPosition( anchor );
            SetFieldPositioning( valueField, place.justification, ASCH_RECORD_ORIENTATION::RIGHTWARDS );
            valueField->SetPosition( position );
        }
    }

    screen->Append( symbol );
}


void SCH_IO_ALTIUM::ParseHarnessPort( const ASCH_PORT& aElem )
{
    ParsePortHelper( aElem );
}


void SCH_IO_ALTIUM::ParsePort( const ASCH_PORT& aElem )
{
    if( !aElem.HarnessType.IsEmpty() )
    {
        // Parse harness ports after "Additional" compound section is parsed
        m_altiumHarnessPortsCurrentSheet.emplace_back( aElem );
        return;
    }

    ParsePortHelper( aElem );
}


void SCH_IO_ALTIUM::ParsePortHelper( const ASCH_PORT& aElem )
{
    VECTOR2I start = aElem.Location + m_sheetOffset;
    VECTOR2I end = start;

    switch( aElem.Style )
    {
    default:
    case ASCH_PORT_STYLE::NONE_HORIZONTAL:
    case ASCH_PORT_STYLE::LEFT:
    case ASCH_PORT_STYLE::RIGHT:
    case ASCH_PORT_STYLE::LEFT_RIGHT: end.x += aElem.Width; break;

    case ASCH_PORT_STYLE::NONE_VERTICAL:
    case ASCH_PORT_STYLE::TOP:
    case ASCH_PORT_STYLE::BOTTOM:
    case ASCH_PORT_STYLE::TOP_BOTTOM: end.y -= aElem.Width; break;
    }

    // Check which connection points exists in the schematic
    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    bool startIsWireTerminal = screen->IsTerminalPoint( start, LAYER_WIRE );
    bool startIsBusTerminal = screen->IsTerminalPoint( start, LAYER_BUS );

    bool endIsWireTerminal = screen->IsTerminalPoint( end, LAYER_WIRE );
    bool endIsBusTerminal = screen->IsTerminalPoint( end, LAYER_BUS );

    // check if any of the points is a terminal point
    // TODO: there seems a problem to detect approximated connections towards component pins?
    bool connectionFound = startIsWireTerminal || startIsBusTerminal || endIsWireTerminal || endIsBusTerminal;

    if( !connectionFound )
    {
        for( auto& [_, harness] : m_altiumHarnesses )
        {
            if( harness.m_name.CmpNoCase( aElem.HarnessType ) != 0 )
                continue;

            BOX2I bbox( harness.m_location, harness.m_size );
            bbox.Inflate( 10 );

            if( bbox.Contains( start ) )
            {
                startIsBusTerminal = true;
                connectionFound = true;
                break;
            }

            if( bbox.Contains( end ) )
            {
                endIsBusTerminal = true;
                connectionFound = true;
                break;
            }
        }

        if( !connectionFound )
        {
            m_errorMessages.emplace( wxString::Format( _( "Port %s has no connections." ), aElem.Name ),
                                     RPT_SEVERITY_WARNING );
        }
    }

    // Select label position. In case both match, we will add a line later.
    VECTOR2I        position = ( startIsWireTerminal || startIsBusTerminal ) ? start : end;
    SCH_LABEL_BASE* label;

    wxString labelName = aElem.Name;

    if( !aElem.HarnessType.IsEmpty() )
        labelName += wxT( "{" ) + aElem.HarnessType + wxT( "}" );

    // TODO: detect correct label type depending on sheet settings, etc.
#if 1 // Set to 1 to use SCH_HIERLABEL label, 0 to use SCH_GLOBALLABEL
    {
        label = new SCH_HIERLABEL( position, labelName );
    }
#else
    label = new SCH_GLOBALLABEL( position, labelName );

    // Default "Sheet References" field should be hidden, at least for now
    label->GetField( INTERSHEET_REFS )->SetVisible( false );
#endif

    switch( aElem.IOtype )
    {
    default:
    case ASCH_PORT_IOTYPE::UNSPECIFIED: label->SetShape( LABEL_FLAG_SHAPE::L_UNSPECIFIED ); break;
    case ASCH_PORT_IOTYPE::OUTPUT: label->SetShape( LABEL_FLAG_SHAPE::L_OUTPUT ); break;
    case ASCH_PORT_IOTYPE::IO_INPUT: label->SetShape( LABEL_FLAG_SHAPE::L_INPUT ); break;
    case ASCH_PORT_IOTYPE::BIDI: label->SetShape( LABEL_FLAG_SHAPE::L_BIDI ); break;
    }

    switch( aElem.Style )
    {
    default:
    case ASCH_PORT_STYLE::NONE_HORIZONTAL:
    case ASCH_PORT_STYLE::LEFT:
    case ASCH_PORT_STYLE::RIGHT:
    case ASCH_PORT_STYLE::LEFT_RIGHT:
        if( ( startIsWireTerminal || startIsBusTerminal ) )
            label->SetSpinStyle( SPIN_STYLE::RIGHT );
        else
            label->SetSpinStyle( SPIN_STYLE::LEFT );

        break;

    case ASCH_PORT_STYLE::NONE_VERTICAL:
    case ASCH_PORT_STYLE::TOP:
    case ASCH_PORT_STYLE::BOTTOM:
    case ASCH_PORT_STYLE::TOP_BOTTOM:
        if( ( startIsWireTerminal || startIsBusTerminal ) )
            label->SetSpinStyle( SPIN_STYLE::UP );
        else
            label->SetSpinStyle( SPIN_STYLE::BOTTOM );

        break;
    }

    SetTextFont( label, aElem.FontID );
    label->SetTextColor( GetColorFromInt( aElem.TextColor ) );

    label->AutoplaceFields( screen, AUTOPLACE_AUTO );
    label->SetFlags( IS_NEW );

    screen->Append( label );

    // This is a hack, for the case both connection points are valid: add a small wire
    if( ( startIsWireTerminal && endIsWireTerminal ) )
    {
        SCH_LINE* wire = new SCH_LINE( start, SCH_LAYER_ID::LAYER_WIRE );
        wire->SetEndPoint( end );
        wire->SetLineWidth( schIUScale.MilsToIU( 2 ) );
        wire->SetFlags( IS_NEW );
        screen->Append( wire );
    }
    else if( startIsBusTerminal && endIsBusTerminal )
    {
        SCH_LINE* wire = new SCH_LINE( start, SCH_LAYER_ID::LAYER_BUS );
        wire->SetEndPoint( end );
        wire->SetLineWidth( schIUScale.MilsToIU( 2 ) );
        wire->SetFlags( IS_NEW );
        screen->Append( wire );
    }
}


void SCH_IO_ALTIUM::ParseNoERC( const std::map<wxString, wxString>& aProperties )
{
    ASCH_NO_ERC elem( aProperties );

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    // Only the generic cross means unconnected, a specific No ERC just waives selected violations
    if( elem.isActive && elem.suppressAll )
    {
        SCH_NO_CONNECT* noConnect = new SCH_NO_CONNECT( elem.location + m_sheetOffset );

        noConnect->SetFlags( IS_NEW );
        screen->Append( noConnect );
    }
}


void SCH_IO_ALTIUM::ParseParameterSet( int aIndex, const std::map<wxString, wxString>& aProperties )
{
    ASCH_PARAMETER_SET elem( aProperties );

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    // Altium draws a 60 mil stem pointing away from the net, a circle of 60 mil radius holding
    // an "i" at its end, and the parameters' text 200 mil out along the stem
    const int stemLength = schIUScale.MilsToIU( 60 );
    const int circleRadius = schIUScale.MilsToIU( 60 );
    const int textOffset = schIUScale.MilsToIU( 200 );

    VECTOR2I          position = elem.location + m_sheetOffset;
    VECTOR2I          textPosition = position;
    VECTOR2I          direction( 1, 0 );
    SPIN_STYLE        spin = SPIN_STYLE::UP;
    GR_TEXT_H_ALIGN_T hJustify = GR_TEXT_H_ALIGN_LEFT;
    GR_TEXT_V_ALIGN_T vJustify = GR_TEXT_V_ALIGN_CENTER;

    switch( elem.orientation )
    {
    default:
    case ASCH_RECORD_ORIENTATION::RIGHTWARDS:
        spin = SPIN_STYLE::UP;
        direction = VECTOR2I( 1, 0 );
        textPosition.x += textOffset;
        break;

    case ASCH_RECORD_ORIENTATION::UPWARDS:
        spin = SPIN_STYLE::RIGHT;
        direction = VECTOR2I( 0, -1 );
        textPosition.y -= textOffset;
        hJustify = GR_TEXT_H_ALIGN_CENTER;
        vJustify = GR_TEXT_V_ALIGN_BOTTOM;
        break;

    case ASCH_RECORD_ORIENTATION::LEFTWARDS:
        spin = SPIN_STYLE::BOTTOM;
        direction = VECTOR2I( -1, 0 );
        textPosition.x -= textOffset;
        hJustify = GR_TEXT_H_ALIGN_RIGHT;
        break;

    case ASCH_RECORD_ORIENTATION::DOWNWARDS:
        spin = SPIN_STYLE::LEFT;
        direction = VECTOR2I( 0, 1 );
        textPosition.y += textOffset;
        hJustify = GR_TEXT_H_ALIGN_CENTER;
        vJustify = GR_TEXT_V_ALIGN_TOP;
        break;
    }

    const COLOR4D color = GetColorFromInt( elem.color );

    SCH_DIRECTIVE_LABEL* flag = new SCH_DIRECTIVE_LABEL( position );
    flag->SetShape( LABEL_FLAG_SHAPE::F_ROUND );
    flag->SetPinLength( stemLength );
    flag->SetSpinStyle( spin );
    flag->SetTextColor( color );

    // Altium draws directives in the sheet's system font
    const int systemFontId = m_altiumSheet ? m_altiumSheet->systemFontId : 1;
    SetTextFont( flag, systemFontId );

    SCH_FIELD field( flag, FIELD_T::USER, wxT( "Netclass" ) );
    field.SetPosition( textPosition );
    field.SetTextAngle( ANGLE_HORIZONTAL );
    field.SetHorizJustify( hJustify );
    field.SetVertJustify( vJustify );
    field.SetTextColor( color );
    field.SetVisible( true );
    SetTextFont( &field, systemFontId );

    // The text's Altium justification: the edge facing the flag, centred on the stem
    static const std::map<ASCH_RECORD_ORIENTATION, ASCH_LABEL_JUSTIFICATION> textJustifications = {
        { ASCH_RECORD_ORIENTATION::RIGHTWARDS, ASCH_LABEL_JUSTIFICATION::CENTER_LEFT },
        { ASCH_RECORD_ORIENTATION::UPWARDS, ASCH_LABEL_JUSTIFICATION::BOTTOM_CENTER },
        { ASCH_RECORD_ORIENTATION::LEFTWARDS, ASCH_LABEL_JUSTIFICATION::CENTER_RIGHT },
        { ASCH_RECORD_ORIENTATION::DOWNWARDS, ASCH_LABEL_JUSTIFICATION::TOP_CENTER },
    };

    VECTOR2I placed;

    if( auto it = textJustifications.find( elem.orientation );
        it != textJustifications.end()
        && AltiumTextPosition( TEXT_KIND::SYMBOL_FIELD, textPosition, systemFontId, it->second,
                               ASCH_RECORD_ORIENTATION::RIGHTWARDS, placed ) )
    {
        field.SetPosition( placed );
    }

    flag->AddField( field );

    flag->SetFlags( IS_NEW );
    screen->Append( flag );

    // KiCad's flag ends in a small circle of its own; Altium's look is drawn beside it
    const VECTOR2I center = position + direction * ( stemLength + circleRadius );

    SCH_SHAPE* circle = new SCH_SHAPE( SHAPE_T::CIRCLE );
    circle->SetPosition( center );
    circle->SetEnd( center + VECTOR2I( circleRadius, 0 ) );
    circle->SetStroke( STROKE_PARAMS( schIUScale.MilsToIU( 10 ), LINE_STYLE::SOLID, color ) );
    circle->SetFillMode( FILL_T::NO_FILL );
    circle->SetFlags( IS_NEW );
    screen->Append( circle );

    SCH_TEXT* info = new SCH_TEXT( center, wxT( "i" ) );
    info->SetHorizJustify( GR_TEXT_H_ALIGN_CENTER );
    info->SetVertJustify( GR_TEXT_V_ALIGN_CENTER );
    info->SetTextColor( color );

    // Altium draws the "i" in 10 point Times New Roman whatever the sheet's fonts
    const int infoCell = schIUScale.MilsToIU( 100 );
    SetTextFont( info, wxT( "Times New Roman" ), infoCell, false, false );

    if( AltiumTextPosition( TEXT_KIND::FREE_TEXT, center, wxT( "Times New Roman" ), infoCell, false, false,
                            ASCH_LABEL_JUSTIFICATION::CENTER_CENTER, ASCH_RECORD_ORIENTATION::RIGHTWARDS, placed ) )
    {
        info->SetPosition( placed );
    }
    info->SetFlags( IS_NEW );
    screen->Append( info );

    m_parameterSets[aIndex] = { flag, { circle, info } };
}


bool SCH_IO_ALTIUM::AddParameterSetParameter( const ASCH_PARAMETER& aElem )
{
    auto it = m_parameterSets.find( aElem.ownerindex );

    if( it == m_parameterSets.end() )
        return false;

    // A net class is the only parameter KiCad's flags act on
    if( aElem.name.CmpNoCase( wxT( "ClassName" ) ) == 0 && !aElem.text.IsEmpty() )
    {
        for( SCH_FIELD& field : it->second.flag->GetFields() )
        {
            if( field.GetUntranslatedName() == wxT( "Netclass" ) )
                field.SetText( aElem.text );
        }

        m_parameterSetNetClasses.insert( aElem.text );
    }

    return true;
}


void SCH_IO_ALTIUM::FinishParameterSets()
{
    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    for( const auto& [index, items] : m_parameterSets )
    {
        bool hasClass = false;

        for( const SCH_FIELD& field : items.flag->GetFields() )
        {
            if( field.GetUntranslatedName() == wxT( "Netclass" ) && !field.GetText().IsEmpty() )
                hasClass = true;
        }

        if( !hasClass )
        {
            m_errorMessages.emplace( _( "Parameter Set without a ClassName parameter not imported." ),
                                     RPT_SEVERITY_WARNING );
            screen->Remove( items.flag );
            delete items.flag;

            for( SCH_ITEM* decoration : items.decorations )
            {
                screen->Remove( decoration );
                delete decoration;
            }
        }
    }

    m_parameterSets.clear();
}


// Altium's special strings as the drawing sheet's text variables. A sheet's own values go in its
// title block: its title, revision, date and company fields, and its comments for the rest
static const std::map<wxString, wxString> drawingSheetVariables = {
    { "TITLE", "TITLE" },
    { "REVISION", "REVISION" },
    { "DATE", "ISSUE_DATE" },
    { "CURRENTDATE", "ISSUE_DATE" }, // the document's date, not today's
    { "CURRENTTIME", "CURRENT_TIME_LOCALE" },
    { "ORGANIZATION", "COMPANY" },
    { "COMPANYNAME", "COMPANY" },
    { "DOCUMENTNUMBER", "COMMENT1" },
    { "ADDRESS1", "COMMENT2" },
    { "ADDRESS2", "COMMENT3" },
    { "ADDRESS3", "COMMENT4" },
    { "ADDRESS4", "COMMENT5" },
    { "AUTHOR", "COMMENT6" },
    { "DRAWNBY", "COMMENT6" },
    { "CHECKEDBY", "COMMENT7" },
    { "APPROVEDBY", "COMMENT8" },
    { "ENGINEER", "COMMENT9" },
    { "SHEETNUMBER", "#" },
    { "SHEETTOTAL", "##" },
    { "DOCUMENTNAME", "FILENAME" },
    { "DOCUMENTFULLPATHANDNAME", "FILEPATH" },
    { "PROJECTNAME", "PROJECTNAME" },
};


// The title block field each parameter fills, in order of precedence: 0 the title, -1 the
// revision, -2 the company, and 1 to 9 a comment
static const std::vector<std::pair<wxString, int>> titleBlockSlots = {
    { "TITLE", 0 },     { "REVISION", -1 },  { "ORGANIZATION", -2 }, { "DOCUMENTNUMBER", 1 }, { "ADDRESS1", 2 },
    { "ADDRESS2", 3 },  { "ADDRESS3", 4 },   { "ADDRESS4", 5 },      { "AUTHOR", 6 },         { "DRAWNBY", 6 },
    { "CHECKEDBY", 7 }, { "APPROVEDBY", 8 }, { "ENGINEER", 9 },
};


// Altium's line widths (smallest, small, medium and large) in mm
static double altiumLineWidthMM( const std::map<wxString, wxString>& aProperties )
{
    static const double widths[] = { 0.0254, 0.254, 0.762, 1.27 };

    return widths[std::clamp( ALTIUM_PROPS_UTILS::ReadInt( aProperties, "LINEWIDTH", 0 ), 0, 3 )];
}


void SCH_IO_ALTIUM::StartDrawingSheet()
{
    m_drawingSheet = std::make_unique<DS_DATA_MODEL>();
    m_drawingSheet->SetGenerator( wxS( "altium_import" ) );
    m_drawingSheetTemplate.clear();

    // Everything is placed from the page's top left corner, where the drawing sheet's origin is
    m_drawingSheet->SetLeftMargin( 0 );
    m_drawingSheet->SetRightMargin( 0 );
    m_drawingSheet->SetTopMargin( 0 );
    m_drawingSheet->SetBottomMargin( 0 );

    if( !m_altiumSheet || !m_altiumSheet->borderOn )
        return;

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    // The sheet in Altium's units of 10 mil, its y upwards from the bottom
    const PAGE_INFO& page = screen->GetPageSettings();
    const double     width = page.GetWidthMils() / 10.0;
    const double     height = page.GetHeightMils() / 10.0;
    const double     flipHeight = schIUScale.IUTomm( m_sheetOffset.y );
    const double     unit = 0.254;

    int    columns = m_altiumSheet->customXZones;
    int    rows = m_altiumSheet->customYZones;
    double margin = m_altiumSheet->customMarginWidth;

    if( !m_altiumSheet->useCustomSheet )
    {
        // Zones of Altium's standard sheets, by style (columns, rows)
        static const std::pair<int, int> standardZones[] = {
            { 6, 4 },   { 8, 4 },   { 12, 8 }, { 16, 8 }, { 24, 16 }, { 6, 4 }, { 8, 4 },  { 12, 8 }, { 16, 8 },
            { 24, 16 }, { 24, 16 }, { 8, 4 },  { 8, 4 },  { 6, 4 },   { 8, 4 }, { 12, 8 }, { 16, 8 }, { 24, 16 },
        };

        int style = std::clamp( static_cast<int>( m_altiumSheet->sheetSize ), 0, 17 );
        std::tie( columns, rows ) = standardZones[style];

        if( m_altiumSheet->sheetOrientation == ASCH_SHEET_WORKSPACEORIENTATION::PORTRAIT )
            std::swap( columns, rows );

        margin = 20;
    }

    auto addItem =
            [&]( DS_DATA_ITEM::DS_ITEM_TYPE aType, double aX1, double aY1, double aX2, double aY2, double aLineWidth )
    {
        DS_DATA_ITEM* item = new DS_DATA_ITEM( aType );
        item->SetStart( aX1 * unit, flipHeight - aY1 * unit, LT_CORNER );
        item->SetEnd( aX2 * unit, flipHeight - aY2 * unit, LT_CORNER );
        item->m_LineWidth = aLineWidth;
        m_drawingSheet->Append( item );
    };

    auto addZoneText = [&]( const wxString& aText, double aX, double aY )
    {
        VECTOR2I anchor( schIUScale.mmToIU( aX * unit ), schIUScale.mmToIU( flipHeight - aY * unit ) );

        AddDrawingSheetText( aText, anchor, m_altiumSheet->systemFontId, ASCH_LABEL_JUSTIFICATION::CENTER_CENTER,
                             ASCH_RECORD_ORIENTATION::RIGHTWARDS, 0 );
    };

    addItem( DS_DATA_ITEM::DS_RECT, 0, 0, width, height, 0.042 );
    addItem( DS_DATA_ITEM::DS_RECT, margin, margin, width - margin, height - margin, 0.042 );

    for( int k = 0; k < columns; k++ )
    {
        double x0 = k * width / columns;
        double x1 = ( k + 1 ) * width / columns;

        if( k )
        {
            addItem( DS_DATA_ITEM::DS_SEGMENT, x0, height, x0, height - margin, 0.025 );
            addItem( DS_DATA_ITEM::DS_SEGMENT, x0, 0, x0, margin, 0.025 );
        }

        for( double y : { height - margin / 2, margin / 2 } )
            addZoneText( wxString::Format( wxS( "%d" ), k + 1 ), ( x0 + x1 ) / 2, y );
    }

    for( int k = 0; k < rows; k++ )
    {
        double y0 = height - k * height / rows;
        double y1 = height - ( k + 1 ) * height / rows;

        if( k )
        {
            addItem( DS_DATA_ITEM::DS_SEGMENT, 0, y0, margin, y0, 0.025 );
            addItem( DS_DATA_ITEM::DS_SEGMENT, width, y0, width - margin, y0, 0.025 );
        }

        wxString label = k < 26 ? wxString( wxUniChar( 'A' + k ) ) : wxString::Format( wxS( "%d" ), k + 1 );

        for( double x : { margin / 2, width - margin / 2 } )
            addZoneText( label, x, ( y0 + y1 ) / 2 );
    }
}


void SCH_IO_ALTIUM::AddDrawingSheetText( const wxString& aText, const VECTOR2I& aAnchor, int aFontId,
                                         ASCH_LABEL_JUSTIFICATION aJustification, ASCH_RECORD_ORIENTATION aOrientation,
                                         int aColor )
{
    SCH_TEXT text( aAnchor, aText );
    SetTextFont( &text, aFontId );

    VECTOR2I position = aAnchor;
    AltiumTextPosition( TEXT_KIND::SHEET_FIELD, aAnchor, aFontId, aJustification, aOrientation, position );

    // KiCad never draws text upside down: Altium's 180 and 270 degree text is drawn upright in
    // the same cell, anchored on the opposite side
    int  justification = std::max( 0, static_cast<int>( aJustification ) );
    int  horizontal = justification % 3;
    int  vertical = std::min( justification / 3, 2 );
    bool upsideDown =
            aOrientation == ASCH_RECORD_ORIENTATION::LEFTWARDS || aOrientation == ASCH_RECORD_ORIENTATION::DOWNWARDS;
    bool upwards =
            aOrientation == ASCH_RECORD_ORIENTATION::UPWARDS || aOrientation == ASCH_RECORD_ORIENTATION::DOWNWARDS;

    if( upsideDown )
    {
        horizontal = 2 - horizontal;
        vertical = 2 - vertical;
    }

    static const GR_TEXT_H_ALIGN_T hAligns[] = { GR_TEXT_H_ALIGN_LEFT, GR_TEXT_H_ALIGN_CENTER, GR_TEXT_H_ALIGN_RIGHT };
    static const GR_TEXT_V_ALIGN_T vAligns[] = { GR_TEXT_V_ALIGN_BOTTOM, GR_TEXT_V_ALIGN_CENTER, GR_TEXT_V_ALIGN_TOP };

    DS_DATA_ITEM_TEXT* item = new DS_DATA_ITEM_TEXT( aText );
    item->SetStart( schIUScale.IUTomm( position.x ), schIUScale.IUTomm( position.y ), LT_CORNER );
    item->m_Hjustify = hAligns[horizontal];
    item->m_Vjustify = vAligns[vertical];
    item->m_Orient = upwards ? 90.0 : 0.0;
    item->m_Font = text.GetFont();
    item->m_TextSize = VECTOR2D( schIUScale.IUTomm( text.GetTextWidth() ), schIUScale.IUTomm( text.GetTextHeight() ) );
    item->m_Bold = text.IsBold();
    item->m_Italic = text.IsItalic();
    item->m_TextColor = GetColorFromInt( aColor );
    m_drawingSheet->Append( item );
}


bool SCH_IO_ALTIUM::AddTemplateRecord( ALTIUM_SCH_RECORD aRecord, const std::map<wxString, wxString>& aProperties )
{
    if( !m_drawingSheet )
        return false;

    int ownerIndex = ALTIUM_PROPS_UTILS::ReadInt( aProperties, "OWNERINDEX", ALTIUM_COMPONENT_NONE );

    if( m_altiumTemplates.find( ownerIndex ) == m_altiumTemplates.end() )
        return false;

    const double unit = 1.0 / schIUScale.IU_PER_MM; // mm per IU

    auto addItem = [&]( DS_DATA_ITEM::DS_ITEM_TYPE aType, const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        VECTOR2I start = aStart + m_sheetOffset;
        VECTOR2I end = aEnd + m_sheetOffset;

        DS_DATA_ITEM* item = new DS_DATA_ITEM( aType );
        item->SetStart( start.x * unit, start.y * unit, LT_CORNER );
        item->SetEnd( end.x * unit, end.y * unit, LT_CORNER );
        item->m_LineWidth = altiumLineWidthMM( aProperties );
        m_drawingSheet->Append( item );
    };

    switch( aRecord )
    {
    case ALTIUM_SCH_RECORD::LABEL:
    {
        ASCH_LABEL elem( aProperties );

        if( elem.text.IsEmpty() )
            return true;

        std::set<wxString> unmapped;
        wxString text = AltiumSchSpecialStringsToKiCadVariables( elem.text, drawingSheetVariables, &unmapped );

        // a name outside the map is Altium's own, KiCad cannot resolve it
        m_sheetSpecialStrings.insert( unmapped.begin(), unmapped.end() );

        AddDrawingSheetText( text, elem.location + m_sheetOffset, elem.fontId, elem.justification, elem.orientation,
                             ALTIUM_PROPS_UTILS::ReadInt( aProperties, "COLOR", 0 ) );
        return true;
    }

    case ALTIUM_SCH_RECORD::POLYLINE:
    {
        ASCH_POLYLINE elem( aProperties );

        for( size_t i = 1; i < elem.Points.size(); i++ )
            addItem( DS_DATA_ITEM::DS_SEGMENT, elem.Points[i - 1], elem.Points[i] );

        return true;
    }

    case ALTIUM_SCH_RECORD::LINE:
    {
        ASCH_LINE elem( aProperties );
        addItem( DS_DATA_ITEM::DS_SEGMENT, elem.point1, elem.point2 );
        return true;
    }

    case ALTIUM_SCH_RECORD::RECTANGLE:
    {
        ASCH_RECTANGLE elem( aProperties );
        addItem( DS_DATA_ITEM::DS_RECT, elem.BottomLeft, elem.TopRight );
        return true;
    }

    case ALTIUM_SCH_RECORD::IMAGE:
    {
        ASCH_IMAGE               elem( aProperties );
        const ASCH_STORAGE_FILE* storageFile = elem.embedimage ? GetFileFromStorage( elem.filename ) : nullptr;

        // A linked image is not in the file; leave it on the sheet, where it is reported
        if( !storageFile )
            return false;

        wxMemoryInputStream  fileStream( storageFile->data.data(), storageFile->data.size() );
        wxZlibInputStream    zlibInputStream( fileStream );
        wxMemoryOutputStream decompressed;
        decompressed.Write( zlibInputStream );

        wxImage image;

        {
            wxLogNull           noLog;
            wxMemoryInputStream imageStream( decompressed );

            if( !image.LoadFile( imageStream ) )
                return false;
        }

        // Store it as a PNG of 300 pixels per inch, scaled to Altium's frame
        constexpr int ppi = 300;
        image.SetOption( wxIMAGE_OPTION_RESOLUTIONUNIT, wxIMAGE_RESOLUTION_INCHES );
        image.SetOption( wxIMAGE_OPTION_RESOLUTIONX, ppi );
        image.SetOption( wxIMAGE_OPTION_RESOLUTIONY, ppi );

        wxMemoryOutputStream png;

        if( !image.SaveFile( png, wxBITMAP_TYPE_PNG ) )
            return false;

        wxMemoryBuffer buffer;
        buffer.AppendData( png.GetOutputStreamBuffer()->GetBufferStart(), png.GetSize() );

        auto bitmap = std::make_unique<BITMAP_BASE>();

        if( !bitmap->ReadImageFile( buffer ) )
            return false;

        double widthMM = std::abs( elem.corner.x - elem.location.x ) * unit;
        bitmap->SetScale( widthMM / ( image.GetWidth() * 25.4 / ppi ) );

        VECTOR2I center = ( elem.location + elem.corner ) / 2 + m_sheetOffset;

        DS_DATA_ITEM_BITMAP* item = new DS_DATA_ITEM_BITMAP( bitmap.release() );
        item->SetStart( center.x * unit, center.y * unit, LT_CORNER );
        m_drawingSheet->Append( item );
        return true;
    }

    default: return false;
    }
}


void SCH_IO_ALTIUM::FinishDrawingSheet()
{
    if( !m_drawingSheet )
        return;

    std::unique_ptr<DS_DATA_MODEL> drawingSheet = std::move( m_drawingSheet );

    if( drawingSheet->GetCount() == 0 )
        return;

    wxString content;
    drawingSheet->SaveInString( &content );

    // the drawing sheet items do not own their images
    for( DS_DATA_ITEM* item : drawingSheet->GetItems() )
    {
        if( item->GetType() == DS_DATA_ITEM::DS_BITMAP )
            delete static_cast<DS_DATA_ITEM_BITMAP*>( item )->m_ImageBitmap;
    }

    // Named after the sheet's template
    wxString name;

    if( !m_drawingSheetTemplate.IsEmpty() )
    {
        name = m_drawingSheetTemplate.AfterLast( '\\' ).AfterLast( '/' );

        for( const char* extension : { ".schdot", ".dot", ".tmp" } )
        {
            if( name.Lower().EndsWith( extension ) )
                name = name.Left( name.length() - strlen( extension ) );
        }

        // Protel's temporary name for a template it embedded
        if( name.length() > 3 && name.StartsWith( wxS( "Pro" ) )
            && name.Mid( 3 ).find_first_not_of( wxS( "0123456789ABCDEF" ) ) == wxString::npos )
        {
            name = wxS( "protel-" ) + name;
        }
    }

    if( name.IsEmpty() )
        name = wxS( "altium" );

    for( size_t i = 0; i < name.length(); i++ )
    {
        wxUniChar c = name[i];

        if( !wxIsalnum( c ) && c != '_' && c != '.' && c != '-' )
            name[i] = '_';
    }

    DRAWING_SHEET_USE& use = m_drawingSheets[content];

    if( use.sheets == 0 )
    {
        use.name = name + wxS( ".kicad_wks" );
        use.order = static_cast<int>( m_drawingSheets.size() );
    }

    use.sheets++;
}


void SCH_IO_ALTIUM::EmbedDrawingSheet()
{
    if( m_drawingSheets.empty() )
        return;

    auto commonest = std::max_element( m_drawingSheets.begin(), m_drawingSheets.end(),
                                       []( const auto& a, const auto& b )
                                       {
                                           if( a.second.sheets != b.second.sheets )
                                               return a.second.sheets < b.second.sheets;

                                           return a.second.order > b.second.order;
                                       } );

    const wxString& content = commonest->first;
    const wxString& name = commonest->second.name;

    if( m_drawingSheets.size() > 1 && m_reporter )
    {
        m_reporter->Report( wxString::Format( _( "The sheets use %zu different drawing sheets; a KiCad "
                                                 "project has one, so all use '%s'." ),
                                              m_drawingSheets.size(), name ),
                            RPT_SEVERITY_WARNING );
    }

    auto               file = std::make_shared<EMBEDDED_FILES::EMBEDDED_FILE>();
    wxScopedCharBuffer utf8 = content.utf8_str();

    file->name = name;
    file->type = EMBEDDED_FILES::EMBEDDED_FILE::FILE_TYPE::WORKSHEET;
    file->decompressedData.assign( utf8.data(), utf8.data() + utf8.length() );

    if( EMBEDDED_FILES::CompressAndEncode( *file ) != EMBEDDED_FILES::RETURN_CODE::OK )
    {
        m_errorMessages.emplace( _( "Could not embed the drawing sheet." ), RPT_SEVERITY_ERROR );
        return;
    }

    file->is_valid = true;
    m_schematic->GetEmbeddedFiles()->AddFile( file );
    m_schematic->Settings().m_SchDrawingSheetFileName = file->GetLink();
    m_drawingSheets.clear();
}


void SCH_IO_ALTIUM::FillTitleBlocks( const std::map<wxString, wxString>& aProjectParameters )
{
    for( auto& [screen, sheetParameters] : m_sheetParameters )
    {
        std::map<wxString, wxString> parameters;

        for( const auto& [name, value] : aProjectParameters )
        {
            if( !value.IsEmpty() && value != wxS( "*" ) )
                parameters[name] = value;
        }

        for( const auto& [name, value] : sheetParameters )
            parameters[name] = value;

        TITLE_BLOCK   titleBlock = screen->GetTitleBlock();
        std::set<int> filled;

        for( const auto& [name, slot] : titleBlockSlots )
        {
            auto it = parameters.find( name );

            if( it == parameters.end() || it->second.IsEmpty() || filled.count( slot ) )
                continue;

            filled.insert( slot );

            if( slot == 0 )
                titleBlock.SetTitle( it->second );
            else if( slot == -1 )
                titleBlock.SetRevision( it->second );
            else if( slot == -2 )
                titleBlock.SetCompany( it->second );
            else
                titleBlock.SetComment( slot - 1, it->second );
        }

        screen->SetTitleBlock( titleBlock );
    }

    m_sheetParameters.clear();
}


void SCH_IO_ALTIUM::ParseNetLabel( const std::map<wxString, wxString>& aProperties )
{
    ASCH_NET_LABEL elem( aProperties );

    // TODO: fill in replacements from variant, sheet and project
    static const std::map<wxString, wxString> variableMap = {};

    wxString kicadText = AltiumSchSpecialStringsToKiCadVariables( elem.text, variableMap );

    // A label whose text is only overline markers (a lone backslash) names nothing and draws
    // nothing, and KiCad would report it as an empty label
    if( kicadText.IsEmpty() )
        return;

    SCH_LABEL* label = new SCH_LABEL( elem.location + m_sheetOffset, kicadText );

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    SetTextPositioning( label, elem.justification, elem.orientation );
    SetTextFont( label, elem.fontId );
    label->SetTextColor( AltiumTextColor( aProperties ) );

    if( m_altiumSheet && !m_altiumSheet->fonts.empty() )
    {
        int fontId =
                elem.fontId > 0 && elem.fontId <= static_cast<int>( m_altiumSheet->fonts.size() ) ? elem.fontId : 1;
        const ASCH_SHEET_FONT& font = m_altiumSheet->fonts.at( fontId - 1 );
        m_netLabelFonts[{ font.FontName, font.Bold, font.Italic }]++;
    }

    // The label reads away from its anchor in Altium's direction, or towards it when Altium
    // right-justifies it; KiCad draws it upright either way
    static const SPIN_STYLE spins[4] = { SPIN_STYLE::RIGHT, SPIN_STYLE::UP, SPIN_STYLE::LEFT, SPIN_STYLE::BOTTOM };

    int quarterTurns = static_cast<int>( elem.orientation );
    int hJustification = static_cast<int>( elem.justification ) % 3;

    if( quarterTurns >= 0 && quarterTurns < 4 && elem.justification != ASCH_LABEL_JUSTIFICATION::UNKNOWN )
        label->SetSpinStyle( spins[( quarterTurns + ( hJustification == 2 ? 2 : 0 ) ) % 4] );

    label->SetFlags( IS_NEW );
    screen->Append( label );
}


void SCH_IO_ALTIUM::ParseBus( const std::map<wxString, wxString>& aProperties )
{
    ASCH_BUS elem( aProperties );

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    for( size_t i = 0; i + 1 < elem.points.size(); i++ )
    {
        SCH_LINE* bus = new SCH_LINE( elem.points.at( i ) + m_sheetOffset, SCH_LAYER_ID::LAYER_BUS );
        bus->SetEndPoint( elem.points.at( i + 1 ) + m_sheetOffset );
        bus->SetLineWidth( elem.lineWidth );

        bus->SetFlags( IS_NEW );
        screen->Append( bus );
    }
}


void SCH_IO_ALTIUM::ParseWire( const std::map<wxString, wxString>& aProperties )
{
    ASCH_WIRE elem( aProperties );

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    for( size_t i = 0; i + 1 < elem.points.size(); i++ )
    {
        SCH_LINE* wire = new SCH_LINE( elem.points.at( i ) + m_sheetOffset, SCH_LAYER_ID::LAYER_WIRE );
        wire->SetEndPoint( elem.points.at( i + 1 ) + m_sheetOffset );
        wire->SetStroke( STROKE_PARAMS( elem.lineWidth, LINE_STYLE::DEFAULT, GetColorFromInt( elem.color ) ) );

        wire->SetFlags( IS_NEW );
        screen->Append( wire );
    }
}


void SCH_IO_ALTIUM::ParseJunction( const std::map<wxString, wxString>& aProperties )
{
    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    ASCH_JUNCTION elem( aProperties );

    SCH_JUNCTION* junction = new SCH_JUNCTION( elem.location + m_sheetOffset );
    SetAltiumJunctionStyle( junction );

    junction->SetFlags( IS_NEW );
    screen->Append( junction );
}


void SCH_IO_ALTIUM::ParseImage( const std::map<wxString, wxString>& aProperties )
{
    ASCH_IMAGE elem( aProperties );

    const auto& component = m_altiumComponents.find( elem.ownerindex );

    //Hide the image if it is owned by a component but the part id do not match
    if( component != m_altiumComponents.end() && component->second.currentpartid != elem.ownerpartid )
        return;

    VECTOR2I                    center = ( elem.location + elem.corner ) / 2 + m_sheetOffset;
    std::unique_ptr<SCH_BITMAP> bitmap = std::make_unique<SCH_BITMAP>( center );
    REFERENCE_IMAGE&            refImage = bitmap->GetReferenceImage();

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    if( elem.embedimage )
    {
        const ASCH_STORAGE_FILE* storageFile = GetFileFromStorage( elem.filename );

        if( !storageFile )
        {
            m_errorMessages.emplace( wxString::Format( _( "Embedded file '%s' not found in storage." ), elem.filename ),
                                     RPT_SEVERITY_ERROR );
            return;
        }

        wxString storagePath = wxFileName::CreateTempFileName( "kicad_import_" );

        // As wxZlibInputStream is not seekable, we need to write a temporary file
        wxMemoryInputStream fileStream( storageFile->data.data(), storageFile->data.size() );
        wxZlibInputStream   zlibInputStream( fileStream );
        wxFFileOutputStream outputStream( storagePath );
        outputStream.Write( zlibInputStream );

        // wxFFileOutputStream::IsOk() reports the closed stream as not-ok, so capture the write
        // result before closing.
        const bool writeOk = outputStream.IsOk();
        const bool closeOk = outputStream.Close();

        if( storagePath.IsEmpty() || !writeOk || !closeOk )
        {
            m_errorMessages.emplace( wxString::Format( _( "Could not write a temporary file while extracting the "
                                                          "embedded image '%s'." ),
                                                       elem.filename ),
                                     RPT_SEVERITY_ERROR );

            if( !storagePath.IsEmpty() )
                wxRemoveFile( storagePath );

            return;
        }

        bool readOk;

        {
            // wxImage emits its own log spam on a failed read; we report our own errors instead.
            wxLogNull noLog;
            readOk = refImage.ReadImageFile( storagePath );
        }

        if( !readOk )
        {
            m_errorMessages.emplace( wxString::Format( _( "Failed to read embedded image '%s'. The image data may "
                                                          "be corrupt or in an unsupported format." ),
                                                       elem.filename ),
                                     RPT_SEVERITY_ERROR );
            wxRemoveFile( storagePath );
            return;
        }

        // Remove temporary file
        wxRemoveFile( storagePath );
    }
    else
    {
        if( !wxFileExists( elem.filename ) )
        {
            m_errorMessages.emplace( wxString::Format( _( "Could not find image file '%s'. The file path may be "
                                                          "specific to a different operating system." ),
                                                       elem.filename ),
                                     RPT_SEVERITY_ERROR );
            return;
        }

        bool readOk;

        {
            wxLogNull noLog;
            readOk = refImage.ReadImageFile( elem.filename );
        }

        if( !readOk )
        {
            m_errorMessages.emplace( wxString::Format( _( "Failed to read image file '%s'. The image may be "
                                                          "corrupt or in an unsupported format." ),
                                                       elem.filename ),
                                     RPT_SEVERITY_ERROR );
            return;
        }
    }

    // we only support one scale, thus we need to select one in case it does not keep aspect ratio
    const VECTOR2I currentImageSize = refImage.GetSize();
    const VECTOR2I expectedImageSize = elem.location - elem.corner;
    const double   scaleX = std::abs( static_cast<double>( expectedImageSize.x ) / currentImageSize.x );
    const double   scaleY = std::abs( static_cast<double>( expectedImageSize.y ) / currentImageSize.y );
    refImage.SetImageScale( std::min( scaleX, scaleY ) );

    bitmap->SetFlags( IS_NEW );
    screen->Append( bitmap.release() );
}


void SCH_IO_ALTIUM::ParseSheet( const std::map<wxString, wxString>& aProperties )
{
    m_altiumSheet = std::make_unique<ASCH_SHEET>( aProperties );

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    PAGE_INFO pageInfo;

    bool isPortrait = m_altiumSheet->sheetOrientation == ASCH_SHEET_WORKSPACEORIENTATION::PORTRAIT;

    if( m_altiumSheet->useCustomSheet )
    {
        PAGE_INFO::SetCustomWidthMils( schIUScale.IUToMils( m_altiumSheet->customSize.x ) );
        PAGE_INFO::SetCustomHeightMils( schIUScale.IUToMils( m_altiumSheet->customSize.y ) );
        pageInfo.SetType( PAGE_SIZE_TYPE::User, isPortrait );
    }
    else
    {
        // Altium's standard sheet styles are its own sizes, not the paper sizes they are named
        // after (its "A3" is 15.5 x 11.1 inches), and the drawing fills the sheet
        VECTOR2I size = ASchSheetGetSize( m_altiumSheet->sheetSize );

        PAGE_INFO::SetCustomWidthMils( size.x * 10 );
        PAGE_INFO::SetCustomHeightMils( size.y * 10 );
        pageInfo.SetType( PAGE_SIZE_TYPE::User, isPortrait );
    }

    screen->SetPageSettings( pageInfo );

    // Altium anchors its snap grid at the sheet origin, which the Y flip maps to the page bottom
    // ISO heights are not whole mils, so truncate to a grid step rather than flip past the page
    const int gridPitch = m_schematic->Settings().m_ConnectionGridSize;
    const int pageHeight = pageInfo.GetHeightIU( schIUScale.IU_PER_MILS );

    m_sheetOffset = { 0, ( pageHeight / gridPitch ) * gridPitch };

    StartDrawingSheet();
}


void SCH_IO_ALTIUM::ParseSheetName( const std::map<wxString, wxString>& aProperties )
{
    ASCH_SHEET_NAME elem( aProperties );
    SCH_SCREEN*     currentScreen = getCurrentScreen();

    // TODO: fill in replacements from variant, sheet and project
    static const std::map<wxString, wxString> variableMap = {};

    wxString kicadText = AltiumSchSpecialStringsToKiCadVariables( elem.text, variableMap );

    wxCHECK( currentScreen, /* void */ );

    const auto& sheetIt = m_sheets.find( elem.ownerindex );

    if( sheetIt == m_sheets.end() )
    {
        m_errorMessages.emplace( wxString::Format( wxT( "Sheetname's owner (%d) not found." ), elem.ownerindex ),
                                 RPT_SEVERITY_DEBUG );
        return;
    }

    wxString baseName = kicadText;
    baseName.Replace( wxT( "/" ), wxT( "_" ) );

    wxString           sheetName = baseName;
    std::set<wxString> sheetNames;

    for( EDA_ITEM* item : currentScreen->Items().OfType( SCH_SHEET_T ) )
    {
        SCH_SHEET* sheet = static_cast<SCH_SHEET*>( item );
        sheetNames.insert( sheet->GetName() );
    }

    for( int ii = 1;; ++ii )
    {
        if( sheetNames.find( sheetName ) == sheetNames.end() )
            break;

        sheetName = baseName + wxString::Format( wxT( "_%d" ), ii );
    }

    SCH_FIELD* sheetNameField = sheetIt->second->GetField( FIELD_T::SHEET_NAME );

    sheetNameField->SetPosition( elem.location + m_sheetOffset );
    sheetNameField->SetText( sheetName );
    sheetNameField->SetVisible( !elem.isHidden );
    SetTextPositioning( sheetNameField, ASCH_LABEL_JUSTIFICATION::BOTTOM_LEFT, elem.orientation );
    SetTextFont( sheetNameField, elem.fontId );
    sheetNameField->SetTextColor( AltiumTextColor( aProperties ) );

    VECTOR2I position;

    if( AltiumTextPosition( TEXT_KIND::SHEET_FIELD, elem.location + m_sheetOffset, elem.fontId,
                            ASCH_LABEL_JUSTIFICATION::BOTTOM_LEFT, elem.orientation, position ) )
    {
        if( elem.orientation == ASCH_RECORD_ORIENTATION::LEFTWARDS
            || elem.orientation == ASCH_RECORD_ORIENTATION::DOWNWARDS )
        {
            sheetNameField->SetVertJustify( EDA_TEXT::MapVertJustify( -sheetNameField->GetVertJustify() ) );
        }

        sheetNameField->SetPosition( position );
    }
}


void SCH_IO_ALTIUM::ParseFileName( const std::map<wxString, wxString>& aProperties )
{
    ASCH_FILE_NAME elem( aProperties );

    const auto& sheetIt = m_sheets.find( elem.ownerindex );

    if( sheetIt == m_sheets.end() )
    {
        m_errorMessages.emplace( wxString::Format( wxT( "Filename's owner (%d) not found." ), elem.ownerindex ),
                                 RPT_SEVERITY_DEBUG );
        return;
    }

    SCH_FIELD* filenameField = sheetIt->second->GetField( FIELD_T::SHEET_FILENAME );

    filenameField->SetPosition( elem.location + m_sheetOffset );

    // Keep the filename of the Altium file until after the file is actually loaded.
    filenameField->SetText( elem.text );
    filenameField->SetVisible( !elem.isHidden );
    SetTextPositioning( filenameField, ASCH_LABEL_JUSTIFICATION::BOTTOM_LEFT, elem.orientation );
    SetTextFont( filenameField, elem.fontId );
    filenameField->SetTextColor( AltiumTextColor( aProperties ) );

    VECTOR2I position;

    if( AltiumTextPosition( TEXT_KIND::SHEET_FIELD, elem.location + m_sheetOffset, elem.fontId,
                            ASCH_LABEL_JUSTIFICATION::BOTTOM_LEFT, elem.orientation, position ) )
    {
        if( elem.orientation == ASCH_RECORD_ORIENTATION::LEFTWARDS
            || elem.orientation == ASCH_RECORD_ORIENTATION::DOWNWARDS )
        {
            filenameField->SetVertJustify( EDA_TEXT::MapVertJustify( -filenameField->GetVertJustify() ) );
        }

        filenameField->SetPosition( position );
    }
}


void SCH_IO_ALTIUM::applyComponentKind( int aIndex, SCH_SYMBOL& aSymbol, LIB_SYMBOL& aLibSymbol )
{
    auto component = m_altiumComponents.find( aIndex );

    // A power flag restored from a graphical part is in no bill of materials to begin with
    if( component == m_altiumComponents.end() || aLibSymbol.IsPower() )
        return;

    const int kind = component->second.componentkind;

    if( ALTIUM_COMPONENT_KIND::IsLeftOutOfBom( kind ) )
        aSymbol.SetExcludedFromBOM( true );

    if( ALTIUM_COMPONENT_KIND::IsLeftOffBoard( kind, !aSymbol.GetField( FIELD_T::FOOTPRINT )->GetText().IsEmpty() ) )
        aSymbol.SetExcludedFromBoard( true );

    // The keywords keep it a net tie, which the export asks for
    if( ALTIUM_COMPONENT_KIND::IsNetTie( kind ) && !aLibSymbol.GetKeyWords().Lower().Contains( wxS( "net tie" ) ) )
        aLibSymbol.SetKeyWords( ( aLibSymbol.GetKeyWords() + wxS( " net tie" ) ).Trim( false ) );
}


void SCH_IO_ALTIUM::applyLibComponentKind( int aKind, LIB_SYMBOL& aSymbol )
{
    // Read when the symbol is whole, as its footprint comes after its component record
    if( ALTIUM_COMPONENT_KIND::IsLeftOffBoard( aKind, !aSymbol.GetFootprintField().GetText().IsEmpty() ) )
        aSymbol.SetExcludedFromBoard( true );
}


void SCH_IO_ALTIUM::restorePowerFlag( int aIndex, const SCH_SYMBOL& aSymbol, LIB_SYMBOL& aLibSymbol )
{
    // We write a power flag as a graphical part named #FLG..: Altium's own designators do not begin so
    auto component = m_altiumComponents.find( aIndex );

    if( component == m_altiumComponents.end() || component->second.componentkind != ALTIUM_COMPONENT_KIND::GRAPHICAL
        || !aSymbol.GetRef( &m_sheetPath, false ).StartsWith( wxS( "#FLG" ) ) )
    {
        return;
    }

    aLibSymbol.SetGlobalPower();

    // Altium has no type for a power output, and the export writes it as an output
    for( SCH_PIN* pin : aLibSymbol.GetGraphicalPins( 0, 0 ) )
    {
        if( pin->GetType() == ELECTRICAL_PINTYPE::PT_OUTPUT )
            pin->SetType( ELECTRICAL_PINTYPE::PT_POWER_OUT );
    }
}


void SCH_IO_ALTIUM::ParseDesignator( const std::map<wxString, wxString>& aProperties )
{
    ASCH_DESIGNATOR elem( aProperties );
    wxString        escapedRef = AltiumEscapeTextVars( elem.text );
    bool            emptyRef = escapedRef.IsEmpty();

    const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

    if( libSymbolIt == m_libSymbols.end() )
    {
        // TODO: e.g. can depend on Template (RECORD=39
        m_errorMessages.emplace( wxString::Format( wxT( "Designator's owner (%d) not found." ), elem.ownerindex ),
                                 RPT_SEVERITY_DEBUG );
        return;
    }

    SCH_SYMBOL*    symbol = m_symbols.at( libSymbolIt->first );
    SCH_SHEET_PATH sheetpath;

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    // Graphics symbols have no reference. '#GRAPHIC' allows them to not have footprint associated.
    // Note: not all unnamed imported symbols are necessarily graphics.
    symbol->SetRef( &m_sheetPath, emptyRef ? wxString( wxS( "#GRAPHIC" ) ) : escapedRef );

    // I am not sure value and ref should be invisible just because emptyRef is true
    // I have examples with this criteria fully incorrect.
    bool visible = !emptyRef;

    symbol->GetField( FIELD_T::VALUE )->SetVisible( visible );

    SCH_FIELD* field = symbol->GetField( FIELD_T::REFERENCE );
    field->SetVisible( visible && !elem.isHidden );
    field->SetPosition( elem.location + m_sheetOffset );
    SetTextFont( field, elem.fontId );
    field->SetTextColor( AltiumTextColor( aProperties ) );
    SetFieldPositioning( field, elem.justification, elem.orientation );

    VECTOR2I position;

    if( AltiumTextPosition( TEXT_KIND::SYMBOL_FIELD, elem.location + m_sheetOffset, elem.fontId, elem.justification,
                            elem.orientation, position ) )
    {
        field->SetPosition( position );
    }
}


void SCH_IO_ALTIUM::ParseLibDesignator( const std::map<wxString, wxString>& aProperties,
                                        std::vector<LIB_SYMBOL*>& aSymbols, std::vector<int>& aFontSizes )
{
    ASCH_DESIGNATOR elem( aProperties );
    wxString        escapedRef = AltiumEscapeTextVars( elem.text );
    bool            emptyRef = escapedRef.IsEmpty();

    if( elem.ownerpartdisplaymode != 0 )
        return;

    for( LIB_SYMBOL* symbol : aSymbols )
    {
        SCH_FIELD& refField = symbol->GetReferenceField();

        if( emptyRef )
            refField.SetText( wxT( "X" ) );
        else
            refField.SetText( escapedRef.BeforeLast( '?' ) ); // remove the '?' at the end for KiCad-style

        refField.SetPosition( elem.location );
        SetTextPositioning( &refField, elem.justification, elem.orientation );

        if( m_altiumSheet )
        {
            StyleLibraryText( &refField, TEXT_KIND::SYMBOL_FIELD, elem.location, elem.fontId, elem.justification,
                              elem.orientation, aProperties );
        }
        else if( elem.fontId > 0 && elem.fontId <= static_cast<int>( aFontSizes.size() ) )
        {
            int size = aFontSizes[elem.fontId - 1];
            refField.SetTextSize( { size, size } );
        }
    }
}


void SCH_IO_ALTIUM::ParseBusEntry( const std::map<wxString, wxString>& aProperties )
{
    ASCH_BUS_ENTRY elem( aProperties );

    SCH_SCREEN* screen = getCurrentScreen();
    wxCHECK( screen, /* void */ );

    SCH_BUS_WIRE_ENTRY* busWireEntry = new SCH_BUS_WIRE_ENTRY( elem.location + m_sheetOffset );

    VECTOR2I vector = elem.corner - elem.location;
    busWireEntry->SetSize( { vector.x, vector.y } );

    busWireEntry->SetFlags( IS_NEW );
    screen->Append( busWireEntry );
}


void SCH_IO_ALTIUM::ParseParameter( const std::map<wxString, wxString>& aProperties )
{
    ASCH_PARAMETER elem( aProperties );

    // TODO: fill in replacements from variant, sheet and project
    static const std::map<wxString, wxString> variableMap = {
        { "COMMENT", "VALUE" },
        { "VALUE", "ALTIUM_VALUE" },
    };

    wxString kicadText = AltiumSchSpecialStringsToKiCadVariables( elem.text, variableMap );

    if( elem.ownerindex <= 0 )
    {
        // This is some sheet parameter
        wxString paramName = elem.name.Upper();

        // an unset parameter still names a variable, which resolves to nothing
        if( kicadText == "*" )
        {
            if( paramName != "SHEETNUMBER" && paramName != "TITLE" && paramName != "REVISION" && paramName != "DATE"
                && paramName != "COMPANYNAME" )
            {
                m_unsetSheetParams.insert( paramName );
            }

            return;
        }

        if( SCH_SCREEN* screen = getCurrentScreen() )
            m_sheetParameters[screen][paramName] = kicadText;

        if( paramName == "SHEETNUMBER" )
        {
            m_sheetPath.SetPageNumber( kicadText );
        }
        else if( paramName == "TITLE" )
        {
            m_currentTitleBlock->SetTitle( kicadText );
        }
        else if( paramName == "REVISION" )
        {
            m_currentTitleBlock->SetRevision( kicadText );
        }
        else if( paramName == "DATE" )
        {
            m_currentTitleBlock->SetDate( kicadText );
        }
        else if( paramName == "DOCUMENTDATE" && m_currentTitleBlock->GetDate().IsEmpty() )
        {
            // The document's date where the sheet has no Date of its own
            m_currentTitleBlock->SetDate( kicadText );
            m_schematic->Project().GetTextVars()[paramName] = kicadText;
        }
        else if( paramName == "COMPANYNAME" )
        {
            m_currentTitleBlock->SetCompany( kicadText );
        }
        else
        {
            m_schematic->Project().GetTextVars()[paramName] = kicadText;
        }
    }
    else
    {
        if( AddParameterSetParameter( elem ) )
            return;

        const auto& libSymbolIt = m_libSymbols.find( elem.ownerindex );

        if( libSymbolIt == m_libSymbols.end() )
        {
            // TODO: e.g. can depend on Template (RECORD=39
            return;
        }

        // our own mark of a part kept off the board, which is no field of it
        if( elem.name == wxString( ALTIUM_COMPONENT_KIND::OFF_BOARD_PARAMETER ) )
        {
            m_symbols.at( libSymbolIt->first )->SetExcludedFromBoard( true );
            return;
        }

        SCH_SYMBOL* symbol = m_symbols.at( libSymbolIt->first );
        SCH_FIELD*  field = nullptr;
        wxString    upperName = elem.name.Upper();

        if( upperName == "COMMENT" )
        {
            field = symbol->GetField( FIELD_T::VALUE );
        }
        else
        {
            wxString fieldName = elem.name.Upper();

            if( fieldName.IsEmpty() )
            {
                int disambiguate = 1;

                while( 1 )
                {
                    fieldName = wxString::Format( "ALTIUM_UNNAMED_%d", disambiguate++ );

                    if( !symbol->GetField( fieldName ) )
                        break;
                }
            }
            else if( fieldName == "VALUE" )
            {
                fieldName = "ALTIUM_VALUE";
            }
            else if( wxString renamed = AltiumRenamedField( elem.name ); !renamed.IsEmpty() )
            {
                fieldName = renamed;
            }

            field = symbol->AddField( SCH_FIELD( symbol, FIELD_T::USER, fieldName ) );
        }

        field->SetText( kicadText );
        field->SetPosition( elem.location + m_sheetOffset );
        field->SetVisible( !elem.isHidden );
        field->SetNameShown( elem.isShowName );
        SetTextFont( field, elem.fontId );
        field->SetTextColor( AltiumTextColor( aProperties ) );
        SetFieldPositioning( field, elem.justification, elem.orientation );

        VECTOR2I position;

        if( AltiumTextPosition( TEXT_KIND::SYMBOL_FIELD, elem.location + m_sheetOffset, elem.fontId, elem.justification,
                                elem.orientation, position ) )
        {
            field->SetPosition( position );
        }
    }
}


void SCH_IO_ALTIUM::ParseLibParameter( const std::map<wxString, wxString>& aProperties,
                                       std::vector<LIB_SYMBOL*>& aSymbol, std::vector<int>& aFontSizes )
{
    ASCH_PARAMETER elem( aProperties );

    if( elem.ownerpartdisplaymode != 0 )
        return;

    // Part ID 1 is the current library part.
    // Part ID ALTIUM_COMPONENT_NONE(-1) means all parts
    // If a parameter is assigned to a specific element such as a pin, we will need to handle it here.
    // TODO: Handle HIDDENNETNAME property (others?)
    if( elem.ownerpartid != 1 && elem.ownerpartid != ALTIUM_COMPONENT_NONE )
        return;

    // If ownerindex is populated, this is parameter belongs to a subelement (e.g. pin).
    // Ignore for now.
    // TODO: Update this when KiCad supports parameters for any object
    if( elem.ownerindex != ALTIUM_COMPONENT_NONE )
        return;

    // N.B. We do not keep the Altium "VALUE" variable here because we don't have a way to assign variables
    // to specific symbols
    std::map<wxString, wxString> variableMap = {
        { "COMMENT", "VALUE" },
    };

    // our own mark of a part kept off the board, which is no field of it
    if( elem.name == wxString( ALTIUM_COMPONENT_KIND::OFF_BOARD_PARAMETER ) )
    {
        for( LIB_SYMBOL* libSymbol : aSymbol )
            libSymbol->SetExcludedFromBoard( true );

        return;
    }

    for( LIB_SYMBOL* libSymbol : aSymbol )
    {
        SCH_FIELD* field = nullptr;
        wxString   upperName = elem.name.Upper();

        if( upperName == "COMMENT" )
        {
            field = &libSymbol->GetValueField();
        }
        else
        {
            wxString fieldNameStem = elem.name;
            wxString fieldName = fieldNameStem;
            int      disambiguate = 1;

            if( fieldName.IsEmpty() )
            {
                fieldNameStem = "ALTIUM_UNNAMED";
                fieldName = "ALTIUM_UNNAMED_1";
                disambiguate = 2;
            }
            else if( upperName == "VALUE" )
            {
                fieldNameStem = "ALTIUM_VALUE";
                fieldName = "ALTIUM_VALUE";
            }
            else if( wxString renamed = AltiumRenamedField( elem.name ); !renamed.IsEmpty() )
            {
                fieldNameStem = renamed;
                fieldName = renamed;
            }

            // Avoid adding duplicate fields
            while( libSymbol->GetField( fieldName ) )
                fieldName = wxString::Format( "%s_%d", fieldNameStem, disambiguate++ );

            SCH_FIELD* new_field = new SCH_FIELD( libSymbol, FIELD_T::USER, fieldName );
            libSymbol->AddField( new_field );
            field = new_field;
        }

        wxString kicadText = AltiumSchSpecialStringsToKiCadVariables( elem.text, variableMap );
        field->SetText( kicadText );

        field->SetTextPos( elem.location );
        SetTextPositioning( field, elem.justification, elem.orientation );
        field->SetVisible( !elem.isHidden );

        if( m_altiumSheet )
        {
            StyleLibraryText( field, TEXT_KIND::SYMBOL_FIELD, elem.location, elem.fontId, elem.justification,
                              elem.orientation, aProperties );
        }
        else if( elem.fontId > 0 && elem.fontId <= static_cast<int>( aFontSizes.size() ) )
        {
            int size = aFontSizes[elem.fontId - 1];
            field->SetTextSize( { size, size } );
        }
        else
        {
            int size = schIUScale.MilsToIU( DEFAULT_TEXT_SIZE );
            field->SetTextSize( { size, size } );
        }
    }
}


void SCH_IO_ALTIUM::ParseImplementationList( int aIndex, const std::map<wxString, wxString>& aProperties )
{
    ASCH_IMPLEMENTATION_LIST elem( aProperties );

    m_altiumImplementationList.emplace( aIndex, elem.ownerindex );
}


void SCH_IO_ALTIUM::ParseImplementation( const std::map<wxString, wxString>& aProperties,
                                         std::vector<LIB_SYMBOL*>&           aSymbol )
{
    ASCH_IMPLEMENTATION elem( aProperties );

    if( elem.type != wxS( "PCBLIB" ) )
        return;

    // For schematic files, we need to check if the model is current.
    if( aSymbol.size() == 0 && !elem.isCurrent )
        return;

    // For IntLibs we want to use the same lib name for footprints. Otherwise the model data
    // file names the source PcbLib as a Windows path; take its base name so the footprint id
    // matches the nickname project import registers in the footprint library table.
    wxString libName = m_isIntLib ? m_libName : wxFileName( elem.libname, wxPATH_WIN ).GetName();

    wxArrayString fpFilters;
    fpFilters.Add( wxString::Format( wxS( "*%s*" ), elem.name ) );

    // Parse the footprint fields for the library symbol
    if( !aSymbol.empty() )
    {
        for( LIB_SYMBOL* symbol : aSymbol )
        {
            LIB_ID fpLibId = AltiumToKiCadLibID( libName, elem.name );

            symbol->SetFPFilters( fpFilters );
            symbol->GetField( FIELD_T::FOOTPRINT )->SetText( fpLibId.Format() );
        }

        return;
    }

    const auto& implementationOwnerIt = m_altiumImplementationList.find( elem.ownerindex );

    if( implementationOwnerIt == m_altiumImplementationList.end() )
    {
        m_errorMessages.emplace( wxString::Format( wxT( "Implementation's owner (%d) not found." ), elem.ownerindex ),
                                 RPT_SEVERITY_DEBUG );
        return;
    }

    const auto& libSymbolIt = m_libSymbols.find( implementationOwnerIt->second );

    if( libSymbolIt == m_libSymbols.end() )
    {
        m_errorMessages.emplace(
                wxString::Format( wxT( "Footprint's owner (%d) not found." ), implementationOwnerIt->second ),
                RPT_SEVERITY_DEBUG );
        return;
    }

    LIB_ID fpLibId = AltiumToKiCadLibID( libName, elem.name );

    libSymbolIt->second->SetFPFilters( fpFilters ); // TODO: not ideal as we overwrite it

    SCH_SYMBOL* symbol = m_symbols.at( libSymbolIt->first );

    symbol->SetFootprintFieldText( fpLibId.Format() );
}


std::vector<LIB_SYMBOL*> SCH_IO_ALTIUM::ParseLibComponent( const std::map<wxString, wxString>& aProperties )
{
    ASCH_SYMBOL elem( aProperties );

    LIB_SYMBOL* symbol = new LIB_SYMBOL( wxEmptyString );
    symbol->SetName( elem.libreference );

    LIB_ID libId = AltiumToKiCadLibID( getLibName(), symbol->GetName() );
    symbol->SetDescription( elem.componentdescription );
    symbol->SetLibId( libId );

    // Altium PARTCOUNT is one more than the actual unit count. The property may be missing
    // (defaults to 0) or otherwise nonsensical, so clamp to a minimum of 1 unit.
    symbol->SetUnitCount( std::max( 1, elem.partcount - 1 ), true );

    if( elem.displaymodecount > 1 )
    {
        std::vector<wxString> bodyStyleNames;

        for( int i = 0; i < elem.displaymodecount; i++ )
            bodyStyleNames.push_back( wxString::Format( "Display %d", i + 1 ) );

        symbol->SetBodyStyleNames( bodyStyleNames );
    }

    if( ALTIUM_COMPONENT_KIND::IsLeftOutOfBom( elem.componentkind ) )
        symbol->SetExcludedFromBOM( true );

    if( ALTIUM_COMPONENT_KIND::IsNetTie( elem.componentkind ) )
        symbol->SetKeyWords( wxS( "net tie" ) );

    return { symbol };
}


CASE_INSENSITIVE_MAP<LIB_SYMBOL*> SCH_IO_ALTIUM::ParseLibFile( const ALTIUM_COMPOUND_FILE& aAltiumLibFile )
{
    CASE_INSENSITIVE_MAP<LIB_SYMBOL*> ret;
    std::vector<int>                  fontSizes;
    struct SYMBOL_PIN_FRAC
    {
        int x_frac;
        int y_frac;
        int len_frac;
    };

    // The library's font table stands in for a sheet's while its symbols are parsed
    struct SHEET_RESTORER
    {
        std::unique_ptr<ASCH_SHEET>& m_sheet;
        std::unique_ptr<ASCH_SHEET>  m_saved;

        explicit SHEET_RESTORER( std::unique_ptr<ASCH_SHEET>& aSheet ) :
                m_sheet( aSheet ),
                m_saved( std::move( aSheet ) )
        {
        }

        ~SHEET_RESTORER() { m_sheet = std::move( m_saved ); }
    } restorer( m_altiumSheet );

    ParseLibHeader( aAltiumLibFile, fontSizes );

    std::map<wxString, ALTIUM_SYMBOL_DATA> syms = aAltiumLibFile.GetLibSymbols( nullptr );

    // A symbol's storage is named by at most 31 characters and no slash; SectionKeys gives the symbol's own name
    std::map<wxString, wxString> sectionNames;

    if( const CFB::COMPOUND_FILE_ENTRY* keysEntry = aAltiumLibFile.FindStream( { "SectionKeys" } ) )
    {
        ALTIUM_BINARY_PARSER         keysReader( aAltiumLibFile, keysEntry );
        std::map<wxString, wxString> keys = keysReader.ReadProperties();
        int                          keyCount = ALTIUM_PROPS_UTILS::ReadInt( keys, "KEYCOUNT", 0 );

        for( int i = 0; i < keyCount; i++ )
        {
            wxString libraryReference = ALTIUM_PROPS_UTILS::ReadString( keys, wxString::Format( "LIBREF%d", i ), "" );
            wxString sectionKey = ALTIUM_PROPS_UTILS::ReadString( keys, wxString::Format( "SECTIONKEY%d", i ), "" );

            if( !libraryReference.IsEmpty() && !sectionKey.IsEmpty() )
                sectionNames[sectionKey] = libraryReference;
        }
    }

    for( auto& [storageName, entry] : syms )
    {
        wxString name = storageName;

        if( auto sectionName = sectionNames.find( storageName ); sectionName != sectionNames.end() )
            name = sectionName->second;

        if( m_reporter )
            m_reporter->Report( wxString::Format( _( "Converting symbol '%s'" ), name ), RPT_SEVERITY_ACTION );

        std::map<int, SYMBOL_PIN_FRAC> pinFracs;

        if( entry.m_pinsFrac )
        {
            auto parse_binary_pin_frac = [&]( const std::string& binaryData ) -> std::map<wxString, wxString>
            {
                std::map<wxString, wxString> result;
                ALTIUM_COMPRESSED_READER     cmpreader( binaryData );

                std::pair<int, std::string*> pinFracData = cmpreader.ReadCompressedString();

                ALTIUM_BINARY_READER binreader( *pinFracData.second );
                SYMBOL_PIN_FRAC      pinFrac;

                pinFrac.x_frac = binreader.ReadInt32();
                pinFrac.y_frac = binreader.ReadInt32();
                pinFrac.len_frac = binreader.ReadInt32();
                pinFracs.insert( { pinFracData.first, pinFrac } );

                return result;
            };

            ALTIUM_BINARY_PARSER reader( aAltiumLibFile, entry.m_pinsFrac );

            while( reader.GetRemainingBytes() > 0 )
                reader.ReadProperties( parse_binary_pin_frac );
        }

        ALTIUM_BINARY_PARSER     reader( aAltiumLibFile, entry.m_symbol );
        std::vector<LIB_SYMBOL*> symbols;
        int                      pin_index = 0;
        int                      kind = ALTIUM_COMPONENT_KIND::STANDARD;

        if( reader.GetRemainingBytes() <= 0 )
            THROW_IO_ERROR( "LibSymbol does not contain any data" );

        {
            std::map<wxString, wxString> properties = reader.ReadProperties();
            int                          recordId = ALTIUM_PROPS_UTILS::ReadInt( properties, "RECORD", 0 );
            ALTIUM_SCH_RECORD            record = static_cast<ALTIUM_SCH_RECORD>( recordId );

            if( record != ALTIUM_SCH_RECORD::COMPONENT )
                THROW_IO_ERROR( "LibSymbol does not start with COMPONENT record" );

            symbols = ParseLibComponent( properties );
            kind = ALTIUM_COMPONENT_KIND::Read( properties );
        }

        auto handleBinaryPinLambda = [&]( const std::string& binaryData ) -> std::map<wxString, wxString>
        {
            std::map<wxString, wxString> result;

            ALTIUM_BINARY_READER binreader( binaryData );

            int32_t recordId = binreader.ReadInt32();

            if( recordId != static_cast<int32_t>( ALTIUM_SCH_RECORD::PIN ) )
                THROW_IO_ERROR( "Binary record missing PIN record" );

            result["RECORD"] = wxString::Format( "%d", recordId );
            binreader.ReadByte(); // unknown
            result["OWNERPARTID"] = wxString::Format( "%d", binreader.ReadInt16() );
            result["OWNERPARTDISPLAYMODE"] = wxString::Format( "%d", binreader.ReadByte() );
            result["SYMBOL_INNEREDGE"] = wxString::Format( "%d", binreader.ReadByte() );
            result["SYMBOL_OUTEREDGE"] = wxString::Format( "%d", binreader.ReadByte() );
            result["SYMBOL_INNER"] = wxString::Format( "%d", binreader.ReadByte() );
            result["SYMBOL_OUTER"] = wxString::Format( "%d", binreader.ReadByte() );
            result["TEXT"] = binreader.ReadShortPascalString();
            binreader.ReadByte(); // unknown
            result["ELECTRICAL"] = wxString::Format( "%d", binreader.ReadByte() );
            result["PINCONGLOMERATE"] = wxString::Format( "%d", binreader.ReadByte() );
            result["PINLENGTH"] = wxString::Format( "%d", binreader.ReadInt16() );
            result["LOCATION.X"] = wxString::Format( "%d", binreader.ReadInt16() );
            result["LOCATION.Y"] = wxString::Format( "%d", binreader.ReadInt16() );
            result["COLOR"] = wxString::Format( "%d", binreader.ReadInt32() );
            result["NAME"] = binreader.ReadShortPascalString();
            result["DESIGNATOR"] = binreader.ReadShortPascalString();
            result["SWAPIDGROUP"] = binreader.ReadShortPascalString();

            if( auto it = pinFracs.find( pin_index ); it != pinFracs.end() )
            {
                result["LOCATION.X_FRAC"] = wxString::Format( "%d", it->second.x_frac );
                result["LOCATION.Y_FRAC"] = wxString::Format( "%d", it->second.y_frac );
                result["PINLENGTH_FRAC"] = wxString::Format( "%d", it->second.len_frac );
            }

            std::string              partSeq = binreader.ReadShortPascalString(); // This is 'part|&|seq'
            std::vector<std::string> partSeqSplit = split( partSeq, "|" );

            if( partSeqSplit.size() == 3 )
            {
                result["PART"] = partSeqSplit[0];
                result["SEQ"] = partSeqSplit[2];
            }

            // Every pin record of Altium's own libraries ends with the pin's default value, a string that is most
            // often empty. A record that stops short of it is one Altium Designer cannot read ("Error
            // Reading/Writing", #941), so it is not read here either.
            try
            {
                result["DEFAULTVALUE"] = binreader.ReadShortPascalString();
            }
            catch( const std::out_of_range& )
            {
                THROW_IO_ERROR( _( "A pin record of the library ends before its default value." ) );
            }

            return result;
        };

        while( reader.GetRemainingBytes() > 0 )
        {
            std::map<wxString, wxString> properties = reader.ReadProperties( handleBinaryPinLambda );

            if( properties.empty() )
                continue;

            int               recordId = ALTIUM_PROPS_UTILS::ReadInt( properties, "RECORD", 0 );
            ALTIUM_SCH_RECORD record = static_cast<ALTIUM_SCH_RECORD>( recordId );

            switch( record )
            {
            case ALTIUM_SCH_RECORD::PIN:
                ParsePin( properties, symbols );
                pin_index++;
                break;

            case ALTIUM_SCH_RECORD::LABEL: ParseLabel( properties, symbols, fontSizes ); break;
            case ALTIUM_SCH_RECORD::BEZIER: ParseBezier( properties, symbols ); break;
            case ALTIUM_SCH_RECORD::POLYLINE: ParsePolyline( properties, symbols ); break;
            case ALTIUM_SCH_RECORD::POLYGON: ParsePolygon( properties, symbols ); break;
            case ALTIUM_SCH_RECORD::ELLIPSE: ParseEllipse( properties, symbols ); break;
            case ALTIUM_SCH_RECORD::PIECHART: ParsePieChart( properties, symbols ); break;
            case ALTIUM_SCH_RECORD::ROUND_RECTANGLE: ParseRoundRectangle( properties, symbols ); break;
            case ALTIUM_SCH_RECORD::ELLIPTICAL_ARC: ParseEllipticalArc( properties, symbols ); break;
            case ALTIUM_SCH_RECORD::ARC: ParseArc( properties, symbols ); break;
            case ALTIUM_SCH_RECORD::LINE: ParseLine( properties, symbols ); break;
            case ALTIUM_SCH_RECORD::RECTANGLE: ParseRectangle( properties, symbols ); break;
            case ALTIUM_SCH_RECORD::DESIGNATOR: ParseLibDesignator( properties, symbols, fontSizes ); break;
            case ALTIUM_SCH_RECORD::PARAMETER: ParseLibParameter( properties, symbols, fontSizes ); break;
            case ALTIUM_SCH_RECORD::TEXT_FRAME: ParseTextFrame( properties, symbols, fontSizes ); break;
            case ALTIUM_SCH_RECORD::IMPLEMENTATION: ParseImplementation( properties, symbols ); break;

            case ALTIUM_SCH_RECORD::IMPL_PARAMS: break;

            case ALTIUM_SCH_RECORD::MAP_DEFINER:
            case ALTIUM_SCH_RECORD::MAP_DEFINER_LIST: break;

            case ALTIUM_SCH_RECORD::IEEE_SYMBOL:
                // TODO: add support for these.  They are just drawn symbols, so we can probably hardcode
                break;

            case ALTIUM_SCH_RECORD::IMAGE:
                // TODO: Handle images once libedit supports them
                break;

            case ALTIUM_SCH_RECORD::IMPLEMENTATION_LIST:
                // Nothing for now.  TODO: Figure out how implementation lists are generated in libs
                break;

            default:
                m_errorMessages.emplace( wxString::Format( _( "Unknown or unexpected record id %d found in %s." ),
                                                           recordId, symbols[0]->GetName() ),
                                         RPT_SEVERITY_ERROR );
                break;
            }
        }

        if( reader.HasParsingError() )
            THROW_IO_ERROR( wxT( "stream was not parsed correctly!" ) );

        if( reader.GetRemainingBytes() != 0 )
            THROW_IO_ERROR( wxT( "stream is not fully parsed" ) );

        // A filled body keeps Altium's area colour; KiCad draws fills behind the symbol's other
        // items whatever their colour, so it need not become the theme's body background
        LIB_SYMBOL* symbol = symbols[0];
        fixupSymbolPinNameNumbers( symbol );
        applyLibComponentKind( kind, *symbol );

        SCH_FIELD& valField = symbol->GetValueField();

        if( valField.GetText().IsEmpty() )
            valField.SetText( name );

        symbol->SetName( name );
        ret[name] = symbol;
    }

    if( m_reporter )
    {
        for( const auto& [msg, severity] : m_errorMessages )
            m_reporter->Report( msg, severity );
    }

    m_errorMessages.clear();

    return ret;
}


LIB_SYMBOL* SCH_IO_ALTIUM::ParseLibRecords( const wxString&                                  aName,
                                            const std::vector<std::map<wxString, wxString>>& aRecords,
                                            std::vector<int>&                                aFontSizes )
{
    std::vector<LIB_SYMBOL*> symbols = ParseLibComponent( aRecords.at( 0 ) );

    for( size_t i = 1; i < aRecords.size(); i++ )
    {
        const std::map<wxString, wxString>& properties = aRecords[i];
        int                                 recordId = ALTIUM_PROPS_UTILS::ReadInt( properties, "RECORD", 0 );

        switch( static_cast<ALTIUM_SCH_RECORD>( recordId ) )
        {
        case ALTIUM_SCH_RECORD::PIN: ParsePin( properties, symbols ); break;
        case ALTIUM_SCH_RECORD::POLYLINE: ParsePolyline( properties, symbols ); break;
        case ALTIUM_SCH_RECORD::POLYGON: ParsePolygon( properties, symbols ); break;
        case ALTIUM_SCH_RECORD::ELLIPSE: ParseEllipse( properties, symbols ); break;
        case ALTIUM_SCH_RECORD::ARC: ParseArc( properties, symbols ); break;
        case ALTIUM_SCH_RECORD::ELLIPTICAL_ARC: ParseEllipticalArc( properties, symbols ); break;
        case ALTIUM_SCH_RECORD::LINE: ParseLine( properties, symbols ); break;
        case ALTIUM_SCH_RECORD::RECTANGLE: ParseRectangle( properties, symbols ); break;
        case ALTIUM_SCH_RECORD::DESIGNATOR: ParseLibDesignator( properties, symbols, aFontSizes ); break;
        case ALTIUM_SCH_RECORD::PARAMETER: ParseLibParameter( properties, symbols, aFontSizes ); break;
        case ALTIUM_SCH_RECORD::IMPLEMENTATION: ParseImplementation( properties, symbols ); break;

        default:
            m_errorMessages.emplace(
                    wxString::Format( _( "Unknown or unexpected record id %d found in %s." ), recordId, aName ),
                    RPT_SEVERITY_ERROR );
            break;
        }
    }

    LIB_SYMBOL* symbol = symbols[0];
    symbol->FixupDrawItems();
    fixupSymbolPinNameNumbers( symbol );
    applyLibComponentKind( ALTIUM_COMPONENT_KIND::Read( aRecords.at( 0 ) ), *symbol );

    SCH_FIELD& valField = symbol->GetValueField();

    if( valField.GetText().IsEmpty() )
        valField.SetText( aName );

    symbol->SetName( aName );
    return symbol;
}


CASE_INSENSITIVE_MAP<LIB_SYMBOL*> SCH_IO_ALTIUM::ParseProtel2LibFile( const wxString& aLibraryPath )
{
    wxFFile file( aLibraryPath, wxT( "rb" ) );

    if( !file.IsOpened() )
        THROW_IO_ERROR( wxString::Format( _( "Cannot open '%s'." ), aLibraryPath ) );

    std::vector<uint8_t> data( file.Length() );

    if( !data.empty() && file.Read( data.data(), data.size() ) != data.size() )
        THROW_IO_ERROR( wxString::Format( _( "Cannot read '%s'." ), aLibraryPath ) );

    ALTIUM_PROTEL2_SCHLIB             library( data );
    CASE_INSENSITIVE_MAP<LIB_SYMBOL*> ret;
    std::vector<int>                  fontSizes;

    for( const ALTIUM_PROTEL2_SYMBOL& entry : library.GetSymbols() )
    {
        if( m_reporter )
        {
            m_reporter->Report( wxString::Format( _( "Converting symbol '%s'" ), entry.m_Name ), RPT_SEVERITY_ACTION );
        }

        ret[entry.m_Name] = ParseLibRecords( entry.m_Name, entry.m_Records, fontSizes );
    }

    if( m_reporter )
    {
        for( const auto& [msg, severity] : m_errorMessages )
            m_reporter->Report( msg, severity );
    }

    m_errorMessages.clear();

    return ret;
}


long long SCH_IO_ALTIUM::getLibraryTimestamp( const wxString& aLibraryPath ) const
{
    wxFileName fn( aLibraryPath );

    if( fn.IsFileReadable() && fn.GetModificationTime().IsValid() )
        return fn.GetModificationTime().GetValue().GetValue();
    else
        return 0;
}


void SCH_IO_ALTIUM::ensureLoadedLibrary( const wxString&                    aLibraryPath,
                                         const std::map<std::string, UTF8>* aProperties [[maybe_unused]] )
{
    // Suppress font substitution warnings (RAII - automatically restored on scope exit)
    FONTCONFIG_REPORTER_SCOPE fontconfigScope( nullptr );

    if( m_libCache.count( aLibraryPath ) )
    {
        wxCHECK( m_timestamps.count( aLibraryPath ), /*void*/ );

        if( m_timestamps.at( aLibraryPath ) == getLibraryTimestamp( aLibraryPath ) )
            return;
    }

    std::vector<std::unique_ptr<ALTIUM_COMPOUND_FILE>> compoundFiles;

    wxFileName fileName( aLibraryPath );
    m_libName = fileName.GetName();

    try
    {
        if( ALTIUM_PROTEL2_SCHLIB::IsProtel2SchLib( aLibraryPath ) )
        {
            // The format before Altium's compound files
            m_isIntLib = false;

            CASE_INSENSITIVE_MAP<LIB_SYMBOL*> parsed = ParseProtel2LibFile( aLibraryPath );

            // a library that changed on disk replaces the symbols read before
            for( auto& [name, symbol] : m_libCache[aLibraryPath] )
                delete symbol;

            m_libCache[aLibraryPath] = std::move( parsed );
            m_timestamps[aLibraryPath] = getLibraryTimestamp( aLibraryPath );
            return;
        }

        if( aLibraryPath.Lower().EndsWith( wxS( ".schlib" ) ) )
        {
            m_isIntLib = false;

            compoundFiles.push_back( std::make_unique<ALTIUM_COMPOUND_FILE>( aLibraryPath ) );
        }
        else if( aLibraryPath.Lower().EndsWith( wxS( ".intlib" ) ) )
        {
            m_isIntLib = true;

            std::unique_ptr<ALTIUM_COMPOUND_FILE> intCom = std::make_unique<ALTIUM_COMPOUND_FILE>( aLibraryPath );

            std::map<wxString, const CFB::COMPOUND_FILE_ENTRY*> schLibFiles = intCom->EnumDir( L"SchLib" );

            for( const auto& [schLibName, cfe] : schLibFiles )
            {
                std::unique_ptr<ALTIUM_COMPOUND_FILE> decodedStream = std::make_unique<ALTIUM_COMPOUND_FILE>();

                if( intCom->DecodeIntLibStream( *cfe, decodedStream.get() ) )
                    compoundFiles.emplace_back( std::move( decodedStream ) );
            }
        }

        CASE_INSENSITIVE_MAP<LIB_SYMBOL*>& cacheMapRef = m_libCache[aLibraryPath];

        for( const std::unique_ptr<ALTIUM_COMPOUND_FILE>& altiumSchFilePtr : compoundFiles )
        {
            CASE_INSENSITIVE_MAP<LIB_SYMBOL*> parsed = ParseLibFile( *altiumSchFilePtr );
            cacheMapRef.insert( parsed.begin(), parsed.end() );
        }

        m_timestamps[aLibraryPath] = getLibraryTimestamp( aLibraryPath );
    }
    catch( const CFB::CFBException& exception )
    {
        THROW_IO_ERROR( exception.what() );
    }
    catch( const std::exception& exc )
    {
        THROW_IO_ERRORF( _( "Error parsing Altium library: %s" ), exc.what() );
    }
}


void SCH_IO_ALTIUM::ParseLibHeader( const ALTIUM_COMPOUND_FILE& aAltiumSchFile, std::vector<int>& aFontSizes )
{
    const CFB::COMPOUND_FILE_ENTRY* file = aAltiumSchFile.FindStream( { "FileHeader" } );

    if( file == nullptr )
        THROW_IO_ERROR( wxT( "FileHeader not found" ) );

    ALTIUM_BINARY_PARSER reader( aAltiumSchFile, file );

    if( reader.GetRemainingBytes() <= 0 )
        THROW_IO_ERROR( wxT( "FileHeader does not contain any data" ) );

    std::map<wxString, wxString> properties = reader.ReadProperties();

    wxString libtype = ALTIUM_PROPS_UTILS::ReadString( properties, "HEADER", "" );

    if( libtype.CmpNoCase( "Protel for Windows - Schematic Library Editor Binary File Version 5.0" ) )
        THROW_IO_ERROR( _( "Expected Altium Schematic Library file version 5.0" ) );

    // A library's header carries a font table as a sheet's does; Altium draws a library's pins in
    // its first font, as it would a sheet's system font
    std::map<wxString, wxString> fontTable = properties;
    fontTable[wxS( "RECORD" )] = wxString::Format( wxS( "%d" ), static_cast<int>( ALTIUM_SCH_RECORD::SHEET ) );
    fontTable.erase( wxS( "SYSTEMFONT" ) );
    m_altiumSheet = std::make_unique<ASCH_SHEET>( fontTable );

    for( auto& [key, value] : properties )
    {
        wxString upperKey = key.Upper();
        wxString remaining;

        if( upperKey.StartsWith( "SIZE", &remaining ) )
        {
            if( !remaining.empty() )
            {
                int ind = wxAtoi( remaining );

                if( ind < 1 )
                    continue;

                if( static_cast<int>( aFontSizes.size() ) < ind )
                    aFontSizes.resize( ind );

                // Altium stores in pt.  1 pt = 1/72 inch.  1 mil = 1/1000 inch.
                int scaled = schIUScale.MilsToIU( wxAtoi( value ) * 72.0 / 10.0 );
                aFontSizes[ind - 1] = scaled;
            }
        }
    }
}


void SCH_IO_ALTIUM::doEnumerateSymbolLib( const wxString& aLibraryPath, const std::map<std::string, UTF8>* aProperties,
                                          std::function<void( const wxString&, LIB_SYMBOL* )> aInserter )
{
    ensureLoadedLibrary( aLibraryPath, aProperties );

    bool powerSymbolsOnly = ( aProperties && aProperties->contains( SYMBOL_LIBRARY_ADAPTER::PropPowerSymsOnly ) );

    auto it = m_libCache.find( aLibraryPath );

    if( it != m_libCache.end() )
    {
        for( auto& [libnameStr, libSymbol] : it->second )
        {
            if( powerSymbolsOnly && !libSymbol->IsPower() )
                continue;

            aInserter( libnameStr, libSymbol );
        }
    }
}


void SCH_IO_ALTIUM::EnumerateSymbolLib( wxArrayString& aSymbolNameList, const wxString& aLibraryPath,
                                        const std::map<std::string, UTF8>* aProperties )
{
    doEnumerateSymbolLib( aLibraryPath, aProperties,
                          [&]( const wxString& aStr, LIB_SYMBOL* )
                          {
                              aSymbolNameList.Add( aStr );
                          } );
}


void SCH_IO_ALTIUM::EnumerateSymbolLib( std::vector<LIB_SYMBOL*>& aSymbolList, const wxString& aLibraryPath,
                                        const std::map<std::string, UTF8>* aProperties )
{
    doEnumerateSymbolLib( aLibraryPath, aProperties,
                          [&]( const wxString&, LIB_SYMBOL* aSymbol )
                          {
                              aSymbolList.emplace_back( aSymbol );
                          } );
}


LIB_SYMBOL* SCH_IO_ALTIUM::LoadSymbol( const wxString& aLibraryPath, const wxString& aAliasName,
                                       const std::map<std::string, UTF8>* aProperties )
{
    ensureLoadedLibrary( aLibraryPath, aProperties );

    auto it = m_libCache.find( aLibraryPath );

    if( it != m_libCache.end() )
    {
        auto it2 = it->second.find( aAliasName );

        if( it2 != it->second.end() )
            return it2->second;
    }

    return nullptr;
}


bool SCH_IO_ALTIUM::IsLibraryWritable( const wxString& aLibraryPath )
{
    return aLibraryPath.Lower().EndsWith( wxS( ".schlib" ) );
}


void SCH_IO_ALTIUM::writeLibraryCache( const wxString& aLibraryPath, const wxString& aFileName )
{
    auto cached = m_libCache.find( aLibraryPath );

    if( cached == m_libCache.end() )
        THROW_IO_ERROR( wxString::Format( _( "Library '%s' is not loaded." ), aLibraryPath ) );

    std::vector<const LIB_SYMBOL*> symbols;

    for( const auto& [name, symbol] : cached->second )
        symbols.push_back( symbol );

    ALTIUM_SCHLIB_WRITER().Write( aFileName, symbols );

    if( aFileName == aLibraryPath )
        m_timestamps[aLibraryPath] = getLibraryTimestamp( aLibraryPath );
}


void SCH_IO_ALTIUM::SaveLibrary( const wxString& aFileName, const std::map<std::string, UTF8>* aProperties )
{
    ensureLoadedLibrary( aFileName, aProperties );
    writeLibraryCache( aFileName, aFileName );
}


void SCH_IO_ALTIUM::SaveSymbol( const wxString& aLibraryPath, std::unique_ptr<LIB_SYMBOL> aSymbol,
                                const std::map<std::string, UTF8>* aProperties )
{
    if( !IsLibraryWritable( aLibraryPath ) )
        THROW_IO_ERROR( wxString::Format( _( "Cannot write '%s': only schematic libraries (.SchLib) can be written." ),
                                          aLibraryPath ) );

    if( wxFileExists( aLibraryPath ) )
        ensureLoadedLibrary( aLibraryPath, aProperties );

    CASE_INSENSITIVE_MAP<LIB_SYMBOL*>& library = m_libCache[aLibraryPath];

    if( auto existing = library.find( aSymbol->GetName() ); existing != library.end() )
    {
        delete existing->second;
        library.erase( existing );
    }

    wxString name = aSymbol->GetName();
    library[name] = aSymbol.release();

    writeLibraryCache( aLibraryPath, aLibraryPath );
}


void SCH_IO_ALTIUM::DeleteSymbol( const wxString& aLibraryPath, const wxString& aSymbolName,
                                  const std::map<std::string, UTF8>* aProperties )
{
    if( !IsLibraryWritable( aLibraryPath ) )
        THROW_IO_ERROR( wxString::Format( _( "Cannot write '%s': only schematic libraries (.SchLib) can be written." ),
                                          aLibraryPath ) );

    ensureLoadedLibrary( aLibraryPath, aProperties );

    CASE_INSENSITIVE_MAP<LIB_SYMBOL*>& library = m_libCache[aLibraryPath];
    auto                               existing = library.find( aSymbolName );

    if( existing == library.end() )
        THROW_IO_ERROR( wxString::Format( _( "Symbol '%s' is not in library '%s'." ), aSymbolName, aLibraryPath ) );

    delete existing->second;
    library.erase( existing );

    writeLibraryCache( aLibraryPath, aLibraryPath );
}


void SCH_IO_ALTIUM::SaveSchematicFile( const wxString& aFileName, SCH_SHEET* aSheet, SCHEMATIC* aSchematic,
                                       const std::map<std::string, UTF8>* /* aProperties */ )
{
    wxCHECK( aSheet && aSchematic, /* void */ );

    ALTIUM_SCHDOC_WRITER().WriteHierarchy( aFileName, aSheet, *aSchematic );
}
