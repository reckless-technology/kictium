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
#include "panel_symbol_models.h"

#include <algorithm>
#include <optional>
#include <string>

#include <wx/button.h>
#include <wx/event.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/tglbtn.h>
#include <wx/utils.h>

#include <class_draw_panel_gal.h>
#include <dialogs/dialog_sim_model.h>
#include <footprint_library_query.h>
#include <frame_type.h>
#include <kiway.h>
#include <kiway_mail.h>
#include <kiway_player.h>
#include <lib_id.h>
#include <lib_symbol.h>
#include <mail_type.h>
#include <sch_commit.h>
#include <sch_field.h>
#include <sch_pin.h>
#include <string_utils.h>
#include <symbol_edit_frame.h>
#include <widgets/footprint_3d_preview.h>
#include <widgets/footprint_preview_widget.h>
#include <widgets/split_button.h>


namespace
{

/// The menu entries under Add Footprint's arrow
enum MODEL_MENU_ID
{
    ID_ADD_FOOTPRINT = wxID_HIGHEST + 1,
    ID_ADD_SIMULATION_MODEL
};


/// What the footprint chooser is told of the symbol: its pins, then its footprint filters, as the properties panel does
std::string symbolNetlist( LIB_SYMBOL& aSymbol )
{
    wxString      netlist;
    wxArrayString pins;

    for( SCH_PIN* pin : aSymbol.GetGraphicalPins( 0 /* all units */, 1 /* one body style */ ) )
        pins.push_back( pin->GetNumber() + ' ' + pin->GetShownName() );

    if( !pins.IsEmpty() )
        netlist << EscapeString( wxJoin( pins, '\t' ), CTX_LINE );

    netlist << wxS( "\r" );

    wxArrayString filters = aSymbol.GetFPFilters();

    if( !filters.IsEmpty() )
        netlist << EscapeString( wxJoin( filters, ' ' ), CTX_LINE );

    netlist << wxS( "\r" );

    return netlist.ToStdString();
}

} // namespace


