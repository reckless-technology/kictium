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

#include "altium_sheet_nets.h"

#include <algorithm>
#include <numeric>
#include <queue>
#include <set>

#include <base_units.h>
#include <page_info.h>
#include <project/net_settings.h>
#include <schematic.h>
#include <sch_bus_entry.h>
#include <sch_connection.h>
#include <sch_junction.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <bus_alias.h>
#include <connectivity/conn_bus.h>
#include <string_utils.h>
#include <trigo.h>
#include <wx/crt.h>
#include <wx/regex.h>


static const int GRID_STEP = schIUScale.MilsToIU( 50 );


std::vector<SCH_ITEM*> ALTIUM_DRAWING::Items() const
{
    std::vector<SCH_ITEM*> items;

    for( SCH_ITEM* item : m_screen.Items() )
    {
        if( !m_leftOut.count( item ) )
            items.push_back( item );
    }

    items.insert( items.end(), m_added.begin(), m_added.end() );
    return items;
}


std::vector<SCH_ITEM*> ALTIUM_DRAWING::OfType( KICAD_T aType ) const
{
    std::vector<SCH_ITEM*> items;

    for( SCH_ITEM* item : m_screen.Items().OfType( aType ) )
    {
        if( !m_leftOut.count( item ) )
            items.push_back( item );
    }

    for( SCH_ITEM* item : m_added )
    {
        if( item->Type() == aType )
            items.push_back( item );
    }

    return items;
}


std::vector<SCH_ITEM*> ALTIUM_DRAWING::Overlapping( const BOX2I& aBox ) const
{
    std::vector<SCH_ITEM*> items;

    for( SCH_ITEM* item : m_screen.Items().Overlapping( aBox ) )
    {
        if( !m_leftOut.count( item ) )
            items.push_back( item );
    }

    for( SCH_ITEM* item : m_added )
    {
        if( aBox.Intersects( item->GetBoundingBox() ) )
            items.push_back( item );
    }

    return items;
}


std::vector<SCH_SHEET_PIN*> ALTIUM_DRAWING::PinsOf( const SCH_SHEET& aSheet ) const
{
    std::vector<SCH_SHEET_PIN*> pins = aSheet.GetPins();

    for( SCH_ITEM* item : m_added )
    {
        if( item->Type() == SCH_SHEET_PIN_T && item->GetParent() == &aSheet )
            pins.push_back( static_cast<SCH_SHEET_PIN*>( item ) );
    }

    return pins;
}


ALTIUM_SHEET_PIECES::ALTIUM_SHEET_PIECES( const ALTIUM_DRAWING& aScreen, bool aIsBus )
{
    std::vector<VECTOR2I> junctions;

    for( const SCH_ITEM* item : aScreen.Items() )
    {
        switch( item->Type() )
        {
        case SCH_LINE_T:
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( aIsBus ? line->IsBus() : line->IsWire() )
                m_lines.push_back( line );

            break;
        }

        case SCH_JUNCTION_T: junctions.push_back( item->GetPosition() ); break;

        case SCH_LABEL_T:
        case SCH_GLOBAL_LABEL_T:
        case SCH_HIER_LABEL_T: m_names.push_back( item ); break;

        case SCH_SHEET_PIN_T: m_names.push_back( item ); break;

        case SCH_SHEET_T:
            for( const SCH_SHEET_PIN* pin : static_cast<const SCH_SHEET*>( item )->GetPins() )
                m_names.push_back( pin );

            break;

        default: break;
        }
    }

    for( const SCH_LINE* line : m_lines )
    {
        m_nodes[line] = static_cast<int>( m_parents.size() );
        m_parents.push_back( static_cast<int>( m_parents.size() ) );
    }

    auto isOn = []( const VECTOR2I& aPoint, const SCH_LINE* aLine )
    {
        return IsPointOnSegment( aLine->GetStartPoint(), aLine->GetEndPoint(), aPoint );
    };

    std::map<std::pair<int, int>, int> lineEnds;

    for( const SCH_LINE* line : m_lines )
    {
        for( const VECTOR2I& end : { line->GetStartPoint(), line->GetEndPoint() } )
        {
            auto [found, isFirst] = lineEnds.emplace( std::make_pair( end.x, end.y ), m_nodes[line] );

            if( !isFirst )
                join( found->second, m_nodes[line] );
        }
    }

    for( const VECTOR2I& junction : junctions )
    {
        int first = -1;

        for( const SCH_LINE* line : m_lines )
        {
            if( !isOn( junction, line ) )
                continue;

            if( first < 0 )
                first = m_nodes[line];
            else
                join( first, m_nodes[line] );
        }
    }

    // A label, entry or pin takes what lies under it: one of the lines, or another that shares its point
    auto addPoint = [&]( const VECTOR2I& aPoint )
    {
        int node = static_cast<int>( m_parents.size() );
        m_parents.push_back( node );

        for( const SCH_LINE* line : m_lines )
        {
            if( isOn( aPoint, line ) )
                join( node, m_nodes[line] );
        }

        for( const auto& [point, other] : m_points )
        {
            if( point == aPoint )
                join( node, other );
        }

        m_points.emplace_back( aPoint, node );
        return node;
    };

    for( const SCH_ITEM* name : m_names )
        m_nodes[name] = addPoint( name->GetPosition() );

    if( !aIsBus )
    {
        for( const SCH_ITEM* item : aScreen.OfType( SCH_SYMBOL_T ) )
        {
            for( const SCH_PIN* pin : static_cast<const SCH_SYMBOL*>( item )->GetPins( nullptr ) )
                addPoint( pin->GetPosition() );
        }
    }

    for( const SCH_LINE* line : m_lines )
        m_linesOfPiece[find( m_nodes[line] )].push_back( line );
}


int ALTIUM_SHEET_PIECES::find( int aNode ) const
{
    while( m_parents[aNode] != aNode )
    {
        m_parents[aNode] = m_parents[m_parents[aNode]];
        aNode = m_parents[aNode];
    }

    return aNode;
}


void ALTIUM_SHEET_PIECES::join( int aFirst, int aSecond )
{
    m_parents[find( aFirst )] = find( aSecond );
}


int ALTIUM_SHEET_PIECES::PieceOf( const SCH_ITEM* aItem ) const
{
    auto node = m_nodes.find( aItem );
    return node == m_nodes.end() ? -1 : find( node->second );
}


int ALTIUM_SHEET_PIECES::PieceAt( const VECTOR2I& aPoint ) const
{
    for( const SCH_LINE* line : m_lines )
    {
        if( IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), aPoint ) )
            return find( m_nodes.at( line ) );
    }

    for( const auto& [point, node] : m_points )
    {
        if( point == aPoint )
            return find( node );
    }

    return -1;
}


const std::vector<const SCH_LINE*>& ALTIUM_SHEET_PIECES::LinesOf( int aPiece ) const
{
    return m_linesOfPiece[aPiece];
}


bool ALTIUM_SHEET_PIECES::IsOfOtherPiece( const VECTOR2I& aPoint, int aPiece ) const
{
    for( const SCH_LINE* line : m_lines )
    {
        if( IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), aPoint )
            && find( m_nodes.at( line ) ) != aPiece )
        {
            return true;
        }
    }

    return std::any_of( m_points.begin(), m_points.end(),
                        [&]( const std::pair<VECTOR2I, int>& aOther )
                        {
                            return aOther.first == aPoint && find( aOther.second ) != aPiece;
                        } );
}


static wxString textOf( const SCH_ITEM* aName )
{
    return UnescapeString( dynamic_cast<const EDA_TEXT*>( aName )->GetText() );
}


/**
 * A point of a piece for a net label: one at the grid along its lines, clear of other pieces and, where there is
 * room, of everything drawn. With no line it is the port's own connection point.
 */
