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

#include "drc_rule_wizard.h"

#include <algorithm>
#include <memory>

#include <base_units.h>
#include <lseq.h>
#include <lset.h>
#include <string_utils.h>

#include "drc_polygon_connect.h"
#include "drc_re_custom_rule_constraint_data.h"
#include "drc_re_loaded_rule.h"
#include "drc_re_numeric_input_constraint_data.h"
#include "drc_rule_document.h"
#include "drc_rule_editor_utils.h"


namespace
{
wxString quoteName( const wxString& aValue )
{
    return wxS( "'" ) + aValue + wxS( "'" );
}
} // namespace


bool DRC_RULE_WIZARD::CanAdd( const DRC_RULE_KIND& aKind )
{
    return !aKind.m_panelTypes.empty() && !aKind.m_isFixedRow;
}


wxString DRC_RULE_WIZARD::UniqueName( const DRC_RULE_DOCUMENT& aDocument, const DRC_RULE_KIND& aKind )
{
    if( aKind.m_panelTypes.empty() )
        return wxEmptyString;

    wxString stem = DRC_RULE_KINDS::RuleNameStem( aKind );
    wxString name;

    for( int n = 1;; ++n )
    {
        name = wxString::Format( wxS( "%s_%d" ), stem, n );

        if( !aDocument.IsRuleNameUnique( name, aKind.m_panelTypes.front(), -1 ) )
            continue;

        bool isTaken = false;

        for( const DRC_RE_LOADED_PANEL_ENTRY& entry : aDocument.Entries() )
            isTaken = isTaken || entry.ruleName == name;

        if( !isTaken )
            return name;
    }
}


DRC_RULE_SCOPES DRC_RULE_WIZARD::BuildScopes( const DRC_WIZARD_RULE& aRule )
{
    DRC_RULE_SCOPES scopes;

    switch( aRule.m_scopeChoice )
    {
    case DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD: break;

    case DRC_WIZARD_SCOPE_CHOICE::ONE_NET: scopes.m_first.m_netName = aRule.m_net; break;

    case DRC_WIZARD_SCOPE_CHOICE::FEW_NETS:
    {
        // One term, so that the scope stays a Custom Query whatever the number of nets
        wxString term;

        for( const wxString& net : aRule.m_nets )
            term += ( term.IsEmpty() ? wxString() : wxString( wxS( " || " ) ) ) + wxS( "A.NetName == " )
                    + quoteName( net );

        if( aRule.m_nets.size() == 1 )
            scopes.m_first.m_netName = aRule.m_nets.front();
        else if( !term.IsEmpty() )
            scopes.m_first.m_customTerms.push_back( wxS( "(" ) + term + wxS( ")" ) );

        break;
    }

    case DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER:
        scopes.m_first.m_netName = aRule.m_net;
        scopes.m_first.m_layer = aRule.m_layer;
        break;

    case DRC_WIZARD_SCOPE_CHOICE::NET_IN_COMPONENT:
        scopes.m_first.m_netName = aRule.m_net;
        scopes.m_first.m_customTerms.push_back( wxS( "A.memberOfFootprint(" ) + quoteName( aRule.m_component )
                                                + wxS( ")" ) );
        break;

    case DRC_WIZARD_SCOPE_CHOICE::ADVANCED:
    {
        wxString query = aRule.m_query;

        query.Trim().Trim( false );

        if( !query.IsEmpty() )
            scopes = DRC_RULE_SCOPES::Split( query );

        break;
    }
    }

    return scopes;
}


wxString DRC_RULE_WIZARD::BuildLayerSource( const DRC_WIZARD_RULE& aRule )
{
    return aRule.m_scopeChoice == DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER ? aRule.m_layer : wxString();
}


wxString DRC_RULE_WIZARD::BuildCondition( const DRC_WIZARD_RULE& aRule )
{
    return DRC_RULE_SCOPES::Join( BuildScopes( aRule ), wxEmptyString, BuildLayerSource( aRule ) );
}


