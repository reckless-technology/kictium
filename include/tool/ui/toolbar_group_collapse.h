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

#ifndef TOOLBAR_GROUP_COLLAPSE_H
#define TOOLBAR_GROUP_COLLAPSE_H

#include <tool/ui/toolbar_configuration.h>

/**
 * Turn each group of \a aConfig that has fewer than two actions into a plain button.
 *
 * A group with one action shows the drop-down corner and has nothing to drop down, so a long press runs the action.
 * An empty group is removed.
 */
inline void CollapseSmallToolbarGroups( TOOLBAR_CONFIGURATION& aConfig )
{
    std::vector<TOOLBAR_ITEM> items;

    for( const TOOLBAR_ITEM& item : aConfig.m_toolbarItems )
    {
        if( item.m_Type != TOOLBAR_ITEM_TYPE::TB_GROUP || item.m_GroupItems.size() >= 2 )
            items.push_back( item );
        else if( item.m_GroupItems.size() == 1 )
            items.push_back( item.m_GroupItems.front() );
    }

    aConfig.m_toolbarItems = std::move( items );
}

#endif // TOOLBAR_GROUP_COLLAPSE_H
