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

#include "dialog_rule_wizard.h"

#include <algorithm>
#include <set>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/checklst.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/grid.h>
#include <wx/intl.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/treectrl.h>

#include <board.h>
#include <footprint.h>
#include <lseq.h>
#include <lset.h>
#include <netinfo.h>

#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_view.h>


namespace
{
/// The kind a tree node stands for
class KIND_DATA : public wxTreeItemData
{
public:
    explicit KIND_DATA( DRC_RULE_KIND_ID aKind ) :
            m_kind( aKind )
    {
    }

    DRC_RULE_KIND_ID m_kind;
};


enum COLUMN
{
    COLUMN_PRIORITY,
    COLUMN_ENABLED,
    COLUMN_NAME,
    COLUMN_SCOPE,
    COLUMN_ATTRIBUTES,
    COLUMN_COUNT
};


const std::vector<std::pair<DRC_WIZARD_SCOPE_CHOICE, wxString>>& scopeLabels()
{
    static const std::vector<std::pair<DRC_WIZARD_SCOPE_CHOICE, wxString>> labels = {
        { DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD, _( "Whole Board" ) },
        { DRC_WIZARD_SCOPE_CHOICE::ONE_NET, _( "1 Net" ) },
        { DRC_WIZARD_SCOPE_CHOICE::FEW_NETS, _( "A Few Nets" ) },
        { DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER, _( "A Net on a Particular Layer" ) },
        { DRC_WIZARD_SCOPE_CHOICE::NET_IN_COMPONENT, _( "A Net in a Particular Component" ) },
        { DRC_WIZARD_SCOPE_CHOICE::ADVANCED, _( "Advanced (Query Language)" ) }
    };

    return labels;
}
} // namespace


/// A page of the wizard: a title line over the page's own sizer
class DIALOG_RULE_WIZARD::PAGE : public wxWizardPageSimple
{
public:
    PAGE( wxWizard* aWizard, const wxString& aTitle ) :
            wxWizardPageSimple( aWizard )
    {
        m_sizer = new wxBoxSizer( wxVERTICAL );

        wxStaticText* title = new wxStaticText( this, wxID_ANY, aTitle );
        wxFont        font = title->GetFont();

        font.MakeBold();
        font.SetFractionalPointSize( font.GetFractionalPointSize() * 1.2 );
        title->SetFont( font );

        m_sizer->Add( title, 0, wxALL, 8 );
        SetSizer( m_sizer );
    }

    wxBoxSizer* Body() { return m_sizer; }

private:
    wxBoxSizer* m_sizer;
};


wxString DIALOG_RULE_WIZARD::Title()
{
    return _( "Rule Wizard" );
}


