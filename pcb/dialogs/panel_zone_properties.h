/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2023 Ethan Chien <liangtie.qian@gmail.com>
 * Copyright (C) 2019 Jean-Pierre Charras, jp.charras at wanadoo.fr
 * Copyright (C) 2012 SoftPLC Corporation, Dick Hollenbeck <dick@softplc.com>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <widgets/unit_binder.h>
#include <memory>
#include <zone_settings.h>
#include "panel_zone_properties_base.h"

wxDECLARE_EVENT( EVT_ZONE_NAME_UPDATE, wxCommandEvent );
wxDECLARE_EVENT( EVT_ZONE_NET_UPDATE, wxCommandEvent );


class PCB_BASE_FRAME;
class ZONE_SETTINGS_BAG;


class PANEL_ZONE_PROPERTIES : public PANEL_ZONE_PROPERTIES_BASE
{
public:
    PANEL_ZONE_PROPERTIES( wxWindow* aParent, PCB_BASE_FRAME* aFrame, ZONE_SETTINGS_BAG& aZonesSettingsBag,
                           bool allowNetSpec = true );

    ~PANEL_ZONE_PROPERTIES() override;

    void  SetZone( ZONE* new_zone );
    ZONE* GetZone() const { return m_zone; }

    std::shared_ptr<ZONE_SETTINGS> GetZoneSettings() const { return m_settings; }

    bool TransferZoneSettingsFromWindow();
    bool TransferZoneSettingsToWindow();

    bool CommitPendingChanges();

private:
    static constexpr int INVALID_NET_CODE{ 0 };

    /**
     * @param aUseExportableSetupOnly is true to use exportable parameters only (used to
     *                                export this setup to other zones).
     * @return bool - false if incorrect options, true if ok.
     */
    bool AcceptOptions( bool aUseExportableSetupOnly = false );

    void OnZoneNameChanged( wxCommandEvent& event ) override;
    void onHatched( wxCommandEvent& event ) override;
    void onNetSelector( wxCommandEvent& aEvent );
    void OnRemoveIslandsSelection( wxCommandEvent& event ) override;
    void OnCornerSmoothingSelection( wxCommandEvent& event ) override;
    void OnAddLayerItem( wxCommandEvent& event ) override;
    void OnDeleteLayerItem( wxCommandEvent& event ) override;

    void updateInfoBar();

    /// Build Altium's pour options over KiCad's controls (#298); see the constructor
    void buildAltiumPourOptions();

    /// The fill mode choice: Solid, Hatched or None (outline only, never filled), as Altium's three tabs
    void onFillMode();

    /// Remove Dead Copper and Remove Islands Less Than, onto KiCad's island choice, which stays the model
    void onIslandChecks();

    /// Altium's Hatch Mode picked: 90 and 45 Degree set the orientation at once, Horizontal and Vertical the lines
    void onHatchMode();

    /// The Hatch Mode the lines and the orientation now show, as the orientation is edited: none at a custom angle
    void showHatchMode();

private:
    PCB_BASE_FRAME*                m_frame;
    ZONE_SETTINGS_BAG&             m_zonesSettingsBag;
    ZONE*                          m_zone;
    std::shared_ptr<ZONE_SETTINGS> m_settings;

    LAYER_PROPERTIES_GRID_TABLE* m_layerPropsTable;

    UNIT_BINDER m_outlineHatchPitch;

    UNIT_BINDER m_cornerRadius;
    UNIT_BINDER m_clearance;
    UNIT_BINDER m_minWidth;
    UNIT_BINDER m_antipadClearance;
    UNIT_BINDER m_spokeWidth;

    UNIT_BINDER m_gridStyleRotation;
    UNIT_BINDER m_gridStyleThickness;
    UNIT_BINDER m_gridStyleGap;
    UNIT_BINDER m_islandThreshold;
    bool        m_isTeardrop;

    /// @name Altium's pour options (#298)
    ///@{
    enum FILL_MODE_CHOICE
    {
        SOLID_FILL,
        HATCHED_FILL,
        NO_FILL ///< None: the outline only, never filled
    };

    wxChoice*              m_fillModeChoice = nullptr;
    std::vector<wxWindow*> m_noFillFields; ///< Altium's None-only row, Track width, greyed: shown only for None
    wxCheckBox*            m_cbRemoveDeadCopper = nullptr;
    wxCheckBox*            m_cbRemoveSmallIslands = nullptr;
    wxCheckBox*            m_cbRemoveNecks = nullptr;
    wxCheckBox*            m_cbOptimalVoidRotation = nullptr; ///< greyed until a capture says what it does
    wxChoice*              m_pourOverChoice = nullptr;        ///< Altium's pour-over choice, in POUR_OVER's order

    wxChoice*                    m_hatchModeChoice = nullptr;   ///< in POLYGON_POURS::HATCH_MODE's order
    wxChoice*                    m_padSurroundChoice = nullptr; ///< Arcs, Octagons
    std::unique_ptr<UNIT_BINDER> m_minPrimitiveLength;
    std::vector<wxWindow*>       m_hatchFields;      ///< enabled for Hatched, greyed otherwise, as KiCad's hatch rows
    std::unique_ptr<UNIT_BINDER> m_noFillTrackWidth; ///< shows the hatch width, greyed
    HATCH_FILL_LINES             m_hatchLines = HATCH_FILL_LINES::GRID;
    ///@}
};
