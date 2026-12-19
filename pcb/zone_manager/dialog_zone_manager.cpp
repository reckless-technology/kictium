/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2023 Ethan Chien <liangtie.qian@gmail.com>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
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

#include <algorithm>
#include <memory>
#include <optional>
#include <wx/dataview.h>
#include <wx/debug.h>
#include <wx/event.h>
#include <wx/gdicmn.h>
#include <wx/utils.h>
#include <wx/wupdlock.h>
#include <pcb_edit_frame.h>
#include <wx/string.h>
#include <pcb_draw_panel_gal.h>
#include <tool/tool_manager.h>
#include <tools/pcb_selection_tool.h>
#include <view/view.h>
#include <widgets/appearance_controls.h>
#include <widgets/std_bitmap_button.h>
#include <widgets/wx_progress_reporters.h>
#include <zone.h>
#include <zone_settings_bag.h>
#include <board.h>
#include <bitmaps.h>
#include <string_utils.h>
#include <zone_filler.h>
#include <zone_utils.h>
#include <zone_pour_state.h>
#include <wx/button.h>

#include <zone_manager/model_zones_overview.h>
#include <dialogs/panel_zone_properties.h>
#include <zone_manager/zone_preview_notebook.h>
#include "dialog_zone_manager.h"
#include "panel_zone_outline_vertices.h"
#include "zone_new_pour.h"
#include "zone_pour_order.h"
#include "zone_pour_rules.h"

#include <board_design_settings.h>
#include <dialogs/dialog_unit_entry.h>
#include <drc/drc_engine.h>
#include <drc/rule_editor/drc_polygon_connect.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_view.h>
#include <wx/arrstr.h>
#include <wx/choicdlg.h>
#include <wx/menu.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/textdlg.h>
#include <wx/variant.h>