DIALOG_RULE_WIZARD::DIALOG_RULE_WIZARD( wxWindow* aParent, BOARD* aBoard, const DRC_RULE_DOCUMENT* aDocument,
                                        const DRC_RULE_VIEW* aView, DRC_RULE_KIND_ID aInitialKind,
                                        bool aIsEditorOpen ) :
        wxWizard( aParent, wxID_ANY, Title(), wxNullBitmap, wxDefaultPosition,
                  wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_board( aBoard ),
        m_document( aDocument ),
        m_view( aView ),
        m_isEditorOpen( aIsEditorOpen ),
        m_isLaunching( aIsEditorOpen ),
        m_isNameEdited( false ),
        m_isSettingName( false )
{
    m_rule.m_kind = aInitialKind;

    buildIntroPage();
    buildTypePage();
    buildScopePage();
    buildPriorityPage();
    buildSummaryPage();

    wxWizardPageSimple::Chain( m_introPage, m_typePage );
    wxWizardPageSimple::Chain( m_typePage, m_scopePage );
    wxWizardPageSimple::Chain( m_scopePage, m_priorityPage );
    wxWizardPageSimple::Chain( m_priorityPage, m_summaryPage );

    // Start on the initial kind when a rule can be added to it
    wxTreeItemIdValue cookie;

    for( wxTreeItemId category = m_tree->GetFirstChild( m_tree->GetRootItem(), cookie ); category.IsOk();
         category = m_tree->GetNextChild( m_tree->GetRootItem(), cookie ) )
    {
        wxTreeItemIdValue kindCookie;

        for( wxTreeItemId item = m_tree->GetFirstChild( category, kindCookie ); item.IsOk();
             item = m_tree->GetNextChild( category, kindCookie ) )
        {
            if( static_cast<KIND_DATA*>( m_tree->GetItemData( item ) )->m_kind == aInitialKind )
            {
                m_tree->SelectItem( item );
                m_tree->EnsureVisible( item );
            }
        }
    }

    Bind( wxEVT_WIZARD_PAGE_CHANGING, &DIALOG_RULE_WIZARD::onPageChanging, this );
    Bind( wxEVT_WIZARD_PAGE_CHANGED, &DIALOG_RULE_WIZARD::onPageChanged, this );
    Bind( wxEVT_WIZARD_FINISHED, &DIALOG_RULE_WIZARD::onFinished, this );

    FitToPage( m_introPage );
    Centre();
}


bool DIALOG_RULE_WIZARD::Run()
{
    return RunWizard( m_introPage );
}


void DIALOG_RULE_WIZARD::buildIntroPage()
{
    m_introPage = new PAGE( this, _( "Welcome to the Rule Wizard" ) );

    wxStaticText* text = new wxStaticText( m_introPage, wxID_ANY,
                                           _( "This wizard adds a design rule to the board.\n\n"
                                              "You choose the type of rule, the objects it applies to and its "
                                              "priority among the rules of that type. The wizard does not ask for "
                                              "the value: set it on the rule's page in the rules editor, which "
                                              "opens on the new rule when you finish.\n\n"
                                              "Click Next to continue." ) );

    text->Wrap( 480 );
    m_introPage->Body()->Add( text, 1, wxEXPAND | wxALL, 8 );
}


void DIALOG_RULE_WIZARD::buildTypePage()
{
    m_typePage = new PAGE( this, _( "Choose the Rule Type" ) );

    wxFlexGridSizer* fields = new wxFlexGridSizer( 2, 6, 8 );

    fields->AddGrowableCol( 1 );

    fields->Add( new wxStaticText( m_typePage, wxID_ANY, _( "Name" ) ), 0, wxALIGN_CENTER_VERTICAL );
    m_nameCtrl = new wxTextCtrl( m_typePage, wxID_ANY );
    fields->Add( m_nameCtrl, 1, wxEXPAND );

    fields->Add( new wxStaticText( m_typePage, wxID_ANY, _( "Comment" ) ), 0, wxALIGN_CENTER_VERTICAL );
    m_commentCtrl = new wxTextCtrl( m_typePage, wxID_ANY );
    fields->Add( m_commentCtrl, 1, wxEXPAND );

    m_typePage->Body()->Add( fields, 0, wxEXPAND | wxLEFT | wxRIGHT, 8 );

    m_typePage->Body()->Add( new wxStaticText( m_typePage, wxID_ANY, _( "Type of rule" ) ), 0, wxLEFT | wxRIGHT | wxTOP,
                             8 );

    m_tree = new wxTreeCtrl( m_typePage, wxID_ANY, wxDefaultPosition, wxSize( 480, 260 ),
                             wxTR_HIDE_ROOT | wxTR_HAS_BUTTONS | wxTR_SINGLE | wxTR_LINES_AT_ROOT );
    wxTreeItemId root = m_tree->AddRoot( wxS( "Rules" ) );

    for( int index = 0; index <= (int) DRC_RULE_CATEGORY::CUSTOM; ++index )
    {
        DRC_RULE_CATEGORY                 category = (DRC_RULE_CATEGORY) index;
        std::vector<const DRC_RULE_KIND*> kinds = DRC_RULE_KINDS::InCategory( category );
        wxTreeItemId                      categoryItem;

        for( const DRC_RULE_KIND* kind : kinds )
        {
            if( kind->IsVariant() )
                continue;

            if( !categoryItem.IsOk() )
                categoryItem = m_tree->AppendItem( root, DRC_RULE_KINDS::CategoryName( category ) );

            m_tree->AppendItem( categoryItem, kind->GetLongName(), -1, -1, new KIND_DATA( kind->m_id ) );
        }

        if( categoryItem.IsOk() )
            m_tree->Expand( categoryItem );
    }

    m_typePage->Body()->Add( m_tree, 1, wxEXPAND | wxALL, 8 );

    m_typeMessage = new wxStaticText( m_typePage, wxID_ANY, wxEmptyString );
    m_typePage->Body()->Add( m_typeMessage, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    m_nameCtrl->Bind( wxEVT_TEXT,
                      [this]( wxCommandEvent& )
                      {
                          if( !m_isSettingName )
                              m_isNameEdited = true;
                      } );

    m_tree->Bind( wxEVT_TREE_SEL_CHANGED, &DIALOG_RULE_WIZARD::onTreeSelection, this );
}


void DIALOG_RULE_WIZARD::onTreeSelection( wxTreeEvent& aEvent )
{
    KIND_DATA* data = dynamic_cast<KIND_DATA*>( m_tree->GetItemData( aEvent.GetItem() ) );

    if( !data )
        return;

    m_rule.m_kind = data->m_kind;

    // The name follows the kind until it has been typed over
    if( !m_isNameEdited && m_document )
    {
        m_isSettingName = true;
        m_nameCtrl->ChangeValue( DRC_RULE_WIZARD::UniqueName( *m_document, DRC_RULE_KINDS::Get( data->m_kind ) ) );
        m_isSettingName = false;
    }

    m_typeMessage->SetLabel( wxEmptyString );
}


bool DIALOG_RULE_WIZARD::collectType()
{
    wxTreeItemId selected = m_tree->GetSelection();
    KIND_DATA*   data = selected.IsOk() ? dynamic_cast<KIND_DATA*>( m_tree->GetItemData( selected ) ) : nullptr;

    if( !data )
    {
        m_typeMessage->SetLabel( _( "Choose the type of rule." ) );
        return false;
    }

    const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( data->m_kind );

    if( !DRC_RULE_WIZARD::CanAdd( kind ) )
    {
        m_typeMessage->SetLabel(
                wxString::Format( _( "%s has no rules to add: the board always checks it." ), kind.GetName() ) );
        return false;
    }

    if( m_document && m_document->HasUnparsedText() )
    {
        m_typeMessage->SetLabel( _( "The rules text has an error. Fix it in the rules editor first." ) );
        return false;
    }

    wxString name = m_nameCtrl->GetValue();

    name.Trim().Trim( false );

    if( name.IsEmpty() )
    {
        m_typeMessage->SetLabel( _( "Give the rule a name." ) );
        return false;
    }

    if( name.Contains( wxS( "\"" ) ) )
    {
        m_typeMessage->SetLabel( _( "A rule's name cannot hold a quotation mark." ) );
        return false;
    }

    if( m_document )
    {
        for( const DRC_RE_LOADED_PANEL_ENTRY& entry : m_document->Entries() )
        {
            if( entry.ruleName == name )
            {
                m_typeMessage->SetLabel( wxString::Format( _( "A rule called '%s' exists already." ), name ) );
                return false;
            }
        }
    }

    m_rule.m_kind = data->m_kind;
    m_rule.m_name = name;
    m_rule.m_comment = m_commentCtrl->GetValue();
    m_typeMessage->SetLabel( wxEmptyString );
    return true;
}


void DIALOG_RULE_WIZARD::buildScopePage()
{
    m_scopePage = new PAGE( this, _( "Choose the Rule Scope" ) );

    m_scopePage->Body()->Add( new wxStaticText( m_scopePage, wxID_ANY, _( "Where is the rule applied?" ) ), 0,
                              wxLEFT | wxRIGHT, 8 );

    wxBoxSizer* columns = new wxBoxSizer( wxHORIZONTAL );
    wxBoxSizer* choices = new wxBoxSizer( wxVERTICAL );

    for( const auto& [choice, label] : scopeLabels() )
    {
        wxRadioButton* button = new wxRadioButton( m_scopePage, wxID_ANY, label, wxDefaultPosition, wxDefaultSize,
                                                   m_scopeButtons.empty() ? wxRB_GROUP : 0 );

        button->SetValue( m_scopeButtons.empty() );
        button->Bind( wxEVT_RADIOBUTTON,
                      [this]( wxCommandEvent& )
                      {
                          showScopeControls();
                      } );
        choices->Add( button, 0, wxBOTTOM, 6 );
        m_scopeButtons.push_back( button );
    }

    columns->Add( choices, 0, wxRIGHT, 24 );

    wxFlexGridSizer* controls = new wxFlexGridSizer( 2, 6, 8 );

    controls->AddGrowableCol( 1 );

    wxArrayString nets;
    wxArrayString components;

    if( m_board )
    {
        for( NETINFO_ITEM* net : m_board->GetNetInfo() )
        {
            if( net->GetNetCode() > 0 && !net->GetNetname().IsEmpty() )
                nets.Add( net->GetNetname() );
        }

        nets.Sort();

        std::set<wxString> references;

        for( FOOTPRINT* footprint : m_board->Footprints() )
        {
            if( !footprint->GetReference().IsEmpty() )
                references.insert( footprint->GetReference() );
        }

        for( const wxString& reference : references )
            components.Add( reference );
    }

    m_netLabel = new wxStaticText( m_scopePage, wxID_ANY, _( "Net" ) );
    m_netCtrl = new wxComboBox( m_scopePage, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 220, -1 ), nets );
    controls->Add( m_netLabel, 0, wxALIGN_CENTER_VERTICAL );
    controls->Add( m_netCtrl, 1, wxEXPAND );

    m_netsLabel = new wxStaticText( m_scopePage, wxID_ANY, _( "Nets" ) );
    m_netsCtrl = new wxCheckListBox( m_scopePage, wxID_ANY, wxDefaultPosition, wxSize( 220, 110 ), nets );
    controls->Add( m_netsLabel, 0, wxALIGN_TOP );
    controls->Add( m_netsCtrl, 1, wxEXPAND );

    m_layerLabel = new wxStaticText( m_scopePage, wxID_ANY, _( "Layer" ) );
    m_layerCtrl = new wxChoice( m_scopePage, wxID_ANY );

    if( m_board )
    {
        LSET copperLayers = m_board->GetEnabledLayers() & LSET::AllCuMask();

        for( PCB_LAYER_ID layer : copperLayers.UIOrder() )
        {
            m_layerNames.push_back( LSET::Name( layer ) );
            m_layerCtrl->Append( m_board->GetLayerName( layer ) );
        }
    }

    if( m_layerCtrl->GetCount() > 0 )
        m_layerCtrl->SetSelection( 0 );

    controls->Add( m_layerLabel, 0, wxALIGN_CENTER_VERTICAL );
    controls->Add( m_layerCtrl, 1, wxEXPAND );

    m_componentLabel = new wxStaticText( m_scopePage, wxID_ANY, _( "Component" ) );
    m_componentCtrl =
            new wxComboBox( m_scopePage, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 220, -1 ), components );
    controls->Add( m_componentLabel, 0, wxALIGN_CENTER_VERTICAL );
    controls->Add( m_componentCtrl, 1, wxEXPAND );

    m_queryLabel = new wxStaticText( m_scopePage, wxID_ANY, _( "Query" ) );
    m_queryCtrl = new wxTextCtrl( m_scopePage, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 220, 70 ),
                                  wxTE_MULTILINE );
    controls->Add( m_queryLabel, 0, wxALIGN_TOP );
    controls->Add( m_queryCtrl, 1, wxEXPAND );

    columns->Add( controls, 1, wxEXPAND );
    m_scopePage->Body()->Add( columns, 1, wxEXPAND | wxALL, 8 );

    m_scopeMessage = new wxStaticText( m_scopePage, wxID_ANY, wxEmptyString );
    m_scopePage->Body()->Add( m_scopeMessage, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    showScopeControls();
}


