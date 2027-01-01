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

#include <connectivity/conn_facade.h>
#include <project/net_settings.h>
#include <schematic.h>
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
#include <trigo.h>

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


/// True where a wire, a bus or a connection point of the drawing touches the segment, its ends included, \a aBut apart
static bool isTouched( const ALTIUM_DRAWING& aDrawing, const VECTOR2I& aStart, const VECTOR2I& aEnd,
                       const SCH_ITEM* aBut )
{
    const auto isOnSegment = [&]( const VECTOR2I& aPoint )
    {
        return IsPointOnSegment( aStart, aEnd, aPoint );
    };

    for( SCH_ITEM* item : aDrawing.Items() )
    {
        if( item == aBut )
            continue;

        if( item->Type() == SCH_LINE_T )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( isOnSegment( line->GetStartPoint() ) || isOnSegment( line->GetEndPoint() )
                || IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), aStart )
                || IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), aEnd ) )
            {
                return true;
            }

            continue;
        }

        std::vector<VECTOR2I> points = item->GetConnectionPoints();

        if( item->Type() == SCH_SHEET_T )
        {
            for( const SCH_SHEET_PIN* pin : static_cast<const SCH_SHEET*>( item )->GetPins() )
                points.push_back( pin->GetPosition() );
        }

        if( std::any_of( points.begin(), points.end(), isOnSegment ) )
            return true;
    }

    return false;
}


/// True where nothing of the drawing is in \a aArea, \a aBut apart
static bool isFree( const ALTIUM_DRAWING& aDrawing, const BOX2I& aArea, const SCH_ITEM* aBut )
{
    for( const SCH_ITEM* item : aDrawing.Items() )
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
static std::optional<VECTOR2I> findRoom( const ALTIUM_DRAWING& aDrawing, const VECTOR2I& aSize )
{
    const VECTOR2D page = aDrawing.Screen().GetPageSettings().GetSizeIU( schIUScale.IU_PER_MILS );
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

            if( isFree( aDrawing, area, nullptr ) )
                return VECTOR2I( x, y );
        }
    }

    return std::nullopt;
}


/**
 * The nets of a sheet as its drawing says them: wires or buses that touch, and the names the sheet joins by, which are
 * apart for a name of the sheet's own (a local or hierarchical label) and a name of the whole design (a global label or
 * a power object).
 */
class SHEET_NETS
{
public:
    SHEET_NETS( const SCH_SCREEN& aScreen, const SCH_SHEET_PATH& aPath, bool aIsBus ) :
            m_pieces( aScreen, aIsBus )
    {
        for( const SCH_ITEM* item : m_pieces.Names() )
        {
            if( item->Type() == SCH_SHEET_PIN_T )
                continue;

            const int             piece = m_pieces.PieceOf( item );
            const SCH_LABEL_BASE* label = static_cast<const SCH_LABEL_BASE*>( item );
            named( item->Type() == SCH_GLOBAL_LABEL_T, label->GetText(), piece );

            if( item->Type() != SCH_LABEL_T )
                m_ports.push_back( piece );
        }

        if( aIsBus )
            return;

        for( const SCH_ITEM* item : aScreen.Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

            for( const SCH_PIN* pin : symbol->GetPins( &aPath ) )
            {
                if( !pin->IsGlobalPower() )
                    continue;

                if( const int piece = m_pieces.PieceAt( pin->GetPosition() ); piece >= 0 )
                {
                    named( true,
                           symbol->IsPower() ? symbol->GetField( FIELD_T::VALUE )->GetText() : pin->GetShownName(),
                           piece );
                }
            }
        }
    }

    bool IsPortedAt( const VECTOR2I& aPoint ) const
    {
        const int piece = m_pieces.PieceAt( aPoint );

        return piece >= 0
               && std::any_of( m_ports.begin(), m_ports.end(),
                               [&]( int aPort )
                               {
                                   return find( aPort ) == find( piece );
                               } );
    }

    /// True where the net at a point is the one the design's name \a aName names
    bool IsOfGlobalNameAt( const VECTOR2I& aPoint, const wxString& aName ) const
    {
        const int piece = m_pieces.PieceAt( aPoint );
        auto      found = m_pieceOfName.find( { true, aName } );

        return piece >= 0 && found != m_pieceOfName.end() && find( found->second ) == find( piece );
    }

private:
    void named( bool aIsGlobal, const wxString& aName, int aPiece )
    {
        auto [found, isFirst] = m_pieceOfName.emplace( std::make_pair( aIsGlobal, aName ), aPiece );

        if( !isFirst && find( aPiece ) != find( found->second ) )
            m_joined[find( aPiece )] = find( found->second );
    }

