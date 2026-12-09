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

#include "panel_layer_stack_manager.h"

#include <algorithm>
#include <cmath>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dcbuffer.h>
#include <wx/grid.h>
#include <wx/intl.h>
#include <wx/menu.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/statbox.h>
#include <wx/textctrl.h>

#include <board.h>
#include <board_design_settings.h>
#include <board_stackup_manager/dialog_dielectric_list_manager.h>
#include <board_stackup_manager/stackup_predefined_prms.h>
#include <confirm.h>
#include <i18n_utility.h>
#include <kiway.h>
#include <pcb_edit_frame.h>
#include <project.h>
#include <string_utils.h>
#include <widgets/wx_grid.h>


namespace
{


wxString decimalText( double aValue, int aDecimals )
{
    const double scale = std::pow( 10.0, aDecimals );

    return UIDouble2Str( std::round( aValue * scale ) / scale );
}


bool parseNumber( const wxString& aText, double* aValue )
{
    return aText.ToDouble( aValue ) || aText.ToCDouble( aValue );
}


/**
 * Modify one layer of the stack: the values Board Setup's page lets a layer of its kind have, in the units of the
 * frame. It writes to the staged stackup only on OK.
 */
class DIALOG_STACKUP_ROW : public DIALOG_SHIM
{
public:
    DIALOG_STACKUP_ROW( wxWindow* aParent, PCB_EDIT_FRAME* aFrame, STACKUP_MODEL& aModel, const STACKUP_ROW& aRow ) :
            DIALOG_SHIM( aParent, wxID_ANY, _( "Modify Layer" ), wxDefaultPosition, wxDefaultSize,
                         wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER, wxT( "DIALOG_STACKUP_ROW" ) ),
            m_frame( aFrame ),
            m_model( aModel ),
            m_row( aRow ),
            m_type( nullptr ),
            m_material( nullptr ),
            m_thickness( nullptr ),
            m_weight( nullptr ),
            m_locked( nullptr ),
            m_epsilon( nullptr ),
            m_loss( nullptr ),
            m_syncing( false )
    {
        BOARD_STACKUP_ITEM& item = *m_row.m_item;
        const int           sublayer = m_row.m_sublayer;

        wxBoxSizer*      main = new wxBoxSizer( wxVERTICAL );
        wxFlexGridSizer* fields = new wxFlexGridSizer( 2, 6, 8 );

        fields->AddGrowableCol( 1 );

        auto label = [&]( const wxString& aText )
        {
            fields->Add( new wxStaticText( this, wxID_ANY, aText ), 0, wxALIGN_CENTER_VERTICAL );
        };

        label( _( "Layer:" ) );
        fields->Add( new wxStaticText( this, wxID_ANY, m_row.m_name ), 0, wxALIGN_CENTER_VERTICAL );

        if( item.GetType() == BS_ITEM_TYPE_DIELECTRIC && sublayer == 0 )
        {
            label( _( "Type:" ) );
            m_type = new wxChoice( this, wxID_ANY );
            m_type->Append( _( "Core" ) );
            m_type->Append( _( "PrePreg" ) );
            m_type->SetSelection( item.GetTypeName() == KEY_CORE ? 0 : 1 );
            fields->Add( m_type, 1, wxEXPAND );
        }

        if( item.IsMaterialEditable() )
        {
            label( _( "Material:" ) );

            wxBoxSizer* materialSizer = new wxBoxSizer( wxHORIZONTAL );

            m_material = new wxTextCtrl( this, wxID_ANY,
                                         IsPrmSpecified( item.GetMaterial( sublayer ) )
                                                 ? item.GetMaterial( sublayer )
                                                 : wxGetTranslation( NotSpecifiedPrm() ) );
            wxButton* pick =
                    new wxButton( this, wxID_ANY, wxT( "..." ), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );

            pick->SetToolTip( _( "Choose from the materials in the list" ) );
            pick->Bind( wxEVT_BUTTON,
                        [this]( wxCommandEvent& )
                        {
                            chooseMaterial();
                        } );
            materialSizer->Add( m_material, 1, wxEXPAND );
            materialSizer->Add( pick, 0, wxLEFT, 4 );
            fields->Add( materialSizer, 1, wxEXPAND );
        }

        if( item.IsThicknessEditable() )
        {
            label( _( "Thickness:" ) );
            m_thickness =
                    new wxTextCtrl( this, wxID_ANY, m_frame->StringFromValue( item.GetThickness( sublayer ), true ) );
            fields->Add( m_thickness, 1, wxEXPAND );

            if( item.GetType() == BS_ITEM_TYPE_COPPER )
            {
                label( _( "Weight (oz):" ) );
                m_weight = new wxTextCtrl( this, wxID_ANY,
                                           decimalText( CopperWeightOunces( item.GetThickness( sublayer ) ), 3 ) );
                fields->Add( m_weight, 1, wxEXPAND );

                // The two say the same thing: typing in one moves the other
                m_thickness->Bind( wxEVT_TEXT,
                                   [this]( wxCommandEvent& )
                                   {
                                       syncWeightFromThickness();
                                   } );
                m_weight->Bind( wxEVT_TEXT,
                                [this]( wxCommandEvent& )
                                {
                                    syncThicknessFromWeight();
                                } );
            }

            if( item.GetType() == BS_ITEM_TYPE_DIELECTRIC )
            {
                label( wxEmptyString );
                m_locked = new wxCheckBox( this, wxID_ANY, _( "Lock thickness" ) );
                m_locked->SetValue( item.IsThicknessLocked( sublayer ) );
                fields->Add( m_locked );
            }
        }

        if( item.HasEpsilonRValue() )
        {
            label( _( "Dk (Epsilon R):" ) );
            m_epsilon = new wxTextCtrl( this, wxID_ANY, UIDouble2Str( item.GetEpsilonR( sublayer ) ) );
            fields->Add( m_epsilon, 1, wxEXPAND );
        }

        if( item.HasLossTangentValue() )
        {
            label( _( "Df (Loss tangent):" ) );
            m_loss = new wxTextCtrl( this, wxID_ANY, UIDouble2Str( item.GetLossTangent( sublayer ) ) );
            fields->Add( m_loss, 1, wxEXPAND );
        }

        main->Add( fields, 1, wxEXPAND | wxALL, 10 );

        wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();

        buttons->AddButton( new wxButton( this, wxID_OK ) );
        buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
        buttons->Realize();
        main->Add( buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10 );

        SetSizer( main );
        SetupStandardButtons();
        finishDialogSettings();
    }

private:
    void chooseMaterial()
    {
        DIELECTRIC_SUBSTRATE_LIST  list = m_model.MaterialList( m_row.m_item->GetType() );
        DIALOG_DIELECTRIC_MATERIAL dialog( this, list );

        if( dialog.ShowModal() != wxID_OK )
            return;

        DIELECTRIC_SUBSTRATE substrate = dialog.GetSelectedSubstrate();

        if( substrate.m_Name.IsEmpty() )
            return;

        m_material->ChangeValue( substrate.m_Name );

        if( m_epsilon )
            m_epsilon->ChangeValue( UIDouble2Str( substrate.m_EpsilonR ) );

        if( m_loss )
            m_loss->ChangeValue( UIDouble2Str( substrate.m_LossTangent ) );
    }

