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


#include "panel_rule_scope.h"

#include "dialog_query_helper.h"

#include <algorithm>

#include <board.h>
#include <board_design_settings.h>
#include <lset.h>
#include <netclass.h>
#include <netinfo.h>
#include <project/net_settings.h>
#include <zone.h>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/regex.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/textctrl.h>


PANEL_RULE_SCOPE::PANEL_RULE_SCOPE( wxWindow* aParent, BOARD* aBoard, bool aIsSecond ) :
        wxPanel( aParent, wxID_ANY ),
        m_board( aBoard ),
        m_isSecond( aIsSecond )
{
    wxBoxSizer* outer = new wxBoxSizer( wxVERTICAL );

    m_box = new wxStaticBoxSizer( wxVERTICAL, this,
                                  aIsSecond ? _( "Where The Second Object Matches" )
                                            : _( "Where The First Object Matches" ) );
    wxWindow* parent = m_box->GetStaticBox();

    m_choiceCtrl = new wxChoice( parent, wxID_ANY );
    m_choiceCtrl->SetToolTip( _( "What this object of the rule has to be" ) );
    m_box->Add( m_choiceCtrl, 0, wxEXPAND | wxALL, 4 );

    m_valueSizer = new wxBoxSizer( wxHORIZONTAL );

    m_netCtrl = new wxComboBox( parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, nullptr,
                                wxCB_DROPDOWN );
    m_netCtrl->SetToolTip( _( "A net, by name" ) );
    m_classCtrl = new wxComboBox( parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, nullptr,
                                  wxCB_DROPDOWN );
    m_classCtrl->SetToolTip( _( "A net class" ) );
    m_layerCtrl = new wxChoice( parent, wxID_ANY );
    m_layerCtrl->SetToolTip( aIsSecond ? _( "A layer the object is on" ) : _( "The layer the rule applies on" ) );
    m_areaCtrl = new wxComboBox( parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, nullptr,
                                 wxCB_DROPDOWN );
    m_areaCtrl->SetToolTip( _( "A rule area, by name" ) );

    for( wxWindow* control :
         { (wxWindow*) m_netCtrl, (wxWindow*) m_classCtrl, (wxWindow*) m_layerCtrl, (wxWindow*) m_areaCtrl } )
        m_valueSizer->Add( control, 1, wxEXPAND | wxRIGHT | wxBOTTOM, 4 );

    m_box->Add( m_valueSizer, 0, wxEXPAND | wxLEFT, 4 );

    m_customCtrl =
            new wxTextCtrl( parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( -1, 56 ), wxTE_MULTILINE );
    m_customCtrl->SetToolTip( _( "A query in the rule language, for example A.Type == 'Track'" ) );
    m_box->Add( m_customCtrl, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4 );

    m_helperButton = new wxButton( parent, wxID_ANY, _( "Query Helper..." ) );
    m_helperButton->SetToolTip( _( "Build the query from the functions, fields and objects the rules know, or convert "
                                   "an Altium query" ) );
    m_box->Add( m_helperButton, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4 );
    m_helperButton->Bind( wxEVT_BUTTON, &PANEL_RULE_SCOPE::onQueryHelper, this );

    outer->Add( m_box, 1, wxEXPAND );
    SetSizer( outer );

    if( m_board )
    {
        wxArrayString nets;

        for( NETINFO_ITEM* net : m_board->GetNetInfo() )
        {
            if( net->GetNetCode() > 0 && !net->GetNetname().IsEmpty() )
                nets.Add( net->GetNetname() );
        }

        nets.Sort();
        m_netCtrl->Append( nets );

        wxArrayString classes;

        if( std::shared_ptr<NET_SETTINGS> settings = m_board->GetDesignSettings().m_NetSettings )
        {
            classes.Add( settings->GetDefaultNetclass()->GetName() );

            for( const auto& [name, netClass] : settings->GetNetclasses() )
                classes.Add( name );
        }

        m_classCtrl->Append( classes );

        wxArrayString areas;

        for( ZONE* zone : m_board->Zones() )
        {
            if( zone->GetIsRuleArea() && !zone->GetZoneName().IsEmpty() && areas.Index( zone->GetZoneName() ) < 0 )
                areas.Add( zone->GetZoneName() );
        }

        areas.Sort();
        m_areaCtrl->Append( areas );
    }

    if( aIsSecond && m_board )
    {
        for( PCB_LAYER_ID layer : m_board->GetEnabledLayers().UIOrder() )
            m_layerLabels.push_back( LSET::Name( layer ) );

        for( const wxString& label : m_layerLabels )
            m_layerCtrl->Append( label );
    }

    rebuildChoices();
    selectChoice( DRC_SCOPE_CHOICE::ALL, false );

    m_choiceCtrl->Bind( wxEVT_CHOICE, &PANEL_RULE_SCOPE::onChoice, this );
    m_netCtrl->Bind( wxEVT_TEXT, &PANEL_RULE_SCOPE::onValueChanged, this );
    m_netCtrl->Bind( wxEVT_COMBOBOX, &PANEL_RULE_SCOPE::onValueChanged, this );
    m_classCtrl->Bind( wxEVT_TEXT, &PANEL_RULE_SCOPE::onValueChanged, this );
    m_classCtrl->Bind( wxEVT_COMBOBOX, &PANEL_RULE_SCOPE::onValueChanged, this );
    m_layerCtrl->Bind( wxEVT_CHOICE, &PANEL_RULE_SCOPE::onValueChanged, this );
    m_areaCtrl->Bind( wxEVT_TEXT, &PANEL_RULE_SCOPE::onValueChanged, this );
    m_areaCtrl->Bind( wxEVT_COMBOBOX, &PANEL_RULE_SCOPE::onValueChanged, this );
    m_customCtrl->Bind( wxEVT_TEXT, &PANEL_RULE_SCOPE::onValueChanged, this );
}


