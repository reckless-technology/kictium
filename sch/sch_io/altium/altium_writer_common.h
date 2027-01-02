/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a schematic library and the
 * binary pin record, re-implemented here from reading its SchLib writer.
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

#ifndef ALTIUM_WRITER_COMMON_H_
#define ALTIUM_WRITER_COMMON_H_

/**
 * @file altium_writer_common.h
 *
 * What the Altium schematic library writer and the schematic document writer share: the text record, the font
 * table, Altium's units and enumerations, and the writer of one component's records. Internal to the two writers.
 */

#include <io/altium/altium_component_kind.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <limits>
#include <memory>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>

#include <wx/mstream.h>
#include <wx/wxcrt.h>
#include <wx/zstream.h>

#include <font/font.h>
#include <font/outline_font.h>
#include <io/altium/altium_project_file.h>
#include <io/altium/altium_writer_primitives.h>
#include <io/altium/compound_file_writer.h>
#include <ki_exception.h>
#include <string_utils.h>
#include <lib_symbol.h>
#include <pin_type.h>
#include <sch_field.h>
#include <sch_pin.h>
#include <sch_shape.h>
#include <sch_symbol.h>
#include <sch_text.h>
#include <transform.h>

#include "sch_io_altium.h"

#include <fmt/format.h>

namespace ALTIUM_WRITING
{


/// Altium's coordinates are in units of 10 mil with a fraction of 1/100000 of a unit; KiCad's schematic unit is 100 nm.
constexpr int UNIT = 2540;
constexpr int FRACTION_DIVISOR = 100000;

constexpr int RECORD_COMPONENT = 1;
constexpr int RECORD_PIN = 2;

/// What a library's export reports of the hidden pins it has to show: see SYMBOL_WRITER
inline const wxString HIDDEN_PIN_LOSS =
        wxS( "hidden pins (written as pins of no length, as Altium connects nothing to a hidden pin)" );
inline const wxString RENAMED_FIELD_LOSS =
        wxS( "fields named Comment or Designator (written as KiCad_<name>, as Altium keeps those names)" );
constexpr int RECORD_LABEL = 4;
constexpr int RECORD_BEZIER = 5;
constexpr int RECORD_POLYLINE = 6;
constexpr int RECORD_POLYGON = 7;
constexpr int RECORD_ELLIPSE = 8;
constexpr int RECORD_ARC = 12;
constexpr int RECORD_LINE = 13;
constexpr int RECORD_RECTANGLE = 14;
constexpr int RECORD_DESIGNATOR = 34;
constexpr int RECORD_PARAMETER = 41;
constexpr int RECORD_IMPLEMENTATION_LIST = 44;
constexpr int RECORD_IMPLEMENTATION = 45;

constexpr int DEFAULT_ALTIUM_COLOR = 0x000080; // Altium's dark red, the colour of a library body

/// Altium's system font, the face a font that names none of its own is drawn in
constexpr const char* SYSTEM_FONT_FACE = "Arial";

/// The owner part of an object that belongs to no part of a component: a parameter, or anything on the sheet itself
constexpr int NO_PART = -1;


struct SPLIT_COORDINATE
{
    int m_whole;
    int m_fraction;
};


inline SPLIT_COORDINATE splitCoordinate( int aInternalUnits )
{
    int whole = aInternalUnits / UNIT; // towards zero, as Altium's fraction carries the sign of the whole
    int remainder = aInternalUnits - whole * UNIT;
    int fraction = static_cast<int>( std::lround( remainder * static_cast<double>( FRACTION_DIVISOR ) / UNIT ) );

    return { whole, fraction };
}


/**
 * The importer reduces every coordinate it reads to a multiple of this many internal units
 * (Altium2KiCadUnit, in altium_parser_sch.cpp), so a coordinate written off that grid does not come
 * back as it was written.  Everything written is put on the grid first, which makes an export
 * exactly re-readable.  Ten internal units is a hundredth of a micrometre.
 */
constexpr int IMPORT_GRID = 10;


/// A coordinate on the grid the importer reads, rounded away from zero at a half step as it rounds
inline int onImportGrid( int aInternalUnits )
{
    return static_cast<int>( std::lround( aInternalUnits / static_cast<double>( IMPORT_GRID ) ) ) * IMPORT_GRID;
}


/**
 * The anchor to write for a text, so that the importer puts the text back where it is now.
 *
 * The importer reduces the anchor it reads to IMPORT_GRID and then adds the offset of the face's
 * metrics, which it does not reduce.  So writing position - offset comes back up to half a step
 * out, and a text whose position sits near a step boundary moves a whole step: that is what made a
 * Cambria label's round trip differ on macOS and not on Linux (#311), where the same half step fell
 * clear of the boundary.  The anchor is therefore solved for, not rounded into: it is the grid point
 * which, once the importer has added the offset back, reduces to the grid point the position reduces
 * to now.  One step either side of the first guess always holds such a point, because a value
 * halfway between two steps rounds away from zero rather than towards the point we want.
 *
 * Exact where the file is read on the machine that wrote it, which is what the round-trip test does.
 * A reader whose face metrics differ measures a different offset and can still land a step away; no
 * single anchor can serve metrics that are not knowable when writing.
 */
inline int anchorOnGrid( int aPosition, int aOffset )
{
    const int target = onImportGrid( aPosition );
    const int guess = onImportGrid( target - aOffset );

    for( int step = 0; step <= 2; step = ( step > 0 ? -step : -step + 1 ) )
    {
        const int anchor = guess + step * IMPORT_GRID;

        if( onImportGrid( anchor + aOffset ) == target )
            return anchor;
    }

    return guess;
}


inline VECTOR2I anchorOnGrid( const VECTOR2I& aPosition, const VECTOR2I& aOffset )
{
    return VECTOR2I( anchorOnGrid( aPosition.x, aOffset.x ), anchorOnGrid( aPosition.y, aOffset.y ) );
}


inline int colorToAltium( const KIGFX::COLOR4D& aColor )
{
    if( aColor == KIGFX::COLOR4D::UNSPECIFIED )
        return DEFAULT_ALTIUM_COLOR;

    int red = static_cast<int>( std::lround( aColor.r * 255.0 ) );
    int green = static_cast<int>( std::lround( aColor.g * 255.0 ) );
    int blue = static_cast<int>( std::lround( aColor.b * 255.0 ) );

    return red | ( green << 8 ) | ( blue << 16 );
}


/// Altium's four line widths: smallest, small, medium, large
inline int lineWidthIndex( int aWidth )
{
    static const int widths[4] = { 254, 2540, 7620, 12700 };

    if( aWidth <= 0 )
        return 1;

    int best = 0;

    for( int i = 1; i < 4; i++ )
    {
        if( std::abs( widths[i] - aWidth ) < std::abs( widths[best] - aWidth ) )
            best = i;
    }

    return best;
}


inline int lineStyleIndex( LINE_STYLE aStyle )
{
    switch( aStyle )
    {
    case LINE_STYLE::DASH: return 1;
    case LINE_STYLE::DOT: return 2;
    case LINE_STYLE::DASHDOT:
    case LINE_STYLE::DASHDOTDOT: return 3;
    default: return 0;
    }
}


/// A string's value as a record holds it
inline wxString altiumStringValue( const wxString& aText )
{
    // The importer escapes the text variables its text holds, so a text it escaped is written as it was
    wxString value = aText;
    value.Replace( wxS( "\\${" ), wxS( "${" ) );
    value.Replace( wxS( "\\@{" ), wxS( "@{" ) );

    // A record ends a value at "|", so none may hold one
    value.Replace( wxS( "|" ), wxS( "_" ) );
    return value;
}


/// The name by which a placed symbol is known in its library
inline wxString altiumLibraryReference( const SCH_SYMBOL& aSymbol )
{
    const wxString name = UnescapeString( aSymbol.GetLibId().GetLibItemName().wx_str() );

    if( !name.IsEmpty() || !aSymbol.GetLibSymbolRef() )
        return name;

    return UnescapeString( aSymbol.GetLibSymbolRef()->GetName() );
}


/**
 * The parameters a component has besides its "Comment", which is its value: each under the name it is written with.
 * A field whose name Altium keeps for itself is renamed.
 */
inline std::vector<std::pair<wxString, const SCH_FIELD*>> altiumParametersOf( const std::vector<SCH_FIELD*>& aFields )
{
    std::vector<std::pair<wxString, const SCH_FIELD*>> parameters;

    for( const SCH_FIELD* field : aFields )
    {
        if( field->GetId() == FIELD_T::USER && IsAltiumReservedParameter( field->GetName() ) )
            parameters.emplace_back( ALTIUM_RENAMED_FIELD_PREFIX + field->GetName(), field );
        else if( field->GetId() == FIELD_T::USER )
            parameters.emplace_back( field->GetName(), field );
        else if( field->GetId() == FIELD_T::DATASHEET && !field->GetText().IsEmpty() )
            parameters.emplace_back( wxS( "Datasheet" ), field );
    }

    return parameters;
}


/**
 * A text of KiCad's as Altium states it, for the texts whose special strings the importer turns into variables.
 * KiCad's variables become Altium's special strings ("${ALTIUM_VALUE}" is "=VALUE"), the text between them
 * quoted, and what the importer escaped is unescaped. A text the importer would read otherwise is written as it is.
 */
inline wxString altiumSpecialText( const wxString& aText )
{
    static const std::map<wxString, wxString> names = {
        { wxS( "ALTIUM_VALUE" ), wxS( "VALUE" ) },
        { wxS( "VALUE" ), wxS( "COMMENT" ) },
        { wxS( "ISSUE_DATE" ), wxS( "DATE" ) },
        { wxS( "#" ), wxS( "SHEETNUMBER" ) },
        { wxS( "##" ), wxS( "SHEETTOTAL" ) },
        { wxS( "COMPANY" ), wxS( "COMPANYNAME" ) },
        { wxS( "FILENAME" ), wxS( "DOCUMENTNAME" ) },
        { wxS( "FILEPATH" ), wxS( "DOCUMENTFULLPATHANDNAME" ) },
        { wxS( "CURRENT_TIME_LOCALE" ), wxS( "CURRENTTIME" ) },
    };

    wxString plain = aText;
    plain.Replace( wxS( "\\${" ), wxS( "\x01{" ) );
    plain.Replace( wxS( "\\@{" ), wxS( "\x02{" ) );

    wxString result;
    wxString literal;
    bool     hasVariable = false;
    bool     isUsable = true;

    for( size_t i = 0; i < plain.length(); i++ )
    {
        if( plain[i] == '$' && i + 1 < plain.length() && plain[i + 1] == '{' )
        {
            size_t end = plain.find( '}', i );

            if( end == wxString::npos )
            {
                isUsable = false;
                break;
            }

            wxString name = plain.substr( i + 2, end - i - 2 );

            if( name.empty() || name.Contains( wxS( "{" ) ) || name.Contains( wxS( ":" ) ) )
            {
                isUsable = false;
                break;
            }

            if( auto found = names.find( name ); found != names.end() )
                name = found->second;

            if( !literal.empty() )
            {
                result += wxS( "'" ) + literal + wxS( "'+" );
                literal.clear();
            }

            result += name + wxS( "+" );
            hasVariable = true;
            i = end;
        }
        else
        {
            literal += plain[i];
        }
    }

    if( hasVariable && isUsable && !literal.Contains( wxS( "'" ) ) && !literal.Contains( wxS( "+" ) ) )
    {
        if( !literal.empty() )
            result += wxS( "'" ) + literal + wxS( "'" );
        else if( result.EndsWith( wxS( "+" ) ) )
            result.RemoveLast();

        result.Replace( wxS( "\x01{" ), wxS( "${" ) );
        result.Replace( wxS( "\x02{" ), wxS( "@{" ) );
        return wxS( "=" ) + result;
    }

    wxString unescaped = aText;
    unescaped.Replace( wxS( "\\${" ), wxS( "${" ) );
    unescaped.Replace( wxS( "\\@{" ), wxS( "@{" ) );
    return unescaped;
}


/// One record of "|KEY=value|KEY=value" text, in a length-prefixed block
class TEXT_RECORD
{
public:
    explicit TEXT_RECORD( int aRecordId )
    {
        if( aRecordId > 0 )
            AddInt( "RECORD", aRecordId );
    }