void DIALOG_RULE_WIZARD::showScopeControls()
{
    DRC_WIZARD_SCOPE_CHOICE choice = DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD;

    for( size_t i = 0; i < m_scopeButtons.size(); ++i )
    {
        if( m_scopeButtons[i]->GetValue() )
            choice = scopeLabels()[i].first;
    }

    bool needsNet = choice == DRC_WIZARD_SCOPE_CHOICE::ONE_NET || choice == DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER
                    || choice == DRC_WIZARD_SCOPE_CHOICE::NET_IN_COMPONENT;

    m_netLabel->Show( needsNet );
    m_netCtrl->Show( needsNet );
    m_netsLabel->Show( choice == DRC_WIZARD_SCOPE_CHOICE::FEW_NETS );
    m_netsCtrl->Show( choice == DRC_WIZARD_SCOPE_CHOICE::FEW_NETS );
    m_layerLabel->Show( choice == DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER );
    m_layerCtrl->Show( choice == DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER );
    m_componentLabel->Show( choice == DRC_WIZARD_SCOPE_CHOICE::NET_IN_COMPONENT );
    m_componentCtrl->Show( choice == DRC_WIZARD_SCOPE_CHOICE::NET_IN_COMPONENT );
    m_queryLabel->Show( choice == DRC_WIZARD_SCOPE_CHOICE::ADVANCED );
    m_queryCtrl->Show( choice == DRC_WIZARD_SCOPE_CHOICE::ADVANCED );

    m_scopeMessage->SetLabel( wxEmptyString );
    m_scopePage->Layout();
}