PANEL_SYMBOL_MODELS::PANEL_SYMBOL_MODELS( SYMBOL_EDIT_FRAME* aFrame ) :
        wxPanel( aFrame ),
        m_frame( aFrame ),
        m_selectedRow( -1 ),
        m_modelList( nullptr ),
        m_addButton( nullptr ),
        m_removeButton( nullptr ),
        m_editButton( nullptr ),
        m_previewSizer( nullptr ),
        m_previewStatus( nullptr ),
        m_statusSizer( nullptr ),
        m_2DButton( nullptr ),
        m_preview( nullptr ),
        m_preview3D( nullptr ),
        m_isShown3D( true ),
        m_is3DUnavailable( false ),
        m_isPreviewShown( false )
{
    wxBoxSizer* outer = new wxBoxSizer( wxHORIZONTAL );
    wxBoxSizer* listColumn = new wxBoxSizer( wxVERTICAL );

    m_modelList = new wxListView( this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                  wxLC_REPORT | wxLC_SINGLE_SEL | wxBORDER_SUNKEN );
    m_modelList->SetName( wxS( "SymbolModels" ) );

    std::vector<wxString> columns = SymbolModelColumns();
    int                   widths[] = { 200, 90, 160, 220 };

    for( size_t ii = 0; ii < columns.size(); ++ii )
        m_modelList->InsertColumn( static_cast<long>( ii ), columns[ii], wxLIST_FORMAT_LEFT, FromDIP( widths[ii] ) );

    listColumn->Add( m_modelList, 1, wxEXPAND | wxALL, 4 );

    wxBoxSizer* actionRow = new wxBoxSizer( wxHORIZONTAL );
    m_addButton = new SPLIT_BUTTON( this, wxID_ANY, _( "Add Footprint" ) );
    m_removeButton = new wxButton( this, wxID_ANY, _( "Remove" ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    m_editButton = new wxButton( this, wxID_ANY, _( "Edit..." ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    m_addButton->SetName( wxS( "SymbolModelsAdd" ) );
    m_removeButton->SetName( wxS( "SymbolModelsRemove" ) );
    m_editButton->SetName( wxS( "SymbolModelsEdit" ) );
    m_addButton->SetToolTip( _( "Choose the symbol's footprint; the arrow also offers a simulation model" ) );
    m_removeButton->SetToolTip( _( "Remove the chosen model from the symbol" ) );
    m_editButton->SetToolTip( _( "Change the chosen model" ) );

    wxMenu* addMenu = m_addButton->GetSplitButtonMenu();
    addMenu->Append( ID_ADD_FOOTPRINT, _( "Footprint..." ) );
    addMenu->Append( ID_ADD_SIMULATION_MODEL, _( "Simulation Model..." ) );

    actionRow->Add( m_addButton, 0, wxRIGHT, 4 );
    actionRow->Add( m_removeButton, 0, wxRIGHT, 4 );
    actionRow->Add( m_editButton, 0 );
    listColumn->Add( actionRow, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4 );

    outer->Add( listColumn, 3, wxEXPAND );

    // The preview, at the pane's right end: 3D, as Altium opens it, with a 2D toggle above it. The views are made when
    // there is a footprint to show; until then it says why it is empty
    wxBoxSizer* previewColumn = new wxBoxSizer( wxVERTICAL );
    wxBoxSizer* toggleRow = new wxBoxSizer( wxHORIZONTAL );
    m_2DButton = new wxToggleButton( this, wxID_ANY, _( "2D" ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
    m_2DButton->SetName( wxS( "SymbolModels2D" ) );
    m_2DButton->SetToolTip( _( "Show the footprint in 2D instead of 3D" ) );
    toggleRow->AddStretchSpacer();
    toggleRow->Add( m_2DButton, 0 );
    previewColumn->Add( toggleRow, 0, wxEXPAND | wxBOTTOM, 2 );

    // The views and the status text each take the whole preview area, one shown at a time; the text is centered in
    // its own sizer, so its spacers never take room from a view
    m_previewSizer = new wxBoxSizer( wxVERTICAL );
    m_statusSizer = new wxBoxSizer( wxVERTICAL );
    m_previewStatus = new wxStaticText( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                                        wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE );
    m_previewStatus->SetLabel( _( "There is no preview available" ) );
    m_statusSizer->AddStretchSpacer();
    m_statusSizer->Add( m_previewStatus, 0, wxEXPAND | wxALL, 8 );
    m_statusSizer->AddStretchSpacer();
    m_previewSizer->Add( m_statusSizer, 1, wxEXPAND );
    previewColumn->Add( m_previewSizer, 1, wxEXPAND );
    outer->Add( previewColumn, 2, wxEXPAND | wxALL, 4 );

    SetSizer( outer );

    m_addButton->Bind( wxEVT_BUTTON,
                       [this]( wxCommandEvent& )
                       {
                           AddFootprint();
                       } );
    addMenu->Bind(
            wxEVT_MENU,
            [this]( wxCommandEvent& )
            {
                AddFootprint();
            },
            ID_ADD_FOOTPRINT );
    addMenu->Bind(
            wxEVT_MENU,
            [this]( wxCommandEvent& )
            {
                AddSimulationModel();
            },
            ID_ADD_SIMULATION_MODEL );
    // The footprint libraries load in the background; the pane starts it as the editor opens, as nothing else in the
    // symbol editor may, and shows the footprint when it is done
    m_loadTimer.Bind( wxEVT_TIMER,
                      [this]( wxTimerEvent& )
                      {
                          if( GetFootprintLibrariesLoadProgress( m_frame->Kiway() ) >= 1.0f )
                              m_loadTimer.Stop();

                          showFootprint();
                      } );
    CallAfter(
            [this]()
            {
                StartFootprintLibrariesLoad( m_frame->Kiway() );
            } );

    m_2DButton->Bind( wxEVT_TOGGLEBUTTON,
                      [this]( wxCommandEvent& )
                      {
                          showFootprint();
                      } );
    m_removeButton->Bind( wxEVT_BUTTON,
                          [this]( wxCommandEvent& )
                          {
                              RemoveSelected();
                          } );
    m_editButton->Bind( wxEVT_BUTTON,
                        [this]( wxCommandEvent& )
                        {
                            EditSelected();
                        } );
    m_modelList->Bind( wxEVT_LIST_ITEM_SELECTED, &PANEL_SYMBOL_MODELS::onRowSelected, this );
    m_modelList->Bind( wxEVT_LIST_ITEM_ACTIVATED, &PANEL_SYMBOL_MODELS::onRowActivated, this );
    m_modelList->Bind( wxEVT_LIST_ITEM_DESELECTED,
                       [this]( wxListEvent& )
                       {
                           m_selectedRow = -1;
                           updateButtons();
                       } );

    // The states come from UpdateUI, so a symbol made editable or read-only by any route is followed at idle
    m_addButton->Bind( wxEVT_UPDATE_UI,
                       [this]( wxUpdateUIEvent& aEvent )
                       {
                           aEvent.Enable( canEdit() );
                       } );
    m_removeButton->Bind( wxEVT_UPDATE_UI,
                          [this]( wxUpdateUIEvent& aEvent )
                          {
                              aEvent.Enable( canEdit() && hasSelection() );
                          } );
    m_editButton->Bind( wxEVT_UPDATE_UI,
                        [this]( wxUpdateUIEvent& aEvent )
                        {
                            aEvent.Enable( canEdit() && hasSelection() );
                        } );

    updateButtons();
}


void PANEL_SYMBOL_MODELS::FollowEditor()
{
    LIB_SYMBOL*                      symbol = m_frame->GetCurSymbol();
    std::optional<SYMBOL_MODEL_KIND> chosenKind;

    // A symbol holds one model of each kind, so the kind chosen stays chosen
    if( hasSelection() )
        chosenKind = m_rows[m_selectedRow].m_kind;

    m_rows = symbol ? SymbolModelRows( *symbol ) : std::vector<SYMBOL_MODEL_ROW>();
    rebuildList( chosenKind );
    showFootprint();
    updateButtons();
}


void PANEL_SYMBOL_MODELS::rebuildList( std::optional<SYMBOL_MODEL_KIND> aChosenKind )
{
    m_modelList->DeleteAllItems();
    m_selectedRow = -1;

    for( size_t ii = 0; ii < m_rows.size(); ++ii )
    {
        const SYMBOL_MODEL_ROW& row = m_rows[ii];
        long                    item = m_modelList->InsertItem( static_cast<long>( ii ), row.m_model );

        m_modelList->SetItem( item, 1, row.m_type );
        m_modelList->SetItem( item, 2, row.m_location );
        m_modelList->SetItem( item, 3, row.m_description );

        if( aChosenKind && row.m_kind == *aChosenKind )
        {
            m_modelList->Select( item );
            m_selectedRow = static_cast<int>( ii );
        }
    }
}


bool PANEL_SYMBOL_MODELS::SelectRow( int aRow )
{
    if( aRow < 0 || aRow >= static_cast<int>( m_rows.size() ) )
        return false;

    m_modelList->Select( aRow );
    m_modelList->Focus( aRow );

    // The list reports a selection it did not make itself as an event; if none came, take it here
    m_selectedRow = aRow;
    updateButtons();
    return true;
}


void PANEL_SYMBOL_MODELS::showFootprint()
{
    LIB_SYMBOL* symbol = m_frame->GetCurSymbol();
    wxString    footprint = symbol ? symbol->GetFootprintField().GetText() : wxString();
    LIB_ID      footprintId;
    bool        is3D = !m_2DButton->GetValue();

    footprint.Trim().Trim( false );

    if( footprint == m_shownFootprint && is3D == m_isShown3D && ( m_isPreviewShown || footprint.IsEmpty() ) )
        return;

    m_shownFootprint = footprint;
    m_isShown3D = is3D;

    bool isValid = !footprint.IsEmpty() && footprintId.Parse( footprint ) == -1 && footprintId.IsValid()
                   && !footprintId.GetLibNickname().empty();

    wxWindow* shown = nullptr;
    wxString  why;

    // A library that is still loading would read as a footprint not found: say it is loading, and look again
    if( isValid )
    {
        StartFootprintLibrariesLoad( m_frame->Kiway() );
        float progress = GetFootprintLibrariesLoadProgress( m_frame->Kiway() );

        if( progress < 1.0f )
        {
            m_previewStatus->SetLabel( wxString::Format( _( "Loading the footprint libraries (%d%%)..." ),
                                                         static_cast<int>( progress * 100 ) ) );
            m_isPreviewShown = false;

            if( m_preview )
                m_previewSizer->Show( m_preview, false );

            if( m_preview3D )
                m_previewSizer->Show( m_preview3D->GetWindow(), false );

            m_previewSizer->Show( m_statusSizer, true );

            if( !m_loadTimer.IsRunning() )
                m_loadTimer.Start( 250 );

            Layout();
            return;
        }
    }

    if( isValid && is3D )
    {
        // Made when there is first a footprint to show in 3D, as it loads the PCB code and a GL canvas
        if( !m_preview3D && !m_is3DUnavailable )
        {
            m_preview3D = FOOTPRINT_3D_PREVIEW_PANEL_BASE::Create( this, m_frame->Kiway() );
            m_is3DUnavailable = !m_preview3D;

            if( m_preview3D )
                m_previewSizer->Insert( 0, m_preview3D->GetWindow(), 1, wxEXPAND );
        }

        if( m_preview3D )
        {
            if( m_preview3D->DisplayFootprint( footprintId ) )
                shown = m_preview3D->GetWindow();
            else
                why = _( "The footprint was not found" );
        }
        else
        {
            // No 3D view on this machine: the 2D one, with the toggle down to say so
            is3D = false;
            m_isShown3D = false;
            m_2DButton->SetValue( true );
        }
    }

    if( isValid && !is3D )
    {
        if( !m_preview )
        {
            m_preview = new FOOTPRINT_PREVIEW_WIDGET( this, m_frame->Kiway() );
            m_preview->SetUserUnits( m_frame->GetUserUnits() );
            m_previewSizer->Insert( 0, m_preview, 1, wxEXPAND );
        }

        if( m_preview->IsInitialized() )
        {
            // The widget says itself when the footprint cannot be read
            m_preview->ClearStatus();
            m_preview->DisplayFootprint( footprintId );
            shown = m_preview;
        }
        else
        {
            why = _( "The footprint preview is not available" );
        }
    }

    if( footprint.IsEmpty() )
        m_previewStatus->SetLabel( _( "There is no preview available" ) );
    else if( !isValid )
        m_previewStatus->SetLabel( _( "The footprint is not named with its library" ) );
    else if( !shown )
        m_previewStatus->SetLabel( why );

    m_isPreviewShown = shown != nullptr;

    if( m_preview )
        m_previewSizer->Show( m_preview, shown == m_preview );

    if( m_preview3D )
        m_previewSizer->Show( m_preview3D->GetWindow(), m_preview3D->GetWindow() == shown );

    m_previewSizer->Show( m_statusSizer, !shown );
    Layout();
}


void PANEL_SYMBOL_MODELS::ShutdownCanvas()
{
    m_loadTimer.Stop();

    if( m_preview && m_preview->IsInitialized() )
    {
        m_preview->GetPreviewPanel()->GetCanvas()->SetEvtHandlerEnabled( false );
        m_preview->GetPreviewPanel()->GetCanvas()->StopDrawing();
    }

    if( m_preview3D )
        m_preview3D->Shutdown();
}


bool PANEL_SYMBOL_MODELS::canEdit() const
{
    return m_frame->GetCurSymbol() && m_frame->IsSymbolEditable();
}


bool PANEL_SYMBOL_MODELS::chooseFootprint( wxString& aFootprint )
{
    KIWAY_PLAYER* chooser = m_frame->Kiway().Player( FRAME_FOOTPRINT_CHOOSER, true, m_frame );

    if( !chooser )
        return false;

    std::string netlist = symbolNetlist( *m_frame->GetCurSymbol() );

    if( !netlist.empty() )
    {
        KIWAY_MAIL_EVENT event( FRAME_FOOTPRINT_CHOOSER, MAIL_SYMBOL_NETLIST, netlist );
        chooser->KiwayMailIn( event );
    }

    bool isChosen = chooser->ShowModal( &aFootprint, m_frame );
    chooser->Destroy();

    return isChosen && !aFootprint.IsEmpty();
}


void PANEL_SYMBOL_MODELS::setFootprint( const wxString& aFootprint, const wxString& aUndoText )
{
    LIB_SYMBOL* symbol = m_frame->GetCurSymbol();

    if( !symbol || symbol->GetFootprintField().GetText() == aFootprint )
        return;

    SCH_COMMIT commit( m_frame );
    commit.Modify( symbol, m_frame->GetScreen() );
    symbol->GetFootprintField().SetText( aFootprint );
    commit.Push( aUndoText );
}


void PANEL_SYMBOL_MODELS::AddFootprint()
{
    if( !canEdit() )
    {
        wxBell();
        return;
    }

    // A symbol holds one footprint: the chooser starts at it, and what is chosen takes its place
    wxString footprint = m_frame->GetCurSymbol()->GetFootprintField().GetText();

    if( chooseFootprint( footprint ) )
        setFootprint( footprint, _( "Add Footprint" ) );
}


void PANEL_SYMBOL_MODELS::AddSimulationModel()
{
    if( !canEdit() )
    {
        wxBell();
        return;
    }

    LIB_SYMBOL*            symbol = m_frame->GetCurSymbol();
    std::vector<SCH_FIELD> fields;

    symbol->CopyFields( fields );

    DIALOG_SIM_MODEL dialog( m_frame, m_frame, *symbol, fields );

    if( dialog.ShowModal() != wxID_OK )
        return;

    SCH_COMMIT commit( m_frame );
    commit.Modify( symbol, m_frame->GetScreen() );
    symbol->SetFields( fields );
    commit.Push( _( "Edit Simulation Model" ) );
}


void PANEL_SYMBOL_MODELS::removeSimulationModel()
{
    LIB_SYMBOL*            symbol = m_frame->GetCurSymbol();
    std::vector<SCH_FIELD> fields;
    std::vector<wxString>  names = SimulationModelFieldNames();

    symbol->CopyFields( fields );

    auto isModelField = [&]( const SCH_FIELD& aField )
    {
        return std::find( names.begin(), names.end(), aField.GetName() ) != names.end();
    };

    fields.erase( std::remove_if( fields.begin(), fields.end(), isModelField ), fields.end() );

    SCH_COMMIT commit( m_frame );
    commit.Modify( symbol, m_frame->GetScreen() );
    symbol->SetFields( fields );
    commit.Push( _( "Remove Simulation Model" ) );
}


void PANEL_SYMBOL_MODELS::RemoveSelected()
{
    if( !canEdit() || !hasSelection() )
    {
        wxBell();
        return;
    }

    // Undo brings a removed model back, so Remove does not ask
    if( m_rows[m_selectedRow].m_kind == SYMBOL_MODEL_KIND::FOOTPRINT )
        setFootprint( wxEmptyString, _( "Remove Footprint" ) );
    else
        removeSimulationModel();
}


void PANEL_SYMBOL_MODELS::EditSelected()
{
    if( !canEdit() || !hasSelection() )
    {
        wxBell();
        return;
    }

    if( m_rows[m_selectedRow].m_kind == SYMBOL_MODEL_KIND::FOOTPRINT )
    {
        wxString footprint = m_frame->GetCurSymbol()->GetFootprintField().GetText();

        if( chooseFootprint( footprint ) )
            setFootprint( footprint, _( "Edit Footprint" ) );
    }
    else
    {
        AddSimulationModel();
    }
}


void PANEL_SYMBOL_MODELS::onRowSelected( wxListEvent& aEvent )
{
    long index = aEvent.GetIndex();

    m_selectedRow = ( index >= 0 && index < static_cast<long>( m_rows.size() ) ) ? static_cast<int>( index ) : -1;
    updateButtons();
}


void PANEL_SYMBOL_MODELS::onRowActivated( wxListEvent& aEvent )
{
    long index = aEvent.GetIndex();

    if( index < 0 || index >= static_cast<long>( m_rows.size() ) )
        return;

    m_selectedRow = static_cast<int>( index );
    EditSelected();
}


void PANEL_SYMBOL_MODELS::updateButtons()
{
    UpdateWindowUI( wxUPDATE_UI_RECURSE );
}
