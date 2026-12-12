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
 * The PCB editor's document host: documents open as tabs, one is raised at a time, close can be refused, and the
 * modified mark and title follow the document.
 */

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <widgets/editor_tabs_panel.h>
#include <widgets/pcb_document.h>
#include <widgets/pcb_document_host.h>
#include <wx/app.h>
#include <wx/frame.h>
#include <wx/log.h>
#include <wx/panel.h>
#include <wx/sizer.h>


namespace
{
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}


/**
 * The module's application object is a wxAppConsole, and wxMSW casts it to wxApp when it creates a top-level window
 * (wxApp::MSWGetDefaultLayout), which reads garbage. A test that opens a window runs with a wxApp in its place, and the
 * module's own application is put back afterwards, since other tests behave differently under a GUI application.
 *
 * Nothing of the wxApp may outlive the test (#391). Windows closed with Destroy() wait in the application's pending
 * delete list, which only its idle processing empties: left there, they kept a Cadstar import test that ran after this
 * suite in the same process from ever finishing on MSW. And a log target created while the wxApp is installed is a
 * wxLogGui, which at the module's exit tried to show its messages in a window and aborted; the module's own target, or
 * none, is put back. And the wxApp's destructor clears the global application, which left the module with none when it
 * was put back first: a later log message then went to a message box, whose message loop crashed on the missing
 * application.
 */
struct WINDOW_APP_FIXTURE
{
    WINDOW_APP_FIXTURE() :
            m_moduleApp( wxApp::GetInstance() ),
            m_windowApp( new wxApp )
    {
        // Read without GetActiveTarget(), which would create a target where the module has none yet
        m_moduleLog = wxLog::SetActiveTarget( nullptr );
        wxLog::SetActiveTarget( m_moduleLog );
        wxApp::SetInstance( m_windowApp );
    }

    ~WINDOW_APP_FIXTURE()
    {
        m_windowApp->ProcessIdle();

        if( wxLog* windowLog = wxLog::SetActiveTarget( m_moduleLog ); windowLog != m_moduleLog )
            delete windowLog;

        // Deleting an application clears the global one, so the module's is put back after
        delete m_windowApp;
        wxApp::SetInstance( m_moduleApp );
    }

    wxAppConsole* m_moduleApp;
    wxApp*        m_windowApp;
    wxLog*        m_moduleLog;
};


/// A document whose window is a bare panel, with switches for what the host asks of it.
class TEST_DOCUMENT : public PCB_DOCUMENT
{
public:
    TEST_DOCUMENT( wxWindow* aParent, const wxString& aKey, std::vector<wxString>* aLog ) :
            m_key( aKey ),
            m_log( aLog ),
            m_window( new wxPanel( aParent ) )
    {
    }

    wxString  GetKey() const override { return m_key; }
    wxString  GetTitle() const override { return m_title; }
    bool      IsModified() const override { return m_isModified; }
    wxWindow* GetWindow() override { return m_alternateWindow ? m_alternateWindow : m_window; }

    void OnActivate() override { m_log->push_back( m_key + wxS( " activated" ) ); }
    void OnDeactivate() override { m_log->push_back( m_key + wxS( " deactivated" ) ); }

    bool RequestClose() override
    {
        m_log->push_back( m_key + wxS( " close asked" ) );
        return m_isCloseAllowed;
    }

    wxString m_title = wxS( "document" );
    bool     m_isModified = false;
    bool     m_isCloseAllowed = true;

    /// When set, the window the document shows instead of its first, as the board shows its 3D view
    wxWindow* m_alternateWindow = nullptr;

    wxWindow* FirstWindow() const { return m_window; }

private:
    wxString               m_key;
    std::vector<wxString>* m_log;
    wxWindow*              m_window;
};
} // namespace


BOOST_AUTO_TEST_SUITE( PcbDocumentHost, *boost::unit_test::precondition( canRunDisplayTests ) )