bool DIALOG_RULE_WIZARD::collectScope()
{
    DRC_WIZARD_RULE rule = m_rule;

    rule.m_net.clear();
    rule.m_nets.clear();
    rule.m_layer.clear();
    rule.m_component.clear();
    rule.m_query.clear();

    for( size_t i = 0; i < m_scopeButtons.size(); ++i )
    {
        if( m_scopeButtons[i]->GetValue() )
            rule.m_scopeChoice = scopeLabels()[i].first;
    }

    auto knownNet = [this]( const wxString& aNet )
    {
        return m_netCtrl->GetCount() == 0 || m_netCtrl->FindString( aNet, true ) != wxNOT_FOUND;
    };

    switch( rule.m_scopeChoice )
    {
    case DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD: break;

    case DRC_WIZARD_SCOPE_CHOICE::ONE_NET:
    case DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER:
    case DRC_WIZARD_SCOPE_CHOICE::NET_IN_COMPONENT:
        rule.m_net = m_netCtrl->GetValue();
        rule.m_net.Trim().Trim( false );

        if( rule.m_net.IsEmpty() || !knownNet( rule.m_net ) )
        {
            m_scopeMessage->SetLabel( _( "Choose a net of the board." ) );
            return false;
        }

        if( rule.m_scopeChoice == DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER )
        {
            int selection = m_layerCtrl->GetSelection();

            if( selection == wxNOT_FOUND || selection >= (int) m_layerNames.size() )
            {
                m_scopeMessage->SetLabel( _( "Choose a layer." ) );
                return false;
            }

            rule.m_layer = m_layerNames[selection];
        }
        else if( rule.m_scopeChoice == DRC_WIZARD_SCOPE_CHOICE::NET_IN_COMPONENT )
        {
            rule.m_component = m_componentCtrl->GetValue();
            rule.m_component.Trim().Trim( false );

            if( rule.m_component.IsEmpty()
                || ( m_componentCtrl->GetCount() > 0 && m_componentCtrl->FindString( rule.m_component, true ) < 0 ) )
            {
                m_scopeMessage->SetLabel( _( "Choose a component of the board." ) );
                return false;
            }
        }

        break;

    case DRC_WIZARD_SCOPE_CHOICE::FEW_NETS:
        for( unsigned i = 0; i < m_netsCtrl->GetCount(); ++i )
        {
            if( m_netsCtrl->IsChecked( i ) )
                rule.m_nets.push_back( m_netsCtrl->GetString( i ) );
        }

        if( rule.m_nets.empty() )
        {
            m_scopeMessage->SetLabel( _( "Tick the nets the rule applies to." ) );
            return false;
        }

        break;

    case DRC_WIZARD_SCOPE_CHOICE::ADVANCED:
        rule.m_query = m_queryCtrl->GetValue();
        rule.m_query.Trim().Trim( false );

        if( rule.m_query.IsEmpty() )
        {
            m_scopeMessage->SetLabel( _( "Type the query the rule applies to." ) );
            return false;
        }

        break;
    }

    m_rule = rule;
    m_scopeMessage->SetLabel( wxEmptyString );
    return true;
}