    void syncWeightFromThickness()
    {
        if( m_syncing )
            return;

        m_syncing = true;
        m_weight->ChangeValue(
                decimalText( CopperWeightOunces( m_frame->ValueFromString( m_thickness->GetValue() ) ), 3 ) );
        m_syncing = false;
    }

    void syncThicknessFromWeight()
    {
        double ounces = 0.0;

        if( m_syncing || !parseNumber( m_weight->GetValue(), &ounces ) )
            return;

        m_syncing = true;
        m_thickness->ChangeValue( m_frame->StringFromValue( CopperThicknessFromWeight( ounces ), true ) );
        m_syncing = false;
    }

    bool TransferDataFromWindow() override
    {
        BOARD_STACKUP_ITEM& item = *m_row.m_item;
        const int           sublayer = m_row.m_sublayer;
        double              epsilon = 0.0;
        double              loss = 0.0;

        if( m_epsilon && !parseNumber( m_epsilon->GetValue(), &epsilon ) )
        {
            DisplayErrorMessage( this, _( "Incorrect value for Epsilon R (Epsilon R must be positive or null if not "
                                          "used)" ) );
            return false;
        }

        if( m_loss && !parseNumber( m_loss->GetValue(), &loss ) )
        {
            DisplayErrorMessage( this, _( "Incorrect value for Loss tg (Loss tg must be positive or null if not "
                                          "used)" ) );
            return false;
        }

        if( m_epsilon && epsilon < 0.0 )
        {
            DisplayErrorMessage( this, _( "Incorrect value for Epsilon R (Epsilon R must be positive or null if not "
                                          "used)" ) );
            return false;
        }

        if( m_loss && loss < 0.0 )
        {
            DisplayErrorMessage( this, _( "Incorrect value for Loss tg (Loss tg must be positive or null if not "
                                          "used)" ) );
            return false;
        }

        if( m_thickness && m_frame->ValueFromString( m_thickness->GetValue() ) < 0 )
        {
            DisplayErrorMessage( this, _( "A layer thickness is < 0. Fix it" ) );
            return false;
        }

        if( m_type )
            item.SetTypeName( m_type->GetSelection() == 0 ? KEY_CORE : KEY_PREPREG );

        if( m_material )
        {
            item.SetMaterial( m_material->GetValue(), sublayer );

            // Ensure the not specified material name is the keyword, not its translation
            if( !IsPrmSpecified( item.GetMaterial( sublayer ) ) )
                item.SetMaterial( NotSpecifiedPrm(), sublayer );

            // A material picked from the list brings its standard color, as in Board Setup
            if( item.GetType() == BS_ITEM_TYPE_DIELECTRIC && !item.GetColor( sublayer ).StartsWith( wxT( "#" ) )
                && IsPrmSpecified( item.GetMaterial( sublayer ) ) && m_material->IsModified() )
            {
                item.SetColor( DefaultDielectricColorName( item.GetMaterial( sublayer ) ), sublayer );
            }
        }

        if( m_thickness )
            item.SetThickness( m_frame->ValueFromString( m_thickness->GetValue() ), sublayer );

        if( m_locked )
            item.SetThicknessLocked( m_locked->GetValue(), sublayer );

        if( m_epsilon )
            item.SetEpsilonR( epsilon, sublayer );

        if( m_loss )
            item.SetLossTangent( loss, sublayer );

        return true;
    }