static ALTIUM_JOIN_LABEL placeLabel( const ALTIUM_DRAWING& aScreen, const ALTIUM_SHEET_PIECES& aPieces,
                                     const SCH_ITEM* aPort )
{
    ALTIUM_JOIN_LABEL label{ textOf( aPort ), aPort->GetPosition(), false, aPort, std::nullopt };
    const int         piece = aPieces.PieceOf( aPort );

    // the label's text, near enough: it reads rightwards above the point, or upwards left of it
    const int length = static_cast<int>( label.m_text.length() ) * schIUScale.MilsToIU( 60 );
    const int height = schIUScale.MilsToIU( 80 );

    int64_t bestCost = -1;

    for( const SCH_LINE* line : aPieces.LinesOf( piece ) )
    {
        const VECTOR2I start = line->GetStartPoint();
        const VECTOR2I along = line->GetEndPoint() - start;
        const bool     isVertical = along.x == 0;
        const int      steps = std::max( std::abs( along.x ), std::abs( along.y ) ) / GRID_STEP;

        for( int step = 0; step <= steps; step++ )
        {
            VECTOR2I point = steps ? start
                                             + VECTOR2I( static_cast<int>( int64_t( along.x ) * step / steps ),
                                                         static_cast<int>( int64_t( along.y ) * step / steps ) )
                                   : start;

            if( aPieces.IsOfOtherPiece( point, piece ) )
                continue;

            // Altium takes a bus label where its bus turns or branches for one placed on a wire
            const bool isOnCorner = line->IsBus()
                                    && std::any_of( aPieces.LinesOf( piece ).begin(), aPieces.LinesOf( piece ).end(),
                                                    [&]( const SCH_LINE* aOther )
                                                    {
                                                        const VECTOR2I other =
                                                                aOther->GetEndPoint() - aOther->GetStartPoint();

                                                        return along.Cross( other ) != 0
                                                               && IsPointOnSegment( aOther->GetStartPoint(),
                                                                                    aOther->GetEndPoint(), point );
                                                    } );

            BOX2I box = isVertical ? BOX2I( point - VECTOR2I( height, length ), VECTOR2I( height, length ) )
                                   : BOX2I( point - VECTOR2I( 0, height ), VECTOR2I( length, height ) );
            box.Inflate( -schIUScale.MilsToIU( 5 ) );

            int covered = 0;

            for( const SCH_ITEM* other : aScreen.Overlapping( box ) )
            {
                if( other->Type() != SCH_LINE_T && other->Type() != SCH_JUNCTION_T
                    && other->GetBoundingBox().Intersects( box ) )
                {
                    covered++;
                }
            }

            // beside the port rather than on it, and as near to it as there is room
            const int64_t distance = ( point - aPort->GetPosition() ).EuclideanNorm();
            const int64_t cost = int64_t( covered ) * 1000000000 + ( isOnCorner ? 500000000 : 0 ) + distance
                                 + ( distance < 2 * GRID_STEP ? 100000000 : 0 );

            if( bestCost < 0 || cost < bestCost )
            {
                bestCost = cost;
                label.m_position = point;
                label.m_isVertical = isVertical;
            }
        }
    }

    return label;
}


/// The nets a vector bus name stands for, none for any other name
static std::vector<wxString> membersOf( const wxString& aText )
{
    std::vector<wxString> members;

    if( !NET_SETTINGS::ParseBusVector( aText, nullptr, &members ) )
        members.clear();

    return members;
}


/// A name without its text variables, whose braces are not those of a group bus
static wxString withoutVariables( const wxString& aText )
{
    wxString plain = aText;

    for( size_t start = plain.find( wxS( "${" ) ); start != wxString::npos; start = plain.find( wxS( "${" ) ) )
    {
        const size_t end = plain.find( '}', start );

        if( end == wxString::npos )
            break;

        plain.erase( start, end + 1 - start );
    }

    return plain;
}


bool AltiumIsBusName( const wxString& aText )
{
    return SCH_CONNECTION::IsBusLabel( withoutVariables( aText ) );
}


wxString AltiumBusName( const wxString& aText )
{
    static const wxRegEx range( wxS( "^(.*\\[)([0-9]+)(\\.\\.)([0-9]+)(\\].*)$" ) );
    long                 first = 0;
    long                 last = 0;

    if( !range.Matches( aText ) || !range.GetMatch( aText, 2 ).ToLong( &first )
        || !range.GetMatch( aText, 4 ).ToLong( &last ) || first <= last )
    {
        return aText;
    }

    return range.GetMatch( aText, 1 ) + range.GetMatch( aText, 4 ) + range.GetMatch( aText, 3 )
           + range.GetMatch( aText, 2 ) + range.GetMatch( aText, 5 );
}


/// The way from a port or sheet entry away from what it is drawn as
static VECTOR2I awayFrom( const SCH_ITEM* aName )
{
    if( aName->Type() == SCH_SHEET_PIN_T )
    {
        switch( static_cast<const SCH_SHEET_PIN*>( aName )->GetSide() )
        {
        case SHEET_SIDE::LEFT: return VECTOR2I( -1, 0 );
        case SHEET_SIDE::TOP: return VECTOR2I( 0, -1 );
        case SHEET_SIDE::BOTTOM: return VECTOR2I( 0, 1 );
        default: return VECTOR2I( 1, 0 );
        }
    }

    switch( static_cast<const SCH_LABEL_BASE*>( aName )->GetSpinStyle() )
    {
    case SPIN_STYLE::LEFT: return VECTOR2I( 1, 0 );
    case SPIN_STYLE::UP: return VECTOR2I( 0, 1 );
    case SPIN_STYLE::BOTTOM: return VECTOR2I( 0, -1 );
    default: return VECTOR2I( -1, 0 );
    }
}


/**
 * A short bus from \a aName, with its net label at the far end: one which meets nothing else, as it would be joined
 * to it. None where there is no room. A line which only crosses it is no harm: Altium joins a wire to a bus only through
 * a bus entry, and two buses only where an end or a junction is on the crossing.
 */
static std::optional<ALTIUM_JOIN_LABEL> placeBus( const ALTIUM_DRAWING& aScreen, const SCH_ITEM* aName,
                                                  const std::vector<ALTIUM_JOIN_LABEL>& aLabels )
{
    const VECTOR2I start = aName->GetPosition();
    const VECTOR2I away = awayFrom( aName );
    const VECTOR2I aside( away.y, away.x );

    auto isClear = [&]( const VECTOR2I& aEnd )
    {
        auto isMet = [&]( const VECTOR2I& aPoint )
        {
            return aPoint != start && IsPointOnSegment( start, aEnd, aPoint );
        };

        for( const SCH_ITEM* item : aScreen.Items() )
        {
            if( item->Type() == SCH_LINE_T )
            {
                const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

                if( ( line->IsBus() || line->IsWire() )
                    && ( isMet( line->GetStartPoint() ) || isMet( line->GetEndPoint() )
                         || IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), aEnd ) ) )
                {
                    return false;
                }
            }
            else if( item != aName && item->IsConnectable() )
            {
                for( const VECTOR2I& point : item->GetConnectionPoints() )
                {
                    if( isMet( point ) )
                        return false;
                }
            }
        }

        // nor another label, nor another short bus, which this one would end on
        return std::none_of( aLabels.begin(), aLabels.end(),
                             [&]( const ALTIUM_JOIN_LABEL& aOther )
                             {
                                 return IsPointOnSegment( start, aEnd, aOther.m_position )
                                        || ( aOther.m_busStart
                                             && IsPointOnSegment( *aOther.m_busStart, aOther.m_position, aEnd ) );
                             } );
    };

    for( const VECTOR2I& way : { away, aside, VECTOR2I( -aside.x, -aside.y ) } )
    {
        for( int steps : { 2, 1, 4 } )
        {
            const VECTOR2I end = start + way * ( steps * GRID_STEP );

            if( isClear( end ) )
                return ALTIUM_JOIN_LABEL{ textOf( aName ), end, way.x == 0, aName, start };
        }
    }

    return std::nullopt;
}


