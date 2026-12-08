/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2013 Jean-Pierre Charras, jp.charras at wanadoo.fr
 * Copyright (C) 2008 Wayne Stambaugh <stambaughw@gmail.com>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 * Copyright (C) 2019 CERN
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

#include <advanced_config.h>
#include <api/api_plugin_manager.h>
#include <dialogs/dialog_symbol_fields_table.h>
#include <sch_draw_panel.h>
#include <sch_edit_frame.h>
#include <variant_proxy_undo_item.h>
#include <kiface_base.h>
#include <bitmaps.h>
#include <eeschema_id.h>
#include <pgm_base.h>
#include <tool/action_menu.h>
#include <tool/tool_manager.h>
#include <settings/common_settings.h>
#include <tool/action_toolbar.h>
#include <tool/ui/toolbar_context_menu_registry.h>
#include <tool/ui/toolbar_group_collapse.h>
#include <widgets/wx_infobar.h>
#include <tools/sch_actions.h>
#include <tools/sch_selection_tool.h>
#include <widgets/hierarchy_pane.h>
#include <widgets/wx_aui_utils.h>
#include <widgets/sch_design_block_pane.h>
#include <widgets/sch_properties_panel.h>
#include <widgets/sch_search_pane.h>
#include <toolbars_sch_editor.h>
#include <wx/intl.h>
#include <wx/choice.h>
#include <wx/stattext.h>


ACTION_TOOLBAR_CONTROL SCH_ACTION_TOOLBAR_CONTROLS::currentVariant( "control.currentVariant",
                                                                    _( "Current variant" ),
                                                                    _( "Selects the current schematic variant" ),
                                                                    { FRAME_SCH } );


