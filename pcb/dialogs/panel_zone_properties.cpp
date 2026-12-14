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

#include <bitmaps.h>
#include <magic_enum.hpp>
#include "panel_zone_properties.h"

#include <widgets/wx_infobar.h>
#include <zone_layer_properties_grid.h>
#include <grid_tricks.h>
#include <wx/radiobut.h>
#include <kiface_base.h>
#include <confirm.h>
#include <pcb_edit_frame.h>
#include <dialog_shim.h>
#include <pcbnew_settings.h>
#include <zone_settings_bag.h>
#include <wx/string.h>
#include <widgets/unit_binder.h>
#include <widgets/std_bitmap_button.h>
#include <widgets/wx_grid.h>
#include <pad.h>
#include <board.h>
#include <board_design_settings.h>
#include <zone_pour_state.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/gbsizer.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <grid_layer_box_helpers.h>


wxDEFINE_EVENT( EVT_ZONE_NAME_UPDATE, wxCommandEvent );
wxDEFINE_EVENT( EVT_ZONE_NET_UPDATE, wxCommandEvent );

PANEL_ZONE_PROPERTIES::PANEL_ZONE_PROPERTIES( wxWindow* aParent, PCB_BASE_FRAME* aFrame,
                                              ZONE_SETTINGS_BAG& aZonesSettingsBag, bool allowNetSpec ) :
        PANEL_ZONE_PROPERTIES_BASE( aParent ),
        m_frame( aFrame ),
        m_zonesSettingsBag( aZonesSettingsBag ),
        m_zone( nullptr ),
        m_outlineHatchPitch( aFrame, m_stBorderHatchPitchText, m_outlineHatchPitchCtrl, m_outlineHatchUnits ),
        m_cornerRadius( aFrame, m_cornerRadiusLabel, m_cornerRadiusCtrl, m_cornerRadiusUnits ),
        m_clearance( aFrame, m_clearanceLabel, m_clearanceCtrl, m_clearanceUnits ),
        m_minWidth( aFrame, m_minWidthLabel, m_minWidthCtrl, m_minWidthUnits ),
        m_antipadClearance( aFrame, m_antipadLabel, m_antipadCtrl, m_antipadUnits ),
        m_spokeWidth( aFrame, m_spokeWidthLabel, m_spokeWidthCtrl, m_spokeWidthUnits ),
        m_gridStyleRotation( aFrame, m_staticTextGrindOrient, m_tcGridStyleOrientation, m_staticTextRotUnits ),
        m_gridStyleThickness( aFrame, m_staticTextStyleThickness, m_tcGridStyleThickness, m_GridStyleThicknessUnits ),
        m_gridStyleGap( aFrame, m_staticTextGridGap, m_tcGridStyleGap, m_GridStyleGapUnits ),
        m_islandThreshold( aFrame, m_islandThresholdLabel, m_tcIslandThreshold, m_islandThresholdUnits )
{
    m_netSelector->SetNetInfo( &m_frame->GetBoard()->GetNetInfo() );

    // What the pour pours over of its own net, under Remove islands (#298)
    if( wxGridBagSizer* generalProps = dynamic_cast<wxGridBagSizer*>( m_cbRemoveIslands->GetContainingSizer() ) )
    {
        wxStaticText* pourOverLabel = new wxStaticText( m_cbRemoveIslands->GetParent(), wxID_ANY, _( "Pour over:" ) );
        wxString pourOverChoices[] = { _( "Pour Over All Same Net Objects" ), _( "Pour Over Same Net Polygons Only" ),
                                       _( "Don't Pour Over Same Net Objects" ) };

        m_pourOverChoice = new wxChoice( m_cbRemoveIslands->GetParent(), wxID_ANY, wxDefaultPosition, wxDefaultSize, 3,
                                         pourOverChoices );
        m_pourOverChoice->SetToolTip( _( "What the pour covers of its own net. Pads connect by the pad connection in "
                                         "every case; vias always connect" ) );

        generalProps->Add( pourOverLabel, wxGBPosition( 2, 0 ), wxGBSpan( 1, 1 ), wxALIGN_CENTER_VERTICAL, 5 );
        generalProps->Add( m_pourOverChoice, wxGBPosition( 2, 1 ), wxGBSpan( 1, 4 ), wxALIGN_CENTER_VERTICAL | wxEXPAND,
                           2 );
    }

    if( !allowNetSpec )
    {
        m_netLabel->Hide();
        m_netSelector->Hide();
    }

    m_layerPropsTable = new LAYER_PROPERTIES_GRID_TABLE( m_frame,
                                                         [&]() -> LSET
                                                         {
                                                             return m_settings->m_Layers;
                                                         } );

    m_layerSpecificOverrides->SetTable( m_layerPropsTable, true );
    m_layerSpecificOverrides->SetUnitsProvider( m_frame );
    m_layerSpecificOverrides->SetAutoEvalCols( { 1, 2 } );
    m_layerSpecificOverrides->PushEventHandler( new GRID_TRICKS( m_layerSpecificOverrides ) );
    m_layerSpecificOverrides->SetSelectionMode( wxGrid::wxGridSelectRows );

    wxGridCellAttr* attr = new wxGridCellAttr;
    attr->SetRenderer( new GRID_CELL_LAYER_RENDERER( nullptr ) );
    LSET forbiddenLayers = LSET::AllNonCuMask();

    for( PCB_LAYER_ID copper : LSET::AllCuMask() )
    {
        if( !m_frame->GetBoard()->IsLayerEnabled( copper ) )
            forbiddenLayers.set( copper );
    }

    attr->SetEditor( new GRID_CELL_LAYER_SELECTOR( nullptr, forbiddenLayers ) );
    m_layerSpecificOverrides->SetColAttr( 0, attr );
    m_layerSpecificOverrides->SetupColumnAutosizer( 0 );

    m_bpAddCustomLayer->SetBitmap( KiBitmapBundle( BITMAPS::small_plus ) );
    m_bpDeleteCustomLayer->SetBitmap( KiBitmapBundle( BITMAPS::small_trash ) );

    m_netSelector->Bind( FILTERED_ITEM_SELECTED, &PANEL_ZONE_PROPERTIES::onNetSelector, this );

    buildAltiumPourOptions();
}