    PCB_EDIT_FRAME* m_frame;
    STACKUP_MODEL&  m_model;
    STACKUP_ROW     m_row;
    wxChoice*       m_type;
    wxTextCtrl*     m_material;
    wxTextCtrl*     m_thickness;
    wxTextCtrl*     m_weight;
    wxCheckBox*     m_locked;
    wxTextCtrl*     m_epsilon;
    wxTextCtrl*     m_loss;
    bool            m_syncing;
};

} // namespace


/// The drawing of one via type: the board's copper layers as lines, and the barrel across the ones the via spans
class VIA_BARREL_PANEL : public wxPanel
{
public:
    explicit VIA_BARREL_PANEL( wxWindow* aParent ) :
            wxPanel( aParent, wxID_ANY, wxDefaultPosition, wxSize( 360, 240 ) )
    {
        SetBackgroundStyle( wxBG_STYLE_PAINT );
        SetMinSize( wxSize( 360, 240 ) );
        Bind( wxEVT_PAINT, &VIA_BARREL_PANEL::onPaint, this );
    }

    /// Show a via of a span, or nothing for an empty layer list
    void SetVia( const std::vector<wxString>& aLayerNames, int aFirstPosition, int aLastPosition,
                 const wxString& aTitle )
    {
        m_layerNames = aLayerNames;
        m_first = aFirstPosition;
        m_last = aLastPosition;
        m_title = aTitle;
        Refresh();
    }

private:
    void onPaint( wxPaintEvent& )
    {
        wxAutoBufferedPaintDC dc( this );
        const wxColour        background = wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOW );
        const wxColour        foreground = wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOWTEXT );

        dc.SetBackground( wxBrush( background ) );
        dc.Clear();
        dc.SetTextForeground( foreground );

        const int count = static_cast<int>( m_layerNames.size() );

        if( count < 2 )
            return;

        const wxSize size = GetClientSize();
        const int    top = 34;
        const int    step = std::min( 44, std::max( 12, ( size.y - top - 16 ) / ( count - 1 ) ) );
        const int    left = 12;
        const int    right = size.x - 12;
        const int    labelWidth = 110;
        const int    barrelX = left + labelWidth + ( right - left - labelWidth ) / 2;

        dc.DrawText( m_title, left, 8 );

        // The copper layers, and the layer lines the barrel crosses
        dc.SetPen( wxPen( foreground, 1 ) );

        for( int index = 0; index < count; ++index )
        {
            const int y = top + index * step;

            dc.DrawLine( left + labelWidth, y, right, y );
            dc.DrawText( m_layerNames[index], left, y - dc.GetCharHeight() / 2 );
        }

        // The barrel from the first layer to the last, in the color the copper rows have in the table
        const int y0 = top + ( m_first - 1 ) * step;
        const int y1 = top + ( m_last - 1 ) * step;
        const int half = 10;

        dc.SetPen( wxPen( foreground, 2 ) );
        dc.SetBrush( wxBrush( StackupRowColors( STACKUP_ROW_KIND::COPPER ).m_background ) );

        dc.DrawRectangle( barrelX - half / 2, y0, half, y1 - y0 );

        // Pads where the via meets its first and last layer
        dc.DrawRectangle( barrelX - half - 4, y0 - 2, 2 * half + 8, 4 );
        dc.DrawRectangle( barrelX - half - 4, y1 - 2, 2 * half + 8, 4 );
    }

    std::vector<wxString> m_layerNames;
    int                   m_first = 1;
    int                   m_last = 2;
    wxString              m_title;
};


