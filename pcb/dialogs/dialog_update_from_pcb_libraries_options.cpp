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
#include "dialog_update_from_pcb_libraries_options.h"

#include <wx/bitmap.h>
#include <wx/brush.h>
#include <wx/button.h>
#include <wx/dataview.h>
#include <wx/dcmemory.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <board.h>
#include <layer_ids.h>
#include <lset.h>
#include <pcb_base_frame.h>
#include <settings/color_settings.h>
#include <update_from_libraries_model.h>
#include <widgets/split_button.h>


namespace
{

enum INCLUDE_MENU_ID
{
    ID_INCLUDE_ALL = wxID_HIGHEST + 1,
    ID_INCLUDE_NONE,
    ID_INCLUDE_SELECTED,
    ID_EXCLUDE_SELECTED
};

constexpr int COLUMN_SWATCH = 0;
constexpr int COLUMN_INCLUDE = 2;


wxBitmap swatch( const KIGFX::COLOR4D& aColor, int aSize )
{
    wxBitmap   bitmap( aSize, aSize );
    wxMemoryDC dc( bitmap );
    dc.SetBackground( wxBrush( aColor.WithAlpha( 1.0 ).ToColour() ) );
    dc.Clear();
    dc.SetPen( *wxBLACK_PEN );
    dc.SetBrush( *wxTRANSPARENT_BRUSH );
    dc.DrawRectangle( 0, 0, aSize, aSize );
    dc.SelectObject( wxNullBitmap );
    return bitmap;
}

} // namespace


DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS::DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS( PCB_BASE_FRAME* aFrame ) :
        DIALOG_SHIM( aFrame, wxID_ANY, _( "Update From PCB Libraries - Options" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_layerList( nullptr ),
        m_padHolesRow( -1 ),
        m_viaHolesRow( -1 )
{
    wxBoxSizer* outer = new wxBoxSizer( wxVERTICAL );

    wxStaticText* heading = new wxStaticText( this, wxID_ANY, _( "Layers To Include" ) );
    heading->SetFont( heading->GetFont().Bold() );
    outer->Add( heading, 0, wxLEFT | wxRIGHT | wxTOP, 10 );
    outer->Add( new wxStaticText( this, wxID_ANY, _( "Which layers would you like to include in the comparison?" ) ), 0,
                wxALL, 10 );

    m_layerList = new wxDataViewListCtrl( this, wxID_ANY, wxDefaultPosition, FromDIP( wxSize( 360, 320 ) ),
                                          wxDV_MULTIPLE | wxDV_ROW_LINES );
    m_layerList->SetName( wxS( "UpdateFromLibrariesLayers" ) );
    m_layerList->AppendBitmapColumn( wxEmptyString, COLUMN_SWATCH, wxDATAVIEW_CELL_INERT, FromDIP( 28 ) );
    m_layerList->AppendTextColumn( _( "Layer Name" ), wxDATAVIEW_CELL_INERT, FromDIP( 220 ) );
    m_layerList->AppendToggleColumn( _( "Include" ), wxDATAVIEW_CELL_ACTIVATABLE, FromDIP( 70 ) );

    BOARD*          board = aFrame->GetBoard();
    COLOR_SETTINGS* colors = aFrame->GetColorSettings();
    int             swatchSize = FromDIP( 14 );

    auto addRow = [&]( const wxString& aName, const KIGFX::COLOR4D& aColor )
    {
        wxVector<wxVariant> row;
        row.push_back( wxVariant( swatch( aColor, swatchSize ) ) );
        row.push_back( wxVariant( aName ) );
        row.push_back( wxVariant( true ) );
        m_layerList->AppendItem( row );
    };

    // The board's used layers in its own order, then the two hole rows, every one ticked as Altium opens the dialog
    for( PCB_LAYER_ID layer : UsedBoardLayers( *board ).UIOrder() )
    {
        m_layers.push_back( layer );
        addRow( board->GetLayerName( layer ), colors->GetColor( layer ) );
    }

    m_padHolesRow = static_cast<int>( m_layers.size() );
    addRow( _( "Pad Holes" ), colors->GetColor( LAYER_PAD_PLATEDHOLES ) );
    m_viaHolesRow = m_padHolesRow + 1;
    addRow( _( "Via Holes" ), colors->GetColor( LAYER_VIA_HOLES ) );

    outer->Add( m_layerList, 1, wxEXPAND | wxLEFT | wxRIGHT, 10 );

    SPLIT_BUTTON* includeButton = new SPLIT_BUTTON( this, wxID_ANY, _( "Include All" ) );
    includeButton->SetName( wxS( "UpdateFromLibrariesInclude" ) );
    wxMenu* includeMenu = includeButton->GetSplitButtonMenu();
    includeMenu->Append( ID_INCLUDE_ALL, _( "Include All" ) );
    includeMenu->Append( ID_INCLUDE_NONE, _( "Include None" ) );
    includeMenu->AppendSeparator();
    includeMenu->Append( ID_INCLUDE_SELECTED, _( "Include Selected" ) );
    includeMenu->Append( ID_EXCLUDE_SELECTED, _( "Don't Include Selected" ) );

    wxBoxSizer* includeRow = new wxBoxSizer( wxHORIZONTAL );
    includeRow->AddStretchSpacer();
    includeRow->Add( includeButton, 0 );
    outer->Add( includeRow, 0, wxEXPAND | wxALL, 10 );

    includeButton->Bind( wxEVT_BUTTON,
                         [this]( wxCommandEvent& )
                         {
                             SetIncluded( true, false );
                         } );
    includeMenu->Bind( wxEVT_MENU,
                       [this]( wxCommandEvent& aEvent )
                       {
                           switch( aEvent.GetId() )
                           {
                           case ID_INCLUDE_ALL: SetIncluded( true, false ); break;
                           case ID_INCLUDE_NONE: SetIncluded( false, false ); break;
                           case ID_INCLUDE_SELECTED: SetIncluded( true, true ); break;
                           case ID_EXCLUDE_SELECTED: SetIncluded( false, true ); break;
                           default: break;
                           }
                       } );

    // Update All Footprints at the left, OK and Cancel at the right
    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );
    wxButton*   updateAll = new wxButton( this, wxID_YES, _( "Update All Footprints (Create ECO)" ) );
    updateAll->SetName( wxS( "UpdateFromLibrariesUpdateAll" ) );
    updateAll->SetToolTip( _(
            "Make a change order that updates every component whose footprint differs from its library footprint" ) );
    buttons->Add( updateAll, 0, wxALIGN_CENTER_VERTICAL );
    buttons->AddStretchSpacer();

    wxStdDialogButtonSizer* standard = new wxStdDialogButtonSizer();
    wxButton*               okButton = new wxButton( this, wxID_OK );
    standard->AddButton( okButton );
    standard->AddButton( new wxButton( this, wxID_CANCEL ) );
    standard->Realize();
    buttons->Add( standard, 0 );
    outer->Add( buttons, 0, wxEXPAND | wxALL, 10 );

    updateAll->Bind( wxEVT_BUTTON,
                     [this]( wxCommandEvent& )
                     {
                         EndModal( wxID_YES );
                     } );

    SetSizerAndFit( outer );
    SetupStandardButtons();

    // OK has the focus as the dialog opens, so Return is OK; the list takes the focus when it is clicked
    okButton->SetDefault();
    SetInitialFocus( okButton );
    finishDialogSettings();
}


void DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS::OnCharHook( wxKeyEvent& aEvent )
{
    bool      isEnter = aEvent.GetKeyCode() == WXK_RETURN || aEvent.GetKeyCode() == WXK_NUMPAD_ENTER;
    wxWindow* focus = wxWindow::FindFocus();
    bool      isInList = focus && ( focus == m_layerList || m_layerList->IsDescendant( focus ) );

    // The list has no cell editors (its names are read-only and its ticks toggle in place), so Return there is
    // always the dialog's; Shift and Control with Return keep their meanings in DIALOG_SHIM
    if( isEnter && isInList && !aEvent.HasAnyModifiers() )
    {
        wxCommandEvent ok( wxEVT_BUTTON, wxID_OK );
        ok.SetEventObject( FindWindow( wxID_OK ) );
        ProcessWindowEvent( ok );
        return;
    }

    DIALOG_SHIM::OnCharHook( aEvent );
}


bool DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS::isIncluded( int aRow ) const
{
    return m_layerList->GetToggleValue( aRow, COLUMN_INCLUDE );
}


void DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS::SetIncluded( bool aIsIncluded, bool aIsOnlySelected )
{
    for( int row = 0; row < m_layerList->GetItemCount(); ++row )
    {
        if( !aIsOnlySelected || m_layerList->IsRowSelected( row ) )
            m_layerList->SetToggleValue( aIsIncluded, row, COLUMN_INCLUDE );
    }
}


FOOTPRINT_DIFF_LAYERS DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS::GetLayers() const
{
    // A layer not listed (used by a library footprint alone) is compared: only a row unticked leaves its layer out
    FOOTPRINT_DIFF_LAYERS layers;
    layers.m_layers = LSET::AllLayersMask();

    for( size_t row = 0; row < m_layers.size(); ++row )
    {
        if( !isIncluded( static_cast<int>( row ) ) )
            layers.m_layers.reset( m_layers[row] );
    }

    layers.m_isPadHolesIncluded = isIncluded( m_padHolesRow );
    layers.m_isViaHolesIncluded = isIncluded( m_viaHolesRow );
    return layers;
}
