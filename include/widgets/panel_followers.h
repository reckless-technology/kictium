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
#ifndef PANEL_FOLLOWERS_H
#define PANEL_FOLLOWERS_H

#include <functional>
#include <utility>
#include <vector>

/**
 * The windows besides the symbol editor's own panels that follow the editor (SYMBOL_EDIT_FRAME::AddPanelsFollower),
 * each with what it runs. A follow may close a window, so removing a follower, or several, from inside a follow is
 * allowed: a follower removed before its turn is not run.
 */
class PANEL_FOLLOWERS
{
public:
    /// Register \a aFollow for \a aOwner, replacing what \a aOwner had registered.
    void Add( const void* aOwner, const std::function<void()>& aFollow );

    /// Forget \a aOwner's follow; nothing when it has none.
    void Remove( const void* aOwner );

    bool IsEmpty() const { return m_followers.empty(); }

    /// Run the follows registered now, each only if its owner is still registered when its turn comes.
    void RunAll();

private:
    std::vector<std::pair<const void*, std::function<void()>>> m_followers;
};

#endif // PANEL_FOLLOWERS_H
