/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2015 Jean-Pierre Charras, jean-pierre.charras at wanadoo.fr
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

#include <wx/button.h>
#include <wx/intl.h>
#include <wx/listbox.h>
#include <wx/sizer.h>
#include <wx/statline.h>
#include <wx/stattext.h>

#include <pgm_base.h>
#include <settings/settings_manager.h>
#include <pcbnew_settings.h>
#include <footprint_editor_settings.h>
#include <config_map.h>
#include <panel_display_options.h>
#include <dialogs/panel_gal_options.h>
#include <widgets/color_swatch.h>
#include <wx/checkbox.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>


static const UTIL::CFG_MAP<TRACK_CLEARANCE_MODE> clearanceModeMap =
{
    { SHOW_WITH_VIA_WHILE_ROUTING,             2 },     // Default
    { DO_NOT_SHOW_CLEARANCE,                   0 },
    { SHOW_WHILE_ROUTING,                      1 },
    { SHOW_WITH_VIA_WHILE_ROUTING_OR_DRAGGING, 3 },
    { SHOW_WITH_VIA_ALWAYS,                    4 },
};


PANEL_DISPLAY_OPTIONS::PANEL_DISPLAY_OPTIONS( wxWindow* aParent, APP_SETTINGS_BASE* aAppSettings ) :
        PANEL_DISPLAY_OPTIONS_BASE( aParent ),
        m_isPCBEdit( dynamic_cast<PCBNEW_SETTINGS*>( aAppSettings ) != nullptr )
{
    m_galOptsPanel = new PANEL_GAL_OPTIONS( this, aAppSettings );
    m_galOptionsSizer->Add( m_galOptsPanel, 1, wxEXPAND|wxRIGHT, 5 );

    m_optionsBook->SetSelection( m_isPCBEdit ? 1 : 0 );

    if( m_isPCBEdit )
    {
        // Live highlighting: Altium's Board Insight Display > Live Highlighting. It goes under the hover options.
        wxWindow* page = m_hoverOn->GetParent();
        wxSizer*  sizer = m_hoverOn->GetContainingSizer();

        m_liveHighlightOn =
                new wxCheckBox( page, wxID_ANY, _( "Highlight the net under the cursor (live highlighting)" ) );
        m_liveHighlightOn->SetToolTip( _( "Altium-style live highlighting: the net of the object under the cursor is "
                                          "outlined and everything else dims, easing in and out" ) );
        sizer->Add( m_liveHighlightOn, 0, wxBOTTOM | wxLEFT | wxRIGHT, 5 );

        m_liveHighlightShiftOnly =
                new wxCheckBox( page, wxID_ANY, _( "Live highlighting only when the Shift key is down" ) );
        m_liveHighlightShiftOnly->SetToolTip( _( "Hovering highlights a net only while Shift is held" ) );
        sizer->Add( m_liveHighlightShiftOnly, 0, wxBOTTOM | wxLEFT | wxRIGHT, 5 );

        wxBoxSizer*   colorRow = new wxBoxSizer( wxHORIZONTAL );
        wxStaticText* colorLabel = new wxStaticText( page, wxID_ANY, _( "Live highlighting outline color" ) );
        colorRow->Add( colorLabel, 0, wxALIGN_CENTER_VERTICAL | wxALL, 5 );

        m_liveHighlightColor = new COLOR_SWATCH( page, KIGFX::COLOR4D( 1.0, 0.96, 0.62, 1.0 ), wxID_ANY,
                                                 KIGFX::COLOR4D( 0.0, 0.0, 0.0, 1.0 ),
                                                 KIGFX::COLOR4D( 1.0, 0.96, 0.62, 1.0 ), SWATCH_SMALL );
        m_liveHighlightColor->SetToolTip( _( "The outline drawn round the highlighted net, with a dark or light edge "
                                             "under it so that it shows on any board" ) );
        colorRow->Add( m_liveHighlightColor, 0, wxALIGN_CENTER_VERTICAL | wxALL, 5 );
        sizer->Add( colorRow, 0, wxLEFT | wxRIGHT | wxBOTTOM, 5 );

        createLayerDrawingOrderControls();
    }
}


