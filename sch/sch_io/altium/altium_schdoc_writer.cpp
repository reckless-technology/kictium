/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a schematic document and the record vocabulary of
 * its sheet, wire, port and power port records, re-implemented here from reading its SchDoc writer.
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

#include "altium_schdoc_writer.h"
#include <io/altium/altium_project_file.h>

#include <set>
#include <tuple>

#include <magic_enum.hpp>
#include <wx/filename.h>

#include <drawing_sheet/ds_data_item.h>
#include <drawing_sheet/ds_data_model.h>
#include <drawing_sheet/ds_draw_item.h>
#include <lib_id.h>
#include <project.h>
#include <page_info.h>
#include <erc/erc_settings.h>
#include <schematic.h>
#include <schematic_settings.h>
#include <string_utils.h>
#include <sch_bus_entry.h>
#include <sch_junction.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_no_connect.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <sch_textbox.h>
#include <title_block.h>

#include "altium_parser_sch.h"
#include "altium_schematic_links.h"
#include "altium_sheet_links.h"
#include "altium_sheet_nets.h"
#include "altium_writer_common.h"

using namespace ALTIUM_WRITING;

namespace
{

constexpr int RECORD_SHEET_SYMBOL = 15;
constexpr int RECORD_SHEET_ENTRY = 16;
constexpr int RECORD_POWER_PORT = 17;
constexpr int RECORD_PORT = 18;
constexpr int RECORD_NO_ERC = 22;
constexpr int RECORD_NET_LABEL = 25;
constexpr int RECORD_BUS = 26;
constexpr int RECORD_WIRE = 27;
constexpr int RECORD_TEXT_FRAME = 28;
constexpr int RECORD_JUNCTION = 29;
constexpr int RECORD_SHEET = 31;
constexpr int RECORD_SHEET_NAME = 32;
constexpr int RECORD_FILE_NAME = 33;
constexpr int RECORD_BUS_ENTRY = 37;
constexpr int RECORD_TEMPLATE = 39;
constexpr int RECORD_HARNESS_CONNECTOR = 215;
constexpr int RECORD_HARNESS_ENTRY = 216;
constexpr int RECORD_HARNESS_TYPE = 217;
constexpr int RECORD_SIGNAL_HARNESS = 218;

constexpr int WIRE_COLOR = 0x800000; // Altium's dark blue, the importer's default for a wire

constexpr int PORT_BORDER_COLOR = 0x000080; // Altium's dark red, the border of the ports and sheet entries it places
constexpr int PORT_FILL_COLOR = 0x80FFFF;   // and the pale yellow it fills them with
constexpr int JUNCTION_COLOR = 0x000080;    // and of its junctions
constexpr int POWER_PORT_COLOR = 0x000080;  // and of its power ports

/// The page sizes of Altium's standard sheets, in its units of 10 mil, by its sheet style number
struct STANDARD_SHEET
{
    int m_style;
    int m_width;
    int m_height;
};

constexpr STANDARD_SHEET STANDARD_SHEETS[] = {
    { 0, 1150, 760 },   { 1, 1550, 1110 },  { 2, 2230, 1570 },  { 3, 3150, 2230 }, { 4, 4460, 3150 },
    { 5, 950, 750 },    { 6, 1500, 950 },   { 7, 2000, 1500 },  { 8, 3200, 2000 }, { 9, 4200, 3200 },
    { 10, 1100, 850 },  { 11, 1400, 850 },  { 12, 1700, 1100 }, { 13, 990, 790 },  { 14, 1540, 990 },
    { 15, 2060, 1560 }, { 16, 3260, 2060 }, { 17, 4280, 3280 },
};

/// The style Altium writes for a sheet of its own size, which for a custom one is the last it was based on
constexpr int CUSTOM_SHEET_STYLE = 12;

/// The number of the sheet's system font, the first of its table
constexpr int SYSTEM_FONT_ID = 1;

/// The color the lines of Altium's own legacy templates (.dot) are drawn in: blue, as a BGR integer
constexpr int LEGACY_TEMPLATE_LINE_COLOR = 16711680;

/// The width of Altium's own sheet border, in units of 10 mil
constexpr int BORDER_MARGIN = 20;

/// The sheet's system parameters in the order Altium writes them, with the KiCad title block field each takes ("" for
/// none). A parameter that has no value says "*", as every one of Altium's own does until it is given one.
struct SHEET_PARAMETER
{
    const char* m_name;
    const char* m_variable;
    bool        m_isProjectOnly = false; ///< the sheet's own value is never written, only "use the project's"
};

constexpr SHEET_PARAMETER SHEET_PARAMETERS[] = {
    { "CurrentTime", "" },
    { "CurrentDate", "" },
    { "Time", "" },
    { "Date", "ISSUE_DATE" },
    { "DocumentFullPathAndName", "" },
    { "DocumentName", "" },
    { "ModifiedDate", "" },
    { "ApprovedBy", "COMMENT8" },
    { "CheckedBy", "COMMENT7" },
    { "Author", "" },
    { "CompanyName", "COMPANY", true },
    { "DrawnBy", "COMMENT6" },
    { "Engineer", "COMMENT9" },
    { "Organization", "COMPANY" },
    { "Address1", "COMMENT2" },
    { "Address2", "COMMENT3" },
    { "Address3", "COMMENT4" },
    { "Address4", "COMMENT5" },
    { "Title", "TITLE" },
    { "DocumentNumber", "COMMENT1" },
    { "Revision", "REVISION" },
    { "SheetNumber", "#" },
    { "SheetTotal", "##" },
    { "Rule", "" },
    { "ImagePath", "" },
    { "ProjectName", "" },
    { "Application_BuildNumber", "" },
};

/// Altium's name for the special string a KiCad drawing sheet variable stands for
wxString altiumSpecialStringOf( const wxString& aVariable )
{
    static const std::map<wxString, wxString> names = {
        { wxS( "COMPANY" ), wxS( "ORGANIZATION" ) }, { wxS( "COMMENT1" ), wxS( "DOCUMENTNUMBER" ) },
        { wxS( "COMMENT2" ), wxS( "ADDRESS1" ) },    { wxS( "COMMENT3" ), wxS( "ADDRESS2" ) },
        { wxS( "COMMENT4" ), wxS( "ADDRESS3" ) },    { wxS( "COMMENT5" ), wxS( "ADDRESS4" ) },
        { wxS( "COMMENT6" ), wxS( "DRAWNBY" ) },     { wxS( "COMMENT7" ), wxS( "CHECKEDBY" ) },
        { wxS( "COMMENT8" ), wxS( "APPROVEDBY" ) },  { wxS( "COMMENT9" ), wxS( "ENGINEER" ) },
    };

    auto found = names.find( aVariable );
    return found == names.end() ? aVariable : found->second;
}

/// A drawing sheet text with its variables named as Altium names them: "${COMMENT1}" is "=DocumentNumber"
wxString altiumDrawingSheetText( const wxString& aText )
{
    wxString text = aText;
    wxString result;

    for( size_t i = 0; i < text.length(); i++ )
    {
        size_t end = wxString::npos;

        if( text[i] == '$' && i + 1 < text.length() && text[i + 1] == '{' )
            end = text.find( '}', i );

        if( end == wxString::npos )
        {
            result += text[i];
            continue;
        }

        result += wxS( "${" ) + altiumSpecialStringOf( text.substr( i + 2, end - i - 2 ) ) + wxS( "}" );
        i = end;
    }

    return altiumSpecialText( result );
}

/// The names an Altium special string reads: "='Rev: '+REVISION" reads REVISION. A text that is not one reads none.
std::vector<wxString> specialStringNames( const wxString& aText )
{
    std::vector<wxString> names;

    if( !aText.StartsWith( wxS( "=" ) ) )
        return names;

    wxString name;
    bool     isQuoted = false;

    for( size_t i = 1; i < aText.length(); i++ )
    {
        wxUniChar character = aText[i];

        if( character == '\'' )
        {
            isQuoted = !isQuoted;
        }
        else if( !isQuoted && character == '+' )
        {
            if( !name.empty() )
                names.push_back( name );

            name.clear();
        }
        else if( !isQuoted )
        {
            name += character;
        }
    }

    if( !name.empty() )
        names.push_back( name );

    return names;
}


/// True for a power symbol that names a net, which is written as a power port and not as a part
static bool isPowerPort( const SCH_SYMBOL& aSymbol )
{
    if( !aSymbol.IsPower() || !aSymbol.GetLibSymbolRef() )
        return false;

    // A power flag is a power symbol too, but names no net
    std::vector<SCH_PIN*> pins = aSymbol.GetLibPins();
    return pins.size() == 1 && pins[0]->GetType() == ELECTRICAL_PINTYPE::PT_POWER_IN;
}


/// Builds the records of one sheet in the order the importer reads them: its index is the owner others name
class SHEET_BUILDER
{
public:
    SHEET_BUILDER( const SCH_SCREEN& aScreen, const std::vector<SCH_ITEM*>& aAdded, const SCH_SHEET_PATH& aPath,
                   const SCHEMATIC& aSchematic, const std::map<const SCH_SCREEN*, wxString>& aSheetFiles,
                   const wxString& aFontFace, ALTIUM_SCHDOC_WRITER::OMISSIONS& aOmissions, bool aIsShared, bool aIsFlat,
                   bool aDoesWriteDrawingSheet, bool aIsGridVisible, int aSheetColor, int aHotSpotGridSize,
                   ALTIUM_HARNESS_TYPES& aHarnessTypes, const ALTIUM_UNIQUE_IDS& aIds,
                   const std::set<const SCH_ITEM*>& aNetLabels, const std::set<const SCH_ITEM*>& aLeftOut ) :
            m_screen( aScreen ),
            m_drawing( aScreen, aAdded, aLeftOut ),
            m_path( aPath ),
            m_schematic( aSchematic ),
            m_sheetFiles( aSheetFiles ),
            m_fonts( aFontFace.IsEmpty() ? wxString( SYSTEM_FONT_FACE ) : aFontFace ),
            m_omissions( aOmissions ),
            m_isShared( aIsShared ),
            m_isFlat( aIsFlat ),
            m_doesWriteDrawingSheet( aDoesWriteDrawingSheet ),
            m_isGridVisible( aIsGridVisible ),
            m_sheetColor( aSheetColor ),
            m_hotSpotGridSize( aHotSpotGridSize ),
            m_harnessTypes( &aHarnessTypes ),
            m_ids( aIds ),
            m_netLabels( aNetLabels )
    {
        // The importer puts Altium's origin at the page's bottom edge, to a step of the connection grid
        int gridPitch = std::max( 1, aSchematic.Settings().m_ConnectionGridSize );
        int pageHeight = aScreen.GetPageSettings().GetHeightIU( schIUScale.IU_PER_MILS );
        m_sheetHeight = ( pageHeight / gridPitch ) * gridPitch;

        // The sheet snaps to the project's own connection grid, in Altium's units of 10 mil
        int gridMils =
                static_cast<int>( std::lround( aSchematic.Settings().m_ConnectionGridSize / schIUScale.IU_PER_MILS ) );
        m_snapGridUnits = std::max( 1, gridMils / 10 );

        // Altium's sizes are in units of 10 mil
        const int widthUnits = static_cast<int>( std::lround( aScreen.GetPageSettings().GetWidthMils() / 10.0 ) );
        const int heightUnits = static_cast<int>( std::lround( aScreen.GetPageSettings().GetHeightMils() / 10.0 ) );

        for( const STANDARD_SHEET& standard : STANDARD_SHEETS )
        {
            if( standard.m_width == widthUnits && standard.m_height == heightUnits )
            {
                m_border.m_isCustomSize = false;
                m_border.m_sheetStyle = standard.m_style;
                break;
            }
        }
    }

