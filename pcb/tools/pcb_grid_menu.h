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

#ifndef PCB_GRID_MENU_H
#define PCB_GRID_MENU_H

#include <vector>

#include <tool/action_menu.h>

class EDA_DRAW_FRAME;


/**
 * @file pcb_grid_menu.h
 * The PCB editor's `G` menu: the grids of the frame's grid list that Altium's list offers (1, 5, 10, 20, 25, 50 and
 * 100 mil, then 0.025, 0.05, 0.1, 0.25, 0.5, 1 and 2.5 mm), then Grid Properties and Grid Overrides. A step the frame's
 * list does not hold is left out, and a grid it holds that the Altium list does not is left out of this menu, not of
 * the editor.
 */

/// Altium's grid steps in millimeters, in the menu's order: the mil steps (1, 5, 10, 20, 25, 50, 100), then the mm ones
const std::vector<double>& AltiumGridStepsMillimeters();

/// How many of the steps are mil steps, which come first in AltiumGridStepsMillimeters()
constexpr int ALTIUM_MIL_GRID_STEP_COUNT = 7;

/// Which step a square grid is: its index in AltiumGridStepsMillimeters(), or -1 when it is none of them
int AltiumGridStepIndex( double aStepMillimeters );


/// Where the Snap Grid Y steps start in the parameter of a snap grid step event: X steps are 0 up, Y steps from here
constexpr int SNAP_GRID_STEP_Y_OFFSET = 100;

/// The parameter of the snap grid step event for step \a aStepIndex of AltiumGridStepsMillimeters() on one axis
int EncodeSnapGridStep( bool aIsY, int aStepIndex );

class PCB_GRID_MENU : public ACTION_MENU
{
public:
    PCB_GRID_MENU( EDA_DRAW_FRAME* aParent );

    void UpdateTitle() override;

private:
    ACTION_MENU* create() const override { return new PCB_GRID_MENU( m_parent ); }

    OPT_TOOL_EVENT eventHandler( const wxMenuEvent& aEvent ) override;
    void           update() override;

    EDA_DRAW_FRAME* m_parent;
};

#endif // PCB_GRID_MENU_H