DIALOG_ZONE_MANAGER::DIALOG_ZONE_MANAGER( PCB_BASE_FRAME* aParent ) :
        DIALOG_ZONE_MANAGER_BASE( aParent ),
        m_pcbFrame( aParent ),
        m_zoneSettingsBag( aParent->GetBoard() ),
        m_priorityDragIndex( {} ),
        m_isFillingZones( false ),
        m_zoneFillComplete( false ),
        m_zonesToDelete(),
        m_canvasSelectReady( false )
{
#ifdef __APPLE__
    m_sizerZoneOP->InsertSpacer( m_sizerZoneOP->GetItemCount(), 5 );
#endif

    m_btnMoveTop->SetBitmap( KiBitmapBundle( BITMAPS::small_top ) );
    m_btnMoveUp->SetBitmap( KiBitmapBundle( BITMAPS::small_up ) );
    m_btnMoveDown->SetBitmap( KiBitmapBundle( BITMAPS::small_down ) );
    m_btnMoveBottom->SetBitmap( KiBitmapBundle( BITMAPS::small_bottom ) );
    m_btnDelete->SetBitmap( KiBitmapBundle( BITMAPS::small_trash ) );
    m_btnAutoAssign->SetBitmap( KiBitmapBundle( BITMAPS::small_sort_desc ) );

    // The buttons under the table, each opening a menu (Altium's Repour..., Shelving..., Locking... and
    // Violations..., #298)
    wxBoxSizer* pourMenus = new wxBoxSizer( wxHORIZONTAL );

    m_btnRepour = new wxButton( m_listPanel, wxID_ANY, _( "Repour..." ) );
    m_btnRepour->SetToolTip( _( "Repour the modified, selected or violating polygon pours, or all of them" ) );
    m_btnShelving = new wxButton( m_listPanel, wxID_ANY, _( "Shelving..." ) );
    m_btnShelving->SetToolTip( _( "Shelve polygon pours, hiding them with no fill, or unshelve them unpoured" ) );
    m_btnLocking = new wxButton( m_listPanel, wxID_ANY, _( "Locking..." ) );
    m_btnLocking->SetToolTip( _( "Lock or unlock polygon pours" ) );
    m_btnViolations = new wxButton( m_listPanel, wxID_ANY, _( "Violations..." ) );
    m_btnViolations->SetToolTip( _( "Ignore or keep the on-line DRC violations of polygon pours" ) );

    for( wxButton* button : { m_btnRepour, m_btnShelving, m_btnLocking, m_btnViolations } )
        pourMenus->Add( button, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5 );

    // Under the row of priority buttons, in the column that holds the table
    if( wxSizer* listColumn = m_viewZonesOverview->GetContainingSizer() )
        listColumn->Add( pourMenus, 0, wxBOTTOM | wxEXPAND, 5 );

    m_btnRepour->Bind( wxEVT_BUTTON, &DIALOG_ZONE_MANAGER::OnRepourMenuClick, this );
    m_btnShelving->Bind( wxEVT_BUTTON,
                         [this]( wxCommandEvent& )
                         {
                             showChangeMenu( m_btnShelving, _( "Shelve..." ), POLYGON_POURS::POUR_CHANGE::SHELVE,
                                             _( "Unshelve..." ), POLYGON_POURS::POUR_CHANGE::UNSHELVE );
                         } );
    m_btnLocking->Bind( wxEVT_BUTTON,
                        [this]( wxCommandEvent& )
                        {
                            showChangeMenu( m_btnLocking, _( "Lock..." ), POLYGON_POURS::POUR_CHANGE::LOCK,
                                            _( "Unlock..." ), POLYGON_POURS::POUR_CHANGE::UNLOCK );
                        } );
    m_btnViolations->Bind( wxEVT_BUTTON,
                           [this]( wxCommandEvent& )
                           {
                               showChangeMenu( m_btnViolations, _( "Ignore Violations..." ),
                                               POLYGON_POURS::POUR_CHANGE::IGNORE_VIOLATIONS, _( "Keep Violations..." ),
                                               POLYGON_POURS::POUR_CHANGE::KEEP_VIOLATIONS );
                           } );

    // A second row: Altium's New Clearance Rule, Connect Style and Polygon Class (#298)
    wxBoxSizer* ruleMenus = new wxBoxSizer( wxHORIZONTAL );

    m_btnClearanceRule = new wxButton( m_listPanel, wxID_ANY, _( "New C&learance Rule..." ) );
    m_btnClearanceRule->SetToolTip(
            _( "Add a design rule for the clearance of the selected polygon pour or its class" ) );
    m_btnConnectStyle = new wxButton( m_listPanel, wxID_ANY, _( "New Co&nnect Style..." ) );
    m_btnConnectStyle->SetToolTip(
            _( "Add a design rule for how the selected polygon pour, or its class, connects to pads" ) );
    m_btnPourClass = new wxButton( m_listPanel, wxID_ANY, _( "Polygon Cla&ss..." ) );
    m_btnPourClass->SetToolTip( _( "Put the selected polygon pour in a class, which a design rule can name" ) );

    m_btnNewPour = new wxButton( m_listPanel, wxID_ANY, _( "Ne&w Polygon From..." ) );
    m_btnNewPour->SetToolTip( _( "Add a polygon pour copied from the selected one, or following the board outline" ) );

    for( wxButton* button : { m_btnNewPour, m_btnClearanceRule, m_btnConnectStyle, m_btnPourClass } )
        ruleMenus->Add( button, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5 );

    if( wxSizer* listColumn = m_viewZonesOverview->GetContainingSizer() )
        listColumn->Add( ruleMenus, 0, wxBOTTOM | wxEXPAND, 5 );

    m_btnClearanceRule->Bind( wxEVT_BUTTON,
                              [this]( wxCommandEvent& )
                              {
                                  showRuleMenu( m_btnClearanceRule, true );
                              } );
    m_btnConnectStyle->Bind( wxEVT_BUTTON,
                             [this]( wxCommandEvent& )
                             {
                                 showRuleMenu( m_btnConnectStyle, false );
                             } );
    m_btnNewPour->Bind( wxEVT_BUTTON,
                        [this]( wxCommandEvent& )
                        {
                            showNewPourMenu();
                        } );
    m_btnPourClass->Bind( wxEVT_BUTTON,
                          [this]( wxCommandEvent& )
                          {
                              showPourClassMenu();
                          } );

    // Altium's Auto Generate beside KiCad's own auto-assign, which keeps its name and its way (#298)
    m_btnAutoGenerate = new wxButton( m_listPanel, wxID_ANY, _( "Auto &Generate" ) );
    m_btnAutoGenerate->SetToolTip( _( "Order the polygon pours on each layer by outline area, smallest first, as "
                                      "Altium does. Pours of equal area keep their order, and no pour is renamed" ) );

    for( size_t ii = 0; ii < m_sizerZoneOP->GetItemCount(); ++ii )
    {
        if( m_sizerZoneOP->GetItem( ii )->GetWindow() == m_btnAutoAssign )
        {
            m_sizerZoneOP->Insert( ii + 1, m_btnAutoGenerate, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 5 );
            break;
        }
    }

    m_btnAutoGenerate->Bind( wxEVT_BUTTON,
                             [this]( wxCommandEvent& )
                             {
                                 autoGeneratePourOrder();
                             } );

    // Altium's Animate Pour Order (#704), beside Auto Generate, so the rows under it keep their places
    m_btnAnimatePourOrder = new wxButton( m_listPanel, wxID_ANY, _( "Ani&mate Pour Order" ) );
    m_btnAnimatePourOrder->SetToolTip( _( "Choose each polygon pour of the list in turn, showing it alone in the "
                                          "preview, and end on the last; press again or Esc to stop" ) );

    for( size_t ii = 0; ii < m_sizerZoneOP->GetItemCount(); ++ii )
    {
        if( m_sizerZoneOP->GetItem( ii )->GetWindow() == m_btnAutoGenerate )
        {
            m_sizerZoneOP->Insert( ii + 1, m_btnAnimatePourOrder, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 5 );
            break;
        }
    }

    m_btnAnimatePourOrder->Bind( wxEVT_BUTTON,
                                 [this]( wxCommandEvent& )
                                 {
                                     togglePourOrderAnimation();
                                 } );

    m_pourOrderTimer.SetOwner( this );
    Bind(
            wxEVT_TIMER,
            [this]( wxTimerEvent& )
            {
                stepPourOrderAnimation();
            },
            m_pourOrderTimer.GetId() );

    // Esc stops the animation, and only closes the dialog when none is running; a held animation steps on its key
    Bind( wxEVT_CHAR_HOOK,
          [this]( wxKeyEvent& aEvent )
          {
              if( aEvent.GetKeyCode() == WXK_ESCAPE && m_pourOrderAnimation.IsRunning() )
              {
                  stopPourOrderAnimation();
                  return;
              }

              if( aEvent.GetKeyCode() == POLYGON_POURS::POUR_ORDER_STEP_KEY && m_isPourOrderHeld
                  && m_pourOrderAnimation.IsRunning() )
              {
                  stepPourOrderAnimation();
                  return;
              }

              aEvent.Skip();
          } );

    m_panelZoneProperties = new PANEL_ZONE_PROPERTIES( m_zonePanel, aParent, m_zoneSettingsBag );
    m_sizerProperties->Add( m_panelZoneProperties, 1, wxEXPAND, 5 );

    // The preview, and beside it the selected pour's corners (Altium's Outline Vertices, #298), so the dialog keeps
    // its height
    wxBoxSizer* previewRow = new wxBoxSizer( wxHORIZONTAL );

    m_zonePreviewNotebook = new ZONE_PREVIEW_NOTEBOOK( m_zonePanel, aParent );
    previewRow->Add( m_zonePreviewNotebook, 1, wxBOTTOM | wxLEFT | wxRIGHT | wxEXPAND, 5 );

    m_panelOutlineVertices = new PANEL_ZONE_OUTLINE_VERTICES( m_zonePanel, aParent );
    previewRow->Add( m_panelOutlineVertices, 0, wxEXPAND | wxRIGHT | wxBOTTOM, 5 );

    m_sizerPreview->Add( previewRow, 1, wxEXPAND, 0 );
    m_sizerPreview->Layout();
    m_panelOutlineVertices->SetOnChanged(
            [this]( ZONE* aClone )
            {
                // The table's Area and Modified, and the preview, follow the outline
                if( wxDataViewItem item = m_modelZonesOverview->GetItemByZone( aClone ); item.IsOk() )
                    m_modelZonesOverview->RowChanged( m_modelZonesOverview->GetRow( item ) );

                m_zonePreviewNotebook->OnZoneSelectionChanged( aClone );
            } );

    m_modelZonesOverview = new MODEL_ZONES_OVERVIEW( this, m_pcbFrame, m_zoneSettingsBag );

    // Every column at least as wide as its header and its widest cell, so no header or cell is cut, and the list as
    // wide as its columns and a vertical scroll bar, so the dialog's default size has no horizontal scroll bar. Text is
    // measured in the list's font; the paddings cover a header button's and a cell's margins on each platform, and the
    // slack the list's frame and its rules between columns. A text column stops at maximumTextColumnWidth, so a pour on
    // many layers cannot push the properties off the screen.
    const int headerPadding = FromDIP( 24 );
    const int cellPadding = FromDIP( 16 );
    const int maximumTextColumnWidth = FromDIP( 320 );
    int       listWidth = wxSystemSettings::GetMetric( wxSYS_VSCROLL_X, m_viewZonesOverview ) + FromDIP( 12 );

    for( const auto& [k, v] : MODEL_ZONES_OVERVIEW::GetColumnNames() )
    {
        // The least each column needs for its contents
        int width = FromDIP( 50 );

        switch( k )
        {
        case MODEL_ZONES_OVERVIEW::AREA: width = FromDIP( 110 ); break;
        case MODEL_ZONES_OVERVIEW::SHELVED: width = FromDIP( 70 ); break;
        case MODEL_ZONES_OVERVIEW::MODIFIED: width = FromDIP( 75 ); break;
        case MODEL_ZONES_OVERVIEW::LOCKED: width = FromDIP( 65 ); break;
        case MODEL_ZONES_OVERVIEW::IGNORE_ONLINE_DRC: width = FromDIP( 90 ); break;
        case MODEL_ZONES_OVERVIEW::POUR_CLASS: width = FromDIP( 90 ); break;
        default: break;
        }

        wxString title = v;

#ifdef __WXGTK__
        // GTK's header breaks a title at a line feed, so Altium's long title takes two lines and not the width of one
        if( k == MODEL_ZONES_OVERVIEW::IGNORE_ONLINE_DRC )
            title.Replace( wxS( " DRC " ), wxS( "\nDRC " ), false );
#endif

        for( const wxString& line : wxSplit( title, '\n', '\0' ) )
            width = std::max( width, m_viewZonesOverview->GetTextExtent( line ).x + headerPadding );

        if( !MODEL_ZONES_OVERVIEW::IsCheckColumn( k ) )
        {
            for( unsigned row = 0; row < m_modelZonesOverview->GetCount(); ++row )
            {
                wxVariant value;
                m_modelZonesOverview->GetValueByRow( value, row, k );
                int cellWidth = 0;

                if( k == MODEL_ZONES_OVERVIEW::LAYERS )
                {
                    // The layers' color bar, then their names
                    wxDataViewIconText iconText;
                    iconText << value;
                    cellWidth =
                            m_viewZonesOverview->GetTextExtent( iconText.GetText() ).x + FromDIP( LAYER_BAR_WIDTH + 4 );
                }
                else
                {
                    cellWidth = m_viewZonesOverview->GetTextExtent( value.GetString() ).x;
                }

                width = std::max( width, std::min( cellWidth + cellPadding, maximumTextColumnWidth ) );
            }
        }

        listWidth += width;

        if( k == MODEL_ZONES_OVERVIEW::LAYERS )
        {
            m_viewZonesOverview->AppendIconTextColumn( title, k, wxDATAVIEW_CELL_INERT, width );
        }
        else if( MODEL_ZONES_OVERVIEW::IsCheckColumn( k ) )
        {
            // Modified is the pour's state, not a choice
            const wxDataViewCellMode mode =
                    k == MODEL_ZONES_OVERVIEW::MODIFIED ? wxDATAVIEW_CELL_INERT : wxDATAVIEW_CELL_ACTIVATABLE;
            m_viewZonesOverview->AppendToggleColumn( title, k, mode, width, wxALIGN_CENTER );
        }
        else
            m_viewZonesOverview->AppendTextColumn( title, k, wxDATAVIEW_CELL_INERT, width );
    }

    m_viewZonesOverview->SetMinSize( wxSize( listWidth, -1 ) );

    // The list takes the width its columns need and the pour's properties the rest
    if( wxSizerItem* listItem = m_sizerTop->GetItem( m_listPanel ) )
        listItem->SetProportion( 0 );

    m_viewZonesOverview->AssociateModel( m_modelZonesOverview.get() );
    m_modelZonesOverview->SetOnCheck(
            [this]( ZONE* aClone, POLYGON_POURS::POUR_CHANGE aChange )
            {
                changePours( { aClone }, aChange );
            } );
    m_viewZonesOverview->SetLayoutDirection( wxLayout_LeftToRight );

    m_layerFilter->Clear();
    m_layerFilter->Append( _( "All Layers" ) );

    LSET   usedLayers;
    BOARD* board = m_pcbFrame->GetBoard();

    for( ZONE* zone : m_zoneSettingsBag.GetClonedZoneList() )
        usedLayers |= zone->GetLayerSet();

    for( PCB_LAYER_ID layer : usedLayers.Seq() )
    {
        m_layerFilter->Append( board->GetLayerName( layer ),
                               reinterpret_cast<void*>( static_cast<intptr_t>( layer ) ) );
    }

    m_modelZonesOverview->SetLayerFilter( UNDEFINED_LAYER );
    m_layerFilter->SetSelection( 0 );

    Layout();
    m_MainBoxSizer->Fit( this );
    finishDialogSettings();

#if wxUSE_DRAG_AND_DROP
    m_viewZonesOverview->EnableDragSource( wxDF_UNICODETEXT );
    m_viewZonesOverview->EnableDropTarget( wxDF_UNICODETEXT );

    int id = m_viewZonesOverview->GetId();
    Bind( wxEVT_DATAVIEW_ITEM_BEGIN_DRAG, &DIALOG_ZONE_MANAGER::OnBeginDrag, this, id );
    Bind( wxEVT_DATAVIEW_ITEM_DROP_POSSIBLE, &DIALOG_ZONE_MANAGER::OnDropPossible, this, id );
    Bind( wxEVT_DATAVIEW_ITEM_DROP, &DIALOG_ZONE_MANAGER::OnDrop, this, id );
#endif // wxUSE_DRAG_AND_DROP

    Bind( EVT_ZONE_NAME_UPDATE, &DIALOG_ZONE_MANAGER::OnZoneNameUpdate, this );
    Bind( EVT_ZONE_NET_UPDATE, &DIALOG_ZONE_MANAGER::OnZoneNetUpdate, this );
    Bind( EVT_ZONES_OVERVIEW_COUNT_CHANGE, &DIALOG_ZONE_MANAGER::OnZonesTableRowCountChange, this );
    Bind( wxEVT_CHECKBOX, &DIALOG_ZONE_MANAGER::OnCheckBoxClicked, this );
    Bind( wxEVT_IDLE, &DIALOG_ZONE_MANAGER::OnIdle, this );
    Bind( wxEVT_CHAR_HOOK, &DIALOG_ZONE_MANAGER::OnDialogCharHook, this );
    Bind(
            wxEVT_BOOKCTRL_PAGE_CHANGED,
            [this]( wxNotebookEvent& aEvent [[maybe_unused]] )
            {
                Layout();
                SelectZoneOnCanvas( m_panelZoneProperties->GetZone(), m_zonePreviewNotebook->GetCurrentLayer() );
            },
            m_zonePreviewNotebook->GetId() );

    m_canvasSelectReady = true;
}


