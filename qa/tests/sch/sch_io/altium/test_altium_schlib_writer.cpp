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

#include <compoundfilereader.h>
#include <io/altium/altium_binary_parser.h>
#include <io/altium/compound_file_writer.h>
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
#include <cstdint>
#include <cstdlib>
#include <cstring>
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


/**
 * The unit a pin is in, as Altium can say it: one KiCad has in every unit of a symbol with a single unit is in that
 * unit (Altium's part 1), and in a symbol with several it stays in every unit (Altium's part zero).
 */
int pinUnitOf( const SCH_PIN& aPin, const LIB_SYMBOL& aSymbol )
{
    if( aPin.GetUnit() == 0 && aSymbol.GetUnitCount() <= 1 )
        return 1;

    return aPin.GetUnit();
}


/**
 * The units an item is drawn in: its own, or every unit for one KiCad draws in all of them. Altium has no part for a
 * graphic that every part draws, so the writer gives each part a copy and the importer reads back one item per unit.
 */
std::vector<int> unitsOf( const SCH_ITEM& aItem, const LIB_SYMBOL& aSymbol )
{
    if( aItem.GetUnit() > 0 )
        return { aItem.GetUnit() };

    std::vector<int> units;

    for( int unit = 1; unit <= std::max( 1, aSymbol.GetUnitCount() ); unit++ )
        units.push_back( unit );

    return units;
}


