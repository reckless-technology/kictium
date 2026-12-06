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

#ifndef MESSAGES_PANE_H
#define MESSAGES_PANE_H

#include <functional>
#include <vector>

#include <wx/imaglist.h>
#include <wx/panel.h>
#include <wx/string.h>


class wxButton;
class wxListCtrl;
class wxListEvent;
class wxBoxSizer;
class wxTextCtrl;


/**
 * One line of the Messages panel: what a source reports and what to do when the row is opened.
 *
 * The rows do not hold pointers to the thing they describe, because the panel can show them after the document has
 * changed; a callback finds its target again by identity.
 */
struct MESSAGES_ROW
{
    /// How the square before the class is drawn: filled for an error and hollow for a warning, a shape and not a hue
    enum class LEVEL
    {
        ERROR_LEVEL,
        WARNING_LEVEL,
        INFORMATION_LEVEL
    };

    /// A button below the detail text, such as "Open Rule"
    struct ACTION
    {
        wxString              m_label;
        std::function<void()> m_run;
    };

    LEVEL    m_level = LEVEL::ERROR_LEVEL;
    wxString m_class;    ///< "Clearance Constraint Violation"
    wxString m_document; ///< The file the message is about
    wxString m_source;   ///< "DRC"
    wxString m_message;
    wxString m_time;
    wxString m_date;

    std::vector<wxString> m_detailLines; ///< Shown when the row is selected
    std::vector<ACTION>   m_actions;     ///< Buttons shown beside the detail text for the selected row

    /// Called on a double-click or Enter on the row; may be empty
    std::function<void()> m_activate;
};


/**
 * A dockable list of messages with a detail pane, the editors' general version of Altium's Messages panel.
 *
 * Columns are Class, Document, Source, Message, Time, Date and No. A click selects a row and fills the detail pane; a
 * double-click (or Enter) runs the row's activate callback. A source fills it with #SetRows. This is not the status
 * strip KiCad's code calls the message panel (#EDA_MSG_PANEL); hence "pane" in the names.
 */
class MESSAGES_PANE : public wxPanel
{
public:
    enum COLUMN
    {
        COLUMN_CLASS = 0,
        COLUMN_DOCUMENT,
        COLUMN_SOURCE,
        COLUMN_MESSAGE,
        COLUMN_TIME,
        COLUMN_DATE,
        COLUMN_NUMBER,
        COLUMN_COUNT
    };

    explicit MESSAGES_PANE( wxWindow* aParent );

    /// Replace every row; the selection is kept on the same row number when it still exists
    void SetRows( std::vector<MESSAGES_ROW> aRows );

    const std::vector<MESSAGES_ROW>& Rows() const { return m_rows; }

    int GetRowCount() const { return static_cast<int>( m_rows.size() ); }

    /// The selected row, or -1
    int GetSelectedRow() const;

    /// Select row \a aRow and show its detail; -1 clears the selection
    void SelectRow( int aRow );

    /// Run the activate callback of row \a aRow, as a double-click does
    void ActivateRow( int aRow );

    /// The text the detail pane shows now
    wxString GetDetailText() const;

    /// Run the action button \a aIndex of the selected row, as a click on it does
    void RunAction( int aIndex );

private:
    void onItemSelected( wxListEvent& aEvent );
    void onItemDeselected( wxListEvent& aEvent );
    void onItemActivated( wxListEvent& aEvent );
    void showDetail( int aRow );

    wxListCtrl*               m_list;
    wxTextCtrl*               m_detail;
    wxBoxSizer*               m_actionSizer;
    wxImageList               m_images;
    std::vector<MESSAGES_ROW> m_rows;
    std::vector<wxButton*>    m_actionButtons;
};

#endif // MESSAGES_PANE_H