DIALOG_ZONE_MANAGER::~DIALOG_ZONE_MANAGER()
{
    m_pourOrderTimer.Stop();
}


void DIALOG_ZONE_MANAGER::togglePourOrderAnimation()
{
    if( m_pourOrderAnimation.IsRunning() )
    {
        stopPourOrderAnimation();
        return;
    }

    int first = m_pourOrderAnimation.Start( static_cast<int>( m_modelZonesOverview->GetCount() ) );

    if( first < 0 )
        return;

    m_btnAnimatePourOrder->SetLabel( _( "Stop Ani&mation" ) );
    showPourOrderRow( first );
    wxString setting;
    wxGetEnv( wxS( "KICTIUM_POUR_ORDER_STEP" ), &setting );
    std::optional<int> step = POLYGON_POURS::PourOrderAnimationStep( setting );
    m_isPourOrderHeld = !step;

    if( step )
        m_pourOrderTimer.Start( *step );
}


void DIALOG_ZONE_MANAGER::stepPourOrderAnimation()
{
    // The list changed under it (a filter, a move, a pour added): the rows it counted are gone
    if( m_modelZonesOverview->GetCount() != static_cast<unsigned>( m_pourOrderAnimation.RowCount() ) )
    {
        stopPourOrderAnimation();
        return;
    }

    if( std::optional<int> row = m_pourOrderAnimation.Next() )
        showPourOrderRow( *row );
    else
        stopPourOrderAnimation();
}


void DIALOG_ZONE_MANAGER::stopPourOrderAnimation()
{
    m_pourOrderTimer.Stop();
    m_pourOrderAnimation.Stop();
    m_btnAnimatePourOrder->SetLabel( _( "Ani&mate Pour Order" ) );
}


void DIALOG_ZONE_MANAGER::showPourOrderRow( int aRow )
{
    wxDataViewItem item = m_modelZonesOverview->GetItem( static_cast<unsigned>( aRow ) );

    if( !item.IsOk() )
        return;

    m_isSteppingPourOrder = true;
    m_viewZonesOverview->UnselectAll();
    m_viewZonesOverview->Select( item );
    m_viewZonesOverview->EnsureVisible( item );
    SelectZoneTableItem( item );
    m_isSteppingPourOrder = false;
}


bool DIALOG_ZONE_MANAGER::TransferDataToWindow()
{
    m_modelZonesOverview->ApplyFilter( m_filterCtrl->GetValue(), m_viewZonesOverview->GetSelection() );

    if( m_modelZonesOverview->GetCount() )
        SelectZoneTableItem( m_modelZonesOverview->GetItem( 0 ) );
    else
        m_panelZoneProperties->SetZone( nullptr );

    // Control values set before the dialog is shown may not render, so re-apply them once
    // it is on screen (issue 24797).
    CallAfter(
            [this]()
            {
                if( m_panelZoneProperties->GetZone() )
                    m_panelZoneProperties->TransferZoneSettingsToWindow();
            } );

    return true;
}