/**
 * Altium ties a bus to the wires of its sheet by a net label on the bus, and by nothing else. A bus which has none,
 * and members of which the sheet uses, gets the name its port or sheet entry has for those members. A bus that only
 * runs from a port or entry to another needs none, and one that has a label keeps it alone: members are matched by
 * position, which a second name would spoil. A port or entry on no bus, members of which the sheet uses, gets a short
 * bus to label: KiCad joins those members by name, and Altium does not.
 */
static void labelBusesByTheirWires( const ALTIUM_DRAWING& aScreen, const ALTIUM_SHEET_PIECES& aBuses,
                                    const std::vector<const SCH_ITEM*>& aPortLabels,
                                    std::vector<ALTIUM_JOIN_LABEL>& aLabels, std::vector<wxString>* aUntied )
{
    auto isConnector = [&]( const SCH_ITEM* aName )
    {
        return aName->Type() == SCH_SHEET_PIN_T
               || std::find( aPortLabels.begin(), aPortLabels.end(), aName ) != aPortLabels.end();
    };

    std::set<int>                               labelled;
    std::map<int, std::vector<const SCH_ITEM*>> connectors;
    std::vector<const SCH_ITEM*>                lone;

    for( const ALTIUM_JOIN_LABEL& label : aLabels )
    {
        if( !membersOf( label.m_text ).empty() )
            labelled.insert( aBuses.PieceOf( label.m_port ) );
    }

    for( const SCH_ITEM* name : aBuses.Names() )
    {
        const int piece = aBuses.PieceOf( name );

        if( membersOf( textOf( name ) ).empty() )
            continue;

        if( aBuses.LinesOf( piece ).empty() )
        {
            if( isConnector( name ) )
                lone.push_back( name );

            continue;
        }

        if( isConnector( name ) )
            connectors[piece].push_back( name );
        else
            labelled.insert( piece );
    }

    // the names of the sheet's single nets, whose wires a bus reaches by name
    std::set<wxString> wireNames;

    for( const SCH_ITEM* item : aScreen.Items() )
    {
        if( item->Type() == SCH_LABEL_T || item->Type() == SCH_GLOBAL_LABEL_T || item->Type() == SCH_HIER_LABEL_T )
            wireNames.insert( textOf( item ) );
    }

    std::vector<std::pair<int, std::vector<const SCH_ITEM*>>> ordered( connectors.begin(), connectors.end() );

    for( auto& [piece, names] : ordered )
    {
        if( labelled.count( piece ) )
            continue;

        std::sort( names.begin(), names.end(),
                   []( const SCH_ITEM* aFirst, const SCH_ITEM* aSecond )
                   {
                       return std::make_pair( aFirst->GetPosition().x, aFirst->GetPosition().y )
                              < std::make_pair( aSecond->GetPosition().x, aSecond->GetPosition().y );
                   } );

        const SCH_ITEM* namer = nullptr;
        size_t          most = 0;

        for( const SCH_ITEM* name : names )
        {
            const std::vector<wxString> members = membersOf( textOf( name ) );
            const size_t                used = std::count_if( members.begin(), members.end(),
                                                              [&]( const wxString& aMember )
                                                              {
                                                   return wireNames.count( aMember ) > 0;
                                                              } );

            if( used > most )
            {
                namer = name;
                most = used;
            }
        }

        if( namer )
            aLabels.push_back( placeLabel( aScreen, aBuses, namer ) );
    }

    // in an order that is the drawing's, not the container's
    std::sort( lone.begin(), lone.end(),
               []( const SCH_ITEM* aFirst, const SCH_ITEM* aSecond )
               {
                   return std::make_pair( aFirst->GetPosition().x, aFirst->GetPosition().y )
                          < std::make_pair( aSecond->GetPosition().x, aSecond->GetPosition().y );
               } );

    for( const SCH_ITEM* name : lone )
    {
        const std::vector<wxString> members = membersOf( textOf( name ) );

        if( std::none_of( members.begin(), members.end(),
                          [&]( const wxString& aMember )
                          {
                              return wireNames.count( aMember ) > 0;
                          } ) )
        {
            continue;
        }

        if( std::optional<ALTIUM_JOIN_LABEL> label = placeBus( aScreen, name, aLabels ) )
            aLabels.push_back( *label );
        else if( aUntied )
            aUntied->push_back( textOf( name ) );
    }
}


std::vector<ALTIUM_JOIN_LABEL> AltiumJoinLabels( const ALTIUM_DRAWING&               aScreen,
                                                 const std::vector<const SCH_ITEM*>& aPortLabels,
                                                 const std::set<const SCH_ITEM*>&    aMemberNamers,
                                                 std::vector<wxString>*              aUntied )
{
    std::vector<ALTIUM_JOIN_LABEL> labels;

    for( bool isBus : { false, true } )
    {
        ALTIUM_SHEET_PIECES pieces( aScreen, isBus );

        // Ports, in the order of the file they end in. A sheet entry is not joined to anything by its name
        std::vector<const SCH_ITEM*> ports;

        for( const SCH_ITEM* name : pieces.Names() )
        {
            if( std::find( aPortLabels.begin(), aPortLabels.end(), name ) != aPortLabels.end()
                || aMemberNamers.count( name ) )
            {
                ports.push_back( name );
            }
        }

        std::sort( ports.begin(), ports.end(),
                   []( const SCH_ITEM* aFirst, const SCH_ITEM* aSecond )
                   {
                       return std::make_pair( aFirst->GetPosition().x, aFirst->GetPosition().y )
                              < std::make_pair( aSecond->GetPosition().x, aSecond->GetPosition().y );
                   } );

        std::set<std::pair<int, wxString>> labelled;

        for( const SCH_ITEM* name : pieces.Names() )
        {
            if( name->Type() == SCH_LABEL_T )
                labelled.emplace( pieces.PieceOf( name ), textOf( name ) );
        }

        for( const SCH_ITEM* port : ports )
        {
            const wxString text = textOf( port );
            const int      piece = pieces.PieceOf( port );

            // a bus is its own piece of the sheet, and one that reads as no bus is a wire's
            if( AltiumIsBusName( text ) != isBus || labelled.count( { piece, text } ) )
                continue;

            // KiCad makes one net of one name on a sheet, whatever kinds of label carry it
            bool isJoinedByName = aMemberNamers.count( port )
                                  || std::any_of( pieces.Names().begin(), pieces.Names().end(),
                                                  [&]( const SCH_ITEM* aOther )
                                                  {
                                                      return aOther->Type() != SCH_SHEET_PIN_T
                                                             && pieces.PieceOf( aOther ) != piece
                                                             && textOf( aOther ) == text;
                                                  } );

            if( !isJoinedByName )
                continue;

            labels.push_back( placeLabel( aScreen, pieces, port ) );
            labelled.emplace( piece, text );
        }

        if( isBus )
            labelBusesByTheirWires( aScreen, pieces, aPortLabels, labels, aUntied );
    }

    return labels;
}


/// Two lists of nets, whatever their order: KiCad joins the nets of a group by name, and so does a harness
static bool isSameNets( std::vector<wxString> aFirst, std::vector<wxString> aSecond )
{
    std::sort( aFirst.begin(), aFirst.end() );
    std::sort( aSecond.begin(), aSecond.end() );
    return aFirst == aSecond;
}


wxString ALTIUM_HARNESS_TYPES::Add( const wxString& aName, const std::vector<wxString>& aEntries )
{
    // Buses that hold the same nets are of one type, whatever each is called and in whatever order it lists them: a
    // sheet entry and its port may be named through different buses
    for( const auto& [name, entries] : m_types )
    {
        if( isSameNets( entries, aEntries ) )
            return name;
    }

    wxString name = aName;

    for( int suffix = 1; std::any_of( m_types.begin(), m_types.end(),
                                      [&]( const auto& aType )
                                      {
                                          return aType.first.CmpNoCase( name ) == 0;
                                      } );
         suffix++ )
    {
        name = wxString::Format( wxS( "%s_%d" ), aName, suffix );
    }

    if( std::any_of( m_types.begin(), m_types.end(),
                     [&]( const auto& aType )
                     {
                         return aType.first != aName && aType.first.CmpNoCase( aName ) == 0;
                     } ) )
    {
        m_renamed.emplace_back( aName, name );
    }

    m_types.emplace_back( name, aEntries );
    return name;
}