    void AddRaw( const std::string& aKey, const std::string& aValue )
    {
        m_text += '|';
        m_text += aKey;
        m_text += '=';
        m_text += aValue;
    }

    void AddInt( const std::string& aKey, int aValue ) { AddRaw( aKey, std::to_string( aValue ) ); }

    void AddBool( const std::string& aKey, bool aValue )
    {
        if( aValue )
            AddRaw( aKey, "T" );
    }

    /// A string: Latin-1 as Altium's files have it, with the UTF-8 form beside it where Latin-1 cannot hold it
    void AddString( const std::string& aKey, const wxString& aText )
    {
        const wxString aValue = altiumStringValue( aText );

        bool        isLossless = true;
        std::string latin1 = toLatin1( aValue, isLossless );

        if( !isLossless )
            AddRaw( "%UTF8%" + aKey, std::string( aValue.utf8_str() ) );

        AddRaw( aKey, latin1 );
    }

    /// A text whose special strings the importer reads: see altiumSpecialText()
    void AddSpecialText( const std::string& aKey, const wxString& aText )
    {
        AddString( aKey, altiumSpecialText( aText ) );
    }

    /// A length: the whole part, and the fraction when there is one
    void AddCoordinate( const std::string& aKey, int aInternalUnits )
    {
        SPLIT_COORDINATE split = splitCoordinate( onImportGrid( aInternalUnits ) );

        AddInt( aKey, split.m_whole );

        if( split.m_fraction != 0 )
            AddInt( aKey + "_Frac", split.m_fraction );
    }

    /// A point of KiCad's, y down, as Altium's, y up
    void AddPoint( const std::string& aKeyX, const std::string& aKeyY, const VECTOR2I& aPoint )
    {
        AddCoordinate( aKeyX, aPoint.x );
        AddCoordinate( aKeyY, -aPoint.y );
    }

    /// An angle in degrees, formatted without regard to the locale
    void AddAngle( const std::string& aKey, double aDegrees ) { AddRaw( aKey, fmt::format( "{:.9f}", aDegrees ) ); }