void DIALOG_ZONE_MANAGER::PostProcessZoneViewSelChange( wxDataViewItem const& aItem )
{
    bool textCtrlHasFocus = m_filterCtrl->HasFocus();
    long filterInsertPos = m_filterCtrl->GetInsertionPoint();

    if( aItem.IsOk() )
    {
        m_viewZonesOverview->Select( aItem );
        m_viewZonesOverview->EnsureVisible( aItem );
        SelectZoneTableItem( aItem );
    }
    else
    {
        if( m_modelZonesOverview->GetCount() )
        {
            wxDataViewItem first_item = m_modelZonesOverview->GetItem( 0 );
            m_viewZonesOverview->Select( first_item );
            m_viewZonesOverview->EnsureVisible( first_item );
            m_zonePreviewNotebook->OnZoneSelectionChanged( m_modelZonesOverview->GetZone( first_item ) );
        }
        else
        {
            m_zonePreviewNotebook->OnZoneSelectionChanged( nullptr );
        }
    }

    if( textCtrlHasFocus )
    {
        m_filterCtrl->SetFocus();
        m_filterCtrl->SetInsertionPoint( filterInsertPos );
    }
}


void DIALOG_ZONE_MANAGER::GenericProcessChar( wxKeyEvent& aEvent )
{
    aEvent.Skip();
}


void DIALOG_ZONE_MANAGER::OnDialogCharHook( wxKeyEvent& aEvent )
{
    if( aEvent.GetKeyCode() == WXK_UP )
        NavigateZoneSelection( -1 );
    else if( aEvent.GetKeyCode() == WXK_DOWN )
        NavigateZoneSelection( 1 );
    else
        aEvent.Skip();
}


void DIALOG_ZONE_MANAGER::NavigateZoneSelection( int aDirection )
{
    unsigned count = m_modelZonesOverview->GetCount();

    if( count == 0 )
        return;

    wxDataViewItem current = m_viewZonesOverview->GetSelection();
    unsigned       currentRow = 0;

    if( current.IsOk() )
        currentRow = m_modelZonesOverview->GetRow( current );

    int newRow = (int) currentRow + aDirection;
    newRow = std::max( 0, std::min( newRow, (int) count - 1 ) );

    if( !current.IsOk() || (unsigned) newRow != currentRow )
        PostProcessZoneViewSelChange( m_modelZonesOverview->GetItem( (unsigned) newRow ) );
}


void DIALOG_ZONE_MANAGER::OnTableChar( wxKeyEvent& aEvent )
{
    GenericProcessChar( aEvent );
}


void DIALOG_ZONE_MANAGER::OnTableCharHook( wxKeyEvent& aEvent )
{
    GenericProcessChar( aEvent );
}


void DIALOG_ZONE_MANAGER::OnIdle( wxIdleEvent& aEvent [[maybe_unused]] )
{
    WXUNUSED( aEvent )
    m_viewZonesOverview->SetFocus();
    Unbind( wxEVT_IDLE, &DIALOG_ZONE_MANAGER::OnIdle, this );
}


void DIALOG_ZONE_MANAGER::onDialogResize( wxSizeEvent& event )
{
    event.Skip();
}


void DIALOG_ZONE_MANAGER::OnZoneSelectionChanged( ZONE* zone )
{
    wxWindowUpdateLocker updateLock( this );

    m_panelZoneProperties->SetZone( zone );
    m_zonePreviewNotebook->OnZoneSelectionChanged( zone );

    if( m_panelOutlineVertices )
        m_panelOutlineVertices->SetZone( zone );

    Layout();

    SelectZoneOnCanvas( zone );
}


ZONE* DIALOG_ZONE_MANAGER::GetOriginalZone( ZONE* aClone )
{
    for( const auto& [orig, clone] : m_zoneSettingsBag.GetZonesCloneMap() )
    {
        if( clone.get() == aClone )
            return orig;
    }

    return nullptr;
}


void DIALOG_ZONE_MANAGER::SelectZoneOnCanvas( ZONE* aClone, PCB_LAYER_ID aLayer )
{
    // Animate Pour Order leaves the board alone, as Altium's does: the editor's selection, layer and view stay
    if( !m_canvasSelectReady || !m_checkAutoSelect->IsChecked() || !aClone || m_pourOrderAnimation.IsRunning() )
        return;

    ZONE* originalZone = GetOriginalZone( aClone );

    // A pour New Polygon from... added is on the board but not yet in the view, which its commit adds it to
    if( !originalZone || std::ranges::find( m_zonesToAdd, originalZone ) != m_zonesToAdd.end() )
        return;

    PCB_LAYER_ID layer = aLayer;

    if( layer == UNDEFINED_LAYER || !originalZone->GetLayerSet().Contains( layer ) )
    {
        layer = m_pcbFrame->GetActiveLayer();

        if( !originalZone->GetLayerSet().Contains( layer ) )
            layer = originalZone->GetFirstLayer();
    }

    m_pcbFrame->SetActiveLayer( layer );

    if( PCB_BASE_EDIT_FRAME* editFrame = dynamic_cast<PCB_BASE_EDIT_FRAME*>( m_pcbFrame ) )
    {
        if( APPEARANCE_CONTROLS* appearance = editFrame->GetAppearancePanel() )
            appearance->SetLayerVisible( layer, true );
    }

    if( PCB_SELECTION_TOOL* selTool = m_pcbFrame->GetToolManager()->GetTool<PCB_SELECTION_TOOL>() )
    {
        selTool->ClearSelection();
        selTool->AddItemToSel( originalZone, true );
    }

    m_pcbFrame->FocusOnItem( originalZone, layer );
}


void DIALOG_ZONE_MANAGER::OnViewZonesOverviewOnLeftUp( wxMouseEvent& aEvent [[maybe_unused]] )
{
    Bind( wxEVT_IDLE, &DIALOG_ZONE_MANAGER::OnIdle, this );
}


void DIALOG_ZONE_MANAGER::OnDataViewCtrlSelectionChanged( wxDataViewEvent& aEvent )
{
    // A row the user chose ends Animate Pour Order there
    if( m_pourOrderAnimation.IsRunning() && !m_isSteppingPourOrder )
        stopPourOrderAnimation();

    SelectZoneTableItem( aEvent.GetItem() );
}


void DIALOG_ZONE_MANAGER::SelectZoneTableItem( wxDataViewItem const& aItem )
{
    ZONE* zone = m_modelZonesOverview->GetZone( aItem );

    if( !zone )
        return;

    OnZoneSelectionChanged( zone );
}


void DIALOG_ZONE_MANAGER::OnOk( wxCommandEvent& aEvt )
{
    m_panelZoneProperties->TransferZoneSettingsFromWindow();

    m_zoneSettingsBag.UpdateClonedZones();

    if( !saveRules() )
        return;

    for( const auto& [zone, zoneClone] : m_zoneSettingsBag.GetZonesCloneMap() )
    {
        std::map<PCB_LAYER_ID, std::shared_ptr<SHAPE_POLY_SET>> filled_zone_to_restore;
        ZONE* internal_zone = zone; // Duplicate the zone pointer to allow capture on older MacOS (13)

        zone->GetLayerSet().RunOnLayers(
                [&]( PCB_LAYER_ID layer )
                {
                    std::shared_ptr<SHAPE_POLY_SET> fill = internal_zone->GetFilledPolysList( layer );

                    if( fill )
                        filled_zone_to_restore[layer] = fill;
                } );

        *zone = *zoneClone;

        // A pour shelved here has no fill to put back, and one repoured here keeps its new fill
        if( zone->IsShelved() || m_repouredClones.contains( zoneClone.get() ) )
            continue;

        for( const auto& [layer, fill] : filled_zone_to_restore )
            zone->SetFilledPolysList( layer, *fill );
    }

    aEvt.Skip();
}


#if wxUSE_DRAG_AND_DROP

void DIALOG_ZONE_MANAGER::OnBeginDrag( wxDataViewEvent& aEvent )
{
    wxTextDataObject* obj = new wxTextDataObject;
    obj->SetText( "42" ); //FIXME - Workaround for drop on GTK
    aEvent.SetDataObject( obj );
    aEvent.SetDragFlags( wxDrag_AllowMove );
    const wxDataViewItem it = aEvent.GetItem();

    if( it.IsOk() )
        m_priorityDragIndex = m_modelZonesOverview->GetRow( it );
}