std::optional<TOOLBAR_CONFIGURATION> SCH_EDIT_TOOLBAR_SETTINGS::DefaultToolbarConfig( TOOLBAR_LOC aToolbar )
{
    TOOLBAR_CONFIGURATION config;

    // clang-format off
    switch( aToolbar )
    {
    case TOOLBAR_LOC::TOP_AUX:
        return std::nullopt;

    case TOOLBAR_LOC::LEFT:
        config.AppendAction( ACTIONS::toggleGrid )
              .WithContextMenu(
                      []( TOOL_MANAGER* aToolMgr )
                      {
                          SCH_SELECTION_TOOL* selTool = aToolMgr->GetTool<SCH_SELECTION_TOOL>();
                          auto               menu = std::make_unique<ACTION_MENU>( false, selTool );
                          menu->Add( ACTIONS::gridProperties );
                          return menu;
                      } )
              .AppendAction( ACTIONS::toggleGridOverrides )
              .AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Units" ) )
                            .AddAction( ACTIONS::inchesUnits )
                            .AddAction( ACTIONS::milsUnits )
                            .AddAction( ACTIONS::millimetersUnits ) )
              .AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Crosshair modes" ) )
                            .AddAction( ACTIONS::cursorSmallCrosshairs )
                            .AddAction( ACTIONS::cursorFullCrosshairs )
                            .AddAction( ACTIONS::cursor45Crosshairs ) );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::toggleHiddenPins );

        config.AppendSeparator()
              .AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Line modes" ) )
                            .AddAction( SCH_ACTIONS::lineModeFree )
                            .AddAction( SCH_ACTIONS::lineMode90 )
                            .AddAction( SCH_ACTIONS::lineMode45 ) );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::toggleAnnotateAuto );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::showHierarchy )
              .AppendAction( ACTIONS::showProperties );

        if( ADVANCED_CFG::GetCfg().m_DrawBoundingBoxes )
            config.AppendAction( ACTIONS::toggleBoundingBoxes );

        break;

    case TOOLBAR_LOC::RIGHT:
        // The selection filter, which KiCad has as a panel
        config.AppendAction( ACTIONS::showSelectionFilter );

        config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Move" ) )
                            .AddAction( SCH_ACTIONS::move )
                            .AddAction( SCH_ACTIONS::drag )
                            .AddAction( SCH_ACTIONS::rotateCW )
                            .AddAction( SCH_ACTIONS::rotateCCW )
                            .AddAction( SCH_ACTIONS::mirrorV )
                            .AddAction( SCH_ACTIONS::mirrorH ) );

        // The selection modes, and the net highlight tool, which stock keeps beside them
        config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Select" ) )
                            .AddAction( ACTIONS::selectSetRect )
                            .AddAction( ACTIONS::selectSetLasso )
                            .AddAction( SCH_ACTIONS::selectConnection )
                            .AddAction( SCH_ACTIONS::highlightNetTool ) );

        config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Align" ) )
                            .AddAction( SCH_ACTIONS::alignLeft )
                            .AddAction( SCH_ACTIONS::alignRight )
                            .AddAction( SCH_ACTIONS::alignCenterX )
                            .AddAction( SCH_ACTIONS::alignTop )
                            .AddAction( SCH_ACTIONS::alignBottom )
                            .AddAction( SCH_ACTIONS::alignCenterY )
                            .AddAction( SCH_ACTIONS::alignToGrid ) );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::placeSymbol );

        config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Nets" ) )
                            .AddAction( SCH_ACTIONS::drawWire )
                            .AddAction( SCH_ACTIONS::drawBus )
                            .AddAction( SCH_ACTIONS::placeBusWireEntry )
                            .AddAction( SCH_ACTIONS::placeLabel )
                            .AddAction( SCH_ACTIONS::placeJunction ) );

        config.AppendAction( SCH_ACTIONS::placePower );

        // Altium's harnesses have no counterpart in KiCad
        config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Sheet symbols" ) )
                            .AddAction( SCH_ACTIONS::drawSheet )
                            .AddAction( SCH_ACTIONS::placeSheetPin )
                            .AddAction( SCH_ACTIONS::syncAllSheetsPins ) );

        config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Connectors" ) )
                            .AddAction( SCH_ACTIONS::placeHierLabel )
                            .AddAction( SCH_ACTIONS::placeGlobalLabel ) );

        config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Directives" ) )
                            .AddAction( SCH_ACTIONS::placeClassLabel )
                            .AddAction( SCH_ACTIONS::placeNoConnect )
                            .AddAction( SCH_ACTIONS::drawRuleArea ) );

        config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Text objects" ) )
                            .AddAction( SCH_ACTIONS::placeSchematicText )
                            .AddAction( SCH_ACTIONS::drawTextBox )
                            .AddAction( SCH_ACTIONS::drawTable ) );

        config.AppendAction( SCH_ACTIONS::drawLines )
              .AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Arc" ) )
                            .AddAction( SCH_ACTIONS::drawArcCenter )
                            .AddAction( SCH_ACTIONS::drawArcStartEndMid )
                            .AddAction( SCH_ACTIONS::drawArcStartEndCenter )
                            .AddAction( SCH_ACTIONS::drawArcTangent )
                            .AddAction( SCH_ACTIONS::drawArcStartDirEnd )
                            .AddAction( SCH_ACTIONS::drawEllipseArc ) )
              .AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Circle" ) )
                            .AddAction( SCH_ACTIONS::drawCircle )
                            .AddAction( SCH_ACTIONS::drawEllipse ) )
              .AppendAction( SCH_ACTIONS::drawRectangle )
              .AppendAction( SCH_ACTIONS::drawPolygon )
              .AppendAction( SCH_ACTIONS::drawBezier )
              .AppendAction( SCH_ACTIONS::placeImage )
              .AppendAction( ACTIONS::deleteTool );

        // A group of one action would show a drop-down corner with nothing to drop down
        CollapseSmallToolbarGroups( config );

        break;

    case TOOLBAR_LOC::TOP_MAIN:
        if( Kiface().IsSingle() )   // not when under a project mgr
        {
            config.AppendAction( ACTIONS::doNew );
            config.AppendAction( ACTIONS::open );
        }

        config.AppendAction( ACTIONS::save );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::schematicSetup );

        config.AppendSeparator()
              .AppendAction( ACTIONS::pageSettings )
              .AppendAction( ACTIONS::print )
              .AppendAction( ACTIONS::plot );

        config.AppendSeparator()
              .AppendAction( ACTIONS::paste );

        config.AppendSeparator()
              .AppendAction( ACTIONS::undo )
              .AppendAction( ACTIONS::redo );

        config.AppendSeparator()
              .AppendAction( ACTIONS::find )
              .AppendAction( ACTIONS::findAndReplace );

        config.AppendSeparator()
              .AppendAction( ACTIONS::zoomRedraw )
              .AppendAction( ACTIONS::zoomInCenter )
              .AppendAction( ACTIONS::zoomOutCenter )
              .AppendAction( ACTIONS::zoomFitScreen )
              .AppendAction( ACTIONS::zoomFitObjects )
              .AppendAction( ACTIONS::zoomTool );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::navigateBack )
              .AppendAction( SCH_ACTIONS::navigateUp )
              .AppendAction( SCH_ACTIONS::navigateForward );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::rotateCCW )
              .AppendAction( SCH_ACTIONS::rotateCW )
              .AppendAction( SCH_ACTIONS::mirrorV )
              .AppendAction( SCH_ACTIONS::mirrorH )
              .AppendAction( ACTIONS::group )
              .AppendAction( ACTIONS::ungroup );

        config.AppendSeparator()
              .AppendAction( ACTIONS::showSymbolEditor )
              .AppendAction( ACTIONS::showSymbolBrowser )
              .AppendAction( ACTIONS::showFootprintEditor );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::annotate )
              .AppendAction( SCH_ACTIONS::runERC )
              .AppendAction( SCH_ACTIONS::showSimulator )
              .AppendAction( SCH_ACTIONS::assignFootprints )
              .AppendAction( SCH_ACTIONS::editSymbolFields )
              .AppendAction( SCH_ACTIONS::generateBOM );

        config.AppendSeparator()
              .AppendAction( SCH_ACTIONS::showPcbNew );

        config.AppendControl( SCH_ACTION_TOOLBAR_CONTROLS::currentVariant );

        // Insert all the IPC plugins here on the toolbar
        // TODO (ISM): Move this to individual actions for each script
        config.AppendControl( ACTION_TOOLBAR_CONTROLS::ipcScripting );

        config.AppendControl( ACTION_TOOLBAR_CONTROLS::overrideLocks );

        break;
    }

    // clang-format on
    return config;
}