BOOST_FIXTURE_TEST_CASE( DocumentOpensRaisesAndCloses, WINDOW_APP_FIXTURE )
{
    wxFrame*              frame = new wxFrame( nullptr, wxID_ANY, wxS( "parent" ) );
    PCB_DOCUMENT_HOST*    host = new PCB_DOCUMENT_HOST( frame );
    std::vector<wxString> log;

    // The first document opens active
    TEST_DOCUMENT* first = new TEST_DOCUMENT( host, wxS( "first" ), &log );
    BOOST_CHECK( host->AddDocument( std::unique_ptr<PCB_DOCUMENT>( first ) ) == first );
    BOOST_CHECK_EQUAL( host->GetDocumentCount(), 1u );
    BOOST_CHECK( host->GetActiveDocument() == first );
    BOOST_CHECK( first->GetWindow()->IsShown() );

    // A second opens and takes over: the first is deactivated and hidden
    TEST_DOCUMENT* second = new TEST_DOCUMENT( host, wxS( "second" ), &log );
    host->AddDocument( std::unique_ptr<PCB_DOCUMENT>( second ) );
    BOOST_CHECK_EQUAL( host->GetDocumentCount(), 2u );
    BOOST_CHECK( host->GetActiveDocument() == second );
    BOOST_CHECK( !first->GetWindow()->IsShown() );
    BOOST_CHECK( second->GetWindow()->IsShown() );

    // Opening a key that is open raises it and does not add a tab
    TEST_DOCUMENT* again = new TEST_DOCUMENT( host, wxS( "first" ), &log );
    BOOST_CHECK( host->AddDocument( std::unique_ptr<PCB_DOCUMENT>( again ) ) == first );
    BOOST_CHECK_EQUAL( host->GetDocumentCount(), 2u );
    BOOST_CHECK( host->GetActiveDocument() == first );
    BOOST_CHECK( first->GetWindow()->IsShown() );
    BOOST_CHECK( !second->GetWindow()->IsShown() );

    // Raising the active document again does not deactivate it
    log.clear();
    BOOST_CHECK( host->RaiseDocument( wxS( "first" ) ) );
    BOOST_CHECK( log.empty() );
    BOOST_CHECK( !host->RaiseDocument( wxS( "missing" ) ) );

    // A document that refuses to close stays, active or not
    second->m_isCloseAllowed = false;
    BOOST_CHECK( !host->CloseDocument( wxS( "second" ) ) );
    BOOST_CHECK_EQUAL( host->GetDocumentCount(), 2u );
    BOOST_CHECK( host->GetActiveDocument() == first );

    // Closing the active one raises its neighbor
    second->m_isCloseAllowed = true;
    BOOST_CHECK( host->CloseActiveDocument() );
    BOOST_CHECK_EQUAL( host->GetDocumentCount(), 1u );
    BOOST_CHECK( host->GetActiveDocument() == second );
    BOOST_CHECK( second->GetWindow()->IsShown() );
    BOOST_CHECK( host->FindDocument( wxS( "first" ) ) == nullptr );

    // And the last one can be closed too
    BOOST_CHECK( host->CloseDocument( wxS( "second" ) ) );
    BOOST_CHECK_EQUAL( host->GetDocumentCount(), 0u );
    BOOST_CHECK( host->GetActiveDocument() == nullptr );

    frame->Destroy();
}


BOOST_FIXTURE_TEST_CASE( ClosingAnInactiveDocumentKeepsTheActiveOne, WINDOW_APP_FIXTURE )
{
    wxFrame*              frame = new wxFrame( nullptr, wxID_ANY, wxS( "parent" ) );
    PCB_DOCUMENT_HOST*    host = new PCB_DOCUMENT_HOST( frame );
    std::vector<wxString> log;
    TEST_DOCUMENT*        documents[3];

    for( int ii = 0; ii < 3; ++ii )
    {
        documents[ii] = new TEST_DOCUMENT( host, wxString::Format( wxS( "d%d" ), ii ), &log );
        host->AddDocument( std::unique_ptr<PCB_DOCUMENT>( documents[ii] ) );
    }

    BOOST_CHECK( host->GetActiveDocument() == documents[2] );

    // A tab before the active one goes: the active document stays and is still the one at the right index
    BOOST_CHECK( host->CloseDocument( wxS( "d0" ) ) );
    BOOST_CHECK( host->GetActiveDocument() == documents[2] );
    BOOST_CHECK( host->IsDocumentActive( wxS( "d2" ) ) );
    BOOST_CHECK( host->RaiseDocument( wxS( "d1" ) ) );
    BOOST_CHECK( host->GetActiveDocument() == documents[1] );

    frame->Destroy();
}