void PANEL_DISPLAY_OPTIONS::createLayerDrawingOrderControls()
{
    // The list is Altium's Layer Drawing Order: the layer classes, the one drawn on top first, and three buttons
    wxWindow* page = this;

    // The new group goes at the foot of the left column (grid, cursor, pads and clearance outlines), which has height
    // to spare; the right column holds the page's other groups and is full
    wxSizer* pageSizer = GetSizer()
                                 ->GetItem( static_cast<size_t>( 0 ) )
                                 ->GetSizer()
                                 ->GetItem( static_cast<size_t>( 0 ) )
                                 ->GetSizer();
    size_t   position = pageSizer->GetItemCount();

    // The last group of the column (pads and clearance outlines) stretches to fill the column; it keeps its own height
    // now, which gives the list the room
    if( wxSizer* padsSizer = pageSizer->GetItem( position - 1 )->GetSizer() )
    {
        for( wxSizerItem* item : padsSizer->GetChildren() )
            item->SetProportion( 0 );
    }

    wxStaticText* label = new wxStaticText( page, wxID_ANY, _( "Layer Drawing Order" ) );
    pageSizer->Insert( position++, label, 0, wxTOP | wxRIGHT | wxLEFT, 18 );
    pageSizer->Insert( position++,
                       new wxStaticLine( page, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLI_HORIZONTAL ), 0,
                       wxEXPAND | wxTOP | wxBOTTOM, 2 );

    wxBoxSizer* row = new wxBoxSizer( wxHORIZONTAL );

    m_layerOrderList = new wxListBox( page, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxLB_SINGLE );
    m_layerOrderList->SetName( wxS( "LayerDrawingOrderList" ) );
    m_layerOrderList->SetToolTip( _( "The layer class at the top of the list is drawn on top." ) );

    // A smaller face lets more of the sixteen classes show; the list scrolls for the rest
    m_layerOrderList->SetFont( m_layerOrderList->GetFont().Smaller() );
    m_layerOrderList->SetMinSize( wxSize( FromDIP( 190 ), 7 * FromDIP( 22 ) + FromDIP( 4 ) ) );
    row->Add( m_layerOrderList, 1, wxEXPAND | wxALL, 5 );

    wxBoxSizer* buttons = new wxBoxSizer( wxVERTICAL );
    m_promoteButton = new wxButton( page, wxID_ANY, _( "Promote" ) );
    m_demoteButton = new wxButton( page, wxID_ANY, _( "Demote" ) );
    m_defaultOrderButton = new wxButton( page, wxID_ANY, _( "Default" ) );
    m_promoteButton->SetName( wxS( "LayerDrawingOrderPromote" ) );
    m_demoteButton->SetName( wxS( "LayerDrawingOrderDemote" ) );
    m_defaultOrderButton->SetName( wxS( "LayerDrawingOrderDefault" ) );
    buttons->Add( m_promoteButton, 0, wxEXPAND | wxBOTTOM, 5 );
    buttons->Add( m_demoteButton, 0, wxEXPAND | wxBOTTOM, 5 );
    buttons->Add( m_defaultOrderButton, 0, wxEXPAND, 0 );
    row->Add( buttons, 0, wxALL, 5 );

    pageSizer->Insert( position, row, 0, wxEXPAND | wxRIGHT | wxLEFT, 5 );

    m_layerOrderList->Bind( wxEVT_LISTBOX, &PANEL_DISPLAY_OPTIONS::onLayerDrawingOrderSelection, this );
    m_promoteButton->Bind( wxEVT_BUTTON, &PANEL_DISPLAY_OPTIONS::onPromote, this );
    m_demoteButton->Bind( wxEVT_BUTTON, &PANEL_DISPLAY_OPTIONS::onDemote, this );
    m_defaultOrderButton->Bind( wxEVT_BUTTON, &PANEL_DISPLAY_OPTIONS::onDefaultOrder, this );

    m_layerDrawingOrder = DefaultLayerDrawingOrder();
    fillLayerDrawingOrderList( -1 );
    page->Layout();
    Layout();
}


