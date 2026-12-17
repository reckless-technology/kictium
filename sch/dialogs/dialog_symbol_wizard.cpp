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
#include "dialog_symbol_wizard.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/clipbrd.h>
#include <wx/dcclient.h>
#include <wx/dataobj.h>
#include <wx/grid.h>
#include <wx/intl.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include <class_draw_panel_gal.h>
#include <confirm.h>
#include <lib_id.h>
#include <lib_symbol.h>
#include <lib_symbol_library_manager.h>
#include <sch_item.h>
#include <symbol_edit_frame.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <widgets/grid_icon_text_helpers.h>
#include <widgets/split_button.h>
#include <widgets/symbol_preview_widget.h>
#include <widgets/wx_grid.h>


namespace
{
enum COLUMN
{
    COLUMN_POSITION,
    COLUMN_GROUP,
    COLUMN_DISPLAY_NAME,
    COLUMN_DESIGNATOR,
    COLUMN_TYPE,
    COLUMN_DESCRIPTION,
    COLUMN_SIDE
};

enum MENU_ID
{
    ID_PLACE_SYMBOL = wxID_HIGHEST + 1,
    ID_PLACE_NEW_SYMBOL,
    ID_PLACE_NEW_PART
};

constexpr int FIRST_PIN_COUNT = 4; // as Altium's opened
constexpr int MOST_PINS = 999;
} // namespace


