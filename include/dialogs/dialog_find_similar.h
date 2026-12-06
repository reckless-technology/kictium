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
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#ifndef DIALOG_FIND_SIMILAR_H
#define DIALOG_FIND_SIMILAR_H

#include <dialog_shim.h>
#include <find_similar.h>

class wxCheckBox;
class wxChoice;
class wxDataViewCtrl;
class wxTextCtrl;
class wxStaticText;
class FIND_SIMILAR_MODEL;

/**
 * Altium's Find Similar Objects dialog: the template's properties in three groups, each with Any, Same or Different.
 *
 * The dialog does not know an editor.  OK and Apply hand the options to a handler that selects, zooms and shows the
 * Properties panel, and that says how many objects matched.
 */
class DIALOG_FIND_SIMILAR : public DIALOG_SHIM
{
public:
    /// The check boxes under the grid.  They are remembered from one use of the dialog to the next.
    struct OPTIONS
    {
        bool m_zoomMatching = false;
        bool m_selectMatched = true;
        bool m_clearExisting = true;
        bool m_createExpression = false;
        bool m_openProperties = true;

        /// How the rest of the board is drawn after a search; the dialog starts with the editor's remembered choice
        FIND_SIMILAR::DISPLAY_MODE m_displayMode = FIND_SIMILAR::DISPLAY_MODE::NORMAL;
    };

    /// What an editor can do with a search beyond selecting.  A control the editor cannot honor is left out or disabled.
    struct CAPABILITIES
    {
        bool m_canCreateExpression = false;
        bool m_canMask = false;

        /// The mode the editor remembers from the last search
        FIND_SIMILAR::DISPLAY_MODE m_initialDisplayMode = FIND_SIMILAR::DISPLAY_MODE::NORMAL;
    };

    /// What a search reports back to the dialog.
    struct RESULT
    {
        RESULT( int aMatched = 0 ) :
                m_matched( aMatched )
        {
        }

        int      m_matched;
        wxString m_expression; ///< The expression the search used, when Create Expression was on
        wxString m_error;      ///< Why it could not run, when it could not
        wxString m_note;       ///< Anything the user should know about a search that ran, shown beside the count
    };

    /// Carries out a search with the dialog's current rows and options, and says how many objects matched.
    using HANDLER = std::function<RESULT( const FIND_SIMILAR&, const OPTIONS& )>;

    /// A dialog that only selects: no expression and no display modes.
    DIALOG_FIND_SIMILAR( wxWindow* aParent, FIND_SIMILAR& aCriteria, HANDLER aHandler );

    DIALOG_FIND_SIMILAR( wxWindow* aParent, FIND_SIMILAR& aCriteria, HANDLER aHandler,
                         const CAPABILITIES& aCapabilities );
    ~DIALOG_FIND_SIMILAR() override;

    bool TransferDataFromWindow() override;

    /// Space steps the selected row through Any, Same and Different.
    void CycleSelectedRow();

private:
    void onCharHook( wxKeyEvent& aEvent );

    FIND_SIMILAR&       m_criteria;
    HANDLER             m_handler;
    FIND_SIMILAR_MODEL* m_model;
    wxDataViewCtrl*     m_grid;
    wxCheckBox*         m_zoomMatching;
    wxCheckBox*         m_selectMatched;
    wxCheckBox*         m_clearExisting;
    wxCheckBox*         m_createExpression;
    wxCheckBox*         m_openProperties;
    wxChoice*           m_displayMode = nullptr;
    wxTextCtrl*         m_expression = nullptr;
    wxStaticText*       m_status;
};

#endif
