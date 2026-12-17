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
#include "symbol_wizard_model.h"

#include <algorithm>
#include <map>
#include <optional>

#include <wx/intl.h>
#include <wx/arrstr.h>

#include <base_units.h>
#include <lib_symbol.h>
#include <sch_field.h>
#include <sch_pin.h>
#include <sch_shape.h>


namespace
{
constexpr int PIN_LENGTH_MILS = 100;
constexpr int PIN_PITCH_MILS = 100;
constexpr int PIN_TEXT_MILS = 50;
constexpr int MINIMUM_WIDTH_MILS = 400;

enum COLUMN
{
    COLUMN_POSITION,
    COLUMN_GROUP,
    COLUMN_DISPLAY_NAME,
    COLUMN_DESIGNATOR,
    COLUMN_TYPE,
    COLUMN_DESCRIPTION,
    COLUMN_SIDE,
    COLUMN_COUNT
};


/// The electrical type a pasted cell names: KiCad's names, Altium's, case and spaces ignored
std::optional<ELECTRICAL_PINTYPE> pinType( const wxString& aText )
{
    wxString text = aText.Lower();
    text.Replace( wxS( " " ), wxEmptyString );
    text.Replace( wxS( "-" ), wxEmptyString );

    for( size_t ii = 0; ii < PinTypeNames().size(); ++ii )
    {
        wxString name = PinTypeNames()[ii].Lower();
        name.Replace( wxS( " " ), wxEmptyString );
        name.Replace( wxS( "-" ), wxEmptyString );

        if( name == text )
            return static_cast<ELECTRICAL_PINTYPE>( ii );
    }

    static const std::map<wxString, ELECTRICAL_PINTYPE> altiumNames = {
        { wxS( "input" ), ELECTRICAL_PINTYPE::PT_INPUT },
        { wxS( "output" ), ELECTRICAL_PINTYPE::PT_OUTPUT },
        { wxS( "io" ), ELECTRICAL_PINTYPE::PT_BIDI },
        { wxS( "i/o" ), ELECTRICAL_PINTYPE::PT_BIDI },
        { wxS( "bidirectional" ), ELECTRICAL_PINTYPE::PT_BIDI },
        { wxS( "hiz" ), ELECTRICAL_PINTYPE::PT_TRISTATE },
        { wxS( "tristate" ), ELECTRICAL_PINTYPE::PT_TRISTATE },
        { wxS( "passive" ), ELECTRICAL_PINTYPE::PT_PASSIVE },
        { wxS( "power" ), ELECTRICAL_PINTYPE::PT_POWER_IN },
        { wxS( "opencollector" ), ELECTRICAL_PINTYPE::PT_OPENCOLLECTOR },
        { wxS( "openemitter" ), ELECTRICAL_PINTYPE::PT_OPENEMITTER },
    };

    if( auto found = altiumNames.find( text ); found != altiumNames.end() )
        return found->second;

    return std::nullopt;
}


std::optional<SYMBOL_WIZARD_SIDE> pinSide( const wxString& aText )
{
    wxArrayString names = SymbolWizardSideNames();

    for( size_t ii = 0; ii < names.size(); ++ii )
    {
        if( names[ii].CmpNoCase( aText.Strip( wxString::both ) ) == 0 )
            return static_cast<SYMBOL_WIZARD_SIDE>( ii );
    }

    return std::nullopt;
}


int mils( int aMils )
{
    return schIUScale.MilsToIU( aMils );
}


/// Round up to an even number of pitches, so half of it is on the grid
int evenPitches( int aMils )
{
    int pitches = ( aMils + PIN_PITCH_MILS - 1 ) / PIN_PITCH_MILS;
    return ( pitches + pitches % 2 ) * PIN_PITCH_MILS;
}
} // namespace


wxArrayString SymbolWizardLayoutNames()
{
    wxArrayString names;
    names.Add( _( "Dual in-line" ) );
    names.Add( _( "Quad side" ) );
    names.Add( _( "Connector zig-zag" ) );
    names.Add( _( "Connector" ) );
    names.Add( _( "Single in-line" ) );
    names.Add( _( "Manual" ) );
    return names;
}