PANEL_LAYER_STACK_MANAGER::PANEL_LAYER_STACK_MANAGER( wxWindow* aParent, PCB_EDIT_FRAME* aFrame ) :
        wxPanel( aParent, wxID_ANY ),
        m_frame( aFrame ),
        m_model( *aFrame->GetBoard() ),
        m_stagedFrom( m_model ),
        m_notebook( nullptr ),
        m_grid( nullptr ),
        m_addButton( nullptr ),
        m_modifyButton( nullptr ),
        m_deleteButton( nullptr ),
        m_featuresButton( nullptr ),
        m_applyButton( nullptr ),
        m_layerCount( nullptr ),
        m_totalThickness( nullptr ),
        m_symmetry( nullptr ),
        m_symmetryDetail( nullptr ),
        m_message( nullptr ),
        m_viaGrid( nullptr ),
        m_barrel( nullptr )
{
    wxBoxSizer* main = new wxBoxSizer( wxVERTICAL );

    m_notebook = new wxNotebook( this, wxID_ANY );
    m_notebook->AddPage( buildStackupPage( m_notebook ), _( "Stackup" ), true );
    m_notebook->AddPage( buildImpedancePage( m_notebook ), _( "Impedance" ) );
    m_notebook->AddPage( buildViaTypesPage( m_notebook ), _( "Via Types" ) );
    main->Add( m_notebook, 1, wxEXPAND, 0 );

    // Apply writes the staged stackup to the board, from whichever page is shown
    m_applyButton = new wxButton( this, wxID_APPLY );
    m_applyButton->SetToolTip( _( "Write the stackup to the board" ) );
    m_applyButton->Bind( wxEVT_BUTTON, &PANEL_LAYER_STACK_MANAGER::onApply, this );
    main->Add( m_applyButton, 0, wxALIGN_RIGHT | wxALL, 8 );

    SetSizer( main );

    // Ctrl+S saves the board with this tab shown. The tools hear keys on the canvas alone, which is hidden now, so the
    // panel takes the one key that has a meaning for the document: the frame applies the staged edits, then saves.
    Bind( wxEVT_CHAR_HOOK,
          [this]( wxKeyEvent& aEvent )
          {
              if( aEvent.GetKeyCode() == 'S' && aEvent.ControlDown() && !aEvent.ShiftDown() && !aEvent.AltDown() )
                  m_frame->CallAfter(
                          [frame = m_frame]()
                          {
                              frame->SaveBoard();
                          } );
              else
                  aEvent.Skip();
          } );

    m_notebook->Bind( wxEVT_NOTEBOOK_PAGE_CHANGED,
                      [this]( wxBookCtrlEvent& aEvent )
                      {
                          aEvent.Skip();
                          refreshViaTypes();
                      } );

    refreshStackup();
    refreshViaTypes();
}


PANEL_LAYER_STACK_MANAGER::~PANEL_LAYER_STACK_MANAGER() = default;


wxPanel* PANEL_LAYER_STACK_MANAGER::buildStackupPage( wxWindow* aParent )
{
    wxPanel*    page = new wxPanel( aParent );
    wxBoxSizer* pageSizer = new wxBoxSizer( wxHORIZONTAL );
    wxBoxSizer* left = new wxBoxSizer( wxVERTICAL );

    wxBoxSizer* toolbar = new wxBoxSizer( wxHORIZONTAL );

    m_addButton = new wxButton( page, wxID_ANY, _( "Add" ) );
    m_addButton->SetToolTip( _( "Add a dielectric layer after the selected dielectric layer" ) );
    m_modifyButton = new wxButton( page, wxID_ANY, _( "Modify..." ) );
    m_modifyButton->SetToolTip( _( "Change the selected layer" ) );
    m_deleteButton = new wxButton( page, wxID_ANY, _( "Delete" ) );
    m_deleteButton->SetToolTip( _( "Remove the selected dielectric layer, or the inner copper layers of a pair" ) );
    m_featuresButton = new wxButton( page, wxID_ANY, _( "Features" ) );
    m_featuresButton->SetToolTip( _PRODUCT( "What {product}'s stackup can do: copper pairs and dielectric layers" ) );

    for( wxButton* button : { m_addButton, m_modifyButton, m_deleteButton, m_featuresButton } )
        toolbar->Add( button, 0, wxRIGHT, 6 );

    left->Add( toolbar, 0, wxBOTTOM, 6 );

    m_grid = new WX_GRID( page, wxID_ANY );
    m_grid->CreateGrid( 0, COLUMN_COUNT );
    m_grid->EnableEditing( false );
    m_grid->EnableDragGridSize( false );
    m_grid->DisableDragRowSize();
    m_grid->SetRowLabelSize( 0 );
    m_grid->SetSelectionMode( wxGrid::wxGridSelectRows );
    m_grid->SetColLabelValue( COLUMN_NUMBER, _( "#" ) );
    m_grid->SetColLabelValue( COLUMN_NAME, _( "Name" ) );
    m_grid->SetColLabelValue( COLUMN_MATERIAL, _( "Material" ) );
    m_grid->SetColLabelValue( COLUMN_TYPE, _( "Type" ) );
    m_grid->SetColLabelValue( COLUMN_WEIGHT, _( "Weight" ) );
    m_grid->SetColLabelValue( COLUMN_THICKNESS, _( "Thickness" ) );
    m_grid->SetColLabelValue( COLUMN_DK, _( "Dk" ) );
    m_grid->SetColLabelValue( COLUMN_DF, _( "Df" ) );
    m_grid->SetColSize( COLUMN_NUMBER, 40 );
    m_grid->SetColSize( COLUMN_NAME, 120 );
    m_grid->SetColSize( COLUMN_MATERIAL, 120 );
    m_grid->SetColSize( COLUMN_TYPE, 140 );
    m_grid->SetColSize( COLUMN_WEIGHT, 70 );
    m_grid->SetColSize( COLUMN_THICKNESS, 90 );
    m_grid->SetColSize( COLUMN_DK, 60 );
    m_grid->SetColSize( COLUMN_DF, 60 );
    m_grid->SetColLabelAlignment( wxALIGN_LEFT, wxALIGN_CENTER );
    m_grid->SetMinSize( wxSize( 640, 300 ) );
    left->Add( m_grid, 1, wxEXPAND );

    m_message = new wxStaticText( page, wxID_ANY, wxEmptyString );
    left->Add( m_message, 0, wxEXPAND | wxTOP, 6 );

    // The properties beside the table: the totals and the symmetry
    wxStaticBoxSizer* properties = new wxStaticBoxSizer( wxVERTICAL, page, _( "Properties" ) );
    wxWindow*         box = properties->GetStaticBox();

    m_layerCount = new wxStaticText( box, wxID_ANY, wxEmptyString );
    m_totalThickness = new wxStaticText( box, wxID_ANY, wxEmptyString );
    m_symmetry = new wxStaticText( box, wxID_ANY, wxEmptyString );
    m_symmetryDetail = new wxStaticText( box, wxID_ANY, wxEmptyString );
    m_symmetryDetail->Wrap( 200 );

    properties->Add( m_layerCount, 0, wxEXPAND | wxALL, 6 );
    properties->Add( m_totalThickness, 0, wxEXPAND | wxALL, 6 );
    properties->Add( m_symmetry, 0, wxEXPAND | wxALL, 6 );
    properties->Add( m_symmetryDetail, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6 );
    properties->SetMinSize( wxSize( 230, -1 ) );

    pageSizer->Add( left, 1, wxEXPAND | wxALL, 8 );
    pageSizer->Add( properties, 0, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, 8 );
    page->SetSizer( pageSizer );

    m_addButton->Bind( wxEVT_BUTTON, &PANEL_LAYER_STACK_MANAGER::onAdd, this );
    m_modifyButton->Bind( wxEVT_BUTTON, &PANEL_LAYER_STACK_MANAGER::onModify, this );
    m_deleteButton->Bind( wxEVT_BUTTON, &PANEL_LAYER_STACK_MANAGER::onDelete, this );
    m_featuresButton->Bind( wxEVT_BUTTON, &PANEL_LAYER_STACK_MANAGER::onFeatures, this );
    m_grid->Bind( wxEVT_GRID_CELL_LEFT_DCLICK, &PANEL_LAYER_STACK_MANAGER::onCellDoubleClick, this );

    // The buttons follow the selection, which wxGrid has updated by the time the call runs
    auto selectionChanged = [this]( wxEvent& aEvent )
    {
        aEvent.Skip();
        CallAfter(
                [this]()
                {
                    updateButtons();
                } );
    };

    m_grid->Bind( wxEVT_GRID_SELECT_CELL, selectionChanged );
    m_grid->Bind( wxEVT_GRID_RANGE_SELECT, selectionChanged );

    return page;
}


