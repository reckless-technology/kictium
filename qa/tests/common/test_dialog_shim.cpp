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

#define BOOST_TEST_NO_MAIN
#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <dialog_shim.h>

#include <wx/display.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/textctrl.h>


#define SKIP_IF_HEADLESS()                                                                                             \
    do                                                                                                                 \
    {                                                                                                                  \
        if( !KI_TEST::CanDoDisplayTests() )                                                                            \
        {                                                                                                              \
            BOOST_TEST_MESSAGE( "Skipping test - no display available" );                                              \
            return;                                                                                                    \
        }                                                                                                              \
    } while( 0 )

namespace
{
class TEST_PERSIST_DIALOG : public DIALOG_SHIM
{
public:
    TEST_PERSIST_DIALOG( const wxString& aTitle, bool aOptOutFileName ) :
            DIALOG_SHIM( nullptr, wxID_ANY, aTitle )
    {
        // Two controls so we can watch one restore while the other opts out.
        // Keys are generated from class name plus sibling index, so identically
        // shaped dialogs share persisted state.
        m_plainCtrl = new wxTextCtrl( this, wxID_ANY );
        m_fileNameCtrl = new wxTextCtrl( this, wxID_ANY );

        if( aOptOutFileName )
            OptOut( m_fileNameCtrl );
    }

    wxTextCtrl* m_plainCtrl;
    wxTextCtrl* m_fileNameCtrl;
};


class TEST_NOTEBOOK_DIALOG : public DIALOG_SHIM
{
public:
    TEST_NOTEBOOK_DIALOG( const wxString& aTitle ) :
            DIALOG_SHIM( nullptr, wxID_ANY, aTitle )
    {
        m_notebook = new wxNotebook( this, wxID_ANY );

        for( const wxString& page : { wxS( "General" ), wxS( "Layers" ), wxS( "Models" ) } )
            m_notebook->AddPage( new wxPanel( m_notebook ), page );
    }

    wxNotebook* m_notebook;
};


// The tab a plain dialog of this title opens on
int rememberedTab( const wxString& aTitle )
{
    TEST_NOTEBOOK_DIALOG* dlg = new TEST_NOTEBOOK_DIALOG( aTitle );
    dlg->LoadControlState();

    int selection = dlg->m_notebook->GetSelection();
    dlg->Destroy();

    return selection;
}


// Leave a tab behind, as a user who closed the dialog on it
void rememberTab( const wxString& aTitle, int aPage )
{
    TEST_NOTEBOOK_DIALOG* dlg = new TEST_NOTEBOOK_DIALOG( aTitle );
    dlg->m_notebook->ChangeSelection( aPage );
    dlg->SaveControlState();
    dlg->Destroy();
}
} // namespace


BOOST_AUTO_TEST_SUITE( DialogShimControlPersistence )


// Regression test for https://gitlab.com/kicad/code/kicad/-/work_items/24860
// LoadControlState() restored the last-typed value from kicad_common over a
// value the dialog had already loaded from the project file.  Controls backed
// by project settings opt out, and that opt-out must hold on both the load
// and the save side.
//
// Dialogs are heap-allocated and released with Destroy() because destroying a
// top-level window directly crashes in this harness (no running event loop).
BOOST_AUTO_TEST_CASE( OptOutControlNotRestored )
{
    SKIP_IF_HEADLESS();

    // A dialog needs an application object, which the test program does not have
    KI_TEST::WINDOW_APP_FIXTURE app;

    wxString title = wxS( "PersistTestOptOutLoad" );

    TEST_PERSIST_DIALOG* seed = new TEST_PERSIST_DIALOG( title, false );
    seed->m_plainCtrl->SetValue( wxS( "stale_plain" ) );
    seed->m_fileNameCtrl->SetValue( wxS( "stale_from_common.csv" ) );
    seed->SaveControlState();
    seed->Destroy();

    TEST_PERSIST_DIALOG* dlg = new TEST_PERSIST_DIALOG( title, true );
    dlg->m_plainCtrl->SetValue( wxS( "project_plain" ) );
    dlg->m_fileNameCtrl->SetValue( wxS( "value_from_project.csv" ) );
    dlg->LoadControlState();

    // The non-opted control restores, proving LoadControlState actually ran
    BOOST_CHECK_EQUAL( dlg->m_plainCtrl->GetValue(), wxString( "stale_plain" ) );

    // The opted-out control keeps the value set by the dialog
    BOOST_CHECK_EQUAL( dlg->m_fileNameCtrl->GetValue(), wxString( "value_from_project.csv" ) );

    dlg->Destroy();
}


BOOST_AUTO_TEST_CASE( OptOutControlNotSaved )
{
    SKIP_IF_HEADLESS();

    // A dialog needs an application object, which the test program does not have
    KI_TEST::WINDOW_APP_FIXTURE app;

    wxString title = wxS( "PersistTestOptOutSave" );

    TEST_PERSIST_DIALOG* seed = new TEST_PERSIST_DIALOG( title, true );
    seed->m_plainCtrl->SetValue( wxS( "saved_plain" ) );
    seed->m_fileNameCtrl->SetValue( wxS( "must_not_be_saved.csv" ) );
    seed->SaveControlState();
    seed->Destroy();

    TEST_PERSIST_DIALOG* dlg = new TEST_PERSIST_DIALOG( title, false );
    dlg->m_plainCtrl->SetValue( wxS( "overwrite_me" ) );
    dlg->m_fileNameCtrl->SetValue( wxS( "value_from_project.csv" ) );
    dlg->LoadControlState();

    // Sanity check that this dialog's persisted state exists
    BOOST_CHECK_EQUAL( dlg->m_plainCtrl->GetValue(), wxString( "saved_plain" ) );

    // Nothing was persisted for the opted-out control, so nothing restores
    // over it even without an opt-out on the loading side
    BOOST_CHECK_EQUAL( dlg->m_fileNameCtrl->GetValue(), wxString( "value_from_project.csv" ) );

    dlg->Destroy();
}


