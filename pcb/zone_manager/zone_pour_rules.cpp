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

#include "zone_pour_rules.h"

#include <memory>

#include <wx/intl.h>

#include <base_units.h>
#include <drc/rule_editor/drc_polygon_connect.h>
#include <drc/rule_editor/drc_re_custom_rule_constraint_data.h>
#include <drc/rule_editor/drc_re_loaded_rule.h>
#include <drc/rule_editor/drc_re_numeric_input_constraint_data.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_kinds.h>
#include <drc/rule_editor/drc_rule_view.h>
#include <drc/rule_editor/drc_rule_wizard.h>
#include <zone.h>


namespace POLYGON_POURS
{

namespace
{
    /// The name or class the rule picks the pour by
    wxString scopeValue( const ZONE& aPour, RULE_SCOPE aScope )
    {
        return aScope == RULE_SCOPE::THIS_POUR ? aPour.GetZoneName() : aPour.GetPourClass();
    }


    /// Add the rule through the Rule Wizard's own path, as a rule of the highest priority of its kind
    int addRule( DRC_RULE_DOCUMENT& aDocument, DRC_RULE_VIEW& aView, const ZONE& aPour, RULE_SCOPE aScope,
                 DRC_RULE_KIND_ID aKind, const wxString& aWhat )
    {
        const wxString condition = PourRuleCondition( aPour, aScope );

        if( condition.IsEmpty() )
            return -1;

        DRC_WIZARD_RULE rule;

        rule.m_kind = aKind;
        rule.m_name = PourRuleName( aDocument, aPour, aScope, aWhat );
        rule.m_comment = aScope == RULE_SCOPE::THIS_POUR
                                 ? wxString::Format( _( "Made by the Polygon Pour Manager for the pour %s" ),
                                                     scopeValue( aPour, aScope ) )
                                 : wxString::Format( _( "Made by the Polygon Pour Manager for the pour class %s" ),
                                                     scopeValue( aPour, aScope ) );
        rule.m_scopeChoice = DRC_WIZARD_SCOPE_CHOICE::ADVANCED;
        rule.m_query = condition;
        rule.m_priority = 1;

        return DRC_RULE_WIZARD::Add( aDocument, aView, rule );
    }
} // namespace


wxString PourRuleCondition( const ZONE& aPour, RULE_SCOPE aScope )
{
    const wxString value = scopeValue( aPour, aScope );

    if( value.IsEmpty() || value.Contains( wxS( "'" ) ) || value.Contains( wxS( "\"" ) ) )
        return wxString();

    if( aScope == RULE_SCOPE::THIS_POUR )
        return wxString::Format( wxS( "A.Type == 'Zone' && A.Name == '%s'" ), value );

    return wxString::Format( wxS( "A.Type == 'Zone' && A.customProperty('kictium_pour_class') == '%s'" ), value );
}


wxString PourRuleName( const DRC_RULE_DOCUMENT& aDocument, const ZONE& aPour, RULE_SCOPE aScope, const wxString& aWhat )
{
    wxString base = aScope == RULE_SCOPE::THIS_POUR ? wxS( "Pour_" ) : wxS( "PourClass_" );

    base << scopeValue( aPour, aScope ) << wxS( "_" ) << aWhat;
    base.Replace( wxS( " " ), wxS( "_" ) );

    for( const DRC_RE_LOADED_PANEL_ENTRY& entry : aDocument.Entries() )
    {
        if( entry.ruleName == base )
            return aDocument.UniqueRuleName( base );
    }

    return base;
}


int AddPourClearanceRule( DRC_RULE_DOCUMENT& aDocument, DRC_RULE_VIEW& aView, const ZONE& aPour, RULE_SCOPE aScope,
                          int aClearance )
{
    const int index = addRule( aDocument, aView, aPour, aScope, DRC_RULE_KIND_ID::CLEARANCE, wxS( "Clearance" ) );

    if( index < 0 )
        return index;

    DRC_RE_LOADED_PANEL_ENTRY entry = aDocument.Entries()[index];

    if( auto numeric = std::dynamic_pointer_cast<DRC_RE_NUMERIC_INPUT_CONSTRAINT_DATA>( entry.constraintData ) )
    {
        numeric->SetNumericInputValue( pcbIUScale.IUTomm( aClearance ) );
        aDocument.UpdateEntry( index, entry );
    }

    return index;
}


int AddPourConnectStyleRule( DRC_RULE_DOCUMENT& aDocument, DRC_RULE_VIEW& aView, const ZONE& aPour, RULE_SCOPE aScope,
                             const wxString& aStyle )
{
    const int index =
            addRule( aDocument, aView, aPour, aScope, DRC_RULE_KIND_ID::POLYGON_CONNECT_STYLE, wxS( "ConnectStyle" ) );

    if( index < 0 )
        return index;

    DRC_RE_LOADED_PANEL_ENTRY entry = aDocument.Entries()[index];

    if( auto custom = std::dynamic_pointer_cast<DRC_RE_CUSTOM_RULE_CONSTRAINT_DATA>( entry.constraintData ) )
    {
        DRC_POLYGON_CONNECT values = DRC_POLYGON_CONNECT::Read( custom->GetRuleText() );

        values.m_style = aStyle;
        custom->SetRuleText( DRC_POLYGON_CONNECT::Write( custom->GetRuleText(), values ) );
        aDocument.UpdateEntry( index, entry );
    }

    return index;
}

} // namespace POLYGON_POURS
