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

#ifndef DIALOG_RULE_WIZARD_H
#define DIALOG_RULE_WIZARD_H

#include <vector>

#include <wx/wizard.h>

#include <drc/rule_editor/drc_rule_kinds.h>
#include <drc/rule_editor/drc_rule_wizard.h>

class BOARD;
class DRC_RULE_DOCUMENT;
class DRC_RULE_VIEW;
class wxButton;
class wxCheckBox;
class wxCheckListBox;
class wxChoice;
class wxComboBox;
class wxGrid;
class wxRadioButton;
class wxStaticText;
class wxTextCtrl;
class wxTreeCtrl;
class wxTreeEvent;


/**
 * The Rule Wizard (`D` `W`, design section 4.3): five pages with Cancel, Back, Next and Finish. An introduction; the
 * type of rule, with its name and comment; the scope; the priority among the rules of the kind; and a summary. No page
 * asks for the value, which the editor's page for the rule does.
 *
 * The wizard only reads the rules document and the view it is given, to show the rules of the kind. The caller adds
 * the rule it collected (GetRule()) with DRC_RULE_WIZARD::Add() and opens the editor on it.
 */
class DIALOG_RULE_WIZARD : public wxWizard
{
public:
    /**
     * @param aInitialKind is the kind the tree starts on.
     * @param aIsEditorOpen is true when the editor is the caller: it is open already, so there is no main dialog to
     *                      launch, and the summary's tick box is left out.
     */
    DIALOG_RULE_WIZARD( wxWindow* aParent, BOARD* aBoard, const DRC_RULE_DOCUMENT* aDocument,
                        const DRC_RULE_VIEW* aView, DRC_RULE_KIND_ID aInitialKind, bool aIsEditorOpen );

    /// Run the pages. True when Finish ended it.
    bool Run();

    /// The rule the pages collected, valid after Run() returned true
    const DRC_WIZARD_RULE& GetRule() const { return m_rule; }

    /// True when the summary's "Launch main design rules dialog" was ticked at Finish
    bool IsLaunchingEditor() const { return m_isLaunching; }

    /// The wizard's title
    static wxString Title();

private:
    class PAGE;

    void buildIntroPage();
    void buildTypePage();
    void buildScopePage();
    void buildPriorityPage();
    void buildSummaryPage();

    void onPageChanging( wxWizardEvent& aEvent );
    void onPageChanged( wxWizardEvent& aEvent );
    void onFinished( wxWizardEvent& aEvent );

    /// What each page contributes to the rule. Each returns false, with its page's message set, when it is not valid.
    bool collectType();
    bool collectScope();

    void onTreeSelection( wxTreeEvent& aEvent );
    void onScopeChoice();
    void showScopeControls();
    void fillPriorityTable();
    void movePriority( int aDelta );
    void fillSummary();

    wxString scopeText() const;

    BOARD*                   m_board;
    const DRC_RULE_DOCUMENT* m_document;
    const DRC_RULE_VIEW*     m_view;
    bool                     m_isEditorOpen;
    bool                     m_isLaunching;

    DRC_WIZARD_RULE m_rule;

    PAGE* m_introPage;
    PAGE* m_typePage;
    PAGE* m_scopePage;
    PAGE* m_priorityPage;
    PAGE* m_summaryPage;

    // Choose the Rule Type
    wxTextCtrl*   m_nameCtrl;
    wxTextCtrl*   m_commentCtrl;
    wxTreeCtrl*   m_tree;
    wxStaticText* m_typeMessage;
    bool          m_isNameEdited;
    bool          m_isSettingName;

    // Choose the Rule Scope
    std::vector<wxRadioButton*> m_scopeButtons;
    wxComboBox*                 m_netCtrl;
    wxCheckListBox*             m_netsCtrl;
    wxChoice*                   m_layerCtrl;
    wxComboBox*                 m_componentCtrl;
    wxTextCtrl*                 m_queryCtrl;
    wxStaticText*               m_netLabel;
    wxStaticText*               m_netsLabel;
    wxStaticText*               m_layerLabel;
    wxStaticText*               m_componentLabel;
    wxStaticText*               m_queryLabel;
    wxStaticText*               m_scopeMessage;
    std::vector<wxString>       m_layerNames;

    // Choose the Rule Priority
    wxStaticText* m_priorityKind;
    wxGrid*       m_grid;
    wxButton*     m_increaseButton;
    wxButton*     m_decreaseButton;

    // Summary
    wxStaticText* m_summaryText;
    wxCheckBox*   m_launchCheck;
};

#endif // DIALOG_RULE_WIZARD_H
