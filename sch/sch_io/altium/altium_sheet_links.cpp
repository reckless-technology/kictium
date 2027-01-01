/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2026 KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
 * later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program. If not, see
 * <https://www.gnu.org/licenses/>.
 */

#include "altium_sheet_links.h"
#include "altium_sheet_nets.h"

#include <sch_connection.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <string_utils.h>

#include <algorithm>
#include <map>
#include <optional>
#include <set>


static const int STEP = schIUScale.MilsToIU( 100 );


/// The room a text takes along its line, on the 100 mil grid
static int lengthOf( const wxString& aText )
{
    return STEP * ( static_cast<int>( aText.length() ) * 6 / 10 + 2 );
}


/// True where nothing of the drawing is in \a aArea, \a aBut apart
static bool isFree( const SCH_SCREEN& aScreen, const BOX2I& aArea, const SCH_ITEM* aBut )
{
    for( const SCH_ITEM* item : aScreen.Items() )
    {
        if( item == aBut )
            continue;

        if( item->Type() == SCH_LINE_T )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( aArea.Intersects(
                        BOX2I( line->GetStartPoint(), line->GetEndPoint() - line->GetStartPoint() ).Normalize() ) )
            {
                return false;
            }
        }
        else if( aArea.Intersects( item->GetBoundingBox() ) )
        {
            return false;
        }
    }

    return true;
}


/// A free place on the page for \a aSize, clear of the border and of the title block; none where the page is full
static std::optional<VECTOR2I> findRoom( const SCH_SCREEN& aScreen, const VECTOR2I& aSize )
{
    const VECTOR2D page = aScreen.GetPageSettings().GetSizeIU( schIUScale.IU_PER_MILS );
    const int      margin = 5 * STEP;
    const VECTOR2I titleBlock( static_cast<int>( page.x ) - 45 * STEP, static_cast<int>( page.y ) - 16 * STEP );

    // from the bottom up, where a drawing tends to leave room
    for( int y = ( static_cast<int>( page.y ) - margin - aSize.y ) / STEP * STEP; y >= margin; y -= 2 * STEP )
    {
        for( int x = margin; x + aSize.x <= static_cast<int>( page.x ) - margin; x += 2 * STEP )
        {
            if( x + aSize.x > titleBlock.x && y + aSize.y > titleBlock.y )
                continue;

            BOX2I area( VECTOR2I( x, y ), aSize );
            area.Inflate( STEP / 2 );

            if( isFree( aScreen, area, nullptr ) )
                return VECTOR2I( x, y );
        }
    }

    return std::nullopt;
}


/**
 * Which points of a sheet are on a net that a port is on, as the drawing says it: wires that touch, and the names a
 * sheet joins by.
 */
class SHEET_NETS
{
public:
    SHEET_NETS( const SCH_SCREEN& aScreen, const SCH_SHEET_PATH& aPath ) :
            m_pieces( aScreen, false )
    {
        std::map<wxString, int> pieceOfName;

        auto named = [&]( const wxString& aName, int aPiece )
        {
            auto [found, isFirst] = pieceOfName.emplace( aName, aPiece );

            if( !isFirst )
                m_joined[find( aPiece )] = find( found->second );
        };

        std::vector<int> ports;

        for( const SCH_ITEM* item : m_pieces.Names() )
        {
            if( item->Type() == SCH_SHEET_PIN_T )
                continue;

            const int piece = m_pieces.PieceOf( item );
            named( static_cast<const SCH_LABEL_BASE*>( item )->GetText(), piece );

            if( item->Type() != SCH_LABEL_T )
                ports.push_back( piece );
        }

        for( const SCH_ITEM* item : aScreen.Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

            if( !symbol->IsPower() )
                continue;

            for( const SCH_PIN* pin : symbol->GetPins( &aPath ) )
            {
                if( const int piece = m_pieces.PieceAt( pin->GetPosition() ); piece >= 0 )
                    named( symbol->GetField( FIELD_T::VALUE )->GetText(), piece );
            }
        }

        for( int piece : ports )
            m_ported.insert( find( piece ) );
    }