    std::vector<uint8_t> Build()
    {
        m_harnesses = AltiumSheetHarnesses( m_drawing, m_schematic, portLabels(), *m_harnessTypes );

        for( const auto& [name, count] : m_harnesses.m_notKept )
            omit( std::string( name.utf8_str() ), count );

        addSheet();
        addDrawingSheet();
        addTitleBlock();
        addWires();
        addBuses();
        addBusEntries();
        addJunctions();
        addNoConnects();
        addLabels();
        addJoinLabels();
        addSymbols();
        addSheetSymbols();
        addHarnesses();
        addTexts();
        addGraphics();
        addOmissions();

        return m_data;
    }

    size_t RecordCount() const { return m_recordCount; }

    /// The records of the "Additional" stream, which holds the signal harnesses, after its header
    const std::vector<uint8_t>& AdditionalData() const { return m_additionalData; }

    size_t AdditionalCount() const { return m_additionalCount; }

    const FONT_TABLE& Fonts() const { return m_fonts; }

private:
    void omit( const std::string& aKind, int aCount = 1 ) { m_omissions[aKind] += aCount; }

    /// Adds the record to the "Additional" stream and returns its index there
    int addAdditional( const TEXT_RECORD& aRecord )
    {
        std::vector<uint8_t> block = aRecord.ToBlock();
        m_additionalData.insert( m_additionalData.end(), block.begin(), block.end() );
        return static_cast<int>( m_additionalCount++ );
    }

    /// The labels of the sheet which are written as ports
    std::vector<const SCH_ITEM*> portLabels() const
    {
        std::vector<const SCH_ITEM*> ports;

        for( const SCH_ITEM* item : m_drawing.OfType( SCH_HIER_LABEL_T ) )
            ports.push_back( item );

        for( const SCH_ITEM* item : m_drawing.OfType( SCH_GLOBAL_LABEL_T ) )
        {
            if( isWrittenAsPort( *item ) )
                ports.push_back( item );
        }

        return ports;
    }

    /// A global label is a port where sheet entries join it to other sheets
    bool isWrittenAsPort( const SCH_ITEM& aLabel ) const { return !m_isFlat && !m_netLabels.count( &aLabel ); }

    /// Adds the record and returns its index
    int addRecord( const TEXT_RECORD& aRecord )
    {
        std::vector<uint8_t> block = aRecord.ToBlock();
        m_data.insert( m_data.end(), block.begin(), block.end() );
        return static_cast<int>( m_recordCount++ );
    }

    void addBytes( const std::vector<uint8_t>& aBytes, size_t aRecords )
    {
        m_data.insert( m_data.end(), aBytes.begin(), aBytes.end() );
        m_recordCount += aRecords;
    }

    /// A coordinate as it is written, in the fraction's own steps of Altium's unit
    static int64_t written( int aInternalUnits )
    {
        const SPLIT_COORDINATE split = splitCoordinate( onImportGrid( aInternalUnits ) );
        return int64_t( split.m_whole ) * FRACTION_DIVISOR + split.m_fraction;
    }

    /// A length given in those steps
    static void addLength( TEXT_RECORD& aRecord, const std::string& aKey, int64_t aLength )
    {
        aRecord.AddInt( aKey, static_cast<int>( aLength / FRACTION_DIVISOR ) );

        if( aLength % FRACTION_DIVISOR )
            aRecord.AddInt( aKey + "_Frac", static_cast<int>( aLength % FRACTION_DIVISOR ) );
    }

    /// A point of the sheet, in KiCad's coordinates, as Altium states it
    void addPoint( TEXT_RECORD& aRecord, const std::string& aKeyX, const std::string& aKeyY,
                   const VECTOR2I& aPoint ) const
    {
        aRecord.AddPoint( aKeyX, aKeyY, VECTOR2I( aPoint.x, aPoint.y - m_sheetHeight ) );
    }

    void addVertices( TEXT_RECORD& aRecord, const std::vector<VECTOR2I>& aPoints ) const
    {
        aRecord.AddInt( "LocationCount", static_cast<int>( aPoints.size() ) );

        for( size_t i = 0; i < aPoints.size(); i++ )
        {
            std::string number = std::to_string( i + 1 );
            addPoint( aRecord, "X" + number, "Y" + number, aPoints[i] );
        }
    }

    /// The sheet record is the first, index 0: it is made last, with the font table the other records fill
    void addSheet() { m_recordCount++; }

    std::vector<uint8_t> sheetRecord() const
    {
        const PAGE_INFO& page = m_screen.GetPageSettings();

        TEXT_RECORD record( RECORD_SHEET );
        record.AddInt( "FontIdCount", static_cast<int>( m_fonts.Fonts().size() ) );

        for( size_t i = 0; i < m_fonts.Fonts().size(); i++ )
        {
            std::string              number = std::to_string( i + 1 );
            const ALTIUM_TEXT_STYLE& font = m_fonts.Fonts()[i];

            record.AddCoordinate( "Size" + number, font.m_cellHeight );

            // Every font is named: one with no face of its own is drawn in Altium's system font, Arial
            record.AddString( "FontName" + number, font.m_face.IsEmpty() ? wxString( SYSTEM_FONT_FACE ) : font.m_face );

            record.AddBool( "Italic" + number, font.m_isItalic );
            record.AddBool( "Bold" + number, font.m_isBold );
        }

        record.AddInt( "SystemFont", 1 );
        record.AddRaw( "UseMBCS", "T" );
        record.AddRaw( "IsBOC", "T" );
        record.AddRaw( "HotSpotGridOn", "T" );
        record.AddInt( "HotSpotGridSize", m_hotSpotGridSize );

        record.AddInt( "SheetStyle", m_border.m_sheetStyle );

        if( m_border.m_isOn )
            record.AddRaw( "BorderOn", "T" );

        record.AddRaw( "SnapGridOn", "T" );
        record.AddInt( "SnapGridSize", m_snapGridUnits );

        if( m_isGridVisible )
            record.AddRaw( "VisibleGridOn", "T" );

        record.AddRaw( "VisibleGridSize", "10" );
        record.AddInt( "AreaColor", m_sheetColor );

        // A page of the size of one of Altium's sheets is that sheet; any other is a custom one of exactly its size
        if( m_border.m_isCustomSize )
            record.AddRaw( "UseCustomSheet", "T" );

        record.AddCoordinate( "CustomX", page.GetWidthIU( schIUScale.IU_PER_MILS ) );
        record.AddCoordinate( "CustomY", page.GetHeightIU( schIUScale.IU_PER_MILS ) );

        if( m_border.m_isOn )
        {
            record.AddInt( "CustomXZones", m_border.m_columns );
            record.AddInt( "CustomYZones", m_border.m_rows );
            record.AddInt( "CustomMarginWidth", BORDER_MARGIN );
        }

        if( m_border.m_isTemplated )
            record.AddRaw( "ShowTemplateGraphics", "T" );

        if( !m_border.m_templateFile.IsEmpty() )
            record.AddString( "TemplateFileName", m_border.m_templateFile );

        record.AddInt( "WorkspaceOrientation", 0 );

        return record.ToBlock();
    }

    /**
     * One of the sheet's own parameters: Altium states them with no owner and keeps them hidden. One with no value
     * says "*", as all of Altium's own do until they are given one: a parameter with no text at all is one Altium
     * does not resolve a special string to, and the title block showed "=ORGANIZATION" and the like (#942).
     */
    void addSheetParameter( const wxString& aName, const wxString& aText )
    {
        TEXT_RECORD record( RECORD_PARAMETER );
        record.AddInt( "IndexInSheet", m_sheetParameterCount++ );
        record.AddInt( "OwnerPartId", -1 );
        record.AddInt( "Color", 0x800000 );
        record.AddInt( "FontID", 1 );
        record.AddBool( "IsHidden", true );

        record.AddString( "Text", aText.IsEmpty() ? wxString( wxS( "*" ) ) : UnescapeString( aText ) );
        record.AddString( "Name", UnescapeString( aName ) );
        record.AddRaw( "ReadOnlyState", "1" );
        addRecord( record );
    }

    /// A page number that stands for none: KiCad's placeholder
    static bool isUnnumbered( const wxString& aPageNumber ) { return aPageNumber == wxS( "#" ); }

    /**
     * The number the sheet is given: its page number, or for a sheet that has none the lowest number the other
     * sheets leave free, the sheets without one taking them in the order of the hierarchy.
     */
    wxString sheetNumber() const
    {
        wxString number = m_path.GetPageNumber();

        if( !isUnnumbered( number ) )
            return number;

        std::set<wxString>          taken;
        std::vector<SCH_SHEET_PATH> unnumbered;

        for( const SCH_SHEET_PATH& path : m_schematic.Hierarchy() )
        {
            if( isUnnumbered( path.GetPageNumber() ) )
                unnumbered.push_back( path );
            else
                taken.insert( path.GetPageNumber() );
        }

        int candidate = 1;

        for( const SCH_SHEET_PATH& path : unnumbered )
        {
            while( taken.count( wxString::Format( wxS( "%d" ), candidate ) ) )
                candidate++;

            if( path.Path() == m_path.Path() )
                return wxString::Format( wxS( "%d" ), candidate );

            candidate++;
        }

        return number;
    }

    /// What a title block variable of KiCad's holds on this sheet
    wxString titleBlockValue( const std::string& aVariable ) const
    {
        const TITLE_BLOCK& titleBlock = m_screen.GetTitleBlock();

        if( aVariable == "TITLE" )
            return titleBlock.GetTitle();

        if( aVariable == "REVISION" )
            return titleBlock.GetRevision();

        if( aVariable == "ISSUE_DATE" )
            return titleBlock.GetDate();

        if( aVariable == "COMPANY" )
            return titleBlock.GetCompany();

        if( aVariable == "#" )
            return sheetNumber();

        if( aVariable == "##" )
            return wxString::Format( wxS( "%d" ), static_cast<int>( m_schematic.Hierarchy().size() ) );

        if( aVariable.size() == 8 && aVariable.compare( 0, 7, "COMMENT" ) == 0 )
            return titleBlock.GetComment( aVariable[7] - '1' );

        return wxEmptyString;
    }

