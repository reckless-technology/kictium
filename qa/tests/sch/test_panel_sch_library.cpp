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

#include <map>
#include <memory>
#include <vector>

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <lib_id.h>
#include <lib_symbol.h>
#include <tool/actions.h>
#include <tool/tool_action.h>
#include <tools/sch_actions.h>
#include <widgets/panel_sch_library.h>
#include <widgets/sch_library_panel_host.h>

#include <wx/frame.h>
#include <wx/listctrl.h>
#include <wx/window.h>

// The SCH Library panel driven through a fake host, with no symbol editor (#891): what it lists as it follows the
// editor, its mask and its choice, and what Delete, Edit and Place ask of the editor.

namespace
{
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}


/// A host with libraries of real symbols, that writes down every call that acts on the editor
class FAKE_HOST : public SCH_LIBRARY_PANEL_HOST
{
public:
    void AddSymbol( const wxString& aLibrary, const wxString& aName )
    {
        m_libraries[aLibrary].push_back( std::make_unique<LIB_SYMBOL>( aName, nullptr ) );
        m_hashes[aLibrary]++;
    }

    void RemoveSymbol( const wxString& aLibrary, const wxString& aName )
    {
        auto& symbols = m_libraries[aLibrary];
        std::erase_if( symbols,
                       [&]( const std::unique_ptr<LIB_SYMBOL>& aSymbol )
                       {
                           return aSymbol->GetName() == aName;
                       } );
        m_hashes[aLibrary]++;
    }

    bool LibraryExists( const wxString& aNickname ) const override
    {
        m_queryCount++;
        return m_libraries.count( aNickname ) > 0;
    }

    LIBRARY_REVISION LibraryRevision( const wxString& aNickname ) const override
    {
        m_queryCount++;
        auto found = m_hashes.find( aNickname );
        return found == m_hashes.end() ? 0 : static_cast<LIBRARY_REVISION>( found->second );
    }

    std::vector<const LIB_SYMBOL*> LibrarySymbols( const wxString& aNickname ) const override
    {
        m_queryCount++;
        std::vector<const LIB_SYMBOL*> symbols;
        auto                           found = m_libraries.find( aNickname );

        if( found != m_libraries.end() )
        {
            for( const std::unique_ptr<LIB_SYMBOL>& symbol : found->second )
                symbols.push_back( symbol.get() );
        }

        return symbols;
    }

    LIB_ID TargetLibId() const override
    {
        m_queryCount++;
        return m_target;
    }

    bool IsEditing( const LIB_ID& aId ) const override
    {
        m_queryCount++;
        return m_isEditingSomething && aId == m_editing;
    }

    bool LoadSymbol( const LIB_ID& aId ) override
    {
        m_calls.push_back( wxS( "load " ) + aId.Format().wx_str() );

        if( !m_canLoad )
            return false;

        m_editing = aId;
        m_isEditingSomething = true;
        return true;
    }

    void SelectInLibraryTree( const LIB_ID& aId ) override
    {
        m_calls.push_back( wxS( "tree " ) + aId.Format().wx_str() );
    }

    void RunAction( const TOOL_ACTION& aAction ) override
    {
        m_calls.push_back( wxS( "action " ) + wxString::FromUTF8( aAction.GetName() ) );
    }

    void ShowPropertiesPanel() override { m_calls.push_back( wxS( "properties" ) ); }

    bool OpenSchematicEditor() override
    {
        m_calls.push_back( wxS( "schematic" ) );
        return m_canOpenSchematic;
    }

    bool IsDeleteConfirmed( const wxString& aSymbol, const wxString& aLibrary ) override
    {
        m_calls.push_back( wxS( "confirm " ) + aLibrary + wxS( ":" ) + aSymbol );
        return m_isDeleteConfirmed;
    }