std::string ALTIUM_HARNESS_TYPES::Text() const
{
    std::string text;

    for( const auto& [name, entries] : m_types )
    {
        wxString line = name + wxS( "=" );

        for( size_t i = 0; i < entries.size(); i++ )
            line += ( i ? wxS( "," ) : wxS( "" ) ) + entries[i];

        text += std::string( line.utf8_str() ) + "\r\n";
    }

    return text;
}


namespace
{

/// A group bus as a label, port or sheet entry names it
struct GROUP_NAME
{
    wxString              m_prefix;  ///< what its nets' names begin with, empty for none
    wxString              m_type;    ///< what to call its harness type
    std::vector<wxString> m_entries; ///< its nets, without the prefix

    wxString netName( const wxString& aEntry ) const
    {
        return m_prefix.IsEmpty() ? aEntry : m_prefix + wxS( "." ) + aEntry;
    }
};


/// The group bus a label names, or nothing for one that names none, a vector bus among them
bool readGroupName( const wxString& aText, const SCH_CONNECTIVITY::BUS_ALIASES& aAliases, GROUP_NAME& aName )
{
    std::vector<wxString> members;
    wxString              prefix;

    if( !NET_SETTINGS::ParseBusGroup( withoutVariables( UnescapeString( aText ) ), &prefix, &members ) )
        return false;

    // as the connectivity reads it: aliases, and groups and vectors within the group, expanded
    const std::optional<SCH_CONNECTIVITY::BUS_SCHEMA> schema = SCH_CONNECTIVITY::BUS_SCHEMA::Parse( aText, aAliases );

    if( !schema )
        return false;

    aName = GROUP_NAME();
    aName.m_prefix = prefix;

    for( const SCH_CONNECTIVITY::BUS_SCHEMA::LEAF& leaf : schema->leaves )
    {
        wxString entry = UnescapeString( leaf.name );
        wxString rest;

        if( !prefix.IsEmpty() && entry.StartsWith( UnescapeString( schema->prefix ) + wxS( "." ), &rest ) )
            entry = rest;

        aName.m_entries.push_back( entry );
    }

    // A group of one name is of that type: an alias, or a harness type the design has no connector to define. Else
    // the bus itself gives the type its name
    wxString type = members.size() == 1 && !members[0].Contains( wxS( "[" ) ) ? members[0] : prefix;
    wxString plain;

    for( wxUniChar character : type )
    {
        if( wxIsalnum( character ) || character == '_' || character == '-' )
            plain += character;
    }

    aName.m_type = plain.IsEmpty() ? wxString( wxS( "BUS" ) ) : plain;
    return !aName.m_entries.empty();
}


/// Where connectors go: clear of everything drawn on the page, else beside the page
class CONNECTOR_ROOM
{
    static constexpr int BESIDE_TOP = 500; ///< mils: the margin of the columns beside the page, top and bottom

public:
    CONNECTOR_ROOM( const ALTIUM_DRAWING& aScreen )
    {
        m_page = VECTOR2I( aScreen.Screen().GetPageSettings().GetWidthIU( schIUScale.IU_PER_MILS ),
                           aScreen.Screen().GetPageSettings().GetHeightIU( schIUScale.IU_PER_MILS ) );

        for( const SCH_ITEM* item : aScreen.Items() )
        {
            if( item->Type() != SCH_BUS_WIRE_ENTRY_T )
                m_taken.push_back( item->GetBoundingBox() );

            // A port is drawn far longer than KiCad's label, and connects at its far end as well
            if( item->Type() == SCH_HIER_LABEL_T || item->Type() == SCH_GLOBAL_LABEL_T )
            {
                const SCH_LABEL_BASE* label = static_cast<const SCH_LABEL_BASE*>( item );
                const int             length = static_cast<int>( textOf( item ).length() + 4 ) * 100;
                const int             side = schIUScale.MilsToIU( 100 );
                const VECTOR2I        at = label->GetPosition();
                const int             reach = schIUScale.MilsToIU( length );

                switch( label->GetSpinStyle() )
                {
                case SPIN_STYLE::LEFT:
                    m_taken.emplace_back( at - VECTOR2I( reach, side ), VECTOR2I( reach, 2 * side ) );
                    break;
                case SPIN_STYLE::UP:
                    m_taken.emplace_back( at - VECTOR2I( side, reach ), VECTOR2I( 2 * side, reach ) );
                    break;
                case SPIN_STYLE::BOTTOM:
                    m_taken.emplace_back( at - VECTOR2I( side, 0 ), VECTOR2I( 2 * side, reach ) );
                    break;
                default: m_taken.emplace_back( at - VECTOR2I( 0, side ), VECTOR2I( reach, 2 * side ) ); break;
                }
            }
        }

        // the title block
        const VECTOR2I block( schIUScale.mmToIU( 110 ), schIUScale.mmToIU( 40 ) );
        m_taken.emplace_back( m_page - block, block );

        m_beside = VECTOR2I( ( m_page.x / schIUScale.MilsToIU( 100 ) + 5 ) * schIUScale.MilsToIU( 100 ),
                             schIUScale.MilsToIU( BESIDE_TOP ) );
    }

    /// An area nothing may be placed on
    void Take( const BOX2I& aArea ) { m_taken.push_back( aArea ); }

    /// The top left of a free area of \a aSize, the nearest to \a aNear
    VECTOR2I Place( const VECTOR2I& aSize, const VECTOR2I& aNear )
    {
        const int pitch = schIUScale.MilsToIU( 100 );
        const int margin = schIUScale.MilsToIU( 400 );

        std::vector<std::pair<int64_t, VECTOR2I>> places;

        for( int x = margin; x + aSize.x <= m_page.x - margin; x += pitch )
        {
            for( int y = margin; y + aSize.y <= m_page.y - margin; y += pitch )
            {
                const VECTOR2I off = VECTOR2I( x, y ) + aSize / 2 - aNear;
                places.emplace_back( int64_t( std::abs( off.x ) ) + std::abs( off.y ), VECTOR2I( x, y ) );
            }
        }

        std::stable_sort( places.begin(), places.end(),
                          []( const auto& aFirst, const auto& aSecond )
                          {
                              return aFirst.first < aSecond.first;
                          } );

        for( const auto& [distance, place] : places )
        {
            BOX2I box( place, aSize );
            box.Inflate( schIUScale.MilsToIU( 50 ) );

            if( std::none_of( m_taken.begin(), m_taken.end(),
                              [&]( const BOX2I& aTaken )
                              {
                                  return aTaken.Intersects( box );
                              } ) )
            {
                m_taken.emplace_back( place, aSize );
                return place;
            }
        }

        // Beside the page, on the grid, which the page's own width is not: in columns no taller than the page, each
        // wide enough that lines find their way from the farther ones to the page
        const int top = schIUScale.MilsToIU( BESIDE_TOP );

        if( m_beside.y > top && m_beside.y + aSize.y > m_page.y - top )
        {
            m_beside = VECTOR2I( m_beside.x + m_columnWidth + 5 * pitch, top );
            m_columnWidth = 0;
        }

        const VECTOR2I place = m_beside;
        m_beside.y += aSize.y + 2 * pitch;
        m_columnWidth = std::max( m_columnWidth, ( aSize.x + pitch - 1 ) / pitch * pitch );
        return place;
    }

private:
    VECTOR2I           m_page;
    std::vector<BOX2I> m_taken;
    VECTOR2I           m_beside;          ///< where the next one beside the page goes
    int                m_columnWidth = 0; ///< of the column it goes in, so far
};


/**
 * The way of a harness line from a connector to its bus, along a grid of 50 mil. It passes through no label, pin or
 * end of anything, runs along no wire or bus, and turns and ends on none, so that neither Altium nor the importer
 * takes what it crosses to be on it.
 */
class HARNESS_ROUTER
{
public:
    HARNESS_ROUTER( const ALTIUM_DRAWING& aScreen, const ALTIUM_SHEET_PIECES& aPieces )
    {
        for( const SCH_ITEM* item : aScreen.Items() )
        {
            if( item->Type() == SCH_LINE_T )
            {
                const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

                if( line->IsWire() || line->IsBus() )
                {
                    m_segments.push_back( { line->GetStartPoint(), line->GetEndPoint(), line } );
                    m_points.push_back( { line->GetStartPoint(), line } );
                    m_points.push_back( { line->GetEndPoint(), line } );
                }
            }
            else if( item->IsConnectable() )
            {
                for( const VECTOR2I& point : item->GetConnectionPoints() )
                    m_points.push_back( { point, nullptr } );
            }
        }

        for( const SCH_ITEM* name : aPieces.Names() )
            m_points.push_back( { name->GetPosition(), nullptr } );
    }