    bool IsPortedAt( const VECTOR2I& aPoint ) const
    {
        const int piece = m_pieces.PieceAt( aPoint );
        return piece >= 0 && m_ported.count( find( piece ) );
    }

private:
    int find( int aPiece ) const
    {
        for( auto found = m_joined.find( aPiece ); found != m_joined.end() && found->second != aPiece;
             found = m_joined.find( aPiece ) )
        {
            aPiece = found->second;
        }

        return aPiece;
    }

    ALTIUM_SHEET_PIECES m_pieces;
    std::map<int, int>  m_joined;
    std::set<int>       m_ported;
};


void ALTIUM_SHEET_LINKS::add( SCH_SCREEN* aScreen, SCH_ITEM* aItem )
{
    aScreen->Append( aItem );
    m_items.emplace_back( aScreen, aItem );
}


ALTIUM_SHEET_LINKS::~ALTIUM_SHEET_LINKS()
{
    for( const auto& [screen, item] : m_items )
    {
        screen->Remove( item );
        delete item;
    }

    // the sheet deletes its pin
    for( const auto& [sheet, pin] : m_pins )
        sheet->RemovePin( static_cast<SCH_SHEET_PIN*>( pin ) );
}


ALTIUM_SHEET_LINKS::ALTIUM_SHEET_LINKS( const SCH_SHEET_LIST& aHierarchy )
{
    // where each name is: by a global label, and by a power object, of which those that a port makes local
    struct NAME
    {
        std::set<size_t>  m_labels;
        std::set<size_t>  m_power;
        std::set<size_t>  m_local;
        const SCH_SYMBOL* m_powerSymbol = nullptr;
    };

    std::map<wxString, NAME> names;

    for( size_t ii = 0; ii < aHierarchy.size(); ii++ )
    {
        const SCH_SHEET_PATH& path = aHierarchy[ii];
        const SCH_SCREEN*     screen = path.LastScreen();
        const SHEET_NETS      nets( *screen, path );

        for( const SCH_ITEM* item : screen->Items().OfType( SCH_GLOBAL_LABEL_T ) )
            names[static_cast<const SCH_GLOBALLABEL*>( item )->GetText()].m_labels.insert( ii );

        for( const SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

            for( const SCH_PIN* pin : symbol->GetPins( &path ) )
            {
                if( !pin->IsGlobalPower() )
                    continue;

                const wxString text =
                        symbol->IsPower() ? symbol->GetField( FIELD_T::VALUE )->GetText() : pin->GetShownName();
                NAME& name = names[text];
                name.m_power.insert( ii );

                if( symbol->IsPower() )
                    name.m_powerSymbol = symbol;

                if( nets.IsPortedAt( pin->GetPosition() ) )
                    name.m_local.insert( ii );
            }
        }
    }

    std::set<std::pair<SCH_SHEET*, wxString>>  entries; // on a sheet symbol
    std::set<std::pair<SCH_SCREEN*, wxString>> ports;
    std::map<wxString, const SCH_SYMBOL*>      rootPower;

    for( const auto& [text, name] : names )
    {
        std::set<size_t> linked = name.m_labels;
        linked.insert( name.m_local.begin(), name.m_local.end() );

        std::set<size_t> all = name.m_labels;
        all.insert( name.m_power.begin(), name.m_power.end() );

        if( linked.empty() || all.size() < 2 )
            continue;

        // power objects which no port makes local are joined by name, and one at the top joins them to the entries
        const bool isPowerElsewhere = name.m_power.size() > name.m_local.size()
                                      && std::any_of( name.m_power.begin(), name.m_power.end(),
                                                      [&]( size_t aPath )
                                                      {
                                                          return !linked.count( aPath );
                                                      } );
        const bool isToRoot = !name.m_power.empty();

        // how far down the paths are the same for all of them
        const SCH_SHEET_PATH& first = aHierarchy[*linked.begin()];
        size_t                common = first.size();

        for( size_t index : linked )
        {
            const SCH_SHEET_PATH& path = aHierarchy[index];
            size_t                same = 0;

            while( same < std::min( common, path.size() ) && path.at( same ) == first.at( same ) )
                same++;

            common = same;
        }

        if( isToRoot )
            common = std::min<size_t>( common, 1 );

        if( common == 0 )
        {
            m_notKept.push_back( wxString::Format( wxS( "global net %s (on several top sheets: Altium does not join "
                                                        "them)" ),
                                                   UnescapeString( text ) ) );
            continue;
        }

        if( SCH_CONNECTION::IsBusLabel( text ) && text.Contains( wxS( "{" ) ) )
        {
            m_notKept.push_back( wxString::Format( wxS( "global group bus %s (Altium does not join it across "
                                                        "sheets)" ),
                                                   UnescapeString( text ) ) );
            continue;
        }

        for( size_t index : linked )
        {
            SCH_SHEET_PATH path = aHierarchy[index];

            while( path.size() > common )
            {
                SCH_SHEET*  sheet = path.Last();
                SCH_SCREEN* child = path.LastScreen();
                ports.emplace( child, text );
                path.pop_back();
                entries.emplace( sheet, text );
            }
        }

        // the top sheet needs one only where it has none that joins by name already
        if( ( isPowerElsewhere || ( isToRoot && name.m_powerSymbol ) )
            && !( name.m_power.count( 0 ) && !name.m_local.count( 0 ) ) )
        {
            rootPower[text] = name.m_powerSymbol;
        }
    }

    const auto line = [&]( SCH_SCREEN* aScreen, const VECTOR2I& aStart, const VECTOR2I& aEnd, bool aIsBus )
    {
        SCH_LINE* wire = new SCH_LINE( aStart, aIsBus ? LAYER_BUS : LAYER_WIRE );
        wire->SetEndPoint( aEnd );
        add( aScreen, wire );
    };

    const auto label = [&]( SCH_SCREEN* aScreen, const VECTOR2I& aAt, const wxString& aText )
    {
        SCH_LABEL* netLabel = new SCH_LABEL( aAt, aText );
        netLabel->SetSpinStyle( SPIN_STYLE::RIGHT );
        add( aScreen, netLabel );
    };

    // the screen each sheet symbol is drawn on
    std::map<SCH_SHEET*, SCH_SCREEN*> drawnOn;
    std::map<SCH_SCREEN*, size_t>     pathOf;

    for( size_t ii = 0; ii < aHierarchy.size(); ii++ )
    {
        SCH_SCREEN* screen = aHierarchy[ii].LastScreen();
        pathOf.try_emplace( screen, ii );

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
            drawnOn[static_cast<SCH_SHEET*>( item )] = screen;
    }

    // in an order that is the design's, not that of addresses in memory
    const auto ordered = [&]( const auto& aSet, const auto& aKey )
    {
        std::vector sorted( aSet.begin(), aSet.end() );
        std::sort( sorted.begin(), sorted.end(),
                   [&]( const auto& aFirst, const auto& aSecond )
                   {
                       return std::make_pair( aKey( aFirst.first ), aFirst.second )
                              < std::make_pair( aKey( aSecond.first ), aSecond.second );
                   } );
        return sorted;
    };

    const auto sheetKey = []( const SCH_SHEET* aSheet )
    {
        return aSheet->m_Uuid.AsString();
    };

    const auto screenKey = [&]( SCH_SCREEN* aScreen )
    {
        return pathOf.at( aScreen );
    };

    for( const auto& [sheet, text] : ordered( entries, sheetKey ) )
    {
        SCH_SCREEN* screen = drawnOn.at( sheet );

        if( sheet->HasPin( text ) )
        {
            m_notKept.push_back( wxString::Format( wxS( "global net %s (the sheet %s has an entry of that name "
                                                        "already)" ),
                                                   UnescapeString( text ), sheet->GetName() ) );
            continue;
        }

        const bool isBus = SCH_CONNECTION::IsBusLabel( text );
        const int  length = lengthOf( UnescapeString( text ) );
        bool       isPlaced = false;

        for( SHEET_SIDE side : { SHEET_SIDE::LEFT, SHEET_SIDE::RIGHT } )
        {
            const bool isLeft = side == SHEET_SIDE::LEFT;
            const int  x = sheet->GetPosition().x + ( isLeft ? 0 : sheet->GetSize().x );
            const int  way = isLeft ? -1 : 1;

            for( int down = STEP; !isPlaced && down <= sheet->GetSize().y - STEP; down += STEP )
            {
                const VECTOR2I at( x, sheet->GetPosition().y + down );
                const VECTOR2I end( x + way * length, at.y );

                if( std::any_of( sheet->GetPins().begin(), sheet->GetPins().end(),
                                 [&]( const SCH_SHEET_PIN* aPin )
                                 {
                                     return aPin->GetSide() == side && std::abs( aPin->GetPosition().y - at.y ) < STEP;
                                 } ) )
                {
                    continue;
                }

                // the wire and the label above it, clear of the symbol's own edge
                BOX2I area( VECTOR2I( std::min( at.x, end.x ), at.y - STEP * 8 / 10 ), VECTOR2I( length, STEP ) );
                area.Inflate( -schIUScale.MilsToIU( 10 ) );

                if( !isFree( *screen, area, sheet ) )
                    continue;

                SCH_SHEET_PIN* pin = new SCH_SHEET_PIN( sheet, at, text );
                pin->SetSide( side );
                pin->SetPosition( at );
                sheet->AddPin( pin );
                m_pins.emplace_back( sheet, pin );

                line( screen, at, end, isBus );
                label( screen, isLeft ? end : at + VECTOR2I( STEP, 0 ), text );
                isPlaced = true;
            }

            if( isPlaced )
                break;
        }

        if( !isPlaced )
        {
            m_notKept.push_back( wxString::Format( wxS( "global net %s (no room for an entry on the sheet symbol "
                                                        "%s: Altium does not join it there)" ),
                                                   UnescapeString( text ), sheet->GetName() ) );
        }
    }

    for( const auto& [screen, text] : ordered( ports, screenKey ) )
    {
        // a label of the sheet that is written as a port is the port
        bool isThere = false;

        for( KICAD_T type : { SCH_HIER_LABEL_T, SCH_GLOBAL_LABEL_T } )
        {
            for( const SCH_ITEM* item : screen->Items().OfType( type ) )
                isThere = isThere || static_cast<const SCH_LABEL_BASE*>( item )->GetText() == text;
        }

        if( isThere )
            continue;

        const int                     length = lengthOf( UnescapeString( text ) );
        const std::optional<VECTOR2I> room = findRoom( *screen, VECTOR2I( 2 * length, STEP ) );

        if( !room )
        {
            m_notKept.push_back( wxString::Format( wxS( "global net %s (no room for a port on the sheet %s)" ),
                                                   UnescapeString( text ), screen->GetFileName() ) );
            continue;
        }

        const VECTOR2I start( room->x, room->y + STEP );
        const VECTOR2I end( start.x + length, start.y );

        line( screen, start, end, SCH_CONNECTION::IsBusLabel( text ) );
        label( screen, start, text );

        SCH_HIERLABEL* port = new SCH_HIERLABEL( end, text );
        port->SetSpinStyle( SPIN_STYLE::RIGHT );
        add( screen, port );
    }

    for( const auto& [text, symbol] : rootPower )
    {
        SCH_SCREEN* root = aHierarchy[0].LastScreen();
        const int   length = lengthOf( UnescapeString( text ) );

        const std::optional<VECTOR2I> room = findRoom( *root, VECTOR2I( 2 * length, 4 * STEP ) );

        if( !room || !symbol )
        {
            m_notKept.push_back( wxString::Format( wxS( "power net %s (its power objects are not all joined in "
                                                        "Altium)" ),
                                                   UnescapeString( text ) ) );
            continue;
        }

        const VECTOR2I start( room->x, room->y + 2 * STEP );
        const VECTOR2I end( start.x + length, start.y );

        line( root, start, end, false );
        label( root, start, text );

        SCH_SYMBOL* copy = new SCH_SYMBOL( *symbol );
        copy->SetPosition( end );
        add( root, copy );
    }
}
