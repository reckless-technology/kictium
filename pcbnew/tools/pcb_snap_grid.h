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


#ifndef PCB_SNAP_GRID_H
#define PCB_SNAP_GRID_H

#include <gal/color4d.h>
#include <gal/gal_display_options.h>
#include <settings/grid_settings.h>

/**
 * @file pcb_snap_grid.h
 * The snap grid as Altium has it: Snap Grid X and Snap Grid Y in the `G` list, and the Cartesian Grid Editor. The
 * "global snap grid" is the grid of the frame's grid list that is current. Setting a step that no grid of the list has
 * yet makes one named "Global Board Snap Grid" (Altium's name for it), and later steps rewrite that one, so the list
 * does not fill with grids.
 */

/// Which step or steps a command sets
enum class SNAP_GRID_AXIS
{
    X,
    Y,
    BOTH
};

/// The name of the grid that steps with no grid of their own are kept in
const wxChar* GlobalSnapGridName();

/// The multipliers the Cartesian Grid Editor offers for the coarse grid, in the order of its list
const std::vector<int>& CoarseGridMultipliers();

/**
 * Set the X step, the Y step or both of the current grid. The grid that has the resulting steps is selected: one of the
 * list when it has them, otherwise the global snap grid, made on the first need.
 *
 * @param aStepMillimeters the new step, positive.
 * @return the index of the grid now selected; -1 and nothing changed when the step is not positive.
 */
int SetSnapGridStep( GRID_SETTINGS& aSettings, const EDA_IU_SCALE& aScale, SNAP_GRID_AXIS aAxis,
                     double aStepMillimeters );

/// What the Cartesian Grid Editor shows and sets
struct CARTESIAN_GRID_VALUES
{
    double            m_stepX = 0.0;     ///< millimeters
    double            m_stepY = 0.0;     ///< millimeters
    bool              m_isLinked = true; ///< Y follows X
    KIGFX::GRID_STYLE m_style = KIGFX::GRID_STYLE::DOTS;
    int               m_multiplier = 10; ///< every this-many-th grid line is a major one
    KIGFX::COLOR4D    m_color;           ///< the grid color
};

/// The values of the current grid and the display settings; linked when the two steps are equal
CARTESIAN_GRID_VALUES ReadCartesianGrid( const GRID_SETTINGS& aSettings, const EDA_IU_SCALE& aScale,
                                         const KIGFX::COLOR4D& aGridColor );

/**
 * Set the steps (through SetSnapGridStep), the style and the multiplier of the settings. A linked grid takes the X step
 * for both. The color is not part of the settings: the caller puts it in the color theme.
 */
void WriteCartesianGrid( GRID_SETTINGS& aSettings, const EDA_IU_SCALE& aScale, const CARTESIAN_GRID_VALUES& aValues );

/// The values Reset to Default sets: dots, a multiplier of 10 and the theme's grid color (a step is not reset)
void ResetCartesianGridDisplay( CARTESIAN_GRID_VALUES& aValues, const KIGFX::COLOR4D& aDefaultColor );

/// Lighter and Darker: the grid color one step brighter or darker, never changing its alpha
KIGFX::COLOR4D StepGridColor( const KIGFX::COLOR4D& aColor, bool aLighter );

#endif // PCB_SNAP_GRID_H