    /// A connector with its stubs, which no line passes through: the importer takes what runs there for its own
    void Block( const BOX2I& aArea ) { m_blocked.push_back( aArea ); }

    /// A line already routed, which later ones keep clear of
    void Add( const std::vector<VECTOR2I>& aLine )
    {
        for( size_t i = 0; i + 1 < aLine.size(); i++ )
            m_segments.push_back( { aLine[i], aLine[i + 1], nullptr } );

        for( const VECTOR2I& point : aLine )
            m_points.push_back( { point, nullptr } );
    }

    /**
     * From \a aFrom, setting out rightwards, to the nearest by way of \a aTo, the ends of the bus's own lines
     * \a aOwn; a straight line where there is no way.
     */
    std::vector<VECTOR2I> Route( const VECTOR2I& aFrom, const std::vector<VECTOR2I>& aTo,
                                 const std::set<const SCH_LINE*>& aOwn ) const
    {
        const int step = schIUScale.MilsToIU( 50 );
        const int margin = 40; // steps beyond what has to be reached

        int minX = 0;
        int maxX = 0;
        int minY = 0;
        int maxY = 0;

        std::set<std::pair<int, int>> targets;

        for( const VECTOR2I& to : aTo )
        {
            const VECTOR2I off = to - aFrom;

            if( off.x % step || off.y % step )
                continue;

            targets.emplace( off.x / step, off.y / step );
            minX = std::min( minX, off.x / step );
            maxX = std::max( maxX, off.x / step );
            minY = std::min( minY, off.y / step );
            maxY = std::max( maxY, off.y / step );
        }

        if( targets.empty() )
            return { aFrom, aTo.front() };

        // the way round the connectors has to be within what is searched
        for( const BOX2I& area : m_blocked )
        {
            minX = std::min( minX, ( area.GetLeft() - aFrom.x ) / step );
            maxX = std::max( maxX, ( area.GetRight() - aFrom.x ) / step );
            minY = std::min( minY, ( area.GetTop() - aFrom.y ) / step );
            maxY = std::max( maxY, ( area.GetBottom() - aFrom.y ) / step );
        }

        minX -= margin;
        minY -= margin;

        const int width = maxX + margin - minX + 1;
        const int height = maxY + margin - minY + 1;

        // what each node of the grid may be: passed through, turned on, and left along x or y
        constexpr uint8_t NOT_THROUGH = 1;
        constexpr uint8_t NO_TURN = 2;
        constexpr uint8_t ALONG_X = 4; // a segment lies here which runs along x
        constexpr uint8_t ALONG_Y = 8;

        std::vector<uint8_t> flags( static_cast<size_t>( width ) * height, 0 );

        auto mark = [&]( const VECTOR2I& aPoint, uint8_t aFlag )
        {
            const VECTOR2I off = aPoint - aFrom;

            if( off.x % step || off.y % step )
                return;

            const int x = off.x / step - minX;
            const int y = off.y / step - minY;

            if( x >= 0 && x < width && y >= 0 && y < height )
                flags[static_cast<size_t>( y ) * width + x] |= aFlag;
        };

        for( const auto& [point, line] : m_points )
        {
            if( !line || !aOwn.count( line ) )
                mark( point, NOT_THROUGH );
        }

        for( const SEGMENT& segment : m_segments )
        {
            if( segment.m_line && aOwn.count( segment.m_line ) )
                continue;

            const VECTOR2I along = segment.m_end - segment.m_start;
            const int      count = std::max( 1, std::max( std::abs( along.x ), std::abs( along.y ) ) / step );
            uint8_t        flag = NO_TURN;

            if( along.y == 0 )
                flag |= ALONG_X;
            else if( along.x == 0 )
                flag |= ALONG_Y;

            for( int i = 0; i <= count; i++ )
            {
                mark( segment.m_start
                              + VECTOR2I( static_cast<int>( int64_t( along.x ) * i / count ),
                                          static_cast<int>( int64_t( along.y ) * i / count ) ),
                      flag );
            }
        }

        // the grid's nodes within a connector, bar the one the line sets out from
        for( const BOX2I& area : m_blocked )
        {
            const VECTOR2I first = area.GetOrigin() - aFrom;
            const VECTOR2I last = area.GetEnd() - aFrom;

            for( int y = std::max( minY, first.y / step ); y <= std::min( minY + height - 1, last.y / step ); y++ )
            {
                for( int x = std::max( minX, first.x / step ); x <= std::min( minX + width - 1, last.x / step ); x++ )
                {
                    if( x || y )
                        flags[static_cast<size_t>( y - minY ) * width + x - minX] |= NOT_THROUGH;
                }
            }
        }

        static const std::pair<int, int> ways[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
        constexpr int                    TURN_COST = 10;

        // cost and state: a node of the grid and the way it was come to
        std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<>> open;
        std::vector<int> costs( flags.size() * 4, std::numeric_limits<int>::max() );
        std::vector<int> parents( flags.size() * 4, -1 );

        const int originNode = -minY * width - minX;
        costs[originNode * 4] = 0;
        open.emplace( 0, originNode * 4 );

        auto pointOf = [&]( int aState )
        {
            return aFrom
                   + VECTOR2I( ( ( aState / 4 ) % width + minX ) * step, ( ( aState / 4 ) / width + minY ) * step );
        };

        while( !open.empty() )
        {
            const auto [cost, state] = open.top();
            open.pop();

            if( cost > costs[state] )
                continue;

            const int node = state / 4;
            const int heading = state % 4;
            const int x = node % width + minX;
            const int y = node / width + minY;

            if( node != originNode && targets.count( { x, y } ) )
            {
                // the corners only: where the way there and the way on differ
                std::vector<VECTOR2I> line = { pointOf( state ) };

                for( int at = state; parents[at] >= 0; at = parents[at] )
                {
                    if( parents[at] % 4 != at % 4 || parents[parents[at]] < 0 )
                        line.push_back( pointOf( parents[at] ) );
                }

                std::reverse( line.begin(), line.end() );
                line.erase( std::unique( line.begin(), line.end() ), line.end() );
                return line;
            }

            for( int way = 0; way < 4; way++ )
            {
                const bool isTurn = way != heading;

                if( ( way ^ heading ) == 2 || ( isTurn && node != originNode && ( flags[node] & NO_TURN ) ) )
                    continue;

                const int nextX = x + ways[way].first - minX;
                const int nextY = y + ways[way].second - minY;

                if( nextX < 0 || nextX >= width || nextY < 0 || nextY >= height )
                    continue;

                const int     next = nextY * width + nextX;
                const uint8_t run = way % 2 ? ALONG_Y : ALONG_X;
                const bool    isTarget = targets.count( { nextX + minX, nextY + minY } ) > 0;

                if( ( !isTarget && ( flags[next] & NOT_THROUGH ) ) || ( flags[node] & flags[next] & run ) )
                    continue;

                const int nextCost = cost + 1 + ( isTurn ? TURN_COST : 0 );

                if( nextCost < costs[next * 4 + way] )
                {
                    costs[next * 4 + way] = nextCost;
                    parents[next * 4 + way] = state;
                    open.emplace( nextCost, next * 4 + way );
                }
            }
        }

        return { aFrom, aTo.front() };
    }

private:
    struct SEGMENT
    {
        VECTOR2I        m_start;
        VECTOR2I        m_end;
        const SCH_LINE* m_line;
    };

    std::vector<SEGMENT>                              m_segments;
    std::vector<std::pair<VECTOR2I, const SCH_LINE*>> m_points;
    std::vector<BOX2I>                                m_blocked;
};

} // namespace


/// Where a port of \a aWidth ends, away from its connection point and on the side its label reads towards
static VECTOR2I farEndOf( const SCH_ITEM* aPort, int aWidth )
{
    VECTOR2I end = aPort->GetPosition();

    switch( static_cast<const SCH_LABEL_BASE*>( aPort )->GetSpinStyle() )
    {
    case SPIN_STYLE::LEFT: end.x -= aWidth; break;
    case SPIN_STYLE::UP: end.y -= aWidth; break;
    case SPIN_STYLE::BOTTOM: end.y += aWidth; break;
    default: end.x += aWidth; break;
    }

    return end;
}


/**
 * The width of each port of the sheet. Only the two ends of a port connect in Altium, to another port's end, the middle
 * or end of a wire, a pin's end or a net label's point: the body joins nothing. So a port is at least as wide as its
 * name takes, and narrower only where no such width has a clear far end. Among those, one whose drawing covers nothing
 * is taken for looks. The importer takes the far end from the same width.
 */
static void setPortWidths( ALTIUM_SHEET_HARNESSES& aHarnesses, const ALTIUM_DRAWING& aScreen,
                           std::vector<const SCH_ITEM*> aPortLabels, const ALTIUM_SHEET_PIECES& aWires,
                           const ALTIUM_SHEET_PIECES& aBuses )
{
    std::vector<const SCH_LINE*> lines;
    std::vector<VECTOR2I>        points;

    for( const SCH_ITEM* item : aScreen.Items() )
    {
        if( item->Type() == SCH_LINE_T )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( line->IsWire() || line->IsBus() )
            {
                lines.push_back( line );
                points.push_back( line->GetStartPoint() );
                points.push_back( line->GetEndPoint() );
            }
        }
        else if( item->IsConnectable() )
        {
            for( const VECTOR2I& point : item->GetConnectionPoints() )
                points.push_back( point );
        }
    }