wxArrayString SymbolWizardSideNames()
{
    wxArrayString names;
    names.Add( _( "Left" ) );
    names.Add( _( "Right" ) );
    names.Add( _( "Top" ) );
    names.Add( _( "Bottom" ) );
    return names;
}


wxArrayString SymbolWizardColumns()
{
    wxArrayString columns;
    columns.Add( _( "Position" ) );
    columns.Add( _( "Group" ) );
    columns.Add( _( "Display Name" ) );
    columns.Add( _( "Designator" ) );
    columns.Add( _( "Electrical Type" ) );
    columns.Add( _( "Description" ) );
    columns.Add( _( "Side" ) );
    return columns;
}


SYMBOL_WIZARD_SIDE SymbolWizardSide( SYMBOL_WIZARD_LAYOUT aLayout, int aIndex, int aCount )
{
    switch( aLayout )
    {
    case SYMBOL_WIZARD_LAYOUT::DUAL_IN_LINE:
        return aIndex < ( aCount + 1 ) / 2 ? SYMBOL_WIZARD_SIDE::LEFT : SYMBOL_WIZARD_SIDE::RIGHT;

    case SYMBOL_WIZARD_LAYOUT::QUAD_SIDE:
    {
        // Counterclockwise from the top left, as an IC's pins are numbered; the first sides take the remainder
        static const SYMBOL_WIZARD_SIDE order[] = { SYMBOL_WIZARD_SIDE::LEFT, SYMBOL_WIZARD_SIDE::BOTTOM,
                                                    SYMBOL_WIZARD_SIDE::RIGHT, SYMBOL_WIZARD_SIDE::TOP };
        int                             first = 0;

        for( int side = 0; side < 4; ++side )
        {
            int count = aCount / 4 + ( side < aCount % 4 ? 1 : 0 );

            if( aIndex < first + count )
                return order[side];

            first += count;
        }

        return SYMBOL_WIZARD_SIDE::TOP;
    }

    case SYMBOL_WIZARD_LAYOUT::CONNECTOR_ZIG_ZAG:
        return aIndex % 2 == 0 ? SYMBOL_WIZARD_SIDE::LEFT : SYMBOL_WIZARD_SIDE::RIGHT;

    case SYMBOL_WIZARD_LAYOUT::SINGLE_IN_LINE: return SYMBOL_WIZARD_SIDE::BOTTOM;

    case SYMBOL_WIZARD_LAYOUT::CONNECTOR:
    case SYMBOL_WIZARD_LAYOUT::MANUAL: return SYMBOL_WIZARD_SIDE::LEFT;
    }

    return SYMBOL_WIZARD_SIDE::LEFT;
}


void ApplySymbolWizardLayout( std::vector<SYMBOL_WIZARD_PIN>& aPins, SYMBOL_WIZARD_LAYOUT aLayout )
{
    if( aLayout == SYMBOL_WIZARD_LAYOUT::MANUAL )
        return;

    int count = static_cast<int>( aPins.size() );

    for( int ii = 0; ii < count; ++ii )
        aPins[ii].m_side = SymbolWizardSide( aLayout, ii, count );
}


void SetSymbolWizardPinCount( std::vector<SYMBOL_WIZARD_PIN>& aPins, int aCount, SYMBOL_WIZARD_LAYOUT aLayout )
{
    aCount = std::max( 0, aCount );

    while( static_cast<int>( aPins.size() ) > aCount )
        aPins.pop_back();

    while( static_cast<int>( aPins.size() ) < aCount )
    {
        // Numbered on from the last pin when it has a number, else by its place
        long last = 0;

        if( !aPins.empty() && !aPins.back().m_designator.ToLong( &last ) )
            last = static_cast<long>( aPins.size() );

        SYMBOL_WIZARD_PIN pin;
        pin.m_designator = wxString::Format( wxS( "%ld" ), aPins.empty() ? 1L : last + 1 );
        pin.m_side = SymbolWizardSide( aLayout, static_cast<int>( aPins.size() ), aCount );
        aPins.push_back( pin );
    }

    ApplySymbolWizardLayout( aPins, aLayout );
}