    /// True where the sheet carries a parameter of the name: one of Altium's own or one of the project's text variables
    bool isSheetParameter( const wxString& aName ) const
    {
        for( const SHEET_PARAMETER& parameter : SHEET_PARAMETERS )
        {
            if( aName.CmpNoCase( wxString::FromUTF8( parameter.m_name ) ) == 0 )
                return true;
        }

        for( const auto& [name, value] : m_schematic.Project().GetTextVars() )
        {
            if( aName.CmpNoCase( name ) == 0 )
                return true;
        }

        return false;
    }

    /// Every title block field and text variable of the design as a sheet parameter, as Altium keeps them
    void addTitleBlock()
    {
        std::set<wxString> written;

        for( const SHEET_PARAMETER& parameter : SHEET_PARAMETERS )
        {
            wxString name = wxString::FromUTF8( parameter.m_name );
            wxString value = titleBlockValue( parameter.m_variable );
            value.Trim( true ).Trim( false );

            // The company is the sheet's Organization: the originals leave CompanyName at "*" even where
            // Organization is set, so the name is written once, where the title block reads it from
            if( parameter.m_isProjectOnly )
                value.clear();

            addSheetParameter( name, value );
            written.insert( name.Upper() );
        }

        // The project's text variables are parameters of every sheet, in the case they were named in
        for( const auto& [name, value] : m_schematic.Project().GetTextVars() )
        {
            if( name.IsEmpty() || !written.insert( name.Upper() ).second )
                continue;

            addSheetParameter( name, value );
        }
    }

    /// The border Altium draws itself, found from what the drawing sheet holds
    struct BORDER
    {
        bool     m_isOn = false;
        bool     m_isCustomSize = true;
        bool     m_isTemplated = false;
        int      m_sheetStyle = CUSTOM_SHEET_STYLE;
        int      m_columns = 0;
        int      m_rows = 0;
        wxString m_templateFile;
    };

    /// The Altium template a drawing sheet of the given file name stands for, which is its own name less the
    /// hash KiCad's importer adds to tell two of one name apart
    static wxString templateOf( const wxString& aDrawingSheetName )
    {
        wxString name = aDrawingSheetName.AfterLast( '/' ).AfterLast( '\\' );

        if( name.Lower().EndsWith( wxS( ".kicad_wks" ) ) )
            name = name.Left( name.length() - 10 );

        if( name.length() > 9 && name[name.length() - 9] == '-'
            && name.Right( 8 ).find_first_not_of( wxS( "0123456789abcdef" ) ) == wxString::npos )
        {
            name = name.Left( name.length() - 9 );
        }

        static const std::map<wxString, wxString> templates = {
            { wxS( "letter" ), wxS( "letter.SchDot" ) },
            { wxS( "11x17" ), wxS( "11x17.SchDot" ) },
            { wxS( "a3" ), wxS( "a3.dot" ) },
            { wxS( "a4" ), wxS( "a4.dot" ) },
        };

        auto found = templates.find( name.Lower() );

        if( found != templates.end() )
            return found->second;

        return wxString();
    }

    /**
     * The template of an Altium sheet size: the drawing sheet of a design whose template Altium embedded under a
     * temporary name of its own ("Pro3C.tmp") has lost the template's name, and the size of a sheet that is one of
     * Altium's own says which it was.
     */
    static wxString templateOfPage( const wxString& aDrawingSheetName, int aSheetStyle )
    {
        wxString name = aDrawingSheetName.AfterLast( '/' ).AfterLast( '\\' );

        if( !name.StartsWith( wxS( "protel-Pro" ) ) )
            return wxString();

        switch( aSheetStyle )
        {
        case 0: return wxS( "a4.dot" );
        case 1: return wxS( "a3.dot" );
        case 10: return wxS( "letter.SchDot" );
        case 12: return wxS( "11x17.SchDot" );
        default: return wxString();
        }
    }

    /**
     * The drawing sheet is the sheet's border and title block. Where it has the frame Altium draws for a sheet with
     * its border on (an outer and an inner rectangle 200 mil in, with ticks and zone names between them, which is
     * what the importer makes of Altium's own), that frame is Altium's and only its zones are said; everything else
     * is written as the records of a template, which Altium keeps in a document as it keeps its own. A drawing sheet
     * of any other frame is written whole, with the border off.
     */
    void addDrawingSheet()
    {
        if( !m_doesWriteDrawingSheet )
            return;

        DS_DRAW_ITEM_LIST list( schIUScale );
        list.SetPageNumber( sheetNumber() );
        list.SetSheetCount( static_cast<int>( m_schematic.Hierarchy().size() ) );
        list.SetFileName( m_screen.GetFileName() );
        list.SetIsFirstPage( m_path.GetVirtualPageNumber() == 1 );
        list.SetProject( &m_schematic.Project() );

        if( m_path.size() )
        {
            list.SetSheetName( m_path.Last()->GetName() );
            list.SetSheetPath( m_path.PathHumanReadable() );
        }

        list.BuildDrawItemsList( m_screen.GetPageSettings(), m_screen.GetTitleBlock() );

        std::vector<const DS_DRAW_ITEM_BASE*> items;

        for( DS_DRAW_ITEM_BASE* item = list.GetFirst(); item; item = list.GetNext() )
            items.push_back( item );

        if( items.empty() )
            return;

        const PAGE_INFO& page = m_screen.GetPageSettings();
        const int        width = page.GetWidthIU( schIUScale.IU_PER_MILS );
        const int        height = page.GetHeightIU( schIUScale.IU_PER_MILS );
        const int        margin = schIUScale.MilsToIU( BORDER_MARGIN * 10 );
        const int        tolerance = schIUScale.MilsToIU( 2 );

        auto isNear = [&]( const VECTOR2I& aPoint, int aX, int aY )
        {
            return std::abs( aPoint.x - aX ) <= tolerance && std::abs( aPoint.y - aY ) <= tolerance;
        };

        bool hasOuter = false;
        bool hasInner = false;

        for( const DS_DRAW_ITEM_BASE* item : items )
        {
            if( item->Type() != WSG_RECT_T )
                continue;

            BOX2I box( static_cast<const DS_DRAW_ITEM_RECT*>( item )->GetStart() );
            box.Merge( static_cast<const DS_DRAW_ITEM_RECT*>( item )->GetEnd() );

            if( isNear( box.GetOrigin(), 0, 0 ) && isNear( box.GetEnd(), width, height ) )
                hasOuter = true;
            else if( isNear( box.GetOrigin(), margin, margin )
                     && isNear( box.GetEnd(), width - margin, height - margin ) )
                hasInner = true;
        }

        // What lies between the two rectangles is the border's, and so are they
        auto isBorder = [&]( const DS_DRAW_ITEM_BASE* aItem )
        {
            if( aItem->Type() == WSG_BITMAP_T || aItem->Type() == WSG_POLY_T )
                return false;

            BOX2I box = aItem->GetBoundingBox();

            if( aItem->Type() == WSG_RECT_T )
            {
                const DS_DRAW_ITEM_RECT* rect = static_cast<const DS_DRAW_ITEM_RECT*>( aItem );
                box = BOX2I( rect->GetStart() );
                box.Merge( rect->GetEnd() );

                return ( isNear( box.GetOrigin(), 0, 0 ) && isNear( box.GetEnd(), width, height ) )
                       || ( isNear( box.GetOrigin(), margin, margin )
                            && isNear( box.GetEnd(), width - margin, height - margin ) );
            }

            return box.GetRight() <= margin + tolerance || box.GetLeft() >= width - margin - tolerance
                   || box.GetBottom() <= margin + tolerance || box.GetTop() >= height - margin - tolerance;
        };

        const bool                            isNative = hasOuter && hasInner;
        std::vector<const DS_DRAW_ITEM_BASE*> templated;

        for( const DS_DRAW_ITEM_BASE* item : items )
        {
            if( !isNative || !isBorder( item ) )
                templated.push_back( item );
            else if( item->Type() == WSG_TEXT_T )
            {
                const BOX2I box = item->GetBoundingBox();

                // The names along the top are the columns, those down the left side the rows
                if( box.Centre().y < margin )
                    m_border.m_columns++;
                else if( box.Centre().x < margin )
                    m_border.m_rows++;
            }
        }

        if( isNative && m_border.m_columns > 0 && m_border.m_rows > 0 )
        {
            m_border.m_isOn = true;
        }
        else
        {
            m_border.m_columns = 0;
            m_border.m_rows = 0;
            templated = items;
        }

        wxString file = templateOf( m_schematic.Settings().m_SchDrawingSheetFileName );

        if( file.IsEmpty() && !m_border.m_isCustomSize )
            file = templateOfPage( m_schematic.Settings().m_SchDrawingSheetFileName, m_border.m_sheetStyle );

        if( templated.empty() )
        {
            m_border.m_templateFile = file;
            return;
        }

        m_border.m_isTemplated = true;
        m_border.m_templateFile = file;

        TEXT_RECORD templateRecord( RECORD_TEMPLATE );
        templateRecord.AddRaw( "IsNotAccesible", "T" );
        templateRecord.AddInt( "OwnerPartId", -1 );
        templateRecord.AddString( "FileName", file.IsEmpty() ? wxString( wxS( "*" ) ) : file );
        int owner = addRecord( templateRecord );

        for( const DS_DRAW_ITEM_BASE* item : templated )
            addDrawingSheetItem( *item, owner );
    }