void DIALOG_RULE_WIZARD::buildPriorityPage()
{
    m_priorityPage = new PAGE( this, _( "Choose the Rule Priority" ) );

    m_priorityKind = new wxStaticText( m_priorityPage, wxID_ANY, wxEmptyString );
    m_priorityPage->Body()->Add( m_priorityKind, 0, wxLEFT | wxRIGHT, 8 );

    m_grid = new wxGrid( m_priorityPage, wxID_ANY );
    m_grid->CreateGrid( 0, COLUMN_COUNT );
    m_grid->EnableEditing( false );
    m_grid->EnableDragGridSize( false );
    m_grid->DisableDragRowSize();
    m_grid->SetRowLabelSize( 0 );
    m_grid->SetSelectionMode( wxGrid::wxGridSelectRows );
    m_grid->SetColLabelValue( COLUMN_PRIORITY, _( "Priority" ) );
    m_grid->SetColLabelValue( COLUMN_ENABLED, _( "Enabled" ) );
    m_grid->SetColLabelValue( COLUMN_NAME, _( "Name" ) );
    m_grid->SetColLabelValue( COLUMN_SCOPE, _( "Scope" ) );
    m_grid->SetColLabelValue( COLUMN_ATTRIBUTES, _( "Attributes" ) );
    m_grid->SetColSize( COLUMN_PRIORITY, 60 );
    m_grid->SetColSize( COLUMN_ENABLED, 60 );
    m_grid->SetColSize( COLUMN_NAME, 130 );
    m_grid->SetColSize( COLUMN_SCOPE, 250 );
    m_grid->SetColSize( COLUMN_ATTRIBUTES, 120 );
    m_grid->SetMinSize( wxSize( 640, 230 ) );
    m_priorityPage->Body()->Add( m_grid, 1, wxEXPAND | wxALL, 8 );

    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );

    m_increaseButton = new wxButton( m_priorityPage, wxID_ANY, _( "Increase Priority" ) );
    m_decreaseButton = new wxButton( m_priorityPage, wxID_ANY, _( "Decrease Priority" ) );
    buttons->Add( m_increaseButton, 0, wxRIGHT, 6 );
    buttons->Add( m_decreaseButton, 0 );
    m_priorityPage->Body()->Add( buttons, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    m_increaseButton->Bind( wxEVT_BUTTON,
                            [this]( wxCommandEvent& )
                            {
                                movePriority( -1 );
                            } );
    m_decreaseButton->Bind( wxEVT_BUTTON,
                            [this]( wxCommandEvent& )
                            {
                                movePriority( 1 );
                            } );
}