    std::vector<uint8_t> ToBlock() const { return propertyBlock( m_text ); }

private:
    std::string m_text;
};


/// Whether a symbol is a net tie: KiCad's net tie symbols say so in their keywords and footprint filters, and name a
/// footprint of the NetTie library or one so called
inline bool isNetTieSymbol( const SCH_SYMBOL& aSymbol )
{
    const LIB_SYMBOL* part = aSymbol.GetLibSymbolRef().get();

    if( part )
    {
        if( part->GetKeyWords().Lower().Contains( wxS( "net tie" ) ) )
            return true;

        for( const wxString& filter : part->GetFPFilters() )
        {
            if( filter.Lower().StartsWith( wxS( "net" ) ) && filter.Lower().Contains( wxS( "tie" ) ) )
                return true;
        }
    }

    LIB_ID footprint;
    footprint.Parse( aSymbol.GetField( FIELD_T::FOOTPRINT )->GetText(), true );

    return footprint.GetLibNickname().wx_str() == wxS( "NetTie" )
           || footprint.GetLibItemName().wx_str().StartsWith( wxS( "NetTie" ) );
}


/// A part's ComponentKind, which its component on the board has too
inline int altiumComponentKind( const SCH_SYMBOL& aSymbol )
{
    // A power flag is there for the rule check alone, and the board has no part for it. As a graphical part Altium
    // compares no component, pin or net of it with the board, and reports no net undriven for it
    if( aSymbol.IsPower() )
        return ALTIUM_COMPONENT_KIND::GRAPHICAL;

    return ALTIUM_COMPONENT_KIND::Of( isNetTieSymbol( aSymbol ), aSymbol.GetExcludedFromBoard(),
                                      aSymbol.GetExcludedFromBOM() );
}


/// A parameter's value as it is written. Altium drops the spaces at its ends on a board when it next saves it, so
/// neither document holds any
inline wxString altiumParameterValue( const wxString& aText )
{
    size_t first = 0;
    size_t last = aText.length();

    while( first < last && aText[first].GetValue() <= ' ' )
        first++;

    while( last > first && aText[last - 1].GetValue() <= ' ' )
        last--;

    return aText.Mid( first, last - first );
}


/// KiCad's "~{OE}" is Altium's "O\E\": every character struck over is followed by a backslash
inline wxString overbarToAltium( const wxString& aName )
{
    wxString result;

    for( size_t i = 0; i < aName.length(); i++ )
    {
        if( aName[i] == '~' && i + 1 < aName.length() && aName[i + 1] == '{' )
        {
            size_t close = aName.find( '}', i + 2 );

            if( close != wxString::npos )
            {
                for( size_t k = i + 2; k < close; k++ )
                {
                    result += aName[k];
                    result += '\\';
                }

                i = close;
                continue;
            }
        }

        result += aName[i];
    }

    return result;
}


/// KiCad's stacked "[1,2,3]" is Altium's "1,2,3"
inline wxString pinNumberToAltium( const wxString& aNumber )
{
    if( aNumber.length() > 2 && aNumber.StartsWith( "[" ) && aNumber.EndsWith( "]" ) )
        return aNumber.Mid( 1, aNumber.length() - 2 );

    return aNumber;
}


inline int altiumElectricalType( ELECTRICAL_PINTYPE aType )
{
    switch( aType )
    {
    case ELECTRICAL_PINTYPE::PT_INPUT: return 0;
    case ELECTRICAL_PINTYPE::PT_BIDI: return 1;
    case ELECTRICAL_PINTYPE::PT_OUTPUT: return 2;
    case ELECTRICAL_PINTYPE::PT_OPENCOLLECTOR: return 3;
    case ELECTRICAL_PINTYPE::PT_TRISTATE: return 5;
    case ELECTRICAL_PINTYPE::PT_OPENEMITTER: return 6;
    case ELECTRICAL_PINTYPE::PT_POWER_IN: return 7;

    // A power output drives its net, which Altium's power type does not: that one is a supply's input. As an output
    // it is counted with the other outputs of the net, as KiCad counts it
    case ELECTRICAL_PINTYPE::PT_POWER_OUT: return 2;
    default: return 4; // passive, which is also the closest of Altium's to "free", "no connection" and "unspecified"
    }
}


/// What Altium needs to know of a text's font: its face, its cell and its style
struct ALTIUM_TEXT_STYLE
{
    wxString m_face;       ///< empty when the text is in none of Altium's faces
    int      m_cellHeight; ///< descender line to ascender line, a multiple of 10 internal units
    bool     m_isBold;
    bool     m_isItalic;

    bool operator<( const ALTIUM_TEXT_STYLE& aOther ) const
    {
        return std::tie( m_face, m_cellHeight, m_isBold, m_isItalic )
               < std::tie( aOther.m_face, aOther.m_cellHeight, aOther.m_isBold, aOther.m_isItalic );
    }
};


/**
 * The style that makes the importer draw \a aText as it is. A text in an outline font carries the face the importer
 * drew it in; the importer sizes a text from the font's cell, so the cell is the one that gives back the text's size.
 * Any other text takes \a aDefaultFace and a cell of twice its height.
 */
inline ALTIUM_TEXT_STYLE styleOf( const EDA_TEXT& aText, const wxString& aDefaultFace )
{
    int               height = std::max( 1, aText.GetTextSize().y );
    ALTIUM_TEXT_STYLE style = { aDefaultFace, height * 2, aText.IsBold(), aText.IsItalic() };

    KIFONT::FONT* font = aText.GetFont();

    if( font && font->IsOutline() )
    {
        const KIFONT::OUTLINE_FONT* outline = static_cast<const KIFONT::OUTLINE_FONT*>( font );

        style.m_face = font->GetName();

        double sizePerCell = outline->GetTextSizeForAscentPlusDescent( 1000000.0 ) / 1000000.0;
        int    estimate = static_cast<int>( std::lround( height / sizePerCell / 10.0 ) ) * 10;
        int    bestCell = estimate;
        int    bestError = std::numeric_limits<int>::max();

        // sizes come from cells in steps of 10 units, so the cell that gives the size is within a few steps
        for( int step = 0; step <= 6; step = ( step > 0 ? -step : -step + 1 ) )
        {
            int cell = estimate + step * 10;

            if( cell <= 0 )
                continue;

            int error = std::abs( static_cast<int>( std::lround( outline->GetTextSizeForAscentPlusDescent( cell ) ) )
                                  - height );

            if( error < bestError )
            {
                bestError = error;
                bestCell = cell;
            }

            if( error == 0 )
                break;
        }

        style.m_cellHeight = bestCell;
    }

    return style;
}


/// The fonts of a library: the header names them, the text records refer to them by number
class FONT_TABLE
{
public:
    explicit FONT_TABLE( const wxString& aDefaultFace ) :
            m_defaultFace( aDefaultFace )
    {
        // Font 1 is the sheet's system font, in which Altium draws pin names and numbers: 10 pt
        m_fonts.push_back( { aDefaultFace, 10 * UNIT, false, false } );
    }

    const wxString& DefaultFace() const { return m_defaultFace; }

    /// The 1-based number of the font a text is in, adding the font if the library has none like it
    int IdFor( const ALTIUM_TEXT_STYLE& aStyle )
    {
        for( size_t i = 0; i < m_fonts.size(); i++ )
        {
            if( !( m_fonts[i] < aStyle ) && !( aStyle < m_fonts[i] ) )
                return static_cast<int>( i ) + 1;
        }

        m_fonts.push_back( aStyle );
        return static_cast<int>( m_fonts.size() );
    }