void SCH_EDIT_FRAME::configureToolbars()
{
    SCH_BASE_FRAME::configureToolbars();

    // Variant selection drop down control on main tool bar.
    auto variantSelectionCtrlFactory =
            [this]( ACTION_TOOLBAR* aToolbar )
            {
                std::optional<wxString> currentVariantName = Schematic().GetCurrentVariant();
                wxString tmp = currentVariantName ? *currentVariantName : GetDefaultVariantName();

                m_currentVariantCtrl = new wxChoice( aToolbar, ID_TOOLBAR_SCH_SELECT_VARAIANT, wxDefaultPosition,
                                                     wxDefaultSize, Schematic().GetVariantNamesForUI(), 0,
                                                     wxDefaultValidator, tmp );

                m_currentVariantCtrl->SetToolTip( _( "Select the current variant to display and edit." ) );
                aToolbar->Add( m_currentVariantCtrl );
                SyncVariantUI();
            };

    RegisterCustomToolbarControlFactory( SCH_ACTION_TOOLBAR_CONTROLS::currentVariant, variantSelectionCtrlFactory );

    // IPC/Scripting plugin control
    // TODO (ISM): Clean this up to make IPC actions just normal tool actions to get rid of this entire
    // control
    auto pluginControlFactory =
            [this]( ACTION_TOOLBAR* aToolbar )
            {

                bool haveApiPlugins = Pgm().GetCommonSettings()->m_Api.enable_server
                                        && !Pgm().GetPluginManager().GetActionsForScope( PluginActionScope() ).empty();

                if( haveApiPlugins )
                {
                    aToolbar->AddScaledSeparator( aToolbar->GetParent() );
                    AddApiPluginTools( aToolbar );
                }
            };

    RegisterCustomToolbarControlFactory( ACTION_TOOLBAR_CONTROLS::ipcScripting, pluginControlFactory );
}


void SCH_EDIT_FRAME::ClearToolbarControl( int aId )
{
    SCH_BASE_FRAME::ClearToolbarControl( aId );

    switch( aId )
    {
    case ID_TOOLBAR_SCH_SELECT_VARAIANT: m_currentVariantCtrl = nullptr; break;
    }
}


void SCH_EDIT_FRAME::SyncVariantUI()
{
    if( m_currentVariantCtrl )
    {
        // Add all variant names, a separator, and "Add New Variant..." at the end
        wxArrayString contents = Schematic().GetVariantNamesForUI();
        contents.Add( wxS( "---" ) );
        contents.Add( _( "Add New Design Variant..." ) );

        m_currentVariantCtrl->Set( contents );
        selectCurrentVariant();
    }

    if( m_symbolFieldsTableDialog )
        m_symbolFieldsTableDialog->ReloadVariants();
}


void SCH_EDIT_FRAME::selectCurrentVariant()
{
    // Variant names are case sensitive, but the choice's own string lookup is not.  The schematic
    // falls back to the default for a name it does not have.
    int selection = m_currentVariantCtrl->FindString( Schematic().GetCurrentVariant(), true );
    m_currentVariantCtrl->SetSelection( selection == wxNOT_FOUND ? 0 : selection );
}


