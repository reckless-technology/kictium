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

#ifndef SELECTION_MEMORY_H
#define SELECTION_MEMORY_H

#include <array>
#include <functional>
#include <vector>

#include <kiid.h>
#include <wx/string.h>


/**
 * Altium's selection memories: eight slots, each holding the items of one selection by their identifiers.
 *
 * Holding identifiers rather than item pointers lets a memory survive edits: an item that was deleted, or that an undo
 * made again, is found by its identifier when the memory is recalled, and an item that no longer exists is dropped
 * from the slot. One of these belongs to one open document, so a document that is closed takes its memories with it.
 */
class SELECTION_MEMORY
{
public:
    static constexpr int SLOT_COUNT = 8;

    /// What recalling a memory does besides taking its items out of the slot (the panel's options).
    struct RECALL_OPTIONS
    {
        bool m_isMask = false;         ///< Dim everything that is not in the memory.
        bool m_isSelect = true;        ///< Select the items of the memory.
        bool m_isZoom = false;         ///< Zoom to the items of the memory.
        bool m_isClearExisting = true; ///< Clear the current selection before selecting.
    };

    /// Answers whether an item with this identifier still exists in the document.
    using ITEM_EXISTS = std::function<bool( const KIID& )>;

    /// True for 0 to SLOT_COUNT - 1.
    static bool IsValidSlot( int aSlot );

    /// Replace the content of a slot. A locked slot refuses it. @return true if the slot was changed.
    bool Store( int aSlot, const std::vector<KIID>& aItems );

    /// Add items to a slot, keeping the ones it has. A locked slot refuses it. @return true if the slot was changed.
    bool Add( int aSlot, const std::vector<KIID>& aItems );

    /// Empty a slot. A locked slot refuses it. @return true if the slot was changed.
    bool Clear( int aSlot );

    /// Empty every slot that is not locked.
    void ClearAll();

    /// Empty every slot and unlock them all, as when the document is closed.
    void Reset();

    /**
     * Say which document the memories belong to. When it is another document than the last one named, the memories
     * of the one that went away are reset, as they would be by closing it.
     *
     * @param aDocument is any pointer that is different for each document, such as the board or the schematic.
     * @return true if the memories were reset.
     */
    bool BindDocument( const void* aDocument );

    const std::vector<KIID>& Items( int aSlot ) const;

    /**
     * The items of a slot that still exist, in the order they were stored. Items that no longer exist are dropped from
     * the slot itself, so they do not come back if the document is later changed so that they exist again by chance.
     */
    std::vector<KIID> Recall( int aSlot, const ITEM_EXISTS& aItemExists );

    /// How many items a slot holds, counting the ones that no longer exist unless an existence test is given.
    int Count( int aSlot, const ITEM_EXISTS& aItemExists = nullptr ) const;

    bool IsEmpty( int aSlot ) const;

    void SetLocked( int aSlot, bool aIsLocked );
    bool IsLocked( int aSlot ) const;

    /// The panel's text for a slot: "4 Objects", "1 Object" or "Memory 2 is empty" (slots are numbered from 1).
    wxString StatusText( int aSlot, const ITEM_EXISTS& aItemExists = nullptr ) const;

    /// Changes whenever a slot or a lock changes, so a panel can tell it is out of date without asking the document.
    unsigned Generation() const { return m_generation; }

    RECALL_OPTIONS&       Options() { return m_options; }
    const RECALL_OPTIONS& Options() const { return m_options; }

private:
    std::array<std::vector<KIID>, SLOT_COUNT> m_slots;
    std::array<bool, SLOT_COUNT>              m_isLocked{};
    RECALL_OPTIONS                            m_options;
    const void*                               m_document = nullptr;
    unsigned                                  m_generation = 0;
};

#endif // SELECTION_MEMORY_H
