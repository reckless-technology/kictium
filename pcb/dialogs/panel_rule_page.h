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

#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include <wx/scrolwin.h>

#include <drc/rule_editor/drc_rule_view.h>

class BOARD_ITEM;
class DRC_RE_BASE_CONSTRAINT_DATA;
class DRC_RULE_DOCUMENT;
class PANEL_CLEARANCE_MATRIX;
class PANEL_POLYGON_CONNECT;
class PANEL_DRC_RULE_EDITOR;
class PANEL_RULE_SCOPE;
class PCB_EDIT_FRAME;
class UNIT_BINDER;
class wxButton;
class wxChoice;
class wxStaticText;
class wxTextCtrl;


/**
 * A rule's page in the rules editor (design section 4.1): its name, comment and Unique ID with Test Queries, the two
 * scope panes, the kind's constraint form (upstream's, hosted), the severity, and a note on the board minimum.
 *
 * The page edits a copy. A rule of the document is written back by Commit(), which the editor calls when the person
 * leaves the page or applies. A net class or default row shows its scope and name read-only and offers its values.
 */
class PANEL_RULE_PAGE : public wxScrolledWindow
{
public:
    /**
     * @param aRow is the row of the rule view this page shows. For a rule of the document its `m_documentIndex` names
     *             the entry to edit.
     */
    PANEL_RULE_PAGE( wxWindow* aParent, PCB_EDIT_FRAME* aFrame, DRC_RULE_DOCUMENT* aDocument,
                     const DRC_RULE_ROW& aRow );

    ~PANEL_RULE_PAGE() override;

    /**
     * Lay the page out at the height its controls need, or the visible height when that is more.
     *
     * A scrolled window lays its sizer out in its virtual size, which only FitInside() updates. A page whose scope
     * pane grew (a custom query adds a box and a button) kept the old virtual size, and the sizer squeezed the
     * constraint picture's row until the severity row and the note were drawn over it. The page now scrolls instead.
     */
    bool Layout() override;

    /// True when something was changed and Commit() has not written it
    bool IsDirty() const { return m_isDirty; }

    /**
     * Write what was changed to the document.
     *
     * @param aError receives what is wrong when this returns false (nothing is written then).
     * @param aValueEdits receives, for a net class or default row, the changed values as the index of the value in the
     *                    row and the new value in internal units.
     */
    bool Commit( wxString* aError, std::vector<std::pair<size_t, int>>* aValueEdits = nullptr );

    /// Read the board minimum again, after the editor applied
    void RefreshNote() { refreshNote(); }

    /// The document entry the page edits, or -1 for a net class, default or fixed row
    int DocumentIndex() const { return m_index; }

    /// The name the rule has now, as typed
    wxString GetRuleName() const;

    /// The board items the last Test Queries found
    const std::vector<BOARD_ITEM*>& GetMatches() const { return m_matches; }

    /// Set when Test Queries ran, with the items it found
    void SetMatchesCallback( std::function<void( const std::vector<BOARD_ITEM*>& )> aCallback )
    {
        m_matchesCallback = std::move( aCallback );
    }

private:
    void buildDocumentRulePage();
    void buildValuePage();

    void     onScopeChanged( bool aIsSecond );
    void     onFormChanged();
    void     refreshScopes();
    void     refreshUniqueId();
    void     refreshNote();
    void     markDirty();
    void     refreshMatrix();
    void     refreshConnect();
    void     onConnectChanged();
    wxString connectBody();
    int      draftClearance();

    void onTestQueries();

    wxString joinedCondition() const;

    PCB_EDIT_FRAME*    m_frame;
    DRC_RULE_DOCUMENT* m_document;
    DRC_RULE_ROW       m_row;
    int                m_index; ///< The document entry, or -1 for a net class, default or fixed row

    std::shared_ptr<DRC_RE_BASE_CONSTRAINT_DATA> m_draft;

    wxTextCtrl*   m_nameCtrl = nullptr;
    wxTextCtrl*   m_commentCtrl = nullptr;
    wxStaticText* m_uniqueId = nullptr;
    wxButton*     m_testButton = nullptr;
    wxStaticText* m_matchLabel = nullptr;
    wxStaticText* m_note = nullptr;
    wxChoice*     m_severity = nullptr;

    PANEL_RULE_SCOPE*       m_firstScope = nullptr;
    PANEL_RULE_SCOPE*       m_secondScope = nullptr;
    wxTextCtrl*             m_fullQuery = nullptr;
    PANEL_DRC_RULE_EDITOR*  m_editor = nullptr;
    PANEL_CLEARANCE_MATRIX* m_matrix = nullptr;  ///< Only on a Clearance rule's page
    int                     m_matrixValue = 0;   ///< The rule's clearance the matrix was last given
    PANEL_POLYGON_CONNECT*  m_connect = nullptr; ///< Only on a Polygon or Power Plane Connect Style rule's page
    bool                    m_isSyncingConnect = false;

    std::vector<std::unique_ptr<UNIT_BINDER>> m_valueBinders;
    std::vector<wxTextCtrl*>                  m_valueCtrls;

    DRC_RULE_SCOPES m_scopes;
    wxString        m_originalCondition;
    int             m_lastLayerChoice = 0;
    bool            m_isDirty = false;
    bool            m_isSettingUp = true;
    bool            m_isSeverityChanged = false;

    std::vector<BOARD_ITEM*>                               m_matches;
    std::function<void( const std::vector<BOARD_ITEM*>& )> m_matchesCallback;
};