PANEL_ZONE_PROPERTIES::~PANEL_ZONE_PROPERTIES()
{
    // we passed ownership of table to grid
    // delete m_layerPropsTable;

    m_layerSpecificOverrides->PopEventHandler( true );

    m_netSelector->Unbind( FILTERED_ITEM_SELECTED, &PANEL_ZONE_PROPERTIES::onNetSelector, this );
}


void PANEL_ZONE_PROPERTIES::SetZone( ZONE* aZone )
{
    if( m_settings )
        TransferZoneSettingsFromWindow();

    m_zone = aZone;
    m_settings = m_zonesSettingsBag.GetZoneSettings( aZone );

    if( !m_settings )
    {
        m_isTeardrop = false;
        m_tcZoneName->ChangeValue( wxEmptyString );
        Enable( false );
        return;
    }

    Enable( true );
    m_isTeardrop = m_settings->m_TeardropType != TEARDROP_TYPE::TD_NONE;

    TransferZoneSettingsToWindow();
}


bool PANEL_ZONE_PROPERTIES::TransferZoneSettingsToWindow()
{
    if( !m_settings )
        return false;

    m_tcZoneName->ChangeValue( m_settings->m_Name );

    if( m_netSelector->IsShown() )
        m_netSelector->SetSelectedNetcode( std::max( 0, m_settings->m_Netcode ) );

    m_cbLocked->SetValue( m_settings->m_Locked );
    m_cornerSmoothingChoice->SetSelection( static_cast<int>( m_settings->GetCornerSmoothingType() ) );
    m_cornerRadius.SetValue( m_settings->GetCornerRadius() );

    if( m_isTeardrop ) // outlines are never smoothed: they have already the right shape
    {
        m_cornerSmoothingChoice->SetSelection( 0 );
        m_cornerSmoothingChoice->Enable( false );
        m_cornerRadius.Show( false );
    }

    switch( m_settings->m_ZoneBorderDisplayStyle )
    {
    case ZONE_BORDER_DISPLAY_STYLE::NO_HATCH: m_OutlineDisplayCtrl->SetSelection( 0 ); break;
    case ZONE_BORDER_DISPLAY_STYLE::DIAGONAL_EDGE: m_OutlineDisplayCtrl->SetSelection( 1 ); break;
    case ZONE_BORDER_DISPLAY_STYLE::DIAGONAL_FULL: m_OutlineDisplayCtrl->SetSelection( 2 ); break;
    case ZONE_BORDER_DISPLAY_STYLE::INVISIBLE_BORDER: break;
    }

    m_outlineHatchPitch.SetValue( m_settings->m_BorderHatchPitch );

    m_clearance.SetValue( m_settings->m_ZoneClearance );
    m_minWidth.SetValue( m_settings->m_ZoneMinThickness );

    switch( m_settings->GetPadConnection() )
    {
    default:
    case ZONE_CONNECTION::THERMAL: m_PadInZoneOpt->SetSelection( 1 ); break;
    case ZONE_CONNECTION::THT_THERMAL: m_PadInZoneOpt->SetSelection( 2 ); break;
    case ZONE_CONNECTION::NONE: m_PadInZoneOpt->SetSelection( 3 ); break;
    case ZONE_CONNECTION::FULL: m_PadInZoneOpt->SetSelection( 0 ); break;
    }

    if( m_isTeardrop )
    {
        m_PadInZoneOpt->SetSelection( 0 );
        m_PadInZoneOpt->Enable( false );
        m_antipadClearance.Enable( false );
        m_spokeWidth.Enable( false );
    }

    // Do not enable/disable antipad clearance and spoke width.  They might be needed if
    // a footprint or pad overrides the zone to specify a thermal connection.
    m_antipadClearance.SetValue( m_settings->m_ThermalReliefGap );
    m_spokeWidth.SetValue( m_settings->m_ThermalReliefSpokeWidth );

    m_islandThreshold.SetDataType( EDA_DATA_TYPE::AREA );
    m_islandThreshold.SetDoubleValue( static_cast<double>( m_settings->GetMinIslandArea() ) );

    m_cbRemoveIslands->SetSelection( static_cast<int>( m_settings->GetIslandRemovalMode() ) );

    if( m_cbRemoveDeadCopper )
    {
        m_cbRemoveDeadCopper->SetValue( POLYGON_POURS::IsRemovingDeadCopper( m_settings->GetIslandRemovalMode() ) );
        m_cbRemoveSmallIslands->SetValue( POLYGON_POURS::IsRemovingSmallIslands( m_settings->GetIslandRemovalMode() ) );
    }

    if( m_cbRemoveNecks )
    {
        m_cbRemoveNecks->SetValue( POLYGON_POURS::IsRemovingNecks( m_settings->m_ZoneMinThickness ) );
        m_minWidth.Enable( m_cbRemoveNecks->GetValue() );
    }

    if( m_pourOverChoice )
    {
        m_pourOverChoice->SetSelection( static_cast<int>( m_settings->GetPourOver() ) );
        m_pourOverChoice->Enable( !m_isTeardrop );
    }

    m_cbHatched->SetValue( m_settings->m_FillMode == ZONE_FILL_MODE::HATCH_PATTERN && !m_isTeardrop );

    if( m_fillModeChoice )
    {
        if( m_settings->m_isOutlineOnly && !m_isTeardrop )
            m_fillModeChoice->SetSelection( NO_FILL );
        else
            m_fillModeChoice->SetSelection( m_cbHatched->GetValue() ? HATCHED_FILL : SOLID_FILL );

        m_fillModeChoice->Enable( !m_isTeardrop );
    }

    m_hatchLines = m_settings->m_hatchFillLines;
    m_gridStyleRotation.SetUnits( EDA_UNITS::DEGREES );
    m_gridStyleRotation.SetAngleValue( m_settings->m_HatchOrientation );
    showHatchMode();

    if( m_padSurroundChoice )
        m_padSurroundChoice->SetSelection( m_settings->m_isSurroundingPadsWithOctagons ? 1 : 0 );

    if( m_minPrimitiveLength )
        m_minPrimitiveLength->SetValue( m_settings->m_minPrimitiveLength );
    m_gridStyleThickness.SetValue( m_settings->m_HatchThickness );
    m_gridStyleGap.SetValue( m_settings->m_HatchGap );

    m_spinCtrlSmoothLevel->SetValue( m_settings->m_HatchSmoothingLevel );
    m_spinCtrlSmoothValue->SetValue( m_settings->m_HatchSmoothingValue );

    m_layerPropsTable->Clear();

    for( PCB_LAYER_ID layer : LSET::AllCuMask().UIOrder() )
    {
        if( m_settings->m_LayerProperties.contains( layer ) )
        {
            ZONE_LAYER_PROPERTIES& props = m_settings->m_LayerProperties[layer];

            if( props.hatching_offset.has_value() )
                m_layerPropsTable->AddItem( layer, props );
        }
    }

    // Enable/Disable some widgets
    wxCommandEvent aEvent;
    onNetSelector( aEvent );
    OnCornerSmoothingSelection( aEvent );
    OnRemoveIslandsSelection( aEvent );
    onHatched( aEvent );
    onFillMode();

    return true;
}