wxPanel* PANEL_LAYER_STACK_MANAGER::buildImpedancePage( wxWindow* aParent )
{
    wxPanel*    page = new wxPanel( aParent );
    wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );

    sizer->Add( new wxStaticText( page, wxID_ANY,
                                  _( "Impedance profiles are not built yet: they are designed with #211." ) ),
                0, wxALL, 16 );
    page->SetSizer( sizer );
    return page;
}


wxPanel* PANEL_LAYER_STACK_MANAGER::buildViaTypesPage( wxWindow* aParent )
{
    wxPanel*    page = new wxPanel( aParent );
    wxBoxSizer* sizer = new wxBoxSizer( wxHORIZONTAL );
    wxBoxSizer* left = new wxBoxSizer( wxVERTICAL );

    m_viaGrid = new WX_GRID( page, wxID_ANY );
    m_viaGrid->CreateGrid( 0, 6 );
    m_viaGrid->EnableEditing( false );
    m_viaGrid->EnableDragGridSize( false );
    m_viaGrid->DisableDragRowSize();
    m_viaGrid->SetRowLabelSize( 0 );
    m_viaGrid->SetSelectionMode( wxGrid::wxGridSelectRows );
    m_viaGrid->SetColLabelValue( 0, _( "Name" ) );
    m_viaGrid->SetColLabelValue( 1, _( "First layer" ) );
    m_viaGrid->SetColLabelValue( 2, _( "Last layer" ) );
    m_viaGrid->SetColLabelValue( 3, _( "µVia" ) );
    m_viaGrid->SetColLabelValue( 4, _( "Mirror" ) );
    m_viaGrid->SetColLabelValue( 5, _( "On board" ) );
    m_viaGrid->SetColSize( 0, 120 );
    m_viaGrid->SetColSize( 1, 100 );
    m_viaGrid->SetColSize( 2, 100 );
    m_viaGrid->SetColSize( 3, 60 );
    m_viaGrid->SetColSize( 4, 120 );
    m_viaGrid->SetColSize( 5, 80 );
    m_viaGrid->SetColLabelAlignment( wxALIGN_LEFT, wxALIGN_CENTER );
    m_viaGrid->SetMinSize( wxSize( 560, 300 ) );
    left->Add( m_viaGrid, 1, wxEXPAND );

    wxStaticText* note = new wxStaticText(
            page, wxID_ANY,
            _PRODUCT( "{product} keeps no list of via types: each via has its own first and last layer. These are the "
                      "spans a "
                      "via can have on this stack, and how many vias the board has on each. The list is read-only." ) );

    note->Wrap( 560 );
    left->Add( note, 0, wxEXPAND | wxTOP, 6 );

    m_barrel = new VIA_BARREL_PANEL( page );

    sizer->Add( left, 1, wxEXPAND | wxALL, 8 );
    sizer->Add( m_barrel, 0, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, 8 );
    page->SetSizer( sizer );

    auto selectionChanged = [this]( wxEvent& aEvent )
    {
        aEvent.Skip();
        CallAfter(
                [this]()
                {
                    const wxArrayInt rows = m_viaGrid->GetSelectedRows();
                    int              row = rows.IsEmpty() ? m_viaGrid->GetGridCursorRow() : rows[0];

                    if( row < 0 || row >= static_cast<int>( m_viaTypes.size() ) )
                        return;

                    std::vector<wxString> names;

                    for( PCB_LAYER_ID layer : CopperStackOf( m_model.CopperLayerCount() ) )
                        names.push_back( m_frame->GetBoard()->GetLayerName( layer ) );

                    const VIA_TYPE_ROW& via = m_viaTypes[row];

                    m_barrel->SetVia( names, via.m_firstPosition, via.m_lastPosition, via.m_name );
                } );
    };

    m_viaGrid->Bind( wxEVT_GRID_SELECT_CELL, selectionChanged );
    m_viaGrid->Bind( wxEVT_GRID_RANGE_SELECT, selectionChanged );

    return page;
}