    for( const ALTIUM_JOIN_LABEL& label : aHarnesses.m_joinLabels )
        points.push_back( label.m_position );

    // in an order that is the drawing's, not the container's
    std::stable_sort( aPortLabels.begin(), aPortLabels.end(),
                      []( const SCH_ITEM* aFirst, const SCH_ITEM* aSecond )
                      {
                          const VECTOR2I first = aFirst->GetPosition();
                          const VECTOR2I second = aSecond->GetPosition();
                          return std::tie( first.y, first.x ) < std::tie( second.y, second.x );
                      } );

    const int                                  step = schIUScale.MilsToIU( 100 );
    std::vector<std::pair<VECTOR2I, VECTOR2I>> ports; // those which have their width, from anchor to far end

    for( const SCH_ITEM* port : aPortLabels )
    {
        auto           found = aHarnesses.m_names.find( port );
        const wxString name =
                found == aHarnesses.m_names.end() ? textOf( port ) : UnescapeString( found->second.m_name );
        const VECTOR2I anchor = port->GetPosition();
        const bool     isBus = AltiumIsBusName( textOf( port ) );

        // the port's own piece of the drawing, of its kind of line
        const ALTIUM_SHEET_PIECES& pieces = isBus ? aBuses : aWires;
        const int                  piece = pieces.PieceOf( port );

        auto isOfOtherNet = [&]( const VECTOR2I& aPoint )
        {
            return pieces.IsOfOtherPiece( aPoint, piece )
                   || std::any_of( lines.begin(), lines.end(),
                                   [&]( const SCH_LINE* aLine )
                                   {
                                       return aLine->IsBus() != isBus
                                              && IsPointOnSegment( aLine->GetStartPoint(), aLine->GetEndPoint(),
                                                                   aPoint );
                                   } );
        };

        // Nothing at all in the way, or at least nothing of another net: what is connected anyway does no harm
        auto isClear = [&]( int aWidth, bool aMayMeetOwnNet, bool aIsBodyClearToo )
        {
            const VECTOR2I end = farEndOf( port, aWidth );

            // a port's end anywhere on the short bus of another is joined to it
            for( const ALTIUM_JOIN_LABEL& label : aHarnesses.m_joinLabels )
            {
                if( label.m_busStart && label.m_port != port
                    && IsPointOnSegment( *label.m_busStart, label.m_position, end ) )
                {
                    return false;
                }
            }

            auto isInTheWay = [&]( const VECTOR2I& aPoint )
            {
                return !aMayMeetOwnNet || isOfOtherNet( aPoint );
            };

            for( const SCH_LINE* line : lines )
            {
                if( IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), end ) && isInTheWay( end ) )
                    return false;
            }

            for( const VECTOR2I& point : points )
            {
                const bool isUnder = aIsBodyClearToo ? IsPointOnSegment( anchor, end, point ) : point == end;

                if( point != anchor && isUnder && isInTheWay( point ) )
                    return false;
            }

            // two ports are joined where an end of one is an end of the other
            return std::none_of( ports.begin(), ports.end(),
                                 [&]( const std::pair<VECTOR2I, VECTOR2I>& aOther )
                                 {
                                     return aOther.first != anchor && ( end == aOther.first || end == aOther.second );
                                 } );
        };

        // 30 of Altium's units of 10 mil at least, and 8 for each character, in whole steps
        const int natural = ( std::max( 30, 10 + 8 * static_cast<int>( name.length() ) ) + 9 ) / 10 * step;

        std::vector<int> asWideAsName;
        std::vector<int> narrower;

        for( int extra = 0; extra <= 40; extra++ )
            asWideAsName.push_back( natural + extra * step );

        for( int width = natural - step; width >= step; width -= step )
            narrower.push_back( width );

        int chosen = 0;

        // the name wins over a drawing that covers nothing, as only the ends connect
        for( const std::vector<int>* widths : { &asWideAsName, &narrower } )
        {
            for( bool isBodyClearToo : { true, false } )
            {
                for( bool mayMeetOwnNet : { false, true } )
                {
                    for( size_t i = 0; !chosen && i < widths->size(); i++ )
                    {
                        if( isClear( ( *widths )[i], mayMeetOwnNet, isBodyClearToo ) )
                            chosen = ( *widths )[i];
                    }
                }
            }
        }

        if( !chosen )
        {
            chosen = natural;
            aHarnesses.m_notKept[wxString::Format( wxS( "port %s (Altium may join it to what its end there "
                                                        "meets)" ),
                                                   name )]++;
        }

        aHarnesses.m_portWidths[port] = chosen;
        ports.emplace_back( anchor, farEndOf( port, chosen ) );
    }
}


VECTOR2I AltiumFreeArea( const ALTIUM_DRAWING& aScreen, const VECTOR2I& aSize, const VECTOR2I& aNear )
{
    return CONNECTOR_ROOM( aScreen ).Place( aSize, aNear );
}


