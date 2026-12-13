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

#include "zone_new_pour.h"

#include <board.h>
#include <board_design_settings.h>
#include <geometry/shape_poly_set.h>
#include <zone.h>
#include <zone_settings.h>


namespace POLYGON_POURS
{

std::unique_ptr<ZONE> NewPourFromPour( const ZONE& aPour )
{
    std::unique_ptr<ZONE> pour( static_cast<ZONE*>( aPour.Duplicate( false ) ) );

    pour->UnFill();
    pour->SetNeedRefill( true );
    pour->SetShelved( false );
    pour->SetLocked( false );
    return pour;
}


std::unique_ptr<ZONE> NewPourFromBoardOutline( BOARD& aBoard, PCB_LAYER_ID aLayer, const ZONE* aTemplate )
{
    SHAPE_POLY_SET boardOutlines;

    if( !aBoard.GetBoardPolygonOutlines( boardOutlines, false ) || boardOutlines.OutlineCount() == 0 )
        return nullptr;

    std::unique_ptr<ZONE> pour;

    if( aTemplate )
    {
        pour = NewPourFromPour( *aTemplate );
    }
    else
    {
        pour = std::make_unique<ZONE>( &aBoard );
        aBoard.GetDesignSettings().GetDefaultZoneSettings().ExportSetting( *pour );
        pour->SetLayerSet( LSET( { aLayer } ) );
        pour->SetNetCode( 0 );
        pour->SetNeedRefill( true );
    }

    SHAPE_POLY_SET outlines;

    for( int outline = 0; outline < boardOutlines.OutlineCount(); ++outline )
        outlines.AddOutline( boardOutlines.COutline( outline ) );

    *pour->Outline() = outlines;
    pour->HatchBorder();
    return pour;
}

} // namespace POLYGON_POURS
