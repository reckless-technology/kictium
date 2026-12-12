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

#ifndef PCB_JUMP_TOOL_H
#define PCB_JUMP_TOOL_H

#include <optional>

#include <tools/pcb_tool_base.h>


/**
 * The Jump commands of the Altium-style profile (`J` `C`, `N`, `P`, `S`, `A` and `O`): a small entry box, then the
 * cursor moves to the item. The view pans only when the item is off screen and never zooms. Only `J` `S` selects
 * what it lands on, a text being otherwise hard to find again (#205).
 */
class PCB_JUMP_TOOL : public PCB_TOOL_BASE
{
public:
    PCB_JUMP_TOOL();

    int JumpToComponent( const TOOL_EVENT& aEvent );
    int JumpToNet( const TOOL_EVENT& aEvent );
    int JumpToPad( const TOOL_EVENT& aEvent );
    int JumpToString( const TOOL_EVENT& aEvent );
    int JumpToAbsoluteOrigin( const TOOL_EVENT& aEvent );
    int JumpToCurrentOrigin( const TOOL_EVENT& aEvent );

protected:
    void setTransitions() override;

private:
    /// Move the cursor to \a aPosition, panning only if it is off the screen.
    void jumpTo( const VECTOR2I& aPosition );

    /// The "Components Placed" list; the footprint chosen, or null.
    FOOTPRINT* chooseComponent();

    /// What `J` `S` last looked for and which of its matches it landed on, so that the same text again steps on
    wxString              m_lastString;
    std::optional<size_t> m_lastStringIndex;
};

#endif // PCB_JUMP_TOOL_H
