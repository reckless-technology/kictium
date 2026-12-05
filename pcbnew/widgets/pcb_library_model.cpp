/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "pcb_library_model.h"

#include <board_item.h>
#include <eda_shape.h>
#include <footprint.h>
#include <lset.h>
#include <pad.h>
#include <pcb_3d_body.h>
#include <pcb_dimension.h>
#include <pcb_shape.h>
#include <pcb_point.h>
#include <pcb_text.h>
#include <zone.h>
#include <wx/intl.h>


wxString PcbLibraryPrimitiveType( const BOARD_ITEM& aItem )
{
    switch( aItem.Type() )
    {
    case PCB_PAD_T: return _( "Pad" );
    case PCB_TEXT_T: return _( "String" );
    case PCB_TEXTBOX_T: return _( "Text Frame" );
    case PCB_TABLE_T: return _( "Table" );
    case PCB_REFERENCE_IMAGE_T: return _( "Image" );
    case PCB_BARCODE_T: return _( "Barcode" );
    case PCB_POINT_T: return _( "Point" );
    case PCB_3D_BODY_T: return _( "3D Body" );
    case PCB_ZONE_T: return static_cast<const ZONE&>( aItem ).GetIsRuleArea() ? _( "Keepout" ) : _( "Region" );

    case PCB_DIM_ALIGNED_T:
    case PCB_DIM_ORTHOGONAL_T:
    case PCB_DIM_RADIAL_T:
    case PCB_DIM_CENTER_T:
    case PCB_DIM_LEADER_T: return _( "Dimension" );

    case PCB_SHAPE_T:
        switch( static_cast<const PCB_SHAPE&>( aItem ).GetShape() )
        {
        case SHAPE_T::SEGMENT: return _( "Track" );
        case SHAPE_T::ARC:
        case SHAPE_T::CIRCLE: return _( "Arc" );
        case SHAPE_T::RECTANGLE: return _( "Rectangle" );
        case SHAPE_T::POLY: return _( "Region" );
        case SHAPE_T::BEZIER: return _( "Bezier" );
        case SHAPE_T::ELLIPSE:
        case SHAPE_T::ELLIPSE_ARC: return _( "Ellipse" );
        default: return _( "Graphic" );
        }

    default: return wxEmptyString;
    }
}


/// The primitives of \a aFootprint, in the order the list shows them.
static std::vector<const BOARD_ITEM*> primitivesOf( const FOOTPRINT& aFootprint )
{
    std::vector<const BOARD_ITEM*> items;

    for( const PAD* pad : aFootprint.Pads() )
        items.push_back( pad );

    for( const BOARD_ITEM* item : aFootprint.GraphicalItems() )
        items.push_back( item );

    for( const PCB_POINT* point : aFootprint.Points() )
        items.push_back( point );

    for( const ZONE* zone : aFootprint.Zones() )
        items.push_back( zone );

    for( const PCB_3D_BODY* body : aFootprint.Bodies() )
        items.push_back( body );

    return items;
}


int PcbLibraryPadCount( const FOOTPRINT& aFootprint )
{
    return static_cast<int>( aFootprint.Pads().size() );
}


int PcbLibraryPrimitiveCount( const FOOTPRINT& aFootprint )
{
    return static_cast<int>( primitivesOf( aFootprint ).size() );
}


PCB_LIBRARY_FOOTPRINT_ROW PcbLibraryFootprintRow( const FOOTPRINT& aFootprint )
{
    PCB_LIBRARY_FOOTPRINT_ROW row;

    row.m_name = aFootprint.GetFPID().GetLibItemName().wx_str();
    row.m_padCount = PcbLibraryPadCount( aFootprint );
    row.m_primitiveCount = PcbLibraryPrimitiveCount( aFootprint );

    return row;
}


std::vector<PCB_LIBRARY_PRIMITIVE_ROW> PcbLibraryPrimitiveRows( const FOOTPRINT& aFootprint )
{
    std::vector<PCB_LIBRARY_PRIMITIVE_ROW> rows;

    for( const BOARD_ITEM* item : primitivesOf( aFootprint ) )
    {
        PCB_LIBRARY_PRIMITIVE_ROW row;

        row.m_type = PcbLibraryPrimitiveType( *item );
        row.m_uuid = item->m_Uuid;

        if( const PAD* pad = dynamic_cast<const PAD*>( item ) )
        {
            LSET layers = pad->GetLayerSet();

            row.m_name = pad->GetNumber();

            VECTOR2I size = pad->GetSize( pad->GetPrincipalLayer() );
            row.m_xSize = size.x;
            row.m_ySize = size.y;

            if( layers.test( F_Cu ) && layers.test( B_Cu ) )
                row.m_layer = _( "MultiLayer" );
            else
                row.m_layer = item->GetLayerName( pad->GetPrincipalLayer() );
        }
        else
        {
            if( const PCB_TEXT* text = dynamic_cast<const PCB_TEXT*>( item ) )
                row.m_name = text->GetText();
            else if( const ZONE* zone = dynamic_cast<const ZONE*>( item ) )
                row.m_name = zone->GetZoneName();

            BOX2I box = item->GetBoundingBox();

            row.m_xSize = box.GetWidth();
            row.m_ySize = box.GetHeight();
            row.m_layer = item->GetLayerName();
        }

        rows.push_back( row );
    }

    return rows;
}


/// Whether \a aText matches \a aPattern from the start of both, with \c * and \c ? as wildcards (both lower case).
static bool wildcardMatchesFromStart( const wxString& aPattern, size_t aPatternAt, const wxString& aText,
                                      size_t aTextAt )
{
    while( aPatternAt < aPattern.length() )
    {
        wxUniChar patternChar = aPattern[aPatternAt];

        if( patternChar == '*' )
        {
            for( size_t skip = aTextAt; skip <= aText.length(); ++skip )
            {
                if( wildcardMatchesFromStart( aPattern, aPatternAt + 1, aText, skip ) )
                    return true;
            }

            return false;
        }

        if( aTextAt >= aText.length() )
            return false;

        if( patternChar != '?' && patternChar != aText[aTextAt] )
            return false;

        ++aPatternAt;
        ++aTextAt;
    }

    return aTextAt == aText.length();
}


bool PcbLibraryMaskMatches( const wxString& aMask, const wxString& aName )
{
    if( aMask.empty() )
        return true;

    wxString mask = aMask.Lower();
    wxString name = aName.Lower();

    // A mask with no wildcard matches anywhere in the name, as typing a word into a filter box does
    if( mask.find_first_of( wxS( "*?" ) ) == wxString::npos )
        return name.find( mask ) != wxString::npos;

    return wildcardMatchesFromStart( mask, 0, name, 0 );
}


std::vector<int> PcbLibraryMaskedIndexes( const wxString& aMask, const std::vector<wxString>& aNames )
{
    std::vector<int> indexes;

    for( size_t ii = 0; ii < aNames.size(); ++ii )
    {
        if( PcbLibraryMaskMatches( aMask, aNames[ii] ) )
            indexes.push_back( static_cast<int>( ii ) );
    }

    return indexes;
}


std::vector<wxString> PcbLibraryFootprintColumns()
{
    return { _( "Name" ), _( "Pads" ), _( "Primitives" ) };
}


std::vector<wxString> PcbLibraryPrimitiveColumns()
{
    return { _( "Type" ), _( "Name" ), _( "X-Size" ), _( "Y-Size" ), _( "Layer" ) };
}
