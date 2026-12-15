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
#include "footprint_library_diff.h"

#include <memory>

#include <wx/intl.h>

#include <board.h>
#include <drc/library_parity_compare.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_shape.h>
#include <units_provider.h>
#include <zone.h>


int FOOTPRINT_LIBRARY_DIFF::CountOnLayer( PCB_LAYER_ID aLayer ) const
{
    int count = 0;

    for( const FOOTPRINT_DIFF_PRIMITIVE& primitive : m_primitives )
    {
        if( primitive.m_layers.Contains( aLayer ) )
            ++count;
    }

    return count;
}


int FOOTPRINT_LIBRARY_DIFF::CountPadHoles() const
{
    int count = 0;

    for( const FOOTPRINT_DIFF_PRIMITIVE& primitive : m_primitives )
    {
        if( primitive.m_hasHole )
            ++count;
    }

    return count;
}


std::vector<PCB_LAYER_ID> FOOTPRINT_LIBRARY_DIFF::LayersWithDifferences() const
{
    LSET layers;

    for( const FOOTPRINT_DIFF_PRIMITIVE& primitive : m_primitives )
        layers |= primitive.m_layers;

    std::vector<PCB_LAYER_ID> ordered;

    for( PCB_LAYER_ID layer : layers.Seq() )
        ordered.push_back( layer );

    return ordered;
}


namespace
{

wxString shapeObjectType( const PCB_SHAPE& aShape )
{
    switch( aShape.GetShape() )
    {
    case SHAPE_T::SEGMENT: return aShape.IsOnCopperLayer() ? _( "Track" ) : _( "Line" );
    case SHAPE_T::ARC: return _( "Arc" );
    case SHAPE_T::CIRCLE: return _( "Circle" );
    case SHAPE_T::RECTANGLE: return _( "Rectangle" );
    case SHAPE_T::POLY: return _( "Region" );
    case SHAPE_T::BEZIER: return _( "Bezier" );
    default: return _( "Graphic" );
    }
}


wxString layerText( const BOARD_ITEM& aItem, const BOARD* aBoard )
{
    // A through-hole pad is on every copper layer, which Altium names the Multi-Layer
    if( aItem.Type() == PCB_PAD_T && static_cast<const PAD&>( aItem ).HasHole()
        && static_cast<const PAD&>( aItem ).GetLayerSet().Contains( F_Cu )
        && static_cast<const PAD&>( aItem ).GetLayerSet().Contains( B_Cu ) )
    {
        return _( "Multi-Layer" );
    }

    wxString text;

    for( PCB_LAYER_ID layer : aItem.GetLayerSet().Seq() )
    {
        if( !text.IsEmpty() )
            text << wxS( ", " );

        text << ( aBoard ? aBoard->GetLayerName( layer ) : LSET::Name( layer ) );
    }

    return text;
}


FOOTPRINT_DIFF_PRIMITIVE describe( const BOARD_ITEM& aItem, FOOTPRINT_DIFF_SIDE aSide, const BOARD* aBoard,
                                   UNITS_PROVIDER& aUnits )
{
    FOOTPRINT_DIFF_PRIMITIVE primitive{
        aSide, wxString(), wxString(), wxString(), aItem.GetLayerSet(), false, aItem.GetBoundingBox()
    };

    if( aItem.Type() == PCB_PAD_T )
    {
        const PAD& pad = static_cast<const PAD&>( aItem );
        primitive.m_objectType = _( "Pad" );
        primitive.m_identifier = pad.GetNumber();
        primitive.m_hasHole = pad.HasHole();
    }
    else if( aItem.Type() == PCB_SHAPE_T )
    {
        primitive.m_objectType = shapeObjectType( static_cast<const PCB_SHAPE&>( aItem ) );
    }
    else
    {
        primitive.m_objectType = _( "Rule Area" );
    }

    primitive.m_detail =
            wxString::Format( wxS( "%s: %s on %s" ), aSide == FOOTPRINT_DIFF_SIDE::BOARD ? _( "PCB" ) : _( "Library" ),
                              aItem.GetItemDescription( &aUnits, false ), layerText( aItem, aBoard ) );
    return primitive;
}


bool isIncluded( const FOOTPRINT_DIFF_PRIMITIVE& aPrimitive, const FOOTPRINT_DIFF_LAYERS& aLayers )
{
    return ( aPrimitive.m_layers & aLayers.m_layers ).any() || ( aPrimitive.m_hasHole && aLayers.m_isPadHolesIncluded );
}


/**
 * Pair the board's items with the library's that are the same, each library item used once; the items of either copy
 * left unpaired differ. aIsDifferent is the library parity check's comparison of a board item with a library item.
 */
template <typename ITEM, typename DIFFERS>
void pairItems( const std::vector<ITEM*>& aBoardItems, const std::vector<ITEM*>& aLibraryItems, DIFFERS aIsDifferent,
                std::vector<const ITEM*>& aBoardLeft, std::vector<const ITEM*>& aLibraryLeft )
{
    std::vector<bool> isLibraryPaired( aLibraryItems.size(), false );

    for( const ITEM* boardItem : aBoardItems )
    {
        bool isPaired = false;

        for( size_t ii = 0; ii < aLibraryItems.size() && !isPaired; ++ii )
        {
            if( !isLibraryPaired[ii] && !aIsDifferent( *boardItem, *aLibraryItems[ii] ) )
            {
                isLibraryPaired[ii] = true;
                isPaired = true;
            }
        }

        if( !isPaired )
            aBoardLeft.push_back( boardItem );
    }

    for( size_t ii = 0; ii < aLibraryItems.size(); ++ii )
    {
        if( !isLibraryPaired[ii] )
            aLibraryLeft.push_back( aLibraryItems[ii] );
    }
}


std::vector<PCB_SHAPE*> shapesOf( const FOOTPRINT& aFootprint )
{
    std::vector<PCB_SHAPE*> shapes;

    for( BOARD_ITEM* item : aFootprint.GraphicalItems() )
    {
        if( item->Type() == PCB_SHAPE_T )
            shapes.push_back( static_cast<PCB_SHAPE*>( item ) );
    }

    return shapes;
}

} // namespace


