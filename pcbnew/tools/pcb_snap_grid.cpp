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


#include "pcb_snap_grid.h"

#include <algorithm>
#include <cmath>

#include <eda_units.h>
#include <wx/translation.h>


namespace
{
/// One internal unit: grids closer than this are the same grid
constexpr double GRID_TOLERANCE_IU = 1.0;


wxString stepText( const EDA_IU_SCALE& aScale, double aStepIU )
{
    return EDA_UNIT_UTILS::UI::StringFromValue( aScale, EDA_UNITS::MM, aStepIU );
}
} // namespace


const wxChar* GlobalSnapGridName()
{
    return wxS( "Global Board Snap Grid" );
}


const std::vector<int>& CoarseGridMultipliers()
{
    static const std::vector<int> multipliers = { 2, 5, 10, 20, 50 };
    return multipliers;
}


int SetSnapGridStep( GRID_SETTINGS& aSettings, const EDA_IU_SCALE& aScale, SNAP_GRID_AXIS aAxis,
                     double aStepMillimeters )
{
    if( !( aStepMillimeters > 0.0 ) || aSettings.grids.empty() )
        return -1;

    const int      current = std::clamp( aSettings.last_size_idx, 0, static_cast<int>( aSettings.grids.size() ) - 1 );
    const VECTOR2D now = aSettings.grids[current].ToDouble( aScale );
    const double   step = aScale.mmToIU( aStepMillimeters );
    const double   newX = aAxis == SNAP_GRID_AXIS::Y ? now.x : step;
    const double   newY = aAxis == SNAP_GRID_AXIS::X ? now.y : step;

    int found = -1;
    int global = -1;

    for( size_t index = 0; index < aSettings.grids.size(); ++index )
    {
        const GRID& grid = aSettings.grids[index];

        if( grid.name == GlobalSnapGridName() )
            global = static_cast<int>( index );

        const VECTOR2D size = grid.ToDouble( aScale );

        if( found < 0 && std::abs( size.x - newX ) < GRID_TOLERANCE_IU
            && std::abs( size.y - newY ) < GRID_TOLERANCE_IU )
            found = static_cast<int>( index );
    }

    if( found < 0 )
    {
        GRID made{ GlobalSnapGridName(), stepText( aScale, newX ), stepText( aScale, newY ) };

        if( global >= 0 )
        {
            aSettings.grids[global] = made;
            found = global;
        }
        else
        {
            aSettings.grids.push_back( made );
            found = static_cast<int>( aSettings.grids.size() ) - 1;
        }
    }

    aSettings.last_size_idx = found;
    return found;
}


CARTESIAN_GRID_VALUES ReadCartesianGrid( const GRID_SETTINGS& aSettings, const EDA_IU_SCALE& aScale,
                                         const KIGFX::COLOR4D& aGridColor )
{
    CARTESIAN_GRID_VALUES values;

    if( !aSettings.grids.empty() )
    {
        const int current = std::clamp( aSettings.last_size_idx, 0, static_cast<int>( aSettings.grids.size() ) - 1 );
        const VECTOR2D size = aSettings.grids[current].ToDouble( aScale );

        values.m_stepX = aScale.IUTomm( size.x );
        values.m_stepY = aScale.IUTomm( size.y );
        values.m_isLinked = std::abs( size.x - size.y ) < GRID_TOLERANCE_IU;
    }

    values.m_style = aSettings.style;
    values.m_multiplier = aSettings.major_multiplier;
    values.m_color = aGridColor;
    return values;
}


void WriteCartesianGrid( GRID_SETTINGS& aSettings, const EDA_IU_SCALE& aScale, const CARTESIAN_GRID_VALUES& aValues )
{
    const double stepY = aValues.m_isLinked ? aValues.m_stepX : aValues.m_stepY;

    if( aValues.m_stepX > 0.0 && stepY > 0.0 )
    {
        // Both steps in one go, so that no grid with only one of them is made on the way
        if( aValues.m_stepX == stepY )
        {
            SetSnapGridStep( aSettings, aScale, SNAP_GRID_AXIS::BOTH, aValues.m_stepX );
        }
        else
        {
            SetSnapGridStep( aSettings, aScale, SNAP_GRID_AXIS::X, aValues.m_stepX );
            SetSnapGridStep( aSettings, aScale, SNAP_GRID_AXIS::Y, stepY );
        }
    }

    aSettings.style = aValues.m_style;
    aSettings.major_multiplier = std::clamp( aValues.m_multiplier, 2, 100 );
}


void ResetCartesianGridDisplay( CARTESIAN_GRID_VALUES& aValues, const KIGFX::COLOR4D& aDefaultColor )
{
    aValues.m_style = KIGFX::GRID_STYLE::DOTS;
    aValues.m_multiplier = 10;
    aValues.m_color = aDefaultColor;
}


KIGFX::COLOR4D StepGridColor( const KIGFX::COLOR4D& aColor, bool aLighter )
{
    constexpr double STEP = 0.15;

    KIGFX::COLOR4D stepped = aLighter ? aColor.Brightened( STEP ) : aColor.Darkened( STEP );
    stepped.a = aColor.a;
    return stepped;
}