void PANEL_RULE_SCOPE::rebuildChoices()
{
    m_choices.clear();
    m_choices.push_back( { _( "All" ), DRC_SCOPE_CHOICE::ALL, false } );
    m_choices.push_back( { _( "Net" ), DRC_SCOPE_CHOICE::NET, false } );
    m_choices.push_back( { _( "Net Class" ), DRC_SCOPE_CHOICE::NET_CLASS, false } );

    // A kind whose rule has no layer clause offers no first-object layer
    if( m_isSecond || !m_layerLabels.empty() )
    {
        m_choices.push_back( { _( "Layer" ), DRC_SCOPE_CHOICE::LAYER, false } );
        m_choices.push_back( { _( "Net And Layer" ), DRC_SCOPE_CHOICE::NET_AND_LAYER, false } );
    }

    m_choices.push_back( { _( "Custom Query" ), DRC_SCOPE_CHOICE::CUSTOM_QUERY, false } );
    m_choices.push_back( { _( "Within Area" ), DRC_SCOPE_CHOICE::CUSTOM_QUERY, true } );

    m_choiceCtrl->Clear();

    for( const CHOICE_ENTRY& entry : m_choices )
        m_choiceCtrl->Append( entry.m_label );
}


void PANEL_RULE_SCOPE::SetLayerChoices( const std::vector<wxString>& aLabels )
{
    if( m_isSecond )
        return;

    m_layerLabels = aLabels;
    m_layerCtrl->Clear();

    for( const wxString& label : m_layerLabels )
        m_layerCtrl->Append( label );

    if( !m_layerLabels.empty() )
        m_layerCtrl->SetSelection( 0 );

    rebuildChoices();
    selectChoice( m_choice, m_isArea );
}


void PANEL_RULE_SCOPE::selectChoice( DRC_SCOPE_CHOICE aChoice, bool aIsArea )
{
    m_choice = aChoice;
    m_isArea = aIsArea;

    int index = 0;

    for( size_t i = 0; i < m_choices.size(); ++i )
    {
        if( m_choices[i].m_choice == aChoice && m_choices[i].m_isArea == aIsArea )
            index = (int) i;
    }

    // A choice the pane does not offer (a layer on a rule with no layer) is a custom query
    if( m_choices[index].m_choice != aChoice || m_choices[index].m_isArea != aIsArea )
    {
        m_choice = DRC_SCOPE_CHOICE::CUSTOM_QUERY;
        m_isArea = false;

        for( size_t i = 0; i < m_choices.size(); ++i )
        {
            if( m_choices[i].m_choice == m_choice && !m_choices[i].m_isArea )
                index = (int) i;
        }
    }

    m_choiceCtrl->SetSelection( index );
    showControls();
}


