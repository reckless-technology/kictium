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

#ifndef PANEL_NAVIGATION_SETTINGS_H
#define PANEL_NAVIGATION_SETTINGS_H

#include <widgets/resettable_panel.h>

class COMMON_SETTINGS;
class wxCheckBox;
class wxSlider;


/**
 * Preferences > Common > Navigation: how Cross Probe highlights what it navigates to (zooming and dimming) and what
 * Cross Select Mode mirrors, the counterpart of Altium's Preferences > System > Navigation.
 */
class PANEL_NAVIGATION_SETTINGS : public RESETTABLE_PANEL
{
public:
    PANEL_NAVIGATION_SETTINGS( wxWindow* aParent );

    void ResetPanel() override;

protected:
    bool TransferDataFromWindow() override;
    bool TransferDataToWindow() override;

private:
    void applySettingsToPanel( const COMMON_SETTINGS& aSettings );

    /// The sliders follow their checkboxes, and the Cross Select Mode options follow the mode
    void updateEnabledState();

    wxCheckBox* m_highlightZoom;
    wxSlider*   m_zoomLevel;
    wxCheckBox* m_highlightDim;
    wxSlider*   m_dimPercent;

    wxCheckBox* m_crossSelect;
    wxCheckBox* m_crossSelectDimming;
    wxCheckBox* m_crossSelectZooming;
    wxCheckBox* m_crossSelectReposition;
    wxCheckBox* m_crossSelectFocus;
    wxCheckBox* m_kindComponents;
    wxCheckBox* m_kindNets;
    wxCheckBox* m_kindPins;
};

#endif