DIALOG_SYMBOL_WIZARD::DIALOG_SYMBOL_WIZARD( SYMBOL_EDIT_FRAME* aFrame ) :
        DIALOG_SHIM( aFrame, wxID_ANY, _( "Symbol Wizard" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_frame( aFrame ),
        m_pinCount( nullptr ),
        m_layoutChoice( nullptr ),
        m_grid( nullptr ),
        m_preview( nullptr ),
        m_continueEditing( nullptr ),
        m_placeButton( nullptr )
{
    wxBoxSizer* outer = new wxBoxSizer( wxVERTICAL );

    // The top row: Number of Pins, Layout Style and Smart Paste's key
    wxBoxSizer* topRow = new wxBoxSizer( wxHORIZONTAL );
    topRow->Add( new wxStaticText( this, wxID_ANY, _( "Number of Pins" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    m_pinCount = new wxSpinCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1,
                                 MOST_PINS, FIRST_PIN_COUNT );
    m_pinCount->SetName( wxS( "SymbolWizardPinCount" ) );
    topRow->Add( m_pinCount, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16 );
    topRow->Add( new wxStaticText( this, wxID_ANY, _( "Layout Style" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    m_layoutChoice = new wxChoice( this, wxID_ANY, wxDefaultPosition, wxDefaultSize, SymbolWizardLayoutNames() );
    m_layoutChoice->SetName( wxS( "SymbolWizardLayout" ) );
    m_layoutChoice->SetSelection( static_cast<int>( SYMBOL_WIZARD_LAYOUT::DUAL_IN_LINE ) );
    topRow->Add( m_layoutChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16 );
    topRow->AddStretchSpacer();
    topRow->Add( new wxStaticText( this, wxID_ANY, _( "Smart Paste: Ctrl+Shift+V" ) ), 0, wxALIGN_CENTER_VERTICAL );
    outer->Add( topRow, 0, wxEXPAND | wxALL, 10 );

    // The pin grid, and the preview at its right
    wxBoxSizer* middle = new wxBoxSizer( wxHORIZONTAL );
    m_grid = new WX_GRID( this, wxID_ANY );
    m_grid->SetName( wxS( "SymbolWizardPins" ) );
    m_grid->CreateGrid( 0, static_cast<int>( SymbolWizardColumns().size() ) );
    m_grid->SetRowLabelSize( 0 );

    // Every cell's text centered in its height, as the type and side editors draw theirs; new columns inherit it
    m_grid->SetDefaultCellAlignment( wxALIGN_LEFT, wxALIGN_CENTER );

    for( size_t ii = 0; ii < SymbolWizardColumns().size(); ++ii )
        m_grid->SetColLabelValue( static_cast<int>( ii ), SymbolWizardColumns()[ii] );

    wxGridCellAttr* attr = new wxGridCellAttr;
    attr->SetReadOnly( true );
    m_grid->SetColAttr( COLUMN_POSITION, attr );

    attr = new wxGridCellAttr;
    attr->SetRenderer( new GRID_CELL_ICON_TEXT_RENDERER( PinTypeIcons(), PinTypeNames() ) );
    attr->SetEditor( new GRID_CELL_ICON_TEXT_POPUP( PinTypeIcons(), PinTypeNames() ) );
    m_grid->SetColAttr( COLUMN_TYPE, attr );

    attr = new wxGridCellAttr;
    attr->SetEditor( new wxGridCellChoiceEditor( SymbolWizardSideNames() ) );
    m_grid->SetColAttr( COLUMN_SIDE, attr );

    // Each column at least as wide as its heading, in the heading's font; Description takes what is left over
    wxClientDC headingDC( m_grid );
    headingDC.SetFont( m_grid->GetLabelFont() );

    for( int column = 0; column < m_grid->GetNumberCols(); ++column )
    {
        int headingWidth = headingDC.GetTextExtent( m_grid->GetColLabelValue( column ) ).x + FromDIP( 20 );
        m_grid->SetColSize( column, std::max( m_grid->GetColSize( column ), headingWidth ) );
    }

    m_grid->Bind( wxEVT_SIZE,
                  [this]( wxSizeEvent& aEvent )
                  {
                      aEvent.Skip();
                      int others = 0;

                      for( int column = 0; column < m_grid->GetNumberCols(); ++column )
                      {
                          if( column != COLUMN_DESCRIPTION )
                              others += m_grid->GetColSize( column );
                      }

                      int spare = m_grid->GetClientSize().x - m_grid->GetRowLabelSize() - others;
                      int description = m_grid->GetColSize( COLUMN_DESCRIPTION );

                      if( spare > description )
                          m_grid->SetColSize( COLUMN_DESCRIPTION, spare );
                  } );

    middle->Add( m_grid, 3, wxEXPAND | wxRIGHT, 8 );

    m_preview = new SYMBOL_PREVIEW_WIDGET( this, &m_frame->Kiway(), false, m_frame->GetCanvas()->GetBackend() );
    m_preview->SetMinSize( FromDIP( wxSize( 280, 280 ) ) );
    middle->Add( m_preview, 2, wxEXPAND );
    outer->Add( middle, 1, wxEXPAND | wxLEFT | wxRIGHT, 10 );

    // The bottom row: Continue editing after placement, Place with its menu, Cancel
    wxBoxSizer* bottomRow = new wxBoxSizer( wxHORIZONTAL );
    m_continueEditing = new wxCheckBox( this, wxID_ANY, _( "Continue editing after placement" ) );
    m_continueEditing->SetName( wxS( "SymbolWizardContinue" ) );
    bottomRow->Add( m_continueEditing, 0, wxALIGN_CENTER_VERTICAL );
    bottomRow->AddStretchSpacer();
    m_placeButton = new SPLIT_BUTTON( this, wxID_ANY, _( "Place" ) );
    m_placeButton->SetName( wxS( "SymbolWizardPlace" ) );
    wxMenu* placeMenu = m_placeButton->GetSplitButtonMenu();
    placeMenu->Append( ID_PLACE_SYMBOL, _( "Place Symbol" ) );
    placeMenu->Append( ID_PLACE_NEW_SYMBOL, _( "Place New Symbol" ) );
    placeMenu->Append( ID_PLACE_NEW_PART, _( "Place New Part" ) );
    bottomRow->Add( m_placeButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8 );
    bottomRow->Add( new wxButton( this, wxID_CANCEL ), 0, wxALIGN_CENTER_VERTICAL );
    outer->Add( bottomRow, 0, wxEXPAND | wxALL, 10 );

    auto placeAndMaybeClose = [this]( PLACE aPlace )
    {
        if( Place( aPlace ) && !m_continueEditing->GetValue() )
            EndModal( wxID_OK );
    };

    m_placeButton->Bind( wxEVT_BUTTON,
                         [placeAndMaybeClose]( wxCommandEvent& )
                         {
                             placeAndMaybeClose( PLACE::SYMBOL );
                         } );
    placeMenu->Bind( wxEVT_MENU,
                     [placeAndMaybeClose]( wxCommandEvent& aEvent )
                     {
                         switch( aEvent.GetId() )
                         {
                         case ID_PLACE_SYMBOL: placeAndMaybeClose( PLACE::SYMBOL ); break;
                         case ID_PLACE_NEW_SYMBOL: placeAndMaybeClose( PLACE::NEW_SYMBOL ); break;
                         case ID_PLACE_NEW_PART: placeAndMaybeClose( PLACE::NEW_PART ); break;
                         default: break;
                         }
                     } );
    m_pinCount->Bind( wxEVT_SPINCTRL, &DIALOG_SYMBOL_WIZARD::onPinCountChanged, this );
    m_layoutChoice->Bind( wxEVT_CHOICE, &DIALOG_SYMBOL_WIZARD::onLayoutChanged, this );
    m_grid->Bind( wxEVT_GRID_CELL_CHANGED, &DIALOG_SYMBOL_WIZARD::onCellChanged, this );
    Bind( wxEVT_BUTTON, &DIALOG_SYMBOL_WIZARD::onCancel, this, wxID_CANCEL );

    SetSymbolWizardPinCount( m_pins, FIRST_PIN_COUNT, layout() );
    showPins();

    SetSizer( outer );
    finishDialogSettings();

    // After finishDialogSettings, whose SetSizeHints fits the window to its sizers' minimum
    SetSize( FromDIP( wxSize( 1000, 560 ) ) );
    Layout();
}


DIALOG_SYMBOL_WIZARD::~DIALOG_SYMBOL_WIZARD() = default;


SYMBOL_WIZARD_LAYOUT DIALOG_SYMBOL_WIZARD::layout() const
{
    return static_cast<SYMBOL_WIZARD_LAYOUT>( std::max( 0, m_layoutChoice->GetSelection() ) );
}


void DIALOG_SYMBOL_WIZARD::showPins()
{
    int rows = static_cast<int>( m_pins.size() );

    m_grid->Freeze();

    if( m_grid->GetNumberRows() > rows )
        m_grid->DeleteRows( rows, m_grid->GetNumberRows() - rows );
    else if( m_grid->GetNumberRows() < rows )
        m_grid->AppendRows( rows - m_grid->GetNumberRows() );

    for( int row = 0; row < rows; ++row )
    {
        const SYMBOL_WIZARD_PIN& pin = m_pins[row];
        m_grid->SetCellValue( row, COLUMN_POSITION, wxString::Format( wxS( "%d" ), row + 1 ) );
        m_grid->SetCellValue( row, COLUMN_GROUP, pin.m_group );
        m_grid->SetCellValue( row, COLUMN_DISPLAY_NAME, pin.m_displayName );
        m_grid->SetCellValue( row, COLUMN_DESIGNATOR, pin.m_designator );
        m_grid->SetCellValue( row, COLUMN_TYPE, PinTypeNames()[static_cast<int>( pin.m_type )] );
        m_grid->SetCellValue( row, COLUMN_DESCRIPTION, pin.m_description );
        m_grid->SetCellValue( row, COLUMN_SIDE, SymbolWizardSideNames()[static_cast<int>( pin.m_side )] );
    }

    m_grid->Thaw();
    updatePreview();
}


void DIALOG_SYMBOL_WIZARD::updatePreview()
{
    m_previewSymbol = BuildSymbolWizardSymbol( _( "Preview" ), m_pins, layout() );
    m_preview->DisplayPart( m_previewSymbol.get(), 1 );
}


void DIALOG_SYMBOL_WIZARD::onPinCountChanged( wxSpinEvent& aEvent [[maybe_unused]] )
{
    SetSymbolWizardPinCount( m_pins, m_pinCount->GetValue(), layout() );
    showPins();
}


void DIALOG_SYMBOL_WIZARD::onLayoutChanged( wxCommandEvent& aEvent [[maybe_unused]] )
{
    ApplySymbolWizardLayout( m_pins, layout() );
    showPins();
}


void DIALOG_SYMBOL_WIZARD::onCellChanged( wxGridEvent& aEvent )
{
    int row = aEvent.GetRow();

    if( row < 0 || row >= static_cast<int>( m_pins.size() ) )
        return;

    SYMBOL_WIZARD_PIN& pin = m_pins[row];
    wxString           value = m_grid->GetCellValue( row, aEvent.GetCol() );

    switch( aEvent.GetCol() )
    {
    case COLUMN_GROUP: pin.m_group = value; break;
    case COLUMN_DISPLAY_NAME: pin.m_displayName = value; break;
    case COLUMN_DESIGNATOR: pin.m_designator = value; break;
    case COLUMN_DESCRIPTION: pin.m_description = value; break;

    case COLUMN_TYPE:
        if( int type = PinTypeNames().Index( value ); type != wxNOT_FOUND )
            pin.m_type = static_cast<ELECTRICAL_PINTYPE>( type );

        break;

    case COLUMN_SIDE:
        if( int side = SymbolWizardSideNames().Index( value ); side != wxNOT_FOUND )
        {
            pin.m_side = static_cast<SYMBOL_WIZARD_SIDE>( side );

            // A side chosen by hand is the Manual layout's
            m_layoutChoice->SetSelection( static_cast<int>( SYMBOL_WIZARD_LAYOUT::MANUAL ) );
        }

        break;

    default: break;
    }

    showPins();
}


void DIALOG_SYMBOL_WIZARD::OnCharHook( wxKeyEvent& aEvent )
{
    if( aEvent.GetKeyCode() == 'V' && aEvent.ControlDown() && aEvent.ShiftDown() && !aEvent.AltDown() )
    {
        smartPaste();
        return;
    }

    DIALOG_SHIM::OnCharHook( aEvent );
}


void DIALOG_SYMBOL_WIZARD::smartPaste()
{
    wxString text;

    {
        wxClipboardLocker clipboard;

        if( !clipboard || !wxTheClipboard->IsSupported( wxDF_TEXT ) )
            return;

        wxTextDataObject data;
        wxTheClipboard->GetData( data );
        text = data.GetText();
    }

    bool isSideGiven = false;

    if( SmartPasteSymbolWizardPins( m_pins, text, isSideGiven ) == 0 )
        return;

    m_pinCount->SetValue( static_cast<int>( m_pins.size() ) );

    // Sides from the spreadsheet are kept, as the Manual layout's; otherwise the layout chosen places the pins
    if( isSideGiven )
        m_layoutChoice->SetSelection( static_cast<int>( SYMBOL_WIZARD_LAYOUT::MANUAL ) );
    else
        ApplySymbolWizardLayout( m_pins, layout() );

    showPins();
}


void DIALOG_SYMBOL_WIZARD::onCancel( wxCommandEvent& aEvent [[maybe_unused]] )
{
    // Altium's Cancel asks, Yes placing as Place does
    KICAD_MESSAGE_DIALOG ask( this, _( "Do you want to place the changes?" ), _( "Confirm" ),
                              wxYES_NO | wxCANCEL | wxYES_DEFAULT | wxICON_QUESTION | wxCENTRE );

    switch( ask.ShowModal() )
    {
    case wxID_YES:
        if( Place( PLACE::SYMBOL ) )
            EndModal( wxID_OK );

        break;

    case wxID_NO: EndModal( wxID_CANCEL ); break;
    default: break;
    }
}


bool DIALOG_SYMBOL_WIZARD::Place( PLACE aPlace )
{
    if( m_pins.empty() )
        return false;

    if( aPlace == PLACE::NEW_SYMBOL )
    {
        wxString                    library = m_frame->GetTargetLibId().GetLibNickname().wx_str();
        LIB_SYMBOL_LIBRARY_MANAGER& libraryManager = m_frame->GetLibManager();

        if( library.IsEmpty() || !libraryManager.LibraryExists( library )
            || libraryManager.IsLibraryReadOnly( library ) )
        {
            DisplayErrorMessage( this, _( "Choose a library that can be changed in the library tree first." ) );
            return false;
        }

        wxString name = SymbolWizardNewSymbolName(
                [&]( const wxString& aName )
                {
                    return libraryManager.SymbolNameInUse( aName, library );
                } );

        std::unique_ptr<LIB_SYMBOL> symbol = BuildSymbolWizardSymbol( name, m_pins, layout() );
        symbol->SetLibId( LIB_ID( library, name ) );

        // The library manager keeps a copy, left to be saved as a new symbol is
        libraryManager.UpdateSymbol( symbol.get(), library );
        m_frame->SyncLibraries( false );
        m_frame->LoadSymbol( LIB_ID( library, name ), 1, 1 );
        return true;
    }

    LIB_SYMBOL* symbol = m_frame->GetCurSymbol();

    if( !symbol )
    {
        DisplayErrorMessage( this, _( "Open a symbol first, or use Place New Symbol." ) );
        return false;
    }

    if( symbol->IsDerived() || !m_frame->IsSymbolGraphicallyEditable() )
    {
        DisplayErrorMessage( this,
                             _( "The symbol shown cannot be changed: it is derived from another, or read-only." ) );
        return false;
    }

    m_frame->GetToolManager()->RunAction( ACTIONS::cancelInteractive );
    m_frame->GetToolManager()->RunAction( ACTIONS::selectionClear );
    m_frame->SaveCopyInUndoList( _( "Symbol Wizard" ), symbol );

    int unit = symbol->IsMultiUnit() ? m_frame->GetUnit() : 0;

    if( aPlace == PLACE::NEW_PART )
    {
        // Altium's new part holds what the wizard places and nothing of the other units
        unit = symbol->AddEmptyUnit();
    }

    int bodyStyle = symbol->IsMultiBodyStyle() ? m_frame->GetBodyStyle() : 0;

    for( std::unique_ptr<SCH_ITEM>& item : BuildSymbolWizardItems( m_pins, layout(), symbol, unit, bodyStyle ) )
        symbol->AddDrawItem( item.release() );

    if( aPlace == PLACE::NEW_PART )
    {
        m_frame->RebuildSymbolUnitAndBodyStyleLists();
        m_frame->SetUnit( unit );
    }

    m_frame->RebuildView();
    m_frame->OnModify();
    return true;
}
