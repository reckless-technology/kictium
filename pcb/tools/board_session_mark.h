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

#include <optional>

/**
 * Which board a tool's remembered values belong to (#831). A tool remembers some values from one use to the next,
 * such as the last pour's settings; they last for one board, and a newly loaded board starts from its own. A new
 * BOARD object counts as a new board even when it is the same file loaded again (File > Revert, or reopening it):
 * every BOARD gets a fresh KIID when it is made, so even a board at the address of one just freed is told apart.
 */
class BOARD_SESSION_MARK
{
public:
    /**
     * @return true when \a aBoard is not the board seen last (or is the first one seen), which it then remembers;
     * false for the same board, or for none.
     */
    bool TakeIsNewBoard( const BOARD* aBoard )
    {
        if( !aBoard || ( m_boardId && *m_boardId == aBoard->m_Uuid ) )
            return false;

        m_boardId = aBoard->m_Uuid;
        return true;
    }

private:
    std::optional<KIID> m_boardId; ///< the board seen last, or none yet
};

#endif // BOARD_SESSION_MARK_H