void PANEL_DISPLAY_OPTIONS::fillLayerDrawingOrderList( int aSelectedIndex )
{
    if( !m_layerOrderList )
        return;

    m_layerOrderList->Clear();

    for( LAYER_DRAWING_CLASS drawingClass : m_layerDrawingOrder )
        m_layerOrderList->Append( LayerDrawingClassLabel( drawingClass ) );

    if( aSelectedIndex >= 0 && aSelectedIndex < static_cast<int>( m_layerDrawingOrder.size() ) )
        m_layerOrderList->SetSelection( aSelectedIndex );

    updateLayerDrawingOrderButtons();
}


void PANEL_DISPLAY_OPTIONS::updateLayerDrawingOrderButtons()
{
    const int selected = m_layerOrderList->GetSelection();

    m_promoteButton->Enable( selected > 0 );
    m_demoteButton->Enable( selected != wxNOT_FOUND && selected + 1 < static_cast<int>( m_layerDrawingOrder.size() ) );
    m_defaultOrderButton->Enable( m_layerDrawingOrder != DefaultLayerDrawingOrder() );
}


void PANEL_DISPLAY_OPTIONS::onLayerDrawingOrderSelection( wxCommandEvent& )
{
    updateLayerDrawingOrderButtons();
}


void PANEL_DISPLAY_OPTIONS::onPromote( wxCommandEvent& )
{
    const int selected = m_layerOrderList->GetSelection();

    if( selected != wxNOT_FOUND )
        fillLayerDrawingOrderList(
                static_cast<int>( PromoteLayerDrawingClass( m_layerDrawingOrder, static_cast<size_t>( selected ) ) ) );
}


void PANEL_DISPLAY_OPTIONS::onDemote( wxCommandEvent& )
{
    const int selected = m_layerOrderList->GetSelection();

    if( selected != wxNOT_FOUND )
        fillLayerDrawingOrderList(
                static_cast<int>( DemoteLayerDrawingClass( m_layerDrawingOrder, static_cast<size_t>( selected ) ) ) );
}


void PANEL_DISPLAY_OPTIONS::onDefaultOrder( wxCommandEvent& )
{
    m_layerDrawingOrder = DefaultLayerDrawingOrder();
    fillLayerDrawingOrderList( m_layerOrderList->GetSelection() );
}


PANEL_DISPLAY_OPTIONS::~PANEL_DISPLAY_OPTIONS()
{
}


void PANEL_DISPLAY_OPTIONS::loadPCBSettings( PCBNEW_SETTINGS* aCfg )
{
    int i = UTIL::GetConfigForVal( clearanceModeMap, aCfg->m_Display.m_TrackClearance );
    m_OptDisplayTracksClearance->SetSelection( i );

    m_OptDisplayPadClearence->SetValue( aCfg->m_Display.m_PadClearance );
    m_OptUseViaColorForNormalTHPadstacks->SetValue( aCfg->m_Display.m_UseViaColorForNormalTHPadstacks );
    m_OptDisplayPadNumber->SetValue( aCfg->m_ViewersDisplay.m_DisplayPadNumbers );
    m_ShowNetNamesOption->SetSelection( aCfg->m_Display.m_NetNames );
    m_checkForceShowFieldsWhenFPSelected->SetValue( aCfg->m_Display.m_ForceShowFieldsWhenFPSelected );
    m_live3Drefresh->SetValue( aCfg->IsLive3DRefreshOn() );
    m_checkCrossProbeCenter->SetValue( aCfg->m_CrossProbing.center_on_items );
    m_checkCrossProbeZoom->SetValue( aCfg->m_CrossProbing.zoom_to_fit );
    m_checkCrossProbeAutoHighlight->SetValue( aCfg->m_CrossProbing.auto_highlight );
    m_checkCrossProbeFlash->SetValue( aCfg->m_CrossProbing.flash_selection );
    m_hoverOn->SetValue( aCfg->m_IsHoverOn );
    m_hoverDelay->SetValue( aCfg->m_HoverDelayMilliseconds );
    m_hoverOpacity->SetValue( aCfg->m_HoverOpacityPercent );
    m_liveHighlightOn->SetValue( aCfg->m_IsLiveHighlightOn );
    m_liveHighlightShiftOnly->SetValue( aCfg->m_IsLiveHighlightShiftOnly );
    m_liveHighlightColor->SetSwatchColor( aCfg->m_LiveHighlightOutlineColor, false );

    m_layerDrawingOrder = LayerDrawingOrderFromKeys( aCfg->m_LayerDrawingOrder );
    fillLayerDrawingOrderList( m_layerOrderList ? m_layerOrderList->GetSelection() : -1 );
}


