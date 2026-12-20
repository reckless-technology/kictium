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

/**
 * @file test_altium_schlib_writer.cpp
 *
 * Schematic libraries written with ALTIUM_SCHLIB_WRITER and read back with SCH_IO_ALTIUM, symbol by symbol.
 *
 * Nothing here opens the file in Altium Designer: that the importer reads back what the writer wrote shows
 * the writer and the reader agree, not that Altium agrees with either.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <sch/sch_io/altium/altium_schlib_writer.h>
#include <sch/sch_io/altium/sch_io_altium.h>

#include <ki_exception.h>
#include <lib_symbol.h>
#include <sch_field.h>
#include <sch_pin.h>
#include <sch_shape.h>
#include <sch_text.h>
#include <sch_textbox.h>

#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filename.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <vector>


namespace
{

/**
 * What a comparison of two symbol libraries found, by kind, so a run over many libraries reports counts and
 * never names.
 */
struct COMPARISON
{
    int                        m_symbols = 0;
    int                        m_pins = 0;
    int                        m_graphics = 0;
    int                        m_fields = 0;
    std::map<std::string, int> m_differences;

    void Differ( const std::string& aKind ) { m_differences[aKind]++; }

    int DifferenceCount() const
    {
        int total = 0;

        for( const auto& [kind, count] : m_differences )
            total += count;

        return total;
    }

    void Add( const COMPARISON& aOther )
    {
        m_symbols += aOther.m_symbols;
        m_pins += aOther.m_pins;
        m_graphics += aOther.m_graphics;
        m_fields += aOther.m_fields;

        for( const auto& [kind, count] : aOther.m_differences )
            m_differences[kind] += count;
    }
};


/// Arcs are placed by angles and a radius, so their points come back within a unit or two
constexpr int ARC_TOLERANCE = 3;


std::string colorKey( const KIGFX::COLOR4D& aColor )
{
    return std::to_string( std::lround( aColor.r * 255 ) ) + "," + std::to_string( std::lround( aColor.g * 255 ) ) + ","
           + std::to_string( std::lround( aColor.b * 255 ) );
}


/// A symbol's pins in an order both sides share
std::vector<const SCH_PIN*> sortedPins( const LIB_SYMBOL& aSymbol )
{
    std::vector<const SCH_PIN*> pins;

    for( const SCH_ITEM& item : aSymbol.GetDrawItems()[SCH_PIN_T] )
        pins.push_back( static_cast<const SCH_PIN*>( &item ) );

    std::sort( pins.begin(), pins.end(),
               []( const SCH_PIN* aLeft, const SCH_PIN* aRight )
               {
                   return std::make_tuple( aLeft->GetUnit(), aLeft->GetBodyStyle(), aLeft->GetNumber(),
                                           aLeft->GetPosition().x, aLeft->GetPosition().y, aLeft->GetName() )
                          < std::make_tuple( aRight->GetUnit(), aRight->GetBodyStyle(), aRight->GetNumber(),
                                             aRight->GetPosition().x, aRight->GetPosition().y, aRight->GetName() );
               } );

    return pins;
}


void comparePins( const LIB_SYMBOL& aBefore, const LIB_SYMBOL& aAfter, COMPARISON& aResult )
{
    std::vector<const SCH_PIN*> before = sortedPins( aBefore );
    std::vector<const SCH_PIN*> after = sortedPins( aAfter );

    aResult.m_pins += static_cast<int>( before.size() );

    if( before.size() != after.size() )
    {
        aResult.Differ( "pin.count" );
        return;
    }

    for( size_t i = 0; i < before.size(); i++ )
    {
        const SCH_PIN& a = *before[i];
        const SCH_PIN& b = *after[i];

        if( a.GetNumber() != b.GetNumber() )
            aResult.Differ( "pin.number" );

        if( a.GetName() != b.GetName() )
            aResult.Differ( "pin.name" );

        if( a.GetPosition() != b.GetPosition() )
            aResult.Differ( "pin.position" );

        if( a.GetOrientation() != b.GetOrientation() )
            aResult.Differ( "pin.orientation" );

        if( a.GetLength() != b.GetLength() )
            aResult.Differ( "pin.length" );

        if( a.GetType() != b.GetType() )
            aResult.Differ( "pin.electricalType" );

        if( a.GetShape() != b.GetShape() )
            aResult.Differ( "pin.shape" );

        if( a.IsVisible() != b.IsVisible() )
            aResult.Differ( "pin.visible" );

        if( ( a.GetNameTextSize() > 0 ) != ( b.GetNameTextSize() > 0 ) )
            aResult.Differ( "pin.nameShown" );

        if( ( a.GetNumberTextSize() > 0 ) != ( b.GetNumberTextSize() > 0 ) )
            aResult.Differ( "pin.numberShown" );

        if( a.GetUnit() != b.GetUnit() )
            aResult.Differ( "pin.unit" );

        if( a.GetBodyStyle() != b.GetBodyStyle() )
            aResult.Differ( "pin.bodyStyle" );
    }
}


