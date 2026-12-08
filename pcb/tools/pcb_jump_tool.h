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

#ifndef PCB_JUMP_TOOL_H
#define PCB_JUMP_TOOL_H

#include <tools/pcb_tool_base.h>


/**
 * The Jump commands of the Altium-style profile (`J` `C`, `N`, `P`, `A` and `O`): a small entry box, then the
 * cursor moves to the item. The view pans only when the item is off screen, never zooms, and nothing is selected.
 */
class PCB_JUMP_TOOL : public PCB_TOOL_BASE
{
public:
    PCB_JUMP_TOOL();

    int JumpToComponent( const TOOL_EVENT& aEvent );
    int JumpToNet( const TOOL_EVENT& aEvent );
    int JumpToPad( const TOOL_EVENT& aEvent );
    int JumpToAbsoluteOrigin( const TOOL_EVENT& aEvent );
    int JumpToCurrentOrigin( const TOOL_EVENT& aEvent );

protected:
    void setTransitions() override;

private:
    /// Move the cursor to \a aPosition, panning only if it is off the screen.
    void jumpTo( const VECTOR2I& aPosition );

    /// The "Components Placed" list; the footprint chosen, or null.
    FOOTPRINT* chooseComponent();
};

#endif // PCB_JUMP_TOOL_H