int SmartPasteSymbolWizardPins( std::vector<SYMBOL_WIZARD_PIN>& aPins, const wxString& aText, bool& aIsSideGiven )
{
    aIsSideGiven = false;

    std::vector<wxArrayString> rows;
    wxString                   text = aText;
    text.Replace( wxS( "\r\n" ), wxS( "\n" ) );
    text.Replace( wxS( "\r" ), wxS( "\n" ) );

    for( const wxString& line : wxSplit( text, '\n', '\0' ) )
    {
        if( !line.Strip( wxString::both ).IsEmpty() )
            rows.push_back( wxSplit( line, '\t', '\0' ) );
    }

    if( rows.empty() )
        return 0;

    // A first row of column names says which column is which; without one, the grid's after Position
    std::vector<int> columns;
    wxArrayString    names = SymbolWizardColumns();
    bool             isHeader = true;

    for( const wxString& cell : rows.front() )
    {
        int column = names.Index( cell.Strip( wxString::both ), false );
        isHeader = isHeader && column != wxNOT_FOUND;
        columns.push_back( column );
    }

    if( isHeader )
    {
        rows.erase( rows.begin() );
    }
    else
    {
        columns.clear();

        for( int column = COLUMN_GROUP; column < COLUMN_COUNT; ++column )
            columns.push_back( column );
    }

    if( rows.empty() )
        return 0;

    std::vector<SYMBOL_WIZARD_PIN> pins;

    for( const wxArrayString& row : rows )
    {
        SYMBOL_WIZARD_PIN pin;
        pin.m_designator = wxString::Format( wxS( "%zu" ), pins.size() + 1 );

        for( size_t ii = 0; ii < row.size() && ii < columns.size(); ++ii )
        {
            wxString cell = row[ii].Strip( wxString::both );

            switch( columns[ii] )
            {
            case COLUMN_GROUP: pin.m_group = cell; break;
            case COLUMN_DISPLAY_NAME: pin.m_displayName = cell; break;
            case COLUMN_DESIGNATOR:
                if( !cell.IsEmpty() )
                    pin.m_designator = cell;

                break;
            case COLUMN_TYPE:
                if( std::optional<ELECTRICAL_PINTYPE> type = pinType( cell ) )
                    pin.m_type = *type;

                break;
            case COLUMN_DESCRIPTION: pin.m_description = cell; break;
            case COLUMN_SIDE:
                if( std::optional<SYMBOL_WIZARD_SIDE> side = pinSide( cell ) )
                {
                    pin.m_side = *side;
                    aIsSideGiven = true;
                }

                break;
            default: break; // Position is the row's place
            }
        }

        pins.push_back( pin );
    }

    aPins = std::move( pins );
    return static_cast<int>( aPins.size() );
}