ALTIUM_SHEET_HARNESSES AltiumSheetHarnesses( const ALTIUM_DRAWING& aScreen, const SCHEMATIC& aSchematic,
                                             const std::vector<const SCH_ITEM*>& aPortLabels,
                                             ALTIUM_HARNESS_TYPES&               aTypes )
{
    ALTIUM_SHEET_HARNESSES harnesses;
    ALTIUM_SHEET_PIECES    pieces( aScreen, true );

    struct NAMED
    {
        const SCH_ITEM* m_item;
        GROUP_NAME      m_name;
        int             m_piece;
        bool            m_isPort;
    };

    SCH_CONNECTIVITY::BUS_ALIASES aliases;

    for( const std::shared_ptr<BUS_ALIAS>& alias : aSchematic.GetAllBusAliases() )
    {
        if( alias )
            aliases.insert_or_assign( alias->GetName(), alias->Members() );
    }

    std::vector<NAMED> names;

    for( const SCH_ITEM* item : pieces.Names() )
    {
        const bool isPort = item->Type() == SCH_SHEET_PIN_T
                            || std::find( aPortLabels.begin(), aPortLabels.end(), item ) != aPortLabels.end();
        GROUP_NAME name;

        if( readGroupName( dynamic_cast<const EDA_TEXT*>( item )->GetText(), aliases, name ) )
            names.push_back( { item, name, pieces.PieceOf( item ), isPort } );
    }

    // in an order that is the drawing's, not the container's
    std::stable_sort( names.begin(), names.end(),
                      []( const NAMED& aFirst, const NAMED& aSecond )
                      {
                          const VECTOR2I first = aFirst.m_item->GetPosition();
                          const VECTOR2I second = aSecond.m_item->GetPosition();
                          return std::tie( first.y, first.x ) < std::tie( second.y, second.x );
                      } );

    // What is one bus: the names on one piece of line, and the pieces of one name. Sheet entries of one name are
    // not joined by it: those of two sheets are two buses
    std::vector<int> group( names.size() );
    std::iota( group.begin(), group.end(), 0 );

    for( bool isChanged = true; isChanged; )
    {
        isChanged = false;

        for( size_t i = 0; i < names.size(); i++ )
        {
            for( size_t j = 0; j < names.size(); j++ )
            {
                const bool isOne =
                        names[i].m_piece == names[j].m_piece
                        || ( names[i].m_item->Type() != SCH_SHEET_PIN_T && names[j].m_item->Type() != SCH_SHEET_PIN_T
                             && names[i].m_name.m_prefix == names[j].m_name.m_prefix
                             && isSameNets( names[i].m_name.m_entries, names[j].m_name.m_entries ) );

                if( isOne && group[j] != group[i] )
                {
                    group[i] = group[j] = std::min( group[i], group[j] );
                    isChanged = true;
                }
            }
        }
    }

    std::map<int, std::vector<const NAMED*>> buses;

    for( size_t i = 0; i < names.size(); i++ )
        buses[group[i]].push_back( &names[i] );

    std::set<wxString> netLabels;

    // A net label's nets: the one it names, or every member of a vector bus
    auto useLabel = [&]( const wxString& aText )
    {
        const std::optional<SCH_CONNECTIVITY::BUS_SCHEMA> bus = SCH_CONNECTIVITY::BUS_SCHEMA::Parse( aText, aliases );

        if( !bus )
            netLabels.insert( UnescapeString( aText ) );
        else if( bus->shape == SCH_CONNECTIVITY::BUS_SCHEMA::SHAPE::VECTOR )
        {
            for( const SCH_CONNECTIVITY::BUS_SCHEMA::LEAF& leaf : bus->leaves )
                netLabels.insert( UnescapeString( leaf.name ) );
        }
    };

    for( const SCH_ITEM* item : aScreen.OfType( SCH_LABEL_T ) )
        useLabel( static_cast<const SCH_LABEL*>( item )->GetText() );

    for( const SCH_ITEM* item : aScreen.OfType( SCH_GLOBAL_LABEL_T ) )
        useLabel( static_cast<const SCH_GLOBALLABEL*>( item )->GetText() );

    // A wire may take its name from a port or sheet entry on it rather than from a net label. Altium joins neither to a
    // harness entry by name, so where such a wire is a bus member it needs a net label
    ALTIUM_SHEET_PIECES                               wires( aScreen, false );
    std::vector<std::pair<const SCH_ITEM*, wxString>> namers;

    for( const SCH_ITEM* name : wires.Names() )
    {
        const bool isHierarchical = name->Type() == SCH_HIER_LABEL_T;

        if( !isHierarchical && name->Type() != SCH_SHEET_PIN_T
            && std::find( aPortLabels.begin(), aPortLabels.end(), name ) == aPortLabels.end() )
        {
            continue;
        }

        bool isOnEntry = false;

        for( const SCH_ITEM* item : aScreen.OfType( SCH_BUS_WIRE_ENTRY_T ) )
        {
            for( const VECTOR2I& point : static_cast<const SCH_BUS_WIRE_ENTRY*>( item )->GetConnectionPoints() )
            {
                for( const SCH_LINE* line : wires.LinesOf( wires.PieceOf( name ) ) )
                    isOnEntry = isOnEntry || IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), point );
            }
        }

        // A hierarchical label names its net on the sheet as a net label does; the others only where on the bus
        if( isHierarchical || isOnEntry )
            namers.emplace_back( name, textOf( name ) );
    }

    // Where a bus needs a connector: at each piece of it
    struct WANTED
    {
        const GROUP_NAME*              m_name;
        wxString                       m_type;
        int                            m_piece;
        VECTOR2I                       m_nameAt; ///< for a piece with no line
        std::vector<const GROUP_NAME*> m_others; ///< the bus's other names whose nets the sheet uses
    };

    std::vector<WANTED> wanted;

    for( const auto& [first, bus] : buses )
    {
        // only what goes through a port or sheet entry has to be carried from sheet to sheet
        if( std::none_of( bus.begin(), bus.end(),
                          []( const NAMED* aName )
                          {
                              return aName->m_isPort;
                          } ) )
        {
            continue;
        }

        // the bus's own name is what a net label or port calls it, rather than a sheet entry
        const NAMED* chief = bus.front();

        for( const NAMED* name : bus )
        {
            if( chief->m_item->Type() == SCH_SHEET_PIN_T && name->m_item->Type() != SCH_SHEET_PIN_T )
                chief = name;
        }

        const GROUP_NAME& chosen = chief->m_name;
        const wxString    title = UnescapeString( dynamic_cast<const EDA_TEXT*>( chief->m_item )->GetText() );
        bool              canHold = true;

        for( const NAMED* name : bus )
            canHold = canHold && isSameNets( name->m_name.m_entries, chosen.m_entries );

        for( const wxString& entry : chosen.m_entries )
            canHold = canHold && entry.find_first_of( wxS( ",=|" ) ) == wxString::npos;

        if( !canHold )
        {
            harnesses.m_notKept[wxString::Format( wxS( "group bus %s (not written as a signal harness: its nets "
                                                       "do not join from sheet to sheet)" ),
                                                  title )]++;
            continue;
        }

        const wxString type = aTypes.Add( chosen.m_type, chosen.m_entries );

        std::map<int, std::vector<const NAMED*>> byPiece;

        for( const NAMED* name : bus )
        {
            byPiece[name->m_piece].push_back( name );

            const wxString& prefix = name->m_name.m_prefix;

            if( name->m_item->Type() == SCH_SHEET_PIN_T || name->m_isPort )
                harnesses.m_names[name->m_item] = { prefix.IsEmpty() ? type : prefix, type };
            else
                harnesses.m_names[name->m_item] = { prefix, type };
        }

        // Are the members used on this sheet, and under which of the bus's names
        std::map<wxString, const GROUP_NAME*> used;

        for( const NAMED* name : bus )
        {
            for( const wxString& entry : name->m_name.m_entries )
            {
                const wxString net = name->m_name.netName( entry );

                if( netLabels.count( net ) )
                    used.emplace( name->m_name.m_prefix, &name->m_name );

                for( const auto& [namer, text] : namers )
                {
                    if( text == net )
                    {
                        used.emplace( name->m_name.m_prefix, &name->m_name );
                        harnesses.m_memberNamers.insert( namer );
                    }
                }
            }
        }

        // KiCad gives each net of the bus a name under each of the bus's names: a connector says all that are used
        std::vector<const GROUP_NAME*> others;

        for( const auto& [prefix, name] : used )
        {
            if( prefix != chosen.m_prefix )
                others.push_back( name );
        }

        for( const NAMED* name : bus )
        {
            for( const wxString& entry : name->m_name.m_entries )
                harnesses.m_members[name->m_item].push_back( name->m_name.netName( entry ) );
        }

        const bool needsConnectors = !used.empty() || byPiece.size() > 1;

        for( const auto& [piece, inPiece] : byPiece )
        {
            for( const SCH_LINE* line : pieces.LinesOf( piece ) )
            {
                harnesses.m_lines.insert( line );

                for( const SCH_ITEM* item : aScreen.OfType( SCH_BUS_WIRE_ENTRY_T ) )
                {
                    const SCH_BUS_WIRE_ENTRY* entry = static_cast<const SCH_BUS_WIRE_ENTRY*>( item );

                    for( const VECTOR2I& point : entry->GetConnectionPoints() )
                    {
                        if( IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), point ) )
                            harnesses.m_busEntries.insert( entry );
                    }
                }
            }

            if( needsConnectors )
                wanted.push_back( { &chosen, type, piece, inPiece.front()->m_item->GetPosition(), others } );
        }
    }

    std::vector<wxString> untied;

    harnesses.m_joinLabels = AltiumJoinLabels( aScreen, aPortLabels, harnesses.m_memberNamers, &untied );

    for( const wxString& name : untied )
    {
        harnesses.m_notKept[wxString::Format( wxS( "bus %s (no room to label it: Altium does not join its nets to "
                                                   "the wires)" ),
                                              name )]++;
    }

    // a harness is joined by its connectors
    std::erase_if( harnesses.m_joinLabels,
                   [&]( const ALTIUM_JOIN_LABEL& aLabel )
                   {
                       return harnesses.m_names.count( aLabel.m_port ) > 0;
                   } );

    // Two names on one bus are two lists of members to Altium, which KiCad matches by position into one
    std::map<int, std::set<wxString>> busNames;
    std::set<int>                     carried;

    for( const ALTIUM_JOIN_LABEL& label : harnesses.m_joinLabels )
    {
        if( AltiumIsBusName( label.m_text ) )
            busNames[pieces.PieceOf( label.m_port )].insert( AltiumBusName( label.m_text ) );
    }

    for( const SCH_ITEM* name : pieces.Names() )
    {
        if( harnesses.m_names.count( name ) || !AltiumIsBusName( textOf( name ) ) )
            continue;

        const bool isConnector = name->Type() == SCH_SHEET_PIN_T
                                 || std::find( aPortLabels.begin(), aPortLabels.end(), name ) != aPortLabels.end();

        if( isConnector )
            carried.insert( pieces.PieceOf( name ) );
        else
            busNames[pieces.PieceOf( name )].insert( AltiumBusName( textOf( name ) ) );
    }

    for( const auto& [busPiece, namesOnIt] : busNames )
    {
        if( namesOnIt.size() < 2 || !carried.count( busPiece ) )
            continue;

        // two ranges of one length join by position in Altium as in KiCad
        std::set<size_t> lengths;

        for( const wxString& name : namesOnIt )
            lengths.insert( membersOf( name ).size() );

        if( lengths.size() == 1 && !lengths.count( 0 ) )
            continue;

        wxString list;

        for( const wxString& name : namesOnIt )
            list << ( list.IsEmpty() ? wxS( "" ) : wxS( ", " ) ) << name;

        harnesses.m_notKept[wxString::Format( wxS( "bus labeled %s (Altium may not join the nets of two names)" ),
                                              list )]++;
    }

    // the ports first: the connectors and their lines keep clear of them
    setPortWidths( harnesses, aScreen, aPortLabels, wires, pieces );

    CONNECTOR_ROOM room( aScreen );
    HARNESS_ROUTER router( aScreen, pieces );

    // A port connects at its far end too, and no line runs through its drawing
    for( const auto& [port, width] : harnesses.m_portWidths )
    {
        BOX2I body( port->GetPosition(), farEndOf( port, width ) - port->GetPosition() );
        router.Block( body.Normalize() );
        room.Take( body );
    }

    // of each connector, the ends of its bus and the lines they are of
    std::vector<std::pair<std::vector<VECTOR2I>, std::set<const SCH_LINE*>>> toRoute;

    for( const auto& [name, type, piece, nameAt, others] : wanted )
    {
        const GROUP_NAME&     chosen = *name;
        std::vector<VECTOR2I> ends;

        for( const SCH_LINE* line : pieces.LinesOf( piece ) )
        {
            ends.push_back( line->GetStartPoint() );
            ends.push_back( line->GetEndPoint() );
        }

        if( ends.empty() )
            ends.push_back( nameAt );

        ALTIUM_HARNESS_CONNECTOR connector;
        connector.m_type = type;
        connector.m_entries = chosen.m_entries;
        connector.m_busName = chosen.m_prefix;

        size_t entryLength = 0;
        size_t netLength = 0;

        for( const wxString& entry : chosen.m_entries )
        {
            connector.m_netNames.push_back( { chosen.netName( entry ) } );

            for( const GROUP_NAME* other : others )
                connector.m_netNames.back().push_back( other->netName( entry ) );

            entryLength = std::max( entryLength, entry.length() );

            for( const wxString& net : connector.m_netNames.back() )
                netLength = std::max( netLength, net.length() );
        }

        const int pitch = schIUScale.MilsToIU( 100 );

        auto wholePitches = [&]( size_t aCharacters, int aLeast )
        {
            const int width = static_cast<int>( aCharacters ) * schIUScale.MilsToIU( 60 ) + pitch;
            return std::max( aLeast, ( width + pitch - 1 ) / pitch * pitch );
        };

        // each of an entry's names has its share of the wire
        connector.m_stubLength = wholePitches( netLength, 2 * pitch ) * static_cast<int>( others.size() + 1 );
        connector.m_size = VECTOR2I( wholePitches( entryLength + 2, 5 * pitch ),
                                     static_cast<int>( chosen.m_entries.size() + 1 ) * pitch );

        const VECTOR2I footprint( connector.m_stubLength + connector.m_size.x + 2 * pitch, connector.m_size.y );
        const VECTOR2I place = room.Place( footprint, ends.front() );

        connector.m_position = place + VECTOR2I( connector.m_stubLength, 0 );
        router.Block( BOX2I( place, VECTOR2I( connector.m_stubLength + connector.m_size.x, connector.m_size.y ) ) );
        toRoute.emplace_back(
                ends, std::set<const SCH_LINE*>( pieces.LinesOf( piece ).begin(), pieces.LinesOf( piece ).end() ) );
        harnesses.m_connectors.push_back( connector );
    }

    // once every connector has its place, so that no line runs through one
    for( size_t i = 0; i < harnesses.m_connectors.size(); i++ )
    {
        ALTIUM_HARNESS_CONNECTOR& connector = harnesses.m_connectors[i];
        const VECTOR2I            primary( connector.m_size.x, schIUScale.MilsToIU( 100 ) );

        // onto the grid of the bus, which the router walks and which the drawing need not have kept to
        const int      step = schIUScale.MilsToIU( 50 );
        const VECTOR2I off = toRoute[i].first.front() - connector.m_position - primary;
        connector.m_position += VECTOR2I( off.x % step, off.y % step );

        connector.m_line = router.Route( connector.m_position + primary, toRoute[i].first, toRoute[i].second );
        router.Add( connector.m_line );
    }

    return harnesses;
}