    std::map<wxString, std::vector<std::unique_ptr<LIB_SYMBOL>>> m_libraries;
    std::map<wxString, int>                                      m_hashes;
    LIB_ID                                                       m_target;
    LIB_ID                                                       m_editing;
    bool                                                         m_isEditingSomething = false;
    bool                                                         m_canLoad = true;
    bool                                                         m_canOpenSchematic = true;
    bool                                                         m_isDeleteConfirmed = true;
    std::vector<wxString>                                        m_calls;
    mutable int m_queryCount = 0; ///< the questions asked, which change nothing
};


std::vector<wxString> names( const PANEL_SCH_LIBRARY& aPanel )
{
    std::vector<wxString> listed;

    for( const SCH_LIBRARY_SYMBOL_ROW& row : aPanel.GetRows() )
        listed.push_back( row.m_designItemId );

    return listed;
}


std::vector<wxString> list( std::initializer_list<const wchar_t*> aNames )
{
    std::vector<wxString> listed;

    for( const wchar_t* name : aNames )
        listed.push_back( name );

    return listed;
}


/// The panel's symbol list
wxListCtrl* findListCtrl( wxWindow* aWindow )
{
    for( wxWindow* child : aWindow->GetChildren() )
    {
        if( wxListCtrl* listCtrl = dynamic_cast<wxListCtrl*>( child ) )
            return listCtrl;

        if( wxListCtrl* listCtrl = findListCtrl( child ) )
            return listCtrl;
    }

    return nullptr;
}


/// Send the list's own event for its row \a aIndex, as the list does when it is clicked, cleared or destroyed
void sendListEvent( wxListCtrl& aListCtrl, wxEventType aType, long aIndex )
{
    wxListEvent event( aType, aListCtrl.GetId() );
    event.SetEventObject( &aListCtrl );
    event.m_itemIndex = aIndex;
    aListCtrl.GetEventHandler()->ProcessEvent( event );
}


wxString actionName( const TOOL_ACTION& aAction )
{
    return wxS( "action " ) + wxString::FromUTF8( aAction.GetName() );
}


/// A hidden frame for the panel, and a host with two libraries
struct PANEL_FIXTURE : public KI_TEST::WINDOW_APP_FIXTURE
{
    PANEL_FIXTURE()
    {
        m_host.AddSymbol( wxS( "Passives" ), wxS( "R" ) );
        m_host.AddSymbol( wxS( "Passives" ), wxS( "C" ) );
        m_host.AddSymbol( wxS( "Passives" ), wxS( "L" ) );
        m_host.AddSymbol( wxS( "Logic" ), wxS( "74HC125" ) );

        m_frame = new wxFrame( nullptr, wxID_ANY, wxS( "parent" ) );
        m_panel = new PANEL_SCH_LIBRARY( m_frame, m_host );
    }

    ~PANEL_FIXTURE() { m_frame->Destroy(); }

    /// Follow the editor's target, as the editor asks the panel to
    void follow( const wxString& aLibrary, const wxString& aName )
    {
        m_host.m_target = LIB_ID( aLibrary, aName );
        m_panel->FollowEditor();
    }

    FAKE_HOST          m_host;
    wxFrame*           m_frame = nullptr;
    PANEL_SCH_LIBRARY* m_panel = nullptr;
};
} // namespace


BOOST_AUTO_TEST_SUITE( PanelSchLibrary, *boost::unit_test::precondition( canRunDisplayTests ) )


