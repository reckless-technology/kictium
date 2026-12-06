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

#pragma once

#include <vector>

#include <dialog_shim.h>

class BOARD;
class wxButton;
class wxListCtrl;
class wxListEvent;
class wxTextCtrl;
class wxTreeCtrl;
class wxTreeEvent;


/**
 * The Query Helper (design section 4.4): a text box for a query in KiCad's rule language, the operators, a tree of
 * the functions, fields and board objects the engine knows, Check Syntax, and conversion of a pasted Altium query.
 *
 * The function and field lists come from the registries the rules text editor's auto-completion reads, so the helper
 * never offers a name the engine does not know. The object lists come from the board. OK refuses a query that does
 * not compile.
 */
class DIALOG_QUERY_HELPER : public DIALOG_SHIM
{
public:
    /**
     * @param aBoard    the board whose nets, classes, layers and rule areas are listed. May be null.
     * @param aVariable "A" or "B": the object the query is about, which prefixes inserted functions and fields.
     * @param aQuery    the query the dialog opens with.
     */
    DIALOG_QUERY_HELPER( wxWindow* aParent, BOARD* aBoard, const wxString& aVariable, const wxString& aQuery );

    /// The query as edited
    wxString GetQuery() const;

    /**
     * Compile @p aQuery as a rule condition.
     *
     * @param aError receives the first error, without markup, when the query does not compile.
     * @return true when it compiles. An empty query does: it is "no condition".
     */
    static bool CheckSyntax( const wxString& aQuery, wxString& aError );

    bool TransferDataFromWindow() override;

private:
    struct ENTRY
    {
        wxString m_name;
        wxString m_description;
        wxString m_insertText; ///< what a double-click writes at the caret
    };

    struct CATEGORY
    {
        wxString           m_label;
        bool               m_isObjectList; ///< under "PCB Object Lists" rather than "PCB Functions"
        std::vector<ENTRY> m_entries;
    };

    void buildCategories( BOARD* aBoard );
    void showCategory();
    void insertText( const wxString& aText );
    void onCategory( wxTreeEvent& aEvent );
    void onEntryActivated( wxListEvent& aEvent );
    void onCheckSyntax();
    void onConvertAltium();

    BOARD*   m_board;
    wxString m_variable;

    std::vector<CATEGORY> m_categories;
    int                   m_selectedCategory = -1;

    wxTextCtrl* m_query;
    wxTextCtrl* m_mask;
    wxTreeCtrl* m_tree;
    wxListCtrl* m_list;

    /// The entries the list shows now, after the mask
    std::vector<const ENTRY*> m_shown;
};