void PANEL_RULE_SCOPE::showControls()
{
    bool hasNet = m_choice == DRC_SCOPE_CHOICE::NET || m_choice == DRC_SCOPE_CHOICE::NET_AND_LAYER;
    bool hasClass = m_choice == DRC_SCOPE_CHOICE::NET_CLASS;
    bool hasLayer = m_choice == DRC_SCOPE_CHOICE::LAYER || m_choice == DRC_SCOPE_CHOICE::NET_AND_LAYER;
    bool hasArea = m_isArea;
    bool hasCustom = m_choice == DRC_SCOPE_CHOICE::CUSTOM_QUERY && !m_isArea;

    m_netCtrl->Show( hasNet );
    m_classCtrl->Show( hasClass );
    m_layerCtrl->Show( hasLayer );
    m_areaCtrl->Show( hasArea );
    m_customCtrl->Show( hasCustom );

    m_box->Show( m_customCtrl, hasCustom );
    m_box->Show( m_helperButton, hasCustom );
    m_box->Layout();
    Layout();
}


void PANEL_RULE_SCOPE::onQueryHelper( wxCommandEvent& aEvent [[maybe_unused]] )
{
    DIALOG_QUERY_HELPER dialog( this, m_board, m_isSecond ? wxS( "B" ) : wxS( "A" ), m_customCtrl->GetValue() );

    if( dialog.ShowModal() == wxID_OK )
        m_customCtrl->SetValue( dialog.GetQuery() );
}


bool PANEL_RULE_SCOPE::UsesLayer() const
{
    return m_choice == DRC_SCOPE_CHOICE::LAYER || m_choice == DRC_SCOPE_CHOICE::NET_AND_LAYER;
}


int PANEL_RULE_SCOPE::GetLayerIndex() const
{
    if( !UsesLayer() || m_layerLabels.empty() )
        return -1;

    return std::max( 0, m_layerCtrl->GetSelection() );
}


wxString PANEL_RULE_SCOPE::areaTerm() const
{
    return wxString( m_isSecond ? wxS( "B" ) : wxS( "A" ) ) + wxS( ".insideArea('" ) + m_areaCtrl->GetValue()
           + wxS( "')" );
}


wxString PANEL_RULE_SCOPE::customTermsText( const DRC_RULE_SCOPE& aScope ) const
{
    wxString text;

    for( const wxString& term : aScope.ConditionTerms( m_isSecond ) )
        text += ( text.IsEmpty() ? wxS( "" ) : wxS( " && " ) ) + term;

    return text;
}


void PANEL_RULE_SCOPE::SetScope( const DRC_RULE_SCOPE& aScope, int aLayerIndex )
{
    m_isSettingScope = true;

    DRC_SCOPE_CHOICE choice = aScope.Choice();
    bool             isArea = false;
    wxString         area;

    // A lone insideArea() term is the Within Area choice, which KiCad's rules already use
    if( choice == DRC_SCOPE_CHOICE::CUSTOM_QUERY && aScope.m_customTerms.size() == 1 && !aScope.m_netName
        && !aScope.m_netClass && !aScope.m_layer )
    {
        wxRegEx pattern( wxS( "^[[:space:]]*[AB]\\.insideArea\\([[:space:]]*'([^']*)'[[:space:]]*\\)[[:space:]]*$" ),
                         wxRE_ADVANCED );

        if( pattern.Matches( aScope.m_customTerms.front() ) )
        {
            isArea = true;
            area = pattern.GetMatch( aScope.m_customTerms.front(), 1 );
        }
    }

    if( aScope.m_netName )
        m_netCtrl->ChangeValue( *aScope.m_netName );
    else
        m_netCtrl->ChangeValue( wxEmptyString );

    m_classCtrl->ChangeValue( aScope.m_netClass ? *aScope.m_netClass : wxString() );
    m_areaCtrl->ChangeValue( area );

    int layerIndex = -1;

    if( m_isSecond && aScope.m_layer )
    {
        for( size_t i = 0; i < m_layerLabels.size(); ++i )
        {
            if( m_layerLabels[i] == *aScope.m_layer )
                layerIndex = (int) i;
        }

        // A layer the board does not have is kept, so the rule is not rewritten behind the user's back
        if( layerIndex < 0 )
        {
            m_layerLabels.push_back( *aScope.m_layer );
            m_layerCtrl->Append( *aScope.m_layer );
            layerIndex = (int) m_layerLabels.size() - 1;
        }
    }
    else if( !m_isSecond )
    {
        layerIndex = aLayerIndex;
    }

    if( layerIndex >= 0 && layerIndex < (int) m_layerCtrl->GetCount() )
        m_layerCtrl->SetSelection( layerIndex );
    else if( m_layerCtrl->GetCount() > 0 )
        m_layerCtrl->SetSelection( 0 );

    // The query a custom choice shows is the terms of the scope, verbatim
    DRC_RULE_SCOPE custom = aScope;

    custom.m_layer.reset();
    m_customCtrl->ChangeValue( choice == DRC_SCOPE_CHOICE::CUSTOM_QUERY && !isArea ? customTermsText( custom )
                                                                                   : wxString() );

    selectChoice( choice, isArea );
    m_isSettingScope = false;
}


