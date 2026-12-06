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
#include <optional>
#include <vector>

#include <wx/panel.h>

#include <drc/rule_editor/drc_rule_view.h>

class BOARD;
class wxButton;
class wxChoice;
class wxComboBox;
class wxStaticBoxSizer;
class wxTextCtrl;
class wxBoxSizer;


/**
 * One of the two scope panes of a rule's page: "Where The First Object Matches" and "Where The Second Object Matches"
 * (design section 3.4).
 *
 * A drop-down of the scope choices (All, Net, Net Class, Layer, Net And Layer, Custom Query, and Within Area, which
 * KiCad's rules already offer) and the controls the choice needs. A custom query is written in KiCad's rule language,
 * which is what the rules file holds.
 *
 * The pane holds one object's scope as a #DRC_RULE_SCOPE. The first object's layer is the rule's layer clause, which
 * the rule page keeps; the pane only offers it from the list of layers the page hands it.
 */
class PANEL_RULE_SCOPE : public wxPanel
{
public:
    /**
     * @param aIsSecond is true for the second object, whose layer is a term of the condition.
     */
    PANEL_RULE_SCOPE( wxWindow* aParent, BOARD* aBoard, bool aIsSecond );

    /**
     * Show a scope without calling the change callback.
     *
     * @param aLayerIndex is the index of the layer (in the list of SetLayerChoices()) the scope is on, or -1 for the
     *                    first object when the rule has no layer, and ignored for the second object, whose layer is
     *                    the scope's own.
     */
    void SetScope( const DRC_RULE_SCOPE& aScope, int aLayerIndex = -1 );

    /// The scope the controls describe. For the first object `m_layer` is a placeholder; see GetLayerIndex().
    DRC_RULE_SCOPE GetScope() const;

    /// The choice the drop-down shows
    DRC_SCOPE_CHOICE GetChoice() const { return m_choice; }

    /// True when the choice is a layer the rule's layer clause stands for (first object) or a layer of its own
    bool UsesLayer() const;

    /// The index in the layer list of the layer the pane shows, or -1 when its choice has none
    int GetLayerIndex() const;

    /**
     * The layers the pane offers for the first object, as the page's layer selector lists them. An empty list takes
     * Layer and Net And Layer out of the choices, for a kind whose rule has no layer.
     */
    void SetLayerChoices( const std::vector<wxString>& aLabels );

    /// Set when the user changes the pane
    void SetChangeCallback( std::function<void()> aCallback ) { m_changed = std::move( aCallback ); }

    /// Whether the pane is the Within Area choice; its value is a rule area's name
    bool IsWithinArea() const { return m_isArea; }

    /// The whole pane can be read but not changed (a net class row, a default, a rule shown from text)
    void SetReadOnly( bool aReadOnly );

private:
    struct CHOICE_ENTRY
    {
        wxString         m_label;
        DRC_SCOPE_CHOICE m_choice;
        bool             m_isArea;
    };

    void rebuildChoices();
    void selectChoice( DRC_SCOPE_CHOICE aChoice, bool aIsArea );
    void showControls();
    void onChoice( wxCommandEvent& aEvent );
    void onValueChanged( wxCommandEvent& aEvent );
    void onQueryHelper( wxCommandEvent& aEvent );
    void notifyChanged();

    wxString areaTerm() const;
    wxString customTermsText( const DRC_RULE_SCOPE& aScope ) const;

    BOARD* m_board;
    bool   m_isSecond;

    std::vector<CHOICE_ENTRY> m_choices;
    std::vector<wxString>     m_layerLabels;
    DRC_SCOPE_CHOICE          m_choice = DRC_SCOPE_CHOICE::ALL;
    bool                      m_isArea = false;
    bool                      m_isSettingScope = false;
    bool                      m_isReadOnly = false;

    wxChoice*         m_choiceCtrl;
    wxComboBox*       m_netCtrl;
    wxComboBox*       m_classCtrl;
    wxChoice*         m_layerCtrl;
    wxComboBox*       m_areaCtrl;
    wxTextCtrl*       m_customCtrl;
    wxButton*         m_helperButton;
    wxBoxSizer*       m_valueSizer;
    wxStaticBoxSizer* m_box;

    std::function<void()> m_changed;
};