    void addDrawingSheetItem( const DS_DRAW_ITEM_BASE& aItem, int aOwner )
    {
        auto addOutline = [&]( const std::vector<VECTOR2I>& aPoints, int aWidth )
        {
            TEXT_RECORD record( RECORD_POLYLINE );
            record.AddInt( "OwnerIndex", aOwner );
            record.AddInt( "IndexInSheet", m_drawingSheetItemCount++ );
            record.AddInt( "OwnerPartId", -1 );

            if( int lineWidth = lineWidthIndex( aWidth ) )
                record.AddInt( "LineWidth", lineWidth );

            // Altium's legacy templates (.dot) draw their lines blue; its newer ones leave them the default
            if( m_border.m_templateFile.Lower().EndsWith( wxS( ".dot" ) ) )
                record.AddInt( "Color", LEGACY_TEMPLATE_LINE_COLOR );

            addVertices( record, aPoints );
            addRecord( record );
        };

        switch( aItem.Type() )
        {
        case WSG_LINE_T:
        {
            const DS_DRAW_ITEM_LINE& line = static_cast<const DS_DRAW_ITEM_LINE&>( aItem );
            addOutline( { line.GetStart(), line.GetEnd() }, line.GetPenWidth() );
            break;
        }

        case WSG_RECT_T:
        {
            const DS_DRAW_ITEM_RECT& rect = static_cast<const DS_DRAW_ITEM_RECT&>( aItem );
            VECTOR2I                 start = rect.GetStart();
            VECTOR2I                 end = rect.GetEnd();
            addOutline( { start, VECTOR2I( end.x, start.y ), end, VECTOR2I( start.x, end.y ), start },
                        rect.GetPenWidth() );
            break;
        }

        case WSG_TEXT_T:
        {
            const DS_DRAW_ITEM_TEXT& text = static_cast<const DS_DRAW_ITEM_TEXT&>( aItem );
            ALTIUM_TEXT_STYLE        style = styleOf( text, m_fonts.DefaultFace() );

            VECTOR2I anchor = text.GetTextPos();

            if( !style.m_face.IsEmpty() )
            {
                VECTOR2I offset;

                if( SCH_IO_ALTIUM::AltiumTextPosition(
                            SCH_IO_ALTIUM::TEXT_KIND::SHEET_FIELD, VECTOR2I( 0, 0 ), style.m_face, style.m_cellHeight,
                            style.m_isBold, style.m_isItalic,
                            static_cast<ASCH_LABEL_JUSTIFICATION>( altiumJustification( text ) ),
                            static_cast<ASCH_RECORD_ORIENTATION>( altiumOrientation( text ) ), offset ) )
                {
                    anchor -= offset;
                }
            }

            TEXT_RECORD record( RECORD_LABEL );
            record.AddInt( "OwnerIndex", aOwner );
            record.AddInt( "IndexInSheet", m_drawingSheetItemCount++ );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", anchor );

            if( altiumOrientation( text ) )
                record.AddInt( "Orientation", altiumOrientation( text ) );

            if( altiumJustification( text ) )
                record.AddInt( "Justification", altiumJustification( text ) );

            if( text.GetTextColor() != KIGFX::COLOR4D::UNSPECIFIED )
                record.AddInt( "Color", colorToAltium( text.GetTextColor() ) );

            record.AddInt( "FontID", m_fonts.IdFor( style ) );

            // The drawing sheet's own text names the variables a title block fills in; the draw item has them filled
            wxString source = text.GetText();

            if( const DS_DATA_ITEM_TEXT* peer = dynamic_cast<const DS_DATA_ITEM_TEXT*>( text.GetPeer() );
                peer && peer->m_RepeatCount <= 1 )
            {
                source = peer->m_TextBase;
            }

            if( source.IsEmpty() )
                break;

            // Altium resolves a special string against the document's parameters only, and shows one that names
            // anything else as it is written: the title block showed "=KICAD_VERSION" (#942). A text that names a
            // variable of KiCad's own with no parameter of the sheet behind it is written as KiCad shows it.
            wxString special = altiumDrawingSheetText( source );
            bool     isResolved = true;

            for( const wxString& name : specialStringNames( special ) )
                isResolved = isResolved && isSheetParameter( name );

            if( isResolved )
                record.AddSpecialText( "Text", UnescapeString( special ) );
            else
                record.AddString( "Text", UnescapeString( text.GetText() ) );

            addRecord( record );
            break;
        }

        default: omit( aItem.Type() == WSG_BITMAP_T ? "drawingSheet.image" : "drawingSheet.shape" ); break;
        }
    }

    void addWires()
    {
        for( const SCH_ITEM* item : m_drawing.OfType( SCH_LINE_T ) )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( !line->IsWire() )
                continue;

            TEXT_RECORD record( RECORD_WIRE );
            record.AddInt( "IndexInSheet", -1 );
            record.AddInt( "OwnerPartId", -1 );
            record.AddInt( "LineWidth", lineWidthIndex( line->GetLineWidth() ) );
            record.AddInt( "Color", WIRE_COLOR );
            addVertices( record, { line->GetStartPoint(), line->GetEndPoint() } );
            addRecord( record );
        }
    }

