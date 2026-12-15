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
#include "dialog_update_from_pcb_libraries.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/collpane.h>
#include <wx/dataview.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/menu.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textfile.h>

#include <board.h>
#include <footprint.h>
#include <footprint_preview_panel.h>
#include <kiway.h>
#include <pcb_base_frame.h>
#include <view/view.h>
#include <view/view_overlay.h>
#include <widgets/split_button.h>


namespace
{

enum UPDATE_MENU_ID
{
    ID_UPDATE_ALL = wxID_HIGHEST + 1,
    ID_UPDATE_NONE
};

constexpr int PARTS_COLUMN_UPDATE = 6;


/// A copy of the library footprint placed, turned and flipped as the board's, for the preview to lay over it.
std::shared_ptr<FOOTPRINT> placedLibraryCopy( const FOOTPRINT& aBoardFootprint, const FOOTPRINT& aLibrary )
{
    std::shared_ptr<FOOTPRINT> copy( static_cast<FOOTPRINT*>( aLibrary.Clone() ) );
    copy->SetParent( nullptr );

    if( aBoardFootprint.IsFlipped() != copy->IsFlipped() )
        copy->Flip( { 0, 0 }, FLIP_DIRECTION::TOP_BOTTOM );

    copy->SetOrientation( aBoardFootprint.GetOrientation() );
    copy->SetPosition( aBoardFootprint.GetPosition() );
    return copy;
}

} // namespace