void DIALOG_RULE_WIZARD::movePriority( int aDelta )
{
    if( !m_view )
        return;

    m_rule.m_priority = DRC_RULE_WIZARD::ClampPriority( *m_view, m_rule.m_kind, m_rule.m_priority + aDelta );
    fillPriorityTable();
}


wxString DIALOG_RULE_WIZARD::scopeText() const
{
    DRC_RULE_SCOPES scopes = DRC_RULE_WIZARD::BuildScopes( m_rule );
    wxString        text = scopes.m_isFullQuery ? scopes.m_fullQuery : scopes.m_first.Text();

    if( !DRC_RULE_KINDS::Get( m_rule.m_kind ).m_isUnary && !scopes.m_isFullQuery )
        text += wxS( " - " ) + scopes.m_second.Text( true );

    return text;
}


void DIALOG_RULE_WIZARD::fillPriorityTable()
{
    if( m_grid->GetNumberRows() > 0 )
        m_grid->DeleteRows( 0, m_grid->GetNumberRows() );

    const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( m_rule.m_kind );

    m_priorityKind->SetLabel( wxString::Format( _( "Rules of type %s, in the order they are read. The new rule is "
                                                   "shown in bold." ),
                                                kind.GetName() ) );
    m_priorityKind->Wrap( 620 );

    std::vector<const DRC_RULE_ROW*> rules;
    std::vector<const DRC_RULE_ROW*> others;

    if( m_view )
    {
        for( int viewRow : m_view->RowsOfKind( m_rule.m_kind ) )
        {
            const DRC_RULE_ROW& row = m_view->Rows()[viewRow];

            ( row.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE ? rules : others ).push_back( &row );
        }

        m_rule.m_priority = DRC_RULE_WIZARD::ClampPriority( *m_view, m_rule.m_kind, m_rule.m_priority );
    }

    int newPosition = std::clamp( m_rule.m_priority - 1, 0, (int) rules.size() );
    int priority = 0;

    auto addRow = [&]( const DRC_RULE_ROW* aRow )
    {
        m_grid->AppendRows( 1 );
        int gridRow = m_grid->GetNumberRows() - 1;

        wxString name;
        wxString scope;
        wxString attributes;
        bool     isEnabled = true;

        if( aRow )
        {
            name = aRow->m_name;
            scope = aRow->m_firstScopeText;

            if( !aRow->m_secondScopeText.IsEmpty() )
                scope += wxS( " - " ) + aRow->m_secondScopeText;

            attributes = aRow->m_attributeSummary;

            if( aRow->m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE && aRow->m_documentIndex >= 0
                && aRow->m_documentIndex < (int) m_document->Entries().size() )
            {
                isEnabled = m_document->Entries()[aRow->m_documentIndex].enabled;
            }
        }
        else
        {
            name = m_rule.m_name;
            scope = scopeText();
            attributes = _( "(set on its page)" );
        }

        m_grid->SetCellValue( gridRow, COLUMN_PRIORITY, wxString::Format( wxS( "%d" ), ++priority ) );
        m_grid->SetCellValue( gridRow, COLUMN_ENABLED, isEnabled ? wxS( "1" ) : wxEmptyString );
        m_grid->SetCellValue( gridRow, COLUMN_NAME, name );
        m_grid->SetCellValue( gridRow, COLUMN_SCOPE, scope );
        m_grid->SetCellValue( gridRow, COLUMN_ATTRIBUTES, attributes );
        m_grid->SetCellRenderer( gridRow, COLUMN_ENABLED, new wxGridCellBoolRenderer );
        m_grid->SetCellAlignment( gridRow, COLUMN_ENABLED, wxALIGN_CENTER, wxALIGN_CENTER );
        m_grid->SetCellAlignment( gridRow, COLUMN_PRIORITY, wxALIGN_CENTER, wxALIGN_CENTER );

        if( !aRow )
        {
            wxFont font = m_grid->GetDefaultCellFont();

            font.MakeBold();

            for( int column = 0; column < COLUMN_COUNT; ++column )
                m_grid->SetCellFont( gridRow, column, font );
        }
    };

    for( int i = 0; i < (int) rules.size(); ++i )
    {
        if( i == newPosition )
            addRow( nullptr );

        addRow( rules[i] );
    }

    if( newPosition >= (int) rules.size() )
        addRow( nullptr );

    for( const DRC_RULE_ROW* row : others )
        addRow( row );

    m_grid->SelectRow( newPosition );

    int documentRules = (int) rules.size() + 1;

    m_increaseButton->Enable( m_rule.m_priority > 1 );
    m_decreaseButton->Enable( m_rule.m_priority < documentRules );
}