const STACKUP_ROW* PANEL_LAYER_STACK_MANAGER::selectedRow()
{
    wxArrayInt rows = m_grid->GetSelectedRows();
    int        row = rows.IsEmpty() ? m_grid->GetGridCursorRow() : rows[0];

    if( rows.IsEmpty() && !m_grid->IsInSelection( row, 0 ) )
        return nullptr;

    if( row < 0 || row >= static_cast<int>( m_rows.size() ) )
        return nullptr;

    return &m_rows[row];
}


void PANEL_LAYER_STACK_MANAGER::refreshStackup()
{
    const STACKUP_ROW* selected = selectedRow();
    const int          selectedNumber = selected ? selected->m_number : 0;

    m_rows = m_model.Rows();

    if( m_grid->GetNumberRows() > 0 )
        m_grid->DeleteRows( 0, m_grid->GetNumberRows() );

    m_grid->AppendRows( static_cast<int>( m_rows.size() ) );

    for( size_t index = 0; index < m_rows.size(); ++index )
    {
        const STACKUP_ROW& row = m_rows[index];
        const int          gridRow = static_cast<int>( index );

        m_grid->SetCellValue( gridRow, COLUMN_NUMBER, wxString::Format( wxT( "%d" ), row.m_number ) );
        m_grid->SetCellValue( gridRow, COLUMN_NAME, row.m_name );
        m_grid->SetCellValue( gridRow, COLUMN_MATERIAL, row.m_material );
        m_grid->SetCellValue( gridRow, COLUMN_TYPE, row.m_type );

        if( row.m_kind == STACKUP_ROW_KIND::COPPER )
            m_grid->SetCellValue( gridRow, COLUMN_WEIGHT, decimalText( row.m_weight, 2 ) + wxT( " oz" ) );

        if( row.m_hasThickness )
            m_grid->SetCellValue( gridRow, COLUMN_THICKNESS, m_frame->StringFromValue( row.m_thickness, true ) );

        if( row.m_hasEpsilonR )
            m_grid->SetCellValue( gridRow, COLUMN_DK, UIDouble2Str( row.m_epsilonR ) );

        if( row.m_hasLossTangent )
            m_grid->SetCellValue( gridRow, COLUMN_DF, UIDouble2Str( row.m_lossTangent ) );

        // The kind shades the row: by luminance first (see StackupRowColors)
        const STACKUP_ROW_COLORS colors = StackupRowColors( row.m_kind );

        for( int column = 0; column < COLUMN_COUNT; ++column )
        {
            m_grid->SetCellBackgroundColour( gridRow, column, colors.m_background );
            m_grid->SetCellTextColour( gridRow, column, colors.m_text );
        }

        if( row.m_number == selectedNumber )
            m_grid->SelectRow( gridRow );
    }

    // Totals and symmetry, computed from the staged stackup
    const STACKUP_TOTALS   totals = m_model.Totals();
    const STACKUP_SYMMETRY symmetry = m_model.Symmetry();

    m_layerCount->SetLabel( wxString::Format( _( "Layers: %d (%d copper)" ), totals.m_rows, totals.m_copperLayers ) );
    m_totalThickness->SetLabel( _( "Total thickness: " ) + m_frame->StringFromValue( totals.m_thickness, true ) );
    m_symmetry->SetLabel( _( "Stack symmetry: " )
                          + ( symmetry.m_symmetric ? _( "Symmetric" ) : _( "Not symmetric" ) ) );

    if( symmetry.m_symmetric )
    {
        m_symmetryDetail->SetLabel( wxEmptyString );
    }
    else
    {
        m_symmetryDetail->SetLabel( wxString::Format( _( "Layers %d and %d differ in %s." ), symmetry.m_firstRow,
                                                      symmetry.m_secondRow, symmetry.m_difference ) );
        m_symmetryDetail->Wrap( 200 );
    }

    m_grid->Refresh();
    GetSizer()->Layout();
    updateButtons();

    // Apply has something to write only while there are edits
    m_applyButton->Enable( IsModified() );

    if( m_onChanged )
        m_onChanged();
}


