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


#include "panel_rule_page.h"

#include <algorithm>

#include <base_units.h>
#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_rule.h>
#include <drc/drc_rule_condition.h>
#include <drc/drc_rule_parser.h>
#include <drc/rule_editor/drc_re_base_constraint_data.h>
#include <drc/rule_editor/drc_polygon_connect.h>
#include <drc/rule_editor/drc_re_custom_rule_constraint_data.h>
#include <drc/rule_editor/drc_re_loaded_rule.h>
#include <drc/rule_editor/drc_re_numeric_input_constraint_data.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_editor_utils.h>
#include <drc/rule_editor/panel_drc_rule_editor.h>
#include <eda_units.h>
#include <ki_exception.h>
#include <pcb_edit_frame.h>
#include <pcb_io/altium/altium_pcblib_writer.h>
#include <tool/tool_manager.h>
#include <tools/drc_tool.h>
#include <widgets/ui_common.h>
#include <widgets/unit_binder.h>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/statline.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "panel_clearance_matrix.h"
#include "panel_polygon_connect.h"
#include "panel_rule_scope.h"


PANEL_RULE_PAGE::PANEL_RULE_PAGE( wxWindow* aParent, PCB_EDIT_FRAME* aFrame, DRC_RULE_DOCUMENT* aDocument,
                                  const DRC_RULE_ROW& aRow ) :
        wxScrolledWindow( aParent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL ),
        m_frame( aFrame ),
        m_document( aDocument ),
        m_row( aRow ),
        m_index( aRow.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE ? aRow.m_documentIndex : -1 )
{
    // Only the height scrolls: the form is laid out to the width it is given
    SetScrollRate( 0, 10 );

    if( m_index >= 0 && m_index < (int) m_document->Entries().size() )
        buildDocumentRulePage();
    else
        buildValuePage();

    m_isSettingUp = false;
    m_isDirty = false;
}


bool PANEL_RULE_PAGE::Layout()
{
    if( wxSizer* sizer = GetSizer() )
    {
        // The height every control needs at the width the page has now, so that the sizer never gives one less
        wxSize client = GetClientSize();
        wxSize needed = sizer->CalcMin();

        wxSize wanted( client.GetWidth(), std::max( client.GetHeight(), needed.GetHeight() ) );

        if( wanted != GetVirtualSize() )
            SetVirtualSize( wanted );
    }

    return wxScrolledWindow::Layout();
}


PANEL_RULE_PAGE::~PANEL_RULE_PAGE() = default;


wxString PANEL_RULE_PAGE::GetRuleName() const
{
    wxString name = m_nameCtrl ? m_nameCtrl->GetValue() : m_row.m_name;

    name.Trim( true ).Trim( false );
    return name;
}


void PANEL_RULE_PAGE::markDirty()
{
    if( !m_isSettingUp )
        m_isDirty = true;
}


wxString PANEL_RULE_PAGE::joinedCondition() const
{
    return DRC_RULE_SCOPES::Join( m_scopes, m_originalCondition, m_editor->GetLayerSource() );
}


static wxBoxSizer* makeHeader( wxWindow* aParent, wxTextCtrl** aName, wxTextCtrl** aComment, wxStaticText** aUniqueId,
                               wxButton** aTestButton, const wxString& aName_, bool aIsEditable )
{
    wxBoxSizer* header = new wxBoxSizer( wxHORIZONTAL );

    auto label = [&]( const wxString& aText )
    {
        header->Add( new wxStaticText( aParent, wxID_ANY, aText ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4 );
    };

    label( _( "Name" ) );
    *aName = new wxTextCtrl( aParent, wxID_ANY, aName_, wxDefaultPosition, wxSize( 180, -1 ) );
    ( *aName )->SetEditable( aIsEditable );
    header->Add( *aName, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12 );

    if( aComment )
    {
        label( _( "Comment" ) );
        *aComment = new wxTextCtrl( aParent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 240, -1 ) );
        header->Add( *aComment, 2, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12 );
    }

    label( _( "Unique ID" ) );
    *aUniqueId = new wxStaticText( aParent, wxID_ANY, wxEmptyString );
    header->Add( *aUniqueId, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12 );

    if( aTestButton )
    {
        *aTestButton = new wxButton( aParent, wxID_ANY, _( "Test Queries" ) );
        ( *aTestButton )
                ->SetToolTip( _( "Select on the board the items this rule applies to; they stay selected when "
                                 "the editor closes with OK" ) );
        header->Add( *aTestButton, 0, wxALIGN_CENTER_VERTICAL );
    }

    return header;
}