    const std::vector<ALTIUM_TEXT_STYLE>& Fonts() const { return m_fonts; }

private:
    wxString                       m_defaultFace;
    std::vector<ALTIUM_TEXT_STYLE> m_fonts;
};


/// Altium's justification of a text's anchor, 0 bottom left to 8 top right, from an alignment
inline int altiumJustificationOf( GR_TEXT_H_ALIGN_T aHorizontal, GR_TEXT_V_ALIGN_T aVertical )
{
    int vertical = 0;

    switch( aVertical )
    {
    case GR_TEXT_V_ALIGN_CENTER: vertical = 1; break;
    case GR_TEXT_V_ALIGN_TOP: vertical = 2; break;
    default: vertical = 0; break;
    }

    int horizontal = 0;

    switch( aHorizontal )
    {
    case GR_TEXT_H_ALIGN_CENTER: horizontal = 1; break;
    case GR_TEXT_H_ALIGN_RIGHT: horizontal = 2; break;
    default: horizontal = 0; break;
    }

    return vertical * 3 + horizontal;
}


/// Altium's justification of a text's anchor, 0 bottom left to 8 top right, from KiCad's alignment
inline int altiumJustification( const EDA_TEXT& aText )
{
    return altiumJustificationOf( aText.GetHorizJustify(), aText.GetVertJustify() );
}


/// Text turned a quarter reads upwards; KiCad draws no text upside down, so there is no 180 or 270
inline int altiumOrientation( const EDA_TEXT& aText )
{
    return aText.GetTextAngle().IsVertical() ? 1 : 0;
}


/**
 * How a field of a placed symbol reads on the sheet. KiCad stores a field's angle and alignment relative to its
 * symbol and derives what it draws from the symbol's turn and mirror, so the stored values are not the drawn ones:
 * the drawn ones are what Altium, whose text is in sheet coordinates, is told.
 */
struct FIELD_LAYOUT
{
    int m_orientation;   ///< 0 reads rightwards, 1 upwards
    int m_justification; ///< 0 bottom left to 8 top right
};


inline FIELD_LAYOUT drawnLayoutOf( const SCH_FIELD& aField )
{
    return { aField.GetDrawRotation().IsVertical() ? 1 : 0,
             altiumJustificationOf( aField.GetEffectiveHorizJustify(), aField.GetEffectiveVertJustify() ) };
}


inline std::string uniqueIdFor( const std::string& aSeed )
{
    return ALTIUM_PROJECT_FILE::UniqueId( aSeed );
}


/**
 * Where a component sits in a schematic document. A library's symbol is drawn about its own origin and carries no
 * owner; a placed one is drawn in the sheet's coordinates, turned and mirrored as it is placed, and its records name
 * the component record that owns them.
 */
struct PLACEMENT
{
    const SCH_SYMBOL* m_symbol = nullptr;
    wxString          m_reference;          ///< the designator as the sheet shows it
    int               m_componentIndex = 0; ///< the component record's index in the document
    int               m_sheetHeight = 0;    ///< the importer's sheet offset: Altium's y is this much above KiCad's
    wxString          m_libraryNickname;
    wxString          m_libraryReference;
    std::string       m_uniqueId; ///< the part's id, empty for one made from the symbol's own
};


/**
 * The turns (quarter turns counterclockwise) and mirror that make Altium's placement of \a aSymbol: the importer reads
 * them back as the symbol's orientation, so the pair is the one whose transform is the symbol's.
 */
inline void quarterTurnsOf( const SCH_SYMBOL& aSymbol, int& aTurns, bool& aIsMirrored )
{
    static const SYMBOL_ORIENTATION_T turned[4] = { SYM_ORIENT_0, SYM_ORIENT_90, SYM_ORIENT_180, SYM_ORIENT_270 };

    const TRANSFORM& wanted = aSymbol.GetTransform();

    for( int mirrored = 0; mirrored < 2; mirrored++ )
    {
        for( int turns = 0; turns < 4; turns++ )
        {
            SCH_SYMBOL candidate;
            candidate.SetOrientation( turned[turns] + ( mirrored ? SYM_MIRROR_Y : 0 ) );
            const TRANSFORM& transform = candidate.GetTransform();

            if( transform.x1 == wanted.x1 && transform.y1 == wanted.y1 && transform.x2 == wanted.x2
                && transform.y2 == wanted.y2 )
            {
                aTurns = turns;
                aIsMirrored = mirrored;
                return;
            }
        }
    }

    aTurns = 0;
    aIsMirrored = false;
}


/// One symbol's storage: the records and the pins' fractions
class SYMBOL_WRITER
{
public:
    SYMBOL_WRITER( const LIB_SYMBOL& aSymbol, FONT_TABLE& aFonts, const wxString& aName,
                   const PLACEMENT* aPlacement = nullptr ) :
            m_symbol( aSymbol ),
            m_fonts( aFonts ),
            m_name( aName ),
            m_placement( aPlacement )
    {
        if( m_placement )
            m_recordCount = static_cast<size_t>( m_placement->m_componentIndex );
    }

    void Build()
    {
        // Altium draws in record order, so a filled body written after the pins hides their names: the graphics come
        // first, as Altium writes them
        addComponent();
        addShapes();
        addTexts();
        addPins();
        addFields();
        countUnwrittenItems();
    }

    /// What the symbol has that no record was written for, by reason, with how many
    const std::map<wxString, int>& Losses() const { return m_losses; }

    /// For a graphic that sits on a sheet and not in a symbol: how far Altium's y is above KiCad's
    void SetSheetHeight( int aHeight ) { m_sheetHeight = aHeight; }

    void AddSheetShape( const SCH_SHAPE& aShape )
    {
        for( int mode : modesOf( aShape ) )
            addShape( aShape, mode, NO_PART );
    }

    const std::vector<uint8_t>& Data() const { return m_data; }
    size_t                      RecordCount() const { return m_recordCount; }

    /// The pins' fractional coordinates stream, empty when no pin has a fraction
    std::vector<uint8_t> PinFractionStream() const
    {
        if( m_pinFractions.empty() )
            return {};

        TEXT_RECORD header( 0 );
        header.AddRaw( "HEADER", "PinFrac" );
        header.AddInt( "Weight", static_cast<int>( m_pinFractions.size() ) );
        std::vector<uint8_t> stream = header.ToBlock();

        for( const auto& [index, fractions] : m_pinFractions )
        {
            std::vector<uint8_t> raw;

            for( int fraction : fractions )
                appendLittleEndian( raw, static_cast<uint32_t>( fraction ), 4 );

            std::vector<uint8_t> compressed = zlibCompress( raw );
            std::string          indexName = std::to_string( index );

            std::vector<uint8_t> payload;
            payload.push_back( 0xD0 );
            payload.push_back( static_cast<uint8_t>( indexName.size() ) );
            payload.insert( payload.end(), indexName.begin(), indexName.end() );
            appendLittleEndian( payload, static_cast<uint32_t>( compressed.size() ), 4 );
            payload.insert( payload.end(), compressed.begin(), compressed.end() );

            std::vector<uint8_t> block = binaryBlock( payload );
            stream.insert( stream.end(), block.begin(), block.end() );
        }

        return stream;
    }

private:
    void addRecord( const TEXT_RECORD& aRecord )
    {
        std::vector<uint8_t> block = aRecord.ToBlock();
        m_data.insert( m_data.end(), block.begin(), block.end() );
        m_recordCount++;
    }

    /**
     * The parts a graphic or a text of the symbol is written in, one record each. Altium draws a component's graphic
     * only in the part its OwnerPartId names, and none of its own files gives one an OwnerPartId of -1: a body
     * written so is not drawn at all (#942). So an item KiCad draws in every unit is written once for each part.
     */
    std::vector<int> partsOf( const SCH_ITEM& aItem ) const
    {
        if( aItem.GetUnit() > 0 )
            return { aItem.GetUnit() };

        std::vector<int> parts;

        for( int part = 1; part <= std::max( 1, m_symbol.GetUnitCount() ); part++ )
            parts.push_back( part );

        return parts;
    }

    /**
     * The part a pin is written in. A pin cannot be written once for each part, which would give a part several pins
     * of one number: one KiCad has in every unit of a symbol with several is in Altium's part zero, the part whose
     * pins every part carries, and in a symbol with one unit it is in that part.
     */
    int pinPartOf( const SCH_PIN& aPin ) const
    {
        if( aPin.GetUnit() > 0 )
            return aPin.GetUnit();

        return m_symbol.GetUnitCount() > 1 ? 0 : 1;
    }

    /// The display modes (body styles, from 0) an item is drawn in
    std::vector<int> modesOf( const SCH_ITEM& aItem ) const
    {
        int bodyStyleCount = m_symbol.GetBodyStyleCount();

        if( aItem.GetBodyStyle() > 0 )
            return { aItem.GetBodyStyle() - 1 };

        std::vector<int> modes;

        for( int mode = 0; mode < std::max( 1, bodyStyleCount ); mode++ )
            modes.push_back( mode );

        return modes;
    }

    /// A point of the symbol as the record states it: turned, mirrored and moved to the sheet when it is placed
    VECTOR2I place( const VECTOR2I& aPoint ) const
    {
        if( !m_placement )
            return { aPoint.x, aPoint.y - m_sheetHeight };

        VECTOR2I onSheet = m_placement->m_symbol->GetTransform().TransformCoordinate( aPoint )
                           + m_placement->m_symbol->GetPosition();

        // AddPoint() turns y over; the importer's offset puts Altium's origin at the page's bottom
        return { onSheet.x, onSheet.y - m_placement->m_sheetHeight };
    }

