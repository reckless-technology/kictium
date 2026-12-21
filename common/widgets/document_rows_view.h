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

#ifndef DOCUMENT_ROWS_VIEW_H
#define DOCUMENT_ROWS_VIEW_H

#include <functional>
#include <vector>

#include <wx/string.h>

#include <widgets/document_properties.h>

class EDA_BASE_FRAME;
class ROW_CHOICE_CONTROL;
class WX_GRID;
class wxPGProperty;
class wxPropertyGrid;
class wxPropertyGridEvent;
class wxSizer;
class wxStaticText;
class wxWindow;


/**
 * The Properties panel's document mode (#920): the rows it shows when nothing is selected, in its grid, with the
 * controls laid over the full-width rows and the read-only table below them. The panel decides what is shown (the
 * document's rows, or a paused placement's) and when the grid may be rebuilt; this view builds and updates them.
 *
 * It knows the panel only through the frame, the grid, and two functions the panel gives it: one that shows the rows
 * again from the real settings, and one that lays the panel out again.
 *
 * **Inside a grid event.** wxPropertyGrid keeps its old rows while one of its own events is processed, so the grid
 * must not be rebuilt then. Build() clears and rebuilds the grid and is never called from inside a grid event: the
 * panel defers a new shape until the event has unwound (PROPERTIES_PANEL::rebuildDocumentProperties). Everything else
 * here may be called from inside one: Update() sets values on the rows the grid already has, ApplyEdit() is called from
 * the grid's change event, OnRowSelected() from its selection event (it moves the focus after the event, with
 * CallAfter()), and ShowTable(), PositionRowControls(), ClearRowControls() and Leave() do not touch the grid's rows.
 */
class DOCUMENT_ROWS_VIEW
{
public:
    /// Show the rows again from the real settings (PROPERTIES_PANEL::RefreshDocumentProperties)
    using REFRESH = std::function<void()>;

    /// Lay the panel out again, as the table below the rows comes and goes
    using LAYOUT = std::function<void()>;

    /**
     * @param aParent is the panel, which holds the table and queues the focus hand-off
     * @param aSizer is the panel's sizer: the table's caption and the table are added to it, below the grid
     */
    DOCUMENT_ROWS_VIEW( wxWindow* aParent, wxSizer* aSizer, wxPropertyGrid* aGrid, EDA_BASE_FRAME* aFrame,
                        REFRESH aRefresh, LAYOUT aLayout );

    /// True when two document sets have the same rows in the same order, so the grid only needs new values.
    static bool HasSameShape( const DOCUMENT_PROPERTIES& aLeft, const DOCUMENT_PROPERTIES& aRight );

    /// True while the grid shows document rows rather than the properties of a selection.
    bool IsShown() const { return m_isShown; }

    /// The rows the grid was last built from or updated with.
    const DOCUMENT_PROPERTIES& Rows() const { return m_documentRows; }

    /// The document row with this key, as the grid last built it, or nullptr.
    const DOCUMENT_PROPERTY* FindDocumentProperty( const wxString& aKey ) const;

    /// The control over the full-width document row with this key, as the grid last built it, or nullptr.
    ROW_CHOICE_CONTROL* FindRowControl( const wxString& aKey ) const;

    /// The table below the rows, as last shown; empty when none is shown.
    const DOCUMENT_TABLE& Table() const { return m_documentTable; }

    /// Fill the emptied grid with \a aRows, each full-width row with its control. Never inside a grid event.
    void Build( DOCUMENT_PROPERTIES aRows );

    /**
     * Give the rows the grid has the values of \a aRows, which has their shape (HasSameShape()). A row being typed into
     * keeps what is typed. \a aIncludeInfo: the read-only information rows are read too.
     *
     * @return true when a row was shown or hidden, which moves the rows below it
     */
    bool Update( DOCUMENT_PROPERTIES aRows, bool aIncludeInfo );

    /// Apply the grid's edit of a row to the real setting. @return false when the grid does not show document rows.
    bool ApplyEdit( wxPropertyGridEvent& aEvent );

    /// The grid selected \a aRow: a full-width row's control takes the keys, once the event has unwound.
    void OnRowSelected( wxPGProperty* aRow );

    /// Show \a aTable below the rows, or hide the table when it is empty.
    void ShowTable( DOCUMENT_TABLE aTable );

    /// Hide the table below the rows, if it is shown, and forget it.
    void HideTable();

    /// Place each full-width row's control over its row, and hide those whose row is hidden or scrolled away.
    void PositionRowControls();

    /// Remove the full-width rows' controls, as the rows they cover go.
    void ClearRowControls();

    /// The grid shows a selection's properties now: forget the rows.
    void Leave();

private:
    /// Select the shown row above (or, when \a aIsDown, below) the full-width row \a aKey, and give the grid the keys.
    void leaveRowControl( const wxString& aKey, bool aIsDown );

    wxWindow*       m_parent;
    wxPropertyGrid* m_grid;
    EDA_BASE_FRAME* m_frame;
    REFRESH         m_refresh;
    LAYOUT          m_layout;

    /// True while the grid shows the document rows rather than the properties of a selection.
    bool m_isShown = false;

    /// The rows the grid was last built from (their closures read the real settings).
    DOCUMENT_PROPERTIES m_documentRows;

    /// A control laid over a full-width document row, whose grid cell under it is empty and read-only.
    struct ROW_CONTROL
    {
        wxString            key; ///< the row's key
        ROW_CHOICE_CONTROL* control;
    };

    std::vector<ROW_CONTROL> m_rowControls;

    DOCUMENT_TABLE m_documentTable;
    wxStaticText*  m_tableCaption = nullptr;
    WX_GRID*       m_table = nullptr;
};

#endif // DOCUMENT_ROWS_VIEW_H
