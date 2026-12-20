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

#include <initializer_list>
#include <map>
#include <memory>
#include <vector>

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board_item.h>
#include <footprint.h>
#include <kiid.h>
#include <lib_id.h>
#include <pad.h>
#include <pcb_shape.h>
#include <tool/actions.h>
#include <tool/tool_action.h>
#include <tools/pcb_actions.h>
#include <widgets/panel_pcb_library.h>
#include <widgets/pcb_library_panel_host.h>

#include <wx/checkbox.h>
#include <wx/frame.h>
#include <wx/listctrl.h>
#include <wx/window.h>

// The PCB Library panel driven through a fake host, with no footprint editor (#893): what it lists as it follows the
// editor, its Mask, its primitives and their selection on the canvas, and what Place, Add, Delete and Edit ask of the
// editor.

namespace
{
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}


/// A footprint of \a aPadCount pads and one line.
std::unique_ptr<FOOTPRINT> makeFootprint( const wxString& aLibrary, const wxString& aName, int aPadCount )
{
    auto footprint = std::make_unique<FOOTPRINT>( nullptr );

    footprint->SetFPID( LIB_ID( aLibrary, aName ) );

    for( int number = 1; number <= aPadCount; ++number )
    {
        PAD* pad = new PAD( footprint.get() );

        pad->SetNumber( wxString::Format( wxS( "%d" ), number ) );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        pad->SetSize( F_Cu, VECTOR2I( 1000000, 1500000 ) );
        pad->SetPosition( VECTOR2I( ( number - 1 ) * 2000000, 0 ) );
        footprint->Add( pad, ADD_MODE::APPEND );
    }

    PCB_SHAPE* line = new PCB_SHAPE( footprint.get(), SHAPE_T::SEGMENT );

    line->SetLayer( F_SilkS );
    line->SetWidth( 100000 );
    line->SetStart( VECTOR2I( 0, 0 ) );
    line->SetEnd( VECTOR2I( 3000000, 0 ) );
    footprint->Add( line, ADD_MODE::APPEND );

    return footprint;
}


std::unique_ptr<FOOTPRINT> copyOf( const FOOTPRINT& aFootprint )
{
    // A copy keeps its items' identities, as the editor's copy of a library footprint does
    return std::unique_ptr<FOOTPRINT>( static_cast<FOOTPRINT*>( aFootprint.Clone() ) );
}


wxString text( const LIB_ID& aId )
{
    return aId.Format().wx_str();
}


/// A host with libraries of real footprints, that writes down every call that acts on the editor and counts the
/// questions it is asked
class FAKE_HOST : public PCB_LIBRARY_PANEL_HOST
{
public:
    /// A footprint saved into \a aLibrary, wherever it was done: the library takes another revision, as the footprint
    /// library adapter's does
    void AddFootprint( const wxString& aLibrary, const wxString& aName, int aPadCount )
    {
        m_libraries[aLibrary].push_back( makeFootprint( aLibrary, aName, aPadCount ) );
        m_revisions[aLibrary] = ++m_lastRevision;
    }

    const FOOTPRINT* find( const LIB_ID& aId ) const
    {
        auto library = m_libraries.find( aId.GetLibNickname().wx_str() );

        if( library == m_libraries.end() )
            return nullptr;

        for( const std::unique_ptr<FOOTPRINT>& footprint : library->second )
        {
            if( footprint->GetFPID().GetLibItemName().wx_str() == aId.GetLibItemName().wx_str() )
                return footprint.get();
        }

        return nullptr;
    }

    /// Open \a aId in the editor, as a copy of the library's
    void edit( const LIB_ID& aId )
    {
        const FOOTPRINT* footprint = find( aId );
        BOOST_REQUIRE( footprint );
        m_edited = copyOf( *footprint );
        m_editedId = aId;
    }

    LIBRARY_REVISION LibraryRevision( const wxString& aNickname ) const override
    {
        m_queryCount++;
        auto found = m_revisions.find( aNickname );
        return found == m_revisions.end() ? 0 : found->second;
    }