    /// True where the placement turns the symbol at all, or mirrors it
    bool isTurnedOrMirrored() const
    {
        if( !m_placement )
            return false;

        int  turns = 0;
        bool isMirrored = false;
        quarterTurnsOf( *m_placement->m_symbol, turns, isMirrored );
        return turns != 0 || isMirrored;
    }

    /// True where the placement turns the symbol half a turn and does not mirror it: Altium turns its text upside
    /// down with it, which KiCad cannot draw, so the stored text is upright and the file must say it is not
    bool isHalfTurned() const
    {
        if( !m_placement )
            return false;

        int  turns = 0;
        bool isMirrored = false;
        quarterTurnsOf( *m_placement->m_symbol, turns, isMirrored );
        return turns == 2 && !isMirrored;
    }

    /// True where the placement turns the symbol a quarter or three, which stands its text up or lays it down
    bool isQuarterTurned() const { return m_placement && m_placement->m_symbol->GetTransform().x1 == 0; }

    void addOwner( TEXT_RECORD& aRecord, int aPart, int aMode ) const
    {
        if( m_placement )
            aRecord.AddInt( "OwnerIndex", m_placement->m_componentIndex );

        aRecord.AddInt( "OwnerPartId", aPart );

        if( aMode != 0 )
            aRecord.AddInt( "OwnerPartDisplayMode", aMode );
    }

    void addComponent()
    {
        int unitCount = std::max( 1, m_symbol.GetUnitCount() );

        TEXT_RECORD record( RECORD_COMPONENT );
        record.AddString( "LibReference", m_placement ? m_placement->m_libraryReference : m_name );

        wxString description = m_placement ? m_placement->m_symbol->GetField( FIELD_T::DESCRIPTION )->GetText()
                                           : m_symbol.GetDescription();

        if( !description.IsEmpty() )
            record.AddString( "ComponentDescription", UnescapeString( description ) );

        record.AddInt( "PartCount", unitCount + 1 );
        record.AddInt( "DisplayModeCount", std::max( 1, m_symbol.GetBodyStyleCount() ) );
        record.AddInt( "IndexInSheet", -1 );
        record.AddInt( "OwnerPartId", -1 );
        record.AddInt( "CurrentPartId", m_placement ? std::max( 1, m_placement->m_symbol->GetUnit() ) : 1 );
        record.AddRaw( "LibraryPath", "*" );
        record.AddRaw( "SheetPartFileName", "*" );
        record.AddRaw( "TargetFileName", "*" );

        if( m_placement )
        {
            const SCH_SYMBOL* symbol = m_placement->m_symbol;

            // The importer names a part by its source library and reference; with neither it makes a name of its own
            if( !m_placement->m_libraryNickname.IsEmpty() )
                record.AddString( "SourceLibraryName", m_placement->m_libraryNickname + wxS( ".SchLib" ) );

            record.AddPoint( "Location.X", "Location.Y", place( VECTOR2I( 0, 0 ) ) );

            int  turns = 0;
            bool isMirrored = false;
            quarterTurnsOf( *symbol, turns, isMirrored );

            if( turns )
                record.AddInt( "Orientation", turns );

            record.AddBool( "IsMirrored", isMirrored );

            if( m_symbol.GetBodyStyleCount() > 1 && symbol->GetBodyStyle() > 1 )
                record.AddInt( "DisplayMode", symbol->GetBodyStyle() - 1 );

            record.AddRaw( "UniqueID", m_placement->m_uniqueId );

            for( const auto& [field, kind] : ALTIUM_COMPONENT_KIND::Fields( altiumComponentKind( *symbol ) ) )
                record.AddInt( field, kind );
        }
        else
        {
            record.AddRaw( "SourceLibraryName", "*" );
            record.AddRaw( "UniqueID", uniqueIdFor( std::string( m_name.utf8_str() ) ) );
        }

        record.AddInt( "AreaColor", 11599871 );
        record.AddInt( "Color", DEFAULT_ALTIUM_COLOR );
        record.AddBool( "PartIDLocked", true );
        record.AddInt( "AllPinCount", static_cast<int>( m_symbol.GetDrawItems().size( SCH_PIN_T ) ) );
        addRecord( record );
    }

    void addPins()
    {
        for( const SCH_ITEM& item : m_symbol.GetDrawItems()[SCH_PIN_T] )
        {
            const SCH_PIN& pin = static_cast<const SCH_PIN&>( item );

            for( int mode : modesOf( pin ) )
                addPin( pin, mode, pinPartOf( pin ) );
        }
    }