BOOST_FIXTURE_TEST_CASE( ItFollowsTheEditorsLibraryAndSymbol, PANEL_FIXTURE )
{
    // Another library: the panel lists it, sorted by name, with the target chosen
    follow( wxS( "Passives" ), wxS( "R" ) );
    BOOST_CHECK( m_panel->GetLibraryNickname() == wxS( "Passives" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"C", L"L", L"R" } ) );
    BOOST_CHECK( m_panel->GetSelectedName() == wxS( "R" ) );

    // Another symbol of the library shown is chosen, with no reload and nothing asked of the editor
    follow( wxS( "Passives" ), wxS( "C" ) );
    BOOST_CHECK( m_panel->GetSelectedName() == wxS( "C" ) );
    BOOST_CHECK( m_host.m_calls.empty() );

    // A symbol added changes the library's hash, and the next follow reads the library again
    m_host.AddSymbol( wxS( "Passives" ), wxS( "D" ) );
    follow( wxS( "Passives" ), wxS( "C" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"C", L"D", L"L", L"R" } ) );
    BOOST_CHECK( m_panel->GetSelectedName() == wxS( "C" ) );

    // A target that names only the library keeps the symbol chosen
    follow( wxS( "Passives" ), wxEmptyString );
    BOOST_CHECK( m_panel->GetSelectedName() == wxS( "C" ) );

    // The other library
    follow( wxS( "Logic" ), wxS( "74HC125" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"74HC125" } ) );
    BOOST_CHECK( m_panel->GetSelectedName() == wxS( "74HC125" ) );
}


BOOST_FIXTURE_TEST_CASE( TheMaskFiltersAndASymbolItHidesIsNoLongerChosen, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "R" ) );

    // A click's choice: a listed symbol is chosen, one not listed is not
    BOOST_CHECK( m_panel->SelectSymbol( wxS( "L" ) ) );
    BOOST_CHECK( m_panel->GetSelectedName() == wxS( "L" ) );
    BOOST_CHECK( !m_panel->SelectSymbol( wxS( "Q" ) ) );
    BOOST_CHECK( m_panel->GetSelectedName() == wxS( "L" ) );

    // The mask keeps the symbols that match, and the chosen one stays chosen while it is listed
    m_panel->SetMask( wxS( "L*" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"L" } ) );
    BOOST_CHECK( m_panel->GetSelectedName() == wxS( "L" ) );

    // A mask that hides the chosen symbol drops the choice, so Delete and Edit act on nothing
    m_panel->SetMask( wxS( "C" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"C" } ) );
    BOOST_CHECK( m_panel->GetSelectedName().IsEmpty() );

    // (A chosen row syncs the library tree, as a click does, where the list reports the choice as an event; that is
    // the list's own behavior and differs between platforms, so it is not what this checks)
    m_host.m_calls.clear();
    m_panel->DeleteSelected();
    m_panel->EditSelected();
    BOOST_CHECK( m_host.m_calls.empty() );

    // Every symbol again
    m_panel->SetMask( wxS( "*" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"C", L"L", L"R" } ) );
}


BOOST_FIXTURE_TEST_CASE( DeleteAsksAndActsThroughTheLibraryTree, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "R" ) );

    // Declined: asked, and nothing else
    m_host.m_isDeleteConfirmed = false;
    m_panel->DeleteSelected();
    BOOST_CHECK( m_host.m_calls == list( { L"confirm Passives:R" } ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"C", L"L", L"R" } ) );

    // Confirmed: the tree selects it, the editor's Delete Symbol runs, and the panel reads the library again
    m_host.m_calls.clear();
    m_host.m_isDeleteConfirmed = true;
    m_host.RemoveSymbol( wxS( "Passives" ), wxS( "R" ) ); // what deleteSymbol does to the library
    m_panel->DeleteSelected();

    std::vector<wxString> expected = { wxS( "confirm Passives:R" ), wxS( "tree Passives:R" ),
                                       actionName( SCH_ACTIONS::deleteSymbol ) };
    BOOST_CHECK( m_host.m_calls == expected );
    BOOST_CHECK( names( *m_panel ) == list( { L"C", L"L" } ) );
    BOOST_CHECK( m_panel->GetSelectedName().IsEmpty() );
}