    std::vector<const FOOTPRINT*> LibraryFootprints( const wxString& aNickname ) const override
    {
        m_queryCount++;
        m_footprintReads++;
        std::vector<const FOOTPRINT*> footprints;
        auto                          library = m_libraries.find( aNickname );

        if( library != m_libraries.end() )
        {
            for( const std::unique_ptr<FOOTPRINT>& footprint : library->second )
                footprints.push_back( footprint.get() );
        }

        return footprints;
    }

    std::unique_ptr<FOOTPRINT> LoadLibraryFootprint( const wxString& aNickname, const wxString& aName ) const override
    {
        m_queryCount++;
        const FOOTPRINT* footprint = find( LIB_ID( aNickname, aName ) );
        return footprint ? copyOf( *footprint ) : nullptr;
    }

    const FOOTPRINT* EditedFootprint() const override
    {
        m_queryCount++;
        return m_edited.get();
    }

    LIB_ID EditedFootprintId() const override
    {
        m_queryCount++;
        return m_editedId;
    }

    LIB_ID TargetFootprintId() const override
    {
        m_queryCount++;
        return m_target;
    }

    BOARD_ITEM* ResolveEditedItem( const KIID& aUuid ) const override
    {
        m_queryCount++;

        if( !m_edited )
            return nullptr;

        for( PAD* pad : m_edited->Pads() )
        {
            if( pad->m_Uuid == aUuid )
                return pad;
        }

        for( BOARD_ITEM* item : m_edited->GraphicalItems() )
        {
            if( item->m_Uuid == aUuid )
                return item;
        }

        return nullptr;
    }

    wxString LengthText( int aValue ) const override
    {
        m_queryCount++;
        return wxString::Format( wxS( "%d nm" ), aValue );
    }

    FOOTPRINT_PREVIEW_WIDGET* CreatePreview( wxWindow* ) override { return nullptr; }

    bool IsBoardEditorOpen() const override
    {
        m_queryCount++;
        return true;
    }

    void LoadFootprint( const LIB_ID& aId ) override
    {
        m_calls.push_back( wxS( "load " ) + text( aId ) );
        edit( aId );
    }

    void SelectInLibraryTree( const LIB_ID& aId ) override { m_calls.push_back( wxS( "tree " ) + text( aId ) ); }

    void RunAction( const TOOL_ACTION& aAction ) override
    {
        m_calls.push_back( wxS( "action " ) + wxString::FromUTF8( aAction.GetName() ) );
    }

    void RunActionOnItem( const TOOL_ACTION& aAction, EDA_ITEM* aItem ) override
    {
        m_calls.push_back( wxS( "action " ) + wxString::FromUTF8( aAction.GetName() ) + wxS( " on " )
                           + aItem->m_Uuid.AsString() );
    }

    bool DeleteFromLibrary( const LIB_ID& aId ) override
    {
        m_calls.push_back( wxS( "delete " ) + text( aId ) );

        if( !m_isDeleteConfirmed )
            return false;

        std::erase_if( m_libraries[aId.GetLibNickname().wx_str()],
                       [&]( const std::unique_ptr<FOOTPRINT>& aFootprint )
                       {
                           return aFootprint->GetFPID().GetLibItemName() == aId.GetLibItemName();
                       } );
        m_revisions[aId.GetLibNickname().wx_str()] = ++m_lastRevision;
        return true;
    }

    void CloseFootprintTab( const LIB_ID& aId ) override { m_calls.push_back( wxS( "close " ) + text( aId ) ); }

    void SyncLibraryTree() override { m_calls.push_back( wxS( "sync" ) ); }

    std::map<wxString, std::vector<std::unique_ptr<FOOTPRINT>>> m_libraries;
    std::unique_ptr<FOOTPRINT>                                  m_edited;
    LIB_ID                                                      m_editedId;
    LIB_ID                                                      m_target;
    bool                                                        m_isDeleteConfirmed = true;
    std::vector<wxString>                                       m_calls;
    mutable int                                                 m_queryCount = 0; ///< questions, which change nothing
    mutable int                          m_footprintReads = 0;                    ///< reads of a library's footprints
    std::map<wxString, LIBRARY_REVISION> m_revisions;                             ///< none for a library not loaded
    LIBRARY_REVISION                     m_lastRevision = 0;
};


