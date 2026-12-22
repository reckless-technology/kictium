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

#ifndef KEY_SEQUENCE_ROWS_H
#define KEY_SEQUENCE_ROWS_H

#include <functional>
#include <optional>
#include <vector>

#include <wx/string.h>

#include <menu_def.h>

class TOOL_ACTION;


/**
 * One row of the key-sequence hint popup (Altium-style note, #key-sequences): what the popup draws for one entry of a
 * menu node. It holds no wx widgets, so a test can read it without a window.
 */
struct KEY_SEQUENCE_ROW
{
    wxUniChar m_letter = 0; ///< the mnemonic, upper case; 0 for a separator or an entry without one
    wxString  m_label;      ///< the label without its `&` mnemonic marker
    wxString  m_hotkeyText; ///< the action's own hotkey, for the right-hand column; empty for none
    bool      m_isSeparator = false;
    bool      m_isSubmenu = false;
    bool      m_isEnabled = true; ///< false when the entry's availability predicate answers no
};


/// The row of a slot: what the frame put there, or nothing for a slot that is empty just now. The letter is the slot's.
using KEY_SEQUENCE_SLOT_ROW = std::function<std::optional<KEY_SEQUENCE_ROW>( const MENU_DEF& aSlot )>;


/// The text of an action's hotkey for the popup's right-hand column; empty for an action with none.
using KEY_SEQUENCE_HOTKEY_TEXT = std::function<wxString( const TOOL_ACTION& aAction )>;


/**
 * The rows the hint popup draws for the entries of \a aNode, in menu order.
 *
 * Entries that are key-only are skipped as the menu builders skip them, and so is a slot that is empty or has no key.
 * An entry whose `When()` predicate answers false stays, as a disabled row, so the popup shows what the
 * node holds and which part of it cannot be used just now.
 *
 * @param aNode the pending node.
 * @param aHotkeyText gives an action's hotkey text; without it the right-hand column is empty.
 * @param aSlotRow gives a slot's row; without it every slot is skipped.
 */
std::vector<KEY_SEQUENCE_ROW> BuildKeySequenceRows( const MENU_DEF&                 aNode,
                                                    const KEY_SEQUENCE_HOTKEY_TEXT& aHotkeyText = {},
                                                    const KEY_SEQUENCE_SLOT_ROW&    aSlotRow = {} );

/// \a aLabel without its mnemonic markers: a single `&` is dropped, `&&` becomes `&`, and anything after a tab is cut.
wxString StripMnemonicMarkers( const wxString& aLabel );

#endif // KEY_SEQUENCE_ROWS_H