void SCH_EDIT_FRAME::onVariantSelected( wxCommandEvent& aEvent )
{
    if( aEvent.GetId() != ID_TOOLBAR_SCH_SELECT_VARAIANT )
        return;

    wxCHECK( m_currentVariantCtrl, /* void */ );

    int selection = m_currentVariantCtrl->GetSelection();
    int count = m_currentVariantCtrl->GetCount();

    if( selection == wxNOT_FOUND || count == 0 )
        return;

    // "Add New Variant..." is always the last item, separator is second-to-last
    if( selection == count - 1 )
    {
        // Restore previous selection before showing dialog
        int previousSelection = m_currentVariantCtrl->FindString(
                Schematic().GetCurrentVariant().IsEmpty() ? GetDefaultVariantName()
                                                          : Schematic().GetCurrentVariant() );

        if( previousSelection != wxNOT_FOUND )
            m_currentVariantCtrl->SetSelection( previousSelection );

        ShowAddVariantDialog();
        return;
    }

    // Separator line - ignore selection
    if( selection == count - 2 )
    {
        int previousSelection = m_currentVariantCtrl->FindString(
                Schematic().GetCurrentVariant().IsEmpty() ? GetDefaultVariantName()
                                                          : Schematic().GetCurrentVariant() );

        if( previousSelection != wxNOT_FOUND )
            m_currentVariantCtrl->SetSelection( previousSelection );

        return;
    }

    wxString selectedString = m_currentVariantCtrl->GetString( selection );
    wxString selectedVariant;

    if( selectedString != GetDefaultVariantName() )
        selectedVariant = selectedString;

    SetCurrentVariant( selectedVariant );

    // Refresh message panel for current selection
    SCH_SELECTION_TOOL* selTool = m_toolManager->GetTool<SCH_SELECTION_TOOL>();

    if( selTool )
    {
        SCH_SELECTION& sub_sel = selTool->GetSelection();

        if( sub_sel.GetSize() == 1 )
            SetMsgPanel( static_cast<EDA_ITEM*>( sub_sel.Front() ) );
    }
}


bool SCH_EDIT_FRAME::ShowAddVariantDialog( wxWindow* aParent )
{
    if( !aParent )
        aParent = this;

    // Create a dialog with both name and description fields
    wxDialog dlg( aParent, wxID_ANY, _( "New Design Variant" ), wxDefaultPosition, wxDefaultSize,
                  wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER );

    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    // Name field
    wxStaticText* nameLabel = new wxStaticText( &dlg, wxID_ANY, _( "Variant name:" ) );
    mainSizer->Add( nameLabel, 0, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, 10 );

    mainSizer->AddSpacer( 3 );

    wxTextCtrl* nameCtrl = new wxTextCtrl( &dlg, wxID_ANY );
    mainSizer->Add( nameCtrl, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 10 );

    // Description field
    wxStaticText* descLabel = new wxStaticText( &dlg, wxID_ANY, _( "Description (optional):" ) );
    mainSizer->Add( descLabel, 0, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, 10 );

    mainSizer->AddSpacer( 3 );

    wxTextCtrl* descCtrl = new wxTextCtrl( &dlg, wxID_ANY, wxEmptyString, wxDefaultPosition,
                                           wxSize( 300, 60 ), wxTE_MULTILINE );
    mainSizer->Add( descCtrl, 1, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 10 );

    // Buttons
    wxStdDialogButtonSizer* btnSizer = new wxStdDialogButtonSizer();
    btnSizer->AddButton( new wxButton( &dlg, wxID_OK ) );
    btnSizer->AddButton( new wxButton( &dlg, wxID_CANCEL ) );
    btnSizer->Realize();
    mainSizer->Add( btnSizer, 0, wxALL | wxALIGN_RIGHT, 5 );

    dlg.SetSizer( mainSizer );
    dlg.Fit();
    dlg.Centre();
    nameLabel->SetFocus();

    if( dlg.ShowModal() == wxID_CANCEL )
        return false;

    wxString variantName = nameCtrl->GetValue().Trim().Trim( false );
    wxString variantDesc = descCtrl->GetValue().Trim().Trim( false );

    if( !ValidateNewVariantName( variantName, wxEmptyString ) )
        return false;

    // Add variant to the schematic

    VARIANT_PROXY_UNDO_ITEM* undoItem = new VARIANT_PROXY_UNDO_ITEM( &Schematic() );

    Schematic().AddVariant( variantName );

    if( !variantDesc.IsEmpty() )
        Schematic().SetVariantDescription( variantName, variantDesc );

    PICKED_ITEMS_LIST undoCmd;
    undoCmd.PushItem( ITEM_PICKER( GetScreen(), undoItem, UNDO_REDO::VARIANTS ) );
    undoCmd.SetDescription( _( "Add Variant" ) );
    SaveCopyInUndoList( undoCmd, UNDO_REDO::VARIANTS, false /* append */ );

    // Update the variant selector and select the new variant
    SyncVariantUI();
    SetCurrentVariant( variantName );
    OnModify();
    return true;
}


void SCH_EDIT_FRAME::SetCurrentVariant( const wxString& aVariantName )
{
    Schematic().SetCurrentVariant( aVariantName );

    if( m_currentVariantCtrl )
        selectCurrentVariant();

    if( m_symbolFieldsTableDialog )
        m_symbolFieldsTableDialog->FollowCurrentVariant();

    UpdateProperties();
    HardRedraw();
}
