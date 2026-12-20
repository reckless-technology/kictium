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

#ifndef BOARD_SESSION_MARK_H
#define BOARD_SESSION_MARK_H

#include <board.h>
#include <kiid.h>

#include <set>

/**
 * When a tool's remembered values start again (#831). A tool remembers some values from one use to the next, such as
 * the last pour's settings; a newly loaded board starts from its own. A new BOARD object counts as a new board even
 * when it is the same file loaded again (File > Revert, or reopening it): every BOARD gets a fresh KIID when it is
 * made, so even a board at the address of one just freed is told apart. A board seen before is not new: switching
 * back to a footprint editor tab that is already open keeps the values as they are.
 */
class BOARD_SESSION_MARK
{
public:
    /**
     * @return true the first time \a aBoard is seen, which it then remembers; false for a board seen before, or for
     * none.
     */
    bool TakeIsNewBoard( const BOARD* aBoard ) { return aBoard && m_seenBoards.insert( aBoard->m_Uuid ).second; }

private:
    std::set<KIID> m_seenBoards; ///< every board seen, by its KIID; one entry a board, for the program's run
};

#endif // BOARD_SESSION_MARK_H
