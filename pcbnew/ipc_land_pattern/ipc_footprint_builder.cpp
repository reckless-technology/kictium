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

#include "ipc_footprint_builder.h"

#include <algorithm>
#include <cmath>

#include <base_units.h>
#include <geometry/eda_angle.h>
#include <footprint.h>
#include <layer_ids.h>
#include <lset.h>
#include <pad.h>
#include <padstack.h>
#include <pcb_shape.h>
#include <pcb_text.h>
#include <stroke_params.h>

using namespace IPC7351;

namespace
{

int toIU( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


VECTOR2I toPoint( const LAND_POINT& aPoint )
{
    return VECTOR2I( toIU( aPoint.m_x ), toIU( aPoint.m_y ) );
}


void addLines( FOOTPRINT& aFootprint, const std::vector<LAND_LINE>& aLines, PCB_LAYER_ID aLayer, double aWidth )
{
    for( const LAND_LINE& line : aLines )
    {
        PCB_SHAPE* shape = new PCB_SHAPE( &aFootprint, SHAPE_T::SEGMENT );

        shape->SetStart( toPoint( line.m_start ) );
        shape->SetEnd( toPoint( line.m_end ) );
        shape->SetStroke( STROKE_PARAMS( toIU( aWidth ), LINE_STYLE::SOLID ) );
        shape->SetLayer( aLayer );

        aFootprint.Add( shape, ADD_MODE::APPEND );
    }
}

}  // anonymous namespace


void PopulateFootprintFromLandPattern( FOOTPRINT& aFootprint, const LAND_PATTERN& aPattern )
{
    aFootprint.SetAttributes( FP_SMD );
    aFootprint.SetLibDescription( wxString::FromUTF8( aPattern.m_description ) );
    aFootprint.SetKeywords( wxString::FromUTF8( aPattern.m_keywords ) );

    for( const LAND_PAD& landPad : aPattern.m_pads )
    {
        PAD* pad = new PAD( &aFootprint );

        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetPadstackMode( PADSTACK::MODE::NORMAL );
        pad->SetNumber( wxString::FromUTF8( landPad.m_number ) );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( toIU( landPad.m_width ), toIU( landPad.m_height ) ) );
        pad->SetPosition( VECTOR2I( toIU( landPad.m_x ), toIU( landPad.m_y ) ) );

        switch( landPad.m_kind )
        {
        case LAND_PAD::KIND::SIGNAL:
        {
            // The house style's rounded corners: a quarter of the short side, at most 0.25 mm
            const double shortSide = std::min( landPad.m_width, landPad.m_height );

            pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::ROUNDRECT );
            pad->SetRoundRectRadiusRatio( PADSTACK::ALL_LAYERS, std::min( 0.25, 0.25 / shortSide ) );
            pad->SetLayerSet( PAD::SMDMask() );
            break;
        }

        case LAND_PAD::KIND::EXPOSED:
            pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::RECTANGLE );
            pad->SetLayerSet( PAD::ConnSMDMask() );
            break;

        case LAND_PAD::KIND::PASTE:
        {
            const double shortSide = std::min( landPad.m_width, landPad.m_height );

            pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::ROUNDRECT );
            pad->SetRoundRectRadiusRatio( PADSTACK::ALL_LAYERS, std::min( 0.25, 0.25 / shortSide ) );
            pad->SetLayerSet( LSET( { F_Paste } ) );
            break;
        }
        }

        aFootprint.Add( pad, ADD_MODE::APPEND );
    }

    addLines( aFootprint, aPattern.m_courtyard, F_CrtYd, OUTLINE_STYLE::COURTYARD_LINE_WIDTH );
    addLines( aFootprint, aPattern.m_silkscreen, F_SilkS, OUTLINE_STYLE::SILK_LINE_WIDTH );
    addLines( aFootprint, aPattern.m_fabrication, F_Fab, OUTLINE_STYLE::FAB_LINE_WIDTH );

    for( const LAND_DOT& dot : aPattern.m_silkscreenDots )
    {
        PCB_SHAPE* shape = new PCB_SHAPE( &aFootprint, SHAPE_T::CIRCLE );

        shape->SetCenter( toPoint( dot.m_center ) );
        shape->SetEnd( toPoint( dot.m_center ) + VECTOR2I( toIU( dot.m_radius ), 0 ) );
        shape->SetStroke( STROKE_PARAMS( toIU( OUTLINE_STYLE::SILK_LINE_WIDTH ), LINE_STYLE::SOLID ) );
        shape->SetFilled( true );
        shape->SetLayer( F_SilkS );

        aFootprint.Add( shape, ADD_MODE::APPEND );
    }

    aFootprint.Reference().SetPosition( toPoint( aPattern.m_referenceAt ) );
    aFootprint.Value().SetPosition( toPoint( aPattern.m_valueAt ) );

    // The reference again, on the fabrication layer inside the body: along the longer side of the body, and as big as
    // the body's length takes (a character of the stroke font is about 0.6 of its height wide), between 0.25 and 1 mm
    // (a footprint made with CreateNewFootprint has one already, from the default text items: it is the one resized)
    PCB_TEXT* fabricationText = nullptr;

    for( BOARD_ITEM* item : aFootprint.GraphicalItems() )
    {
        PCB_TEXT* text = dynamic_cast<PCB_TEXT*>( item );

        if( text && text->GetLayer() == F_Fab && text->GetText() == wxS( "${REFERENCE}" ) )
            fabricationText = text;
    }

    const bool addFabricationText = !fabricationText;

    if( addFabricationText )
        fabricationText = new PCB_TEXT( &aFootprint );

    const bool   upright = aPattern.m_bodyHeight > aPattern.m_bodyWidth;
    const double length = upright ? aPattern.m_bodyHeight : aPattern.m_bodyWidth;
    const double size = std::clamp( length * 0.8 / ( 12 * 0.6 ), 0.25, 1.0 );

    fabricationText->SetText( wxS( "${REFERENCE}" ) );
    fabricationText->SetLayer( F_Fab );
    fabricationText->SetPosition( VECTOR2I( 0, 0 ) );
    fabricationText->SetTextAngle( upright ? ANGLE_90 : ANGLE_0 );
    fabricationText->SetTextSize( VECTOR2I( toIU( size ), toIU( size ) ) );
    fabricationText->SetTextThickness( toIU( size * 0.15 ) );

    if( addFabricationText )
        aFootprint.Add( fabricationText, ADD_MODE::APPEND );
}