BOOST_FIXTURE_TEST_CASE( EditOpensTheSymbolUnlessItIsOpenThenItsProperties, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "R" ) );

    // Not open: loaded, then its properties
    m_panel->EditSelected();
    std::vector<wxString> expected = { wxS( "load Passives:R" ), actionName( SCH_ACTIONS::symbolProperties ) };
    BOOST_CHECK( m_host.m_calls == expected );

    // Open from its library: its properties alone
    m_host.m_calls.clear();
    m_panel->EditSelected();
    BOOST_CHECK( m_host.m_calls == std::vector<wxString>{ actionName( SCH_ACTIONS::symbolProperties ) } );

    // When it cannot be opened, nothing more
    m_host.m_calls.clear();
    m_host.m_isEditingSomething = false;
    m_host.m_canLoad = false;
    m_panel->EditSelected();
    BOOST_CHECK( m_host.m_calls == list( { L"load Passives:R" } ) );

    // A double-click's properties: the symbol open, the canvas selection cleared and the Properties panel shown
    m_host.m_calls.clear();
    m_host.m_canLoad = true;
    m_panel->ShowSelectedProperties();
    expected = { wxS( "load Passives:R" ), actionName( ACTIONS::selectionClear ), wxS( "properties" ) };
    BOOST_CHECK( m_host.m_calls == expected );
}


BOOST_FIXTURE_TEST_CASE( PlaceOpensTheSchematicEditorThenPlaces, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "C" ) );

    m_panel->PlaceSelected();
    std::vector<wxString> expected = { wxS( "load Passives:C" ), wxS( "schematic" ),
                                       actionName( SCH_ACTIONS::addSymbolToSchematic ) };
    BOOST_CHECK( m_host.m_calls == expected );

    // No schematic editor: nothing is placed
    m_host.m_calls.clear();
    m_host.m_canOpenSchematic = false;
    m_panel->PlaceSelected();
    BOOST_CHECK( m_host.m_calls == list( { L"schematic" } ) );

    // Add makes a new symbol in the library shown, through the tree's selection
    m_host.m_calls.clear();
    m_panel->AddSymbol();
    expected = { wxS( "tree Passives:" ), actionName( SCH_ACTIONS::newSymbol ) };
    BOOST_CHECK( m_host.m_calls == expected );
}


BOOST_FIXTURE_TEST_CASE( ADetachedPanelAsksTheHostNothing, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "R" ) );

    wxListCtrl* listCtrl = findListCtrl( m_panel );
    BOOST_REQUIRE( listCtrl );

    // Attached, the list's selection event reaches the host, so the same event below would too
    m_host.m_calls.clear();
    sendListEvent( *listCtrl, wxEVT_LIST_ITEM_SELECTED, 0 );
    BOOST_CHECK( m_host.m_calls == list( { L"tree Passives:C" } ) );

    // What the symbol editor's destructor does first
    m_panel->DetachHost();
    m_host.m_calls.clear();
    m_host.m_queryCount = 0;

    // The list's own events, as it may send them while it is cleared or destroyed
    sendListEvent( *listCtrl, wxEVT_LIST_ITEM_SELECTED, 1 );
    sendListEvent( *listCtrl, wxEVT_LIST_ITEM_ACTIVATED, 1 );

    // A follow, with the target in another library and the library shown changed
    m_host.m_target = LIB_ID( wxS( "Logic" ), wxS( "74HC125" ) );
    m_host.AddSymbol( wxS( "Passives" ), wxS( "D" ) );
    m_panel->FollowEditor();
    m_panel->ReloadLibrary();

    // Each command
    m_panel->ShowSelectedProperties();
    m_panel->PlaceSelected();
    m_panel->AddSymbol();
    m_panel->DeleteSelected();
    m_panel->EditSelected();

    BOOST_CHECK( m_host.m_calls.empty() );
    BOOST_CHECK_EQUAL( m_host.m_queryCount, 0 );
    BOOST_CHECK( m_panel->GetLibraryNickname() == wxS( "Passives" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"C", L"L", L"R" } ) );
}


BOOST_AUTO_TEST_SUITE_END()