void DIALOG_ZONE_MANAGER::OnDropPossible( wxDataViewEvent& aEvent )
{
    aEvent.SetDropEffect( wxDragMove ); // check 'move' drop effect
}


void DIALOG_ZONE_MANAGER::OnDrop( wxDataViewEvent& aEvent )
{
    if( aEvent.GetDataFormat() != wxDF_UNICODETEXT )
    {
        aEvent.Veto();
        return;
    }

    if( !m_priorityDragIndex.has_value() )
        return;

    const wxDataViewItem it = aEvent.GetItem();

    if( !it.IsOk() )
    {
        aEvent.Veto();
        return;
    }

    unsigned int                  drop_index = m_modelZonesOverview->GetRow( it );
    const std::optional<unsigned> rtn = m_modelZonesOverview->SwapZonePriority( *m_priorityDragIndex, drop_index );

    if( rtn.has_value() )
    {
        const wxDataViewItem item = m_modelZonesOverview->GetItem( *rtn );

        if( item.IsOk() )
            m_viewZonesOverview->Select( item );
    }
}

#endif // wxUSE_DRAG_AND_DROP


void DIALOG_ZONE_MANAGER::OnMoveTopClick( wxCommandEvent& aEvent [[maybe_unused]] )
{
    MoveSelectedZonePriority( ZONE_INDEX_MOVEMENT::MOVE_TO_TOP );
}


void DIALOG_ZONE_MANAGER::OnMoveUpClick( wxCommandEvent& aEvent [[maybe_unused]] )
{
    MoveSelectedZonePriority( ZONE_INDEX_MOVEMENT::MOVE_UP );
}


void DIALOG_ZONE_MANAGER::OnMoveDownClick( wxCommandEvent& aEvent [[maybe_unused]] )
{
    MoveSelectedZonePriority( ZONE_INDEX_MOVEMENT::MOVE_DOWN );
}


void DIALOG_ZONE_MANAGER::OnMoveBottomClick( wxCommandEvent& aEvent [[maybe_unused]] )
{
    MoveSelectedZonePriority( ZONE_INDEX_MOVEMENT::MOVE_TO_BOTTOM );
}


ZONE* DIALOG_ZONE_MANAGER::selectedClone() const
{
    return m_modelZonesOverview->GetZone( m_viewZonesOverview->GetSelection() );
}


void DIALOG_ZONE_MANAGER::changePours( const std::vector<ZONE*>& aClones, POLYGON_POURS::POUR_CHANGE aChange )
{
    using POLYGON_POURS::POUR_CHANGE;

    // The properties panel holds the shown pour's settings, its lock among them, and writes them back
    m_panelZoneProperties->TransferZoneSettingsFromWindow();

    for( ZONE* clone : POLYGON_POURS::Change( aClones, aChange ) )
    {
        // OK writes each pour's settings onto it, so they carry the lock too
        if( aChange == POUR_CHANGE::LOCK || aChange == POUR_CHANGE::UNLOCK )
        {
            if( std::shared_ptr<ZONE_SETTINGS> settings = m_zoneSettingsBag.GetZoneSettings( clone ) )
                settings->m_Locked = clone->IsLocked();
        }

        // A pour shelved or unshelved here no longer has the fill this dialog gave it
        if( aChange == POUR_CHANGE::SHELVE || aChange == POUR_CHANGE::UNSHELVE )
            m_repouredClones.erase( clone );

        if( wxDataViewItem item = m_modelZonesOverview->GetItemByZone( clone ); item.IsOk() )
            m_modelZonesOverview->RowChanged( m_modelZonesOverview->GetRow( item ) );
    }

    m_panelZoneProperties->TransferZoneSettingsToWindow();
    m_zonePreviewNotebook->OnZoneSelectionChanged( m_panelZoneProperties->GetZone() );
}


void DIALOG_ZONE_MANAGER::showChangeMenu( wxButton* aButton, const wxString& aDoTitle, POLYGON_POURS::POUR_CHANGE aDo,
                                          const wxString& aUndoTitle, POLYGON_POURS::POUR_CHANGE aUndo )
{
    wxMenu menu;

    // Each submenu holds All Polygons and Selected Polygons, as the capture's Shelve... does
    auto addSubmenu = [&]( const wxString& aTitle, POLYGON_POURS::POUR_CHANGE aChange )
    {
        wxMenu*     submenu = new wxMenu;
        wxMenuItem* all = submenu->Append( wxID_ANY, _( "&All Polygons" ) );
        wxMenuItem* selected = submenu->Append( wxID_ANY, _( "&Selected Polygons" ) );

        selected->Enable( selectedClone() != nullptr );

        submenu->Bind(
                wxEVT_MENU,
                [this, aChange]( wxCommandEvent& )
                {
                    changePours( m_zoneSettingsBag.GetClonedZoneList(), aChange );
                },
                all->GetId() );
        submenu->Bind(
                wxEVT_MENU,
                [this, aChange]( wxCommandEvent& )
                {
                    changePours( { selectedClone() }, aChange );
                },
                selected->GetId() );

        menu.AppendSubMenu( submenu, aTitle );
    };

    addSubmenu( aDoTitle, aDo );
    addSubmenu( aUndoTitle, aUndo );

    aButton->PopupMenu( &menu, wxPoint( 0, aButton->GetSize().y ) );
}


void DIALOG_ZONE_MANAGER::OnRepourMenuClick( wxCommandEvent& aEvent [[maybe_unused]] )
{
    using POLYGON_POURS::REPOUR_SCOPE;

    // The counts are of the pours as the panel now has them
    m_panelZoneProperties->TransferZoneSettingsFromWindow();
    m_zoneSettingsBag.UpdateClonedZones();

    const BOARD&              board = *m_pcbFrame->GetBoard();
    const std::vector<ZONE*>& clones = m_zoneSettingsBag.GetClonedZoneList();
    wxMenu                    menu;

    for( REPOUR_SCOPE scope : { REPOUR_SCOPE::MODIFIED_POURS, REPOUR_SCOPE::SELECTED_POURS,
                                REPOUR_SCOPE::VIOLATING_POURS, REPOUR_SCOPE::ALL_POURS } )
    {
        std::vector<ZONE*> pours = POLYGON_POURS::PoursToRepour( board, clones, selectedClone(), scope );

        if( scope == REPOUR_SCOPE::ALL_POURS )
            menu.AppendSeparator();

        wxMenuItem* item =
                menu.Append( wxID_ANY, POLYGON_POURS::RepourScopeCaption( scope, static_cast<int>( pours.size() ) ) );
        item->Enable( !pours.empty() );

        menu.Bind(
                wxEVT_MENU,
                [this, pours]( wxCommandEvent& )
                {
                    repour( pours );
                },
                item->GetId() );
    }

    m_btnRepour->PopupMenu( &menu, wxPoint( 0, m_btnRepour->GetSize().y ) );
}


void DIALOG_ZONE_MANAGER::repour( const std::vector<ZONE*>& aClones )
{
    if( m_isFillingZones || aClones.empty() )
        return;

    m_isFillingZones = true;

    BOARD* board = m_pcbFrame->GetBoard();
    board->IncrementTimeStamp();

    // As Update Displayed Zones does: the dialog's copies stand in for the board's zones while they are filled, so
    // each is poured around the others as they are here. No commit: the copies are not the board's.
    ZONES originalZones = board->Zones();

    m_filler = std::make_unique<ZONE_FILLER>( board, nullptr );
    auto reporter = std::make_unique<WX_PROGRESS_REPORTER>( this, _( "Repour Polygons" ), 5, PR_CAN_ABORT );
    m_filler->SetProgressReporter( reporter.get() );

    const_cast<ZONES&>( board->Zones() ) = m_zoneSettingsBag.GetClonedZoneList();

    if( m_filler->Fill( aClones ) )
    {
        // OK keeps these fills rather than putting back the board's (#298)
        m_repouredClones.insert( aClones.begin(), aClones.end() );
    }

    board->BuildConnectivity();

    const_cast<ZONES&>( board->Zones() ) = originalZones;
    board->BuildConnectivity();

    for( ZONE* clone : aClones )
    {
        if( wxDataViewItem item = m_modelZonesOverview->GetItemByZone( clone ); item.IsOk() )
            m_modelZonesOverview->RowChanged( m_modelZonesOverview->GetRow( item ) );
    }

    m_zonePreviewNotebook->OnZoneSelectionChanged( m_panelZoneProperties->GetZone() );
    m_isFillingZones = false;
}


