/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file
 * Preferences > PCB Editor > Editing Options is found by the settings search through the labels of its controls, the
 * way every other option on a page is, and the "On-line DRC" check box (#290) is one of them.
 */

#include <boost/test/data/test_case.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <dialogs/panel_edit_options.h>
#include <widgets/paged_dialog.h>
#include <widgets/wx_treebook.h>
#include <base_units.h>
#include <units_provider.h>
#include <wx/app.h>
#include <wx/checkbox.h>
#include <wx/frame.h>
#include <wx/log.h>
#include <wx/panel.h>
#include <wx/srchctrl.h>
#include <wx/treectrl.h>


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


/// A Preferences dialog of three pages: a bare one, and the PCB editor's and the footprint editor's Editing Options
class EDIT_OPTIONS_SEARCH_DIALOG : public PAGED_DIALOG
{
public:
    /// Opened over a frame, as Preferences opens over an editor's
    explicit EDIT_OPTIONS_SEARCH_DIALOG( wxWindow* aParent, bool aLikePreferences = false ) :
            PAGED_DIALOG( aParent, wxS( "Editing Options search" ), false, false ),
            m_unitsProvider( pcbIUScale, EDA_UNITS::MM )
    {
        // Preferences builds each editor's page lazily, on demand, and lets go of it once it is indexed
        if( aLikePreferences )
            ReleasePagesAfterIndexing();

        SetEvtHandlerEnabled( false );
        m_treebook->AddPage( new wxPanel( m_treebook ), wxS( "General" ) );

        for( bool isFootprintEditor : { false, true } )
        {
            auto makePanel = [this, isFootprintEditor]( wxWindow* aParent ) -> wxWindow*
            {
                return new PANEL_EDIT_OPTIONS( aParent, &m_unitsProvider, nullptr, isFootprintEditor );
            };
            const wxString title =
                    isFootprintEditor ? wxS( "Footprint Editing Options" ) : wxS( "PCB Editing Options" );

            if( aLikePreferences )
                m_treebook->AddLazyPage( makePanel, title );
            else
                m_treebook->AddPage( makePanel( m_treebook ), title );
        }

        SetEvtHandlerEnabled( true );
    }

    /// Search for the query once every page has been read, and say whether the PCB Editing Options matched
    bool EditingOptionsMatch( const wxString& aQuery ) { return PageMatches( aQuery, 1 ); }

    /// Search for the query once every page has been read, and say whether the page at aPage is lit
    bool PageMatches( const wxString& aQuery, size_t aPage )
    {
        wxSearchCtrl* search = dynamic_cast<wxSearchCtrl*>( FindWindowByName( wxSearchCtrlNameStr, this ) );
        BOOST_REQUIRE( search );
        search->SetValue( aQuery );

        for( size_t page = 0; page <= m_treebook->GetPageCount(); ++page )
        {
            wxIdleEvent event;
            ProcessWindowEvent( event );

            if( !event.MoreRequested() )
                break;
        }

        return m_treebook->GetTreeCtrl()->IsBold( m_treebook->GetPageTreeItem( aPage ) );
    }

private:
    UNITS_PROVIDER m_unitsProvider;
};
} // namespace


BOOST_AUTO_TEST_SUITE( EditOptionsSearch, *boost::unit_test::precondition( canRunDisplayTests ) )


BOOST_FIXTURE_TEST_CASE( OnlineDrcIsFoundByItsLabel, WINDOW_APP_FIXTURE )
{
    wxFrame*                    frame = new wxFrame( nullptr, wxID_ANY, wxS( "parent" ) );
    EDIT_OPTIONS_SEARCH_DIALOG* dialog = new EDIT_OPTIONS_SEARCH_DIALOG( frame );

    // The words of "On-line DRC", whole and in part, and a neighbor in the same Miscellaneous group for comparison
    for( const wxString query :
         { wxS( "drc" ), wxS( "on-line" ), wxS( "on-line drc" ), wxS( "DRC on-line" ), wxS( "page limits" ) } )
        BOOST_CHECK_MESSAGE( dialog->EditingOptionsMatch( query ), "the search for '" << query << "' misses the page" );

    BOOST_CHECK( !dialog->EditingOptionsMatch( wxS( "no such option" ) ) );

    dialog->Destroy();
    frame->Destroy();
}


BOOST_DATA_TEST_CASE_F( WINDOW_APP_FIXTURE, OnlineDrcBelongsToThePcbEditorsPageOnly,
                        boost::unit_test::data::make( { false, true } ), isLikePreferences )
{
    wxFrame*                    frame = new wxFrame( nullptr, wxID_ANY, wxS( "parent" ) );
    EDIT_OPTIONS_SEARCH_DIALOG* dialog = new EDIT_OPTIONS_SEARCH_DIALOG( frame, isLikePreferences );

    // The footprint editor's page is built from the same panel, whose PCB-only page holds the box
    for( const wxString query : { wxS( "on-line" ), wxS( "drc" ), wxS( "on-line drc" ) } )
    {
        BOOST_CHECK_MESSAGE( dialog->PageMatches( query, 1 ), "the search for '" << query << "' misses the PCB page" );
        BOOST_CHECK_MESSAGE( !dialog->PageMatches( query, 2 ),
                             "the search for '" << query << "' lights the footprint editor's page" );
    }

    dialog->Destroy();
    frame->Destroy();
}


BOOST_FIXTURE_TEST_CASE( OnlineDrcIsAShownCheckBoxOfTheMiscellaneousGroup, WINDOW_APP_FIXTURE )
{
    wxFrame*            parent = new wxFrame( nullptr, wxID_ANY, wxS( "parent" ) );
    UNITS_PROVIDER      unitsProvider( pcbIUScale, EDA_UNITS::MM );
    PANEL_EDIT_OPTIONS* panel = new PANEL_EDIT_OPTIONS( parent, &unitsProvider, nullptr, false );
    wxCheckBox*         onlineDrc = dynamic_cast<wxCheckBox*>( panel->FindWindowByLabel( wxS( "On-line DRC" ) ) );

    BOOST_REQUIRE( onlineDrc );
    BOOST_CHECK_EQUAL( onlineDrc->GetLabelText(), wxString( wxS( "On-line DRC" ) ) );
    BOOST_CHECK( onlineDrc->IsShown() );
    BOOST_CHECK( !onlineDrc->GetToolTipText().IsEmpty() );

    parent->Destroy();
}


BOOST_AUTO_TEST_SUITE_END()