/// A drawn item reduced to the things worth comparing: a kind, its place in the symbol and its numbers
struct GRAPHIC
{
    std::string      m_kind;
    int              m_unit = 0;
    int              m_bodyStyle = 0;
    std::vector<int> m_geometry;
    std::string      m_style; // stroke, fill and the like
    std::string      m_text;

    auto SortKey() const { return std::tie( m_kind, m_unit, m_bodyStyle, m_geometry, m_text, m_style ); }
};


std::vector<GRAPHIC> graphicsOf( const LIB_SYMBOL& aSymbol )
{
    std::vector<GRAPHIC> graphics;

    for( const SCH_ITEM& item : aSymbol.GetDrawItems() )
    {
        GRAPHIC graphic;
        graphic.m_unit = item.GetUnit();
        graphic.m_bodyStyle = item.GetBodyStyle();

        if( item.Type() == SCH_PIN_T )
            continue;

        if( item.Type() == SCH_TEXT_T )
        {
            const SCH_TEXT& text = static_cast<const SCH_TEXT&>( item );

            graphic.m_kind = "text";
            graphic.m_geometry = { text.GetTextPos().x, text.GetTextPos().y, text.GetTextSize().x,
                                   text.GetTextSize().y };
            graphic.m_text = text.GetText();
            graphic.m_style = std::to_string( text.GetHorizJustify() ) + "," + std::to_string( text.GetVertJustify() )
                              + "," + std::to_string( text.GetTextAngle().AsTenthsOfADegree() ) + ","
                              + colorKey( text.GetTextColor() ) + ( text.IsVisible() ? "" : ",hidden" );
            graphics.push_back( graphic );
            continue;
        }

        if( item.Type() != SCH_SHAPE_T )
        {
            graphic.m_kind = "other";
            graphics.push_back( graphic );
            continue;
        }

        const SCH_SHAPE& shape = static_cast<const SCH_SHAPE&>( item );
        STROKE_PARAMS    stroke = shape.GetStroke();

        switch( shape.GetShape() )
        {
        case SHAPE_T::RECTANGLE:
            graphic.m_kind = "rectangle";
            graphic.m_geometry = { shape.GetPosition().x, shape.GetPosition().y, shape.GetEnd().x, shape.GetEnd().y };
            break;

        case SHAPE_T::CIRCLE:
            graphic.m_kind = "circle";
            graphic.m_geometry = { shape.GetCenter().x, shape.GetCenter().y, shape.GetRadius() };
            break;

        case SHAPE_T::ARC:
            graphic.m_kind = "arc";
            graphic.m_geometry = { shape.GetCenter().x, shape.GetCenter().y, shape.GetStart().x,
                                   shape.GetStart().y,  shape.GetEnd().x,    shape.GetEnd().y };
            break;

        case SHAPE_T::POLY:
            graphic.m_kind = "polyline";

            if( shape.GetPolyShape().OutlineCount() > 0 )
            {
                const SHAPE_LINE_CHAIN& outline = shape.GetPolyShape().COutline( 0 );

                for( int i = 0; i < outline.PointCount(); i++ )
                {
                    graphic.m_geometry.push_back( outline.CPoint( i ).x );
                    graphic.m_geometry.push_back( outline.CPoint( i ).y );
                }
            }

            break;

        default: graphic.m_kind = "shape" + std::to_string( static_cast<int>( shape.GetShape() ) ); break;
        }

        graphic.m_style = std::to_string( stroke.GetWidth() ) + "," + colorKey( stroke.GetColor() ) + ","
                          + std::to_string( static_cast<int>( stroke.GetLineStyle() ) ) + ",fill"
                          + ( shape.IsSolidFill() ? "1," + colorKey( shape.GetFillColor() ) : "0" );
        graphics.push_back( graphic );
    }

    std::sort( graphics.begin(), graphics.end(),
               []( const GRAPHIC& aLeft, const GRAPHIC& aRight )
               {
                   return aLeft.SortKey() < aRight.SortKey();
               } );

    return graphics;
}