void DIALOG_ZONE_MANAGER::OnDeleteClick( wxCommandEvent& aEvent [[maybe_unused]] )
{
    if( !m_viewZonesOverview->HasSelection() )
        return;

    const wxDataViewItem selectedItem = m_viewZonesOverview->GetSelection();

    if( !selectedItem.IsOk() )
        return;

    ZONE* selectedZone = m_modelZonesOverview->GetZone( selectedItem );

    if( !selectedZone )
        return;

    ZONE* originalZone = GetOriginalZone( selectedZone );

    if( !originalZone )
        return;

    if( std::find( m_zonesToDelete.begin(), m_zonesToDelete.end(), originalZone ) != m_zonesToDelete.end() )
        return;

    wxString msg = wxString::Format( _( "Delete zone '%s'?" ), originalZone->GetZoneName() );

    if( !IsOK( this, msg ) )
        return;

    m_zonesToDelete.push_back( originalZone );

    m_zoneSettingsBag.RemoveZone( originalZone );

    if( originalZone->IsSelected() )
    {
        if( PCB_SELECTION_TOOL* selTool = m_pcbFrame->GetToolManager()->GetTool<PCB_SELECTION_TOOL>() )
        {
            selTool->RemoveItemFromSel( originalZone );
        }
    }

    if( KIGFX::VIEW* view = m_pcbFrame->GetCanvas()->GetView() )
        view->Hide( originalZone, true );

    m_pcbFrame->GetCanvas()->Refresh();

    rebuildList( nullptr );
}


void DIALOG_ZONE_MANAGER::rebuildList( ZONE* aClone )
{
    wxString     currentFilter = m_filterCtrl->GetValue();
    PCB_LAYER_ID layerFilter = UNDEFINED_LAYER;
    bool         nameFilter = m_checkName->IsChecked();
    bool         netFilter = m_checkNet->IsChecked();

    if( m_layerFilter->GetSelection() > 0 ) // 0 is "All Layers" (ie: no filter)
    {
        void* data = m_layerFilter->GetClientData( m_layerFilter->GetSelection() );
        layerFilter = static_cast<PCB_LAYER_ID>( reinterpret_cast<intptr_t>( data ) );
    }

    m_modelZonesOverview = new MODEL_ZONES_OVERVIEW( this, m_pcbFrame, m_zoneSettingsBag );
    m_viewZonesOverview->AssociateModel( m_modelZonesOverview.get() );
    m_modelZonesOverview->SetOnCheck(
            [this]( ZONE* aClone, POLYGON_POURS::POUR_CHANGE aChange )
            {
                changePours( { aClone }, aChange );
            } );

    if( layerFilter != UNDEFINED_LAYER )
        m_modelZonesOverview->SetLayerFilter( layerFilter );

    if( nameFilter )
        m_modelZonesOverview->EnableFilterByName( true );

    if( netFilter )
        m_modelZonesOverview->EnableFilterByNet( true );

    if( !currentFilter.IsEmpty() )
        m_modelZonesOverview->ApplyFilter( currentFilter, wxDataViewItem() );

    if( m_modelZonesOverview->GetCount() > 0 )
    {
        wxDataViewItem item = aClone ? m_modelZonesOverview->GetItemByZone( aClone ) : wxDataViewItem();

        PostProcessZoneViewSelChange( item.IsOk() ? item : m_modelZonesOverview->GetItem( 0 ) );
    }
    else
    {
        m_zonePreviewNotebook->OnZoneSelectionChanged( nullptr );
        m_panelZoneProperties->SetZone( nullptr );
    }
}


void DIALOG_ZONE_MANAGER::OnAutoAssignClick( wxCommandEvent& aEvent [[maybe_unused]] )
{
    BOARD* board = m_pcbFrame->GetBoard();

    // Save original priorities so we can restore them after copying to clones.
    // The dialog operates on clones; originals must stay untouched until OnOk.
    std::unordered_map<ZONE*, unsigned> savedPriorities;

    for( ZONE* zone : board->Zones() )
        savedPriorities[zone] = zone->GetAssignedPriority();

    if( AutoAssignZonePriorities( board ) )
    {
        for( auto& [original, clone] : m_zoneSettingsBag.GetZonesCloneMap() )
        {
            unsigned newPri = original->GetAssignedPriority();
            clone->SetAssignedPriority( newPri );
            m_zoneSettingsBag.SetZonePriority( clone.get(), newPri );
        }

        PostProcessZoneViewSelChange(
                m_modelZonesOverview->ApplyFilter( m_filterCtrl->GetValue(), m_viewZonesOverview->GetSelection() ) );
    }

    for( auto& [zone, priority] : savedPriorities )
        zone->SetAssignedPriority( priority );
}


void DIALOG_ZONE_MANAGER::autoGeneratePourOrder()
{
    std::vector<ZONE*>& clones = m_zoneSettingsBag.GetClonedZoneList();

    // The order as the list shows it now: moves change the dialog's priorities, not the copies' own
    for( ZONE* clone : clones )
        clone->SetAssignedPriority( m_zoneSettingsBag.GetZonePriority( clone ) );

    for( const auto& [clone, priority] : POLYGON_POURS::AutoGeneratedPriorities( clones ) )
    {
        clone->SetAssignedPriority( priority );
        m_zoneSettingsBag.SetZonePriority( clone, priority );
    }

    PostProcessZoneViewSelChange(
            m_modelZonesOverview->ApplyFilter( m_filterCtrl->GetValue(), m_viewZonesOverview->GetSelection() ) );
}


void DIALOG_ZONE_MANAGER::OnFilterCtrlCancel( wxCommandEvent& aEvent )
{
    PostProcessZoneViewSelChange( m_modelZonesOverview->ClearFilter( m_viewZonesOverview->GetSelection() ) );
    aEvent.Skip();
}


void DIALOG_ZONE_MANAGER::OnFilterCtrlSearch( wxCommandEvent& aEvent )
{
    PostProcessZoneViewSelChange(
            m_modelZonesOverview->ApplyFilter( aEvent.GetString(), m_viewZonesOverview->GetSelection() ) );
    aEvent.Skip();
}


void DIALOG_ZONE_MANAGER::OnFilterCtrlTextChange( wxCommandEvent& aEvent )
{
    PostProcessZoneViewSelChange(
            m_modelZonesOverview->ApplyFilter( aEvent.GetString(), m_viewZonesOverview->GetSelection() ) );
    aEvent.Skip();
}


void DIALOG_ZONE_MANAGER::OnFilterCtrlEnter( wxCommandEvent& aEvent )
{
    PostProcessZoneViewSelChange(
            m_modelZonesOverview->ApplyFilter( aEvent.GetString(), m_viewZonesOverview->GetSelection() ) );
    aEvent.Skip();
}


void DIALOG_ZONE_MANAGER::OnLayerFilterChanged( wxCommandEvent& aEvent [[maybe_unused]] )
{
    int sel = m_layerFilter->GetSelection();

    if( sel <= 0 )
    {
        m_modelZonesOverview->SetLayerFilter( UNDEFINED_LAYER );
    }
    else
    {
        void*        data = m_layerFilter->GetClientData( sel );
        PCB_LAYER_ID layer = static_cast<PCB_LAYER_ID>( reinterpret_cast<intptr_t>( data ) );
        m_modelZonesOverview->SetLayerFilter( layer );
    }

    PostProcessZoneViewSelChange(
            m_modelZonesOverview->ApplyFilter( m_filterCtrl->GetValue(), m_viewZonesOverview->GetSelection() ) );
}


