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


#include "dialog_pcb_rules.h"
#include "dialog_rule_priorities.h"
#include "dialog_rule_wizard.h"
#include "dialog_rule_text.h"

#include <tool/tool_manager.h>
#include <tools/drc_tool.h>
#include <algorithm>
#include <optional>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/grid.h>
#include <wx/panel.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/splitter.h>
#include <wx/srchctrl.h>
#include <wx/stattext.h>
#include <wx/treectrl.h>

#include <base_units.h>
#include <board.h>
#include <board_design_settings.h>
#include <confirm.h>
#include <drc/drc_engine.h>
#include <drc/rule_editor/drc_polygon_connect.h>
#include <drc/rule_editor/drc_re_custom_rule_constraint_data.h>
#include <drc/drc_violation_index.h>
#include <drc/rule_editor/drc_re_numeric_input_constraint_data.h>
#include <drc/rule_editor/drc_rule_texts.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_editor_utils.h>
#include <drc/rule_editor/drc_rule_wizard.h>
#include <eda_units.h>
#include <ki_exception.h>
#include <pcb_edit_frame.h>
#include <widgets/paged_dialog.h>
#include <widgets/wx_grid.h>

#include <dialog_import_settings.h>
#include <jobs/scratch_doc.h>
#include <pcb_io/pcb_io.h>
#include <pcb_io/pcb_io_mgr.h>
#include <project.h>
#include <project/project_file.h>
#include <settings/settings_manager.h>
#include <widgets/wx_progress_reporters.h>

#include "panel_setup_constraints.h"
#include "panel_setup_mask_and_paste.h"
#include "panel_setup_teardrops.h"
#include "panel_setup_tracks_and_vias.h"
#include "panel_setup_tuning_patterns.h"

#include "panel_rule_page.h"

namespace
{
enum GRID_COLUMN
{
    COLUMN_NAME = 0,
    COLUMN_PRIORITY,
    COLUMN_ENABLED,
    COLUMN_TYPE,
    COLUMN_CATEGORY,
    COLUMN_SCOPE,
    COLUMN_ATTRIBUTES,
    COLUMN_COUNT
};
} // namespace


/// A tree node's identity, held by the tree item
class DIALOG_PCB_RULES::TREE_NODE : public wxTreeItemData
{
public:
    explicit TREE_NODE( const NODE_KEY& aKey ) :
            m_key( aKey )
    {
    }

    NODE_KEY m_key;
};


bool DIALOG_PCB_RULES::NODE_KEY::operator==( const NODE_KEY& aOther ) const
{
    if( m_type != aOther.m_type )
        return false;

    switch( m_type )
    {
    case NODE_TYPE::ROOT: return true;
    case NODE_TYPE::SETTINGS_GROUP: return true;
    case NODE_TYPE::SETTINGS: return m_settings == aOther.m_settings;
    case NODE_TYPE::CATEGORY: return m_category == aOther.m_category;
    case NODE_TYPE::KIND: return m_kind == aOther.m_kind;
    case NODE_TYPE::RULE:
        return m_kind == aOther.m_kind && m_ruleName == aOther.m_ruleName && m_source == aOther.m_source;
    }

    return false;
}


wxString DIALOG_PCB_RULES::TitleFor( EDA_UNITS aUnits )
{
    wxString unit;

    switch( aUnits )
    {
    case EDA_UNITS::MILS: unit = wxS( "mil" ); break;
    case EDA_UNITS::INCH: unit = wxS( "in" ); break;
    default: unit = wxS( "mm" ); break;
    }

    return wxString::Format( _( "PCB Rules and Constraints Editor [%s]" ), unit );
}


wxString DIALOG_PCB_RULES::SettingsGroupTitle()
{
    return _( "Defaults and Limits" );
}


wxString DIALOG_PCB_RULES::SettingsPageTitle( SETTINGS_PAGE aPage )
{
    for( const auto& [page, title] : SettingsPages() )
    {
        if( page == aPage )
            return title;
    }

    return wxEmptyString;
}


std::vector<std::pair<DIALOG_PCB_RULES::SETTINGS_PAGE, wxString>> DIALOG_PCB_RULES::SettingsPages()
{
    return { { SETTINGS_PAGE::BOARD_MINIMUMS, _( "Board Minimums" ) },
             { SETTINGS_PAGE::MASK_AND_PASTE, _( "Solder Mask/Paste" ) },
             { SETTINGS_PAGE::PREDEFINED_SIZES, _( "Pre-defined Sizes" ) },
             { SETTINGS_PAGE::TEARDROPS, _( "Teardrops" ) },
             { SETTINGS_PAGE::TUNING_PATTERNS, _( "Length-tuning Patterns" ) } };
}