void compareGraphics( const LIB_SYMBOL& aBefore, const LIB_SYMBOL& aAfter, COMPARISON& aResult )
{
    std::vector<GRAPHIC> before = graphicsOf( aBefore );
    std::vector<GRAPHIC> after = graphicsOf( aAfter );

    aResult.m_graphics += static_cast<int>( before.size() );

    // count per kind, so a kind that goes missing is named
    std::map<std::string, int> counts;

    for( const GRAPHIC& graphic : before )
        counts[graphic.m_kind]++;

    for( const GRAPHIC& graphic : after )
        counts[graphic.m_kind]--;

    bool isSameCounts = true;

    for( const auto& [kind, difference] : counts )
    {
        if( difference != 0 )
        {
            aResult.Differ( "graphic." + kind + ".count" );
            isSameCounts = false;
        }
    }

    if( !isSameCounts )
        return;

    for( size_t i = 0; i < before.size(); i++ )
    {
        const GRAPHIC& a = before[i];
        const GRAPHIC& b = after[i];

        if( a.m_unit != b.m_unit )
            aResult.Differ( "graphic." + a.m_kind + ".unit" );

        if( a.m_bodyStyle != b.m_bodyStyle )
            aResult.Differ( "graphic." + a.m_kind + ".bodyStyle" );

        int  tolerance = a.m_kind == "arc" ? ARC_TOLERANCE : 0;
        bool isSameGeometry = a.m_geometry.size() == b.m_geometry.size();

        for( size_t k = 0; isSameGeometry && k < a.m_geometry.size(); k++ )
            isSameGeometry = std::abs( a.m_geometry[k] - b.m_geometry[k] ) <= tolerance;

        if( !isSameGeometry )
            aResult.Differ( "graphic." + a.m_kind + ".geometry" );

        if( a.m_style != b.m_style )
        {
            aResult.Differ( "graphic." + a.m_kind + ".style" );

            // with KICTIUM_SCHLIB_ROUNDTRIP_VERBOSE set, the first of each kind is shown (numbers, never names)
            static std::set<std::string> shown;

            if( std::getenv( "KICTIUM_SCHLIB_ROUNDTRIP_VERBOSE" ) && shown.insert( a.m_kind ).second )
                std::cout << "  style " << a.m_kind << ": " << a.m_style << " -> " << b.m_style << std::endl;
        }

        if( a.m_text != b.m_text )
            aResult.Differ( "graphic." + a.m_kind + ".text" );
    }
}


void compareFields( const LIB_SYMBOL& aBefore, const LIB_SYMBOL& aAfter, COMPARISON& aResult )
{
    std::vector<SCH_FIELD*> before;
    std::vector<SCH_FIELD*> after;
    aBefore.GetFields( before );
    aAfter.GetFields( after );

    std::map<wxString, const SCH_FIELD*> afterByName;

    for( const SCH_FIELD* field : after )
        afterByName[field->GetName()] = field;

    for( const SCH_FIELD* a : before )
    {
        // Fields a symbol has and nobody filled in are not part of the library
        if( a->GetText().IsEmpty() && a->GetId() != FIELD_T::REFERENCE && a->GetId() != FIELD_T::VALUE )
            continue;

        aResult.m_fields++;

        // The description and the footprint are the component's own properties and not text in the symbol
        bool isText = a->GetId() == FIELD_T::REFERENCE || a->GetId() == FIELD_T::VALUE || a->GetId() == FIELD_T::USER
                      || a->GetId() == FIELD_T::DATASHEET;

        auto found = afterByName.find( a->GetName() );

        if( found == afterByName.end() )
        {
            aResult.Differ( "field.missing" );
            continue;
        }

        const SCH_FIELD* b = found->second;

        if( a->GetText() != b->GetText() )
            aResult.Differ( "field.text" );

        if( !isText )
            continue;

        if( a->GetTextPos() != b->GetTextPos() )
            aResult.Differ( "field.position" );

        if( a->IsVisible() != b->IsVisible() && a->GetId() != FIELD_T::REFERENCE )
            aResult.Differ( "field.visible" );

        if( a->GetTextSize() != b->GetTextSize() )
            aResult.Differ( "field.size" );

        if( a->GetHorizJustify() != b->GetHorizJustify() || a->GetVertJustify() != b->GetVertJustify() )
            aResult.Differ( "field.justification" );

        if( a->GetTextAngle() != b->GetTextAngle() )
            aResult.Differ( "field.angle" );

        // A field in KiCad's own colour has none: Altium's text always names one, and the importer gives it the
        // default where the file names none
        if( a->GetTextColor() == KIGFX::COLOR4D::UNSPECIFIED )
            aResult.Differ( "field.color.unspecified" );
        else if( colorKey( a->GetTextColor() ) != colorKey( b->GetTextColor() ) )
            aResult.Differ( "field.color" );
    }
}


