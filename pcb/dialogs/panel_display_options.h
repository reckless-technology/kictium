/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2010-2014 Jean-Pierre Charras, jean-pierre.charras at wanadoo.fr
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <vector>

#include "panel_display_options_base.h"

#include <pcb_stack_draw_order.h>

class PCBNEW_SETTINGS;
class APP_SETTINGS_BASE;
class PANEL_GAL_OPTIONS;
class COLOR_SWATCH;
class wxCheckBox;
class wxButton;
class wxListBox;


class PANEL_DISPLAY_OPTIONS : public PANEL_DISPLAY_OPTIONS_BASE
{
public:
    PANEL_DISPLAY_OPTIONS( wxWindow* aParent, APP_SETTINGS_BASE* aAppSettings );
    ~PANEL_DISPLAY_OPTIONS() override;

    bool TransferDataFromWindow() override;
    bool TransferDataToWindow() override;

    void ResetPanel() override;

private:
    void loadPCBSettings( PCBNEW_SETTINGS* aCfg );

    /// Add the Layer Drawing Order list, with Promote, Demote and Default, to the PCB editor's page
    void createLayerDrawingOrderControls();

    /// Show m_layerDrawingOrder in the list, keeping the class at an index selected
    void fillLayerDrawingOrderList( int aSelectedIndex );

    void onLayerDrawingOrderSelection( wxCommandEvent& aEvent );
    void onPromote( wxCommandEvent& aEvent );
    void onDemote( wxCommandEvent& aEvent );
    void onDefaultOrder( wxCommandEvent& aEvent );
    void updateLayerDrawingOrderButtons();

private:
    bool               m_isPCBEdit;

    // Board Insight's live net highlighting (#222), added to the board editor's page in the constructor
    wxCheckBox*        m_liveHighlightOn = nullptr;
    wxCheckBox*        m_liveHighlightShiftOnly = nullptr;
    COLOR_SWATCH*      m_liveHighlightColor = nullptr;
    PANEL_GAL_OPTIONS* m_galOptsPanel;

    std::vector<LAYER_DRAWING_CLASS> m_layerDrawingOrder;
    wxListBox*                       m_layerOrderList = nullptr;
    wxButton*                        m_promoteButton = nullptr;
    wxButton*                        m_demoteButton = nullptr;
    wxButton*                        m_defaultOrderButton = nullptr;
};