    void addPin( const SCH_PIN& aPin, int aMode, int aPart )
    {
        // Altium connects nothing to a hidden pin, not even a power port lying on its end. So one that can be on a net
        // is not hidden there: it is a pin with no length, name or number, which draws nothing. A hidden pin of no
        // connection stays hidden, as shown it would be one Altium finds unconnected
        const bool isShownToConnect = !aPin.IsVisible() && aPin.GetType() != ELECTRICAL_PINTYPE::PT_NC;

        // a power symbol's own pin is no pin to whoever draws with it
        if( isShownToConnect && !m_symbol.IsPower() )
            m_losses[HIDDEN_PIN_LOSS]++;

        // Altium's location is the end of the pin at the body; KiCad's the end that connects
        int      length = isShownToConnect ? 0 : aPin.GetLength();
        int      orientation = 0;
        VECTOR2I connectionOnSheet = place( aPin.GetPosition() );
        VECTOR2I connection( connectionOnSheet.x, -connectionOnSheet.y ); // in Altium's y up
        VECTOR2I body = connection;

        // Placed turned or mirrored, the side the body lies on turns with it
        PIN_ORIENTATION towardsBody = aPin.GetOrientation();

        if( m_placement )
        {
            VECTOR2I unit = towardsBody == PIN_ORIENTATION::PIN_LEFT    ? VECTOR2I( -1, 0 )
                            : towardsBody == PIN_ORIENTATION::PIN_RIGHT ? VECTOR2I( 1, 0 )
                            : towardsBody == PIN_ORIENTATION::PIN_UP    ? VECTOR2I( 0, -1 )
                                                                        : VECTOR2I( 0, 1 );
            VECTOR2I direction = place( aPin.GetPosition() + unit ) - connectionOnSheet;

            if( std::abs( direction.x ) >= std::abs( direction.y ) )
                towardsBody = direction.x > 0 ? PIN_ORIENTATION::PIN_RIGHT : PIN_ORIENTATION::PIN_LEFT;
            else
                towardsBody = direction.y > 0 ? PIN_ORIENTATION::PIN_DOWN : PIN_ORIENTATION::PIN_UP;
        }

        switch( towardsBody )
        {
        case PIN_ORIENTATION::PIN_LEFT:
            orientation = 0;
            body.x -= length;
            break;
        case PIN_ORIENTATION::PIN_DOWN:
            orientation = 1;
            body.y -= length;
            break;
        case PIN_ORIENTATION::PIN_RIGHT:
            orientation = 2;
            body.x += length;
            break;
        case PIN_ORIENTATION::PIN_UP:
            orientation = 3;
            body.y += length;
            break;
        default: break;
        }

        SPLIT_COORDINATE x = splitCoordinate( body.x );
        SPLIT_COORDINATE y = splitCoordinate( body.y );
        SPLIT_COORDINATE l = splitCoordinate( length );

        for( int whole : { x.m_whole, y.m_whole, l.m_whole } )
        {
            if( !m_placement && ( whole < -32768 || whole > 32767 ) )
                THROW_IO_ERROR( wxString::Format( wxS( "Pin %s is outside what Altium's pin record can place" ),
                                                  aPin.GetNumber() ) );
        }

        int innerEdge = 0;
        int outerEdge = 0;

        switch( aPin.GetShape() )
        {
        case GRAPHIC_PINSHAPE::INVERTED: outerEdge = 1; break;
        case GRAPHIC_PINSHAPE::CLOCK: innerEdge = 3; break;
        case GRAPHIC_PINSHAPE::INVERTED_CLOCK:
            outerEdge = 1;
            innerEdge = 3;
            break;
        case GRAPHIC_PINSHAPE::INPUT_LOW: outerEdge = 4; break;
        case GRAPHIC_PINSHAPE::CLOCK_LOW:
            outerEdge = 4;
            innerEdge = 3;
            break;
        case GRAPHIC_PINSHAPE::OUTPUT_LOW: outerEdge = 17; break;
        default: break;
        }

        // nor has it a clock or an inversion mark to show
        if( isShownToConnect )
        {
            innerEdge = 0;
            outerEdge = 0;
        }

        int conglomerate = orientation;

        if( !aPin.IsVisible() && !isShownToConnect )
            conglomerate |= 0x04;

        // The symbol says whether its pins show names and numbers; a pin with no text size or no name shows none
        if( !isShownToConnect && m_symbol.GetShowPinNames() && aPin.GetNameTextSize() > 0 && !aPin.GetName().IsEmpty()
            && aPin.GetName() != wxS( "~" ) )
        {
            conglomerate |= 0x08;
        }

        if( !isShownToConnect && m_symbol.GetShowPinNumbers() && aPin.GetNumberTextSize() > 0
            && !aPin.GetNumber().IsEmpty() )
        {
            conglomerate |= 0x10;
        }

        if( m_placement )
        {
            // A schematic document's pins are text records, with their fractions in the record
            TEXT_RECORD record( RECORD_PIN );
            addOwner( record, aPart, aMode );
            record.AddInt( "FormalType", 1 );

            if( innerEdge )
                record.AddInt( "Symbol_InnerEdge", innerEdge );

            if( outerEdge )
                record.AddInt( "Symbol_OuterEdge", outerEdge );

            record.AddInt( "Electrical", altiumElectricalType( aPin.GetType() ) );
            record.AddInt( "PinConglomerate", conglomerate );
            record.AddCoordinate( "PinLength", length );
            record.AddCoordinate( "Location.X", body.x );
            record.AddCoordinate( "Location.Y", body.y );
            record.AddInt( "Color", DEFAULT_ALTIUM_COLOR );
            record.AddString( "Name", overbarToAltium( UnescapeString( aPin.GetName() ) ) );
            record.AddString( "Designator", pinNumberToAltium( UnescapeString( aPin.GetNumber() ) ) );
            addRecord( record );
            m_pinCount++;
            return;
        }

        std::vector<uint8_t> payload;
        appendLittleEndian( payload, RECORD_PIN, 4 );
        payload.push_back( 0 );
        appendLittleEndian( payload, static_cast<uint32_t>( aPart ) & 0xFFFF, 2 );
        payload.push_back( static_cast<uint8_t>( aMode ) );
        payload.push_back( static_cast<uint8_t>( innerEdge ) );
        payload.push_back( static_cast<uint8_t>( outerEdge ) );
        payload.push_back( 0 );                      // the symbol inside
        payload.push_back( 0 );                      // the symbol outside
        appendShortString( payload, wxEmptyString ); // description
        payload.push_back( 1 );                      // formal type
        payload.push_back( static_cast<uint8_t>( altiumElectricalType( aPin.GetType() ) ) );
        payload.push_back( static_cast<uint8_t>( conglomerate ) );
        appendLittleEndian( payload, static_cast<uint32_t>( l.m_whole ) & 0xFFFF, 2 );
        appendLittleEndian( payload, static_cast<uint32_t>( x.m_whole ) & 0xFFFF, 2 );
        appendLittleEndian( payload, static_cast<uint32_t>( y.m_whole ) & 0xFFFF, 2 );
        appendLittleEndian( payload, DEFAULT_ALTIUM_COLOR, 4 );
        appendShortString( payload, overbarToAltium( UnescapeString( aPin.GetName() ) ) );
        appendShortString( payload, pinNumberToAltium( UnescapeString( aPin.GetNumber() ) ) );
        appendShortString( payload, wxEmptyString ); // swap id group
        appendShortString( payload, wxS( "|&|" ) );  // part and sequence

        // The default value, empty: every pin record of Altium's own libraries ends with it (36 bytes for a pin
        // named and numbered with one character each), and a library whose pins stop short of it is one Altium
        // Designer fails to load, "Error Reading/Writing" (#941)
        appendShortString( payload, wxEmptyString );

        std::vector<uint8_t> block = binaryBlock( payload );
        m_data.insert( m_data.end(), block.begin(), block.end() );
        m_recordCount++;

        if( x.m_fraction || y.m_fraction || l.m_fraction )
            m_pinFractions[m_pinCount] = { x.m_fraction, y.m_fraction, l.m_fraction };

        m_pinCount++;
    }

    void addStrokeAndFill( TEXT_RECORD& aRecord, const SCH_SHAPE& aShape, bool aIsFillable )
    {
        STROKE_PARAMS stroke = aShape.GetStroke();

        aRecord.AddInt( "LineWidth", lineWidthIndex( stroke.GetWidth() ) );
        aRecord.AddInt( "Color", colorToAltium( stroke.GetColor() ) );

        if( aIsFillable && aShape.IsSolidFill() )
        {
            KIGFX::COLOR4D fill = aShape.GetFillColor();

            if( aShape.GetFillMode() == FILL_T::FILLED_SHAPE )
                fill = stroke.GetColor();

            aRecord.AddInt( "AreaColor", colorToAltium( fill ) );
            aRecord.AddBool( "IsSolid", true );
        }
    }

    void addShapes()
    {
        for( const SCH_ITEM& item : m_symbol.GetDrawItems()[SCH_SHAPE_T] )
        {
            const SCH_SHAPE& shape = static_cast<const SCH_SHAPE&>( item );

            for( int mode : modesOf( shape ) )
            {
                for( int part : partsOf( shape ) )
                    addShape( shape, mode, part );
            }
        }
    }