std::vector<std::unique_ptr<SCH_ITEM>> BuildSymbolWizardItems( const std::vector<SYMBOL_WIZARD_PIN>& aPins,
                                                               SYMBOL_WIZARD_LAYOUT aLayout, LIB_SYMBOL* aParent,
                                                               int aUnit, int aBodyStyle )
{
    std::vector<std::unique_ptr<SCH_ITEM>> items;

    // The pins of each side, in the order they go round the body
    std::map<SYMBOL_WIZARD_SIDE, std::vector<const SYMBOL_WIZARD_PIN*>> sides;

    for( const SYMBOL_WIZARD_PIN& pin : aPins )
        sides[pin.m_side].push_back( &pin );

    int left = static_cast<int>( sides[SYMBOL_WIZARD_SIDE::LEFT].size() );
    int right = static_cast<int>( sides[SYMBOL_WIZARD_SIDE::RIGHT].size() );
    int top = static_cast<int>( sides[SYMBOL_WIZARD_SIDE::TOP].size() );
    int bottom = static_cast<int>( sides[SYMBOL_WIZARD_SIDE::BOTTOM].size() );

    int height = evenPitches( ( std::max( left, right ) + 1 ) * PIN_PITCH_MILS );
    int width = evenPitches( std::max( MINIMUM_WIDTH_MILS, ( std::max( top, bottom ) + 1 ) * PIN_PITCH_MILS ) );
    int halfWidth = width / 2;
    int halfHeight = height / 2;

    // An IC's pins go round counterclockwise: up the right and right to left along the top. A zig-zag connector's
    // two columns, and a layout given by hand, read down and left to right.
    bool isRoundTheBody = aLayout == SYMBOL_WIZARD_LAYOUT::DUAL_IN_LINE || aLayout == SYMBOL_WIZARD_LAYOUT::QUAD_SIDE;

    auto addPin = [&]( const SYMBOL_WIZARD_PIN& aPin, int aXMils, int aYMils, PIN_ORIENTATION aOrientation )
    {
        auto pin = std::make_unique<SCH_PIN>( aParent, aPin.m_displayName, aPin.m_designator, aOrientation, aPin.m_type,
                                              mils( PIN_LENGTH_MILS ), mils( PIN_TEXT_MILS ), mils( PIN_TEXT_MILS ),
                                              aBodyStyle, VECTOR2I( mils( aXMils ), mils( aYMils ) ), aUnit );
        items.push_back( std::move( pin ) );
    };

    // Symbol coordinates run down the screen
    for( int ii = 0; ii < left; ++ii )
    {
        addPin( *sides[SYMBOL_WIZARD_SIDE::LEFT][ii], -halfWidth - PIN_LENGTH_MILS,
                -halfHeight + PIN_PITCH_MILS * ( ii + 1 ), PIN_ORIENTATION::PIN_RIGHT );
    }

    for( int ii = 0; ii < bottom; ++ii )
    {
        addPin( *sides[SYMBOL_WIZARD_SIDE::BOTTOM][ii], -halfWidth + PIN_PITCH_MILS * ( ii + 1 ),
                halfHeight + PIN_LENGTH_MILS, PIN_ORIENTATION::PIN_UP );
    }

    for( int ii = 0; ii < right; ++ii )
    {
        // Up the right in the slots the left uses, so pin 1 faces the last
        int y = isRoundTheBody ? -halfHeight + PIN_PITCH_MILS * ( right - ii )
                               : -halfHeight + PIN_PITCH_MILS * ( ii + 1 );
        addPin( *sides[SYMBOL_WIZARD_SIDE::RIGHT][ii], halfWidth + PIN_LENGTH_MILS, y, PIN_ORIENTATION::PIN_LEFT );
    }

    for( int ii = 0; ii < top; ++ii )
    {
        int x = isRoundTheBody ? -halfWidth + PIN_PITCH_MILS * ( top - ii ) : -halfWidth + PIN_PITCH_MILS * ( ii + 1 );
        addPin( *sides[SYMBOL_WIZARD_SIDE::TOP][ii], x, -halfHeight - PIN_LENGTH_MILS, PIN_ORIENTATION::PIN_DOWN );
    }

    auto body = std::make_unique<SCH_SHAPE>( SHAPE_T::RECTANGLE, LAYER_DEVICE, 0, FILL_T::FILLED_WITH_BG_BODYCOLOR );
    body->SetParent( aParent );
    body->SetStart( VECTOR2I( mils( -halfWidth ), mils( -halfHeight ) ) );
    body->SetEnd( VECTOR2I( mils( halfWidth ), mils( halfHeight ) ) );
    body->SetUnit( aUnit );
    body->SetBodyStyle( aBodyStyle );
    items.push_back( std::move( body ) );

    return items;
}


std::unique_ptr<LIB_SYMBOL> BuildSymbolWizardSymbol( const wxString& aName, const std::vector<SYMBOL_WIZARD_PIN>& aPins,
                                                     SYMBOL_WIZARD_LAYOUT aLayout )
{
    auto symbol = std::make_unique<LIB_SYMBOL>( aName );
    symbol->GetReferenceField().SetText( wxS( "U" ) );

    for( std::unique_ptr<SCH_ITEM>& item : BuildSymbolWizardItems( aPins, aLayout, symbol.get(), 0, 0 ) )
        symbol->AddDrawItem( item.release() );

    return symbol;
}


wxString SymbolWizardNewSymbolName( const std::function<bool( const wxString& aName )>& aIsInUse )
{
    for( int number = 1;; ++number )
    {
        wxString name = wxString::Format( wxS( "Component_%d" ), number );

        if( !aIsInUse( name ) )
            return name;
    }
}