void PANEL_LAYER_STACK_MANAGER::refreshViaTypes()
{
    m_viaTypes = BuildViaTypes( CopperStackOf( m_model.CopperLayerCount() ) );

    if( m_viaGrid->GetNumberRows() > 0 )
        m_viaGrid->DeleteRows( 0, m_viaGrid->GetNumberRows() );

    m_viaGrid->AppendRows( static_cast<int>( m_viaTypes.size() ) );

    for( size_t index = 0; index < m_viaTypes.size(); ++index )
    {
        const VIA_TYPE_ROW& via = m_viaTypes[index];
        const int           gridRow = static_cast<int>( index );
        const BOARD*        board = m_frame->GetBoard();

        m_viaGrid->SetCellValue( gridRow, 0, via.m_name );
        m_viaGrid->SetCellValue( gridRow, 1, board->GetLayerName( via.m_firstLayer ) );
        m_viaGrid->SetCellValue( gridRow, 2, board->GetLayerName( via.m_lastLayer ) );
        m_viaGrid->SetCellValue( gridRow, 3, via.m_microvia ? _( "Yes" ) : _( "No" ) );
        m_viaGrid->SetCellValue( gridRow, 4, via.m_mirrorName.IsEmpty() ? _( "(itself)" ) : via.m_mirrorName );
        m_viaGrid->SetCellValue(
                gridRow, 5,
                wxString::Format( wxT( "%d" ), CountViasOnSpan( *board, via.m_firstLayer, via.m_lastLayer ) ) );
    }

    if( !m_viaTypes.empty() )
        m_viaGrid->SelectRow( 0 );
}


void PANEL_LAYER_STACK_MANAGER::updateButtons()
{
    const STACKUP_ROW* row = selectedRow();

    m_modifyButton->Enable( row != nullptr );
    m_addButton->Enable( row && row->m_kind == STACKUP_ROW_KIND::DIELECTRIC );

    bool canDelete = false;

    if( row )
    {
        canDelete = m_model.CanRemoveDielectric( row->m_number )
                    || ( row->m_kind == STACKUP_ROW_KIND::COPPER && IsInnerCopperLayer( row->m_item->GetBrdLayerId() )
                         && m_model.CanRemoveCopperPair() );
    }

    m_deleteButton->Enable( canDelete );
    m_message->SetLabel( wxEmptyString );
}


void PANEL_LAYER_STACK_MANAGER::onAdd( wxCommandEvent& )
{
    addDielectric();
}


void PANEL_LAYER_STACK_MANAGER::onModify( wxCommandEvent& )
{
    modifyRow();
}


void PANEL_LAYER_STACK_MANAGER::onCellDoubleClick( wxGridEvent& aEvent )
{
    m_grid->SelectRow( aEvent.GetRow() );
    CallAfter(
            [this]()
            {
                modifyRow();
            } );
}


void PANEL_LAYER_STACK_MANAGER::onDelete( wxCommandEvent& )
{
    const STACKUP_ROW* row = selectedRow();

    if( !row )
        return;

    if( m_model.CanRemoveDielectric( row->m_number ) )
        removeDielectric();
    else
        removeCopperPair();
}


void PANEL_LAYER_STACK_MANAGER::onFeatures( wxCommandEvent& )
{
    wxMenu menu;

    wxMenuItem* addDielectricItem = menu.Append( wxID_ANY, _( "Add Dielectric Layer" ) );
    wxMenuItem* removeDielectricItem = menu.Append( wxID_ANY, _( "Remove Dielectric Layer" ) );
    menu.AppendSeparator();
    wxMenuItem* addPairItem = menu.Append( wxID_ANY, _( "Add Copper Pair" ) );
    wxMenuItem* removePairItem = menu.Append( wxID_ANY, _( "Remove Copper Pair" ) );

    const STACKUP_ROW* row = selectedRow();

    addDielectricItem->Enable( row && row->m_kind == STACKUP_ROW_KIND::DIELECTRIC );
    removeDielectricItem->Enable( row && m_model.CanRemoveDielectric( row->m_number ) );
    addPairItem->Enable( m_model.CanAddCopperPair() );
    removePairItem->Enable( m_model.CanRemoveCopperPair() );

    menu.Bind( wxEVT_MENU,
               [&]( wxCommandEvent& aEvent )
               {
                   const int id = aEvent.GetId();

                   if( id == addDielectricItem->GetId() )
                       addDielectric();
                   else if( id == removeDielectricItem->GetId() )
                       removeDielectric();
                   else if( id == addPairItem->GetId() )
                       addCopperPair();
                   else if( id == removePairItem->GetId() )
                       removeCopperPair();
               } );

    // The menu opens under its button
    const wxPoint spot =
            ScreenToClient( m_featuresButton->ClientToScreen( wxPoint( 0, m_featuresButton->GetSize().y ) ) );

    PopupMenu( &menu, spot );
}