    void addBuses()
    {
        for( const SCH_ITEM* item : m_drawing.OfType( SCH_LINE_T ) )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( !line->IsBus() || m_harnesses.m_lines.count( line ) )
                continue;

            addBus( line->GetStartPoint(), line->GetEndPoint(), line->GetLineWidth() );
        }
    }

    void addBus( const VECTOR2I& aStart, const VECTOR2I& aEnd, int aWidth = 0 )
    {
        TEXT_RECORD record( RECORD_BUS );
        record.AddInt( "IndexInSheet", -1 );
        record.AddInt( "OwnerPartId", -1 );

        if( aWidth > 0 )
            record.AddCoordinate( "LineWidth", aWidth );

        record.AddInt( "Color", 0x800000 );
        addVertices( record, { aStart, aEnd } );
        addRecord( record );
    }

    void addBusEntries()
    {
        for( const SCH_ITEM* item : m_drawing.OfType( SCH_BUS_WIRE_ENTRY_T ) )
        {
            const SCH_BUS_WIRE_ENTRY* entry = static_cast<const SCH_BUS_WIRE_ENTRY*>( item );

            // a harness has no entries of this kind: the members are joined by name at a connector
            if( m_harnesses.m_busEntries.count( entry ) )
            {
                omit( "harness.busEntry" );
                continue;
            }

            TEXT_RECORD record( RECORD_BUS_ENTRY );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", entry->GetPosition() );
            addPoint( record, "Corner.X", "Corner.Y", entry->GetPosition() + entry->GetSize() );
            addRecord( record );
        }
    }

    void addJunctions()
    {
        for( const SCH_ITEM* item : m_drawing.OfType( SCH_JUNCTION_T ) )
        {
            TEXT_RECORD record( RECORD_JUNCTION );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", item->GetPosition() );
            // Altium ignores a junction that is not locked, and keeps apart the wires that cross under it
            record.AddInt( "Size", 1 );
            record.AddInt( "Color", JUNCTION_COLOR );
            record.AddBool( "Locked", true );
            addRecord( record );
        }
    }

    void addNoConnects()
    {
        for( const SCH_ITEM* item : m_drawing.OfType( SCH_NO_CONNECT_T ) )
        {
            TEXT_RECORD record( RECORD_NO_ERC );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", item->GetPosition() );
            record.AddRaw( "IsActive", "T" );
            record.AddRaw( "SuppressAll", "T" );
            record.AddInt( "Symbol", 0 );
            addRecord( record );
        }
    }

    int ioTypeOf( LABEL_FLAG_SHAPE aShape ) const
    {
        switch( aShape )
        {
        case LABEL_FLAG_SHAPE::L_OUTPUT: return 1;
        case LABEL_FLAG_SHAPE::L_INPUT: return 2;
        case LABEL_FLAG_SHAPE::L_BIDI:
        case LABEL_FLAG_SHAPE::L_TRISTATE: return 3;
        default: return 0;
        }
    }

    /// 0 to 3: a label reads towards the right, up, left or down of its anchor
    int turnsOfSpin( SPIN_STYLE aSpin ) const
    {
        switch( aSpin )
        {
        case SPIN_STYLE::UP: return 1;
        case SPIN_STYLE::LEFT: return 2;
        case SPIN_STYLE::BOTTOM: return 3;
        default: return 0;
        }
    }

    void addLabels()
    {
        for( const SCH_ITEM* item : m_drawing.OfType( SCH_LABEL_T ) )
            addNetLabel( *static_cast<const SCH_LABEL_BASE*>( item ) );

        for( const SCH_ITEM* item : m_drawing.OfType( SCH_GLOBAL_LABEL_T ) )
        {
            // The importer makes a global label of a port on a project's top-level sheets, and a hierarchical label
            // where a sheet symbol leads to the sheet
            if( isWrittenAsPort( *item ) )
                addPort( *static_cast<const SCH_LABEL_BASE*>( item ) );
            else
                addNetLabel( *static_cast<const SCH_LABEL_BASE*>( item ) );
        }

        for( const SCH_ITEM* item : m_drawing.OfType( SCH_HIER_LABEL_T ) )
            addPort( *static_cast<const SCH_LABEL_BASE*>( item ) );

        for( const SCH_ITEM* item : m_drawing.OfType( SCH_DIRECTIVE_LABEL_T ) )
        {
            (void) item;
            omit( "directiveLabel" );
        }
    }

    /// Net labels where a port is joined to others by its name alone, which Altium does not do
    void addJoinLabels()
    {
        for( const ALTIUM_JOIN_LABEL& label : m_harnesses.m_joinLabels )
        {
            const EDA_TEXT* port = dynamic_cast<const EDA_TEXT*>( label.m_port );

            TEXT_RECORD record( RECORD_NET_LABEL );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", label.m_position );

            if( label.m_isVertical )
                record.AddInt( "Orientation", 1 );

            record.AddInt( "Color", colorToAltium( port->GetTextColor() ) );
            record.AddInt( "FontID", m_fonts.IdFor( styleOf( *port, m_fonts.DefaultFace() ) ) );
            record.AddSpecialText( "Text", overbarToAltium( AltiumBusName( label.m_text ) ) );
            addRecord( record );

            if( label.m_busStart )
                addBus( *label.m_busStart, label.m_position );
        }
    }

    void addNetLabel( const SCH_LABEL_BASE& aLabel )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aLabel, m_fonts.DefaultFace() );
        wxString          text = UnescapeString( aLabel.GetText() );

        // on a harness the label names the bundle, not the group it holds
        if( auto found = m_harnesses.m_names.find( &aLabel ); found != m_harnesses.m_names.end() )
        {
            if( found->second.m_name.IsEmpty() )
                return;

            text = UnescapeString( found->second.m_name );
        }

        TEXT_RECORD record( RECORD_NET_LABEL );
        record.AddInt( "OwnerPartId", -1 );
        addPoint( record, "Location.X", "Location.Y", aLabel.GetPosition() );

        // Altium draws a text turned by a half or three quarters upside down. Its own labels that read leftwards or
        // downwards are the rightwards or upwards ones justified to the right, so that they end at their point
        const int  turns = turnsOfSpin( aLabel.GetSpinStyle() );
        const bool isRightJustified = turns >= 2;

        if( turns % 2 )
            record.AddInt( "Orientation", 1 );

        if( isRightJustified )
            record.AddInt( "Justification", static_cast<int>( ASCH_LABEL_JUSTIFICATION::BOTTOM_RIGHT ) );

        record.AddInt( "Color", colorToAltium( aLabel.GetTextColor() ) );
        record.AddInt( "FontID", m_fonts.IdFor( style ) );
        record.AddSpecialText( "Text", overbarToAltium( AltiumBusName( text ) ) );
        addRecord( record );
    }

    void addPort( const SCH_LABEL_BASE& aLabel )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aLabel, m_fonts.DefaultFace() );
        VECTOR2I          anchor = aLabel.GetPosition();
        VECTOR2I          start = anchor;
        int               portStyle = 0;

        wxString name = UnescapeString( aLabel.GetText() );
        wxString harnessType;

        if( auto found = m_harnesses.m_names.find( &aLabel ); found != m_harnesses.m_names.end() )
        {
            name = UnescapeString( found->second.m_name );
            harnessType = found->second.m_type;
        }

        // The importer reads a port by the wire that meets it, at either end, and so the far end from this width
        const int width = m_harnesses.m_portWidths.at( &aLabel );

        // The importer puts the label at the end of the port that meets a wire, else at the far end, and turns
        // it away from the port's body, so the body lies on the side the label reads towards
        switch( aLabel.GetSpinStyle() )
        {
        case SPIN_STYLE::LEFT:
            start.x -= width;
            portStyle = static_cast<int>( ASCH_PORT_STYLE::NONE_HORIZONTAL );
            break;

        case SPIN_STYLE::UP: portStyle = static_cast<int>( ASCH_PORT_STYLE::NONE_VERTICAL ); break;

        case SPIN_STYLE::BOTTOM:
            start.y += width;
            portStyle = static_cast<int>( ASCH_PORT_STYLE::NONE_VERTICAL );
            break;

        default: portStyle = static_cast<int>( ASCH_PORT_STYLE::NONE_HORIZONTAL ); break;
        }

        TEXT_RECORD record( RECORD_PORT );
        record.AddInt( "OwnerPartId", -1 );
        record.AddInt( "Style", portStyle );
        record.AddInt( "IOType", ioTypeOf( aLabel.GetShape() ) );
        record.AddInt( "Alignment", 2 );
        record.AddCoordinate( "Width", width );
        record.AddCoordinate( "Height", 10 * UNIT );
        addPoint( record, "Location.X", "Location.Y", start );
        record.AddInt( "Color", PORT_BORDER_COLOR );
        record.AddInt( "AreaColor", PORT_FILL_COLOR );
        record.AddInt( "TextColor", colorToAltium( aLabel.GetTextColor() ) );
        record.AddInt( "FontID", m_fonts.IdFor( style ) );
        record.AddString( "Name", overbarToAltium( AltiumBusName( name ) ) );

        if( !harnessType.IsEmpty() )
            record.AddString( "HarnessType", harnessType );

        addRecord( record );
    }


    /// The style a power symbol's library name asks for ("VCC_BAR"), else one chosen by what the net looks like
    static int powerStyleOf( const SCH_SYMBOL& aSymbol, const wxString& aNet )
    {
        wxString name = aSymbol.GetLibId().GetLibItemName();
        int      underscore = name.Find( '_', true );

        if( underscore != wxNOT_FOUND )
        {
            std::string suffix( name.Mid( underscore + 1 ).utf8_str() );

            if( auto style = magic_enum::enum_cast<ASCH_POWER_PORT_STYLE>( suffix ); style.has_value() )
                return static_cast<int>( *style );
        }

        return powerStyleOfNet( aNet );
    }

    static int powerStyleOfNet( const wxString& aNet )
    {
        wxString upper = aNet.Upper();

        if( upper.Contains( wxS( "GND" ) ) || upper.Contains( wxS( "VSS" ) ) || upper.Contains( wxS( "GROUND" ) ) )
            return static_cast<int>( ASCH_POWER_PORT_STYLE::POWER_GROUND );

        return static_cast<int>( ASCH_POWER_PORT_STYLE::BAR );
    }

    /**
     * A hidden power input pin of an ordinary part makes a global net of its name here. Altium makes none of it, so a
     * power port of that name is written at its end, pointing away from the part. The port joins the pin only as the
     * pin itself is written shown, with no length: Altium connects nothing to a hidden pin
     */
    void addHiddenPowerPorts( const SCH_SYMBOL& aSymbol )
    {
        if( aSymbol.IsPower() )
            return;

        // several hidden pins of one name often lie on one point
        std::set<std::tuple<int, int, wxString>> written;

        for( const SCH_PIN* pin : aSymbol.GetPins( &m_path ) )
        {
            if( !pin->IsGlobalPower() || !pin->GetLibPin() )
                continue;

            const wxString name = pin->GetLibPin()->GetName();
            const VECTOR2I end = pin->GetPosition();

            if( name.IsEmpty() || !written.insert( { end.x, end.y, name } ).second )
                continue;

            // Altium's rightwards, upwards, leftwards and downwards, against the way the pin runs into the part
            int orientation = 0;

            switch( pin->PinDrawOrient( aSymbol.GetTransform() ) )
            {
            case PIN_ORIENTATION::PIN_DOWN: orientation = 1; break;
            case PIN_ORIENTATION::PIN_RIGHT: orientation = 2; break;
            case PIN_ORIENTATION::PIN_UP: orientation = 3; break;
            default: break;
            }

            TEXT_RECORD record( RECORD_POWER_PORT );
            record.AddInt( "OwnerPartId", -1 );
            record.AddInt( "Style", powerStyleOfNet( UnescapeString( name ) ) );
            record.AddBool( "ShowNetName", true );

            if( orientation )
                record.AddInt( "Orientation", orientation );

            addPoint( record, "Location.X", "Location.Y", end );
            record.AddInt( "Color", POWER_PORT_COLOR );
            record.AddSpecialText( "Text", overbarToAltium( UnescapeString( name ) ) );
            addRecord( record );
        }
    }

    void addPowerPort( const SCH_SYMBOL& aSymbol )
    {
        const SCH_FIELD& value = *aSymbol.GetField( FIELD_T::VALUE );

        int  turns = 0;
        bool isMirrored = false;
        quarterTurnsOf( aSymbol, turns, isMirrored );

        // The importer turns Altium's rightwards, upwards, leftwards, downwards into 90, 180, 270 and 0 degrees
        int orientation = ( turns + 3 ) % 4;

        TEXT_RECORD record( RECORD_POWER_PORT );
        record.AddInt( "OwnerPartId", -1 );
        record.AddInt( "Style", powerStyleOf( aSymbol, value.GetText() ) );
        record.AddBool( "ShowNetName", value.IsVisible() );

        if( orientation )
            record.AddInt( "Orientation", orientation );

        addPoint( record, "Location.X", "Location.Y", aSymbol.GetPosition() );
        record.AddInt( "Color", POWER_PORT_COLOR );

        // A power port is drawn in the font the sheet's system font names unless it says otherwise, so a text in
        // that font carries no number and one in any other font (a larger value text, say) carries its own
        ALTIUM_TEXT_STYLE style = styleOf( value, m_fonts.DefaultFace() );
        int               fontId = m_fonts.IdFor( style );

        if( fontId != SYSTEM_FONT_ID )
            record.AddInt( "FontID", fontId );

        record.AddSpecialText( "Text", overbarToAltium( UnescapeString( value.GetText() ) ) );
        addRecord( record );
    }

    void addSymbols()
    {
        for( const SCH_ITEM* item : m_drawing.OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL& symbol = static_cast<const SCH_SYMBOL&>( *item );

            if( !symbol.GetLibSymbolRef() )
            {
                omit( "symbol.withoutLibrarySymbol" );
                continue;
            }

            if( isPowerPort( symbol ) )
            {
                addPowerPort( symbol );
                continue;
            }

            PLACEMENT placement;
            placement.m_symbol = &symbol;
            placement.m_uniqueId = m_ids.IdOf( symbol.m_Uuid );
            // A sheet shared by several sheet symbols has a designator for each; the importer makes those from
            // the one the file has, so it is the sheet's own text that is written
            placement.m_reference =
                    m_isShared ? symbol.GetField( FIELD_T::REFERENCE )->GetText() : symbol.GetRef( &m_path, false );
            placement.m_componentIndex = static_cast<int>( m_recordCount );
            placement.m_sheetHeight = m_sheetHeight;
            placement.m_libraryNickname = symbol.GetLibId().GetLibNickname().wx_str();
            placement.m_libraryReference = UnescapeString( symbol.GetLibId().GetLibItemName().wx_str() );

            if( placement.m_libraryReference.IsEmpty() )
                placement.m_libraryReference = UnescapeString( symbol.GetLibSymbolRef()->GetName() );

            SYMBOL_WRITER writer( *symbol.GetLibSymbolRef(), m_fonts, placement.m_libraryReference, &placement );
            writer.Build();

            addBytes( writer.Data(), writer.RecordCount() - static_cast<size_t>( placement.m_componentIndex ) );

            if( auto hidden = writer.Losses().find( HIDDEN_PIN_LOSS ); hidden != writer.Losses().end() )
                omit( "pin.hidden", hidden->second );

            if( auto renamed = writer.Losses().find( RENAMED_FIELD_LOSS ); renamed != writer.Losses().end() )
                omit( "field.renamed", renamed->second );

            addHiddenPowerPorts( symbol );
        }
    }

    void addSheetSymbols()
    {
        for( const SCH_ITEM* item : m_drawing.OfType( SCH_SHEET_T ) )
        {
            const SCH_SHEET& sheet = static_cast<const SCH_SHEET&>( *item );

            TEXT_RECORD record( RECORD_SHEET_SYMBOL );
            record.AddInt( "IndexInSheet", -1 );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", sheet.GetPosition() );
            // from the corner as written to the far edges as written, where an entry and its wire are
            const VECTOR2I corner = sheet.GetPosition();
            const VECTOR2I opposite = corner + sheet.GetSize();
            addLength( record, "XSize", written( opposite.x ) - written( corner.x ) );
            addLength( record, "YSize", written( m_sheetHeight - corner.y ) - written( m_sheetHeight - opposite.y ) );
            record.AddInt( "Color", colorToAltium( sheet.GetBorderColor() ) );

            if( sheet.GetBackgroundColor() != KIGFX::COLOR4D::UNSPECIFIED )
            {
                record.AddInt( "AreaColor", colorToAltium( sheet.GetBackgroundColor() ) );
                record.AddRaw( "IsSolid", "T" );
            }

            // the board and the annotation file name a part through the ids of the sheet symbols above it
            record.AddRaw( "UniqueID", m_ids.IdOf( sheet.m_Uuid ) );

            int symbolIndex = addRecord( record );

            const SCH_FIELD* nameField = sheet.GetField( FIELD_T::SHEET_NAME );
            addSheetField( RECORD_SHEET_NAME, symbolIndex, *nameField, UnescapeString( nameField->GetText() ), true );

            wxString fileName = sheet.GetFileName();

            if( auto found = m_sheetFiles.find( sheet.GetScreen() ); found != m_sheetFiles.end() )
                fileName = found->second;

            addSheetField( RECORD_FILE_NAME, symbolIndex, *sheet.GetField( FIELD_T::SHEET_FILENAME ), fileName );

            for( const SCH_SHEET_PIN* pin : m_drawing.PinsOf( sheet ) )
                addSheetEntry( sheet, symbolIndex, *pin );
        }
    }

    void addSheetField( int aRecordId, int aOwnerIndex, const SCH_FIELD& aField, const wxString& aText,
                        bool aIsSpecial = false )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aField, m_fonts.DefaultFace() );

        TEXT_RECORD record( aRecordId );
        record.AddInt( "OwnerIndex", aOwnerIndex );
        record.AddInt( "IndexInSheet", -1 );
        record.AddInt( "OwnerPartId", -1 );
        addPoint( record, "Location.X", "Location.Y", aField.GetPosition() );

        if( altiumOrientation( aField ) )
            record.AddInt( "Orientation", altiumOrientation( aField ) );

        record.AddInt( "Color", colorToAltium( aField.GetTextColor() ) );
        record.AddInt( "FontID", m_fonts.IdFor( style ) );
        record.AddBool( "IsHidden", !aField.IsVisible() );

        if( aIsSpecial )
            record.AddSpecialText( "Text", aText );
        else
            record.AddString( "Text", aText );

        addRecord( record );
    }

    void addSheetEntry( const SCH_SHEET& aSheet, int aSheetIndex, const SCH_SHEET_PIN& aPin )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aPin, m_fonts.DefaultFace() );
        const VECTOR2I    corner = aSheet.GetPosition();
        const VECTOR2I    at = aPin.GetPosition();
        int               side = 0;

        switch( aPin.GetSide() )
        {
        case SHEET_SIDE::RIGHT: side = 1; break;
        case SHEET_SIDE::TOP: side = 2; break;
        case SHEET_SIDE::BOTTOM: side = 3; break;
        default: break;
        }

        // The distance is in units of 100 mil and a fraction of 10 mil: the importer reads it as ten times the whole.
        // It is the difference of the two coordinates as they are written: rounding the offset by itself can leave
        // the entry a step off the wire that ends at it. It runs rightwards from the corner, or down from it, which
        // for Altium's y is towards zero
        const int64_t distance = side >= 2 ? written( at.x ) - written( corner.x )
                                           : written( m_sheetHeight - corner.y ) - written( m_sheetHeight - at.y );

        const int hundredMil = static_cast<int>( distance / ( 10 * FRACTION_DIVISOR ) );
        const int fraction = static_cast<int>( distance - int64_t( hundredMil ) * 10 * FRACTION_DIVISOR );

        TEXT_RECORD record( RECORD_SHEET_ENTRY );
        record.AddInt( "OwnerIndex", aSheetIndex );
        record.AddInt( "IndexInSheet", -1 );
        record.AddInt( "OwnerPartId", -1 );
        record.AddInt( "Side", side );
        record.AddInt( "DistanceFromTop", hundredMil );

        if( fraction )
            record.AddInt( "DistanceFromTop_Frac1", fraction );

        record.AddInt( "IOType", ioTypeOf( aPin.GetShape() ) );
        record.AddInt( "Style", 0 );

        // An entry with no colors of its own is filled black; Altium's are outlined and filled like its ports
        record.AddInt( "Color", PORT_BORDER_COLOR );
        record.AddInt( "AreaColor", PORT_FILL_COLOR );
        record.AddRaw( "TextStyle", "Full" );
        record.AddRaw( "ArrowKind", "Block & Triangle" );
        record.AddInt( "TextColor", colorToAltium( aPin.GetTextColor() ) );
        record.AddInt( "TextFontID", m_fonts.IdFor( style ) );

        if( auto found = m_harnesses.m_names.find( &aPin ); found != m_harnesses.m_names.end() )
        {
            record.AddString( "Name", overbarToAltium( UnescapeString( found->second.m_name ) ) );
            record.AddString( "HarnessType", found->second.m_type );
        }
        else
        {
            record.AddString( "Name", overbarToAltium( AltiumBusName( UnescapeString( aPin.GetText() ) ) ) );
        }

        addRecord( record );
    }

    void addHarnessLine( const std::vector<VECTOR2I>& aPoints )
    {
        TEXT_RECORD record( RECORD_SIGNAL_HARNESS );
        record.AddInt( "OwnerPartId", -1 );
        record.AddInt( "LineWidth", 1 );
        record.AddInt( "Color", 15187117 );
        addVertices( record, aPoints );
        addAdditional( record );
    }

    void addHarnesses()
    {
        for( const SCH_ITEM* item : m_drawing.OfType( SCH_LINE_T ) )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( m_harnesses.m_lines.count( line ) )
                addHarnessLine( { line->GetStartPoint(), line->GetEndPoint() } );
        }

        const int font = m_fonts.IdFor(
                ALTIUM_TEXT_STYLE{ m_fonts.DefaultFace(), 2 * schIUScale.MilsToIU( 50 ), false, false } );

        for( const ALTIUM_HARNESS_CONNECTOR& connector : m_harnesses.m_connectors )
        {
            const int pitch = schIUScale.MilsToIU( 100 );

            TEXT_RECORD box( RECORD_HARNESS_CONNECTOR );
            box.AddInt( "OwnerPartId", -1 );
            addPoint( box, "Location.X", "Location.Y", connector.m_position );
            box.AddCoordinate( "XSize", connector.m_size.x );
            box.AddCoordinate( "YSize", connector.m_size.y );
            box.AddInt( "LineWidth", 1 );
            box.AddInt( "Color", 13213327 );
            box.AddInt( "AreaColor", 16511725 );
            box.AddInt( "PrimaryConnectionPosition", 10 );
            box.AddInt( "HarnessConnectorSide", 1 );
            const int owner = addAdditional( box );

            auto owned = [&]( int aRecordId, int aIndexInSheet )
            {
                TEXT_RECORD record( aRecordId );
                record.AddRaw( "OwnerIndexAdditionalList", "T" );

                if( owner )
                    record.AddInt( "OwnerIndex", owner );

                if( aIndexInSheet )
                    record.AddInt( "IndexInSheet", aIndexInSheet );

                record.AddInt( "OwnerPartId", -1 );
                return record;
            };

            for( size_t i = 0; i < connector.m_entries.size(); i++ )
            {
                TEXT_RECORD entry = owned( RECORD_HARNESS_ENTRY, static_cast<int>( i ) );
                entry.AddInt( "DistanceFromTop", static_cast<int>( i ) + 1 );
                entry.AddInt( "Color", 7354880 );
                entry.AddInt( "AreaColor", 8454143 );
                entry.AddInt( "TextColor", 7354880 );
                entry.AddInt( "TextFontID", font );
                entry.AddRaw( "TextStyle", "Full" );
                entry.AddString( "Name", overbarToAltium( connector.m_entries[i] ) );
                addAdditional( entry );

                // the wire and net label that put the entry on its net
                const VECTOR2I end = connector.m_position + VECTOR2I( 0, static_cast<int>( i + 1 ) * pitch );
                const VECTOR2I start = end - VECTOR2I( connector.m_stubLength, 0 );

                TEXT_RECORD wire( RECORD_WIRE );
                wire.AddInt( "IndexInSheet", -1 );
                wire.AddInt( "OwnerPartId", -1 );
                wire.AddInt( "LineWidth", 1 );
                wire.AddInt( "Color", WIRE_COLOR );
                addVertices( wire, { start, end } );
                addRecord( wire );

                // Altium joins all the names one wire has
                const std::vector<wxString>& names = connector.m_netNames[i];
                const int                    share = connector.m_stubLength / static_cast<int>( names.size() );

                for( size_t name = 0; name < names.size(); name++ )
                {
                    TEXT_RECORD label( RECORD_NET_LABEL );
                    label.AddInt( "OwnerPartId", -1 );
                    addPoint( label, "Location.X", "Location.Y",
                              start + VECTOR2I( static_cast<int>( name ) * share, 0 ) );
                    label.AddInt( "Color", WIRE_COLOR );
                    label.AddInt( "FontID", font );
                    label.AddSpecialText( "Text", overbarToAltium( names[name] ) );
                    addRecord( label );
                }
            }

            TEXT_RECORD type = owned( RECORD_HARNESS_TYPE, -1 );
            addPoint( type, "Location.X", "Location.Y", connector.m_position );
            type.AddInt( "Color", 8388608 );
            type.AddInt( "FontID", font );
            type.AddString( "Text", connector.m_type );
            type.AddRaw( "NotAutoPosition", "T" );
            addAdditional( type );

            addHarnessLine( connector.m_line );

            if( !connector.m_busName.IsEmpty() )
            {
                TEXT_RECORD label( RECORD_NET_LABEL );
                label.AddInt( "OwnerPartId", -1 );
                addPoint( label, "Location.X", "Location.Y", connector.m_line.front() );
                label.AddInt( "Color", WIRE_COLOR );
                label.AddInt( "FontID", font );
                label.AddSpecialText( "Text", overbarToAltium( UnescapeString( connector.m_busName ) ) );
                addRecord( label );
            }
        }
    }

    void addTexts()
    {
        for( const SCH_ITEM* item : m_drawing.OfType( SCH_TEXT_T ) )
        {
            const SCH_TEXT&   text = static_cast<const SCH_TEXT&>( *item );
            ALTIUM_TEXT_STYLE style = styleOf( text, m_fonts.DefaultFace() );

            VECTOR2I anchor = text.GetTextPos();

            if( !style.m_face.IsEmpty() )
            {
                VECTOR2I offset;

                if( SCH_IO_ALTIUM::AltiumTextPosition(
                            SCH_IO_ALTIUM::TEXT_KIND::FREE_TEXT, VECTOR2I( 0, 0 ), style.m_face, style.m_cellHeight,
                            style.m_isBold, style.m_isItalic,
                            static_cast<ASCH_LABEL_JUSTIFICATION>( altiumJustification( text ) ),
                            static_cast<ASCH_RECORD_ORIENTATION>( altiumOrientation( text ) ), offset ) )
                {
                    // solved for rather than subtracted: the importer adds the offset back unreduced
                    anchor = anchorOnGrid( anchor, offset );
                }
            }

            TEXT_RECORD record( RECORD_LABEL );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", anchor );

            if( altiumOrientation( text ) )
                record.AddInt( "Orientation", altiumOrientation( text ) );

            if( altiumJustification( text ) )
                record.AddInt( "Justification", altiumJustification( text ) );

            record.AddInt( "Color", colorToAltium( text.GetTextColor() ) );
            record.AddInt( "FontID", m_fonts.IdFor( style ) );
            record.AddSpecialText( "Text", UnescapeString( text.GetText() ) );
            addRecord( record );
        }

        for( const SCH_ITEM* item : m_drawing.OfType( SCH_TEXTBOX_T ) )
            addTextBox( static_cast<const SCH_TEXTBOX&>( *item ) );
    }

    void addTextBox( const SCH_TEXTBOX& aBox )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aBox, m_fonts.DefaultFace() );

        VECTOR2I topLeft = aBox.GetStart();
        VECTOR2I bottomRight = aBox.GetEnd();

        wxString text = UnescapeString( aBox.GetText() );
        text.Replace( wxS( "\r\n" ), wxS( "\n" ) );
        text.Replace( wxS( "\n" ), wxS( "~1" ) );

        int alignment = 1;

        if( aBox.GetHorizJustify() == GR_TEXT_H_ALIGN_CENTER )
            alignment = 2;
        else if( aBox.GetHorizJustify() == GR_TEXT_H_ALIGN_RIGHT )
            alignment = 3;

        TEXT_RECORD record( RECORD_TEXT_FRAME );
        record.AddInt( "OwnerPartId", -1 );
        addPoint( record, "Location.X", "Location.Y", VECTOR2I( topLeft.x, bottomRight.y ) );
        addPoint( record, "Corner.X", "Corner.Y", VECTOR2I( bottomRight.x, topLeft.y ) );
        record.AddInt( "FontID", m_fonts.IdFor( style ) );
        record.AddInt( "Alignment", alignment );
        record.AddInt( "TextColor", colorToAltium( aBox.GetTextColor() ) );
        record.AddRaw( "WordWrap", "T" );
        record.AddCoordinate( "TextMargin", aBox.GetMarginLeft() );

        STROKE_PARAMS stroke = aBox.GetStroke();

        if( stroke.GetWidth() >= 0 && stroke.GetLineStyle() != LINE_STYLE::DEFAULT )
        {
            record.AddRaw( "ShowBorder", "T" );
            record.AddInt( "LineWidth", lineWidthIndex( stroke.GetWidth() ) );
        }

        record.AddInt( "Color", colorToAltium( stroke.GetColor() ) );

        if( aBox.IsSolidFill() )
        {
            record.AddRaw( "IsSolid", "T" );
            record.AddInt( "AreaColor", colorToAltium( aBox.GetFillColor() ) );
        }

        record.AddString( "Text", text );
        addRecord( record );
    }

    void addGraphics()
    {
        LIB_SYMBOL scratch( wxS( "sheet" ) );

        for( const SCH_ITEM* item : m_drawing.OfType( SCH_SHAPE_T ) )
        {
            SYMBOL_WRITER writer( scratch, m_fonts, wxS( "sheet" ) );
            writer.SetSheetHeight( m_sheetHeight );
            writer.AddSheetShape( static_cast<const SCH_SHAPE&>( *item ) );
            addBytes( writer.Data(), writer.RecordCount() );
        }

        for( const SCH_ITEM* item : m_drawing.OfType( SCH_LINE_T ) )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( !line->IsGraphicLine() )
                continue;

            TEXT_RECORD record( RECORD_LINE );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", line->GetStartPoint() );
            addPoint( record, "Corner.X", "Corner.Y", line->GetEndPoint() );
            record.AddInt( "LineWidth", lineWidthIndex( line->GetLineWidth() ) );
            record.AddInt( "Color", colorToAltium( line->GetStroke().GetColor() ) );

            if( int style = lineStyleIndex( line->GetStroke().GetLineStyle() ) )
            {
                record.AddInt( "LineStyle", style );
                record.AddInt( "LineStyleExt", style );
            }

            addRecord( record );
        }
    }

    void addOmissions()
    {
        static const std::pair<KICAD_T, const char*> kinds[] = {
            { SCH_BITMAP_T, "image" },
            { SCH_TABLE_T, "table" },
            { SCH_GROUP_T, "group" },
            { SCH_RULE_AREA_T, "ruleArea" },
            { SCH_BUS_BUS_ENTRY_T, "busToBusEntry" },
        };

        for( const auto& [type, name] : kinds )
        {
            int count = 0;

            for( const SCH_ITEM* item : m_drawing.OfType( type ) )
            {
                (void) item;
                count++;
            }

            if( count )
                omit( name, count );
        }
    }

