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

#include <wx/panel.h>

#include <drc/rule_editor/drc_rule_view.h>
#include <eda_units.h>

class wxGrid;
class wxGridEvent;
class wxRadioButton;


/**
 * The clearance matrix of a Clearance rule's page (design sections 3.2 and 6, decision 17): the Simple and Advanced
 * radio buttons, and in Advanced a triangular matrix of the clearance for each pair of object kinds, laid out as
 * Altium lays it out: Track, SMD Pad, TH Pad, Via, Copper and Text across and down.
 *
 * Simple is the rule's one value for every pair. The panel only holds the matrix; the page writes it, as rules of their
 * own, with DRC_CLEARANCE_MATRIX::Write().
 */
class PANEL_CLEARANCE_MATRIX : public wxPanel
{
public:
    PANEL_CLEARANCE_MATRIX( wxWindow* aParent, EDA_UNITS aUnits );

    /**
     * Show a matrix without calling the change callback.
     *
     * @param aIsAdvanced is whether the rule has cells of its own: Advanced is selected, and the matrix shown.
     */
    void SetMatrix( const DRC_CLEARANCE_MATRIX& aMatrix, bool aIsAdvanced );

    const DRC_CLEARANCE_MATRIX& GetMatrix() const { return m_matrix; }

    /// True when Advanced is selected: the rule's cells are written. In Simple the rule has none.
    bool IsAdvanced() const;

    /// The rule's value was typed on its form: as in Altium, every cell takes it
    void SetRuleValue( int aValue );

    /// Set when the user changes a cell or the radio buttons
    void SetChangeCallback( std::function<void()> aCallback ) { m_changed = std::move( aCallback ); }

private:
    void onMode( wxCommandEvent& aEvent );
    void onCellChanged( wxGridEvent& aEvent );
    void showCells();
    void showMode();

    EDA_UNITS            m_units;
    DRC_CLEARANCE_MATRIX m_matrix;
    bool                 m_isSettingUp = false;

    wxRadioButton* m_simple;
    wxRadioButton* m_advanced;
    wxGrid*        m_grid;

    std::function<void()> m_changed;
};