FOOTPRINT_LIBRARY_DIFF DiffFootprintWithLibrary( FOOTPRINT& aBoardFootprint, const FOOTPRINT& aLibraryFootprint,
                                                 const FOOTPRINT_DIFF_LAYERS& aLayers, UNITS_PROVIDER& aUnits )
{
    BOARD* board = aBoardFootprint.GetBoard();

    // The library copy, placed, turned and flipped as the board's, so that both are compared and shown on the board
    std::unique_ptr<FOOTPRINT> library( static_cast<FOOTPRINT*>( aLibraryFootprint.Clone() ) );
    library->SetParent( board );

    if( aBoardFootprint.IsFlipped() != library->IsFlipped() )
        library->Flip( { 0, 0 }, FLIP_DIRECTION::TOP_BOTTOM );

    if( aBoardFootprint.GetOrientation() != library->GetOrientation() )
        library->SetOrientation( aBoardFootprint.GetOrientation() );

    library->SetPosition( aBoardFootprint.GetPosition() );

    for( BOARD_ITEM* item : library->GraphicalItems() )
        item->NormalizeForCompare();

    // The board copy, normalized as the library copy is, out of the board as the library parity check keeps it
    std::unique_ptr<FOOTPRINT> boardCopy = std::make_unique<FOOTPRINT>( aBoardFootprint );
    boardCopy->SetParentGroup( nullptr );
    boardCopy->SetParent( nullptr );

    if( board )
        board->UncacheItemSubtreeById( *boardCopy );

    for( BOARD_ITEM* item : boardCopy->GraphicalItems() )
        item->NormalizeForCompare();

    // Neither copy may stay parented when it goes, or it would change the board's timestamp
    library->SetParent( nullptr );

    FOOTPRINT_LIBRARY_DIFF diff;

    auto add = [&]( const BOARD_ITEM& aItem, FOOTPRINT_DIFF_SIDE aSide )
    {
        FOOTPRINT_DIFF_PRIMITIVE primitive = describe( aItem, aSide, board, aUnits );

        if( isIncluded( primitive, aLayers ) )
            diff.m_primitives.push_back( primitive );
    };

    std::vector<const PAD*> boardPads, libraryPads;
    pairItems<PAD>(
            std::vector<PAD*>( boardCopy->Pads().begin(), boardCopy->Pads().end() ),
            std::vector<PAD*>( library->Pads().begin(), library->Pads().end() ),
            []( const PAD& aBoard, const PAD& aLibrary )
            {
                return padNeedsUpdate( &aBoard, &aLibrary, nullptr );
            },
            boardPads, libraryPads );

    std::vector<const PCB_SHAPE*> boardShapes, libraryShapes;
    pairItems<PCB_SHAPE>(
            shapesOf( *boardCopy ), shapesOf( *library ),
            []( const PCB_SHAPE& aBoard, const PCB_SHAPE& aLibrary )
            {
                return shapeNeedsUpdate( aBoard, aLibrary );
            },
            boardShapes, libraryShapes );

    std::vector<const ZONE*> boardZones, libraryZones;
    pairItems<ZONE>(
            std::vector<ZONE*>( boardCopy->Zones().begin(), boardCopy->Zones().end() ),
            std::vector<ZONE*>( library->Zones().begin(), library->Zones().end() ),
            []( const ZONE& aBoard, const ZONE& aLibrary )
            {
                return zoneNeedsUpdate( &aBoard, &aLibrary, nullptr );
            },
            boardZones, libraryZones );

    for( const PAD* pad : boardPads )
        add( *pad, FOOTPRINT_DIFF_SIDE::BOARD );

    for( const PCB_SHAPE* shape : boardShapes )
        add( *shape, FOOTPRINT_DIFF_SIDE::BOARD );

    for( const ZONE* zone : boardZones )
        add( *zone, FOOTPRINT_DIFF_SIDE::BOARD );

    for( const PAD* pad : libraryPads )
        add( *pad, FOOTPRINT_DIFF_SIDE::LIBRARY );

    for( const PCB_SHAPE* shape : libraryShapes )
        add( *shape, FOOTPRINT_DIFF_SIDE::LIBRARY );

    for( const ZONE* zone : libraryZones )
        add( *zone, FOOTPRINT_DIFF_SIDE::LIBRARY );

    return diff;
}