public:
    /// The sheet record is the first record, whose font table is only known once every other record is built
    std::vector<uint8_t> Finish()
    {
        std::vector<uint8_t> built = Build();
        std::vector<uint8_t> sheet = sheetRecord();
        built.insert( built.begin(), sheet.begin(), sheet.end() );
        return built;
    }

private:
    const SCH_SCREEN&                            m_screen;
    ALTIUM_DRAWING                               m_drawing;
    const SCH_SHEET_PATH&                        m_path;
    const SCHEMATIC&                             m_schematic;
    const std::map<const SCH_SCREEN*, wxString>& m_sheetFiles;
    FONT_TABLE                                   m_fonts;
    ALTIUM_SCHDOC_WRITER::OMISSIONS&             m_omissions;
    bool                                         m_isShared;
    bool                                         m_isFlat;
    bool                                         m_doesWriteDrawingSheet;
    bool                                         m_isGridVisible;
    int                                          m_sheetColor;
    int                                          m_hotSpotGridSize;

    BORDER m_border;
    int    m_snapGridUnits = 5;
    int    m_sheetParameterCount = 1;
    int    m_drawingSheetItemCount = 1;

    int                  m_sheetHeight = 0;
    size_t               m_recordCount = 0;
    std::vector<uint8_t> m_data;

    ALTIUM_HARNESS_TYPES*            m_harnessTypes;
    const ALTIUM_UNIQUE_IDS&         m_ids;
    const std::set<const SCH_ITEM*>& m_netLabels;
    ALTIUM_SHEET_HARNESSES           m_harnesses;
    size_t                           m_additionalCount = 0;
    std::vector<uint8_t>             m_additionalData;
};


} // namespace


