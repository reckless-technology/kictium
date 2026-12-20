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

#ifndef PLACEMENT_PROPERTIES_SESSION_H
#define PLACEMENT_PROPERTIES_SESSION_H

#include <widgets/document_properties.h>

#include <functional>
#include <utility>

#include <wx/string.h>

/**
 * What builds a paused placement's rows, called each time the panel refreshes them, so they follow the board as it is
 * (a net or a copper layer added or removed while the placement is paused, #906).
 */
using PLACEMENT_ROWS = std::function<DOCUMENT_PROPERTIES()>;


/**
 * A panel that shows a paused placement's rows in place of its own (Altium's Tab, #298): the PCB editor's Properties
 * panel. The rows are the placing tool's, and may hold references into its stack.
 */
class PLACEMENT_PROPERTIES_HOST
{
public:
    virtual ~PLACEMENT_PROPERTIES_HOST() = default;

    /// Show the rows \a aRows builds under \a aTitle, and \a aTable below them when it is not empty
    virtual void ShowPlacementProperties( const wxString& aTitle, PLACEMENT_ROWS aRows,
                                          DOCUMENT_TABLE aTable = {} ) = 0;

    /// Go back to the panel's own properties
    virtual void HidePlacementProperties() = 0;
};


/**
 * The rows a placing tool puts on a PLACEMENT_PROPERTIES_HOST, for as long as the session lasts (#810). Declared after
 * everything the rows reference, it takes them off the panel before any of that goes, on every path out of the tool:
 * the rows' getters and setters can never be called into a stack frame that has gone.
 */
class PLACEMENT_PROPERTIES_SESSION
{
public:
    /// A session on \a aHost; with none, Show() and Hide() do nothing
    explicit PLACEMENT_PROPERTIES_SESSION( PLACEMENT_PROPERTIES_HOST* aHost ) :
            m_host( aHost )
    {
    }

    ~PLACEMENT_PROPERTIES_SESSION() { Hide(); }

    PLACEMENT_PROPERTIES_SESSION( const PLACEMENT_PROPERTIES_SESSION& ) = delete;
    PLACEMENT_PROPERTIES_SESSION& operator=( const PLACEMENT_PROPERTIES_SESSION& ) = delete;

    /// Put the rows \a aRows builds, and \a aTable below them, on the panel under \a aTitle, in place of any shown
    /// before
    void Show( const wxString& aTitle, PLACEMENT_ROWS aRows, DOCUMENT_TABLE aTable = {} )
    {
        if( !m_host )
            return;

        m_host->ShowPlacementProperties( aTitle, std::move( aRows ), std::move( aTable ) );
        m_isShown = true;
    }

    /// Take the rows off the panel; nothing when none are shown
    void Hide()
    {
        if( !m_host || !m_isShown )
            return;

        m_isShown = false;
        m_host->HidePlacementProperties();
    }

    /// True while this session's rows are on the panel
    bool IsShown() const { return m_isShown; }

private:
    PLACEMENT_PROPERTIES_HOST* m_host;
    bool                       m_isShown = false;
};

#endif // PLACEMENT_PROPERTIES_SESSION_H
