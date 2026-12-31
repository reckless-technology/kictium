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
#include <set>

#include <base_units.h>
#include <sch_connection.h>
#include <sch_junction.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <string_utils.h>
#include <trigo.h>


static const int GRID_STEP = schIUScale.MilsToIU( 50 );


ALTIUM_SHEET_PIECES::ALTIUM_SHEET_PIECES( const SCH_SCREEN& aScreen, bool aIsBus )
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

    for( size_t i = 0; i < m_lines.size(); i++ )
    {
        for( size_t j = i + 1; j < m_lines.size(); j++ )
        {
            const SCH_LINE* first = m_lines[i];
            const SCH_LINE* second = m_lines[j];
            bool            isJoined =
                    first->GetStartPoint() == second->GetStartPoint() || first->GetStartPoint() == second->GetEndPoint()
                    || first->GetEndPoint() == second->GetStartPoint() || first->GetEndPoint() == second->GetEndPoint();

            for( const VECTOR2I& junction : junctions )
                isJoined = isJoined || ( isOn( junction, first ) && isOn( junction, second ) );

            if( isJoined )
                join( m_nodes[first], m_nodes[second] );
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
        for( const SCH_ITEM* item : aScreen.Items().OfType( SCH_SYMBOL_T ) )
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
static ALTIUM_JOIN_LABEL placeLabel( const SCH_SCREEN& aScreen, const ALTIUM_SHEET_PIECES& aPieces,
                                     const SCH_ITEM* aPort )
{
    ALTIUM_JOIN_LABEL label{ textOf( aPort ), aPort->GetPosition(), false, aPort };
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

            BOX2I box = isVertical ? BOX2I( point - VECTOR2I( height, length ), VECTOR2I( height, length ) )
                                   : BOX2I( point - VECTOR2I( 0, height ), VECTOR2I( length, height ) );
            box.Inflate( -schIUScale.MilsToIU( 5 ) );

            int covered = 0;

            for( const SCH_ITEM* other : aScreen.Items().Overlapping( box ) )
            {
                if( other->Type() != SCH_LINE_T && other->Type() != SCH_JUNCTION_T
                    && other->GetBoundingBox().Intersects( box ) )
                {
                    covered++;
                }
            }

            // beside the port rather than on it, and as near to it as there is room
            const int64_t distance = ( point - aPort->GetPosition() ).EuclideanNorm();
            const int64_t cost =
                    int64_t( covered ) * 1000000000 + distance + ( distance < 2 * GRID_STEP ? 100000000 : 0 );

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


std::vector<ALTIUM_JOIN_LABEL> AltiumJoinLabels( const SCH_SCREEN&                   aScreen,
                                                 const std::vector<const SCH_ITEM*>& aPortLabels )
{
    std::vector<ALTIUM_JOIN_LABEL> labels;

    for( bool isBus : { false, true } )
    {
        ALTIUM_SHEET_PIECES pieces( aScreen, isBus );

        // Ports, in the order of the file they end in. A sheet entry is not joined to anything by its name
        std::vector<const SCH_ITEM*> ports;

        for( const SCH_ITEM* name : pieces.Names() )
        {
            if( std::find( aPortLabels.begin(), aPortLabels.end(), name ) != aPortLabels.end() )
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
            if( SCH_CONNECTION::IsBusLabel( text ) != isBus || labelled.count( { piece, text } ) )
                continue;

            // KiCad makes one net of one name on a sheet, whatever kinds of label carry it
            bool isJoinedByName = std::any_of( pieces.Names().begin(), pieces.Names().end(),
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
    }

    return labels;
}