DRC_RULE_SCOPE PANEL_RULE_SCOPE::GetScope() const
{
    DRC_RULE_SCOPE scope;

    auto layerName = [&]() -> std::optional<wxString>
    {
        int index = m_layerCtrl->GetSelection();

        if( index < 0 || index >= (int) m_layerLabels.size() )
            return std::nullopt;

        return m_layerLabels[index];
    };

    if( m_isArea )
    {
        scope.m_customTerms.push_back( areaTerm() );
        return scope;
    }

    switch( m_choice )
    {
    case DRC_SCOPE_CHOICE::ALL: break;
    case DRC_SCOPE_CHOICE::NET: scope.m_netName = m_netCtrl->GetValue(); break;
    case DRC_SCOPE_CHOICE::NET_CLASS: scope.m_netClass = m_classCtrl->GetValue(); break;
    case DRC_SCOPE_CHOICE::LAYER: scope.m_layer = layerName(); break;

    case DRC_SCOPE_CHOICE::NET_AND_LAYER:
        scope.m_netName = m_netCtrl->GetValue();
        scope.m_layer = layerName();
        break;

    case DRC_SCOPE_CHOICE::CUSTOM_QUERY:
    {
        wxString query = m_customCtrl->GetValue();

        query.Trim().Trim( false );

        // Joined to the other side's terms by &&, an alternative has to stay together
        if( query.Contains( wxS( "||" ) ) && !( query.StartsWith( wxS( "(" ) ) && query.EndsWith( wxS( ")" ) ) ) )
            query = wxS( "(" ) + query + wxS( ")" );

        if( !query.IsEmpty() )
            scope.m_customTerms.push_back( query );

        break;
    }
    }

    return scope;
}


void PANEL_RULE_SCOPE::SetReadOnly( bool aReadOnly )
{
    m_isReadOnly = aReadOnly;

    for( wxWindow* control :
         { (wxWindow*) m_choiceCtrl, (wxWindow*) m_netCtrl, (wxWindow*) m_classCtrl, (wxWindow*) m_layerCtrl,
           (wxWindow*) m_areaCtrl, (wxWindow*) m_customCtrl, (wxWindow*) m_helperButton } )
        control->Enable( !aReadOnly );
}


void PANEL_RULE_SCOPE::onChoice( wxCommandEvent& aEvent [[maybe_unused]] )
{
    int index = m_choiceCtrl->GetSelection();

    if( index < 0 || index >= (int) m_choices.size() )
        return;

    DRC_RULE_SCOPE before = GetScope();

    m_choice = m_choices[index].m_choice;
    m_isArea = m_choices[index].m_isArea;

    // A value the new choice needs starts as something the board has
    if( m_netCtrl->GetValue().IsEmpty() && m_netCtrl->GetCount() > 0
        && ( m_choice == DRC_SCOPE_CHOICE::NET || m_choice == DRC_SCOPE_CHOICE::NET_AND_LAYER ) )
        m_netCtrl->ChangeValue( m_netCtrl->GetString( 0 ) );

    if( m_classCtrl->GetValue().IsEmpty() && m_classCtrl->GetCount() > 0 && m_choice == DRC_SCOPE_CHOICE::NET_CLASS )
        m_classCtrl->ChangeValue( m_classCtrl->GetString( 0 ) );

    if( m_areaCtrl->GetValue().IsEmpty() && m_areaCtrl->GetCount() > 0 && m_isArea )
        m_areaCtrl->ChangeValue( m_areaCtrl->GetString( 0 ) );

    if( m_layerCtrl->GetSelection() < 0 && m_layerCtrl->GetCount() > 0 )
        m_layerCtrl->SetSelection( 0 );

    // Going to a custom query keeps what the scope said, as a query to edit
    if( m_choice == DRC_SCOPE_CHOICE::CUSTOM_QUERY && !m_isArea && m_customCtrl->GetValue().IsEmpty() )
    {
        DRC_RULE_SCOPE shown = before;

        shown.m_layer.reset();
        m_customCtrl->ChangeValue( customTermsText( shown ) );
    }

    showControls();
    notifyChanged();
    GetParent()->Layout();
}


void PANEL_RULE_SCOPE::onValueChanged( wxCommandEvent& aEvent )
{
    aEvent.Skip();
    notifyChanged();
}


void PANEL_RULE_SCOPE::notifyChanged()
{
    if( !m_isSettingScope && m_changed )
        m_changed();
}