std::vector<wxString> names( const PANEL_PCB_LIBRARY& aPanel )
{
    std::vector<wxString> listed;

    for( const PCB_LIBRARY_FOOTPRINT_ROW& row : aPanel.GetShownFootprints() )
        listed.push_back( row.m_name );

    return listed;
}


std::vector<wxString> list( std::initializer_list<const wchar_t*> aNames )
{
    std::vector<wxString> listed;

    for( const wchar_t* name : aNames )
        listed.push_back( name );

    return listed;
}


wxString actionName( const TOOL_ACTION& aAction )
{
    return wxS( "action " ) + wxString::FromUTF8( aAction.GetName() );
}


/// Send the list's own event for its row \a aIndex, as the list does when it is clicked, cleared or destroyed
void sendListEvent( wxListCtrl& aListCtrl, wxEventType aType, long aIndex )
{
    wxListEvent event( aType, aListCtrl.GetId() );
    event.SetEventObject( &aListCtrl );
    event.m_itemIndex = aIndex;
    aListCtrl.GetEventHandler()->ProcessEvent( event );
}


/// A hidden frame for the panel, and a host with two libraries
struct PANEL_FIXTURE : public KI_TEST::WINDOW_APP_FIXTURE
{
    PANEL_FIXTURE()
    {
        m_host.AddFootprint( wxS( "Passives" ), wxS( "R_0603" ), 2 );
        m_host.AddFootprint( wxS( "Passives" ), wxS( "C_0402" ), 2 );
        m_host.AddFootprint( wxS( "Passives" ), wxS( "L_1210" ), 2 );
        m_host.AddFootprint( wxS( "Packages" ), wxS( "SOT-23" ), 3 );

        m_frame = new wxFrame( nullptr, wxID_ANY, wxS( "parent" ) );
        m_panel = new PANEL_PCB_LIBRARY( m_frame, m_host );
    }

    ~PANEL_FIXTURE() { m_frame->Destroy(); }

    /// Follow the editor's target, as the editor asks the panel to
    void follow( const wxString& aLibrary, const wxString& aName )
    {
        m_host.m_target = LIB_ID( aLibrary, aName );
        m_panel->FollowEditor();
    }

    template <typename CONTROL>
    CONTROL* control( const wxString& aName )
    {
        CONTROL* found = dynamic_cast<CONTROL*>( wxWindow::FindWindowByName( aName, m_panel ) );
        BOOST_REQUIRE( found );
        return found;
    }

    FAKE_HOST          m_host;
    wxFrame*           m_frame = nullptr;
    PANEL_PCB_LIBRARY* m_panel = nullptr;
};
} // namespace


BOOST_AUTO_TEST_SUITE( PanelPcbLibrary, *boost::unit_test::precondition( canRunDisplayTests ) )


BOOST_FIXTURE_TEST_CASE( ItFollowsTheEditorsLibraryAndFootprint, PANEL_FIXTURE )
{
    // Another library: the panel lists it, sorted by name, with the target chosen and its primitives
    follow( wxS( "Passives" ), wxS( "R_0603" ) );
    BOOST_CHECK( m_panel->GetLibraryNickname() == wxS( "Passives" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"C_0402", L"L_1210", L"R_0603" } ) );
    BOOST_CHECK( m_panel->GetSelectedFootprintName() == wxS( "R_0603" ) );
    BOOST_CHECK_EQUAL( m_panel->GetPrimitiveRows().size(), 3u ); // two pads and a line

    // Its sizes are shown as the editor shows lengths
    wxListCtrl* primitives = control<wxListCtrl>( wxS( "PcbLibraryPrimitives" ) );
    BOOST_CHECK( primitives->GetItemText( 0, 2 ) == wxS( "1000000 nm" ) );
    BOOST_CHECK( primitives->GetItemText( 0, 3 ) == wxS( "1500000 nm" ) );

    // The footprint open in the editor is listed as it stands, with an edit not yet saved
    m_host.edit( LIB_ID( wxS( "Passives" ), wxS( "R_0603" ) ) );
    m_host.m_edited->Add( new PAD( m_host.m_edited.get() ), ADD_MODE::APPEND );
    follow( wxS( "Passives" ), wxS( "R_0603" ) );
    BOOST_CHECK_EQUAL( m_panel->GetPrimitiveRows().size(), 4u );

    // Another footprint of the library shown is chosen
    follow( wxS( "Passives" ), wxS( "C_0402" ) );
    BOOST_CHECK( m_panel->GetSelectedFootprintName() == wxS( "C_0402" ) );
    BOOST_CHECK_EQUAL( m_panel->GetPrimitiveRows().size(), 3u ); // the library's, not the edited one's

    // The other library
    follow( wxS( "Packages" ), wxS( "SOT-23" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"SOT-23" } ) );
    BOOST_CHECK( m_panel->GetSelectedFootprintName() == wxS( "SOT-23" ) );
    BOOST_CHECK_EQUAL( m_panel->GetPrimitiveRows().size(), 4u );
}


