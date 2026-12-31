/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without
 * even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not,
 * see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

#pragma once

#include <board.h>


/**
 * Lets a job, a dialog or an exporter change the variant a board shows, and puts back the one it had on every way
 * out.  The board is shared: with the editor, or with the next job of a job set.
 */
class SCOPED_BOARD_VARIANT
{
public:
    /// Leaves the board as it is until Select() is called
    explicit SCOPED_BOARD_VARIANT( BOARD& aBoard ) :
            m_board( aBoard ),
            m_previous( aBoard.GetCurrentVariant() )
    {
    }

    SCOPED_BOARD_VARIANT( BOARD& aBoard, const wxString& aVariant ) :
            SCOPED_BOARD_VARIANT( aBoard )
    {
        m_board.SetCurrentVariant( aVariant );
    }

    ~SCOPED_BOARD_VARIANT() { m_board.SetCurrentVariant( m_previous ); }

    SCOPED_BOARD_VARIANT( const SCOPED_BOARD_VARIANT& ) = delete;
    SCOPED_BOARD_VARIANT& operator=( const SCOPED_BOARD_VARIANT& ) = delete;

    /// An empty name keeps the variant the board shows
    void Select( const wxString& aVariant )
    {
        if( !aVariant.IsEmpty() )
            m_board.SetCurrentVariant( aVariant );
    }

private:
    BOARD&   m_board;
    wxString m_previous;
};