std::vector<uint8_t> ALTIUM_SCHDOC_WRITER::Serialize(
        const SCH_SCREEN& aScreen, const SCH_SHEET_PATH& aPath, const SCHEMATIC& aSchematic,
        const std::map<const SCH_SCREEN*, wxString>& aSheetFiles, bool aIsFlat, OMISSIONS* aOmissions,
        ALTIUM_HARNESS_TYPES* aHarnessTypes, const ALTIUM_UNIQUE_IDS* aIds, const std::vector<SCH_ITEM*>& aAdded,
        const std::set<const SCH_ITEM*>& aNetLabels, const std::set<const SCH_ITEM*>& aLeftOut ) const
{
    const ALTIUM_UNIQUE_IDS localIds = aIds ? ALTIUM_UNIQUE_IDS() : AltiumSchematicIds( aSchematic );

    ALTIUM_HARNESS_TYPES  localTypes;
    ALTIUM_HARNESS_TYPES& harnessTypes = aHarnessTypes ? *aHarnessTypes : localTypes;

    OMISSIONS  localOmissions;
    OMISSIONS& omissions = aOmissions ? *aOmissions : localOmissions;

    int sharing = 0;

    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
    {
        if( path.LastScreen() == &aScreen )
            sharing++;
    }

    SHEET_BUILDER builder( aScreen, aAdded, aPath, aSchematic, aSheetFiles, m_options.m_fontFace, omissions,
                           sharing > 1, aIsFlat, m_options.m_isDrawingSheetWritten, m_options.m_isGridVisible,
                           m_options.m_sheetColor, m_options.m_hotSpotGridSize, harnessTypes, aIds ? *aIds : localIds,
                           aNetLabels, aLeftOut );
    std::vector<uint8_t> records = builder.Finish();

    TEXT_RECORD header( 0 );
    header.AddRaw( "HEADER", "Protel for Windows - Schematic Capture Binary File Version 5.0" );
    header.AddInt( "Weight", static_cast<int>( builder.RecordCount() ) );
    header.AddInt( "MinorVersion", 2 );
    header.AddRaw( "UniqueID", uniqueIdFor( "sheet" + std::string( aScreen.GetFileName().utf8_str() ) ) );

    std::vector<uint8_t> stream = header.ToBlock();
    stream.insert( stream.end(), records.begin(), records.end() );

    TEXT_RECORD additional( 0 );
    additional.AddRaw( "HEADER", "Protel for Windows - Schematic Capture Binary File Version 5.0" );
    additional.AddInt( "Weight", static_cast<int>( builder.AdditionalCount() ) );

    std::vector<uint8_t> harnesses = additional.ToBlock();
    harnesses.insert( harnesses.end(), builder.AdditionalData().begin(), builder.AdditionalData().end() );

    TEXT_RECORD storage( 0 );
    storage.AddRaw( "HEADER", "Icon storage" );

    COMPOUND_FILE_WRITER file;

    try
    {
        file.AddStream( "FileHeader", stream );
        file.AddStream( "Storage", storage.ToBlock() );
        file.AddStream( "Additional", harnesses );
        return file.ToBuffer();
    }
    catch( const std::invalid_argument& error )
    {
        THROW_IO_ERROR( error.what() );
    }

    return {};
}


/// The entries of the .Annotation file: every part, and every unit of one, on each copy of a sheet used more than once
static std::vector<ALTIUM_ANNOTATION_ENTRY> annotationsOf( const SCH_SHEET_LIST&                        aHierarchy,
                                                           const SCHEMATIC&                             aSchematic,
                                                           const std::map<const SCH_SCREEN*, wxString>& aSheetFiles,
                                                           const ALTIUM_UNIQUE_IDS&                     aIds )
{
    std::map<const SCH_SCREEN*, int> uses;

    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
        uses[path.LastScreen()]++;

    std::vector<ALTIUM_ANNOTATION_ENTRY> entries;

    for( const SCH_SHEET_PATH& path : aHierarchy )
    {
        const SCH_SCREEN* screen = path.LastScreen();

        if( uses[screen] < 2 )
            continue;

        const size_t first = entries.size();

        for( const SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL& symbol = static_cast<const SCH_SYMBOL&>( *item );

            // a power port has no designator
            if( !symbol.GetLibSymbolRef() || isPowerPort( symbol ) )
                continue;

            ALTIUM_ANNOTATION_ENTRY entry;
            entry.m_logicalDesignator = symbol.GetField( FIELD_T::REFERENCE )->GetText();
            entry.m_unit = symbol.GetUnitSelection( &path );
            entry.m_documentName = aSheetFiles.at( screen );
            entry.m_channelName = path.Last()->GetName();
            entry.m_uniqueId = AltiumPathOf( path, symbol.m_Uuid, aIds );
            entry.m_physicalDesignator = symbol.GetRef( &path, false );
            entries.push_back( entry );
        }

        // the screen keeps its symbols in no order that an export could rely on
        std::sort( entries.begin() + first, entries.end(),
                   []( const ALTIUM_ANNOTATION_ENTRY& aFirst, const ALTIUM_ANNOTATION_ENTRY& aSecond )
                   {
                       return aFirst.m_uniqueId < aSecond.m_uniqueId;
                   } );
    }

    return entries;
}


/// A sheet name as the stem of a file name, or nothing where it is no name a file can have
static wxString documentNameOf( const wxString& aSheetName )
{
    wxString name = aSheetName;
    name.Trim( true ).Trim( false );

    for( const wxUniChar bad : { '/', '\\', ':', '*', '?', '"', '<', '>', '|' } )
        name.Replace( wxString( bad ), wxS( "_" ) );

    // Altium's own name for the first sheet of a hierarchy is not one the project chose
    if( name.IsEmpty() || name == wxS( "/" ) || name.Lower() == wxS( "root" ) )
        return wxEmptyString;

    return name;
}