void PANEL_ZONE_PROPERTIES::OnRemoveIslandsSelection( wxCommandEvent& aEvent [[maybe_unused]] )
{
    if( m_cbRemoveSmallIslands )
    {
        // Altium's area field is always there, and used only for small islands
        m_islandThreshold.Show( true );
        m_islandThreshold.Enable( m_cbRemoveSmallIslands->IsEnabled()
                                  && m_cbRemoveIslands->GetSelection()
                                             == static_cast<int>( ISLAND_REMOVAL_MODE::AREA ) );
    }
    else
    {
        m_islandThreshold.Show( m_cbRemoveIslands->GetSelection() == 2 );
    }

    if( DIALOG_SHIM* dlg = dynamic_cast<DIALOG_SHIM*>( wxGetTopLevelParent( this ) ) )
        dlg->Layout();
}


void PANEL_ZONE_PROPERTIES::OnCornerSmoothingSelection( wxCommandEvent& event [[maybe_unused]] )
{
    ZONE_SETTINGS::CORNER_SMOOTHING selection =
            magic_enum::enum_cast<ZONE_SETTINGS::CORNER_SMOOTHING>( m_cornerSmoothingChoice->GetSelection() )
                    .value_or( ZONE_SETTINGS::CORNER_SMOOTHING::NO_SMOOTHING );

    if( selection == ZONE_SETTINGS::CORNER_SMOOTHING::CHAMFER || selection == ZONE_SETTINGS::CORNER_SMOOTHING::FILLET )
    {
        m_cornerRadius.Show( true );
    }
    else
    {
        m_cornerRadius.Show( false );
    }

    if( DIALOG_SHIM* dlg = dynamic_cast<DIALOG_SHIM*>( wxGetTopLevelParent( this ) ) )
        dlg->Layout();
}


void PANEL_ZONE_PROPERTIES::OnZoneNameChanged( wxCommandEvent& aEvent [[maybe_unused]] )
{
    if( !m_settings )
        return;

    // Propagate all the way out so that the MODEL_ZONES_OVERVIEW can pick it up
    m_settings->m_Name = m_tcZoneName->GetValue();

    if( m_zone )
    {
        m_zonesSettingsBag.GetZoneSettings( m_zone )->m_Name = m_settings->m_Name;
        m_zone->SetZoneName( m_settings->m_Name );
    }

    wxCommandEvent* evt = new wxCommandEvent( EVT_ZONE_NAME_UPDATE );
    wxQueueEvent( m_parent, evt );
}


