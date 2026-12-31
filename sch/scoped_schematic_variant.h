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

#include <schematic.h>


/**
 * Lets a job change the variant a schematic shows, and puts back the one it had on every way out.  The schematic is
 * shared: with the editor, or with the next job of a job set.
 */
class SCOPED_SCHEMATIC_VARIANT
{
public:
    explicit SCOPED_SCHEMATIC_VARIANT( SCHEMATIC& aSchematic ) :
            m_schematic( aSchematic ),
            m_previous( aSchematic.GetCurrentVariant() )
    {
    }

    ~SCOPED_SCHEMATIC_VARIANT()
    {
        // Setting a variant clears every item's caches, so skip it when nothing changed
        if( m_schematic.GetCurrentVariant() != m_previous )
            m_schematic.SetCurrentVariant( m_previous );
    }

    SCOPED_SCHEMATIC_VARIANT( const SCOPED_SCHEMATIC_VARIANT& ) = delete;
    SCOPED_SCHEMATIC_VARIANT& operator=( const SCOPED_SCHEMATIC_VARIANT& ) = delete;

    void Select( const wxString& aVariant ) { m_schematic.SetCurrentVariant( aVariant ); }

private:
    SCHEMATIC& m_schematic;
    wxString   m_previous;
};