BOOST_FIXTURE_TEST_CASE( TheMaskFiltersAndAFootprintItHidesIsNoLongerChosen, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "R_0603" ) );

    // Normal: only the footprints that match, and the chosen one, hidden, is no longer chosen (#863)
    m_panel->SetMask( wxS( "C*" ), PANEL_PCB_LIBRARY::MASK_MODE::NORMAL );
    BOOST_CHECK( names( *m_panel ) == list( { L"C_0402" } ) );
    BOOST_CHECK( m_panel->GetSelectedFootprintName().IsEmpty() );
    BOOST_CHECK( m_panel->GetPrimitiveRows().empty() );

    m_host.m_calls.clear();
    m_panel->DeleteSelected();
    m_panel->EditSelected();
    m_panel->PlaceSelected();
    BOOST_CHECK( m_host.m_calls.empty() );

    // Mask: every footprint, the unmatched grayed, and a choice of one unmatched stays as the list is built again
    m_panel->SetMask( wxS( "C*" ), PANEL_PCB_LIBRARY::MASK_MODE::MASK );
    BOOST_CHECK( names( *m_panel ) == list( { L"C_0402", L"L_1210", L"R_0603" } ) );
    BOOST_CHECK( m_panel->SelectFootprint( wxS( "L_1210" ) ) );
    m_panel->SetMask( wxS( "C*" ), PANEL_PCB_LIBRARY::MASK_MODE::MASK );
    BOOST_CHECK( m_panel->GetSelectedFootprintName() == wxS( "L_1210" ) );
}


BOOST_FIXTURE_TEST_CASE( APrimitiveChosenIsSelectedOrZoomedToOnTheCanvas, PANEL_FIXTURE )
{
    // The editor has another footprint open
    m_host.edit( LIB_ID( wxS( "Passives" ), wxS( "C_0402" ) ) );
    follow( wxS( "Passives" ), wxS( "R_0603" ) );

    wxListCtrl* primitives = control<wxListCtrl>( wxS( "PcbLibraryPrimitives" ) );
    wxString    firstPad = m_panel->GetPrimitiveRows()[0].m_uuid.AsString();
    wxString    selectItem = actionName( ACTIONS::selectItem ) + wxS( " on " ) + firstPad;

    // As it opens, Select and Clear Existing: the footprint is opened first, then the pad selected alone
    m_host.m_calls.clear();
    sendListEvent( *primitives, wxEVT_LIST_ITEM_SELECTED, 0 );
    std::vector<wxString> expected = { wxS( "load Passives:R_0603" ), actionName( ACTIONS::selectionClear ),
                                       selectItem };
    BOOST_CHECK( m_host.m_calls == expected );

    // Zoom alone, with the footprint open: selected so it can be zoomed to, adding to what is selected
    control<wxCheckBox>( wxS( "PcbLibrarySelect" ) )->SetValue( false );
    control<wxCheckBox>( wxS( "PcbLibraryZoom" ) )->SetValue( true );
    control<wxCheckBox>( wxS( "PcbLibraryClearExisting" ) )->SetValue( false );
    m_host.m_calls.clear();
    sendListEvent( *primitives, wxEVT_LIST_ITEM_SELECTED, 0 );
    expected = { selectItem, actionName( ACTIONS::zoomFitSelection ) };
    BOOST_CHECK( m_host.m_calls == expected );

    // Neither: nothing
    control<wxCheckBox>( wxS( "PcbLibraryZoom" ) )->SetValue( false );
    m_host.m_calls.clear();
    sendListEvent( *primitives, wxEVT_LIST_ITEM_SELECTED, 0 );
    BOOST_CHECK( m_host.m_calls.empty() );
}