void PANEL_ZONE_PROPERTIES::onNetSelector( wxCommandEvent& aEvent [[maybe_unused]] )
{
    // There is nothing to do if there is no zone selected which can happen when there are no zones on the board.
    if( !m_netSelector || !m_netSelector->IsShown() )
        return;

    updateInfoBar();

    // Zones with no net never have islands removed
    if( m_netSelector->GetSelectedNetcode() == INVALID_NET_CODE )
    {
        if( m_cbRemoveIslands && m_cbRemoveIslands->IsEnabled() && m_settings )
            m_settings->SetIslandRemovalMode( (ISLAND_REMOVAL_MODE) m_cbRemoveIslands->GetSelection() );

        m_cbRemoveIslands->SetSelection( 1 );
        m_removeIslandsLabel->Enable( false );
        m_cbRemoveIslands->Enable( false );
    }
    else if( !m_cbRemoveIslands->IsEnabled() )
    {
        if( m_cbRemoveIslands && m_settings )
            m_cbRemoveIslands->SetSelection( static_cast<int>( m_settings->GetIslandRemovalMode() ) );

        m_removeIslandsLabel->Enable( true );
        m_cbRemoveIslands->Enable( true );
    }

    // Altium's check boxes follow KiCad's choice, which a pour with no net disables
    if( m_cbRemoveDeadCopper )
    {
        const ISLAND_REMOVAL_MODE mode = static_cast<ISLAND_REMOVAL_MODE>( m_cbRemoveIslands->GetSelection() );

        m_cbRemoveDeadCopper->SetValue( POLYGON_POURS::IsRemovingDeadCopper( mode ) );
        m_cbRemoveSmallIslands->SetValue( POLYGON_POURS::IsRemovingSmallIslands( mode ) );
        m_cbRemoveDeadCopper->Enable( m_cbRemoveIslands->IsEnabled() );
        m_cbRemoveSmallIslands->Enable( m_cbRemoveIslands->IsEnabled() );
        OnRemoveIslandsSelection( aEvent );
    }

    // Propagate all the way out so that the MODEL_ZONES_OVERVIEW can pick it up
    if( m_settings )
        m_settings->m_Netcode = m_netSelector->GetSelectedNetcode();

    if( m_settings && m_zone )
    {
        m_zonesSettingsBag.GetZoneSettings( m_zone )->m_Netcode = m_settings->m_Netcode;
        m_zone->SetNetCode( m_settings->m_Netcode, true );
    }

    wxCommandEvent* evt = new wxCommandEvent( EVT_ZONE_NET_UPDATE );
    wxQueueEvent( m_parent, evt );
}


bool PANEL_ZONE_PROPERTIES::TransferZoneSettingsFromWindow()
{
    if( !CommitPendingChanges() )
        return false;

    if( !m_settings )
        return false;

    if( !AcceptOptions() )
        return false;

    return true;
}


bool PANEL_ZONE_PROPERTIES::CommitPendingChanges()
{
    return m_layerSpecificOverrides->CommitPendingChanges();
}