COMPARISON compareSymbols( const LIB_SYMBOL& aBefore, const LIB_SYMBOL& aAfter )
{
    COMPARISON result;
    result.m_symbols = 1;

    if( aBefore.GetName() != aAfter.GetName() )
        result.Differ( "symbol.name" );

    if( aBefore.GetUnitCount() != aAfter.GetUnitCount() )
        result.Differ( "symbol.unitCount" );

    if( aBefore.GetBodyStyleCount() != aAfter.GetBodyStyleCount() )
        result.Differ( "symbol.bodyStyleCount" );

    if( aBefore.GetDescription() != aAfter.GetDescription() )
        result.Differ( "symbol.description" );

    comparePins( aBefore, aAfter, result );
    compareGraphics( aBefore, aAfter, result );
    compareFields( aBefore, aAfter, result );
    return result;
}


wxFileName tempLibrary( const wxString& aStem )
{
    wxFileName path( wxFileName::GetTempDir(), aStem + wxS( ".SchLib" ) );
    return path;
}


/// Delete a library the test wrote, unless KICTIUM_SCHLIB_ROUNDTRIP_KEEP asks for it to be left to be looked at
void removeTemp( const wxFileName& aPath )
{
    if( !std::getenv( "KICTIUM_SCHLIB_ROUNDTRIP_KEEP" ) && aPath.FileExists() )
        wxRemoveFile( aPath.GetFullPath() );
}


/**
 * Read a library, write it with the writer, read what was written and compare, symbol by symbol.
 * A copy of the first reading is made before writing: the second reading is a different plugin's.
 */
COMPARISON roundTripLibrary( const wxString& aPath, const wxString& aStem,
                             const ALTIUM_SCHLIB_WRITER::OPTIONS& aOptions = ALTIUM_SCHLIB_WRITER::OPTIONS() )
{
    COMPARISON result;

    SCH_IO_ALTIUM            reader;
    std::vector<LIB_SYMBOL*> original;
    reader.EnumerateSymbolLib( original, aPath );

    std::vector<const LIB_SYMBOL*> toWrite( original.begin(), original.end() );
    wxFileName                     output = tempLibrary( aStem );

    ALTIUM_SCHLIB_WRITER( aOptions ).Write( output.GetFullPath(), toWrite );

    SCH_IO_ALTIUM            rereader;
    std::vector<LIB_SYMBOL*> reread;
    rereader.EnumerateSymbolLib( reread, output.GetFullPath() );

    if( reread.size() != original.size() )
    {
        result.m_symbols = static_cast<int>( original.size() );
        result.Differ( "library.symbolCount" );
        removeTemp( output );
        return result;
    }

    std::map<wxString, LIB_SYMBOL*> rereadByName;

    for( LIB_SYMBOL* symbol : reread )
        rereadByName[symbol->GetName().Upper()] = symbol;

    for( LIB_SYMBOL* symbol : original )
    {
        auto found = rereadByName.find( symbol->GetName().Upper() );

        if( found == rereadByName.end() )
        {
            result.m_symbols++;
            result.Differ( "symbol.missing" );
            continue;
        }

        result.Add( compareSymbols( *symbol, *found->second ) );
    }

    removeTemp( output );
    return result;
}


void report( const std::string& aTitle, const COMPARISON& aResult )
{
    std::cout << aTitle << ": " << aResult.m_symbols << " symbols, " << aResult.m_pins << " pins, "
              << aResult.m_graphics << " graphics, " << aResult.m_fields << " fields compared, "
              << aResult.DifferenceCount() << " differences";

    for( const auto& [kind, count] : aResult.m_differences )
        std::cout << "\n    " << kind << ": " << count;

    std::cout << std::endl;
}


wxString dataFile( const wxString& aRelativePath )
{
    return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/" ) + aRelativePath;
}