/// A symbol's pins in an order both sides share
std::vector<const SCH_PIN*> sortedPins( const LIB_SYMBOL& aSymbol )
{
    std::vector<const SCH_PIN*> pins;

    for( const SCH_ITEM& item : aSymbol.GetDrawItems()[SCH_PIN_T] )
        pins.push_back( static_cast<const SCH_PIN*>( &item ) );

    std::sort( pins.begin(), pins.end(),
               [&]( const SCH_PIN* aLeft, const SCH_PIN* aRight )
               {
                   return std::make_tuple( pinUnitOf( *aLeft, aSymbol ), aLeft->GetBodyStyle(), aLeft->GetNumber(),
                                           aLeft->GetPosition().x, aLeft->GetPosition().y, aLeft->GetName() )
                          < std::make_tuple( pinUnitOf( *aRight, aSymbol ), aRight->GetBodyStyle(), aRight->GetNumber(),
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

        // Altium connects nothing to a hidden pin: one that can be on a net comes back shown, with no length, name,
        // number or mark
        const bool isShownToConnect = !a.IsVisible() && a.GetType() != ELECTRICAL_PINTYPE::PT_NC;

        if( ( isShownToConnect ? 0 : a.GetLength() ) != b.GetLength() )
            aResult.Differ( "pin.length" );

        if( a.GetType() != b.GetType() )
            aResult.Differ( "pin.electricalType" );

        if( ( isShownToConnect ? GRAPHIC_PINSHAPE::LINE : a.GetShape() ) != b.GetShape() )
            aResult.Differ( "pin.shape" );

        if( ( a.IsVisible() || isShownToConnect ) != b.IsVisible() )
            aResult.Differ( "pin.visible" );

        // where no pin of the symbol shows a name the reader hides them for the symbol and gives the pins their size
        if( !isShownToConnect && ( a.GetNameTextSize() > 0 ) != ( b.GetNameTextSize() > 0 ) )
            aResult.Differ( "pin.nameShown" );

        if( !isShownToConnect && ( a.GetNumberTextSize() > 0 ) != ( b.GetNumberTextSize() > 0 ) )
            aResult.Differ( "pin.numberShown" );

        if( pinUnitOf( a, aBefore ) != pinUnitOf( b, aAfter ) )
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

    auto addInEachUnit = [&]( GRAPHIC aGraphic, const SCH_ITEM& aItem )
    {
        for( int unit : unitsOf( aItem, aSymbol ) )
        {
            aGraphic.m_unit = unit;
            graphics.push_back( aGraphic );
        }
    };

    for( const SCH_ITEM& item : aSymbol.GetDrawItems() )
    {
        if( item.Type() == SCH_PIN_T )
            continue;

        GRAPHIC graphic;
        graphic.m_bodyStyle = item.GetBodyStyle();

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
            addInEachUnit( graphic, item );
            continue;
        }

        if( item.Type() != SCH_SHAPE_T )
        {
            graphic.m_kind = "other";
            addInEachUnit( graphic, item );
            continue;
        }

        const SCH_SHAPE& shape = static_cast<const SCH_SHAPE&>( item );
        STROKE_PARAMS    stroke = shape.GetStroke();

        switch( shape.GetShape() )
        {
        case SHAPE_T::RECTANGLE:
        {
            // Two opposite corners: which two, and in which order, does not change the rectangle
            VECTOR2I start = shape.GetPosition();
            VECTOR2I end = shape.GetEnd();
            graphic.m_kind = "rectangle";
            graphic.m_geometry = { std::min( start.x, end.x ), std::min( start.y, end.y ), std::max( start.x, end.x ),
                                   std::max( start.y, end.y ) };
            break;
        }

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
        addInEachUnit( graphic, item );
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


/// One record of a library's stream: the properties of a text record, keys in upper case, or a binary record's bytes
struct LIBRARY_RECORD
{
    bool                         m_isBinary = false;
    std::map<wxString, wxString> m_properties;
    std::string                  m_bytes;

    wxString Value( const wxString& aKey ) const
    {
        auto found = m_properties.find( aKey );
        return found == m_properties.end() ? wxString( wxS( "<none>" ) ) : found->second;
    }

    bool Has( const wxString& aKey ) const { return m_properties.count( aKey ) > 0; }

    int Record() const { return m_isBinary ? 2 : wxAtoi( Value( wxS( "RECORD" ) ) ); }
};


/// The records of a stream of a compound file, in the file's order, each read as Altium lays it out
std::vector<LIBRARY_RECORD> streamRecords( const ALTIUM_COMPOUND_FILE& aFile, const std::vector<std::string>& aPath )
{
    std::vector<LIBRARY_RECORD>     records;
    const CFB::COMPOUND_FILE_ENTRY* entry = aFile.FindStream( aPath );

    BOOST_REQUIRE_MESSAGE( entry, "no stream " << aPath.back() );

    const CFB::CompoundFileReader& reader = aFile.GetCompoundFileReader();
    std::string                    data( static_cast<size_t>( reader.GetStreamSize( entry ) ), '\0' );
    reader.ReadFile( entry, 0, data.data(), data.size() );

    size_t position = 0;

    while( position + 4 <= data.size() )
    {
        uint32_t header = 0;
        std::memcpy( &header, data.data() + position, 4 );

        size_t length = header & 0xFFFFFF;
        BOOST_REQUIRE( position + 4 + length <= data.size() );

        LIBRARY_RECORD record;
        record.m_isBinary = ( header >> 24 ) == 1;
        record.m_bytes = data.substr( position + 4, length );

        if( !record.m_isBinary )
        {
            std::string text = record.m_bytes.substr( 0, record.m_bytes.find( '\0' ) );
            wxString    properties( text.c_str(), wxConvISO8859_1 );

            for( const wxString& pair : wxSplit( properties, '|', '\0' ) )
            {
                if( pair.Contains( wxS( "=" ) ) )
                    record.m_properties[pair.BeforeFirst( '=' ).Upper()] = pair.AfterFirst( '=' );
            }
        }

        records.push_back( record );
        position += 4 + length;
    }

    BOOST_CHECK_EQUAL( position, data.size() );
    return records;
}


/// A binary pin record taken apart where it matters here: its owner part and what follows its part and sequence
struct BINARY_PIN
{
    int         m_ownerPart = 0;
    int         m_innerEdge = 0;
    int         m_outerEdge = 0;
    int         m_conglomerate = 0;
    int         m_length = 0;
    VECTOR2I    m_location;
    std::string m_name;
    std::string m_designator;
    std::string m_afterPartAndSequence;
};


BINARY_PIN binaryPinOf( const std::string& aBytes )
{
    BINARY_PIN pin;
    size_t     position = 4 + 1; // the record number, and a byte of nothing

    BOOST_REQUIRE( aBytes.size() >= position + 2 );
    int16_t ownerPart = 0;
    std::memcpy( &ownerPart, aBytes.data() + position, 2 );
    pin.m_ownerPart = ownerPart;
    position += 2 + 1; // the owner part, the display mode
    BOOST_REQUIRE( aBytes.size() >= position + 4 );
    pin.m_innerEdge = static_cast<uint8_t>( aBytes[position] );
    pin.m_outerEdge = static_cast<uint8_t>( aBytes[position + 1] );
    position += 4; // the four symbols

    auto readShortString = [&]()
    {
        BOOST_REQUIRE( position < aBytes.size() );
        size_t length = static_cast<uint8_t>( aBytes[position] );
        BOOST_REQUIRE( position + 1 + length <= aBytes.size() );
        std::string text = aBytes.substr( position + 1, length );
        position += 1 + length;
        return text;
    };

    readShortString(); // description
    BOOST_REQUIRE( aBytes.size() >= position + 3 + 2 + 2 + 2 + 4 );

    auto readShort = [&]( size_t aAt )
    {
        int16_t value = 0;
        std::memcpy( &value, aBytes.data() + aAt, 2 );
        return static_cast<int>( value );
    };

    pin.m_conglomerate = static_cast<uint8_t>( aBytes[position + 2] );
    pin.m_length = readShort( position + 3 );
    pin.m_location = VECTOR2I( readShort( position + 5 ), readShort( position + 7 ) );
    position += 3 + 2 + 2 + 2 + 4; // formal type, electrical type, conglomerate, length, x, y, color

    pin.m_name = readShortString();
    pin.m_designator = readShortString();
    readShortString(); // swap group
    readShortString(); // part and sequence

    pin.m_afterPartAndSequence = aBytes.substr( position );
    return pin;
}


std::vector<char> bytesOfFile( const wxString& aPath )
{
    wxFFile file( aPath, wxS( "rb" ) );
    BOOST_REQUIRE( file.IsOpened() );

    std::vector<char> bytes( static_cast<size_t>( file.Length() ) );
    BOOST_REQUIRE_EQUAL( file.Read( bytes.data(), bytes.size() ), bytes.size() );
    return bytes;
}


/// Altium's 10 mil unit in KiCad's schematic unit; KiCad's y is down
constexpr int ALTIUM_UNIT = 2540;


VECTOR2I fromAltium( int aX, int aY )
{
    return VECTOR2I( aX * ALTIUM_UNIT, -aY * ALTIUM_UNIT );
}


/**
 * The symbol of the Altium-authored reference library, Component_1, as KiCad holds it: a filled rectangle from
 * (-10, -10) to (10, 20), two passive pins numbered and named 0 and 1, a line, a quarter arc and a filled triangle,
 * in Altium's units of 10 mil. The body is in every unit, as KiCad's single-unit symbols usually have it, and the
 * rectangle is stated from its upper right corner, which KiCad allows and Altium never writes.
 */
std::unique_ptr<LIB_SYMBOL> referenceSymbol( int aUnitCount = 1 )
{
    auto symbol = std::make_unique<LIB_SYMBOL>( wxS( "Component_1" ) );
    symbol->SetUnitCount( aUnitCount, true );
    symbol->GetReferenceField().SetText( wxS( "U" ) );
    symbol->GetValueField().SetText( wxS( "Component_1" ) );

    SCH_SHAPE* rectangle = new SCH_SHAPE( SHAPE_T::RECTANGLE, LAYER_DEVICE );
    rectangle->SetPosition( fromAltium( 10, 20 ) );
    rectangle->SetEnd( fromAltium( -10, -10 ) );
    rectangle->SetFillMode( FILL_T::FILLED_WITH_COLOR );
    rectangle->SetFillColor( KIGFX::COLOR4D( 1, 1, 176 / 255.0, 1 ) );
    symbol->AddDrawItem( rectangle, false );

    for( int i = 0; i < 2; i++ )
    {
        SCH_PIN* pin = new SCH_PIN( symbol.get() );
        pin->SetNumber( wxString::Format( wxS( "%d" ), i ) );
        pin->SetName( wxString::Format( wxS( "%d" ), i ) );
        pin->SetType( ELECTRICAL_PINTYPE::PT_PASSIVE );
        pin->SetLength( 30 * ALTIUM_UNIT );
        pin->SetOrientation( PIN_ORIENTATION::PIN_RIGHT );
        pin->SetPosition( fromAltium( -40, 10 - 10 * i ) );
        pin->SetUnit( 1 );
        symbol->AddDrawItem( pin, false );
    }

    SCH_SHAPE* line = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
    line->AddPoint( fromAltium( -10, -10 ) );
    line->AddPoint( fromAltium( 10, -10 ) );
    symbol->AddDrawItem( line, false );

    SCH_SHAPE* arc = new SCH_SHAPE( SHAPE_T::ARC, LAYER_DEVICE );
    arc->SetCenter( fromAltium( 0, 10 ) );
    arc->SetStart( fromAltium( 6, 10 ) );
    arc->SetEnd( fromAltium( 0, 16 ) );
    symbol->AddDrawItem( arc, false );

    SCH_SHAPE* triangle = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );
    triangle->AddPoint( fromAltium( -10, 0 ) );
    triangle->AddPoint( fromAltium( 10, 0 ) );
    triangle->AddPoint( fromAltium( 0, -10 ) );
    triangle->AddPoint( fromAltium( -10, 0 ) );
    triangle->SetFillMode( FILL_T::FILLED_WITH_COLOR );
    triangle->SetFillColor( KIGFX::COLOR4D( 192 / 255.0, 192 / 255.0, 192 / 255.0, 1 ) );
    symbol->AddDrawItem( triangle, false );

    return symbol;
}


/// Altium's own library: one symbol, Component_1, made in Altium Designer 21.7.2 from its defaults
struct REFERENCE_LIBRARY
{
    explicit REFERENCE_LIBRARY( const wxString& aName = wxS( "ref-one-symbol.SchLib" ) ) :
            m_bytes( bytesOfFile( dataFile( wxS( "altium-authored/" ) + aName ) ) ),
            m_file( m_bytes.data(), m_bytes.size() )
    {
    }

    std::vector<char>    m_bytes;
    ALTIUM_COMPOUND_FILE m_file;
};


/// The writer's library of one symbol, as a compound file
struct WRITTEN_LIBRARY
{
    explicit WRITTEN_LIBRARY( const LIB_SYMBOL& aSymbol )
    {
        std::vector<uint8_t> bytes = ALTIUM_SCHLIB_WRITER().Serialize( { &aSymbol } );
        m_file = std::make_unique<ALTIUM_COMPOUND_FILE>( bytes.data(), bytes.size() );
    }

    std::unique_ptr<ALTIUM_COMPOUND_FILE> m_file;
};


/// True for the records that draw a symbol's body
bool isGraphic( const LIBRARY_RECORD& aRecord )
{
    static const std::set<int> graphics = { 5, 6, 7, 8, 10, 11, 12, 13, 14 };
    return !aRecord.m_isBinary && graphics.count( aRecord.Record() );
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

    // hidden pins are their own loss: these symbols have theirs shown
    for( const std::unique_ptr<LIB_SYMBOL>* symbol : { &plain, &boxed, &boxedToo } )
    {
        for( SCH_ITEM& item : ( *symbol )->GetDrawItems()[SCH_PIN_T] )
            static_cast<SCH_PIN&>( item ).SetVisible( true );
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


/// A symbol's and its pins' names are saved with some characters escaped, which a library must not say (#1227)
BOOST_AUTO_TEST_CASE( EscapedNamesAreWrittenAsTheyRead )
{
    std::unique_ptr<LIB_SYMBOL> symbol = makeSymbol( wxS( "Gate{colon}1" ) );

    SCH_PIN* added = new SCH_PIN( symbol.get() );
    added->SetNumber( wxS( "7{slash}8" ) );
    added->SetName( wxS( "RD{slash}WR" ) );
    added->SetUnit( 1 );
    symbol->AddDrawItem( added, false );

    wxFileName path = tempLibrary( wxS( "kictium_rt_escaped" ) );
    ALTIUM_SCHLIB_WRITER().Write( path.GetFullPath(), { symbol.get() } );

    SCH_IO_ALTIUM reader;
    wxArrayString names;
    reader.EnumerateSymbolLib( names, path.GetFullPath() );

    BOOST_REQUIRE_EQUAL( names.size(), 1u );
    BOOST_CHECK_EQUAL( names[0], wxS( "Gate:1" ) );

    LIB_SYMBOL* read = reader.LoadSymbol( path.GetFullPath(), names[0] );
    BOOST_REQUIRE( read );

    bool hasPin = false;

    for( const SCH_PIN* pin : sortedPins( *read ) )
        hasPin |= pin->GetNumber() == wxS( "7/8" ) && pin->GetName() == wxS( "RD/WR" );

    BOOST_CHECK( hasPin );
    wxRemoveFile( path.GetFullPath() );
}


/// A library symbol kept off the board is a mechanical or graphical one with our mark, which a footprint does not undo
BOOST_AUTO_TEST_CASE( SymbolKeptOffTheBoardStaysOff )
{
    std::unique_ptr<LIB_SYMBOL> symbol = makeSymbol( wxS( "Unmounted" ) );
    symbol->SetExcludedFromBoard( true );
    symbol->SetExcludedFromBOM( true );

    wxFileName path = tempLibrary( wxS( "kictium_rt_off_board" ) );
    ALTIUM_SCHLIB_WRITER().Write( path.GetFullPath(), { symbol.get() } );

    SCH_IO_ALTIUM reader;
    LIB_SYMBOL*   read = reader.LoadSymbol( path.GetFullPath(), wxS( "Unmounted" ) );
    BOOST_REQUIRE( read );
    BOOST_CHECK( !read->GetFootprintField().GetText().IsEmpty() );
    BOOST_CHECK( read->GetExcludedFromBoard() );
    wxRemoveFile( path.GetFullPath() );
}


/// Altium connects nothing to a hidden pin, so a library's are shown, with no length, name or number to draw: a part
/// updated from the library would else come apart again. A hidden pin of no connection stays hidden (#1228)
BOOST_AUTO_TEST_CASE( HiddenPinsAreShownWithNothingToDraw )
{
    constexpr int MIL_10 = 2540; // Altium's unit of length, in KiCad's

    auto symbol = std::make_unique<LIB_SYMBOL>( wxS( "Stacked" ) );

    auto addPin = [&]( const wxString& aNumber, ELECTRICAL_PINTYPE aType, int aAcross, bool aIsVisible )
    {
        SCH_PIN* pin = new SCH_PIN( symbol.get() );
        pin->SetNumber( aNumber );
        pin->SetName( wxS( "GND" ) );
        pin->SetPosition( VECTOR2I( aAcross * MIL_10, 40 * MIL_10 ) );
        pin->SetOrientation( PIN_ORIENTATION::PIN_UP );
        pin->SetType( aType );
        pin->SetShape( GRAPHIC_PINSHAPE::INVERTED_CLOCK );
        pin->SetLength( 20 * MIL_10 );
        pin->SetVisible( aIsVisible );
        symbol->AddDrawItem( pin, false );
    };

    addPin( wxS( "1" ), ELECTRICAL_PINTYPE::PT_PASSIVE, 0, true );
    addPin( wxS( "2" ), ELECTRICAL_PINTYPE::PT_PASSIVE, 0, false );
    addPin( wxS( "3" ), ELECTRICAL_PINTYPE::PT_POWER_IN, 0, false );
    addPin( wxS( "4" ), ELECTRICAL_PINTYPE::PT_NC, 10, false );

    ALTIUM_SCHLIB_WRITER writer;
    wxFileName           path = tempLibrary( wxS( "kictium_rt_hidden" ) );
    writer.Write( path.GetFullPath(), { symbol.get() } );

    BOOST_REQUIRE_EQUAL( writer.GetLosses().size(), 1u );
    BOOST_CHECK_EQUAL( writer.GetLosses().begin()->second, 2 );

    std::vector<char>          bytes = bytesOfFile( path.GetFullPath() );
    ALTIUM_COMPOUND_FILE       file( bytes.data(), bytes.size() );
    std::map<std::string, int> seen;

    for( const LIBRARY_RECORD& record : streamRecords( file, { "Stacked", "Data" } ) )
    {
        if( !record.m_isBinary )
            continue;

        BINARY_PIN pin = binaryPinOf( record.m_bytes );
        bool       isShownToConnect = pin.m_designator == "2" || pin.m_designator == "3";
        seen[pin.m_designator]++;

        // the hidden bit, and the two that show the name and the number
        BOOST_CHECK_EQUAL( pin.m_conglomerate & 0x1C, isShownToConnect ? 0 : pin.m_designator == "1" ? 0x18 : 0x1C );
        BOOST_CHECK_EQUAL( pin.m_length, isShownToConnect ? 0 : 20 );
        BOOST_CHECK_EQUAL( pin.m_innerEdge, isShownToConnect ? 0 : 3 );
        BOOST_CHECK_EQUAL( pin.m_outerEdge, isShownToConnect ? 0 : 1 );

        // the end that connects stays where it was: the location, and the pin's length down from it
        BOOST_CHECK_EQUAL( pin.m_location.x, pin.m_designator == "4" ? 10 : 0 );
        BOOST_CHECK_EQUAL( pin.m_location.y - pin.m_length, -40 );
    }

    BOOST_CHECK_EQUAL( seen.size(), 4u );
    wxRemoveFile( path.GetFullPath() );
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


/*
 * Against Altium's own library (#941). Altium Designer 21.7.2 would not load a library the writer made, "Error
 * Reading/Writing", while the importer read it back without complaint. Each test below writes the reference library's
 * symbol and holds one property of the result to what Altium wrote for it.
 */


/// Every pin record of Altium's ends with the pin's default value, an empty string: 36 bytes for this symbol's pins.
/// The writer stopped after the part and sequence, two bytes short for these pins, one past Altium's layout.
BOOST_AUTO_TEST_CASE( PinRecordsEndWithTheDefaultValueAsAltiumsDo )
{
    REFERENCE_LIBRARY           reference;
    std::vector<LIBRARY_RECORD> altiumRecords = streamRecords( reference.m_file, { "Component_1", "Data" } );

    std::vector<std::string> altiumPins;

    for( const LIBRARY_RECORD& record : altiumRecords )
    {
        if( record.m_isBinary )
            altiumPins.push_back( record.m_bytes );
    }

    BOOST_REQUIRE_EQUAL( altiumPins.size(), 2u );

    for( const std::string& pin : altiumPins )
    {
        BOOST_CHECK_EQUAL( pin.size(), 36u );
        BOOST_CHECK( binaryPinOf( pin ).m_afterPartAndSequence == std::string( 1, '\0' ) );
    }

    std::unique_ptr<LIB_SYMBOL> symbol = referenceSymbol();
    WRITTEN_LIBRARY             written( *symbol );
    std::vector<std::string>    writtenPins;

    for( const LIBRARY_RECORD& record : streamRecords( *written.m_file, { "Component_1", "Data" } ) )
    {
        if( record.m_isBinary )
            writtenPins.push_back( record.m_bytes );
    }

    BOOST_REQUIRE_EQUAL( writtenPins.size(), altiumPins.size() );

    for( size_t i = 0; i < writtenPins.size(); i++ )
    {
        BOOST_CHECK_EQUAL( writtenPins[i].size(), altiumPins[i].size() );
        BOOST_CHECK( binaryPinOf( writtenPins[i] ).m_afterPartAndSequence
                     == binaryPinOf( altiumPins[i] ).m_afterPartAndSequence );
    }
}


/// Every graphic of Altium's symbol, and every pin, belongs to part 1. The writer gave a graphic KiCad draws in every
/// unit an OwnerPartId of -1, which Altium never writes and does not draw: the bodies were missing (#942).
BOOST_AUTO_TEST_CASE( GraphicsBelongToAPartAsAltiumsDo )
{
    REFERENCE_LIBRARY  reference;
    std::set<wxString> altiumParts;
    int                altiumGraphics = 0;

    for( const LIBRARY_RECORD& record : streamRecords( reference.m_file, { "Component_1", "Data" } ) )
    {
        if( isGraphic( record ) )
        {
            altiumParts.insert( record.Value( wxS( "OWNERPARTID" ) ) );
            altiumGraphics++;
        }
        else if( record.m_isBinary )
        {
            BOOST_CHECK_EQUAL( binaryPinOf( record.m_bytes ).m_ownerPart, 1 );
        }
    }

    BOOST_CHECK_EQUAL( altiumGraphics, 4 );
    BOOST_CHECK( altiumParts == std::set<wxString>( { wxS( "1" ) } ) );

    std::unique_ptr<LIB_SYMBOL> symbol = referenceSymbol();
    WRITTEN_LIBRARY             written( *symbol );
    std::set<wxString>          writtenParts;
    int                         writtenGraphics = 0;

    for( const LIBRARY_RECORD& record : streamRecords( *written.m_file, { "Component_1", "Data" } ) )
    {
        if( isGraphic( record ) )
        {
            writtenParts.insert( record.Value( wxS( "OWNERPARTID" ) ) );
            writtenGraphics++;
        }
        else if( record.m_isBinary )
        {
            BOOST_CHECK_EQUAL( binaryPinOf( record.m_bytes ).m_ownerPart, 1 );
        }
    }

    BOOST_CHECK_EQUAL( writtenGraphics, altiumGraphics );
    BOOST_CHECK( writtenParts == altiumParts );

    // With two units, a graphic of every unit is written once for each: no record is in no part
    std::unique_ptr<LIB_SYMBOL> twoUnits = referenceSymbol( 2 );
    WRITTEN_LIBRARY             writtenTwice( *twoUnits );
    std::map<wxString, int>     graphicsByPart;

    for( const LIBRARY_RECORD& record : streamRecords( *writtenTwice.m_file, { "Component_1", "Data" } ) )
    {
        if( isGraphic( record ) )
            graphicsByPart[record.Value( wxS( "OWNERPARTID" ) )]++;
    }

    BOOST_CHECK( graphicsByPart == ( std::map<wxString, int>{ { wxS( "1" ), 4 }, { wxS( "2" ), 4 } } ) );
}


/// A closed polygon has no repeated point, and one with no fill is still Altium's polygon, not an open line
BOOST_AUTO_TEST_CASE( ClosedOutlineWithoutFillIsAPolygon )
{
    std::unique_ptr<LIB_SYMBOL> symbol = std::make_unique<LIB_SYMBOL>( wxS( "Triangle" ) );
    SCH_SHAPE*                  triangle = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );

    for( const VECTOR2I& point :
         { VECTOR2I( 0, 0 ), VECTOR2I( 25400, 0 ), VECTOR2I( 25400, 25400 ), VECTOR2I( 0, 0 ) } )
        triangle->AddPoint( point );

    triangle->NormalizeClosedPolygon();
    symbol->AddDrawItem( triangle, false );

    WRITTEN_LIBRARY written( *symbol );
    int             polygons = 0;

    for( const LIBRARY_RECORD& record : streamRecords( *written.m_file, { "Triangle", "Data" } ) )
    {
        if( record.Record() == 7 && record.Value( wxS( "LOCATIONCOUNT" ) ) == wxS( "3" ) )
            polygons++;
    }

    BOOST_CHECK_EQUAL( polygons, 1 );
}


/// An outline of only two different points has no area: it is a line, whatever its fill, and however many times a
/// point is repeated (#1183; the BC307 of demos/pic_programmer)
BOOST_AUTO_TEST_CASE( FilledOutlineOfTwoDifferentPointsIsALine )
{
    const VECTOR2I top( 0, 19050 );
    const VECTOR2I bottom( 0, -19050 );

    for( const std::vector<VECTOR2I>& points :
         { std::vector<VECTOR2I>{ top, bottom, bottom }, std::vector<VECTOR2I>{ top, top, bottom },
           std::vector<VECTOR2I>{ top, bottom, top } } )
    {
        std::unique_ptr<LIB_SYMBOL> symbol = std::make_unique<LIB_SYMBOL>( wxS( "Bar" ) );
        SCH_SHAPE*                  bar = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );

        for( const VECTOR2I& point : points )
            bar->AddPoint( point );

        bar->SetStroke( STROKE_PARAMS( 2540, LINE_STYLE::SOLID ) );
        bar->SetFillMode( FILL_T::FILLED_SHAPE );
        symbol->AddDrawItem( bar, false );

        WRITTEN_LIBRARY written( *symbol );
        int             lines = 0;
        int             others = 0;

        for( const LIBRARY_RECORD& record : streamRecords( *written.m_file, { "Bar", "Data" } ) )
        {
            if( record.Record() == 13 )
                lines++;
            else if( record.Record() == 6 || record.Record() == 7 )
                others++;
        }

        BOOST_CHECK_EQUAL( lines, 1 );
        BOOST_CHECK_EQUAL( others, 0 );
    }
}


/// Altium's rectangle runs from its location, the lower left corner, to its corner, the upper right. The writer
/// wrote KiCad's start and end as they were, so a rectangle drawn from its upper right came out inside out.
BOOST_AUTO_TEST_CASE( RectanglesRunFromLowerLeftToUpperRightAsAltiumsDo )
{
    auto rectangleOf = []( const std::vector<LIBRARY_RECORD>& aRecords )
    {
        for( const LIBRARY_RECORD& record : aRecords )
        {
            if( !record.m_isBinary && record.Record() == 14 )
                return record;
        }

        BOOST_FAIL( "no rectangle" );
        return LIBRARY_RECORD();
    };

    REFERENCE_LIBRARY reference;
    LIBRARY_RECORD    altium = rectangleOf( streamRecords( reference.m_file, { "Component_1", "Data" } ) );

    // KiCad states a rectangle by any two opposite corners: a drawn one starts where the drag did. Each statement of
    // the reference's rectangle is written as Altium wrote it.
    const VECTOR2I upperRight = fromAltium( 10, 20 );
    const VECTOR2I lowerLeft = fromAltium( -10, -10 );
    const VECTOR2I upperLeft = fromAltium( -10, 20 );
    const VECTOR2I lowerRight = fromAltium( 10, -10 );

    for( const auto& [start, end] : std::vector<std::pair<VECTOR2I, VECTOR2I>>{ { upperRight, lowerLeft },
                                                                                { lowerLeft, upperRight },
                                                                                { upperLeft, lowerRight },
                                                                                { lowerRight, upperLeft } } )
    {
        std::unique_ptr<LIB_SYMBOL> symbol = referenceSymbol();

        for( SCH_ITEM& item : symbol->GetDrawItems() )
        {
            if( item.Type() == SCH_SHAPE_T && static_cast<SCH_SHAPE&>( item ).GetShape() == SHAPE_T::RECTANGLE )
            {
                static_cast<SCH_SHAPE&>( item ).SetPosition( start );
                static_cast<SCH_SHAPE&>( item ).SetEnd( end );
            }
        }

        WRITTEN_LIBRARY written( *symbol );
        LIBRARY_RECORD  ours = rectangleOf( streamRecords( *written.m_file, { "Component_1", "Data" } ) );

        for( const wxString& key : { wxS( "LOCATION.X" ), wxS( "LOCATION.Y" ), wxS( "CORNER.X" ), wxS( "CORNER.Y" ) } )
        {
            BOOST_CHECK_MESSAGE( ours.Value( key ) == altium.Value( key ),
                                 key << ": " << ours.Value( key ) << ", Altium's " << altium.Value( key ) );
        }
    }
}


/// Altium's header weight is one more than the records of its symbols. The writer's was the records alone.
BOOST_AUTO_TEST_CASE( HeaderWeighsAsAltiumsDoes )
{
    auto check = []( const ALTIUM_COMPOUND_FILE& aFile, const std::string& aWho )
    {
        std::vector<LIBRARY_RECORD> header = streamRecords( aFile, { "FileHeader" } );
        BOOST_REQUIRE_EQUAL( header.size(), 1u );

        size_t records = streamRecords( aFile, { "Component_1", "Data" } ).size();
        BOOST_CHECK_MESSAGE(
                header[0].Value( wxS( "WEIGHT" ) ) == wxString::Format( wxS( "%d" ), static_cast<int>( records ) + 1 ),
                aWho << ": weight " << header[0].Value( wxS( "WEIGHT" ) ) << " for " << records << " records" );
    };

    REFERENCE_LIBRARY reference;
    check( reference.m_file, "Altium" );

    std::unique_ptr<LIB_SYMBOL> symbol = referenceSymbol();
    WRITTEN_LIBRARY             written( *symbol );
    check( *written.m_file, "writer" );
}


/**
 * A pin KiCad has in every unit of a symbol with several is in Altium's part zero, the part whose pins every part
 * carries: Altium's two-part reference has pin 2 in part A, pin 4 in part B and pin 3 in part zero.
 */
BOOST_AUTO_TEST_CASE( CommonPinsAreInPartZeroAsAltiumsAre )
{
    auto pinPartsOf = []( const ALTIUM_COMPOUND_FILE& aFile )
    {
        std::map<std::string, std::vector<int>> parts;

        for( const LIBRARY_RECORD& record : streamRecords( aFile, { "Component_1", "Data" } ) )
        {
            if( record.m_isBinary )
            {
                BINARY_PIN pin = binaryPinOf( record.m_bytes );
                parts[pin.m_designator].push_back( pin.m_ownerPart );
            }
        }

        return parts;
    };

    auto describe = []( const std::map<std::string, std::vector<int>>& aParts )
    {
        std::string text;

        for( const auto& [designator, parts] : aParts )
        {
            text += " pin " + designator + " in part";

            for( int part : parts )
                text += " " + std::to_string( part );
        }

        return text;
    };

    // Each pin once, in one part
    const std::map<std::string, std::vector<int>> expected = { { "2", { 1 } }, { "4", { 2 } }, { "3", { 0 } } };

    REFERENCE_LIBRARY                       reference( wxS( "ref-two-part-symbol.SchLib" ) );
    std::map<std::string, std::vector<int>> altium = pinPartsOf( reference.m_file );
    BOOST_CHECK_MESSAGE( altium == expected, "Altium's:" << describe( altium ) );

    // The reference's symbol as KiCad has it: a body and a pin in each unit, and pin 3 in every unit
    std::unique_ptr<LIB_SYMBOL> symbol = referenceSymbol( 2 );
    std::vector<SCH_ITEM*>      pins;

    for( SCH_ITEM& item : symbol->GetDrawItems() )
    {
        if( item.Type() == SCH_PIN_T )
            pins.push_back( &item );
    }

    for( SCH_ITEM* pin : pins )
        symbol->RemoveDrawItem( pin );

    for( const auto& [number, unit] :
         std::vector<std::pair<wxString, int>>{ { wxS( "2" ), 1 }, { wxS( "4" ), 2 }, { wxS( "3" ), 0 } } )
    {
        SCH_PIN* pin = new SCH_PIN( symbol.get() );
        pin->SetNumber( number );
        pin->SetName( number );
        pin->SetType( ELECTRICAL_PINTYPE::PT_PASSIVE );
        pin->SetLength( 30 * ALTIUM_UNIT );
        pin->SetOrientation( PIN_ORIENTATION::PIN_RIGHT );
        pin->SetPosition( fromAltium( -40, number == wxS( "3" ) ? -10 : 10 ) );
        pin->SetUnit( unit );
        symbol->AddDrawItem( pin, false );
    }

    WRITTEN_LIBRARY                         written( *symbol );
    std::map<std::string, std::vector<int>> ours = pinPartsOf( *written.m_file );
    BOOST_CHECK_MESSAGE( ours == altium, "writer's:" << describe( ours ) << "; Altium's:" << describe( altium ) );
}


/// The importer refuses a pin record that stops before its default value, as Altium does: it read the writer's
/// short records without complaint, which is how they went unnoticed
BOOST_AUTO_TEST_CASE( ImporterRefusesAPinRecordAltiumCannotRead )
{
    std::unique_ptr<LIB_SYMBOL> symbol = referenceSymbol();
    WRITTEN_LIBRARY             written( *symbol );

    // The same library with each pin record stopping after its part and sequence, as the writer once wrote it
    auto blockOf = []( const LIBRARY_RECORD& aRecord, size_t aLength )
    {
        std::vector<uint8_t> block;
        uint32_t             header = static_cast<uint32_t>( aLength ) | ( aRecord.m_isBinary ? 1u << 24 : 0u );

        for( int shift = 0; shift < 32; shift += 8 )
            block.push_back( static_cast<uint8_t>( header >> shift ) );

        block.insert( block.end(), aRecord.m_bytes.begin(), aRecord.m_bytes.begin() + aLength );
        return block;
    };

    auto streamOf = [&]( const std::vector<std::string>& aPath, bool aIsShortened )
    {
        std::vector<uint8_t> stream;

        for( const LIBRARY_RECORD& record : streamRecords( *written.m_file, aPath ) )
        {
            size_t length = record.m_bytes.size();

            if( aIsShortened && record.m_isBinary )
            {
                BOOST_REQUIRE( binaryPinOf( record.m_bytes ).m_afterPartAndSequence.size() == 1 );
                length--;
            }

            std::vector<uint8_t> block = blockOf( record, length );
            stream.insert( stream.end(), block.begin(), block.end() );
        }

        return stream;
    };

    auto libraryWith = [&]( bool aIsShortened )
    {
        COMPOUND_FILE_WRITER file;
        file.AddStream( "FileHeader", streamOf( { "FileHeader" }, false ) );
        file.AddStorage( "Component_1" );
        file.AddStream( "Component_1/Data", streamOf( { "Component_1", "Data" }, aIsShortened ) );
        file.AddStream( "Storage", streamOf( { "Storage" }, false ) );

        wxFileName path = tempLibrary( aIsShortened ? wxS( "kictium_short_pins" ) : wxS( "kictium_whole_pins" ) );
        file.Write( path.GetFullPath() );
        return path;
    };

    auto isRead = []( const wxFileName& aPath )
    {
        SCH_IO_ALTIUM            reader;
        std::vector<LIB_SYMBOL*> symbols;
        bool                     isReadable = true;

        try
        {
            reader.EnumerateSymbolLib( symbols, aPath.GetFullPath() );
        }
        catch( const IO_ERROR& )
        {
            isReadable = false;
        }

        wxRemoveFile( aPath.GetFullPath() );
        return isReadable && symbols.size() == 1;
    };

    // Rebuilt as it was, the library reads; with its pins short of their default value, it is refused
    BOOST_CHECK( isRead( libraryWith( false ) ) );
    BOOST_CHECK( !isRead( libraryWith( true ) ) );
}

BOOST_AUTO_TEST_SUITE_END()
