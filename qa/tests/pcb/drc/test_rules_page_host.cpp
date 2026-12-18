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

/**
 * @file
 * The links from a page of limits and defaults to the rules that also set a value (#768): the kind each setting names
 * in the rules tree, and the click that reaches the host which shows it. The Design Rules dialog is not a
 * #PAGED_DIALOG, so the links ask the host in their parent chain rather than a paged dialog; ui_rules_links shows it in
 * the dialog.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <optional>
#include <vector>

#include <dialogs/rules_page_host.h>
#include <drc/rule_editor/drc_constraint_sections.h>
#include <drc/rule_editor/drc_rule_kinds.h>
#include <widgets/field_warning_icon.h>
#include <wx/event.h>
#include <wx/frame.h>
#include <wx/panel.h>
#include <wx/textctrl.h>


BOOST_AUTO_TEST_SUITE( RULES_PAGE_LINKS_TESTS )


namespace
{

/// The tests that make a window run where a display is up, as the other window tests do (GTK is not started by the
/// module on Linux, so a frame cannot be made there, and they skip)
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}


/// A window that is a host, which records what it was asked to show
class RECORDING_HOST : public wxFrame, public RULES_PAGE_HOST
{
public:
    RECORDING_HOST() :
            wxFrame( nullptr, wxID_ANY, wxEmptyString )
    {
    }

    bool ShowKind( DRC_RULE_KIND_ID aKind ) override
    {
        m_kinds.push_back( aKind );
        return true;
    }

    bool ShowDocumentRule( int aDocumentIndex ) override
    {
        m_rules.push_back( aDocumentIndex );
        return true;
    }

    bool ShowNetClassValue( DRC_RULE_KIND_ID aKind, const wxString& aNetClass ) override
    {
        m_netClasses.emplace_back( aKind, aNetClass );
        return true;
    }

    std::vector<DRC_RULE_KIND_ID>                      m_kinds;
    std::vector<int>                                   m_rules;
    std::vector<std::pair<DRC_RULE_KIND_ID, wxString>> m_netClasses;
};


FIELD_WARNING_ICON* iconOf( wxWindow* aParent )
{
    for( wxWindow* child : aParent->GetChildren() )
    {
        if( auto* icon = dynamic_cast<FIELD_WARNING_ICON*>( child ) )
            return icon;
    }

    return nullptr;
}

} // namespace


BOOST_AUTO_TEST_CASE( EverySettingThatARulePageEditsNamesANodeOfTheRulesTree )
{
    for( const auto& [group, field] : DRC_CONSTRAINT_SECTIONS::EditedDefaults() )
    {
        std::optional<DRC_RULE_KIND_ID> kind = DRC_CONSTRAINT_SECTIONS::KindEditingDefault( field.settingName );

        BOOST_REQUIRE_MESSAGE( kind.has_value(), "no kind edits " << field.settingName.ToStdString() );

        // The node is a kind of the catalog, which is what the tree lists, and it is not the catch-all
        BOOST_CHECK( *kind != DRC_RULE_KIND_ID::CUSTOM );
        BOOST_CHECK( DRC_RULE_KINDS::Get( *kind ).m_id == *kind );
        BOOST_CHECK( !DRC_RULE_KINDS::Get( *kind ).GetName().IsEmpty() );
    }
}


BOOST_AUTO_TEST_CASE( TheLinksOfTheMaskAndSpokePagesNameTheKindsTheyAre )
{
    using ID = DRC_RULE_KIND_ID;

    auto kindOf = []( const wxString& aSetting )
    {
        return DRC_CONSTRAINT_SECTIONS::KindEditingDefault( aSetting );
    };

    BOOST_CHECK( kindOf( wxS( "solder_mask_expansion" ) ) == ID::SOLDER_MASK_EXPANSION );
    BOOST_CHECK( kindOf( wxS( "solder_mask_min_width" ) ) == ID::MINIMUM_SOLDER_MASK_SLIVER );
    BOOST_CHECK( kindOf( wxS( "solder_paste_margin" ) ) == ID::PASTE_MASK_EXPANSION );
    BOOST_CHECK( kindOf( wxS( "min_resolved_spokes" ) ) == ID::POLYGON_CONNECT_STYLE );
    BOOST_CHECK( kindOf( wxS( "min_clearance" ) ) == ID::CLEARANCE );

    // What no rule can set has no node to show
    BOOST_CHECK( !kindOf( wxS( "max_error" ) ) );
}


BOOST_FIXTURE_TEST_CASE( AWindowFindsTheHostAboveIt, KI_TEST::WINDOW_APP_FIXTURE,
                         *boost::unit_test::precondition( canRunDisplayTests ) )
{
    wxFrame*        alone = new wxFrame( nullptr, wxID_ANY, wxEmptyString );
    RECORDING_HOST* host = new RECORDING_HOST;
    wxPanel*        page = new wxPanel( host );
    wxPanel*        inner = new wxPanel( page );

    // Not every window is in an editor: a page in Board Setup finds none, and does nothing
    BOOST_CHECK( RULES_PAGE_HOST::Find( alone ) == nullptr );
    BOOST_CHECK( RULES_PAGE_HOST::Find( inner ) == static_cast<RULES_PAGE_HOST*>( host ) );
    BOOST_CHECK( RULES_PAGE_HOST::Find( host ) == static_cast<RULES_PAGE_HOST*>( host ) );

    alone->Destroy();
    host->Destroy();
}


BOOST_FIXTURE_TEST_CASE( AFieldsLinkShowsItsKindInTheHost, KI_TEST::WINDOW_APP_FIXTURE,
                         *boost::unit_test::precondition( canRunDisplayTests ) )
{
    RECORDING_HOST* host = new RECORDING_HOST;
    wxPanel*        page = new wxPanel( host );
    wxTextCtrl*     field = new wxTextCtrl( page, wxID_ANY );

    RULES_PAGE_HOST::LinkToKind( field, DRC_RULE_KIND_ID::SOLDER_MASK_EXPANSION, 0 );

    FIELD_WARNING_ICON* link = iconOf( page );

    BOOST_REQUIRE( link != nullptr );

    // The tooltip names the node as the tree does
    BOOST_CHECK( link->GetToolTipText().Contains(
            DRC_RULE_KINDS::Get( DRC_RULE_KIND_ID::SOLDER_MASK_EXPANSION ).GetName() ) );

    wxMouseEvent click( wxEVT_LEFT_DOWN );

    click.SetEventObject( link );
    link->GetEventHandler()->ProcessEvent( click );

    BOOST_REQUIRE_EQUAL( host->m_kinds.size(), 1 );
    BOOST_CHECK( host->m_kinds[0] == DRC_RULE_KIND_ID::SOLDER_MASK_EXPANSION );
    BOOST_CHECK( host->m_rules.empty() );

    // In a window that is no host the click is quietly nothing
    wxFrame*    lone = new wxFrame( nullptr, wxID_ANY, wxEmptyString );
    wxTextCtrl* loneField = new wxTextCtrl( lone, wxID_ANY );

    RULES_PAGE_HOST::LinkToKind( loneField, DRC_RULE_KIND_ID::CLEARANCE, 0 );

    FIELD_WARNING_ICON* loneLink = iconOf( lone );

    BOOST_REQUIRE( loneLink != nullptr );
    loneLink->GetEventHandler()->ProcessEvent( click );
    BOOST_CHECK_EQUAL( host->m_kinds.size(), 1 );

    lone->Destroy();
    host->Destroy();
}


BOOST_AUTO_TEST_SUITE_END()