/// A symbol with one of everything the writer carries
std::unique_ptr<LIB_SYMBOL> makeSymbol( const wxString& aName )
{
    auto symbol = std::make_unique<LIB_SYMBOL>( aName );
    symbol->SetUnitCount( 2, true );
    symbol->SetDescription( wxS( "A test part with a description" ) );

    symbol->GetReferenceField().SetText( wxS( "U" ) );
    symbol->GetReferenceField().SetPosition( VECTOR2I( 1270, -2540 ) );
    symbol->GetValueField().SetText( aName );
    symbol->GetValueField().SetPosition( VECTOR2I( 0, 5080 ) );
    symbol->GetFootprintField().SetText( wxS( "Package:SOIC-8" ) );
    symbol->GetReferenceField().SetTextColor( KIGFX::COLOR4D( 0, 0, 1, 1 ) );
    symbol->GetValueField().SetTextColor( KIGFX::COLOR4D( 0, 0, 1, 1 ) );

    SCH_FIELD* userField = new SCH_FIELD( symbol.get(), FIELD_T::USER, wxS( "Manufacturer" ) );
    userField->SetText( wxS( "Acme" ) );
    userField->SetPosition( VECTOR2I( 2540, 2540 ) );
    userField->SetTextColor( KIGFX::COLOR4D( 0, 0, 1, 1 ) );
    userField->SetVisible( false );
    symbol->AddField( userField );

    const PIN_ORIENTATION    orientations[] = { PIN_ORIENTATION::PIN_RIGHT, PIN_ORIENTATION::PIN_LEFT,
                                                PIN_ORIENTATION::PIN_UP, PIN_ORIENTATION::PIN_DOWN };
    const ELECTRICAL_PINTYPE types[] = { ELECTRICAL_PINTYPE::PT_INPUT,         ELECTRICAL_PINTYPE::PT_OUTPUT,
                                         ELECTRICAL_PINTYPE::PT_BIDI,          ELECTRICAL_PINTYPE::PT_TRISTATE,
                                         ELECTRICAL_PINTYPE::PT_PASSIVE,       ELECTRICAL_PINTYPE::PT_POWER_IN,
                                         ELECTRICAL_PINTYPE::PT_OPENCOLLECTOR, ELECTRICAL_PINTYPE::PT_OPENEMITTER };
    const GRAPHIC_PINSHAPE   shapes[] = { GRAPHIC_PINSHAPE::LINE,      GRAPHIC_PINSHAPE::INVERTED,
                                          GRAPHIC_PINSHAPE::CLOCK,     GRAPHIC_PINSHAPE::INVERTED_CLOCK,
                                          GRAPHIC_PINSHAPE::INPUT_LOW, GRAPHIC_PINSHAPE::CLOCK_LOW,
                                          GRAPHIC_PINSHAPE::OUTPUT_LOW };

    for( int i = 0; i < 8; i++ )
    {
        SCH_PIN* pin = new SCH_PIN( symbol.get() );
        pin->SetNumber( wxString::Format( wxS( "%d" ), i + 1 ) );
        pin->SetName( i == 3 ? wxString( wxS( "~{OE}" ) ) : wxString::Format( wxS( "P%d" ), i ) );
        pin->SetOrientation( orientations[i % 4] );
        pin->SetType( types[i] );
        pin->SetShape( shapes[i % 7] );
        pin->SetLength( 2540 * 3 + i * 30 ); // not a multiple of Altium's unit; the importer keeps multiples of 10
        pin->SetPosition( VECTOR2I( -12700 + i * 1230, 2540 * i - 7770 ) );
        pin->SetUnit( i < 6 ? 1 : 2 );
        pin->SetVisible( i != 5 );
        symbol->AddDrawItem( pin, false );
    }

    SCH_SHAPE* rectangle = new SCH_SHAPE( SHAPE_T::RECTANGLE, LAYER_DEVICE );
    rectangle->SetPosition( VECTOR2I( -7620, -10160 ) );
    rectangle->SetEnd( VECTOR2I( 7620, 10160 ) );
    rectangle->SetStroke( STROKE_PARAMS( 2540, LINE_STYLE::SOLID, KIGFX::COLOR4D( 128 / 255.0, 0, 0, 1 ) ) );
    rectangle->SetFillMode( FILL_T::FILLED_WITH_COLOR );
    rectangle->SetFillColor( KIGFX::COLOR4D( 1, 1, 176 / 255.0, 1 ) );
    rectangle->SetUnit( 1 );
    symbol->AddDrawItem( rectangle, false );

    SCH_SHAPE* polyline = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
    polyline->AddPoint( VECTOR2I( 0, 0 ) );
    polyline->AddPoint( VECTOR2I( 2540, 5080 ) );
    polyline->AddPoint( VECTOR2I( 7620, 5080 ) );
    polyline->SetStroke( STROKE_PARAMS( 7620, LINE_STYLE::DASH, KIGFX::COLOR4D( 0, 0, 1, 1 ) ) );
    polyline->SetUnit( 0 );
    symbol->AddDrawItem( polyline, false );

    SCH_SHAPE* line = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
    line->AddPoint( VECTOR2I( -5000, 1000 ) );
    line->AddPoint( VECTOR2I( 5000, -1000 ) );
    line->SetStroke( STROKE_PARAMS( 2540, LINE_STYLE::DOT, KIGFX::COLOR4D( 0, 1, 0, 1 ) ) );
    symbol->AddDrawItem( line, false );

    SCH_SHAPE* polygon = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
    polygon->AddPoint( VECTOR2I( 0, 0 ) );
    polygon->AddPoint( VECTOR2I( 5080, 0 ) );
    polygon->AddPoint( VECTOR2I( 2540, 5080 ) );
    polygon->AddPoint( VECTOR2I( 0, 0 ) );
    polygon->SetStroke( STROKE_PARAMS( 2540, LINE_STYLE::SOLID, KIGFX::COLOR4D( 0.5, 0, 0, 1 ) ) );
    polygon->SetFillMode( FILL_T::FILLED_WITH_COLOR );
    polygon->SetFillColor( KIGFX::COLOR4D( 0, 1, 1, 1 ) );
    symbol->AddDrawItem( polygon, false );

    SCH_SHAPE* circle = new SCH_SHAPE( SHAPE_T::CIRCLE, LAYER_DEVICE );
    circle->SetPosition( VECTOR2I( 2540, -2540 ) );
    circle->SetEnd( VECTOR2I( 2540 + 1500, -2540 ) );
    circle->SetStroke( STROKE_PARAMS( 2540, LINE_STYLE::SOLID, KIGFX::COLOR4D( 0.5, 0, 0, 1 ) ) );
    symbol->AddDrawItem( circle, false );

    SCH_SHAPE* arc = new SCH_SHAPE( SHAPE_T::ARC, LAYER_DEVICE );
    arc->SetCenter( VECTOR2I( 0, 0 ) );
    arc->SetStart( VECTOR2I( 5000, 0 ) );
    arc->SetEnd( VECTOR2I( 0, -5000 ) );
    arc->SetStroke( STROKE_PARAMS( 2540, LINE_STYLE::SOLID, KIGFX::COLOR4D( 0.5, 0, 0, 1 ) ) );
    symbol->AddDrawItem( arc, false );

    SCH_TEXT* text = new SCH_TEXT( VECTOR2I( -2540, 7620 ), wxS( "Label text" ), LAYER_DEVICE );
    text->SetTextSize( VECTOR2I( 1000, 1000 ) );
    text->SetHorizJustify( GR_TEXT_H_ALIGN_CENTER );
    text->SetVertJustify( GR_TEXT_V_ALIGN_TOP );
    text->SetTextAngle( ANGLE_VERTICAL );
    text->SetTextColor( KIGFX::COLOR4D( 0, 0, 0, 1 ) );
    symbol->AddDrawItem( text, false );

    return symbol;
}