void DIALOG_ZONE_MANAGER::OnUpdateDisplayedZonesClick( wxCommandEvent& aEvent [[maybe_unused]] )
{
    if( m_isFillingZones )
        return;

    m_isFillingZones = true;

    if( !m_panelZoneProperties->TransferZoneSettingsFromWindow() )
    {
        m_isFillingZones = false;
        return;
    }

    m_zoneSettingsBag.UpdateClonedZones();

    BOARD* board = m_pcbFrame->GetBoard();
    board->IncrementTimeStamp();

    // Save the original zones before swapping so we can restore them later
    ZONES originalZones = board->Zones();

    // Do not use a commit here since we're operating on cloned zones that are not owned by the
    // board. Using a commit would create undo entries pointing to the clones, which would cause
    // corruption when the commit is destroyed.
    m_filler = std::make_unique<ZONE_FILLER>( board, nullptr );
    auto reporter = std::make_unique<WX_PROGRESS_REPORTER>( this, _( "Fill All Zones" ), 5, PR_CAN_ABORT );
    m_filler->SetProgressReporter( reporter.get() );

    // TODO: replace these const_cast calls with a different solution that avoids mutating the
    // container of the board. This is relatively safe as-is because the original zones list is
    // swapped back in below, but still should be changed to avoid invalidating the board state
    // in case this code is refactored to be a non-modal dialog in the future.
    const_cast<ZONES&>( board->Zones() ) = m_zoneSettingsBag.GetClonedZoneList();

    m_zoneFillComplete = m_filler->Fill( board->Zones() );
    board->BuildConnectivity();

    m_zonePreviewNotebook->OnZoneSelectionChanged( m_panelZoneProperties->GetZone() );

    // Restore the original zones. The connectivity MUST be rebuilt to remove stale pointers to
    // cloned zones in case of a cancel.
    const_cast<ZONES&>( board->Zones() ) = originalZones;
    board->BuildConnectivity();

    m_isFillingZones = false;
}


void DIALOG_ZONE_MANAGER::OnZoneNameUpdate( wxCommandEvent& aEvent [[maybe_unused]] )
{
    if( ZONE* zone = m_panelZoneProperties->GetZone() )
        m_modelZonesOverview->RowChanged( m_modelZonesOverview->GetRow( m_modelZonesOverview->GetItemByZone( zone ) ) );
}


void DIALOG_ZONE_MANAGER::OnZoneNetUpdate( wxCommandEvent& aEvent [[maybe_unused]] )
{
    if( ZONE* zone = m_panelZoneProperties->GetZone() )
        m_modelZonesOverview->RowChanged( m_modelZonesOverview->GetRow( m_modelZonesOverview->GetItemByZone( zone ) ) );
}


void DIALOG_ZONE_MANAGER::OnZonesTableRowCountChange( wxCommandEvent& aEvent )
{
    unsigned count = aEvent.GetInt();

    for( STD_BITMAP_BUTTON* btn : { m_btnMoveTop, m_btnMoveUp, m_btnMoveDown, m_btnMoveBottom, m_btnAutoAssign } )
        btn->Enable( count > 1 );

    if( m_btnAutoGenerate )
        m_btnAutoGenerate->Enable( count > 1 );
}


void DIALOG_ZONE_MANAGER::OnCheckBoxClicked( wxCommandEvent& aEvent )
{
    const wxObject* sender = aEvent.GetEventObject();

    if( aEvent.GetEventObject() == m_checkName )
        m_modelZonesOverview->EnableFilterByName( aEvent.IsChecked() );
    else if( aEvent.GetEventObject() == m_checkNet )
        m_modelZonesOverview->EnableFilterByNet( aEvent.IsChecked() );

    if( ( sender == m_checkName || sender == m_checkNet ) && !m_filterCtrl->IsEmpty() )
        m_modelZonesOverview->ApplyFilter( m_filterCtrl->GetValue(), m_viewZonesOverview->GetSelection() );

    if( sender == m_checkAutoSelect && aEvent.IsChecked() )
        SelectZoneOnCanvas( m_panelZoneProperties->GetZone(), m_zonePreviewNotebook->GetCurrentLayer() );
}


void DIALOG_ZONE_MANAGER::MoveSelectedZonePriority( ZONE_INDEX_MOVEMENT aMove )
{
    if( !m_viewZonesOverview->HasSelection() )
        return;

    const wxDataViewItem selectedItem = m_viewZonesOverview->GetSelection();

    if( !selectedItem.IsOk() )
        return;

    const unsigned int            selectedRow = m_modelZonesOverview->GetRow( selectedItem );
    const std::optional<unsigned> new_index = m_modelZonesOverview->MoveZoneIndex( selectedRow, aMove );

    if( new_index.has_value() )
    {
        wxDataViewItem new_item = m_modelZonesOverview->GetItem( *new_index );
        PostProcessZoneViewSelChange( new_item );
    }
}


DRC_RULE_DOCUMENT& DIALOG_ZONE_MANAGER::rulesDocument()
{
    if( !m_rulesDocument )
    {
        BOARD* board = m_pcbFrame->GetBoard();

        m_rulesDocument = std::make_unique<DRC_RULE_DOCUMENT>( board );
        m_rulesDocument->Load();
        m_rulesView = std::make_unique<DRC_RULE_VIEW>( board, m_rulesDocument.get() );
    }

    return *m_rulesDocument;
}


void DIALOG_ZONE_MANAGER::nameForRules( ZONE* aClone )
{
    std::shared_ptr<ZONE_SETTINGS> settings = m_zoneSettingsBag.GetZoneSettings( aClone );
    const wxString                 name = settings ? settings->m_Name : aClone->GetZoneName();

    if( !name.IsEmpty() )
    {
        aClone->SetZoneName( name );
        return;
    }

    // As Altium names every polygon. The copy is the board's on OK, through the manager's one commit.
    const wxString unique = m_zoneSettingsBag.GetUniqueZoneName( *m_pcbFrame->GetBoard(), _( "Polygon" ), aClone );

    aClone->SetZoneName( unique );

    if( settings )
        settings->m_Name = unique;

    m_panelZoneProperties->TransferZoneSettingsToWindow();

    if( wxDataViewItem item = m_modelZonesOverview->GetItemByZone( aClone ); item.IsOk() )
        m_modelZonesOverview->RowChanged( m_modelZonesOverview->GetRow( item ) );
}


void DIALOG_ZONE_MANAGER::showRuleMenu( wxButton* aButton, bool aIsClearance )
{
    using POLYGON_POURS::RULE_SCOPE;

    ZONE*  clone = selectedClone();
    wxMenu menu;

    wxMenuItem* forPour = menu.Append( wxID_ANY, _( "For the &Selected Polygon" ) );
    forPour->Enable( clone != nullptr );

    const wxString pourClass = clone ? clone->GetPourClass() : wxString();
    wxMenuItem*    forClass =
            menu.Append( wxID_ANY, pourClass.IsEmpty() ? _( "For Its &Class" )
                                                       : wxString::Format( _( "For Its &Class (%s)" ), pourClass ) );
    forClass->Enable( clone != nullptr && !pourClass.IsEmpty() );

    menu.Bind(
            wxEVT_MENU,
            [this, aIsClearance]( wxCommandEvent& )
            {
                addRule( RULE_SCOPE::THIS_POUR, aIsClearance );
            },
            forPour->GetId() );
    menu.Bind(
            wxEVT_MENU,
            [this, aIsClearance]( wxCommandEvent& )
            {
                addRule( RULE_SCOPE::POUR_CLASS, aIsClearance );
            },
            forClass->GetId() );

    aButton->PopupMenu( &menu, wxPoint( 0, aButton->GetSize().y ) );
}