DIALOG_PCB_RULES::DIALOG_PCB_RULES( PCB_EDIT_FRAME* aParentFrame, wxWindow* aParentWindow ) :
        DIALOG_SHIM( aParentWindow ? aParentWindow : static_cast<wxWindow*>( aParentFrame ), wxID_ANY,
                     TitleFor( aParentFrame->GetUserUnits() ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER, wxT( "DIALOG_PCB_RULES" ) ),
        m_frame( aParentFrame ),
        m_page( nullptr ),
        m_rightSizer( nullptr ),
        m_tableButtons( nullptr ),
        m_settingsHost( nullptr ),
        m_settingsSizer( nullptr ),
        m_settingsChanged( false ),
        m_loadingSettings( false ),
        m_isRebuilding( false )
{
    m_stagedSettings = std::make_unique<BOARD_DESIGN_SETTINGS>( m_frame->GetBoard()->GetDesignSettings() );
    m_originalSettings = std::make_unique<BOARD_DESIGN_SETTINGS>( m_frame->GetBoard()->GetDesignSettings() );

    m_document = std::make_unique<DRC_RULE_DOCUMENT>( m_frame->GetBoard() );
    m_document->Load();
    m_view = std::make_unique<DRC_RULE_VIEW>( m_frame->GetBoard(), m_document.get() );
    m_view->SetUnits( m_frame->GetUserUnits() );

    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    wxSplitterWindow* splitter =
            new wxSplitterWindow( this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE | wxSP_3DSASH );
    splitter->SetMinimumPaneSize( 180 );

    // Left: the search box and the tree
    wxPanel*    leftPanel = new wxPanel( splitter );
    wxBoxSizer* leftSizer = new wxBoxSizer( wxVERTICAL );

    m_search = new wxSearchCtrl( leftPanel, wxID_ANY );
    m_search->SetDescriptiveText( _( "Search" ) );
    m_search->SetToolTip( _( "Show the rules and kinds whose names contain this text" ) );
    m_tree = new wxTreeCtrl( leftPanel, wxID_ANY, wxDefaultPosition, wxSize( 200, 260 ),
                             wxTR_HAS_BUTTONS | wxTR_SINGLE | wxTR_LINES_AT_ROOT );
    m_tree->SetMinSize( wxSize( 200, 260 ) );
    leftSizer->Add( m_search, 0, wxEXPAND | wxBOTTOM, 4 );
    leftSizer->Add( m_tree, 1, wxEXPAND );
    leftPanel->SetSizer( leftSizer );

    // Right: the table, its buttons, and the place for a rule's page
    wxPanel*    rightPanel = new wxPanel( splitter );
    wxBoxSizer* rightSizer = new wxBoxSizer( wxVERTICAL );

    m_grid = new WX_GRID( rightPanel, wxID_ANY );
    m_grid->CreateGrid( 0, COLUMN_COUNT );
    m_grid->EnableEditing( true );
    m_grid->EnableDragGridSize( false );
    m_grid->DisableDragRowSize();
    m_grid->SetRowLabelSize( 0 );
    m_grid->SetSelectionMode( wxGrid::wxGridSelectRows );
    m_grid->SetColLabelValue( COLUMN_NAME, _( "Name" ) );
    m_grid->SetColLabelValue( COLUMN_PRIORITY, _( "Priority" ) );
    m_grid->SetColLabelValue( COLUMN_ENABLED, _( "Enabled" ) );
    m_grid->SetColLabelValue( COLUMN_TYPE, _( "Type" ) );
    m_grid->SetColLabelValue( COLUMN_CATEGORY, _( "Category" ) );
    m_grid->SetColLabelValue( COLUMN_SCOPE, _( "Scope" ) );
    m_grid->SetColLabelValue( COLUMN_ATTRIBUTES, _( "Attributes" ) );
    m_grid->SetColSize( COLUMN_NAME, 220 );
    m_grid->SetColSize( COLUMN_PRIORITY, 60 );
    m_grid->SetColSize( COLUMN_ENABLED, 60 );
    m_grid->SetColSize( COLUMN_TYPE, 190 );
    m_grid->SetColSize( COLUMN_CATEGORY, 100 );
    m_grid->SetColSize( COLUMN_SCOPE, 210 );
    m_grid->SetColSize( COLUMN_ATTRIBUTES, 180 );
    m_grid->SetColLabelAlignment( wxALIGN_LEFT, wxALIGN_CENTER );
    m_grid->SetupColumnAutosizer( COLUMN_ATTRIBUTES );

    // The table scrolls: its size must not follow its rows, or the dialog grows past the screen
    m_grid->SetMinSize( wxSize( 480, 260 ) );
    m_grid->SetMaxSize( wxSize( -1, -1 ) );

    m_message = new wxStaticText( rightPanel, wxID_ANY, wxEmptyString );

    wxBoxSizer* tableButtons = new wxBoxSizer( wxHORIZONTAL );

    m_newButton = new wxButton( rightPanel, wxID_ANY, _( "New Rule" ) );
    m_newButton->SetToolTip( _( "Add a rule of the selected kind, at priority 1" ) );
    m_deleteButton = new wxButton( rightPanel, wxID_ANY, _( "Delete Rule(s)..." ) );
    m_duplicateButton = new wxButton( rightPanel, wxID_ANY, _( "Duplicate Rule" ) );
    m_reportButton = new wxButton( rightPanel, wxID_ANY, _( "Report..." ) );
    m_reportButton->SetToolTip( _( "The table as text, to copy or save" ) );

    tableButtons->Add( m_newButton, 0, wxRIGHT, 6 );
    tableButtons->Add( m_deleteButton, 0, wxRIGHT, 6 );
    tableButtons->Add( m_duplicateButton, 0, wxRIGHT, 6 );
    tableButtons->Add( m_reportButton, 0, wxRIGHT, 6 );

    // Where a rule's page goes (the scope panes and the constraint form)
    m_pageHost = new wxPanel( rightPanel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_THEME );
    m_pageSizer = new wxBoxSizer( wxVERTICAL );
    m_pageHost->SetSizer( m_pageSizer );
    m_pageHost->SetMinSize( wxSize( -1, 380 ) );
    m_pageHost->Hide();

    // Where a page of limits and defaults goes: it takes the place of the table and the rule's page
    m_settingsHost = new wxPanel( rightPanel, wxID_ANY );
    m_settingsSizer = new wxBoxSizer( wxVERTICAL );
    m_settingsHost->SetSizer( m_settingsSizer );
    m_settingsHost->Hide();

    m_rightSizer = rightSizer;
    m_tableButtons = tableButtons;

    rightSizer->Add( m_grid, 1, wxEXPAND );
    rightSizer->Add( m_message, 0, wxEXPAND | wxTOP, 4 );
    rightSizer->Add( tableButtons, 0, wxTOP, 6 );
    rightSizer->Add( m_pageHost, 3, wxEXPAND | wxTOP, 8 );
    rightSizer->Add( m_settingsHost, 1, wxEXPAND );
    rightPanel->SetSizer( rightSizer );

    splitter->SplitVertically( leftPanel, rightPanel, 240 );
    splitter->SetMinSize( wxSize( 720, 420 ) );
    mainSizer->Add( splitter, 1, wxEXPAND | wxALL, 8 );

    // Bottom: the editor's own buttons, and OK, Cancel and Apply
    wxBoxSizer* bottom = new wxBoxSizer( wxHORIZONTAL );

    m_rulesTextButton = new wxButton( this, wxID_ANY, _( "Rules Text..." ) );
    m_wizardButton = new wxButton( this, wxID_ANY, _( "Rule Wizard..." ) );
    m_prioritiesButton = new wxButton( this, wxID_ANY, _( "Priorities..." ) );
    m_importButton = new wxButton( this, wxID_ANY, _( "Import..." ) );

    for( wxButton* button : { m_rulesTextButton, m_wizardButton, m_prioritiesButton, m_importButton } )
    {
        button->SetToolTip( _( "Not available yet" ) );
        button->Enable( false );
        bottom->Add( button, 0, wxRIGHT, 6 );
    }

    m_rulesTextButton->SetToolTip( _( "The whole rule document as text, to edit" ) );
    m_rulesTextButton->Enable( true );
    m_rulesTextButton->Bind( wxEVT_BUTTON,
                             [this]( wxCommandEvent& )
                             {
                                 onRulesText();
                             } );
    m_importButton->SetToolTip( _( "Take the rules, limits, defaults and severities of another board" ) );
    m_importButton->Enable( true );
    m_importButton->Bind( wxEVT_BUTTON,
                          [this]( wxCommandEvent& )
                          {
                              onImportSettings();
                          } );
    m_reportButton->Bind( wxEVT_BUTTON,
                          [this]( wxCommandEvent& )
                          {
                              onReport();
                          } );

    m_prioritiesButton->SetToolTip( _( "Change the order the rules of a kind are read in" ) );
    m_prioritiesButton->Enable( true );
    m_prioritiesButton->Bind( wxEVT_BUTTON,
                              [this]( wxCommandEvent& )
                              {
                                  NODE_KEY         key = selectedKey();
                                  DRC_RULE_KIND_ID kind =
                                          ( key.m_type == NODE_TYPE::KIND || key.m_type == NODE_TYPE::RULE )
                                                  ? key.m_kind
                                                  : DRC_RULE_KIND_ID::CLEARANCE;

                                  DIALOG_RULE_PRIORITIES dialog( this, m_document.get(), m_view.get(), kind );
                                  dialog.ShowModal();
                                  documentChanged( selectedKey() );
                              } );

    m_wizardButton->SetToolTip( _( "Add a rule step by step: its type, its scope and its priority" ) );
    m_wizardButton->Enable( true );
    m_wizardButton->Bind( wxEVT_BUTTON,
                          [this]( wxCommandEvent& )
                          {
                              if( !commitPage() )
                                  return;

                              NODE_KEY         key = selectedKey();
                              DRC_RULE_KIND_ID kind = ( key.m_type == NODE_TYPE::KIND || key.m_type == NODE_TYPE::RULE )
                                                              ? key.m_kind
                                                              : DRC_RULE_KIND_ID::CLEARANCE;

                              DIALOG_RULE_WIZARD wizard( this, m_frame->GetBoard(), m_document.get(), m_view.get(),
                                                         kind, true );

                              if( wizard.Run() )
                                  AddRuleFromWizard( wizard.GetRule() );
                          } );

    bottom->AddStretchSpacer( 1 );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();

    buttons->AddButton( new wxButton( this, wxID_OK ) );
    buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
    buttons->AddButton( new wxButton( this, wxID_APPLY ) );
    buttons->Realize();
    bottom->Add( buttons, 0, wxALIGN_CENTER_VERTICAL );
    mainSizer->Add( bottom, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    SetSizer( mainSizer );
    SetupStandardButtons();

    // A search is for this visit: the dialog does not keep it, or the tree would open filtered
    OptOut( m_search );
    finishDialogSettings();

    // finishDialogSettings() fits the dialog to its smallest size: this one needs room for the seven columns
    SetMinSize( wxSize( 900, 560 ) );
    SetSize( wxSize( 1320, 940 ) );
    Centre();

    m_search->Bind( wxEVT_TEXT, &DIALOG_PCB_RULES::onSearch, this );
    m_tree->Bind( wxEVT_TREE_SEL_CHANGED, &DIALOG_PCB_RULES::onTreeSelection, this );
    m_tree->Bind( wxEVT_TREE_SEL_CHANGING, &DIALOG_PCB_RULES::onTreeSelecting, this );
    m_grid->Bind( wxEVT_GRID_CELL_LEFT_DCLICK, &DIALOG_PCB_RULES::onCellDoubleClick, this );
    m_grid->Bind( wxEVT_GRID_CELL_LEFT_CLICK, &DIALOG_PCB_RULES::onCellLeftClick, this );
    m_grid->Bind( wxEVT_GRID_CELL_CHANGED, &DIALOG_PCB_RULES::onCellChanged, this );
    m_grid->Bind( wxEVT_KEY_DOWN, &DIALOG_PCB_RULES::onKeyDown, this );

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
    m_newButton->Bind( wxEVT_BUTTON, &DIALOG_PCB_RULES::onNewRule, this );
    m_deleteButton->Bind( wxEVT_BUTTON, &DIALOG_PCB_RULES::onDeleteRules, this );
    m_duplicateButton->Bind( wxEVT_BUTTON, &DIALOG_PCB_RULES::onDuplicateRule, this );

    // Cancel with unsaved changes asks first. Bound on the button so it runs before the dialog's own handling.
    if( wxWindow* cancel = FindWindow( wxID_CANCEL ) )
        cancel->Bind( wxEVT_BUTTON, &DIALOG_PCB_RULES::onCancel, this );

    Bind( wxEVT_CLOSE_WINDOW, &DIALOG_PCB_RULES::onClose, this );

    rebuildTree();

    // The tree, not the search box, takes the first key
    CallAfter(
            [this]()
            {
                m_tree->SetFocus();
            } );
}


DIALOG_PCB_RULES::~DIALOG_PCB_RULES() = default;


bool DIALOG_PCB_RULES::ShowRule( const DRC_RULE_REFERENCE& aReference )
{
    const int row = DRC_VIOLATION_INDEX::ResolveRuleRow( aReference.m_identity, aReference.m_kind, *m_view );

    if( row < 0 )
        return false;

    const DRC_RULE_ROW& rule = m_view->Rows()[row];
    NODE_KEY            key;

    key.m_type = NODE_TYPE::RULE;
    key.m_kind = rule.m_kind;
    key.m_ruleName = rule.m_name;
    key.m_source = rule.m_source;

    // A search left in the box could hide the rule's node
    if( !m_search->GetValue().IsEmpty() )
        m_search->ChangeValue( wxEmptyString );

    rebuildTree( key );
    return true;
}


bool DIALOG_PCB_RULES::ShowKind( DRC_RULE_KIND_ID aKind )
{
    // What was typed on a page of settings reaches the board first, which the rules' own rows read
    if( !commitPage() )
        return false;

    NODE_KEY key;

    key.m_type = NODE_TYPE::KIND;
    key.m_kind = aKind;

    // A search left in the box could hide the kind's node
    if( !m_search->GetValue().IsEmpty() )
        m_search->ChangeValue( wxEmptyString );

    rebuildTree( key );
    return selectedKey() == key;
}


bool DIALOG_PCB_RULES::ShowDocumentRule( int aDocumentIndex )
{
    for( const DRC_RULE_ROW& row : m_view->Rows() )
    {
        if( row.m_source != DRC_RULE_ROW_SOURCE::DOCUMENT_RULE || row.m_documentIndex != aDocumentIndex )
            continue;

        if( !commitPage() )
            return false;

        NODE_KEY key;

        key.m_type = NODE_TYPE::RULE;
        key.m_kind = row.m_kind;
        key.m_ruleName = row.m_name;
        key.m_source = row.m_source;

        if( !m_search->GetValue().IsEmpty() )
            m_search->ChangeValue( wxEmptyString );

        rebuildTree( key );
        return selectedKey() == key;
    }

    return false;
}


bool DIALOG_PCB_RULES::ShowNetClassValue( DRC_RULE_KIND_ID aKind, const wxString& aNetClass )
{
    DRC_RULE_REFERENCE reference;

    reference.m_identity = { DRC_RULE_IDENTITY::KIND::NET_CLASS, aNetClass };
    reference.m_kind = aKind;

    if( DRC_VIOLATION_INDEX::ResolveRuleRow( reference.m_identity, reference.m_kind, *m_view ) < 0 )
        return ShowKind( aKind );

    if( !commitPage() )
        return false;

    return ShowRule( reference );
}


void DIALOG_PCB_RULES::setMessage( const wxString& aMessage )
{
    m_message->SetLabel( aMessage );
}


bool DIALOG_PCB_RULES::kindMatches( const DRC_RULE_KIND& aKind, const wxString& aFilter ) const
{
    return aFilter.IsEmpty() || aKind.GetName().Lower().Contains( aFilter );
}


void DIALOG_PCB_RULES::addKindNode( const wxTreeItemId& aParent, const DRC_RULE_KIND& aKind, const wxString& aFilter )
{
    bool             kindNameMatches = kindMatches( aKind, aFilter );
    std::vector<int> rows = m_view->RowsOfKind( aKind.m_id );
    std::vector<int> shown;

    for( int row : rows )
    {
        if( kindNameMatches || m_view->Rows()[row].m_name.Lower().Contains( aFilter ) )
            shown.push_back( row );
    }

    if( !kindNameMatches && shown.empty() )
        return;

    NODE_KEY kindKey;

    kindKey.m_type = NODE_TYPE::KIND;
    kindKey.m_kind = aKind.m_id;

    wxTreeItemId kindItem = m_tree->AppendItem( aParent, aKind.GetName(), -1, -1, new TREE_NODE( kindKey ) );

    for( int row : shown )
    {
        const DRC_RULE_ROW& rule = m_view->Rows()[row];
        NODE_KEY            ruleKey;

        ruleKey.m_type = NODE_TYPE::RULE;
        ruleKey.m_kind = aKind.m_id;
        ruleKey.m_ruleName = rule.m_name;
        ruleKey.m_source = rule.m_source;

        m_tree->AppendItem( kindItem, rule.m_name, -1, -1, new TREE_NODE( ruleKey ) );
    }

    if( !aFilter.IsEmpty() )
        m_tree->Expand( kindItem );
}


void DIALOG_PCB_RULES::rebuildTree( const std::optional<NODE_KEY>& aSelect )
{
    NODE_KEY previous = aSelect ? *aSelect : selectedKey();
    wxString filter = m_search->GetValue().Lower();

    // What was open stays open
    std::vector<NODE_KEY> expanded;

    if( wxTreeItemId oldRoot = m_tree->GetRootItem(); oldRoot.IsOk() )
        collectExpanded( oldRoot, expanded );

    m_isRebuilding = true;
    m_tree->Freeze();
    m_tree->DeleteAllItems();

    NODE_KEY     rootKey;
    wxTreeItemId root = m_tree->AddRoot( _( "Design Rules" ), -1, -1, new TREE_NODE( rootKey ) );

    for( DRC_RULE_CATEGORY category :
         { DRC_RULE_CATEGORY::ELECTRICAL, DRC_RULE_CATEGORY::ROUTING, DRC_RULE_CATEGORY::MASK, DRC_RULE_CATEGORY::PLANE,
           DRC_RULE_CATEGORY::MANUFACTURING, DRC_RULE_CATEGORY::HIGH_SPEED, DRC_RULE_CATEGORY::PLACEMENT,
           DRC_RULE_CATEGORY::CUSTOM } )
    {
        std::vector<const DRC_RULE_KIND*> kinds = DRC_RULE_KINDS::InCategory( category );

        if( kinds.empty() )
            continue;

        NODE_KEY categoryKey;

        categoryKey.m_type = NODE_TYPE::CATEGORY;
        categoryKey.m_category = category;

        wxTreeItemId categoryItem = m_tree->AppendItem( root, DRC_RULE_KINDS::CategoryName( category ), -1, -1,
                                                        new TREE_NODE( categoryKey ) );

        for( const DRC_RULE_KIND* kind : kinds )
            addKindNode( categoryItem, *kind, filter );

        if( !m_tree->ItemHasChildren( categoryItem ) )
            m_tree->Delete( categoryItem );
        else if( !filter.IsEmpty() )
            m_tree->Expand( categoryItem );
    }

    // The limits and defaults the rules are read against: pages, not rules, so a search matches their titles
    {
        NODE_KEY groupKey;

        groupKey.m_type = NODE_TYPE::SETTINGS_GROUP;

        wxTreeItemId groupItem = m_tree->AppendItem( root, SettingsGroupTitle(), -1, -1, new TREE_NODE( groupKey ) );

        for( const auto& [page, title] : SettingsPages() )
        {
            if( !filter.IsEmpty() && !title.Lower().Contains( filter )
                && !SettingsGroupTitle().Lower().Contains( filter ) )
                continue;

            NODE_KEY pageKey;

            pageKey.m_type = NODE_TYPE::SETTINGS;
            pageKey.m_settings = page;

            m_tree->AppendItem( groupItem, title, -1, -1, new TREE_NODE( pageKey ) );
        }

        if( !m_tree->ItemHasChildren( groupItem ) )
            m_tree->Delete( groupItem );
        else if( !filter.IsEmpty() )
            m_tree->Expand( groupItem );
    }

    m_tree->Expand( root );

    for( const NODE_KEY& key : expanded )
    {
        wxTreeItemId item;

        if( findNode( root, key, item ) )
            m_tree->Expand( item );
    }

    m_tree->Thaw();
    m_isRebuilding = false;

    selectNode( previous );
}


void DIALOG_PCB_RULES::collectExpanded( const wxTreeItemId& aItem, std::vector<NODE_KEY>& aKeys ) const
{
    if( m_tree->IsExpanded( aItem ) )
    {
        if( auto* node = dynamic_cast<TREE_NODE*>( m_tree->GetItemData( aItem ) ) )
            aKeys.push_back( node->m_key );
    }

    wxTreeItemIdValue cookie;

    for( wxTreeItemId child = m_tree->GetFirstChild( aItem, cookie ); child.IsOk();
         child = m_tree->GetNextChild( aItem, cookie ) )
    {
        collectExpanded( child, aKeys );
    }
}


bool DIALOG_PCB_RULES::findNode( const wxTreeItemId& aFrom, const NODE_KEY& aKey, wxTreeItemId& aFound ) const
{
    if( !aFrom.IsOk() )
        return false;

    if( auto* node = dynamic_cast<TREE_NODE*>( m_tree->GetItemData( aFrom ) ); node && node->m_key == aKey )
    {
        aFound = aFrom;
        return true;
    }

    wxTreeItemIdValue cookie;

    for( wxTreeItemId child = m_tree->GetFirstChild( aFrom, cookie ); child.IsOk();
         child = m_tree->GetNextChild( aFrom, cookie ) )
    {
        if( findNode( child, aKey, aFound ) )
            return true;
    }

    return false;
}


void DIALOG_PCB_RULES::selectNode( const NODE_KEY& aKey )
{
    wxTreeItemId found;

    if( !findNode( m_tree->GetRootItem(), aKey, found ) )
    {
        // A kind or a category the filter hid, or a rule that is gone: fall back to what holds it
        NODE_KEY fallback = aKey;

        if( aKey.m_type == NODE_TYPE::RULE )
            fallback.m_type = NODE_TYPE::KIND;
        else if( aKey.m_type == NODE_TYPE::KIND || aKey.m_type == NODE_TYPE::CATEGORY
                 || aKey.m_type == NODE_TYPE::SETTINGS || aKey.m_type == NODE_TYPE::SETTINGS_GROUP )
            fallback = NODE_KEY();

        if( !( fallback == aKey ) && findNode( m_tree->GetRootItem(), fallback, found ) )
            ;
        else if( !findNode( m_tree->GetRootItem(), NODE_KEY(), found ) )
            return;
    }

    for( wxTreeItemId parent = m_tree->GetItemParent( found ); parent.IsOk(); parent = m_tree->GetItemParent( parent ) )
        m_tree->Expand( parent );

    if( m_tree->GetSelection() == found )
        fillTable();
    else
        m_tree->SelectItem( found );
}


DIALOG_PCB_RULES::NODE_KEY DIALOG_PCB_RULES::selectedKey() const
{
    wxTreeItemId selected = m_tree->GetSelection();

    if( selected.IsOk() )
    {
        if( auto* node = dynamic_cast<TREE_NODE*>( m_tree->GetItemData( selected ) ) )
            return node->m_key;
    }

    return NODE_KEY();
}


void DIALOG_PCB_RULES::fillRows()
{
    NODE_KEY key = selectedKey();

    m_tableRows.clear();

    switch( key.m_type )
    {
    case NODE_TYPE::ROOT:
        for( size_t row = 0; row < m_view->Rows().size(); ++row )
            m_tableRows.push_back( (int) row );

        break;

    case NODE_TYPE::CATEGORY:
        for( size_t row = 0; row < m_view->Rows().size(); ++row )
        {
            if( DRC_RULE_KINDS::Get( m_view->Rows()[row].m_kind ).m_category == key.m_category )
                m_tableRows.push_back( (int) row );
        }

        break;

    case NODE_TYPE::KIND:
    case NODE_TYPE::RULE: m_tableRows = m_view->RowsOfKind( key.m_kind ); break;

    // A page of settings has no rows, and a group of them shows nothing
    case NODE_TYPE::SETTINGS_GROUP:
    case NODE_TYPE::SETTINGS: break;
    }

    m_grid->CancelPendingChanges();

    if( m_grid->GetNumberRows() > 0 )
        m_grid->DeleteRows( 0, m_grid->GetNumberRows() );

    m_grid->AppendRows( (int) m_tableRows.size() );

    int selectRow = -1;

    for( size_t gridRow = 0; gridRow < m_tableRows.size(); ++gridRow )
    {
        formatRow( (int) gridRow, m_tableRows[gridRow] );

        const DRC_RULE_ROW& row = m_view->Rows()[m_tableRows[gridRow]];

        if( key.m_type == NODE_TYPE::RULE && row.m_name == key.m_ruleName && row.m_source == key.m_source )
            selectRow = (int) gridRow;
    }

    if( selectRow >= 0 )
    {
        m_grid->SelectRow( selectRow );
        m_grid->SetGridCursor( selectRow, COLUMN_NAME );
        m_grid->MakeCellVisible( selectRow, COLUMN_NAME );
    }
}


void DIALOG_PCB_RULES::fillTable()
{
    fillRows();
    showPage();
    updateButtons();
}


void DIALOG_PCB_RULES::showPage()
{
    NODE_KEY key = selectedKey();

    if( m_page )
    {
        m_pageSizer->Detach( m_page );
        m_page->Destroy();
        m_page = nullptr;
    }

    if( key.m_type == NODE_TYPE::RULE )
    {
        for( const DRC_RULE_ROW& row : m_view->Rows() )
        {
            if( row.m_kind != key.m_kind || row.m_name != key.m_ruleName || row.m_source != key.m_source )
                continue;

            m_page = new PANEL_RULE_PAGE( m_pageHost, m_frame, m_document.get(), row );
            m_page->SetMatchesCallback(
                    [this]( const std::vector<BOARD_ITEM*>& aItems )
                    {
                        m_matchedItems = aItems;
                    } );
            m_pageSizer->Add( m_page, 1, wxEXPAND );
            break;
        }
    }

    showSettingsPage( key );

    m_pageHost->Show( m_page != nullptr );
    m_pageHost->GetParent()->Layout();

    if( m_page )
    {
        m_page->Layout();
        m_page->FitInside();
    }
}


wxWindow* DIALOG_PCB_RULES::settingsPanel( SETTINGS_PAGE aPage )
{
    if( auto it = m_settingsPanels.find( aPage ); it != m_settingsPanels.end() )
        return it->second;

    BOARD_DESIGN_SETTINGS& boardSettings = m_frame->GetBoard()->GetDesignSettings();
    wxWindow*              panel = nullptr;

    switch( aPage )
    {
    case SETTINGS_PAGE::BOARD_MINIMUMS:
        PANEL_SETUP_CONSTRAINTS::CopySettings( boardSettings, *m_stagedSettings );
        panel = new PANEL_SETUP_CONSTRAINTS( m_settingsHost, m_frame, m_document.get(), *m_stagedSettings );
        break;

    case SETTINGS_PAGE::MASK_AND_PASTE:
        PANEL_SETUP_MASK_AND_PASTE::CopySettings( boardSettings, *m_stagedSettings );
        panel = new PANEL_SETUP_MASK_AND_PASTE( m_settingsHost, m_frame, *m_stagedSettings );
        break;

    case SETTINGS_PAGE::PREDEFINED_SIZES: panel = new PANEL_SETUP_TRACKS_AND_VIAS( m_settingsHost, m_frame ); break;
    case SETTINGS_PAGE::TEARDROPS: panel = new PANEL_SETUP_TEARDROPS( m_settingsHost, m_frame ); break;

    case SETTINGS_PAGE::TUNING_PATTERNS:
        panel = new PANEL_SETUP_TUNING_PATTERNS( m_settingsHost, m_frame, boardSettings.m_SingleTrackMeanderSettings,
                                                 boardSettings.m_DiffPairMeanderSettings,
                                                 boardSettings.m_SkewMeanderSettings );
        break;
    }

    // The panel reads the board into its fields now, which is not an edit
    {
        m_loadingSettings = true;
        panel->TransferDataToWindow();
        m_loadingSettings = false;
    }

    auto markChanged = [this, aPage]( wxEvent& aEvent )
    {
        aEvent.Skip();

        if( !m_loadingSettings )
        {
            m_settingsDirty.insert( aPage );
            m_settingsChanged = true;
        }
    };

    panel->Bind( wxEVT_TEXT, markChanged );
    panel->Bind( wxEVT_CHECKBOX, markChanged );
    panel->Bind( wxEVT_CHOICE, markChanged );
    panel->Bind( wxEVT_COMBOBOX, markChanged );
    panel->Bind( wxEVT_SPINCTRL, markChanged );
    panel->Bind( wxEVT_SPINCTRLDOUBLE, markChanged );
    panel->Bind( wxEVT_RADIOBUTTON, markChanged );
    panel->Bind( wxEVT_BUTTON, markChanged );
    panel->Bind( wxEVT_GRID_CELL_CHANGED, markChanged );

    m_settingsSizer->Add( panel, 1, wxEXPAND );
    panel->Hide();
    m_settingsPanels[aPage] = panel;
    return panel;
}


void DIALOG_PCB_RULES::showSettingsPage( const NODE_KEY& aKey )
{
    bool isPage = aKey.m_type == NODE_TYPE::SETTINGS;

    // A page of settings takes the place of the table, its buttons and a rule's page
    m_grid->Show( !isPage );
    m_rightSizer->Show( m_tableButtons, !isPage );
    m_settingsHost->Show( isPage );

    for( auto& [page, panel] : m_settingsPanels )
        panel->Show( isPage && page == aKey.m_settings );

    if( !isPage )
        return;

    bool      built = m_settingsPanels.count( aKey.m_settings ) > 0;
    wxWindow* panel = settingsPanel( aKey.m_settings );

    // The limits are also set on the rules' own rows, so the page reads them again each time it is opened
    if( built )
    {
        BOARD_DESIGN_SETTINGS& boardSettings = m_frame->GetBoard()->GetDesignSettings();

        m_loadingSettings = true;

        if( auto* minimums = dynamic_cast<PANEL_SETUP_CONSTRAINTS*>( panel ) )
        {
            PANEL_SETUP_CONSTRAINTS::CopySettings( boardSettings, *m_stagedSettings );
            minimums->RefreshDefaults();
        }
        else if( auto* mask = dynamic_cast<PANEL_SETUP_MASK_AND_PASTE*>( panel ) )
        {
            PANEL_SETUP_MASK_AND_PASTE::CopySettings( boardSettings, *m_stagedSettings );
            mask->RefreshDefaults();
        }

        m_loadingSettings = false;
    }

    panel->Show();
    m_settingsHost->Layout();
}


bool DIALOG_PCB_RULES::commitSettings( bool aOnlyShown )
{
    NODE_KEY                   key = selectedKey();
    std::vector<SETTINGS_PAGE> pages;

    if( aOnlyShown )
    {
        // Leaving a page hands its limits to the board, which the table's own rows then read
        if( key.m_type == NODE_TYPE::SETTINGS && m_settingsDirty.count( key.m_settings ) )
            pages.push_back( key.m_settings );
    }
    else
    {
        pages.assign( m_settingsDirty.begin(), m_settingsDirty.end() );
    }

    BOARD_DESIGN_SETTINGS& boardSettings = m_frame->GetBoard()->GetDesignSettings();

    for( SETTINGS_PAGE page : pages )
    {
        wxWindow* panel = m_settingsPanels[page];
        bool      staged = page == SETTINGS_PAGE::BOARD_MINIMUMS || page == SETTINGS_PAGE::MASK_AND_PASTE;

        // The pages that write to the board as they are read do so on OK and Apply only
        if( aOnlyShown && !staged )
            continue;

        if( !panel->TransferDataFromWindow() )
        {
            if( !aOnlyShown )
            {
                NODE_KEY failing;

                failing.m_type = NODE_TYPE::SETTINGS;
                failing.m_settings = page;
                selectNode( failing );
            }

            return false;
        }

        if( page == SETTINGS_PAGE::BOARD_MINIMUMS )
            PANEL_SETUP_CONSTRAINTS::CopySettings( *m_stagedSettings, boardSettings );
        else if( page == SETTINGS_PAGE::MASK_AND_PASTE )
            PANEL_SETUP_MASK_AND_PASTE::CopySettings( *m_stagedSettings, boardSettings );

        m_settingsDirty.erase( page );
    }

    return true;
}


void DIALOG_PCB_RULES::revertSettings()
{
    BOARD_DESIGN_SETTINGS& boardSettings = m_frame->GetBoard()->GetDesignSettings();

    PANEL_SETUP_CONSTRAINTS::CopySettings( *m_originalSettings, boardSettings );
    PANEL_SETUP_MASK_AND_PASTE::CopySettings( *m_originalSettings, boardSettings );
    boardSettings.m_DRCSeverities = m_originalSettings->m_DRCSeverities;
}


bool DIALOG_PCB_RULES::ShowSettingsPage( const wxString& aTitle )
{
    for( const auto& [page, title] : SettingsPages() )
    {
        if( title != aTitle )
            continue;

        NODE_KEY key;

        key.m_type = NODE_TYPE::SETTINGS;
        key.m_settings = page;

        // A filter would hide the page
        if( !m_search->GetValue().IsEmpty() )
            m_search->ChangeValue( wxEmptyString );

        rebuildTree( key );
        return selectedKey() == key;
    }

    return false;
}


bool DIALOG_PCB_RULES::commitPage()
{
    if( !commitSettings( true ) )
        return false;

    if( !m_page || !m_page->IsDirty() )
        return true;

    wxString                            error;
    std::vector<std::pair<size_t, int>> edits;
    NODE_KEY                            key = selectedKey();

    if( !m_page->Commit( &error, &edits ) )
    {
        setMessage( error );
        return false;
    }

    for( const auto& [index, value] : edits )
        applyValueEdit( key, index, value );

    wxString newName = m_page->GetRuleName();
    size_t   rowCount = m_view->Rows().size();

    m_view->Rebuild();

    // A clearance matrix adds and removes rules of its own: the tree lists them, so it is built again
    if( m_view->Rows().size() != rowCount )
    {
        key.m_ruleName = newName;
        setMessage( wxEmptyString );
        rebuildTree( key );
        updateButtons();
        return true;
    }

    // The tree names the rule, so a new name is carried to its item
    if( key.m_type == NODE_TYPE::RULE && key.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE
        && newName != key.m_ruleName )
    {
        wxTreeItemId item = m_tree->GetSelection();

        if( auto* node = dynamic_cast<TREE_NODE*>( m_tree->GetItemData( item ) ) )
            node->m_key.m_ruleName = newName;

        m_tree->SetItemText( item, newName );
    }

    setMessage( wxEmptyString );
    fillRows();
    updateButtons();
    return true;
}


void DIALOG_PCB_RULES::applyValueEdit( const NODE_KEY& aKey, size_t aValueIndex, int aValue )
{
    for( size_t index = 0; index < m_view->Rows().size(); ++index )
    {
        const DRC_RULE_ROW& row = m_view->Rows()[index];

        if( row.m_kind != aKey.m_kind || row.m_name != aKey.m_ruleName || row.m_source != aKey.m_source
            || aValueIndex >= row.m_values.size() )
            continue;

        VALUE_EDIT edit = { row.m_kind, row.m_source, row.m_name, aValueIndex, row.m_values[aValueIndex].m_value };

        // What it was the first time is what Cancel puts back
        bool isKnown = false;

        for( const VALUE_EDIT& known : m_valueEdits )
        {
            isKnown = isKnown
                      || ( known.m_kind == edit.m_kind && known.m_source == edit.m_source && known.m_name == edit.m_name
                           && known.m_valueIndex == edit.m_valueIndex );
        }

        if( !isKnown )
            m_valueEdits.push_back( edit );

        m_view->SetValue( (int) index, aValueIndex, aValue );
        return;
    }
}


void DIALOG_PCB_RULES::revertValueEdits()
{
    for( const VALUE_EDIT& edit : m_valueEdits )
    {
        for( size_t index = 0; index < m_view->Rows().size(); ++index )
        {
            const DRC_RULE_ROW& row = m_view->Rows()[index];

            if( row.m_kind == edit.m_kind && row.m_source == edit.m_source && row.m_name == edit.m_name )
            {
                m_view->SetValue( (int) index, edit.m_valueIndex, edit.m_original );
                break;
            }
        }
    }

    m_valueEdits.clear();
}


bool DIALOG_PCB_RULES::hasChanges() const
{
    return m_document->IsModified() || !m_valueEdits.empty() || ( m_page && m_page->IsDirty() ) || m_settingsChanged;
}


void DIALOG_PCB_RULES::formatRow( int aGridRow, int aViewRow )
{
    const DRC_RULE_ROW&  row = m_view->Rows()[aViewRow];
    const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( row.m_kind );
    bool                 isDocumentRule = row.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE;
    bool                 isEnabled = true;

    if( isDocumentRule && row.m_documentIndex >= 0 && row.m_documentIndex < (int) m_document->Entries().size() )
        isEnabled = m_document->Entries()[row.m_documentIndex].enabled;

    wxString scope = row.m_firstScopeText;

    if( !row.m_secondScopeText.IsEmpty() )
        scope += wxS( " - " ) + row.m_secondScopeText;

    m_grid->SetCellValue( aGridRow, COLUMN_NAME, row.m_name );
    m_grid->SetCellValue( aGridRow, COLUMN_PRIORITY, wxString::Format( wxS( "%d" ), row.m_priority ) );
    m_grid->SetCellValue( aGridRow, COLUMN_ENABLED, isEnabled ? wxS( "1" ) : wxEmptyString );
    m_grid->SetCellValue( aGridRow, COLUMN_TYPE, kind.GetName() );
    m_grid->SetCellValue( aGridRow, COLUMN_CATEGORY, DRC_RULE_KINDS::CategoryName( kind.m_category ) );
    m_grid->SetCellValue( aGridRow, COLUMN_SCOPE, scope );
    m_grid->SetCellValue( aGridRow, COLUMN_ATTRIBUTES, row.m_attributeSummary );

    m_grid->SetCellRenderer( aGridRow, COLUMN_ENABLED, new wxGridCellBoolRenderer );
    m_grid->SetCellAlignment( aGridRow, COLUMN_ENABLED, wxALIGN_CENTER, wxALIGN_CENTER );

    for( int column = 0; column < COLUMN_COUNT; ++column )
    {
        bool isEditable = isDocumentRule && ( column == COLUMN_NAME || column == COLUMN_PRIORITY );

        m_grid->SetReadOnly( aGridRow, column, !isEditable );

        // A disabled rule is gray and in italics, so the state does not rest on the gray alone
        if( !isEnabled )
        {
            m_grid->SetCellFont( aGridRow, column, m_grid->GetDefaultCellFont().Italic() );
            m_grid->SetCellTextColour( aGridRow, column, wxSystemSettings::GetColour( wxSYS_COLOUR_GRAYTEXT ) );
        }
    }
}


void DIALOG_PCB_RULES::updateButtons()
{
    NODE_KEY key = selectedKey();
    bool     canAdd = false;

    if( key.m_type == NODE_TYPE::KIND || key.m_type == NODE_TYPE::RULE )
    {
        const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( key.m_kind );

        canAdd =
                !kind.IsVariant() && !kind.m_isFixedRow && !kind.m_panelTypes.empty() && !m_document->HasUnparsedText();
    }

    int selectedDocumentRules = 0;

    for( int gridRow : m_grid->GetSelectedRows() )
    {
        if( documentIndexOfGridRow( gridRow ) >= 0 )
            ++selectedDocumentRules;
    }

    m_newButton->Enable( canAdd );
    m_deleteButton->Enable( selectedDocumentRules > 0 && !m_document->HasUnparsedText() );
    m_duplicateButton->Enable( selectedDocumentRules == 1 && !m_document->HasUnparsedText() );
}


int DIALOG_PCB_RULES::documentIndexOfGridRow( int aGridRow ) const
{
    if( aGridRow < 0 || aGridRow >= (int) m_tableRows.size() )
        return -1;

    const DRC_RULE_ROW& row = m_view->Rows()[m_tableRows[aGridRow]];

    return row.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE ? row.m_documentIndex : -1;
}


void DIALOG_PCB_RULES::documentChanged( const NODE_KEY& aSelectAfter )
{
    m_view->Rebuild();
    rebuildTree( aSelectAfter );
}


void DIALOG_PCB_RULES::onSearch( wxCommandEvent& aEvent [[maybe_unused]] )
{
    rebuildTree();
}


void DIALOG_PCB_RULES::onTreeSelection( wxTreeEvent& aEvent [[maybe_unused]] )
{
    if( !m_isRebuilding )
    {
        setMessage( wxEmptyString );
        fillTable();
    }
}


void DIALOG_PCB_RULES::onTreeSelecting( wxTreeEvent& aEvent )
{
    // Leaving a rule's page writes it; a page that cannot be written stays
    if( !m_isRebuilding && !commitPage() )
        aEvent.Veto();
}


void DIALOG_PCB_RULES::onCellDoubleClick( wxGridEvent& aEvent )
{
    int gridRow = aEvent.GetRow();

    // A double click on a rule opens its page, as selecting it in the tree does
    if( aEvent.GetCol() == COLUMN_NAME || gridRow < 0 || gridRow >= (int) m_tableRows.size() )
    {
        aEvent.Skip();
        return;
    }

    const DRC_RULE_ROW& row = m_view->Rows()[m_tableRows[gridRow]];
    NODE_KEY            key;

    key.m_type = NODE_TYPE::RULE;
    key.m_kind = row.m_kind;
    key.m_ruleName = row.m_name;
    key.m_source = row.m_source;

    selectNode( key );
}


void DIALOG_PCB_RULES::onCellLeftClick( wxGridEvent& aEvent )
{
    if( aEvent.GetCol() != COLUMN_ENABLED )
    {
        aEvent.Skip();
        return;
    }

    // The check box is a click, not a cell to enter first
    int gridRow = aEvent.GetRow();

    m_grid->SelectRow( gridRow );
    m_grid->SetGridCursor( gridRow, COLUMN_NAME );

    if( documentIndexOfGridRow( gridRow ) >= 0 )
        applyEnabled( gridRow, m_grid->GetCellValue( gridRow, COLUMN_ENABLED ).IsEmpty() );
    else
        setMessage( _( "A net class or default value is always enabled." ) );
}


void DIALOG_PCB_RULES::onKeyDown( wxKeyEvent& aEvent )
{
    int gridRow = m_grid->GetGridCursorRow();

    if( aEvent.GetKeyCode() == WXK_SPACE && gridRow >= 0 && !m_grid->IsCellEditControlEnabled()
        && documentIndexOfGridRow( gridRow ) >= 0 )
    {
        applyEnabled( gridRow, m_grid->GetCellValue( gridRow, COLUMN_ENABLED ).IsEmpty() );
        return;
    }

    aEvent.Skip();
}


void DIALOG_PCB_RULES::onCellChanged( wxGridEvent& aEvent )
{
    int      gridRow = aEvent.GetRow();
    wxString value = m_grid->GetCellValue( gridRow, aEvent.GetCol() );

    if( aEvent.GetCol() == COLUMN_NAME )
    {
        applyName( gridRow, value );
    }
    else if( aEvent.GetCol() == COLUMN_PRIORITY )
    {
        long priority = 0;

        if( value.ToLong( &priority ) )
            applyPriority( gridRow, (int) priority );
        else
            applyPriority( gridRow, -1 );
    }
}


void DIALOG_PCB_RULES::applyEnabled( int aGridRow, bool aEnabled )
{
    if( !commitPage() )
        return;

    int index = documentIndexOfGridRow( aGridRow );

    if( index < 0 )
        return;

    NODE_KEY key = selectedKey();

    // The cells of a clearance matrix are rules of their own, and follow their rule
    std::vector<int> cells = DRC_CLEARANCE_MATRIX::FindRules( *m_document, index );

    m_document->SetEnabled( index, aEnabled );

    for( int cell : cells )
        m_document->SetEnabled( cell, aEnabled );

    documentChanged( key );
}


void DIALOG_PCB_RULES::applyName( int aGridRow, const wxString& aName )
{
    if( !commitPage() )
    {
        fillRows();
        return;
    }

    int index = documentIndexOfGridRow( aGridRow );

    if( index < 0 )
        return;

    const DRC_RE_LOADED_PANEL_ENTRY& entry = m_document->Entries()[index];
    wxString                         name = aName;

    name.Trim( true ).Trim( false );

    if( name == entry.ruleName )
    {
        m_grid->SetCellValue( aGridRow, COLUMN_NAME, entry.ruleName );
        return;
    }

    if( name.IsEmpty() || !m_document->IsRuleNameUnique( name, entry.panelType, index ) )
    {
        setMessage( name.IsEmpty() ? _( "A rule needs a name." )
                                   : wxString::Format( _( "There is already a rule named %s." ), name ) );
        m_grid->SetCellValue( aGridRow, COLUMN_NAME, entry.ruleName );
        return;
    }

    DRC_RE_LOADED_PANEL_ENTRY edited = entry;
    NODE_KEY                  key = selectedKey();

    edited.ruleName = name;

    if( edited.constraintData )
    {
        edited.constraintData->SetRuleName( name );
        edited.constraintData->SetGeneratedRule( wxEmptyString );
    }

    // The cells of a clearance matrix are named after their rule
    std::vector<int> cells = DRC_CLEARANCE_MATRIX::FindRules( *m_document, index );
    wxString         oldName = entry.ruleName;

    m_document->UpdateEntry( index, edited );

    for( int cell : cells )
    {
        DRC_RE_LOADED_PANEL_ENTRY cellEdited = m_document->Entries()[cell];

        cellEdited.ruleName = name + cellEdited.ruleName.Mid( oldName.length() );
        cellEdited.constraintData->SetRuleName( cellEdited.ruleName );
        cellEdited.constraintData->SetGeneratedRule( wxEmptyString );
        m_document->UpdateEntry( cell, cellEdited );
    }

    if( key.m_type == NODE_TYPE::RULE )
        key.m_ruleName = name;

    setMessage( wxEmptyString );
    documentChanged( key );
}


void DIALOG_PCB_RULES::applyPriority( int aGridRow, int aPriority )
{
    if( !commitPage() )
    {
        fillRows();
        return;
    }

    int index = documentIndexOfGridRow( aGridRow );

    if( index < 0 )
        return;

    const DRC_RULE_ROW&                          row = m_view->Rows()[m_tableRows[aGridRow]];
    std::shared_ptr<DRC_RE_BASE_CONSTRAINT_DATA> data = m_document->Entries()[index].constraintData;
    DRC_RULE_EDITOR_CONSTRAINT_NAME              panel = m_document->Entries()[index].panelType;
    DRC_RULE_KIND_ID                             kind = row.m_kind;

    int ruleCount = 0;

    for( int viewRow : m_view->RowsOfKind( kind ) )
    {
        if( m_view->Rows()[viewRow].m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
            ++ruleCount;
    }

    if( aPriority < 1 || aPriority > ruleCount )
    {
        setMessage( wxString::Format( _( "The priority of this rule is a number from 1 to %d." ), ruleCount ) );
        m_grid->SetCellValue( aGridRow, COLUMN_PRIORITY, wxString::Format( wxS( "%d" ), row.m_priority ) );
        return;
    }

    // Priority 1 is the last in the file, so a step to a better priority is a step down the file. Rules of other kinds
    // may sit between two of this one in the file, so step until the number is right.
    int current = row.m_priority;

    for( int guard = 0; guard < 1000 && current != aPriority; ++guard )
    {
        int delta = aPriority < current ? 1 : -1;

        if( !m_document->Move( index, delta, panel ) )
            break;

        // Moving swaps entries, so the rule is found again by its data
        index = -1;

        for( size_t i = 0; i < m_document->Entries().size(); ++i )
        {
            if( m_document->Entries()[i].constraintData == data )
                index = (int) i;
        }

        m_view->Rebuild();

        current = 0;

        for( const DRC_RULE_ROW& candidate : m_view->Rows() )
        {
            if( candidate.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE && candidate.m_documentIndex == index
                && candidate.m_kind == kind )
                current = candidate.m_priority;
        }

        if( index < 0 || current == 0 )
            break;
    }

    NODE_KEY key = selectedKey();

    setMessage( wxEmptyString );
    documentChanged( key );
}


bool DIALOG_PCB_RULES::AddRuleFromWizard( const DRC_WIZARD_RULE& aRule )
{
    if( DRC_RULE_WIZARD::Add( *m_document, *m_view, aRule ) < 0 )
        return false;

    NODE_KEY created;

    created.m_type = NODE_TYPE::RULE;
    created.m_kind = aRule.m_kind;
    created.m_ruleName = aRule.m_name;
    created.m_source = DRC_RULE_ROW_SOURCE::DOCUMENT_RULE;

    setMessage( wxEmptyString );
    documentChanged( created );
    return true;
}


bool DIALOG_PCB_RULES::SaveRules()
{
    return saveRules();
}


void DIALOG_PCB_RULES::onImportSettings()
{
    // What the open page holds is written first, so the import does not read the page over its edits
    if( !commitPage() )
        return;

    DIALOG_IMPORT_SETTINGS importDlg( this, m_frame, DIALOG_IMPORT_SETTINGS::SCOPE::RULES_EDITOR );

    if( importDlg.ShowModal() == wxID_CANCEL )
        return;

    wxFileName boardFn( importDlg.GetFilePath() );

    SCRATCH_PROJECT scratch( *m_frame->GetSettingsManager(), boardFn.GetFullPath(), /*aRequireProjectFile=*/true );

    if( !scratch.IsValid() )
    {
        DisplayErrorMessage( this, wxString::Format( _( "Error importing settings from board:\n"
                                                        "Associated project file for %s could not be loaded" ),
                                                     boardFn.GetFullPath() ) );
        return;
    }

    PROJECT*               otherProject = scratch.GetProject();
    IO_RELEASER<PCB_IO>    pi( PCB_IO_MGR::FindPlugin( PCB_IO_MGR::KICAD_SEXP ) );
    std::unique_ptr<BOARD> otherBoard;

    try
    {
        WX_PROGRESS_REPORTER progressReporter( this, _( "Load PCB" ), 1, PR_CAN_ABORT );

        pi->SetProgressReporter( &progressReporter );
        otherBoard = pi->LoadBoard( boardFn.GetFullPath() );
    }
    catch( const IO_CANCELLED& )
    {
        return;
    }
    catch( const IO_ERROR& error )
    {
        DisplayErrorMessage( this, wxString::Format( _( "Error loading board file:\n%s" ), boardFn.GetFullPath() ),
                             error.What() );
        return;
    }

    BOARD* other = otherBoard.get();

    other->SetProject( otherProject );

    // Always detach before destruction, except from the project that is open: that would drop its settings
    const bool activeProject = ( otherProject == &m_frame->Prj() );

    struct BOARD_DETACH_GUARD
    {
        BOARD* board;
        bool   skip;

        ~BOARD_DETACH_GUARD()
        {
            if( board && !skip )
                board->ClearProject();
        }
    } detachGuard{ other, activeProject };

    BOARD_DESIGN_SETTINGS&       boardSettings = m_frame->GetBoard()->GetDesignSettings();
    const BOARD_DESIGN_SETTINGS& otherSettings = other->GetDesignSettings();

    auto builtPanel = [this]( SETTINGS_PAGE aPage ) -> wxWindow*
    {
        auto it = m_settingsPanels.find( aPage );
        return it == m_settingsPanels.end() ? nullptr : it->second;
    };

    // The limits and defaults go to the board and the panel showing them reads them again; Cancel puts them back
    if( importDlg.m_ConstraintsOpt->GetValue() )
    {
        PANEL_SETUP_CONSTRAINTS::CopySettings( otherSettings, boardSettings );

        if( auto* panel = dynamic_cast<PANEL_SETUP_CONSTRAINTS*>( builtPanel( SETTINGS_PAGE::BOARD_MINIMUMS ) ) )
        {
            PANEL_SETUP_CONSTRAINTS::CopySettings( boardSettings, *m_stagedSettings );
            m_loadingSettings = true;
            panel->RefreshDefaults();
            m_loadingSettings = false;
        }

        m_settingsChanged = true;
    }

    if( importDlg.m_MaskAndPasteOpt->GetValue() )
    {
        PANEL_SETUP_MASK_AND_PASTE::CopySettings( otherSettings, boardSettings );

        if( auto* panel = dynamic_cast<PANEL_SETUP_MASK_AND_PASTE*>( builtPanel( SETTINGS_PAGE::MASK_AND_PASTE ) ) )
        {
            PANEL_SETUP_MASK_AND_PASTE::CopySettings( boardSettings, *m_stagedSettings );
            m_loadingSettings = true;
            panel->RefreshDefaults();
            m_loadingSettings = false;
        }

        m_settingsChanged = true;
    }

    // These pages write to the board on OK and Apply, so the import goes into the page, not the board
    if( importDlg.m_TracksAndViasOpt->GetValue() )
    {
        static_cast<PANEL_SETUP_TRACKS_AND_VIAS*>( settingsPanel( SETTINGS_PAGE::PREDEFINED_SIZES ) )
                ->ImportSettingsFrom( other );
        m_settingsDirty.insert( SETTINGS_PAGE::PREDEFINED_SIZES );
        m_settingsChanged = true;
    }

    if( importDlg.m_TeardropsOpt->GetValue() )
    {
        static_cast<PANEL_SETUP_TEARDROPS*>( settingsPanel( SETTINGS_PAGE::TEARDROPS ) )->ImportSettingsFrom( other );
        m_settingsDirty.insert( SETTINGS_PAGE::TEARDROPS );
        m_settingsChanged = true;
    }

    if( importDlg.m_TuningPatternsOpt->GetValue() )
    {
        static_cast<PANEL_SETUP_TUNING_PATTERNS*>( settingsPanel( SETTINGS_PAGE::TUNING_PATTERNS ) )
                ->ImportSettingsFrom( other );
        m_settingsDirty.insert( SETTINGS_PAGE::TUNING_PATTERNS );
        m_settingsChanged = true;
    }

    if( importDlg.m_SeveritiesOpt->GetValue() )
    {
        boardSettings.m_DRCSeverities = otherSettings.m_DRCSeverities;
        m_settingsChanged = true;
    }

    if( importDlg.m_CustomRulesOpt->GetValue() )
    {
        m_document->LoadFrom( other->GetDesignRulesPath() );
        documentChanged( selectedKey() );
    }

    setMessage( _( "Settings imported from the other board. OK or Apply keeps them." ) );
}


void DIALOG_PCB_RULES::onReport()
{
    if( !commitPage() )
        return;

    NODE_KEY selected = selectedKey();
    wxString title;

    switch( selected.m_type )
    {
    case NODE_TYPE::ROOT: title = _( "Design Rules" ); break;
    case NODE_TYPE::CATEGORY: title = DRC_RULE_KINDS::CategoryName( selected.m_category ); break;
    case NODE_TYPE::KIND:
    case NODE_TYPE::RULE: title = DRC_RULE_KINDS::Get( selected.m_kind ).GetName(); break;

    // The table is not shown on a page of settings, so its report is the whole table
    case NODE_TYPE::SETTINGS_GROUP:
    case NODE_TYPE::SETTINGS: title = _( "Design Rules" ); break;
    }

    // The table as it stands, so the report is what is on the screen
    DIALOG_RULE_REPORT dialog( this, _( "Rules Report" ),
                               DRC_RULE_TEXTS::Report( *m_view, *m_document, title, m_tableRows ) );

    dialog.ShowModal();
}


void DIALOG_PCB_RULES::onRulesText()
{
    if( !commitPage() )
        return;

    NODE_KEY selected = selectedKey();

    DIALOG_RULE_TEXT dialog( this, m_frame, m_document.get() );

    if( dialog.ShowModal() == wxID_OK )
        documentChanged( selected );
}


void DIALOG_PCB_RULES::onNewRule( wxCommandEvent& aEvent [[maybe_unused]] )
{
    if( !commitPage() )
        return;

    NODE_KEY selected = selectedKey();

    if( selected.m_type != NODE_TYPE::KIND && selected.m_type != NODE_TYPE::RULE )
        return;

    const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( selected.m_kind );

    if( kind.m_panelTypes.empty() || m_document->HasUnparsedText() )
        return;

    DRC_WIZARD_RULE rule;

    rule.m_kind = kind.m_id;
    rule.m_name = DRC_RULE_WIZARD::UniqueName( *m_document, kind );

    if( DRC_RULE_WIZARD::Add( *m_document, *m_view, rule ) < 0 )
        return;

    wxString name = rule.m_name;

    NODE_KEY created;

    created.m_type = NODE_TYPE::RULE;
    created.m_kind = kind.m_id;
    created.m_ruleName = name;
    created.m_source = DRC_RULE_ROW_SOURCE::DOCUMENT_RULE;

    setMessage( wxEmptyString );
    documentChanged( created );
}


void DIALOG_PCB_RULES::onDeleteRules( wxCommandEvent& aEvent [[maybe_unused]] )
{
    std::vector<int> indices;
    wxString         names;

    for( int gridRow : m_grid->GetSelectedRows() )
    {
        int index = documentIndexOfGridRow( gridRow );

        if( index >= 0 && std::find( indices.begin(), indices.end(), index ) == indices.end() )
        {
            indices.push_back( index );
            names += ( names.IsEmpty() ? wxS( "" ) : wxS( ", " ) ) + m_document->Entries()[index].ruleName;
        }
    }

    if( indices.empty() )
        return;

    // A page holding something that cannot be written does not stop the rule it belongs to from being deleted
    if( m_page && m_page->IsDirty()
        && std::find( indices.begin(), indices.end(), m_page->DocumentIndex() ) == indices.end() && !commitPage() )
        return;

    wxString question = indices.size() == 1 ? wxString::Format( _( "Delete rule '%s'?" ), names )
                                            : wxString::Format( _( "Delete %zu rules (%s)?" ), indices.size(), names );

    if( !IsOK( this, question ) )
        return;

    // The cells of a clearance matrix go with their rule
    for( int index : std::vector<int>( indices ) )
    {
        for( int cell : DRC_CLEARANCE_MATRIX::FindRules( *m_document, index ) )
        {
            if( std::find( indices.begin(), indices.end(), cell ) == indices.end() )
                indices.push_back( cell );
        }
    }

    // From the end, so the indices still to remove stay right
    std::sort( indices.begin(), indices.end(), std::greater<int>() );

    for( int index : indices )
        m_document->Remove( index );

    NODE_KEY key = selectedKey();

    if( key.m_type == NODE_TYPE::RULE )
        key.m_type = NODE_TYPE::KIND;

    setMessage( wxEmptyString );
    documentChanged( key );
    m_tree->SetFocus();
}


void DIALOG_PCB_RULES::onDuplicateRule( wxCommandEvent& aEvent [[maybe_unused]] )
{
    int index = -1;

    for( int gridRow : m_grid->GetSelectedRows() )
        index = documentIndexOfGridRow( gridRow );

    if( index < 0 )
        return;

    DRC_RULE_KIND_ID kind = m_view->Rows()[m_tableRows[m_grid->GetSelectedRows()[0]]].m_kind;

    if( !commitPage() )
        return;

    int copy = m_document->Duplicate( index );

    if( copy < 0 )
        return;

    DRC_CLEARANCE_MATRIX::CopyCellRules( *m_document, index, copy );

    NODE_KEY created;

    created.m_type = NODE_TYPE::RULE;
    created.m_kind = kind;
    created.m_ruleName = m_document->Entries()[copy].ruleName;
    created.m_source = DRC_RULE_ROW_SOURCE::DOCUMENT_RULE;

    setMessage( wxEmptyString );
    documentChanged( created );
}


bool DIALOG_PCB_RULES::saveRules()
{
    if( !m_document->IsModified() || m_frame->GetBoard()->GetDesignRulesPath().IsEmpty() )
        return true;

    // A rule under a board minimum would otherwise be enforced at the minimum: the minimum is lowered to the smallest
    // enabled rule of its kind (design decision 11), and never raised
    if( !m_view->ApplyFloors( m_frame->GetBoard()->GetDesignSettings() ).empty() )
        m_frame->OnModify();

    wxString error;

    if( !m_document->Save( &error ) )
    {
        DisplayErrorMessage( this, wxString::Format( _( "Cannot save design rules: %s" ), error ) );
        return false;
    }

    // The engine reads the file again, so DRC and the router see the rules at once
    try
    {
        m_frame->GetBoard()->GetDesignSettings().m_DRCEngine->InitEngine( m_frame->GetBoard()->GetDesignRulesPath() );
    }
    catch( PARSE_ERROR& )
    {
        // The rules are saved. DRC reports any compile problem when it runs.
    }

    return true;
}


/// Close the cell editor of every grid under \a aWindow, which stores what was typed in it
static void closeGridEditors( wxWindow* aWindow )
{
    if( wxGrid* grid = dynamic_cast<wxGrid*>( aWindow ) )
        grid->DisableCellEditControl();

    for( wxWindow* child : aWindow->GetChildren() )
        closeGridEditors( child );
}


void DIALOG_PCB_RULES::settlePendingEdits()
{
    m_grid->DisableCellEditControl();

    for( auto& [page, panel] : m_settingsPanels )
        closeGridEditors( panel );

    // The pages that stage their values are marked changed by the events of their fields; a field that still holds
    // what was typed into it is read here instead, so that the page is not skipped for want of an event
    for( auto& [page, panel] : m_settingsPanels )
    {
        bool hasPendingEdits = false;

        if( auto* minimums = dynamic_cast<PANEL_SETUP_CONSTRAINTS*>( panel ) )
            hasPendingEdits = minimums->HasPendingEdits();
        else if( auto* mask = dynamic_cast<PANEL_SETUP_MASK_AND_PASTE*>( panel ) )
            hasPendingEdits = mask->HasPendingEdits();

        if( hasPendingEdits )
        {
            m_settingsDirty.insert( page );
            m_settingsChanged = true;
        }
    }
}


bool DIALOG_PCB_RULES::TransferDataFromWindow()
{
    // A name or priority still being typed is taken first, and so is a value in a field of a page of settings that
    // still has the focus: one OK must apply it, so nothing may wait for the field to be left (#494)
    settlePendingEdits();

    if( !commitPage() )
        return false;

    // The pages of limits and defaults go to the board before the rules are saved against them
    if( !commitSettings( false ) )
        return false;

    bool hadValueEdits = !m_valueEdits.empty();
    bool hadRuleEdits = m_document->IsModified();

    if( !saveRules() )
        return false;

    bool hadSettingsChanges = m_settingsChanged;

    if( m_settingsChanged )
    {
        // The rules editor changes rules and the settings it shows, never a board item; the refresh compiles the
        // rules once, before the view and the router read them, so it comes before anything OnModify() updates (#491)
        m_frame->RefreshProjectSettings( true );
        m_frame->OnModify();
        m_settingsChanged = false;
    }

    // A changed rule or limit can change any violation on the board: the on-line check runs over all of it
    if( hadValueEdits || hadRuleEdits || hadSettingsChanges )
    {
        if( DRC_TOOL* drcTool = m_frame->GetToolManager()->GetTool<DRC_TOOL>() )
            drcTool->RequestOnlineWholeBoard();
    }

    // A net class or default value was written to the board's settings as it was edited
    if( hadValueEdits )
    {
        m_frame->OnModify();
        m_valueEdits.clear();
    }

    // Cancel puts back what Apply wrote last, not what the editor opened with
    m_originalSettings = std::make_unique<BOARD_DESIGN_SETTINGS>( m_frame->GetBoard()->GetDesignSettings() );

    m_view->Rebuild();
    fillRows();

    // The board minimum may have been lowered
    if( m_page )
        m_page->RefreshNote();

    return true;
}


void DIALOG_PCB_RULES::OnCharHook( wxKeyEvent& aEvent )
{
    // Esc in an in-place edit puts the cell back and nothing else; the dialog's own handling of the key would clear
    // the box and need a second press
    if( aEvent.GetKeyCode() == WXK_ESCAPE && m_grid->IsCellEditControlEnabled() )
    {
        m_grid->CancelPendingChanges();
        return;
    }

    DIALOG_SHIM::OnCharHook( aEvent );
}


void DIALOG_PCB_RULES::onCancel( wxCommandEvent& aEvent )
{
    m_grid->CancelPendingChanges();

    if( hasChanges()
        && OKOrCancelDialog( this, _( "Confirmation" ), _( "Discard changes to the rules?" ), wxEmptyString,
                             _( "Discard Changes" ) )
                   != wxID_OK )
    {
        return;
    }

    revertSettings();
    revertValueEdits();
    aEvent.Skip();
}


void DIALOG_PCB_RULES::onClose( wxCloseEvent& aEvent )
{
    if( aEvent.CanVeto() && hasChanges()
        && OKOrCancelDialog( this, _( "Confirmation" ), _( "Discard changes to the rules?" ), wxEmptyString,
                             _( "Discard Changes" ) )
                   != wxID_OK )
    {
        aEvent.Veto();
        return;
    }

    revertSettings();
    revertValueEdits();
    aEvent.Skip();
}