int DRC_RULE_WIZARD::ClampPriority( const DRC_RULE_VIEW& aView, DRC_RULE_KIND_ID aKind, int aPriority )
{
    int documentRules = 0;

    for( int viewRow : aView.RowsOfKind( aKind ) )
    {
        if( aView.Rows()[viewRow].m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
            ++documentRules;
    }

    return std::clamp( aPriority, 1, documentRules + 1 );
}


int DRC_RULE_WIZARD::InsertionIndex( const DRC_RULE_DOCUMENT& aDocument, const DRC_RULE_VIEW& aView,
                                     DRC_RULE_KIND_ID aKind, int aPriority )
{
    std::vector<int> documentIndices; // in priority order: the highest index first

    for( int viewRow : aView.RowsOfKind( aKind ) )
    {
        const DRC_RULE_ROW& row = aView.Rows()[viewRow];

        if( row.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE && row.m_documentIndex >= 0 )
            documentIndices.push_back( row.m_documentIndex );
    }

    int priority = std::clamp( aPriority, 1, (int) documentIndices.size() + 1 );

    // The top priority goes last in the file. Any other goes where the rule it displaces now stands, which moves that
    // rule, and every one below it, one place on.
    if( priority == 1 )
        return (int) aDocument.Entries().size();

    return documentIndices[priority - 2];
}


int DRC_RULE_WIZARD::Add( DRC_RULE_DOCUMENT& aDocument, DRC_RULE_VIEW& aView, const DRC_WIZARD_RULE& aRule )
{
    const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( aRule.m_kind );

    if( !CanAdd( kind ) || aDocument.HasUnparsedText() )
        return -1;

    // A Polygon Connect Style rule is written as text, which its form edits: the spoke count's own page is one value
    bool                            isConnect = kind.m_id == DRC_RULE_KIND_ID::POLYGON_CONNECT_STYLE;
    DRC_RULE_EDITOR_CONSTRAINT_NAME panel = isConnect ? CUSTOM_RULE : kind.m_panelTypes.front();

    wxString name = aRule.m_name.IsEmpty() ? UniqueName( aDocument, kind ) : aRule.m_name;

    aView.Rebuild();

    DRC_RE_BASE_CONSTRAINT_DATA                  base( aDocument.NextId(), name );
    std::shared_ptr<DRC_RE_BASE_CONSTRAINT_DATA> data = DRC_RULE_EDITOR_UTILS::CreateConstraintData( panel, base );

    if( isConnect )
        std::dynamic_pointer_cast<DRC_RE_CUSTOM_RULE_CONSTRAINT_DATA>( data )->SetRuleText(
                DRC_POLYGON_CONNECT::DefaultBody() );
    else
        data->SetConstraintCode( DRC_RULE_EDITOR_UTILS::ConstraintToKicadDrc( panel ) );

    data->SetIsNew( false );
    data->SetComment( aRule.m_comment );

    // The kind's default value: what the board's default row holds, where there is one
    if( auto numeric = std::dynamic_pointer_cast<DRC_RE_NUMERIC_INPUT_CONSTRAINT_DATA>( data ) )
    {
        for( int viewRow : aView.RowsOfKind( kind.m_id ) )
        {
            const DRC_RULE_ROW& row = aView.Rows()[viewRow];

            if( row.m_source == DRC_RULE_ROW_SOURCE::BOARD_DEFAULT && !row.m_values.empty() )
            {
                numeric->SetNumericInputValue( pcbIUScale.IUTomm( row.m_values.front().m_value ) );
                break;
            }
        }
    }

    wxString condition = BuildCondition( aRule );
    wxString layerSource = BuildLayerSource( aRule );
    LSET     layers( data->GetLayers() );

    if( !layerSource.IsEmpty() )
    {
        wxString layerName = layerSource;
        int      layer = LSET::NameToLayer( layerName );

        if( layer >= 0 && layer != UNDEFINED_LAYER && layer != UNSELECTED_LAYER )
        {
            layers.reset();
            layers.set( (PCB_LAYER_ID) layer );
            data->SetLayers( { (PCB_LAYER_ID) layer } );
            data->SetLayerSource( layerSource );
        }
        else
        {
            layerSource = wxEmptyString;
        }
    }

    data->SetRuleCondition( condition );

    // A Polygon Connect Style rule is written whole from its text, so its scope goes into the text too; without it,
    // the rule would hold for the whole board
    if( isConnect )
    {
        auto     custom = std::dynamic_pointer_cast<DRC_RE_CUSTOM_RULE_CONSTRAINT_DATA>( data );
        wxString body = custom->GetRuleText();

        if( !layerSource.IsEmpty() )
            body << wxS( "\n(layer \"" ) << layerSource << wxS( "\")" );

        if( !condition.IsEmpty() )
            body << wxS( "\n(condition \"" ) << EscapeString( condition, CTX_QUOTED_STR ) << wxS( "\")" );

        custom->SetRuleText( body );
    }

    DRC_RE_LOADED_PANEL_ENTRY entry( panel, data, name, condition, data->GetSeverity(), layers );

    entry.layerSource = layerSource;
    entry.wasEdited = true;

    return aDocument.Insert( InsertionIndex( aDocument, aView, kind.m_id, aRule.m_priority ), entry );
}