bool PANEL_ZONE_PROPERTIES::AcceptOptions( bool aUseExportableSetupOnly )
{
    if( !m_clearance.Validate( 0, pcbIUScale.mmToIU( ZONE_CLEARANCE_MAX_VALUE_MM ) ) )
        return false;

    if( !m_minWidth.Validate( pcbIUScale.mmToIU( ZONE_THICKNESS_MIN_VALUE_MM ), INT_MAX ) )
        return false;

    if( !m_cornerRadius.Validate( 0, INT_MAX ) )
        return false;

    if( !m_spokeWidth.Validate( 0, INT_MAX ) )
        return false;

    m_gridStyleRotation.SetValue( NormalizeAngle180( m_gridStyleRotation.GetValue() ) );

    if( m_settings->m_FillMode == ZONE_FILL_MODE::HATCH_PATTERN )
    {
        int minThickness = m_minWidth.GetIntValue();

        if( !m_gridStyleThickness.Validate( minThickness, INT_MAX ) )
            return false;

        if( !m_gridStyleGap.Validate( minThickness, INT_MAX ) )
            return false;
    }

    switch( m_PadInZoneOpt->GetSelection() )
    {
    case 3: m_settings->SetPadConnection( ZONE_CONNECTION::NONE ); break;
    case 2: m_settings->SetPadConnection( ZONE_CONNECTION::THT_THERMAL ); break;
    case 1: m_settings->SetPadConnection( ZONE_CONNECTION::THERMAL ); break;
    case 0: m_settings->SetPadConnection( ZONE_CONNECTION::FULL ); break;
    }

    switch( m_OutlineDisplayCtrl->GetSelection() )
    {
    case 0: m_settings->m_ZoneBorderDisplayStyle = ZONE_BORDER_DISPLAY_STYLE::NO_HATCH; break;
    case 1: m_settings->m_ZoneBorderDisplayStyle = ZONE_BORDER_DISPLAY_STYLE::DIAGONAL_EDGE; break;
    case 2: m_settings->m_ZoneBorderDisplayStyle = ZONE_BORDER_DISPLAY_STYLE::DIAGONAL_FULL; break;
    }

    if( !m_outlineHatchPitch.Validate( pcbIUScale.mmToIU( ZONE_BORDER_HATCH_MINDIST_MM ),
                                       pcbIUScale.mmToIU( ZONE_BORDER_HATCH_MAXDIST_MM ) ) )
    {
        return false;
    }

    m_settings->m_BorderHatchPitch = m_outlineHatchPitch.GetIntValue();

    m_settings->m_ZoneClearance = m_clearance.GetIntValue();
    m_settings->m_ZoneMinThickness = m_minWidth.GetIntValue();

    // Unticked Remove Necks Less Than keeps the narrowest copper the filler can make
    if( m_cbRemoveNecks )
        m_settings->m_ZoneMinThickness =
                POLYGON_POURS::MinimumWidthFor( m_cbRemoveNecks->GetValue(), m_minWidth.GetIntValue() );

    ZONE_SETTINGS::CORNER_SMOOTHING smoothing =
            magic_enum::enum_cast<ZONE_SETTINGS::CORNER_SMOOTHING>( m_cornerSmoothingChoice->GetSelection() )
                    .value_or( ZONE_SETTINGS::CORNER_SMOOTHING::NO_SMOOTHING );

    m_settings->SetCornerSmoothingType( smoothing );

    if( m_settings->GetCornerSmoothingType() == ZONE_SETTINGS::CORNER_SMOOTHING::NO_SMOOTHING )
        m_settings->SetCornerRadius( 0 );
    else
        m_settings->SetCornerRadius( m_cornerRadius.GetIntValue() );

    m_settings->m_Locked = m_cbLocked->GetValue();

    m_settings->m_ThermalReliefGap = m_antipadClearance.GetValue();
    m_settings->m_ThermalReliefSpokeWidth = m_spokeWidth.GetValue();

    if( m_settings->m_ThermalReliefSpokeWidth < m_settings->m_ZoneMinThickness )
    {
        DisplayErrorMessage( this, _( "Thermal spoke width cannot be smaller than the minimum width." ) );
        return false;
    }

    m_settings->SetIslandRemovalMode( (ISLAND_REMOVAL_MODE) m_cbRemoveIslands->GetSelection() );
    m_settings->SetMinIslandArea( m_islandThreshold.GetValue() );

    if( m_pourOverChoice && m_pourOverChoice->GetSelection() >= 0 )
        m_settings->SetPourOver( static_cast<POUR_OVER>( m_pourOverChoice->GetSelection() ) );

    // If we use only exportable to others zones parameters, exit here:
    if( aUseExportableSetupOnly )
        return true;

    if( m_netSelector->IsShown() )
        m_settings->m_Netcode = m_netSelector->GetSelectedNetcode();

    m_settings->m_Name = m_tcZoneName->GetValue();

    if( BOARD* board = m_frame->GetBoard() )
        m_settings->m_Name = m_zonesSettingsBag.GetUniqueZoneName( *board, m_settings->m_Name, m_zone );

    // Avoid clobbering theiving zone properties
    if( m_settings->m_FillMode != ZONE_FILL_MODE::COPPER_THIEVING )
    {
        m_settings->m_FillMode = m_cbHatched->GetValue() ? ZONE_FILL_MODE::HATCH_PATTERN : ZONE_FILL_MODE::POLYGONS;
    }

    m_settings->m_isOutlineOnly = m_fillModeChoice && m_fillModeChoice->GetSelection() == NO_FILL;
    m_settings->m_HatchOrientation = m_gridStyleRotation.GetAngleValue();

    // The lines as the Hatch Mode last set them: an orientation edited by hand keeps them, and its angle with them
    m_settings->m_hatchFillLines = m_hatchLines;

    if( m_padSurroundChoice )
        m_settings->m_isSurroundingPadsWithOctagons = m_padSurroundChoice->GetSelection() == 1;

    if( m_minPrimitiveLength )
        m_settings->m_minPrimitiveLength = std::max( 0, m_minPrimitiveLength->GetIntValue() );
    m_settings->m_HatchThickness = m_gridStyleThickness.GetIntValue();
    m_settings->m_HatchGap = m_gridStyleGap.GetIntValue();
    m_settings->m_HatchSmoothingLevel = m_spinCtrlSmoothLevel->GetValue();
    m_settings->m_HatchSmoothingValue = m_spinCtrlSmoothValue->GetValue();

    for( auto& [layer, props] : m_settings->m_LayerProperties )
        props.hatching_offset = std::nullopt;

    for( const auto& [layer, props] : m_layerPropsTable->GetItems() )
        m_settings->m_LayerProperties[layer] = props;

    return true;
}


void PANEL_ZONE_PROPERTIES::onHatched( wxCommandEvent& event [[maybe_unused]] )
{
    bool enable = m_cbHatched->GetValue();
    m_gridStyleThickness.Enable( enable );
    m_gridStyleGap.Enable( enable );
    m_gridStyleRotation.Enable( enable );
    m_staticTextGridSmoothingLevel->Enable( enable );
    m_spinCtrlSmoothLevel->Enable( enable );
    m_staticTextGridSmootingVal->Enable( enable );
    m_spinCtrlSmoothValue->Enable( enable );

    for( wxWindow* window : m_hatchFields )
        window->Enable( enable );
    m_offsetOverridesLabel->Enable( enable );
    m_layerSpecificOverrides->Enable( enable );
    m_bpAddCustomLayer->Enable( enable );
    m_bpDeleteCustomLayer->Enable( enable );
}


void PANEL_ZONE_PROPERTIES::OnAddLayerItem( wxCommandEvent& event [[maybe_unused]] )
{
    m_layerSpecificOverrides->OnAddRow(
            [&]() -> std::pair<int, int>
            {
                if( !m_layerSpecificOverrides->GetTable()->AppendRows( 1 ) )
                {
                    m_copperZoneInfoBar->ShowMessageFor( _( "All zone layers already overridden." ), 8000,
                                                         wxICON_WARNING );
                }

                return { m_layerSpecificOverrides->GetNumberRows() - 1, -1 };
            } );
}