    void addShape( const SCH_SHAPE& aShape, int aMode, int aPart )
    {
        switch( aShape.GetShape() )
        {
        case SHAPE_T::RECTANGLE:
        {
            TEXT_RECORD record( RECORD_RECTANGLE );
            addOwner( record, aPart, aMode );

            // Altium's rectangle runs from its location, the lower left corner, to its corner, the upper right, in
            // every file of its own; KiCad's start and end can be any two opposite corners. Altium's y is up, so its
            // lower edge is KiCad's greater y.
            VECTOR2I first = place( aShape.GetPosition() );
            VECTOR2I second = place( aShape.GetEnd() );
            record.AddPoint( "Location.X", "Location.Y",
                             VECTOR2I( std::min( first.x, second.x ), std::max( first.y, second.y ) ) );
            record.AddPoint( "Corner.X", "Corner.Y",
                             VECTOR2I( std::max( first.x, second.x ), std::min( first.y, second.y ) ) );
            addStrokeAndFill( record, aShape, true );
            addRecord( record );
            break;
        }

        case SHAPE_T::CIRCLE:
        {
            TEXT_RECORD record( RECORD_ELLIPSE );
            addOwner( record, aPart, aMode );
            record.AddPoint( "Location.X", "Location.Y", place( aShape.GetCenter() ) );
            record.AddCoordinate( "Radius", aShape.GetRadius() );
            record.AddCoordinate( "SecondaryRadius", aShape.GetRadius() );
            addStrokeAndFill( record, aShape, true );
            addRecord( record );
            break;
        }

        case SHAPE_T::ARC:
        {
            VECTOR2I center = place( aShape.GetCenter() );
            VECTOR2I arcStart = place( aShape.GetStart() );
            VECTOR2I arcEnd = place( aShape.GetEnd() );

            // A symbol's arc is drawn from its start to its end in one fixed direction about its centre, and a
            // placement moves the ends and the centre, never the direction. A mirrored placement therefore draws
            // the half of the circle that the mirror image of the arc does not, which is the half Altium keeps for
            // it: the angles of the placed ends say it, with no regard for which way the arc ran before. The
            // importer takes Altium's end angle for the arc's start.
            auto angleOf = [&]( const VECTOR2I& aPoint )
            {
                double degrees = std::atan2( -static_cast<double>( aPoint.y - center.y ),
                                             static_cast<double>( aPoint.x - center.x ) )
                                 * 180.0 / M_PI;

                if( degrees < 0 )
                    degrees += 360.0;

                return degrees;
            };

            TEXT_RECORD record( RECORD_ARC );
            addOwner( record, aPart, aMode );
            record.AddPoint( "Location.X", "Location.Y", center );
            record.AddCoordinate( "Radius", aShape.GetRadius() );
            record.AddAngle( "StartAngle", angleOf( arcEnd ) );
            record.AddAngle( "EndAngle", angleOf( arcStart ) );
            addStrokeAndFill( record, aShape, false );
            addRecord( record );
            break;
        }

        case SHAPE_T::POLY:
        {
            std::vector<VECTOR2I> points;

            if( aShape.GetPolyShape().OutlineCount() > 0 )
            {
                const SHAPE_LINE_CHAIN& outline = aShape.GetPolyShape().COutline( 0 );

                for( int i = 0; i < outline.PointCount(); i++ )
                    points.push_back( place( outline.CPoint( i ) ) );
            }

            // A point repeated next to itself draws nothing, and would make a polygon of a line (#1183)
            points.erase( std::unique( points.begin(), points.end() ), points.end() );

            if( points.size() < 2 )
                break;

            // A closed outline need not repeat its first point
            bool isClosed = points.size() > 2
                            && ( aShape.GetPolyShape().COutline( 0 ).IsClosed() || points.front() == points.back() );

            if( points.size() > 1 && points.front() == points.back() )
                points.pop_back();

            // Two different points are a line, whatever the fill
            if( points.size() > 2 && ( isClosed || aShape.IsSolidFill() ) )
            {
                TEXT_RECORD record( RECORD_POLYGON );
                addOwner( record, aPart, aMode );
                addStrokeAndFill( record, aShape, true );
                addVertices( record, points );
                addRecord( record );
            }
            else if( points.size() == 2 )
            {
                TEXT_RECORD record( RECORD_LINE );
                addOwner( record, aPart, aMode );
                record.AddPoint( "Location.X", "Location.Y", points[0] );
                record.AddPoint( "Corner.X", "Corner.Y", points[1] );
                addStrokeAndFill( record, aShape, false );
                addLineStyle( record, aShape );
                addRecord( record );
            }
            else
            {
                TEXT_RECORD record( RECORD_POLYLINE );
                addOwner( record, aPart, aMode );
                addStrokeAndFill( record, aShape, false );
                addLineStyle( record, aShape );
                addVertices( record, points );
                addRecord( record );
            }

            break;
        }

        case SHAPE_T::BEZIER:
        {
            TEXT_RECORD record( RECORD_BEZIER );
            addOwner( record, aPart, aMode );
            addStrokeAndFill( record, aShape, false );
            addVertices( record, { place( aShape.GetStart() ), place( aShape.GetBezierC1() ),
                                   place( aShape.GetBezierC2() ), place( aShape.GetEnd() ) } );
            addRecord( record );
            break;
        }

        default:
            // Anything else has no record written
            m_losses[wxS( "shapes of a kind with no Altium record (not written)" )]++;
            break;
        }
    }

    /// The items of a symbol that no add...() function writes
    void countUnwrittenItems()
    {
        int textBoxes = 0;

        for( const SCH_ITEM& item : m_symbol.GetDrawItems()[SCH_TEXTBOX_T] )
        {
            (void) item;
            textBoxes++;
        }

        if( textBoxes > 0 )
            m_losses[wxS( "text boxes (not written)" )] += textBoxes;
    }

    void addLineStyle( TEXT_RECORD& aRecord, const SCH_SHAPE& aShape ) const
    {
        int style = lineStyleIndex( aShape.GetStroke().GetLineStyle() );

        if( style )
        {
            aRecord.AddInt( "LineStyle", style );
            aRecord.AddInt( "LineStyleExt", style );
        }
    }

    void addVertices( TEXT_RECORD& aRecord, const std::vector<VECTOR2I>& aPoints ) const
    {
        aRecord.AddInt( "LocationCount", static_cast<int>( aPoints.size() ) );

        for( size_t i = 0; i < aPoints.size(); i++ )
        {
            std::string number = std::to_string( i + 1 );
            aRecord.AddPoint( "X" + number, "Y" + number, aPoints[i] );
        }
    }

    void addTexts()
    {
        for( const SCH_ITEM& item : m_symbol.GetDrawItems()[SCH_TEXT_T] )
        {
            const SCH_TEXT& text = static_cast<const SCH_TEXT&>( item );

            for( int mode : modesOf( text ) )
            {
                for( int part : partsOf( text ) )
                    addText( text, mode, part );
            }
        }
    }

    void addText( const SCH_TEXT& aText, int aMode, int aPart )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aText, m_fonts.DefaultFace() );

        TEXT_RECORD record( RECORD_LABEL );
        addOwner( record, aPart, aMode );

        // The importer undoes a face's metrics only for a symbol that is neither turned nor mirrored
        VECTOR2I anchor = isTurnedOrMirrored() ? textPosition( aText )
                                               : anchorFor( SCH_IO_ALTIUM::TEXT_KIND::FREE_TEXT, aText, style );

        record.AddPoint( "Location.X", "Location.Y", place( anchor ) );

        int orientation = altiumOrientation( aText );

        if( isQuarterTurned() )
            orientation = 1 - orientation;
        else if( isHalfTurned() )
            orientation = ( orientation + 2 ) % 4; // Altium turns the text with the part and keeps it so

        if( orientation )
            record.AddInt( "Orientation", orientation );

        if( altiumJustification( aText ) )
            record.AddInt( "Justification", altiumJustification( aText ) );