/// What the writer is known to leave behind or change, by comparison kind. Each is explained where it is listed.
const std::set<std::string> KNOWN_LOSSES = {
    // Altium has eight pin electrical types beside KiCad's twelve: power out becomes power, the rest passive
    "pin.electricalType",

    // A field with no colour of its own, in KiCad's theme colour, has no counterpart: Altium's text always names a
    // colour, and the importer gives text that names none its default
    "field.color.unspecified",
};

/// Every difference found must be a known loss
void checkOnlyKnownLosses( const COMPARISON& aResult )
{
    for( const auto& [kind, count] : aResult.m_differences )
        BOOST_CHECK_MESSAGE( KNOWN_LOSSES.count( kind ), "difference " << kind << " x" << count );
}

} // namespace


BOOST_AUTO_TEST_SUITE( AltiumSchLibWriter )


BOOST_AUTO_TEST_CASE( LibraryInTheTestData )
{
    COMPARISON result =
            roundTripLibrary( dataFile( wxS( "issue22943/mounting_holes.SchLib" ) ), wxS( "kictium_rt_data" ) );
    report( "mounting_holes.SchLib", result );

    BOOST_CHECK_GT( result.m_symbols, 0 );
    BOOST_CHECK_GT( result.m_pins, 0 );
    BOOST_CHECK_GT( result.m_graphics, 0 );
    checkOnlyKnownLosses( result );
}


BOOST_AUTO_TEST_CASE( LibraryInTheTestDataWithNamedFont )
{
    // With a face named for the library's fonts the importer places text by the face's metrics, and the writer has
    // to undo them
    ALTIUM_SCHLIB_WRITER::OPTIONS options;
    options.m_fontFace = wxS( "Times New Roman" );

    COMPARISON result = roundTripLibrary( dataFile( wxS( "issue22943/mounting_holes.SchLib" ) ),
                                          wxS( "kictium_rt_font" ), options );
    report( "mounting_holes.SchLib, font face named", result );

    BOOST_CHECK_GT( result.m_fields, 0 );
    checkOnlyKnownLosses( result );
}


BOOST_AUTO_TEST_CASE( SymbolWithEverything )
{
    std::unique_ptr<LIB_SYMBOL> symbol = makeSymbol( wxS( "Everything" ) );
    wxFileName                  path = tempLibrary( wxS( "kictium_rt_everything" ) );

    ALTIUM_SCHLIB_WRITER().Write( path.GetFullPath(), { symbol.get() } );

    SCH_IO_ALTIUM            reader;
    std::vector<LIB_SYMBOL*> reread;
    reader.EnumerateSymbolLib( reread, path.GetFullPath() );
    removeTemp( path );

    BOOST_REQUIRE_EQUAL( reread.size(), 1u );

    COMPARISON result = compareSymbols( *symbol, *reread[0] );
    report( "synthetic symbol", result );

    checkOnlyKnownLosses( result );

    BOOST_CHECK_EQUAL( reread[0]->GetFootprintField().GetText(), wxS( "Package:SOIC-8" ) );
}