void PANEL_ZONE_PROPERTIES::OnDeleteLayerItem( wxCommandEvent& event [[maybe_unused]] )
{
    m_layerSpecificOverrides->OnDeleteRows(
            [&]( int row )
            {
                m_layerSpecificOverrides->GetTable()->DeleteRows( row, 1 );
            } );
}


void PANEL_ZONE_PROPERTIES::updateInfoBar()
{
    if( m_netSelector->GetSelectedNetcode() <= INVALID_NET_CODE && !m_copperZoneInfoBar->IsShown() )
    {
        m_copperZoneInfoBar->ShowMessage( _( "<no net> will result in an isolated copper island." ), wxICON_WARNING );
    }
    else if( m_copperZoneInfoBar->IsShown() )
    {
        m_copperZoneInfoBar->Dismiss();
    }
}


void PANEL_ZONE_PROPERTIES::buildAltiumPourOptions()
{
    // Fill mode: Solid, Hatched or None, as Altium's three tabs, in place of the Hatched fill check box, which stays
    // as the model of hatching. The page is the Fill page.
    if( wxGridBagSizer* fillGrid = dynamic_cast<wxGridBagSizer*>( m_cbHatched->GetContainingSizer() ) )
    {
        wxWindow* page = m_cbHatched->GetParent();

        fillGrid->Detach( m_cbHatched );
        m_cbHatched->Hide();

        wxBoxSizer* fillModeRow = new wxBoxSizer( wxHORIZONTAL );
        wxString    fillModes[] = { _( "Solid" ), _( "Hatched" ), _( "None" ) };

        m_fillModeChoice = new wxChoice( page, wxID_ANY, wxDefaultPosition, wxDefaultSize, 3, fillModes );
        m_fillModeChoice->SetToolTip( _( "None draws the outline only and never fills the pour" ) );
        fillModeRow->Add( new wxStaticText( page, wxID_ANY, _( "Fill mode:" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT,
                          5 );
        fillModeRow->Add( m_fillModeChoice, 1, wxALIGN_CENTER_VERTICAL );
        fillGrid->Add( fillModeRow, wxGBPosition( 0, 0 ), wxGBSpan( 1, 3 ), wxEXPAND | wxALL, 5 );

        // A row whose controls are all hidden (Track width, but for None) takes no height; the sizer's default is 20
        fillGrid->SetEmptyCellSize( wxSize( 0, 0 ) );

        // Altium's Hatched tab: Hatch Mode beside the orientation it sets, KiCad's hatch rows moved down one for it,
        // then Surround Pads With and Min Prim Length after them. Enabled for Hatched and greyed otherwise, as KiCad's
        // hatch rows are.
        for( int gridRow = 5; gridRow >= 1; --gridRow )
        {
            for( int column = 0; column < 3; ++column )
            {
                if( wxGBSizerItem* item = fillGrid->FindItemAtPosition( wxGBPosition( gridRow, column ) ) )
                    item->SetPos( wxGBPosition( gridRow + 1, column ) );
            }
        }

        auto addHatchRow = [&]( int aRow, const wxString& aLabel, wxWindow* aControl, wxStaticText* aUnits )
        {
            wxStaticText* label = new wxStaticText( page, wxID_ANY, aLabel );

            fillGrid->Add( label, wxGBPosition( aRow, 0 ), wxGBSpan( 1, 1 ),
                           wxALIGN_CENTER_VERTICAL | wxBOTTOM | wxLEFT, 5 );
            fillGrid->Add( aControl, wxGBPosition( aRow, 1 ), wxGBSpan( 1, aUnits ? 1 : 2 ),
                           wxEXPAND | wxBOTTOM | wxRIGHT | wxLEFT | wxALIGN_CENTER_VERTICAL, 5 );
            m_hatchFields.push_back( label );
            m_hatchFields.push_back( aControl );

            if( aUnits )
            {
                fillGrid->Add( aUnits, wxGBPosition( aRow, 2 ), wxGBSpan( 1, 1 ),
                               wxALIGN_CENTER_VERTICAL | wxBOTTOM | wxRIGHT, 5 );
                m_hatchFields.push_back( aUnits );
            }

            return label;
        };

        wxString hatchModes[] = { _( "90 Degree" ), _( "45 Degree" ), _( "Horizontal" ), _( "Vertical" ) };

        m_hatchModeChoice = new wxChoice( page, wxID_ANY, wxDefaultPosition, wxDefaultSize, 4, hatchModes );
        m_hatchModeChoice->SetToolTip( _( "90 and 45 Degree hatch both ways and set the orientation; Horizontal and "
                                          "Vertical hatch one way, along or across it. None is chosen at any other "
                                          "orientation" ) );
        addHatchRow( 1, _( "Hatch mode:" ), m_hatchModeChoice, nullptr );

        wxString padSurrounds[] = { _( "Arcs" ), _( "Octagons" ) };

        m_padSurroundChoice = new wxChoice( page, wxID_ANY, wxDefaultPosition, wxDefaultSize, 2, padSurrounds );
        m_padSurroundChoice->SetToolTip( _( "The shape of the ring that joins a pad to the hatch" ) );
        addHatchRow( 7, _( "Surround pads with:" ), m_padSurroundChoice, nullptr );

        wxTextCtrl*   minPrimitiveCtrl = new wxTextCtrl( page, wxID_ANY, wxEmptyString );
        wxStaticText* minPrimitiveUnits = new wxStaticText( page, wxID_ANY, _( "mm" ) );
        wxStaticText* minPrimitiveLabel =
                addHatchRow( 8, _( "Min prim length:" ), minPrimitiveCtrl, minPrimitiveUnits );

        minPrimitiveCtrl->SetToolTip( _( "Pieces of hatch shorter than this are left out; 0 keeps them all" ) );
        m_minPrimitiveLength =
                std::make_unique<UNIT_BINDER>( m_frame, minPrimitiveLabel, minPrimitiveCtrl, minPrimitiveUnits );

        m_hatchModeChoice->Bind( wxEVT_CHOICE,
                                 [this]( wxCommandEvent& )
                                 {
                                     onHatchMode();
                                 } );
        m_tcGridStyleOrientation->Bind( wxEVT_TEXT,
                                        [this]( wxCommandEvent& aEvent )
                                        {
                                            showHatchMode();
                                            aEvent.Skip();
                                        } );

        // Altium's None tab adds Track width to the rows above, which it shares. A pour here that is None is never
        // filled, so the row is greyed, and it shows Altium's one track width: KiCad's hatch width.
        const wxString unused = _( "Not used: a pour with no fill has only its outline" );
        const int      row = 9;

        wxStaticText* trackWidthLabel = new wxStaticText( page, wxID_ANY, _( "Track width:" ) );
        wxTextCtrl*   trackWidthCtrl = new wxTextCtrl( page, wxID_ANY, wxEmptyString );
        wxStaticText* trackWidthUnits = new wxStaticText( page, wxID_ANY, _( "mm" ) );

        for( wxWindow* window : { static_cast<wxWindow*>( trackWidthLabel ), static_cast<wxWindow*>( trackWidthCtrl ),
                                  static_cast<wxWindow*>( trackWidthUnits ) } )
        {
            window->Enable( false );
            window->SetToolTip( unused );
            m_noFillFields.push_back( window );
        }

        fillGrid->Add( trackWidthLabel, wxGBPosition( row, 0 ), wxGBSpan( 1, 1 ),
                       wxALIGN_CENTER_VERTICAL | wxBOTTOM | wxLEFT, 5 );
        fillGrid->Add( trackWidthCtrl, wxGBPosition( row, 1 ), wxGBSpan( 1, 1 ),
                       wxEXPAND | wxBOTTOM | wxRIGHT | wxLEFT | wxALIGN_CENTER_VERTICAL, 5 );
        fillGrid->Add( trackWidthUnits, wxGBPosition( row, 2 ), wxGBSpan( 1, 1 ),
                       wxALIGN_CENTER_VERTICAL | wxBOTTOM | wxRIGHT, 5 );
        m_noFillTrackWidth = std::make_unique<UNIT_BINDER>( m_frame, trackWidthLabel, trackWidthCtrl, trackWidthUnits );

        // Arc approximation and Optimal void rotation go under the hatch offset overrides and their buttons, in that
        // column's spare height, so the page is no taller than its hatch rows and the manager's table below keeps
        // its rows on a 1080p screen
        if( wxSizer* offsetColumn = m_offsetOverridesLabel->GetContainingSizer() )
        {
            // Arc approximation is the board's maximum error in KiCad, not each pour's
            const int   maxError = m_frame->GetBoard()->GetDesignSettings().m_MaxError;
            wxBoxSizer* arcRow = new wxBoxSizer( wxHORIZONTAL );

            arcRow->Add( new wxStaticText( page, wxID_ANY, _( "Arc approximation:" ) ), 0,
                         wxALIGN_CENTER_VERTICAL | wxRIGHT, 5 );
            arcRow->Add( new wxStaticText( page, wxID_ANY,
                                           wxString::Format( _( "%s (board setting)" ),
                                                             m_frame->MessageTextFromValue( maxError ) ) ),
                         0, wxALIGN_CENTER_VERTICAL );
            offsetColumn->Add( arcRow, 0, wxLEFT | wxRIGHT | wxTOP, 5 );

            m_cbOptimalVoidRotation = new wxCheckBox( page, wxID_ANY, _( "Optimal void rotation" ) );
            m_cbOptimalVoidRotation->Enable( false );
            m_cbOptimalVoidRotation->SetToolTip(
                    _( "Not available yet: what Altium does with it has not been captured" ) );
            offsetColumn->Add( m_cbOptimalVoidRotation, 0, wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, 5 );
        }

        // Tab runs down the page as it reads: Fill mode, Hatch mode, KiCad's hatch rows, then Surround pads with and
        // Min prim length. Created after the base page, they would otherwise come last.
        m_fillModeChoice->MoveBeforeInTabOrder( m_tcGridStyleOrientation );
        m_hatchModeChoice->MoveAfterInTabOrder( m_fillModeChoice );
        m_padSurroundChoice->MoveAfterInTabOrder( m_spinCtrlSmoothValue );
        minPrimitiveCtrl->MoveAfterInTabOrder( m_padSurroundChoice );

        for( size_t page_index = 0; page_index < m_notebook->GetPageCount(); ++page_index )
        {
            if( m_notebook->GetPage( page_index ) == page )
                m_notebook->SetPageText( page_index, _( "Fill" ) );
        }

        m_fillModeChoice->Bind( wxEVT_CHOICE,
                                [this]( wxCommandEvent& )
                                {
                                    onFillMode();
                                } );
    }

    // Remove Dead Copper and Remove Islands Less Than, in place of KiCad's island choice, which stays the model
    if( wxGridBagSizer* general = dynamic_cast<wxGridBagSizer*>( m_cbRemoveIslands->GetContainingSizer() ) )
    {
        wxWindow* parent = m_cbRemoveIslands->GetParent();

        general->Detach( m_removeIslandsLabel );
        general->Detach( m_cbRemoveIslands );
        m_removeIslandsLabel->Hide();
        m_cbRemoveIslands->Hide();
        m_islandThresholdLabel->SetLabel( wxEmptyString );

        m_cbRemoveDeadCopper = new wxCheckBox( parent, wxID_ANY, _( "Remove dead copper" ) );
        m_cbRemoveDeadCopper->SetToolTip( _( "Remove copper connected to nothing" ) );
        m_cbRemoveSmallIslands = new wxCheckBox( parent, wxID_ANY, _( "Remove islands less than:" ) );
        m_cbRemoveSmallIslands->SetToolTip( _( "Remove islands connected to nothing that are smaller than this. "
                                               "Removing dead copper removes them all" ) );

        general->Add( m_cbRemoveDeadCopper, wxGBPosition( 1, 0 ), wxGBSpan( 1, 1 ), wxALIGN_CENTER_VERTICAL | wxRIGHT,
                      5 );
        general->Add( m_cbRemoveSmallIslands, wxGBPosition( 1, 1 ), wxGBSpan( 1, 1 ), wxALIGN_CENTER_VERTICAL, 5 );

        for( wxCheckBox* checkBox : { m_cbRemoveDeadCopper, m_cbRemoveSmallIslands } )
        {
            checkBox->Bind( wxEVT_CHECKBOX,
                            [this]( wxCommandEvent& )
                            {
                                onIslandChecks();
                            } );
        }
    }

    // Remove Necks Less Than, in place of the Minimum width label
    if( wxGridBagSizer* clearances = dynamic_cast<wxGridBagSizer*>( m_minWidthLabel->GetContainingSizer() ) )
    {
        clearances->Detach( m_minWidthLabel );
        m_minWidthLabel->Hide();

        m_cbRemoveNecks = new wxCheckBox( m_minWidthLabel->GetParent(), wxID_ANY, _( "Remove necks less than:" ) );
        m_cbRemoveNecks->SetToolTip( _( "Remove copper narrower than this. Unticked, the pour keeps its narrowest "
                                        "parts, down to what the filler can make" ) );
        clearances->Add( m_cbRemoveNecks, wxGBPosition( 1, 0 ), wxGBSpan( 1, 1 ),
                         wxALIGN_CENTER_VERTICAL | wxBOTTOM | wxLEFT, 5 );
        m_cbRemoveNecks->Bind( wxEVT_CHECKBOX,
                               [this]( wxCommandEvent& )
                               {
                                   m_minWidth.Enable( m_cbRemoveNecks->GetValue() );
                               } );
    }
}


void PANEL_ZONE_PROPERTIES::onHatchMode()
{
    if( !m_hatchModeChoice || m_hatchModeChoice->GetSelection() == wxNOT_FOUND )
        return;

    EDA_ANGLE orientation = m_gridStyleRotation.GetAngleValue();

    POLYGON_POURS::ApplyHatchMode( static_cast<POLYGON_POURS::HATCH_MODE>( m_hatchModeChoice->GetSelection() ),
                                   m_hatchLines, orientation );

    if( orientation != m_gridStyleRotation.GetAngleValue() )
        m_gridStyleRotation.SetAngleValue( orientation );
}


void PANEL_ZONE_PROPERTIES::showHatchMode()
{
    if( !m_hatchModeChoice )
        return;

    const std::optional<POLYGON_POURS::HATCH_MODE> mode =
            POLYGON_POURS::HatchModeFor( m_hatchLines, m_gridStyleRotation.GetAngleValue() );

    m_hatchModeChoice->SetSelection( mode ? static_cast<int>( *mode ) : wxNOT_FOUND );
}


void PANEL_ZONE_PROPERTIES::onFillMode()
{
    if( !m_fillModeChoice )
        return;

    const int mode = m_fillModeChoice->GetSelection();

    m_cbHatched->SetValue( mode == HATCHED_FILL );

    wxCommandEvent event;
    onHatched( event );

    for( wxWindow* window : m_noFillFields )
        window->Show( mode == NO_FILL );

    if( m_noFillTrackWidth )
        m_noFillTrackWidth->SetValue( m_gridStyleThickness.GetValue() );

    if( DIALOG_SHIM* dlg = dynamic_cast<DIALOG_SHIM*>( wxGetTopLevelParent( this ) ) )
        dlg->Layout();
}


void PANEL_ZONE_PROPERTIES::onIslandChecks()
{
    if( !m_cbRemoveDeadCopper )
        return;

    m_cbRemoveIslands->SetSelection( static_cast<int>(
            POLYGON_POURS::IslandRemovalFor( m_cbRemoveDeadCopper->GetValue(), m_cbRemoveSmallIslands->GetValue() ) ) );

    wxCommandEvent event;
    OnRemoveIslandsSelection( event );
}