BOOST_FIXTURE_TEST_CASE( ActivatingAFootprintOpensIt, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "R_0603" ) );

    m_host.m_calls.clear();
    sendListEvent( *control<wxListCtrl>( wxS( "PcbLibraryFootprints" ) ), wxEVT_LIST_ITEM_ACTIVATED, 1 );
    BOOST_CHECK( m_host.m_calls == list( { L"load Passives:L_1210" } ) );
}


BOOST_FIXTURE_TEST_CASE( PlaceAndAddRunTheEditorsCommands, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "C_0402" ) );

    m_host.m_calls.clear();
    m_panel->PlaceSelected();
    std::vector<wxString> expected = { wxS( "load Passives:C_0402" ), actionName( PCB_ACTIONS::saveFpToBoard ) };
    BOOST_CHECK( m_host.m_calls == expected );

    // Add makes a new footprint in the library shown, through the tree's selection
    m_host.m_calls.clear();
    m_panel->AddFootprint();
    expected = { wxS( "tree Passives:" ), actionName( PCB_ACTIONS::newFootprint ) };
    BOOST_CHECK( m_host.m_calls == expected );
}


BOOST_FIXTURE_TEST_CASE( DeleteAsksThenClosesTheTabAndReadsTheLibraryAgain, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "R_0603" ) );

    // Declined: asked, and nothing else
    m_host.m_isDeleteConfirmed = false;
    m_host.m_calls.clear();
    m_panel->DeleteSelected();
    BOOST_CHECK( m_host.m_calls == list( { L"delete Passives:R_0603" } ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"C_0402", L"L_1210", L"R_0603" } ) );
    BOOST_CHECK( m_panel->GetSelectedFootprintName() == wxS( "R_0603" ) );

    // Confirmed: its tab is closed, the tree and the panel read the library again, and nothing is chosen
    m_host.m_isDeleteConfirmed = true;
    m_host.m_calls.clear();
    m_panel->DeleteSelected();
    std::vector<wxString> expected = { wxS( "delete Passives:R_0603" ), wxS( "close Passives:R_0603" ), wxS( "sync" ) };
    BOOST_CHECK( m_host.m_calls == expected );
    BOOST_CHECK( names( *m_panel ) == list( { L"C_0402", L"L_1210" } ) );
    BOOST_CHECK( m_panel->GetSelectedFootprintName().IsEmpty() );
}


BOOST_FIXTURE_TEST_CASE( EditOpensTheFootprintUnlessItIsOpenThenItsProperties, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "L_1210" ) );

    m_host.m_calls.clear();
    m_panel->EditSelected();
    std::vector<wxString> expected = { wxS( "load Passives:L_1210" ), actionName( PCB_ACTIONS::footprintProperties ) };
    BOOST_CHECK( m_host.m_calls == expected );

    m_host.m_calls.clear();
    m_panel->EditSelected();
    BOOST_CHECK( m_host.m_calls == std::vector<wxString>{ actionName( PCB_ACTIONS::footprintProperties ) } );
}