    int find( int aPiece ) const
    {
        for( auto found = m_joined.find( aPiece ); found != m_joined.end() && found->second != aPiece;
             found = m_joined.find( aPiece ) )
        {
            aPiece = found->second;
        }

        return aPiece;
    }

    ALTIUM_SHEET_PIECES                      m_pieces;
    std::map<std::pair<bool, wxString>, int> m_pieceOfName;
    std::map<int, int>                       m_joined;
    std::vector<int>                         m_ports;
};


/**
 * True where the sheet has a local or hierarchical label of a net that is not the one of the whole design's name: a
 * stub of that name, or of a bus that holds it, has net labels which Altium joins to the label by name alone.
 */
static bool hasOtherNetOfName( const SCHEMATIC& aSchematic, const SCH_SHEET_PATH& aPath, const wxString& aName )
{
    std::vector<wxString> names; // of the nets a stub of the name carries

    if( !NET_SETTINGS::ParseBusVector( aName, nullptr, &names ) )
        names = { aName };

    for( KICAD_T type : { SCH_LABEL_T, SCH_HIER_LABEL_T } )
    {
        for( const SCH_ITEM* item : aPath.LastScreen()->Items().OfType( type ) )
        {
            const SCH_LABEL_BASE* label = static_cast<const SCH_LABEL_BASE*>( item );
            const auto            connection = aSchematic.Connectivity().Connection( label->m_Uuid, aPath.Path() );

            if( !connection )
                continue;

            // each name the label gives the sheet, and the net's name, which is the same for the whole design's
            std::vector<std::pair<wxString, wxString>> nets;

            if( connection->IsBus() )
            {
                for( const SCH_CONNECTIVITY::NET_VIEW& member : connection->Members().leaves )
                    nets.emplace_back( member.Name( true ), member.Name() );
            }
            else
            {
                nets.emplace_back( label->GetText(), connection->Name() );
            }

            for( const auto& [own, net] : nets )
            {
                if( own != net && alg::contains( names, own ) )
                    return true;
            }
        }
    }

    return false;
}


void ALTIUM_SHEET_LINKS::add( const SCH_SCREEN& aScreen, std::unique_ptr<SCH_ITEM> aItem )
{
    m_added[&aScreen].push_back( m_items.emplace_back( std::move( aItem ) ).get() );
}


ALTIUM_SHEET_LINKS::~ALTIUM_SHEET_LINKS() = default;