void PANEL_RULE_PAGE::buildDocumentRulePage()
{
    DRC_RE_LOADED_PANEL_ENTRY& entry = m_document->Entries()[m_index];
    const DRC_RULE_KIND&       kind = DRC_RULE_KINDS::Get( m_row.m_kind );
    BOARD*                     board = m_frame->GetBoard();
    bool                       isText = entry.panelType == CUSTOM_RULE;

    // The form edits a copy, so a value that is rejected or discarded never reaches the document
    m_draft = DRC_RULE_EDITOR_UTILS::CreateConstraintData( entry.panelType, *entry.constraintData );
    m_draft->CopyFrom( *entry.constraintData );
    m_draft->SetRuleName( entry.constraintData->GetRuleName() );

    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );

    wxButton* testButton = nullptr;
    top->Add( makeHeader( this, &m_nameCtrl, &m_commentCtrl, &m_uniqueId, &testButton, entry.ruleName, true ), 0,
              wxEXPAND | wxALL, 6 );
    m_testButton = testButton;
    m_commentCtrl->ChangeValue( m_draft->GetComment() );

    m_matchLabel = new wxStaticText( this, wxID_ANY, wxEmptyString );
    top->Add( m_matchLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6 );

    m_originalCondition = entry.condition;

    // The form first: it knows which layers the kind offers
    m_editor = new PANEL_DRC_RULE_EDITOR( this, board, entry.panelType, m_draft );
    m_editor->SetHosted(
            [this]()
            {
                return joinedCondition();
            } );
    m_editor->SetRuleNameValidationCallback(
            [this]( int, const wxString& aName )
            {
                return m_document->IsRuleNameUnique( aName, m_document->Entries()[m_index].panelType, m_index );
            } );
    m_editor->TransferDataToWindow();
    m_lastLayerChoice = m_editor->GetLayerChoice();
    m_scopes = DRC_RULE_SCOPES::Split( m_originalCondition, m_editor->GetLayerSource() );

    // A rule written as text holds its scopes in the text
    if( !isText )
    {
        wxBoxSizer* scopes = new wxBoxSizer( wxHORIZONTAL );

        if( m_scopes.m_isFullQuery )
        {
            wxStaticBoxSizer* box = new wxStaticBoxSizer( wxVERTICAL, this, _( "Full Query" ) );

            m_fullQuery = new wxTextCtrl( box->GetStaticBox(), wxID_ANY, m_scopes.m_fullQuery, wxDefaultPosition,
                                          wxSize( -1, 56 ), wxTE_MULTILINE );
            m_fullQuery->SetToolTip( _( "This rule's condition compares the two objects, or has alternatives, so it "
                                        "cannot be split into two scopes. It is kept as it is until you edit it." ) );
            box->Add( m_fullQuery, 1, wxEXPAND | wxALL, 4 );
            scopes->Add( box, 1, wxEXPAND );

            m_fullQuery->Bind( wxEVT_TEXT,
                               [this]( wxCommandEvent& aEvent )
                               {
                                   m_scopes.m_fullQuery = m_fullQuery->GetValue();
                                   markDirty();
                                   refreshNote();
                                   aEvent.Skip();
                               } );
        }
        else
        {
            m_firstScope = new PANEL_RULE_SCOPE( this, board, false );
            m_firstScope->SetLayerChoices( m_editor->GetLayerLabels() );
            m_firstScope->SetScope( m_scopes.m_first, m_lastLayerChoice - 1 );
            m_firstScope->SetChangeCallback(
                    [this]()
                    {
                        onScopeChanged( false );
                    } );
            scopes->Add( m_firstScope, 1, wxEXPAND | wxRIGHT, kind.m_isUnary ? 0 : 8 );

            if( !kind.m_isUnary )
            {
                m_secondScope = new PANEL_RULE_SCOPE( this, board, true );
                m_secondScope->SetScope( m_scopes.m_second );
                m_secondScope->SetChangeCallback(
                        [this]()
                        {
                            onScopeChanged( true );
                        } );
                scopes->Add( m_secondScope, 1, wxEXPAND );
            }
        }

        top->Add( scopes, 0, wxEXPAND | wxLEFT | wxRIGHT, 6 );
    }

    wxStaticText* constraints = new wxStaticText( this, wxID_ANY, _( "Constraints" ) );

    constraints->SetFont( constraints->GetFont().Bold() );
    top->Add( constraints, 0, wxLEFT | wxRIGHT | wxTOP, 8 );
    top->Add( new wxStaticLine( this ), 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6 );

    // A Polygon Connect Style rule, or a Power Plane one (the same with a layer clause), has its four values on a form
    // of their own above its text
    auto customData = std::dynamic_pointer_cast<DRC_RE_CUSTOM_RULE_CONSTRAINT_DATA>( m_draft );

    if( isText && customData
        && ( m_row.m_kind == DRC_RULE_KIND_ID::POLYGON_CONNECT_STYLE
             || m_row.m_kind == DRC_RULE_KIND_ID::POWER_PLANE_CONNECT_STYLE )
        && DRC_POLYGON_CONNECT::IsConnectBody( customData->GetRuleText() ) )
    {
        m_connect = new PANEL_POLYGON_CONNECT( this, m_frame );
        m_connect->SetValues( DRC_POLYGON_CONNECT::Read( customData->GetRuleText() ) );
        m_connect->SetChangeCallback(
                [this]()
                {
                    onConnectChanged();
                } );
        top->Add( m_connect, 0, wxLEFT | wxRIGHT, 6 );
    }

    top->Add( m_editor, 0, wxEXPAND | wxLEFT | wxRIGHT, 6 );

    // A Clearance rule has the matrix of clearances for each pair of kinds of object (piece R8)
    if( m_row.m_kind == DRC_RULE_KIND_ID::CLEARANCE && entry.panelType == MINIMUM_CLEARANCE && !isText
        && !DRC_CLEARANCE_MATRIX::IsCellRuleName( entry.ruleName ) )
    {
        bool hasCells = false;

        m_matrixValue = draftClearance();
        m_matrix = new PANEL_CLEARANCE_MATRIX( this, m_frame->GetUserUnits() );
        m_matrix->SetMatrix( DRC_CLEARANCE_MATRIX::Read( *m_document, m_index, m_matrixValue, &hasCells ), hasCells );
        m_matrix->SetChangeCallback(
                [this]()
                {
                    markDirty();
                    refreshNote();
                } );
        top->Add( m_matrix, 0, wxLEFT | wxRIGHT, 6 );
    }

    // Severity is KiCad's, and a rules file can set it
    wxBoxSizer* severityRow = new wxBoxSizer( wxHORIZONTAL );

    severityRow->Add( new wxStaticText( this, wxID_ANY, _( "Severity" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    m_severity = new wxChoice( this, wxID_ANY );
    m_severity->Append( _( "Error" ), (void*) (intptr_t) RPT_SEVERITY_ERROR );
    m_severity->Append( _( "Warning" ), (void*) (intptr_t) RPT_SEVERITY_WARNING );
    m_severity->Append( _( "Ignore" ), (void*) (intptr_t) RPT_SEVERITY_IGNORE );

    if( m_draft->GetSeverity() == RPT_SEVERITY_EXCLUSION )
        m_severity->Append( _( "Exclusion" ), (void*) (intptr_t) RPT_SEVERITY_EXCLUSION );

    int severityIndex = 0;

    for( unsigned i = 0; i < m_severity->GetCount(); ++i )
    {
        if( (SEVERITY) (intptr_t) m_severity->GetClientData( i ) == m_draft->GetSeverity() )
            severityIndex = (int) i;
    }

    m_severity->SetSelection( severityIndex );
    severityRow->Add( m_severity, 0, wxALIGN_CENTER_VERTICAL );
    top->Add( severityRow, 0, wxALL, 8 );

    m_note = new wxStaticText( this, wxID_ANY, wxEmptyString );
    m_note->SetFont( KIUI::GetInfoFont( this ).Italic() );
    top->Add( m_note, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    SetSizer( top );

    m_nameCtrl->Bind( wxEVT_TEXT,
                      [this]( wxCommandEvent& aEvent )
                      {
                          markDirty();
                          refreshUniqueId();
                          aEvent.Skip();
                      } );
    m_commentCtrl->Bind( wxEVT_TEXT,
                         [this]( wxCommandEvent& aEvent )
                         {
                             markDirty();
                             aEvent.Skip();
                         } );
    m_severity->Bind( wxEVT_CHOICE,
                      [this]( wxCommandEvent& aEvent )
                      {
                          m_isSeverityChanged = true;
                          markDirty();
                          aEvent.Skip();
                      } );
    m_testButton->Bind( wxEVT_BUTTON,
                        [this]( wxCommandEvent& )
                        {
                            onTestQueries();
                        } );

    // The form calls back from its own event handlers
    m_editor->SetFieldChangeCallback(
            [this]()
            {
                onFormChanged();
            } );

    refreshUniqueId();
    refreshNote();
    Layout();
    FitInside();
}


void PANEL_RULE_PAGE::buildValuePage()
{
    const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( m_row.m_kind );
    BOARD*               board = m_frame->GetBoard();

    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );

    top->Add( makeHeader( this, &m_nameCtrl, nullptr, &m_uniqueId, nullptr, m_row.m_name, false ), 0, wxEXPAND | wxALL,
              6 );

    wxBoxSizer* scopes = new wxBoxSizer( wxHORIZONTAL );

    m_firstScope = new PANEL_RULE_SCOPE( this, board, false );
    m_firstScope->SetScope( m_row.m_scopes.m_first );
    m_firstScope->SetReadOnly( true );
    scopes->Add( m_firstScope, 1, wxEXPAND | wxRIGHT, kind.m_isUnary ? 0 : 8 );

    if( !kind.m_isUnary )
    {
        m_secondScope = new PANEL_RULE_SCOPE( this, board, true );
        m_secondScope->SetScope( m_row.m_scopes.m_second );
        m_secondScope->SetReadOnly( true );
        scopes->Add( m_secondScope, 1, wxEXPAND );
    }

    top->Add( scopes, 0, wxEXPAND | wxLEFT | wxRIGHT, 6 );

    wxStaticText* constraints = new wxStaticText( this, wxID_ANY, _( "Constraints" ) );

    constraints->SetFont( constraints->GetFont().Bold() );
    top->Add( constraints, 0, wxLEFT | wxRIGHT | wxTOP, 8 );
    top->Add( new wxStaticLine( this ), 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6 );

    // Where the value lives, and the value
    m_note = new wxStaticText( this, wxID_ANY, m_row.m_sourceNote );
    m_note->SetFont( KIUI::GetInfoFont( this ).Italic() );
    top->Add( m_note, 0, wxALL, 8 );

    for( const DRC_RULE_ROW_VALUE& value : m_row.m_values )
    {
        wxBoxSizer*   line = new wxBoxSizer( wxHORIZONTAL );
        wxStaticText* label = new wxStaticText( this, wxID_ANY, value.m_attribute );
        wxTextCtrl*   text = new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 110, -1 ) );
        wxStaticText* units = new wxStaticText( this, wxID_ANY, wxEmptyString );

        line->Add( label, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
        line->Add( text, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4 );
        line->Add( units, 0, wxALIGN_CENTER_VERTICAL );
        top->Add( line, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8 );

        auto binder = std::make_unique<UNIT_BINDER>( m_frame, label, text, units );

        binder->SetValue( value.m_value );
        text->Bind( wxEVT_TEXT,
                    [this]( wxCommandEvent& aEvent )
                    {
                        markDirty();
                        aEvent.Skip();
                    } );

        m_valueCtrls.push_back( text );
        m_valueBinders.push_back( std::move( binder ) );
    }

    SetSizer( top );
    refreshUniqueId();
    Layout();
    FitInside();
}


void PANEL_RULE_PAGE::onScopeChanged( bool aIsSecond )
{
    if( m_isSettingUp )
        return;

    if( aIsSecond )
    {
        m_scopes.m_second = m_secondScope->GetScope();
    }
    else
    {
        // The first object's layer is the rule's layer: the form's selector is the one place it is held
        if( m_firstScope->UsesLayer() )
            m_editor->SetLayerChoice( m_firstScope->GetLayerIndex() + 1 );
        else if( m_firstScope->GetChoice() != DRC_SCOPE_CHOICE::CUSTOM_QUERY || m_firstScope->IsWithinArea() )
            m_editor->SetLayerChoice( 0 );

        m_lastLayerChoice = m_editor->GetLayerChoice();

        wxString source = m_editor->GetLayerSource();

        m_scopes.m_first = m_firstScope->GetScope();
        m_scopes.m_first.m_layer = source.IsEmpty() ? std::nullopt : std::optional<wxString>( source );
    }

    refreshUniqueId();
    markDirty();
    refreshNote();
}


void PANEL_RULE_PAGE::onFormChanged()
{
    if( m_isSettingUp )
        return;

    int choice = m_editor->GetLayerChoice();

    // The layer is the first object's: the pane follows the form's selector
    if( choice != m_lastLayerChoice )
    {
        m_lastLayerChoice = choice;

        wxString source = m_editor->GetLayerSource();

        m_scopes.m_first.m_layer = source.IsEmpty() ? std::nullopt : std::optional<wxString>( source );

        if( m_firstScope )
            m_firstScope->SetScope( m_scopes.m_first, choice - 1 );

        refreshUniqueId();
    }

    refreshMatrix();
    refreshConnect();
    markDirty();
    refreshNote();
}


/// The text of a rule shown on the connect form, as the editor holds it now
wxString PANEL_RULE_PAGE::connectBody()
{
    m_editor->SetRuleIdentity( GetRuleName(), m_commentCtrl->GetValue() );
    m_editor->TransferDataFromWindow();

    auto custom = std::dynamic_pointer_cast<DRC_RE_CUSTOM_RULE_CONSTRAINT_DATA>( m_draft );

    return custom ? custom->GetRuleText() : wxString();
}


/// The text was typed in: the form shows what it says
void PANEL_RULE_PAGE::refreshConnect()
{
    if( !m_connect || m_isSyncingConnect )
        return;

    m_isSyncingConnect = true;
    m_connect->SetValues( DRC_POLYGON_CONNECT::Read( connectBody() ) );
    m_isSyncingConnect = false;
}


/// A value of the form was changed: the text takes it, and keeps everything else it says
void PANEL_RULE_PAGE::onConnectChanged()
{
    if( m_isSettingUp || m_isSyncingConnect )
        return;

    m_isSyncingConnect = true;

    wxString body = DRC_POLYGON_CONNECT::Write( connectBody(), m_connect->GetValues() );

    std::dynamic_pointer_cast<DRC_RE_CUSTOM_RULE_CONSTRAINT_DATA>( m_draft )->SetRuleText( body );
    m_editor->TransferDataToWindow();
    m_editor->SetRuleIdentity( GetRuleName(), m_commentCtrl->GetValue() );
    m_isSyncingConnect = false;

    markDirty();
    refreshNote();
}


/// The clearance the form holds, in internal units
int PANEL_RULE_PAGE::draftClearance()
{
    auto* numeric = dynamic_cast<DRC_RE_NUMERIC_INPUT_CONSTRAINT_DATA*>( m_draft.get() );

    return numeric ? pcbIUScale.mmToIU( numeric->GetNumericInputValue() ) : 0;
}


/// Typing the rule's value fills every cell of the matrix, as in Altium
void PANEL_RULE_PAGE::refreshMatrix()
{
    if( !m_matrix )
        return;

    m_editor->SetRuleIdentity( GetRuleName(), m_commentCtrl->GetValue() );
    m_editor->TransferDataFromWindow();

    int value = draftClearance();

    if( value > 0 && value != m_matrixValue )
    {
        m_matrixValue = value;
        m_matrix->SetRuleValue( value );
    }
}


void PANEL_RULE_PAGE::refreshUniqueId()
{
    if( !m_uniqueId )
        return;

    wxString first = m_scopes.m_isFullQuery ? m_scopes.m_fullQuery : m_scopes.m_first.Text();
    wxString second = m_scopes.m_isFullQuery ? wxString( wxS( "All" ) ) : m_scopes.m_second.Text( true );

    if( m_index < 0 )
    {
        first = m_row.m_firstScopeText;
        second = m_row.m_secondScopeText.IsEmpty() ? wxString( wxS( "All" ) ) : m_row.m_secondScopeText;
    }

    m_uniqueId->SetLabel( ALTIUM_PCBLIB_WRITER::RuleUniqueId( GetRuleName(), first, second ) );
}


void PANEL_RULE_PAGE::refreshNote()
{
    if( !m_note || m_index < 0 )
        return;

    DRC_CONSTRAINT_T type = NULL_CONSTRAINT;
    wxString         name;
    int              boardMinimum = 0;

    BOARD_DESIGN_SETTINGS& settings = m_frame->GetBoard()->GetDesignSettings();

    if( m_row.m_kind == DRC_RULE_KIND_ID::CLEARANCE )
    {
        type = CLEARANCE_CONSTRAINT;
        name = _( "Board minimum clearance" );
        boardMinimum = settings.m_MinClearance;
    }
    else if( m_row.m_kind == DRC_RULE_KIND_ID::HOLE_CLEARANCE )
    {
        type = HOLE_CLEARANCE_CONSTRAINT;
        name = _( "Board minimum hole clearance" );
        boardMinimum = settings.m_HoleClearance;
    }
    else
    {
        m_note->SetLabel( wxEmptyString );
        return;
    }

    EDA_UNITS units = m_frame->GetUserUnits();
    auto      show = [&]( int aValue )
    {
        return EDA_UNIT_UTILS::UI::StringFromValue( pcbIUScale, units, aValue, true );
    };

    // The form writes the rule the way it would be saved, so the note reads what is typed now
    m_editor->SetRuleIdentity( GetRuleName(), m_commentCtrl->GetValue() );
    m_editor->TransferDataFromWindow();

    std::optional<int> value = DRC_RULE_VIEW::MinimumOf( m_draft->GetGeneratedRule(), type );

    // The cells of the matrix are rules too, and a cell under the board minimum lowers it as well
    if( value && m_matrix && m_matrix->IsAdvanced() )
    {
        for( const DRC_CLEARANCE_MATRIX::GROUP& group : m_matrix->GetMatrix().Groups( *value ) )
            value = std::min( *value, group.m_value );
    }

    if( value && *value < boardMinimum )
        m_note->SetLabel( wxString::Format( _( "%s is %s; it is lowered to %s on Apply." ), name, show( boardMinimum ),
                                            show( *value ) ) );
    else
        m_note->SetLabel( wxString::Format( _( "%s is %s." ), name, show( boardMinimum ) ) );

    m_note->SetToolTip( m_note->GetLabel() );
}


bool PANEL_RULE_PAGE::Commit( wxString* aError, std::vector<std::pair<size_t, int>>* aValueEdits )
{
    if( !m_isDirty )
        return true;

    if( m_index < 0 )
    {
        std::vector<std::pair<size_t, int>> edits;

        for( size_t i = 0; i < m_valueBinders.size(); ++i )
        {
            int value = m_valueBinders[i]->GetIntValue();

            if( value <= 0 )
            {
                if( aError )
                    *aError = wxString::Format( _( "%s must be larger than zero." ), m_row.m_values[i].m_attribute );

                return false;
            }

            if( value != m_row.m_values[i].m_value )
                edits.push_back( { i, value } );
        }

        if( aValueEdits )
            *aValueEdits = edits;

        for( size_t i = 0; i < m_valueBinders.size(); ++i )
            m_row.m_values[i].m_value = m_valueBinders[i]->GetIntValue();

        m_isDirty = false;
        return true;
    }

    DRC_RE_LOADED_PANEL_ENTRY& entry = m_document->Entries()[m_index];

    m_editor->SetRuleIdentity( GetRuleName(), m_commentCtrl->GetValue() );

    if( !m_editor->ValidateRule() )
    {
        if( aError )
        {
            *aError = m_editor->GetValidationMessage();
            aError->Replace( wxS( "\n" ), wxS( " " ) );
            aError->Trim();
        }

        return false;
    }

    m_editor->TransferDataFromWindow();

    if( m_isSeverityChanged )
        m_draft->SetSeverity( (SEVERITY) (intptr_t) m_severity->GetClientData( m_severity->GetSelection() ) );

    std::shared_ptr<DRC_RE_BASE_CONSTRAINT_DATA> data = entry.constraintData;

    data->CopyFrom( *m_draft );
    data->SetRuleName( m_draft->GetRuleName() );

    DRC_RE_LOADED_PANEL_ENTRY edited = entry;

    edited.ruleName = data->GetRuleName();
    edited.condition = data->GetRuleCondition();
    edited.layerCondition = LSET( data->GetLayers() );
    edited.layerSource = data->GetLayerSource();
    edited.severity = data->GetSeverity();

    // The cells are the rules named after this one and scoped like it: find them before it is renamed or re-scoped
    std::vector<int> oldCells;

    if( m_matrix )
        oldCells = DRC_CLEARANCE_MATRIX::FindRules( *m_document, m_index );

    m_document->UpdateEntry( m_index, edited );

    if( m_matrix )
    {
        DRC_CLEARANCE_MATRIX matrix = m_matrix->GetMatrix();

        m_index = DRC_CLEARANCE_MATRIX::Write( *m_document, m_index, oldCells,
                                               m_matrix->IsAdvanced() ? &matrix : nullptr, draftClearance() );
    }

    // What is on the page now is what the document holds
    m_originalCondition = edited.condition;
    m_scopes = DRC_RULE_SCOPES::Split( m_originalCondition, m_editor->GetLayerSource() );
    m_isDirty = false;
    m_isSeverityChanged = false;
    return true;
}


void PANEL_RULE_PAGE::onTestQueries()
{
    m_matches.clear();

    m_editor->SetRuleIdentity( GetRuleName(), m_commentCtrl->GetValue() );
    m_editor->TransferDataFromWindow();

    wxString ruleText = m_draft->GetGeneratedRule();
    int      count = 0;
    bool     doesCompile = true;

    std::shared_ptr<DRC_RULE> rule;

    if( !ruleText.IsEmpty() )
    {
        try
        {
            std::vector<std::shared_ptr<DRC_RULE>> rules;
            DRC_RULES_PARSER                       parser( wxS( "(version 2)\n" ) + ruleText, wxS( "Test Queries" ) );

            parser.Parse( rules, nullptr );

            if( !rules.empty() )
            {
                rule = rules[0];

                if( rule->m_Condition && !rule->m_Condition->GetExpression().IsEmpty()
                    && !rule->m_Condition->Compile( nullptr ) )
                {
                    doesCompile = false;
                }
            }
        }
        catch( const PARSE_ERROR& )
        {
            doesCompile = false;
        }
        catch( const IO_ERROR& )
        {
            doesCompile = false;
        }
    }

    if( doesCompile && rule )
    {
        DRC_TOOL* drcTool = m_frame->GetToolManager()->GetTool<DRC_TOOL>();

        for( BOARD_ITEM* item : drcTool->GetDRCEngine()->GetItemsMatchingRule( rule, nullptr ) )
        {
            switch( item->Type() )
            {
            case PCB_NETINFO_T:
            case PCB_GENERATOR_T:
            case PCB_GROUP_T: continue;

            default: m_matches.push_back( item );
            }
        }

        count = (int) m_matches.size();
    }

    if( !doesCompile )
        m_matchLabel->SetLabel( _( "The rule does not compile." ) );
    else if( count == 0 )
        m_matchLabel->SetLabel( _( "No board items match." ) );
    else
        m_matchLabel->SetLabel(
                wxString::Format( wxPLURAL( "%d board item matches.", "%d board items match.", count ), count ) );

    Layout();

    if( m_matchesCallback )
        m_matchesCallback( m_matches );
}