// The same symbol written twice gives the same bytes (#846). A multi-unit symbol whose units draw the same polygon is
// built afresh each time, so its items have new random UUIDs as a loaded library symbol's do; their order once fell
// to those UUIDs, and the polygons' OwnerPartId came out in a different order from one export to the next.
BOOST_AUTO_TEST_CASE( TheSameSymbolWrittenTwiceGivesTheSameBytes )
{
    auto quadGate = []()
    {
        auto symbol = std::make_unique<LIB_SYMBOL>( wxS( "QuadGate" ) );
        symbol->SetUnitCount( 4, true );

        for( int unit = 1; unit <= 4; ++unit )
        {
            SCH_SHAPE* gate = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
            gate->AddPoint( VECTOR2I( 0, 0 ) );
            gate->AddPoint( VECTOR2I( 2540, 1270 ) );
            gate->AddPoint( VECTOR2I( 0, 2540 ) );
            gate->AddPoint( VECTOR2I( 0, 0 ) );
            gate->SetUnit( unit );
            symbol->AddDrawItem( gate );
        }

        return symbol;
    };

    auto bytesOf = []( const wxFileName& aPath )
    {
        wxFFile           file( aPath.GetFullPath(), wxS( "rb" ) );
        std::vector<char> bytes( static_cast<size_t>( file.Length() ) );
        BOOST_REQUIRE( file.IsOpened() );
        BOOST_REQUIRE_EQUAL( file.Read( bytes.data(), bytes.size() ), bytes.size() );
        return bytes;
    };

    // Eight builds: were the order still left to the UUIDs, all eight would agree by chance once in 24 to the 7th
    const int         builds = 8;
    std::vector<char> first;

    for( int build = 0; build < builds; ++build )
    {
        std::unique_ptr<LIB_SYMBOL> symbol = quadGate();
        wxFileName                  path = tempLibrary( wxS( "kictium_twice_" ) + wxString::Format( "%d", build ) );

        ALTIUM_SCHLIB_WRITER().Write( path.GetFullPath(), { symbol.get() } );
        std::vector<char> bytes = bytesOf( path );
        removeTemp( path );

        if( build == 0 )
            first = bytes;
        else
            BOOST_CHECK_MESSAGE( bytes == first, "build " << build << " differs from the first" );
    }

    BOOST_CHECK( !first.empty() );
}


BOOST_AUTO_TEST_CASE( LossesAreCounted )
{
    std::unique_ptr<LIB_SYMBOL> plain = makeSymbol( wxS( "Plain" ) );
    std::unique_ptr<LIB_SYMBOL> boxed = makeSymbol( wxS( "Boxed" ) );
    std::unique_ptr<LIB_SYMBOL> boxedToo = makeSymbol( wxS( "BoxedToo" ) );

    for( int i = 0; i < 3; i++ )
    {
        boxed->AddDrawItem( new SCH_TEXTBOX( LAYER_DEVICE ) );
        boxedToo->AddDrawItem( new SCH_TEXTBOX( LAYER_DEVICE ) );
    }

    ALTIUM_SCHLIB_WRITER writer;

    // The synthetic symbol uses only what the writer has records for
    writer.Serialize( { plain.get() } );
    BOOST_CHECK( writer.GetLosses().empty() );

    // The text boxes of two symbols add up, and a later call starts again
    writer.Serialize( { boxed.get(), boxedToo.get() } );
    BOOST_REQUIRE_EQUAL( writer.GetLosses().size(), 1u );
    BOOST_CHECK_EQUAL( writer.GetLosses().begin()->second, 6 );

    writer.Serialize( { plain.get() } );
    BOOST_CHECK( writer.GetLosses().empty() );
}