BOOST_FIXTURE_TEST_CASE( TabFollowsTheDocumentsTitleAndModifiedMark, WINDOW_APP_FIXTURE )
{
    wxFrame*              frame = new wxFrame( nullptr, wxID_ANY, wxS( "parent" ) );
    PCB_DOCUMENT_HOST*    host = new PCB_DOCUMENT_HOST( frame );
    std::vector<wxString> log;
    TEST_DOCUMENT*        document = new TEST_DOCUMENT( host, wxS( "doc" ), &log );

    host->AddDocument( std::unique_ptr<PCB_DOCUMENT>( document ) );

    // The strip asks the host for the mark each time it draws a tab
    auto isMarked = [&]() -> bool
    {
        return host->GetTabs()->onQueryVisualState( 0 ).showAsterisk;
    };

    BOOST_CHECK( !isMarked() );
    document->m_isModified = true;
    host->RefreshDocument( wxS( "doc" ) );
    BOOST_CHECK( isMarked() );

    document->m_title = wxS( "renamed.kicad_pcb" );
    host->RefreshDocument( wxS( "doc" ) );
    BOOST_CHECK_EQUAL( host->GetTabs()->Model().Entries()[0].key, wxS( "doc" ) );

    document->m_isModified = false;
    host->RefreshDocument( wxS( "doc" ) );
    BOOST_CHECK( !isMarked() );

    frame->Destroy();
}


BOOST_FIXTURE_TEST_CASE( DocumentSwapsTheWindowItShows, WINDOW_APP_FIXTURE )
{
    wxFrame*              frame = new wxFrame( nullptr, wxID_ANY, wxS( "parent" ) );
    PCB_DOCUMENT_HOST*    host = new PCB_DOCUMENT_HOST( frame );
    std::vector<wxString> log;
    TEST_DOCUMENT*        board = new TEST_DOCUMENT( host, wxS( "board" ), &log );
    TEST_DOCUMENT*        other = new TEST_DOCUMENT( host, wxS( "other" ), &log );

    host->AddDocument( std::unique_ptr<PCB_DOCUMENT>( board ) );
    host->AddDocument( std::unique_ptr<PCB_DOCUMENT>( other ) );
    host->RaiseDocument( wxS( "board" ) );

    // Made elsewhere, as the 3D view is made on the frame's first request: the host adopts it on the swap
    wxPanel* view3D = new wxPanel( frame );
    view3D->Hide();

    // The active document shows its new window in place of the first, which is hidden and kept; the swap is not a
    // change of document, so nothing is activated or deactivated
    log.clear();
    board->m_alternateWindow = view3D;
    host->UpdateDocumentWindow( wxS( "board" ) );
    BOOST_CHECK( view3D->GetParent() == host );
    BOOST_CHECK( view3D->IsShown() );
    BOOST_CHECK( !board->FirstWindow()->IsShown() );
    BOOST_CHECK( board->FirstWindow()->GetParent() == host );
    BOOST_CHECK( host->GetActiveDocument() == board );
    BOOST_CHECK_EQUAL( host->GetDocumentCount(), 2u );
    BOOST_CHECK( log.empty() );

    // Asking again with nothing changed changes nothing
    host->UpdateDocumentWindow( wxS( "board" ) );
    BOOST_CHECK( view3D->IsShown() );
    BOOST_CHECK( !board->FirstWindow()->IsShown() );

    // Another tab hides the window the document shows now, and raising the document again shows that one
    host->RaiseDocument( wxS( "other" ) );
    BOOST_CHECK( !view3D->IsShown() );
    BOOST_CHECK( !board->FirstWindow()->IsShown() );
    BOOST_CHECK( other->GetWindow()->IsShown() );

    // A swap while the document is not active shows neither of its windows until it is raised
    board->m_alternateWindow = nullptr;
    host->UpdateDocumentWindow( wxS( "board" ) );
    BOOST_CHECK( !view3D->IsShown() );
    BOOST_CHECK( !board->FirstWindow()->IsShown() );
    BOOST_CHECK( other->GetWindow()->IsShown() );

    host->RaiseDocument( wxS( "board" ) );
    BOOST_CHECK( board->FirstWindow()->IsShown() );
    BOOST_CHECK( !view3D->IsShown() );
    BOOST_CHECK( !other->GetWindow()->IsShown() );

    // Back to the adopted window: it is not adopted twice
    board->m_alternateWindow = view3D;
    host->UpdateDocumentWindow( wxS( "board" ) );
    BOOST_CHECK( view3D->IsShown() );
    BOOST_CHECK( !board->FirstWindow()->IsShown() );

    size_t sizerItems = host->GetSizer()->GetItemCount();
    board->m_alternateWindow = nullptr;
    host->UpdateDocumentWindow( wxS( "board" ) );
    board->m_alternateWindow = view3D;
    host->UpdateDocumentWindow( wxS( "board" ) );
    BOOST_CHECK_EQUAL( host->GetSizer()->GetItemCount(), sizerItems );

    // An unknown key is ignored
    host->UpdateDocumentWindow( wxS( "missing" ) );
    BOOST_CHECK( view3D->IsShown() );

    frame->Destroy();
}


