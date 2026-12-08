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

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <drc/drc_rtree.h>
#include <lset.h>


/**
 * The board's copper item tree (BOARD::m_CopperItemRTreeCache): every copper item DRC collides, each box grown by
 * the board's largest clearance.  Unlike a plain DRC_RTREE it can be brought up to date after an edit without being
 * built again, so that it survives a commit (see BOARD::DRC_TREES_EDIT).
 *
 * The tree groups its entries by owner: a track, a board drawing, a board zone or a footprint, which is what a
 * commit adds, changes and removes.  It holds a raw pointer to each item it indexes, so it keeps one rule about them:
 * **it dereferences an owner only while walking the board, where the owner is on the board and alive.**  An owner it
 * is told was edited is only a key until the walk reaches it, and the entries of an owner the walk does not reach are
 * dropped by key, never touched.  The edit is what keeps an item that leaves the board alive until the update that
 * drops it (the commit and the undo list own it); everything else drops the whole tree, as IncrementTimeStamp() does.
 *
 * A full build and an update put every layer's entries in the same order, board order, so a tree brought up to date
 * is the same tree a full build of the edited board makes: the same candidates, visited in the same order.
 */
class DRC_COPPER_ITEM_TREE : public DRC_RTREE
{
public:
    DRC_COPPER_ITEM_TREE( int aLargestClearance, const LSET& aCopperLayers );

    ~DRC_COPPER_ITEM_TREE();

    /**
     * Index every copper item of @a aBoard and build the tree.
     *
     * @param aIsCancelled polled between owners; a cancelled build leaves the tree unusable.
     * @param aDone counts the owners indexed, for a progress bar; may be null.
     * @return false if it was cancelled.
     */
    bool BuildFrom( BOARD* aBoard, const std::function<bool()>& aIsCancelled, std::atomic<size_t>* aDone );

    /**
     * Bring the tree up to date after an edit of @a aBoard.  @a aEditedOwners holds the owners the edit added, changed
     * or removed (see OwnerOf()); a pointer in it may be to an owner that is gone, and is only compared.
     *
     * Besides those, it indexes again every owner the walk finds without entries, every owner whose shape can change
     * without the owner being edited (a dimension, a barcode, text with variables) and every pad or via that removes
     * its unconnected layers near an edited owner, whose flashing follows what touches it.
     *
     * @return false if the edit is too large to follow, in which case the caller drops the tree.
     */
    bool Update( BOARD* aBoard, const std::unordered_set<const BOARD_ITEM*>& aEditedOwners );

    /// The clearance every box is grown by, which is the board's largest clearance when the tree was built
    int GetLargestClearance() const { return m_largestClearance; }

    /// The board's copper layers when the tree was built
    const LSET& GetCopperLayers() const { return m_copperLayers; }

    /**
     * The largest of the clearance overrides of the board's pads and the local clearances of its zones, as
     * BOARD::GetMaxClearanceValue() computes them, or nothing if the board has neither.
     */
    std::optional<int> GetLargestItemClearance() const { return m_largestItemClearance; }

    /// True if the board has a barcode on any layer
    bool HasBarcodes() const { return m_hasBarcodes; }

    /// The number of owners indexed again by the last Update(), for the tests and the timing tool
    size_t GetLastUpdateReindexCount() const { return m_lastUpdateReindexCount; }

    /**
     * The owner of @a aItem the tree groups it under: its footprint, the table of a table cell, or the item itself.
     * @a aItem must be alive.
     */
    static const BOARD_ITEM* OwnerOf( const BOARD_ITEM* aItem );

private:
    struct ENTRY
    {
        PCB_LAYER_ID                     layer;
        int                              min[2];
        int                              max[2];
        std::unique_ptr<ITEM_WITH_SHAPE> shape;
    };

    struct OWNER_RECORD
    {
        std::vector<ENTRY> entries;

        /// The boxes of all its entries, on any layer
        BOX2I extent;

        /// The boxes of its pads and vias that remove unconnected layers; empty if it has none
        BOX2I conditionalFlashExtent;

        /// Its shape can change without it being edited
        bool isVolatile = false;

        /// Its largest pad clearance override or zone local clearance, as BOARD::GetMaxClearanceValue() reads them
        std::optional<int> largestClearance;

        bool hasBarcode = false;

        /// The update that last reached it on the board, and the one that last indexed it
        unsigned visit = 0;
        unsigned indexed = 0;
    };

    /// Index @a aOwner's items into @a aRecord, replacing what it held
    void indexOwner( BOARD_ITEM* aOwner, OWNER_RECORD& aRecord );

    /// Index @a aItem's shape on each of its copper layers into @a aRecord
    void indexItem( BOARD_ITEM* aItem, OWNER_RECORD& aRecord );

    /// Pack @a aLayers from the entries of @a aOrdered, which is every owner in board order
    void packLayers( const LSET& aLayers, const std::vector<OWNER_RECORD*>& aOrdered );

    /// Recompute the board-wide clearance and barcode summaries from the records
    void summarize();

    /// Call @a aVisit with each owner of @a aBoard in board order: tracks, drawings, zones, footprints
    static void forEachOwner( BOARD* aBoard, const std::function<void( BOARD_ITEM* )>& aVisit );

    int  m_largestClearance;
    LSET m_copperLayers;

    std::unordered_map<const BOARD_ITEM*, OWNER_RECORD> m_owners;

    unsigned m_visit = 0;
    size_t   m_lastUpdateReindexCount = 0;

    std::optional<int> m_largestItemClearance;
    bool               m_hasBarcodes = false;
};