ALTIUM_PROJECT_FILE::ERC_LEVELS ALTIUM_SCHDOC_WRITER::ErcLevelsOf( const SCHEMATIC& aSchematic )
{
    // Only the rules KiCad has a counterpart of are mapped: a net of one pin and the others have none, so they keep
    // Altium's own level
    ALTIUM_PROJECT_FILE::ERC_LEVELS levels;
    levels[ALTIUM_PROJECT_FILE::ERC_UNCONNECTED_PIN] =
            ALTIUM_PROJECT_FILE::ErcLevelOf( aSchematic.ErcSettings().GetSeverity( ERCE_PIN_NOT_CONNECTED ) );
    return levels;
}


std::string ALTIUM_SCHDOC_WRITER::ProjectText( const std::vector<wxString>&           aDocuments,
                                               const ALTIUM_PROJECT_FILE::ERC_LEVELS& aLevels )
{
    return ALTIUM_PROJECT_FILE::Text( aDocuments, aLevels );
}


void ALTIUM_SCHDOC_WRITER::WriteHarnessFile( const wxString& aPath, const ALTIUM_HARNESS_TYPES& aTypes )
{
    // an overbar is written as the entries' own records write it
    const std::string lines( overbarToAltium( wxString::FromUTF8( aTypes.Text() ) ).utf8_str() );
    FILE*             output = wxFopen( aPath, wxS( "wb" ) );

    if( !output )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aPath ) );

    size_t count = fwrite( lines.data(), 1, lines.size(), output );

    if( fclose( output ) != 0 || count != lines.size() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aPath ) );
}


void ALTIUM_SCHDOC_WRITER::WriteTopSheet( const wxString&                                     aPath,
                                          const std::vector<std::pair<SCH_SHEET*, wxString>>& aTops,
                                          SCHEMATIC&                                          aSchematic ) const
{
    // a sheet of its own, which is no part of the design; the sheet owns its screen, the screen its symbols
    SCH_SHEET   above( &aSchematic );
    SCH_SCREEN* screen = new SCH_SCREEN( &aSchematic );
    above.SetScreen( screen );
    screen->SetFileName( aPath );

    constexpr int COLUMNS = 5;

    if( aTops.size() > 4 * COLUMNS )
    {
        PAGE_INFO page( PAGE_SIZE_TYPE::A0 );
        screen->SetPageSettings( page );
    }

    const auto mils = []( int aMils )
    {
        return schIUScale.MilsToIU( aMils );
    };

    std::map<const SCH_SCREEN*, wxString> files;
    std::set<wxString>                    names;

    for( size_t index = 0; index < aTops.size(); index++ )
    {
        const auto& [top, document] = aTops[index];
        const int column = static_cast<int>( index ) % COLUMNS;
        const int row = static_cast<int>( index ) / COLUMNS;

        SCH_SHEET* symbol = new SCH_SHEET( &above, VECTOR2I( mils( 1000 + 2000 * column ), mils( 1000 + 1500 * row ) ),
                                           VECTOR2I( mils( 1500 ), mils( 800 ) ) );
        const_cast<KIID&>( symbol->m_Uuid ) = top->m_Uuid;
        symbol->SetScreen( top->GetScreen() );

        const wxString stem = top->GetName().IsEmpty() ? wxFileName( document ).GetName() : top->GetName();
        wxString       name = stem;

        for( int suffix = 1; !names.insert( name.Lower() ).second; suffix++ )
            name = wxString::Format( wxS( "%s_%d" ), stem, suffix );

        symbol->SetName( name );
        symbol->SetFileName( document );
        symbol->AutoplaceFields( nullptr, AUTOPLACE_AUTO );
        screen->Append( symbol );
        files[top->GetScreen()] = document;
    }

    SCH_SHEET_PATH path;
    path.push_back( &above );

    const ALTIUM_UNIQUE_IDS    ids = AltiumSchematicIds( aSchematic );
    const std::vector<uint8_t> bytes = Serialize( *screen, path, aSchematic, files, true, nullptr, nullptr, &ids );

    FILE* output = wxFopen( aPath, wxS( "wb" ) );

    if( !output )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aPath ) );

    size_t count = fwrite( bytes.data(), 1, bytes.size(), output );

    if( fclose( output ) != 0 || count != bytes.size() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aPath ) );
}


void ALTIUM_SCHDOC_WRITER::WriteAnnotationFile( const wxString&                             aPath,
                                                const std::vector<ALTIUM_ANNOTATION_ENTRY>& aEntries )
{
    const std::string text = AltiumAnnotationText( aEntries );
    FILE*             output = wxFopen( aPath, wxS( "wb" ) );

    if( !output )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aPath ) );

    size_t count = fwrite( text.data(), 1, text.size(), output );

    if( fclose( output ) != 0 || count != text.size() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aPath ) );
}


std::vector<wxString> ALTIUM_SCHDOC_WRITER::WriteHierarchy( const wxString& aRootFile, SCH_SHEET* aRootSheet,
                                                            const SCHEMATIC& aSchematic, OMISSIONS* aOmissions,
                                                            ALTIUM_HARNESS_TYPES*                 aHarnessTypes,
                                                            std::vector<ALTIUM_ANNOTATION_ENTRY>* aAnnotations ) const
{
    ALTIUM_HARNESS_TYPES  localTypes;
    ALTIUM_HARNESS_TYPES& harnessTypes = aHarnessTypes ? *aHarnessTypes : localTypes;

    wxFileName root( aRootFile );
    root.SetExt( wxS( "SchDoc" ) );

    SCH_SHEET_LIST hierarchy( aRootSheet );

    // Every screen once, under the first path that reaches it; the root takes the name it was given
    std::vector<const SCH_SHEET_PATH*>    paths;
    std::map<const SCH_SCREEN*, wxString> fileOfScreen;
    std::set<wxString>                    usedNames;

    // The top sheet keeps the name the project records for it, which for a design made from Altium's is that of the
    // document it came from; with none, it takes the name it was given
    wxString rootName = root.GetFullName();

    if( wxString recorded = documentNameOf( aRootSheet->GetName() ); !recorded.IsEmpty() )
        rootName = recorded + wxS( ".SchDoc" );

    fileOfScreen[aRootSheet->GetScreen()] = rootName;
    usedNames.insert( rootName.Lower() );

    for( const SCH_SHEET_PATH& path : hierarchy )
    {
        SCH_SCREEN* screen = path.LastScreen();

        if( !screen || fileOfScreen.count( screen ) )
        {
            if( screen && screen == aRootSheet->GetScreen() && path.size() == 1 )
                paths.insert( paths.begin(), &path );

            continue;
        }

        wxFileName name( path.Last()->GetFileName() );
        wxString   stem = name.GetName().IsEmpty() ? wxString( wxS( "sheet" ) ) : name.GetName();
        wxString   candidate = stem + wxS( ".SchDoc" );

        for( int suffix = 1; usedNames.count( candidate.Lower() ); suffix++ )
            candidate = wxString::Format( wxS( "%s_%d.SchDoc" ), stem, suffix );

        usedNames.insert( candidate.Lower() );
        fileOfScreen[screen] = candidate;
        paths.push_back( &path );
    }

    if( paths.empty() || paths.front()->LastScreen() != aRootSheet->GetScreen() )
        THROW_IO_ERROR( wxS( "The root sheet has no screen" ) );

    // Names join across all top-level sheets, which are written one by one: what is drawn for them is worked out over
    // all of them
    const std::vector<SCH_SHEET*> tops = aSchematic.GetTopLevelSheets();
    const bool isOfSeveralTops = tops.size() > 1 && std::find( tops.begin(), tops.end(), aRootSheet ) != tops.end();
    const SCH_SHEET_LIST linked = isOfSeveralTops ? aSchematic.Hierarchy() : hierarchy;

    // With one sheet there is nothing to join across sheets, and no port is needed
    const bool isFlat = linked.size() < 2;

    std::vector<wxString> written;
    std::vector<wxString> documentNames;

    const ALTIUM_UNIQUE_IDS ids = AltiumSchematicIds( aSchematic );

    // What is drawn for Altium alone, written with the sheets and never put on their screens
    const ALTIUM_SHEET_LINKS links( linked );

    // the report is of the whole design, and is made once
    if( aOmissions && ( !isOfSeveralTops || aRootSheet == tops.front() ) )
    {
        for( const wxString& what : links.NotKept() )
            ( *aOmissions )[std::string( what.utf8_str() )]++;
    }

    for( const SCH_SHEET_PATH* path : paths )
    {
        const SCH_SCREEN*    screen = path->LastScreen();
        const wxString&      name = fileOfScreen.at( screen );
        std::vector<uint8_t> bytes =
                Serialize( *screen, *path, aSchematic, fileOfScreen, isFlat, aOmissions, &harnessTypes, &ids,
                           links.AddedTo( *screen ), links.NetLabels(), links.LeftOutOf( *screen ) );

        wxFileName target( root );
        target.SetFullName( name );

        FILE* output = wxFopen( target.GetFullPath(), wxS( "wb" ) );

        if( !output )
            THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), target.GetFullPath() ) );

        size_t count = fwrite( bytes.data(), 1, bytes.size(), output );

        if( fclose( output ) != 0 || count != bytes.size() )
            THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), target.GetFullPath() ) );

        written.push_back( target.GetFullPath() );
        documentNames.push_back( name );
    }

    // Without the file that says what each type holds, Altium reports a fatal error
    if( !harnessTypes.IsEmpty() )
    {
        wxFileName harnessFile( root );
        harnessFile.SetExt( wxS( "Harness" ) );

        WriteHarnessFile( harnessFile.GetFullPath(), harnessTypes );

        written.push_back( harnessFile.GetFullPath() );
        documentNames.push_back( harnessFile.GetFullName() );
    }

    // Each copy of a sheet used more than once has designators of its own, which the sheet's one document cannot hold
    std::vector<ALTIUM_ANNOTATION_ENTRY> annotations = annotationsOf( hierarchy, aSchematic, fileOfScreen, ids );

    if( !annotations.empty() )
    {
        wxFileName annotationFile( root );
        annotationFile.SetExt( wxS( "Annotation" ) );

        WriteAnnotationFile( annotationFile.GetFullPath(), annotations );

        written.push_back( annotationFile.GetFullPath() );
        documentNames.push_back( annotationFile.GetFullName() );

        if( aAnnotations )
            aAnnotations->insert( aAnnotations->end(), annotations.begin(), annotations.end() );
    }

    wxFileName project( root );
    project.SetExt( wxS( "PrjPcb" ) );

    std::string text = ProjectText( documentNames, ErcLevelsOf( aSchematic ) );
    FILE*       output = wxFopen( project.GetFullPath(), wxS( "wb" ) );

    if( !output )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), project.GetFullPath() ) );

    size_t count = fwrite( text.data(), 1, text.size(), output );

    if( fclose( output ) != 0 || count != text.size() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), project.GetFullPath() ) );

    written.push_back( project.GetFullPath() );
    return written;
}