void DIALOG_ZONE_MANAGER::addRule( POLYGON_POURS::RULE_SCOPE aScope, bool aIsClearance )
{
    using POLYGON_POURS::RULE_SCOPE;

    ZONE* clone = selectedClone();

    if( !clone )
        return;

    m_panelZoneProperties->TransferZoneSettingsFromWindow();

    if( aScope == RULE_SCOPE::THIS_POUR )
        nameForRules( clone );

    if( POLYGON_POURS::PourRuleCondition( *clone, aScope ).IsEmpty() )
    {
        DisplayErrorMessage( this, _( "A design rule cannot name a polygon pour or class whose name holds a quote." ) );
        return;
    }

    DRC_RULE_DOCUMENT& document = rulesDocument();

    if( document.HasUnparsedText() )
    {
        DisplayErrorMessage( this, _( "The design rules have text the rule editor cannot read. Fix them in Design "
                                      "Rules first." ) );
        return;
    }

    int index = -1;

    if( aIsClearance )
    {
        const int clearance = m_pcbFrame->GetBoard()->GetDesignSettings().m_MinClearance;

        // Over the manager, so that closing it returns there rather than raising the board editor over the manager
        WX_UNIT_ENTRY_DIALOG dialog( this, m_pcbFrame, _( "New Clearance Rule" ), _( "Clearance:" ),
                                     std::max( clone->GetLocalClearance().value_or( 0 ), clearance ) );

        if( dialog.ShowModal() != wxID_OK )
            return;

        index = POLYGON_POURS::AddPourClearanceRule( document, *m_rulesView, *clone, aScope, dialog.GetValue() );
    }
    else
    {
        // Altium's names for the three connections, and the rules language's
        const wxString captions[] = { _( "Relief Connect" ), _( "Direct Connect" ), _( "No Connect" ) };
        const wxChar*  styles[] = { DRC_POLYGON_CONNECT::STYLE_RELIEF, DRC_POLYGON_CONNECT::STYLE_SOLID,
                                    DRC_POLYGON_CONNECT::STYLE_NONE };

        wxSingleChoiceDialog dialog( this, _( "Connect style:" ), _( "New Connect Style" ), 3, captions );

        if( dialog.ShowModal() != wxID_OK )
            return;

        index = POLYGON_POURS::AddPourConnectStyleRule( document, *m_rulesView, *clone, aScope,
                                                        styles[dialog.GetSelection()] );
    }

    if( index >= 0 )
    {
        m_pcbFrame->SetStatusText(
                wxString::Format( _( "Added the design rule %s; OK saves it." ), document.Entries()[index].ruleName ) );
    }
}


void DIALOG_ZONE_MANAGER::showPourClassMenu()
{
    ZONE*  clone = selectedClone();
    wxMenu menu;

    wxMenuItem* setClass = menu.Append( wxID_ANY, _( "&Put Selected Polygon in Class..." ) );
    wxMenuItem* clearClass = menu.Append( wxID_ANY, _( "&Take Selected Polygon out of Its Class" ) );

    setClass->Enable( clone != nullptr );
    clearClass->Enable( clone != nullptr && !clone->GetPourClass().IsEmpty() );

    auto changeClass = [this]( ZONE* aClone, const wxString& aClass )
    {
        aClone->SetPourClass( aClass );

        if( wxDataViewItem item = m_modelZonesOverview->GetItemByZone( aClone ); item.IsOk() )
            m_modelZonesOverview->RowChanged( m_modelZonesOverview->GetRow( item ) );
    };

    menu.Bind(
            wxEVT_MENU,
            [this, clone, changeClass]( wxCommandEvent& )
            {
                wxTextEntryDialog dialog( this, _( "Class:" ), _( "Polygon Class" ), clone->GetPourClass() );

                if( dialog.ShowModal() == wxID_OK )
                    changeClass( clone, dialog.GetValue().Strip( wxString::both ) );
            },
            setClass->GetId() );
    menu.Bind(
            wxEVT_MENU,
            [clone, changeClass]( wxCommandEvent& )
            {
                changeClass( clone, wxEmptyString );
            },
            clearClass->GetId() );

    m_btnPourClass->PopupMenu( &menu, wxPoint( 0, m_btnPourClass->GetSize().y ) );
}


bool DIALOG_ZONE_MANAGER::saveRules()
{
    BOARD* board = m_pcbFrame->GetBoard();

    if( !m_rulesDocument || !m_rulesDocument->IsModified() || board->GetDesignRulesPath().IsEmpty() )
        return true;

    // As the Design Rules dialog saves: a rule under a board minimum lowers the minimum to it
    if( !m_rulesView->ApplyFloors( board->GetDesignSettings() ).empty() )
        m_pcbFrame->OnModify();

    wxString error;

    if( !m_rulesDocument->Save( &error ) )
    {
        DisplayErrorMessage( this, wxString::Format( _( "Cannot save design rules: %s" ), error ) );
        return false;
    }

    try
    {
        board->GetDesignSettings().m_DRCEngine->InitEngine( board->GetDesignRulesPath() );
    }
    catch( PARSE_ERROR& )
    {
        // The rules are saved. DRC reports any compile problem when it runs.
    }

    return true;
}


void DIALOG_ZONE_MANAGER::showNewPourMenu()
{
    ZONE*  clone = selectedClone();
    wxMenu menu;

    wxMenuItem* fromPour = menu.Append( wxID_ANY, _( "&Selected Polygon" ) );
    wxMenuItem* fromOutline = menu.Append( wxID_ANY, _( "&Board Outline" ) );

    fromPour->Enable( clone != nullptr );

    menu.Bind(
            wxEVT_MENU,
            [this, clone]( wxCommandEvent& )
            {
                m_panelZoneProperties->TransferZoneSettingsFromWindow();
                m_zoneSettingsBag.UpdateClonedZones();
                addNewPour( POLYGON_POURS::NewPourFromPour( *clone ) );
            },
            fromPour->GetId() );
    menu.Bind(
            wxEVT_MENU,
            [this, clone]( wxCommandEvent& )
            {
                m_panelZoneProperties->TransferZoneSettingsFromWindow();
                m_zoneSettingsBag.UpdateClonedZones();

                // On the selected pour's layers, with its settings; with none selected, on the current copper layer
                PCB_LAYER_ID layer = m_pcbFrame->GetActiveLayer();

                if( !IsCopperLayer( layer ) )
                    layer = F_Cu;

                std::unique_ptr<ZONE> pour =
                        POLYGON_POURS::NewPourFromBoardOutline( *m_pcbFrame->GetBoard(), layer, clone );

                if( !pour )
                {
                    DisplayErrorMessage( this, _( "The board has no closed outline to follow." ) );
                    return;
                }

                addNewPour( std::move( pour ) );
            },
            fromOutline->GetId() );

    m_btnNewPour->PopupMenu( &menu, wxPoint( 0, m_btnNewPour->GetSize().y ) );
}


void DIALOG_ZONE_MANAGER::addNewPour( std::unique_ptr<ZONE> aPour )
{
    BOARD* board = m_pcbFrame->GetBoard();

    aPour->SetParent( board );
    aPour->SetZoneName( m_zoneSettingsBag.GetUniqueZoneName( *board, _( "Polygon" ), nullptr ) );

    // On the board at once, so the dialog treats it as any other pour; the tool commits it on OK and takes it off the
    // board again on Cancel
    ZONE* pour = aPour.release();

    board->Add( pour, ADD_MODE::APPEND, true );
    m_zonesToAdd.push_back( pour );

    ZONE* clone = m_zoneSettingsBag.AddZone( pour );

    rebuildList( clone );
}