bool PANEL_DISPLAY_OPTIONS::TransferDataToWindow()
{
    if( m_isPCBEdit )
        loadPCBSettings( GetAppSettings<PCBNEW_SETTINGS>( "pcb" ) );

    m_galOptsPanel->TransferDataToWindow();

    return true;
}


/*
 * Update variables with new options
 */
bool PANEL_DISPLAY_OPTIONS::TransferDataFromWindow()
{
    m_galOptsPanel->TransferDataFromWindow();

    if( m_isPCBEdit )
    {
        if( PCBNEW_SETTINGS* cfg = GetAppSettings<PCBNEW_SETTINGS>( "pcb" ) )
        {
            int i = m_OptDisplayTracksClearance->GetSelection();
            cfg->m_Display.m_TrackClearance = UTIL::GetValFromConfig( clearanceModeMap, i );

            cfg->m_Display.m_PadClearance = m_OptDisplayPadClearence->GetValue();
            cfg->m_Display.m_UseViaColorForNormalTHPadstacks = m_OptUseViaColorForNormalTHPadstacks->GetValue();
            cfg->m_ViewersDisplay.m_DisplayPadNumbers = m_OptDisplayPadNumber->GetValue();
            cfg->m_Display.m_NetNames = m_ShowNetNamesOption->GetSelection();
            cfg->m_Display.m_ForceShowFieldsWhenFPSelected = m_checkForceShowFieldsWhenFPSelected->GetValue();

            // A box left as it was keeps the default; one the user changed is theirs, on or off
            if( m_live3Drefresh->GetValue() != cfg->IsLive3DRefreshOn() )
            {
                cfg->m_Display.m_Live3DRefresh = m_live3Drefresh->GetValue();
                cfg->m_Display.m_Live3DRefreshMode = m_live3Drefresh->GetValue() ? 1 : 0;
            }

            cfg->m_CrossProbing.center_on_items = m_checkCrossProbeCenter->GetValue();
            cfg->m_CrossProbing.zoom_to_fit = m_checkCrossProbeZoom->GetValue();
            cfg->m_CrossProbing.auto_highlight = m_checkCrossProbeAutoHighlight->GetValue();
            cfg->m_CrossProbing.flash_selection = m_checkCrossProbeFlash->GetValue();
            cfg->m_IsHoverOn = m_hoverOn->GetValue();
            cfg->m_HoverDelayMilliseconds = m_hoverDelay->GetValue();
            cfg->m_HoverOpacityPercent = m_hoverOpacity->GetValue();
            cfg->m_IsLiveHighlightOn = m_liveHighlightOn->GetValue();
            cfg->m_IsLiveHighlightShiftOnly = m_liveHighlightShiftOnly->GetValue();
            cfg->m_LiveHighlightOutlineColor = m_liveHighlightColor->GetSwatchColor().WithAlpha( 1.0 );
            cfg->m_LayerDrawingOrder = LayerDrawingOrderToKeys( m_layerDrawingOrder );
        }
    }

    return true;
}


void PANEL_DISPLAY_OPTIONS::ResetPanel()
{
    if( m_isPCBEdit )
    {
        PCBNEW_SETTINGS cfg;
        cfg.Load(); // Loading without a file will init to defaults

        loadPCBSettings( &cfg );
        m_galOptsPanel->ResetPanel( &cfg );
    }
    else
    {
        FOOTPRINT_EDITOR_SETTINGS cfg;
        cfg.Load(); // Loading without a file will init to defaults

        m_galOptsPanel->ResetPanel( &cfg );
    }
}
