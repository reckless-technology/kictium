/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "pcb_board_shape.h"

#include <algorithm>
#include <set>

#include <board.h>
#include <board_design_settings.h>
#include <commit.h>
#include <convert_shape_list_to_polygon.h>
#include <pcb_shape.h>


namespace
{
bool isBoardLevel( const PCB_SHAPE* aShape, const BOARD& aBoard )
{
    return aShape && aShape->GetParent() == &aBoard && !aShape->IsProxyItem();
}


bool isEdgeCutsShape( const BOARD_ITEM* aItem, const BOARD& aBoard )
{
    return aItem->Type() == PCB_SHAPE_T && aItem->GetLayer() == Edge_Cuts && aItem->GetParent() == &aBoard;
}


bool isClosedShape( const PCB_SHAPE* aShape )
{
    return aShape->IsClosed();
}
} // namespace


std::vector<PCB_SHAPE*> ShapesForBoardShape( const std::vector<PCB_SHAPE*>& aSelected, wxString* aError )
{
    std::vector<PCB_SHAPE*> closed;
    std::vector<PCB_SHAPE*> open;

    for( PCB_SHAPE* shape : aSelected )
    {
        // A shape of a footprint is not part of the board shape, and text boxes and tables are not PCB_SHAPEs
        if( !shape || !shape->GetParent() || shape->GetParent()->Type() != PCB_T || shape->IsProxyItem() )
            continue;

        ( isClosedShape( shape ) ? closed : open ).push_back( shape );
    }

    if( !open.empty() )
    {
        // Lines and arcs count only when together they close into outlines
        SHAPE_POLY_SET          outlines;
        std::vector<PCB_SHAPE*> chain = open;
        bool                    isOpenContour = false;
        OUTLINE_ERROR_HANDLER   handler = [&]( const wxString&, BOARD_ITEM*, BOARD_ITEM*, const VECTOR2I& )
        {
            isOpenContour = true;
        };

        const bool isConverted = ConvertOutlineToPolygon( chain, outlines, pcbIUScale.mmToIU( 0.005 ),
                                                          pcbIUScale.mmToIU( 0.01 ), true, &handler );

        if( !isConverted || isOpenContour || outlines.OutlineCount() == 0 )
        {
            if( aError )
                *aError = _( "The selected lines and arcs do not form a closed shape." );

            return {};
        }
    }

    std::vector<PCB_SHAPE*> usable = closed;
    usable.insert( usable.end(), open.begin(), open.end() );

    if( usable.empty() && aError )
        *aError = _(
                "Select closed graphic shapes first: a rectangle, a circle, a polygon, or lines and arcs that close." );

    return usable;
}


BOARD_SHAPE_RESULT DefineBoardShape( BOARD& aBoard, const std::vector<PCB_SHAPE*>& aSelected, BOARD_SHAPE_MODE aMode,
                                     COMMIT& aCommit )
{
    BOARD_SHAPE_RESULT result;

    std::vector<PCB_SHAPE*> boardLevel;

    for( PCB_SHAPE* shape : aSelected )
    {
        if( isBoardLevel( shape, aBoard ) )
            boardLevel.push_back( shape );
    }

    const std::vector<PCB_SHAPE*> usable = ShapesForBoardShape( boardLevel, &result.m_error );

    if( usable.empty() )
        return result;

    const std::set<PCB_SHAPE*> chosen( usable.begin(), usable.end() );
    const int                  edgeWidth = aBoard.GetDesignSettings().GetLineThickness( Edge_Cuts );

    if( aMode == BOARD_SHAPE_MODE::REPLACE_OUTLINE )
    {
        std::vector<BOARD_ITEM*> old;

        for( BOARD_ITEM* item : aBoard.Drawings() )
        {
            if( isEdgeCutsShape( item, aBoard ) && !chosen.count( static_cast<PCB_SHAPE*>( item ) ) )
                old.push_back( item );
        }

        for( BOARD_ITEM* item : old )
        {
            aCommit.Remove( item );
            ++result.m_removed;
        }
    }

    for( PCB_SHAPE* shape : usable )
    {
        aCommit.Modify( shape );
        shape->SetLayer( Edge_Cuts );
        shape->SetFilled( false );
        shape->SetWidth( edgeWidth );
        ++result.m_changed;
    }

    return result;
}


BOARD_SHAPE_RESULT CreatePrimitivesFromBoardShape( BOARD& aBoard, PCB_LAYER_ID aLayer, COMMIT& aCommit )
{
    BOARD_SHAPE_RESULT result;

    if( aLayer == Edge_Cuts || aLayer == UNDEFINED_LAYER )
    {
        result.m_error = _( "Choose a layer other than Edge.Cuts for the primitives." );
        return result;
    }

    std::vector<BOARD_ITEM*> edge;

    for( BOARD_ITEM* item : aBoard.Drawings() )
    {
        if( isEdgeCutsShape( item, aBoard ) )
            edge.push_back( item );
    }

    if( edge.empty() )
    {
        result.m_error = _( "The board has no shape: there is nothing on Edge.Cuts." );
        return result;
    }

    for( BOARD_ITEM* item : edge )
    {
        BOARD_ITEM* copy = item->Duplicate( false );
        copy->SetLayer( aLayer );
        aCommit.Add( copy );
        ++result.m_changed;
    }

    return result;
}


BOARD_SHAPE_RESULT RedefineBoardShape( BOARD& aBoard, PCB_SHAPE* aOutline, COMMIT& aCommit )
{
    BOARD_SHAPE_RESULT result;

    if( !aOutline || aOutline->GetLayer() != Edge_Cuts || !aOutline->IsClosed() )
    {
        result.m_error = _( "The new board shape must be a closed outline on Edge.Cuts." );
        return result;
    }

    for( PCB_SHAPE* shape : BoardShapeItems( aBoard ) )
    {
        if( shape == aOutline )
            continue;

        aCommit.Remove( shape );
        ++result.m_removed;
    }

    aCommit.Add( aOutline );
    ++result.m_changed;
    return result;
}


std::vector<PCB_SHAPE*> BoardShapeItems( BOARD& aBoard )
{
    std::vector<PCB_SHAPE*> items;

    for( BOARD_ITEM* item : aBoard.Drawings() )
    {
        if( isEdgeCutsShape( item, aBoard ) )
            items.push_back( static_cast<PCB_SHAPE*>( item ) );
    }

    return items;
}


PCB_LAYER_ID PrimitivesTargetLayer( PCB_LAYER_ID aActiveLayer )
{
    const bool isUserLayer = aActiveLayer == Dwgs_User || aActiveLayer == Cmts_User || aActiveLayer == Eco1_User
                             || aActiveLayer == Eco2_User || ( aActiveLayer >= User_1 && aActiveLayer <= User_45 );

    return isUserLayer ? aActiveLayer : Dwgs_User;
}