// The panel learns of a change to its library by the library's revision, wherever the change was made (#864): a
// footprint saved into it elsewhere is listed at the next follow with no one telling the panel, and a follow with the
// revision unchanged reads nothing
BOOST_FIXTURE_TEST_CASE( AFollowReadsTheLibraryAgainOnlyWhenItsRevisionChanged, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "R_0603" ) );
    const int readsAfterSwitch = m_host.m_footprintReads;

    follow( wxS( "Passives" ), wxS( "R_0603" ) );
    follow( wxS( "Passives" ), wxS( "C_0402" ) );
    BOOST_CHECK_EQUAL( m_host.m_footprintReads, readsAfterSwitch );

    m_host.AddFootprint( wxS( "Passives" ), wxS( "D_SOD123" ), 2 );
    follow( wxS( "Passives" ), wxS( "C_0402" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"C_0402", L"D_SOD123", L"L_1210", L"R_0603" } ) );
    BOOST_CHECK( m_panel->GetSelectedFootprintName() == wxS( "C_0402" ) );
    BOOST_CHECK_EQUAL( m_host.m_footprintReads, readsAfterSwitch + 1 );
}


// A library not yet loaded has revision 0 and no footprints; once it is loaded the next follow reads it, once, and the
// follows after read nothing more
BOOST_FIXTURE_TEST_CASE( ALibraryLoadedAfterTheFirstFollowIsReadOnce, PANEL_FIXTURE )
{
    follow( wxS( "Later" ), wxS( "U1" ) );
    BOOST_CHECK( m_panel->GetLibraryNickname() == wxS( "Later" ) );
    BOOST_CHECK( names( *m_panel ).empty() );

    m_host.AddFootprint( wxS( "Later" ), wxS( "U1" ), 8 );
    follow( wxS( "Later" ), wxS( "U1" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"U1" } ) );
    BOOST_CHECK( m_panel->GetSelectedFootprintName() == wxS( "U1" ) );

    const int readsOnceLoaded = m_host.m_footprintReads;
    follow( wxS( "Later" ), wxS( "U1" ) );
    follow( wxS( "Later" ), wxS( "U1" ) );
    BOOST_CHECK_EQUAL( m_host.m_footprintReads, readsOnceLoaded );
}


BOOST_FIXTURE_TEST_CASE( ADetachedPanelAsksTheHostNothing, PANEL_FIXTURE )
{
    follow( wxS( "Passives" ), wxS( "R_0603" ) );

    wxListCtrl* footprints = control<wxListCtrl>( wxS( "PcbLibraryFootprints" ) );
    wxListCtrl* primitives = control<wxListCtrl>( wxS( "PcbLibraryPrimitives" ) );

    // Attached, the list's selection event reaches the host, so the same event below would too
    m_host.m_calls.clear();
    sendListEvent( *footprints, wxEVT_LIST_ITEM_SELECTED, 0 );
    BOOST_CHECK( m_host.m_calls == list( { L"tree Passives:C_0402" } ) );

    // What the footprint editor's destructor does first
    m_panel->DetachHost();
    m_host.m_calls.clear();
    m_host.m_queryCount = 0;

    // The lists' own events, as they may send them while they are cleared or destroyed
    sendListEvent( *footprints, wxEVT_LIST_ITEM_SELECTED, 1 );
    sendListEvent( *footprints, wxEVT_LIST_ITEM_ACTIVATED, 1 );
    sendListEvent( *primitives, wxEVT_LIST_ITEM_SELECTED, 0 );

    // A follow, with the target in another library, and a reload
    m_host.m_target = LIB_ID( wxS( "Packages" ), wxS( "SOT-23" ) );
    m_panel->FollowEditor();
    m_panel->ReloadLibrary();

    // Each command
    m_panel->PlaceSelected();
    m_panel->AddFootprint();
    m_panel->DeleteSelected();
    m_panel->EditSelected();

    BOOST_CHECK( m_host.m_calls.empty() );
    BOOST_CHECK_EQUAL( m_host.m_queryCount, 0 );
    BOOST_CHECK( m_panel->GetLibraryNickname() == wxS( "Passives" ) );
    BOOST_CHECK( names( *m_panel ) == list( { L"C_0402", L"L_1210", L"R_0603" } ) );
    BOOST_CHECK( m_panel->GetSelectedFootprintName() == wxS( "C_0402" ) );
}


BOOST_AUTO_TEST_SUITE_END()