void PANEL_LAYER_STACK_MANAGER::onApply( wxCommandEvent& )
{
    Apply();
}


STACKUP_STALENESS PANEL_LAYER_STACK_MANAGER::GetStaleness() const
{
    return StackupStaleness( m_stagedFrom, STACKUP_MODEL( *m_frame->GetBoard() ), IsModified() );
}


void PANEL_LAYER_STACK_MANAGER::Reload()
{
    m_model = STACKUP_MODEL( *m_frame->GetBoard() );
    m_stagedFrom = m_model;
    refreshStackup();
    refreshViaTypes();
}


void PANEL_LAYER_STACK_MANAGER::KeepEditsOverBoard()
{
    m_stagedFrom = STACKUP_MODEL( *m_frame->GetBoard() );
    refreshStackup();
}


void PANEL_LAYER_STACK_MANAGER::FocusTable()
{
    m_grid->SetFocus();
}


void PANEL_LAYER_STACK_MANAGER::addDielectric()
{
    const STACKUP_ROW* row = selectedRow();

    if( row && m_model.AddDielectricAfter( row->m_number ) )
    {
        refreshStackup();
    }
}


void PANEL_LAYER_STACK_MANAGER::removeDielectric()
{
    const STACKUP_ROW* row = selectedRow();

    if( row && m_model.RemoveDielectric( row->m_number ) )
    {
        refreshStackup();
    }
}


void PANEL_LAYER_STACK_MANAGER::addCopperPair()
{
    if( m_model.AddCopperPair() )
    {
        refreshStackup();
        refreshViaTypes();
    }
}


void PANEL_LAYER_STACK_MANAGER::removeCopperPair()
{
    const std::vector<PCB_LAYER_ID> layers = m_model.LayersOfLastCopperPair();

    if( layers.size() != 2 )
        return;

    wxString names;

    for( PCB_LAYER_ID layer : layers )
        names << ( names.IsEmpty() ? wxString() : wxString( wxT( ", " ) ) )
              << m_frame->GetBoard()->GetLayerName( layer );

    // The copper layer count goes in pairs, and the last pair is the one that can go
    if( !IsOK( this,
               wxString::Format( _PRODUCT( "{product} changes the copper layer count in pairs. Remove the inner copper "
                                           "layers %s and the dielectric layers next to them?" ),
                                 names ) ) )
    {
        return;
    }

    if( m_model.RemoveCopperPair() )
    {
        refreshStackup();
        refreshViaTypes();
    }
}


void PANEL_LAYER_STACK_MANAGER::modifyRow()
{
    const STACKUP_ROW* row = selectedRow();

    if( !row )
        return;

    DIALOG_STACKUP_ROW dialog( this, m_frame, m_model, *row );

    if( dialog.ShowModal() == wxID_OK )
    {
        refreshStackup();
    }
}


bool PANEL_LAYER_STACK_MANAGER::confirmLayerRemoval()
{
    BOARD*   board = m_frame->GetBoard();
    LSET     removed = board->GetEnabledLayers() & LSET::AllCuMask() & ~LSET::AllCuMask( m_model.CopperLayerCount() );
    wxString names;

    for( PCB_LAYER_ID layer : removed )
    {
        if( board->HasItemsOnLayer( layer ) )
            names << board->GetLayerName( layer ) << wxT( "\n" );
    }

    if( names.IsEmpty() )
        return true;

    return IsOK( this, wxString::Format( _( "Items have been found on removed layers:\n%s\nThis operation will "
                                            "delete all items from removed layers and cannot be undone. Continue?" ),
                                         names ) );
}


bool PANEL_LAYER_STACK_MANAGER::Apply()
{
    wxString message;

    if( !m_model.Validate( &message ) )
    {
        DisplayErrorMessage( this, message );
        return false;
    }

    BOARD* board = m_frame->GetBoard();
    bool   modified = false;

    if( m_model.CopperLayerCount() != board->GetCopperLayerCount() )
    {
        if( !confirmLayerRemoval() )
            return false;

        const bool removing = m_model.CopperLayerCount() < board->GetCopperLayerCount();

        modified |= SetBoardCopperLayerCount( board, m_model.CopperLayerCount() );

        // Undo state may have copies of pointers deleted above
        if( removing )
            m_frame->ClearUndoRedoList();
    }

    modified |= CommitStackupToBoard( board, m_model.Stackup() );

    if( modified )
    {
        // As Board Setup does after it writes
        m_frame->OnModify();
        m_frame->Kiway().CommonSettingsChanged( TEXTVARS_CHANGED );
        m_frame->RefreshProjectSettings();
    }

    // The staged copy now reads the board again: the names and the order are the board's
    m_model = STACKUP_MODEL( *board );
    m_stagedFrom = m_model;
    refreshStackup();
    refreshViaTypes();
    return true;
}
