/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2004-2019 Jean-Pierre Charras, jp.charras at wanadoo.fr
 * Copyright (C) 2007 Dick Hollenbeck, dick@softplc.com
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */


#pragma once

#include <drc/drc_test_provider.h>

class DRC_COPPER_ITEM_TREE;


class DRC_CACHE_GENERATOR : public DRC_TEST_PROVIDER
{
public:
    DRC_CACHE_GENERATOR() :
            DRC_TEST_PROVIDER()
    {
    }

    virtual ~DRC_CACHE_GENERATOR() = default;

    /**
     * Discard the board's run-time DRC caches and regenerate them from scratch.
     *
     * Safe to call repeatedly; each run starts from a clean slate, so callers don't need to
     * invalidate the caches themselves first.
     */
    virtual bool Run() override;

    /**
     * Rebuild only the board's copper item R-tree, at the board's current largest clearance.
     *
     * Run() calls this as one of its steps, and a scoped run when the board has no tree it can use.
     *
     * @return false if the run was cancelled.
     */
    bool RebuildCopperItemTree();

    /**
     * Regenerate only the caches the providers that can take an item scope read, for a scoped run
     * of @a aScope: the largest clearances, the zone lists, the copper item tree and the fill trees
     * of the zones the scope reaches.  Connectivity is not rebuilt: a commit keeps it current.
     *
     * The copper item tree and the zone fill trees a commit kept (BOARD::DRC_TREES_EDIT) are used as
     * they are, unless the tree was grown by another clearance or for other copper layers.
     *
     * With no scope (nullptr) the caches are those of a run over the whole board, which the providers that take a
     * scope read: every footprint's, every zone's.  What a commit kept is used as well.
     *
     * @return false if the run was cancelled.
     */
    bool RunScoped( const DRC_ITEM_SCOPE* aScope );

private:
    /**
     * The board's largest clearance and largest physical clearance, as the R-trees are inflated by.
     * The item part of it is read from @a aKeptTree when there is one, instead of from every pad.
     */
    void computeLargestClearances( const DRC_COPPER_ITEM_TREE* aKeptTree = nullptr );

    /// Fill the board's zone lists; return every zone, rule areas and footprints' zones included
    std::vector<ZONE*> collectZones();

    /// Cache the bounding box and triangulation of each of @a aZones, and the fill tree of each copper zone
    bool cacheZones( const std::vector<ZONE*>& aZones );
};