BOOST_FIXTURE_TEST_CASE( SaveOnATabRaisesItsDocumentAndSaves, WINDOW_APP_FIXTURE )
{
    wxFrame*              frame = new wxFrame( nullptr, wxID_ANY, wxS( "parent" ) );
    PCB_DOCUMENT_HOST*    host = new PCB_DOCUMENT_HOST( frame );
    std::vector<wxString> log;

    host->AddDocument( std::make_unique<TEST_DOCUMENT>( host, wxS( "board" ), &log ) );
    host->AddDocument( std::make_unique<TEST_DOCUMENT>( host, wxS( "stackup" ), &log ) );
    host->RaiseDocument( wxS( "board" ) );

    // Without a handler the strip offers no Save, as in upstream's editors
    BOOST_CHECK( !host->GetTabs()->onSaveTabRequested );
    BOOST_CHECK( !host->GetTabs()->SaveTab( 1 ) );

    std::vector<wxString> savedWithActive;
    host->SetSaveHandler(
            [&]()
            {
                savedWithActive.push_back( host->GetActiveDocument()->GetKey() );
            } );

    BOOST_CHECK( host->GetTabs()->onSaveTabRequested );

    // Save on the stackup's tab while the board is shown: the stackup is raised first, so it applies its edits
    BOOST_CHECK( host->GetTabs()->SaveTab( 1 ) );
    BOOST_REQUIRE_EQUAL( savedWithActive.size(), 1u );
    BOOST_CHECK_EQUAL( savedWithActive[0], wxS( "stackup" ) );

    BOOST_CHECK( host->GetTabs()->SaveTab( 0 ) );
    BOOST_REQUIRE_EQUAL( savedWithActive.size(), 2u );
    BOOST_CHECK_EQUAL( savedWithActive[1], wxS( "board" ) );

    // No tab, no save
    BOOST_CHECK( !host->GetTabs()->SaveTab( 2 ) );
    BOOST_CHECK_EQUAL( savedWithActive.size(), 2u );

    host->SetSaveHandler( nullptr );
    BOOST_CHECK( !host->GetTabs()->onSaveTabRequested );

    frame->Destroy();
}


BOOST_AUTO_TEST_SUITE_END()