        record.AddInt( "Color", colorToAltium( aText.GetTextColor() ) );
        record.AddInt( "FontID", m_fonts.IdFor( style ) );
        record.AddSpecialText( "Text", UnescapeString( aText.GetText() ) );
        addRecord( record );
    }

    /**
     * The anchor to write so that the importer, which moves a text's anchor by the metrics of its face to where
     * Altium draws the glyphs, puts the text at its own position.
     */
    /// Where a text is on the sheet: a field of a placed symbol is kept relative to the symbol's turn
    static VECTOR2I textPosition( const EDA_TEXT& aText )
    {
        if( const SCH_FIELD* field = dynamic_cast<const SCH_FIELD*>( &aText ) )
            return field->GetPosition();

        return aText.GetTextPos();
    }

    VECTOR2I anchorFor( SCH_IO_ALTIUM::TEXT_KIND aKind, const EDA_TEXT& aText, const ALTIUM_TEXT_STYLE& aStyle ) const
    {
        return anchorFor( aKind, aText, aStyle, { altiumOrientation( aText ), altiumJustification( aText ) } );
    }

    VECTOR2I anchorFor( SCH_IO_ALTIUM::TEXT_KIND aKind, const EDA_TEXT& aText, const ALTIUM_TEXT_STYLE& aStyle,
                        const FIELD_LAYOUT& aLayout ) const
    {
        VECTOR2I offset;

        if( !aStyle.m_face.IsEmpty()
            && SCH_IO_ALTIUM::AltiumTextPosition(
                    aKind, VECTOR2I( 0, 0 ), aStyle.m_face, aStyle.m_cellHeight, aStyle.m_isBold, aStyle.m_isItalic,
                    static_cast<ASCH_LABEL_JUSTIFICATION>( aLayout.m_justification ),
                    static_cast<ASCH_RECORD_ORIENTATION>( aLayout.m_orientation ), offset ) )
        {
            return anchorOnGrid( textPosition( aText ), offset );
        }

        return textPosition( aText );
    }

    /// How a field reads on the sheet: as drawn for a placed symbol, as stored for a library symbol's
    FIELD_LAYOUT layoutOf( const SCH_FIELD& aField ) const
    {
        if( m_placement )
            return drawnLayoutOf( aField );

        return { altiumOrientation( aField ), altiumJustification( aField ) };
    }

    void addFieldPlacement( TEXT_RECORD& aRecord, const SCH_FIELD& aField )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aField, m_fonts.DefaultFace() );

        aRecord.AddInt( "IndexInSheet", -1 );
        aRecord.AddInt( "OwnerPartId", -1 );

        VECTOR2I anchor = anchorFor( SCH_IO_ALTIUM::TEXT_KIND::SYMBOL_FIELD, aField, style, layoutOf( aField ) );

        if( m_placement )
        {
            // A placed symbol's fields are already where the sheet has them
            aRecord.AddInt( "OwnerIndex", m_placement->m_componentIndex );
            anchor.y -= m_placement->m_sheetHeight;
        }

        aRecord.AddPoint( "Location.X", "Location.Y", anchor );
        aRecord.AddInt( "Color", colorToAltium( aField.GetTextColor() ) );
        aRecord.AddInt( "FontID", m_fonts.IdFor( style ) );
    }

    void addFieldStyle( TEXT_RECORD& aRecord, const SCH_FIELD& aField ) const
    {
        FIELD_LAYOUT layout = layoutOf( aField );

        if( layout.m_orientation )
            aRecord.AddInt( "Orientation", layout.m_orientation );

        if( layout.m_justification )
            aRecord.AddInt( "Justification", layout.m_justification );
    }

    void addParameter( const wxString& aName, const SCH_FIELD& aField )
    {
        TEXT_RECORD record( RECORD_PARAMETER );
        addFieldPlacement( record, aField );
        record.AddBool( "IsHidden", !aField.IsVisible() );
        const wxString text = UnescapeString( aField.GetText() );

        // the Comment is the part's value, which the board keeps as its footprint's
        record.AddSpecialText( "Text", aName == wxS( "Comment" ) ? text : altiumParameterValue( text ) );
        record.AddString( "Name", UnescapeString( aName ) );
        addFieldStyle( record, aField );
        addRecord( record );
    }

    void addFields()
    {
        const SCH_SYMBOL* placed = m_placement ? m_placement->m_symbol : nullptr;

        const SCH_FIELD& reference = placed ? *placed->GetField( FIELD_T::REFERENCE ) : m_symbol.GetReferenceField();
        const SCH_FIELD& value = placed ? *placed->GetField( FIELD_T::VALUE ) : m_symbol.GetValueField();

        TEXT_RECORD designator( RECORD_DESIGNATOR );
        addFieldPlacement( designator, reference );
        designator.AddString( "Text",
                              UnescapeString( placed ? m_placement->m_reference : reference.GetText() + wxS( "?" ) ) );
        designator.AddRaw( "Name", "Designator" );
        designator.AddBool( "IsHidden", !reference.IsVisible() );
        designator.AddRaw( "ReadOnlyState", "1" );
        addFieldStyle( designator, reference );
        addRecord( designator );

        addParameter( wxS( "Comment" ), value );

        // A library's symbol keeps the mark too: one that names a footprint is else read as one on the board
        const bool isOffBoard = placed ? !placed->IsPower() && placed->GetExcludedFromBoard()
                                       : !m_symbol.IsPower() && m_symbol.GetExcludedFromBoard();

        if( isOffBoard )
        {
            TEXT_RECORD record( RECORD_PARAMETER );
            addOwner( record, -1, 0 );
            record.AddBool( "IsHidden", true );
            record.AddRaw( "Text", "True" );
            record.AddRaw( "Name", ALTIUM_COMPONENT_KIND::OFF_BOARD_PARAMETER );
            addRecord( record );
        }

        std::vector<SCH_FIELD*> fields;

        if( placed )
        {
            for( const SCH_FIELD& field : placed->GetFields() )
                fields.push_back( const_cast<SCH_FIELD*>( &field ) );
        }
        else
        {
            m_symbol.GetFields( fields );
        }

        for( const auto& [name, field] : altiumParametersOf( fields ) )
        {
            if( name != field->GetName() && field->GetId() == FIELD_T::USER )
                m_losses[RENAMED_FIELD_LOSS]++;

            addParameter( name, *field );
        }

        wxString footprint =
                placed ? placed->GetField( FIELD_T::FOOTPRINT )->GetText() : m_symbol.GetFootprintField().GetText();

        if( footprint.IsEmpty() && placed )
        {
            // A part with no footprint carries an implementation of type PCBLIB that names none, as Altium writes
            // it; with no implementation at all Altium's validation reports the footprint as one it cannot find
            int listIndex = static_cast<int>( m_recordCount );

            TEXT_RECORD list( RECORD_IMPLEMENTATION_LIST );
            list.AddInt( "OwnerIndex", m_placement->m_componentIndex );
            addRecord( list );

            TEXT_RECORD implementation( RECORD_IMPLEMENTATION );
            implementation.AddInt( "OwnerIndex", listIndex );
            implementation.AddRaw( "ModelType", "PCBLIB" );
            implementation.AddInt( "DatafileCount", 1 );
            implementation.AddRaw( "ModelDatafileKind0", "PCBLib" );
            implementation.AddBool( "IsCurrent", true );
            addRecord( implementation );
        }
        else if( !footprint.IsEmpty() )
        {
            // Altium keeps a footprint as an implementation list owning an implementation of type PCBLIB
            int listIndex = static_cast<int>( m_recordCount );

            TEXT_RECORD list( RECORD_IMPLEMENTATION_LIST );

            if( m_placement )
                list.AddInt( "OwnerIndex", m_placement->m_componentIndex );

            addRecord( list );

            wxString libraryName;
            wxString modelName = footprint;

            if( int colon = footprint.Find( ':' ); colon != wxNOT_FOUND )
            {
                libraryName = footprint.Left( colon ) + wxS( ".PcbLib" );
                modelName = footprint.Mid( colon + 1 );
            }

            TEXT_RECORD implementation( RECORD_IMPLEMENTATION );
            implementation.AddInt( "OwnerIndex", listIndex );
            implementation.AddRaw( "Description", "" );
            implementation.AddBool( "UseComponentLibrary", true );
            implementation.AddString( "ModelName", modelName );
            implementation.AddRaw( "ModelType", "PCBLIB" );
            implementation.AddInt( "DatafileCount", 1 );
            implementation.AddString( "ModelDatafileEntity0", modelName );
            implementation.AddRaw( "ModelDatafileKind0", "PCBLIB" );
            implementation.AddString( "ModelDataFile0", libraryName );
            implementation.AddBool( "IsCurrent", true );
            addRecord( implementation );
        }
    }

    const LIB_SYMBOL& m_symbol;
    FONT_TABLE&       m_fonts;
    wxString          m_name;
    const PLACEMENT*  m_placement;
    int               m_sheetHeight = 0;

    std::vector<uint8_t>              m_data;
    size_t                            m_recordCount = 0;
    std::map<wxString, int>           m_losses;
    int                               m_pinCount = 0;
    std::map<int, std::array<int, 3>> m_pinFractions;
};

} // namespace ALTIUM_WRITING

#endif // ALTIUM_WRITER_COMMON_H_
