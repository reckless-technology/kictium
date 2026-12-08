/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2013-2016 CERN
 * @author Tomasz Wlostowski <tomasz.wlostowski@cern.ch>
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

#include <layer_ids.h>
#include <view/view.h>
#include <board_item.h>

class PCB_DISPLAY_OPTIONS;

namespace KIGFX {

class PCB_VIEW : public VIEW
{
public:
    PCB_VIEW();
    virtual ~PCB_VIEW();

    /// @copydoc VIEW::Add()
    virtual void Add( VIEW_ITEM* aItem, int aDrawPriority = -1 ) override;

    /// @copydoc VIEW::Remove()
    virtual void Remove( VIEW_ITEM* aItem ) override;

    /// @copydoc VIEW::Update()
    virtual void Update( const VIEW_ITEM* aItem, int aUpdateFlags ) const override;

    virtual void Update( const VIEW_ITEM* aItem ) const override;

    /**
     * Sets the KIGFX::REPAINT on all items matching \a aTypes which intersect \a aStaleAreas.
     */
    void UpdateCollidingItems( const std::vector<BOX2I>& aStaleAreas,
                               std::initializer_list<KICAD_T> aTypes );

    void UpdateDisplayOptions( const PCB_DISPLAY_OPTIONS& aOptions );

    /**
     * Name the active layer that GetTopLayer() reports while the stack draw order keeps it out of the top layers.
     *
     * Under the stack draw order the active layer sits in the stack instead of being marked top, but the router, the
     * selection and the inspection tools ask the view for it through GetTopLayer().
     *
     * @param aLayer is the active board layer, or UNDEFINED_LAYER (the default) to report the top layers as usual.
     */
    void SetStackActiveLayer( int aLayer ) { m_stackActiveLayer = aLayer; }

    /// The stack's active layer when one is named, the view's first top layer otherwise.
    int GetTopLayer() const override;

private:
    int m_stackActiveLayer = -1; ///< see SetStackActiveLayer(); a negative value is none
};

}