// A job's window shows the job's values, and its title is another job's too (#1361)
BOOST_AUTO_TEST_CASE( JobSettingsNeitherRestoredNorSaved )
{
    SKIP_IF_HEADLESS();

    // A dialog needs an application object, which the test program does not have
    KI_TEST::WINDOW_APP_FIXTURE app;

    wxString title = wxS( "PersistTestJobSettings" );

    TEST_PERSIST_DIALOG* seed = new TEST_PERSIST_DIALOG( title, false );
    seed->m_plainCtrl->SetValue( wxS( "from_another_window" ) );
    seed->SaveControlState();
    seed->Destroy();

    {
        DIALOG_SHIM::JOB_SETTINGS_SCOPE jobSettings;

        TEST_PERSIST_DIALOG* job = new TEST_PERSIST_DIALOG( title, false );
        job->m_plainCtrl->SetValue( wxS( "the_jobs_own" ) );
        job->LoadControlState();
        BOOST_CHECK_EQUAL( job->m_plainCtrl->GetValue(), wxString( "the_jobs_own" ) );

        job->SaveControlState();
        job->Destroy();
    }

    // What the job's window held was not remembered, and a dialog made afterwards restores as ever
    TEST_PERSIST_DIALOG* dlg = new TEST_PERSIST_DIALOG( title, false );
    dlg->LoadControlState();
    BOOST_CHECK_EQUAL( dlg->m_plainCtrl->GetValue(), wxString( "from_another_window" ) );
    dlg->Destroy();
}


BOOST_AUTO_TEST_CASE( AskedPageNotMovedByRestore )
{
    SKIP_IF_HEADLESS();

    KI_TEST::WINDOW_APP_FIXTURE app;

    wxString title = wxS( "PersistTestAskedPage" );
    rememberTab( title, 0 );

    TEST_NOTEBOOK_DIALOG* dlg = new TEST_NOTEBOOK_DIALOG( title );
    dlg->OpenOnPage( dlg->m_notebook, 2 );
    dlg->LoadControlState();

    BOOST_CHECK_EQUAL( dlg->m_notebook->GetSelection(), 2 );

    dlg->Destroy();
}


BOOST_AUTO_TEST_CASE( AskedPageNotRemembered )
{
    SKIP_IF_HEADLESS();

    KI_TEST::WINDOW_APP_FIXTURE app;

    wxString title = wxS( "PersistTestAskedPageSave" );
    rememberTab( title, 1 );

    TEST_NOTEBOOK_DIALOG* dlg = new TEST_NOTEBOOK_DIALOG( title );
    dlg->OpenOnPage( dlg->m_notebook, 2 );
    dlg->LoadControlState();
    dlg->SaveControlState();
    dlg->Destroy();

    BOOST_CHECK_EQUAL( rememberedTab( title ), 1 );
}


BOOST_AUTO_TEST_CASE( TabTheUserMovedToIsRemembered )
{
    SKIP_IF_HEADLESS();

    KI_TEST::WINDOW_APP_FIXTURE app;

    wxString title = wxS( "PersistTestAskedPageLeft" );
    rememberTab( title, 1 );

    TEST_NOTEBOOK_DIALOG* dlg = new TEST_NOTEBOOK_DIALOG( title );
    dlg->OpenOnPage( dlg->m_notebook, 2 );
    dlg->LoadControlState();
    dlg->m_notebook->ChangeSelection( 0 );
    dlg->SaveControlState();
    dlg->Destroy();

    BOOST_CHECK_EQUAL( rememberedTab( title ), 0 );
}


// A changed dialog's title starts with '*', and what it saves is still its own (#1370)
BOOST_AUTO_TEST_CASE( ChangedDialogStateReadBack )
{
    SKIP_IF_HEADLESS();

    KI_TEST::WINDOW_APP_FIXTURE app;

    wxString title = wxS( "PersistTestChanged" );

    TEST_PERSIST_DIALOG* seed = new TEST_PERSIST_DIALOG( title, false );
    seed->m_plainCtrl->SetValue( wxS( "left_by_the_user" ) );
    seed->OnModify();
    BOOST_REQUIRE_EQUAL( seed->GetTitle(), wxString( "*PersistTestChanged" ) );
    seed->SaveControlState();
    seed->Destroy();

    TEST_PERSIST_DIALOG* dlg = new TEST_PERSIST_DIALOG( title, false );
    dlg->LoadControlState();

    BOOST_CHECK_EQUAL( dlg->m_plainCtrl->GetValue(), wxString( "left_by_the_user" ) );

    dlg->Destroy();
}


BOOST_AUTO_TEST_SUITE_END()