DIALOG_UPDATE_FROM_PCB_LIBRARIES::DIALOG_UPDATE_FROM_PCB_LIBRARIES( PCB_BASE_FRAME*                        aFrame,
                                                                    std::vector<UPDATE_FROM_LIBRARIES_ROW> aRows ) :
        DIALOG_SHIM( aFrame, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX ),
        m_frame( aFrame ),
        m_rows( std::move( aRows ) ),
        m_currentRow( -1 ),
        m_hasPadHolesTab( false ),
        m_partsPane( nullptr ),
        m_partsList( nullptr ),
        m_detailsTitle( nullptr ),
        m_layerTabs( nullptr ),
        m_primitiveList( nullptr ),
        m_densitySlider( nullptr ),
        m_preview( nullptr )
{
    wxFileName boardFile( aFrame->GetBoard()->GetFileName() );
    SetTitle( wxString::Format( _( "Update From PCB Libraries [%s]" ), boardFile.GetFullName() ) );

    wxBoxSizer* outer = new wxBoxSizer( wxVERTICAL );

    // The parts list, in a section that folds away
    m_partsPane = new wxCollapsiblePane( this, wxID_ANY, PartsListTitle( m_rows ), wxDefaultPosition, wxDefaultSize,
                                         wxCP_DEFAULT_STYLE | wxCP_NO_TLW_RESIZE );
    m_partsPane->Expand();
    wxWindow*   partsWindow = m_partsPane->GetPane();
    wxBoxSizer* partsSizer = new wxBoxSizer( wxVERTICAL );

    m_partsList = new wxDataViewListCtrl( partsWindow, wxID_ANY, wxDefaultPosition, FromDIP( wxSize( -1, 180 ) ),
                                          wxDV_SINGLE | wxDV_ROW_LINES );
    m_partsList->SetName( wxS( "UpdateFromLibrariesParts" ) );
    m_partsList->AppendTextColumn( _( "Selected" ), wxDATAVIEW_CELL_INERT, FromDIP( 70 ) );
    m_partsList->AppendTextColumn( _( "Designator" ), wxDATAVIEW_CELL_INERT, FromDIP( 90 ) );
    m_partsList->AppendTextColumn( _( "Footprint" ), wxDATAVIEW_CELL_INERT, FromDIP( 160 ) );
    m_partsList->AppendTextColumn( _( "Library Footprint" ), wxDATAVIEW_CELL_INERT, FromDIP( 160 ) );
    m_partsList->AppendTextColumn( _( "Path" ), wxDATAVIEW_CELL_INERT, FromDIP( 240 ) );
    m_partsList->AppendTextColumn( _( "Match" ), wxDATAVIEW_CELL_INERT, FromDIP( 60 ) );
    m_partsList->AppendToggleColumn( _( "Update" ), wxDATAVIEW_CELL_ACTIVATABLE, FromDIP( 60 ) );
    partsSizer->Add( m_partsList, 1, wxEXPAND );

    SPLIT_BUTTON* updateButton = new SPLIT_BUTTON( partsWindow, wxID_ANY, _( "Update All" ) );
    updateButton->SetName( wxS( "UpdateFromLibrariesUpdateAllRows" ) );
    wxMenu* updateMenu = updateButton->GetSplitButtonMenu();
    updateMenu->Append( ID_UPDATE_ALL, _( "Update All" ) );
    updateMenu->Append( ID_UPDATE_NONE, _( "Update None" ) );
    partsSizer->Add( updateButton, 0, wxTOP, 4 );
    partsWindow->SetSizer( partsSizer );
    outer->Add( m_partsPane, 0, wxEXPAND | wxALL, 8 );

    // The details of the chosen component: its title, the layer tabs, the primitives beside the preview
    m_detailsTitle = new wxStaticText( this, wxID_ANY, wxEmptyString );
    m_detailsTitle->SetFont( m_detailsTitle->GetFont().Bold() );
    outer->Add( m_detailsTitle, 0, wxLEFT | wxRIGHT, 8 );

    m_layerTabs = new wxNotebook( this, wxID_ANY );
    m_layerTabs->SetName( wxS( "UpdateFromLibrariesLayerTabs" ) );
    outer->Add( m_layerTabs, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 8 );

    wxSplitterWindow* splitter =
            new wxSplitterWindow( this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE | wxSP_3DSASH );

    m_primitiveList = new wxDataViewListCtrl( splitter, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                              wxDV_SINGLE | wxDV_ROW_LINES | wxDV_VARIABLE_LINE_HEIGHT );
    m_primitiveList->SetName( wxS( "UpdateFromLibrariesPrimitives" ) );
    m_primitiveList->AppendTextColumn( _( "Object Type" ), wxDATAVIEW_CELL_INERT, FromDIP( 90 ) );
    m_primitiveList->AppendTextColumn( _( "Identifier" ), wxDATAVIEW_CELL_INERT, FromDIP( 70 ) );
    m_primitiveList->AppendTextColumn( _( "Detail" ), wxDATAVIEW_CELL_INERT, FromDIP( 340 ) );

    wxPanel*    previewPanel = new wxPanel( splitter );
    wxBoxSizer* previewSizer = new wxBoxSizer( wxVERTICAL );
    wxBoxSizer* densityRow = new wxBoxSizer( wxHORIZONTAL );
    densityRow->Add( new wxStaticText( previewPanel, wxID_ANY, _( "Highlight Cell Density:" ) ), 0,
                     wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    m_densitySlider = new wxSlider( previewPanel, wxID_ANY, 16, 4, 64 );
    m_densitySlider->SetName( wxS( "UpdateFromLibrariesDensity" ) );
    densityRow->Add( m_densitySlider, 1, wxEXPAND );
    previewSizer->Add( densityRow, 0, wxEXPAND | wxBOTTOM, 4 );

    m_preview = FOOTPRINT_PREVIEW_PANEL::New( &aFrame->Kiway(), previewPanel, aFrame );
    m_preview->SetUserUnits( aFrame->GetUserUnits() );
    previewSizer->Add( m_preview, 1, wxEXPAND );
    previewPanel->SetSizer( previewSizer );

    splitter->SplitVertically( m_primitiveList, previewPanel, FromDIP( 520 ) );
    splitter->SetMinimumPaneSize( FromDIP( 160 ) );
    outer->Add( splitter, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    // Create Report at the left; Accept Changes and Close at the right
    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );
    wxButton*   reportButton = new wxButton( this, wxID_ANY, _( "Create Report..." ) );
    buttons->Add( reportButton, 0 );
    buttons->AddStretchSpacer();
    wxButton* acceptButton = new wxButton( this, wxID_APPLY, _( "Accept Changes (Create ECO)" ) );
    acceptButton->SetToolTip(
            _( "Make a change order that updates the ticked components from their library footprints" ) );
    buttons->Add( acceptButton, 0, wxRIGHT, 6 );
    buttons->Add( new wxButton( this, wxID_CLOSE, _( "Close" ) ), 0 );
    outer->Add( buttons, 0, wxEXPAND | wxALL, 8 );

    // Esc is Close: the window has no Cancel button for wxDialog to find, so without this Esc does nothing. Return is
    // left to the lists, so that no stray key accepts the changes
    SetEscapeId( wxID_CLOSE );

    SetSizer( outer );

    m_partsList->Bind( wxEVT_DATAVIEW_SELECTION_CHANGED,
                       [this]( wxDataViewEvent& )
                       {
                           int row = m_partsList->GetSelectedRow();

                           if( row != wxNOT_FOUND && row != m_currentRow )
                           {
                               m_currentRow = row;
                               showDetails();
                           }
                       } );
    m_partsList->Bind( wxEVT_DATAVIEW_ITEM_VALUE_CHANGED,
                       [this]( wxDataViewEvent& aEvent )
                       {
                           int row = m_partsList->ItemToRow( aEvent.GetItem() );

                           if( row != wxNOT_FOUND && aEvent.GetColumn() == PARTS_COLUMN_UPDATE )
                               m_rows[row].m_isUpdate = m_partsList->GetToggleValue( row, PARTS_COLUMN_UPDATE );
                       } );
    updateButton->Bind( wxEVT_BUTTON,
                        [this]( wxCommandEvent& )
                        {
                            SetAllUpdate( true );
                        } );
    updateMenu->Bind( wxEVT_MENU,
                      [this]( wxCommandEvent& aEvent )
                      {
                          SetAllUpdate( aEvent.GetId() == ID_UPDATE_ALL );
                      } );
    m_layerTabs->Bind( wxEVT_NOTEBOOK_PAGE_CHANGED,
                       [this]( wxBookCtrlEvent& )
                       {
                           showPrimitives();
                       } );
    m_densitySlider->Bind( wxEVT_SLIDER,
                           [this]( wxCommandEvent& )
                           {
                               showHighlight();
                           } );
    reportButton->Bind( wxEVT_BUTTON,
                        [this]( wxCommandEvent& )
                        {
                            writeReport();
                        } );
    acceptButton->Bind( wxEVT_BUTTON,
                        [this]( wxCommandEvent& )
                        {
                            EndModal( wxID_APPLY );
                        } );
    Bind(
            wxEVT_BUTTON,
            [this]( wxCommandEvent& )
            {
                EndModal( wxID_CLOSE );
            },
            wxID_CLOSE );

    fillPartsList();

    // The first component that differs is the one shown, as a click on it would show it
    auto firstMismatch = std::find_if( m_rows.begin(), m_rows.end(),
                                       []( const UPDATE_FROM_LIBRARIES_ROW& aRow )
                                       {
                                           return !aRow.IsMatch();
                                       } );

    if( !m_rows.empty() )
        SelectRow( firstMismatch != m_rows.end() ? static_cast<int>( firstMismatch - m_rows.begin() ) : 0 );

    finishDialogSettings();

    // After finishDialogSettings, whose SetSizeHints fits the window to its sizers' minimum: sized before it, the
    // window opened at about half this width, with every column cut short and the Update column out of sight. The sash
    // is placed again at the real size, because the splitter clamped it while the window was at its fitted size
    SetSize( FromDIP( wxSize( 1100, 760 ) ) );
    Layout();
    splitter->SetSashPosition( FromDIP( 520 ) );
}


DIALOG_UPDATE_FROM_PCB_LIBRARIES::~DIALOG_UPDATE_FROM_PCB_LIBRARIES()
{
    if( m_preview )
    {
        if( m_highlight )
            m_preview->GetView()->Remove( m_highlight.get() );

        m_preview->SetEvtHandlerEnabled( false );
        m_preview->StopDrawing();
    }
}


void DIALOG_UPDATE_FROM_PCB_LIBRARIES::fillPartsList()
{
    m_partsList->DeleteAllItems();

    for( const UPDATE_FROM_LIBRARIES_ROW& row : m_rows )
    {
        wxVector<wxVariant> values;
        values.push_back( wxVariant( row.m_footprint->IsSelected() ? wxString( wxS( "✓" ) ) : wxString() ) );
        values.push_back( wxVariant( row.m_designator ) );
        values.push_back( wxVariant( row.m_footprintName ) );
        values.push_back( wxVariant( row.m_libraryFootprint ) );
        values.push_back( wxVariant( ShortenLibraryPath( row.m_path ) ) );
        values.push_back( wxVariant( row.IsMatch() ? wxString( wxS( "✓" ) ) : wxString( wxS( "✕" ) ) ) );
        values.push_back( wxVariant( row.m_isUpdate ) );
        m_partsList->AppendItem( values );
    }
}


void DIALOG_UPDATE_FROM_PCB_LIBRARIES::SelectRow( int aRow )
{
    if( aRow < 0 || aRow >= static_cast<int>( m_rows.size() ) )
        return;

    m_partsList->SelectRow( aRow );
    m_currentRow = aRow;
    showDetails();
}


void DIALOG_UPDATE_FROM_PCB_LIBRARIES::SetAllUpdate( bool aIsUpdate )
{
    for( size_t row = 0; row < m_rows.size(); ++row )
    {
        m_rows[row].m_isUpdate = aIsUpdate;
        m_partsList->SetToggleValue( aIsUpdate, static_cast<int>( row ), PARTS_COLUMN_UPDATE );
    }
}


const UPDATE_FROM_LIBRARIES_ROW* DIALOG_UPDATE_FROM_PCB_LIBRARIES::currentRow() const
{
    if( m_currentRow < 0 || m_currentRow >= static_cast<int>( m_rows.size() ) )
        return nullptr;

    return &m_rows[m_currentRow];
}


void DIALOG_UPDATE_FROM_PCB_LIBRARIES::showDetails()
{
    const UPDATE_FROM_LIBRARIES_ROW* row = currentRow();

    if( !row )
        return;

    // A tab for all layers, then one per layer that differs with its count, then Pad Holes
    m_layerTabs->DeleteAllPages();
    m_tabLayers = row->m_diff.LayersWithDifferences();
    m_hasPadHolesTab = row->m_diff.CountPadHoles() > 0;

    m_layerTabs->AddPage( new wxPanel( m_layerTabs ), _( "All layers" ), true );

    for( PCB_LAYER_ID layer : m_tabLayers )
    {
        m_layerTabs->AddPage( new wxPanel( m_layerTabs ),
                              wxString::Format( wxS( "%s [%d]" ), m_frame->GetBoard()->GetLayerName( layer ),
                                                row->m_diff.CountOnLayer( layer ) ) );
    }

    if( m_hasPadHolesTab )
    {
        m_layerTabs->AddPage( new wxPanel( m_layerTabs ),
                              wxString::Format( wxS( "%s [%d]" ), _( "Pad Holes" ), row->m_diff.CountPadHoles() ) );
    }

    // Both copies laid over each other, the library's placed as the board's
    std::shared_ptr<FOOTPRINT> board( static_cast<FOOTPRINT*>( row->m_footprint->Clone() ) );
    board->SetParent( nullptr );
    std::shared_ptr<FOOTPRINT> library = row->m_library ? placedLibraryCopy( *row->m_footprint, *row->m_library )
                                                        : std::shared_ptr<FOOTPRINT>( new FOOTPRINT( nullptr ) );

    m_preview->DisplayFootprints( board, library );
    showPrimitives();
}


bool DIALOG_UPDATE_FROM_PCB_LIBRARIES::isOnChosenTab( const FOOTPRINT_DIFF_PRIMITIVE& aPrimitive ) const
{
    int tab = m_layerTabs->GetSelection();

    if( tab <= 0 )
        return true;

    if( tab - 1 < static_cast<int>( m_tabLayers.size() ) )
        return aPrimitive.m_layers.Contains( m_tabLayers[tab - 1] );

    return m_hasPadHolesTab && aPrimitive.m_hasHole;
}


void DIALOG_UPDATE_FROM_PCB_LIBRARIES::showPrimitives()
{
    const UPDATE_FROM_LIBRARIES_ROW* row = currentRow();

    if( !row )
        return;

    int      tab = m_layerTabs->GetSelection();
    wxString tabName = tab >= 0 ? m_layerTabs->GetPageText( tab ) : _( "All layers" );

    m_detailsTitle->SetLabel( wxString::Format( _( "Difference Details For %s (%s) - %s" ), row->m_designator,
                                                row->m_footprintName, tabName ) );

    m_primitiveList->DeleteAllItems();

    for( const FOOTPRINT_DIFF_PRIMITIVE& primitive : row->m_diff.m_primitives )
    {
        if( !isOnChosenTab( primitive ) )
            continue;

        wxVector<wxVariant> values;
        values.push_back( wxVariant( primitive.m_objectType ) );
        values.push_back( wxVariant( primitive.m_identifier ) );
        values.push_back( wxVariant( primitive.m_detail ) );
        m_primitiveList->AppendItem( values );
    }

    showHighlight();
    Layout();
}


void DIALOG_UPDATE_FROM_PCB_LIBRARIES::showHighlight()
{
    const UPDATE_FROM_LIBRARIES_ROW* row = currentRow();
    KIGFX::VIEW*                     view = m_preview->GetView();

    if( !m_highlight )
    {
        m_highlight = view->MakeOverlay();
        view->Add( m_highlight.get() );
    }

    m_highlight->Clear();

    if( row )
    {
        // The differing areas, as grid cells over the footprint: finer as the density rises
        BOX2I area = row->m_footprint->GetBoundingBox( false );

        for( const FOOTPRINT_DIFF_PRIMITIVE& primitive : row->m_diff.m_primitives )
            area.Merge( primitive.m_boundingBox );

        long long side = std::max<long long>( area.GetWidth(), area.GetHeight() );
        int       cell = static_cast<int>( std::max<long long>( 1, side / m_densitySlider->GetValue() ) );

        m_highlight->SetIsFill( true );
        m_highlight->SetIsStroke( false );
        m_highlight->SetFillColor( KIGFX::COLOR4D( 1.0, 1.0, 1.0, 0.3 ) );

        for( int y = area.GetTop(); y < area.GetBottom(); y += cell )
        {
            for( int x = area.GetLeft(); x < area.GetRight(); x += cell )
            {
                BOX2I cellBox( VECTOR2I( x, y ), VECTOR2I( cell, cell ) );

                bool isLit = std::any_of( row->m_diff.m_primitives.begin(), row->m_diff.m_primitives.end(),
                                          [&]( const FOOTPRINT_DIFF_PRIMITIVE& aPrimitive )
                                          {
                                              return isOnChosenTab( aPrimitive )
                                                     && aPrimitive.m_boundingBox.Intersects( cellBox );
                                          } );

                if( isLit )
                    m_highlight->Rectangle( VECTOR2D( x, y ), VECTOR2D( x + cell, y + cell ) );
            }
        }
    }

    view->Update( m_highlight.get() );
    m_preview->ForceRefresh();
}


void DIALOG_UPDATE_FROM_PCB_LIBRARIES::writeReport()
{
    wxFileDialog dialog( this, _( "Create Report" ), wxEmptyString, wxS( "update_from_pcb_libraries.txt" ),
                         _( "Text files (*.txt)|*.txt" ), wxFD_SAVE | wxFD_OVERWRITE_PROMPT );

    if( dialog.ShowModal() != wxID_OK )
        return;

    // A plain text report: Altium's is HTML from a template that was not installed where it was recorded
    wxTextFile report( dialog.GetPath() );

    if( report.Exists() )
        report.Open();
    else
        report.Create();

    report.Clear();
    report.AddLine( GetTitle() );
    report.AddLine( PartsListTitle( m_rows ) );

    for( const UPDATE_FROM_LIBRARIES_ROW& row : m_rows )
    {
        report.AddLine( wxEmptyString );
        report.AddLine( wxString::Format( wxS( "%s\t%s\t%s\t%s" ), row.m_designator, row.m_footprintName, row.m_path,
                                          row.IsMatch() ? _( "Match" ) : _( "Differs" ) ) );

        for( const FOOTPRINT_DIFF_PRIMITIVE& primitive : row.m_diff.m_primitives )
        {
            report.AddLine( wxString::Format( wxS( "\t%s\t%s\t%s" ), primitive.m_objectType, primitive.m_identifier,
                                              primitive.m_detail ) );
        }
    }

    report.Write();
}