void DIALOG_RULE_WIZARD::buildSummaryPage()
{
    m_summaryPage = new PAGE( this, _( "Completing the Rule Wizard" ) );

    m_summaryText = new wxStaticText( m_summaryPage, wxID_ANY, wxEmptyString );
    m_summaryPage->Body()->Add( m_summaryText, 1, wxEXPAND | wxALL, 8 );

    m_launchCheck = new wxCheckBox( m_summaryPage, wxID_ANY, _( "Launch main design rules dialog" ) );
    m_launchCheck->SetValue( true );
    m_summaryPage->Body()->Add( m_launchCheck, 0, wxALL, 8 );

    // The editor that called the wizard is the main dialog
    if( m_isEditorOpen )
        m_launchCheck->Hide();
}


void DIALOG_RULE_WIZARD::fillSummary()
{
    const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( m_rule.m_kind );

    m_summaryText->SetLabel( wxString::Format( _( "Name: %s\nType: %s\nScope: %s\nPriority: %d\n\n"
                                                  "Click Finish to add the rule. Its value is set on its page in the "
                                                  "rules editor." ),
                                               m_rule.m_name, kind.GetLongName(), scopeText(), m_rule.m_priority ) );
    m_summaryText->Wrap( 480 );
}


void DIALOG_RULE_WIZARD::onPageChanging( wxWizardEvent& aEvent )
{
    if( !aEvent.GetDirection() )
        return;

    if( aEvent.GetPage() == m_typePage && !collectType() )
        aEvent.Veto();
    else if( aEvent.GetPage() == m_scopePage && !collectScope() )
        aEvent.Veto();
}


void DIALOG_RULE_WIZARD::onPageChanged( wxWizardEvent& aEvent )
{
    if( aEvent.GetPage() == m_priorityPage )
        fillPriorityTable();
    else if( aEvent.GetPage() == m_summaryPage )
        fillSummary();
}


void DIALOG_RULE_WIZARD::onFinished( wxWizardEvent& aEvent [[maybe_unused]] )
{
    m_isLaunching = m_isEditorOpen || m_launchCheck->GetValue();
}
