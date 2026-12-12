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

#ifndef PCB_JUMP_TARGETS_H
#define PCB_JUMP_TARGETS_H

#include <optional>
#include <vector>

#include <wx/string.h>

#include <math/vector2d.h>

class BOARD;
class BOARD_ITEM;
class FOOTPRINT;
class PAD;


/**
 * @file pcb_jump_targets.h
 * What the Jump commands (`J` `C`, `J` `N`, `J` `P`) look up. Nothing here opens a window or moves a cursor, so a test
 * can resolve a target on a constructed board.
 */

/// One row of the "Components Placed" list
struct JUMP_COMPONENT_ROW
{
    FOOTPRINT* m_footprint = nullptr;
    wxString   m_text; ///< "R40 (220k)": the designator, then the value in parentheses when the part has one
};

/// A designator and a pad number, as typed ("C31-1")
struct JUMP_PAD_REFERENCE
{
    wxString m_designator;
    wxString m_padNumber;
};

/// The footprint with this designator, compared without regard to case and ignoring spaces at either end.
FOOTPRINT* FindFootprintByDesignator( const BOARD& aBoard, const wxString& aDesignator );

/// A pad of the net with this name (case ignored when no name matches exactly). It is the pad of the first designator in
/// natural order (then the first pad number), so the same text lands on the same pad every time. Null when no pad is on such a net.
PAD* FindPadOnNet( const BOARD& aBoard, const wxString& aNetName );

/**
 * The pad named by `<designator>-<pad>`.
 *
 * A designator may contain a dash itself, so every dash is tried as the split, from the last, and the first split whose
 * designator is on the board and has that pad wins. Null for text with no dash, an unknown designator or no such pad.
 */
PAD* FindPadByReference( const BOARD& aBoard, const wxString& aText );

/// The ways to split `<designator>-<pad>` at a dash, the last dash first. Empty when there is no dash with text on both
/// sides.
std::vector<JUMP_PAD_REFERENCE> SplitPadReference( const wxString& aText );

/**
 * Whether \a aText matches the wildcard \a aPattern: `*` is any run of characters, `?` any one, case ignored. A pattern
 * with no wildcard matches text that contains it, so typing "r4" lists R4 and R40 as it is typed.
 */
bool MatchesJumpFilter( const wxString& aText, const wxString& aPattern );

/// Every footprint of the board as a row, in natural designator order, kept when \a aFilter (empty keeps all) matches
/// the designator, the value or the row's text.
std::vector<JUMP_COMPONENT_ROW> ComponentRows( const BOARD& aBoard, const wxString& aFilter );

/// A text `J` `S` can land on
struct JUMP_STRING
{
    BOARD_ITEM* m_item = nullptr;
    VECTOR2I    m_anchor; ///< where the text is anchored, which the jump goes to
    wxString    m_text;   ///< the text as the board shows it, variables expanded, on one line
};

/**
 * The texts `J` `S` (Jump To String) finds for \a aPattern (#205): free texts, text boxes, the cells of tables and the
 * texts and text boxes of footprints, but no field (`J` `C` finds designators) and no dimension. Each is matched by
 * the text it shows, on one line (line breaks and runs of spaces taken as one space, since a text box breaks its text to
 * its width), with MatchesJumpFilter(), and they come in reading order: top to bottom, then left to right. An empty
 * pattern finds nothing.
 */
std::vector<JUMP_STRING> FindJumpStrings( const BOARD& aBoard, const wxString& aPattern );

/**
 * Which of \a aCount matches `J` `S` lands on: the first, or the one after \a aPrevious when the same text is jumped
 * to again, back to the first after the last.
 */
size_t NextJumpStringIndex( size_t aCount, std::optional<size_t> aPrevious );

#endif // PCB_JUMP_TARGETS_H