std::vector<SCH_ITEM*> ALTIUM_SHEET_LINKS::AddedTo( const SCH_SCREEN& aScreen ) const
{
    auto found = m_added.find( &aScreen );
    return found == m_added.end() ? std::vector<SCH_ITEM*>() : found->second;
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
        const SHEET_NETS      nets( *screen, path, false );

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
                SCH_SHEET* sheet = path.Last();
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

    const auto drawing = [&]( const SCH_SCREEN* aScreen )
    {
        return ALTIUM_DRAWING( *aScreen, AddedTo( *aScreen ) );
    };

    const auto line = [&]( SCH_SCREEN* aScreen, const VECTOR2I& aStart, const VECTOR2I& aEnd, bool aIsBus )
    {
        auto wire = std::make_unique<SCH_LINE>( aStart, aIsBus ? LAYER_BUS : LAYER_WIRE );
        wire->SetEndPoint( aEnd );
        wire->SetParent( aScreen );
        add( *aScreen, std::move( wire ) );
    };

    const auto label = [&]( SCH_SCREEN* aScreen, const VECTOR2I& aAt, const wxString& aText )
    {
        auto netLabel = std::make_unique<SCH_LABEL>( aAt, aText );
        netLabel->SetSpinStyle( SPIN_STYLE::RIGHT );
        netLabel->SetParent( aScreen );
        add( *aScreen, std::move( netLabel ) );
    };

    // A stub's net labels join in Altium whatever net label of their names the sheet has: a sheet that has one on
    // another net gets no stub
    std::map<std::pair<const SCH_SCREEN*, wxString>, bool> refused;

    const auto isRefused = [&]( SCH_SCREEN* aScreen, const wxString& aText )
    {
        auto [found, isFirst] = refused.emplace( std::make_pair( aScreen, aText ), false );

        if( isFirst )
        {
            if( hasOtherNetOfName( *aScreen->Schematic(), aHierarchy[pathOf.at( aScreen )], aText ) )
            {
                found->second = true;
                m_notKept.push_back( wxString::Format( wxS( "global net %s (not joined on the sheet %s, which has a "
                                                            "label of that name on another net)" ),
                                                       UnescapeString( aText ), aScreen->GetFileName() ) );
            }
        }

        return found->second;
    };

    // true where the entry a sheet symbol has is wired to the net of the name
    const auto isWired = [&]( SCH_SCREEN* aScreen, const SCH_SHEET& aSheet, const wxString& aText )
    {
        const SHEET_NETS nets( *aScreen, aHierarchy[pathOf.at( aScreen )], SCH_CONNECTION::IsBusLabel( aText ) );

        return std::any_of( aSheet.GetPins().begin(), aSheet.GetPins().end(),
                            [&]( const SCH_SHEET_PIN* aPin )
                            {
                                return aPin->GetText() == aText && nets.IsOfGlobalNameAt( aPin->GetPosition(), aText );
                            } );
    };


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

        SCH_SCREEN* child = sheet->GetScreen();

        if( sheet->HasPin( text ) )
        {
            if( isWired( screen, *sheet, text ) )
            {
                ports.emplace( child, text );
            }
            else
            {
                m_notKept.push_back( wxString::Format( wxS( "global net %s (the sheet %s has an entry of that name on "
                                                            "another net)" ),
                                                       UnescapeString( text ), sheet->GetName() ) );
            }

            continue;
        }

        if( isRefused( screen, text ) || isRefused( child, text ) )
            continue;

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
                const VECTOR2I                    at( x, sheet->GetPosition().y + down );
                const VECTOR2I                    end( x + way * length, at.y );
                const ALTIUM_DRAWING              sheetDrawing = drawing( screen );
                const std::vector<SCH_SHEET_PIN*> pins = sheetDrawing.PinsOf( *sheet );

                if( std::any_of( pins.begin(), pins.end(),
                                 [&]( const SCH_SHEET_PIN* aPin )
                                 {
                                     return aPin->GetSide() == side && std::abs( aPin->GetPosition().y - at.y ) < STEP;
                                 } ) )
                {
                    continue;
                }

                // the wire and the label above it, clear of the symbol's own edge; the wire's ends and all between
                // them are looked at exactly, as Altium joins an end to what it lies on
                BOX2I area( VECTOR2I( std::min( at.x, end.x ), at.y - STEP * 8 / 10 ), VECTOR2I( length, STEP ) );
                area.Inflate( -schIUScale.MilsToIU( 10 ) );

                if( !isFree( sheetDrawing, area, sheet ) || isTouched( sheetDrawing, at, end, sheet ) )
                    continue;

                auto pin = std::make_unique<SCH_SHEET_PIN>( sheet, at, text );
                pin->SetSide( side );
                pin->SetPosition( at );
                // of no direction: Altium reports ports and entries of one net that differ in it, or are all inputs
                pin->SetShape( LABEL_FLAG_SHAPE::L_UNSPECIFIED );
                add( *screen, std::move( pin ) );

                line( screen, at, end, isBus );
                label( screen, isLeft ? end : at + VECTOR2I( STEP, 0 ), text );
                ports.emplace( child, text );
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

        if( isThere || isRefused( screen, text ) )
            continue;

        const int                     length = lengthOf( UnescapeString( text ) );
        const std::optional<VECTOR2I> room = findRoom( drawing( screen ), VECTOR2I( 2 * length, STEP ) );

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

        auto port = std::make_unique<SCH_HIERLABEL>( end, text );
        port->SetSpinStyle( SPIN_STYLE::RIGHT );
        port->SetShape( LABEL_FLAG_SHAPE::L_UNSPECIFIED );
        port->SetParent( screen );
        add( *screen, std::move( port ) );
    }

    for( const auto& [text, symbol] : rootPower )
    {
        SCH_SCREEN* root = aHierarchy[0].LastScreen();
        const int   length = lengthOf( UnescapeString( text ) );

        const std::optional<VECTOR2I> room = findRoom( drawing( root ), VECTOR2I( 2 * length, 4 * STEP ) );

        if( isRefused( root, text ) )
            continue;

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

        auto copy = std::make_unique<SCH_SYMBOL>( *symbol );
        copy->SetParent( root );
        copy->SetPosition( end );
        add( *root, std::move( copy ) );
    }
}