BOOST_AUTO_TEST_CASE( NamesAltiumCannotKeyAStorageBy )
{
    // Over 31 characters and with a slash: the storage's name is not the symbol's, SectionKeys says which is which
    std::vector<std::unique_ptr<LIB_SYMBOL>> symbols;
    symbols.push_back( makeSymbol( wxS( "A/B symbol with a rather long name indeed" ) ) );
    symbols.push_back( makeSymbol( wxS( "A/B symbol with a rather long name, too" ) ) );
    symbols.push_back( makeSymbol( wxS( "Short" ) ) );

    std::vector<const LIB_SYMBOL*> pointers;

    for( const auto& symbol : symbols )
        pointers.push_back( symbol.get() );

    wxFileName path = tempLibrary( wxS( "kictium_rt_names" ) );
    ALTIUM_SCHLIB_WRITER().Write( path.GetFullPath(), pointers );

    SCH_IO_ALTIUM reader;
    wxArrayString names;
    reader.EnumerateSymbolLib( names, path.GetFullPath() );
    wxRemoveFile( path.GetFullPath() );

    std::set<wxString> found( names.begin(), names.end() );
    BOOST_CHECK_EQUAL( found.size(), 3u );
    BOOST_CHECK( found.count( wxS( "A/B symbol with a rather long name indeed" ) ) );
    BOOST_CHECK( found.count( wxS( "A/B symbol with a rather long name, too" ) ) );
    BOOST_CHECK( found.count( wxS( "Short" ) ) );
}


BOOST_AUTO_TEST_CASE( PluginSavesAndDeletesSymbols )
{
    wxFileName path = tempLibrary( wxS( "kictium_rt_plugin" ) );

    if( path.FileExists() )
        wxRemoveFile( path.GetFullPath() );

    SCH_IO_ALTIUM plugin;

    BOOST_CHECK( plugin.IsLibraryWritable( path.GetFullPath() ) );
    BOOST_CHECK( !plugin.IsLibraryWritable( wxS( "something.IntLib" ) ) );

    plugin.SaveSymbol( path.GetFullPath(), makeSymbol( wxS( "First" ) ) );
    plugin.SaveSymbol( path.GetFullPath(), makeSymbol( wxS( "Second" ) ) );

    {
        SCH_IO_ALTIUM other;
        wxArrayString names;
        other.EnumerateSymbolLib( names, path.GetFullPath() );
        BOOST_CHECK_EQUAL( names.size(), 2u );
    }

    // replacing a symbol keeps the library the same size
    std::unique_ptr<LIB_SYMBOL> changed = makeSymbol( wxS( "First" ) );
    changed->SetDescription( wxS( "Changed" ) );
    plugin.SaveSymbol( path.GetFullPath(), std::move( changed ) );
    plugin.DeleteSymbol( path.GetFullPath(), wxS( "Second" ) );

    {
        SCH_IO_ALTIUM other;
        wxArrayString names;
        other.EnumerateSymbolLib( names, path.GetFullPath() );
        BOOST_REQUIRE_EQUAL( names.size(), 1u );
        BOOST_CHECK_EQUAL( other.LoadSymbol( path.GetFullPath(), wxS( "First" ) )->GetDescription(), wxS( "Changed" ) );
    }

    BOOST_CHECK_THROW( plugin.DeleteSymbol( path.GetFullPath(), wxS( "Absent" ) ), IO_ERROR );
    BOOST_CHECK_THROW( plugin.SaveSymbol( wxS( "library.IntLib" ), makeSymbol( wxS( "X" ) ) ), IO_ERROR );
    wxRemoveFile( path.GetFullPath() );
}


/**
 * The same round trip over every library in the directory named by KICTIUM_SCHLIB_ROUNDTRIP_DIR, for libraries that
 * are not in the repository. Prints totals and the differences by kind, and no names.
 */
BOOST_AUTO_TEST_CASE( LibrariesInADirectory )
{
    const char* directory = std::getenv( "KICTIUM_SCHLIB_ROUNDTRIP_DIR" );

    if( !directory )
        return;

    wxArrayString files;
    wxDir::GetAllFiles( wxString::FromUTF8( directory ), &files, wxS( "*.SchLib" ), wxDIR_FILES | wxDIR_DIRS );
    files.Sort();

    COMPARISON  total;
    int         libraries = 0;
    int         unreadable = 0;
    int         unwritable = 0;
    std::string countsByLibrary;

    for( const wxString& file : files )
    {
        COMPARISON result;

        try
        {
            result = roundTripLibrary( file, wxS( "kictium_rt_dir" ) );
        }
        catch( const IO_ERROR& )
        {
            unreadable++;
            continue;
        }
        catch( const std::exception& )
        {
            unwritable++;
            continue;
        }

        libraries++;
        total.Add( result );
        countsByLibrary += std::to_string( libraries ) + ":" + std::to_string( result.DifferenceCount() ) + " ";
    }

    std::cout << "directory run: " << files.size() << " files, " << libraries << " round-tripped, " << unreadable
              << " not read, " << unwritable << " not written" << std::endl;
    std::cout << "differences per round-tripped library: " << countsByLibrary << std::endl;
    report( "total", total );

    BOOST_CHECK_EQUAL( unwritable, 0 );
}


BOOST_AUTO_TEST_SUITE_END()
