/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "qa_utils/wx_utils/unit_test_utils.h"

#include <fstream>
#include <iostream>

#include <wx/app.h>
#include <wx/display.h>
#include <wx/filename.h>
#include <wx/utils.h>

#include <boost/cstdlib.hpp>
#include <boost/test/tree/traverse.hpp>
#include <boost/test/tree/visitor.hpp>

#if defined( __WXGTK__ )
#include <gdk/gdk.h> // For gdk_display_get_default()
#include <gtk/gtk.h> // For gtk_init_check()
#endif

std::ostream& boost_test_print_type( std::ostream& os, wxPoint const& aPt )
{
    os << "WXPOINT[ x=\"" << aPt.x << "\" y=\"" << aPt.y << "\" ]";
    return os;
}


std::string KI_TEST::GetEeschemaTestDataDir()
{
    const char* env = std::getenv( "KICAD_TEST_EESCHEMA_DATA_DIR" );
    std::string fn;

    if( !env )
    {
        // Use the compiled-in location of the data dir
        // (i.e. where the files were at build time)
        fn = GetTestDataRootDir();
        fn += "sch";
    }
    else
    {
        // Use whatever was given in the env var
        fn = env;
    }

    // Ensure the string ends in / to force a directory interpretation
    fn += "/";

    return fn;
}


#ifndef QA_DATA_ROOT
#define QA_DATA_ROOT "???"
#endif

std::string KI_TEST::GetTestDataRootDir()
{
    const char* env = std::getenv( "QA_DATA_ROOT" );
    std::string fn;

    if( !env )
    {
        // Use the compiled-in location of the data dir
        // (i.e. where the files were at build time)
        fn = QA_DATA_ROOT;
    }
    else
    {
        // Use whatever was given in the env var
        fn = env;
    }

    // Ensure the string ends in / to force a directory interpretation
    fn += "/";

    return fn;
}


std::vector<uint8_t> KI_TEST::LoadBinaryData( const std::string& aFilePath, std::optional<size_t> aLoadBytes )
{
    std::ifstream fileStream( aFilePath, std::ios::binary );

    if( !fileStream )
        throw std::runtime_error( "Failed to open file: " + aFilePath );

    fileStream.seekg( 0, std::ios::end );
    const size_t fileSize = static_cast<size_t>( fileStream.tellg() );
    fileStream.seekg( 0, std::ios::beg );

    const size_t bytesToRead = aLoadBytes.value_or( fileSize );

    if( bytesToRead > fileSize )
        throw std::runtime_error( "Requested " + std::to_string( bytesToRead ) + " bytes but file is "
                                  + std::to_string( fileSize ) + " bytes: " + aFilePath );

    std::vector<uint8_t> data( bytesToRead );
    fileStream.read( reinterpret_cast<char*>( data.data() ), bytesToRead );

    if( static_cast<size_t>( fileStream.gcount() ) != bytesToRead )
        throw std::runtime_error( "Short read from file: " + aFilePath );

    return data;
}


std::string KI_TEST::LoadStringData( const wxString& aPath )
{
    const std::vector<uint8_t> data = KI_TEST::LoadBinaryData( aPath.ToStdString() );

    return std::string( data.begin(), data.end() );
}


namespace
{
/// The test cases which have been skipped for want of a display
std::set<boost::unit_test::test_unit_id> s_skippedForDisplay;


/// Whether there is a display to make widgets on, opening the one the environment names if none is open yet
bool openDisplay()
{
#ifdef __WXGTK__
    // The test programs start wxWidgets without an application object, so GTK is not initialized.  The display opened
    // here is kept until the program ends: GTK's renderer makes widgets which it keeps, and wx crashes destroying them
    // at exit if their display has gone.
    if( !gdk_display_get_default() )
    {
        gtk_init_check( nullptr, nullptr );

        if( !gdk_display_get_default() )
        {
            if( GdkDisplay* display = gdk_display_open( nullptr ) )
                gdk_display_manager_set_default_display( gdk_display_manager_get(), display );
        }

        if( gdk_display_get_default() )
            wxDisplay::InvalidateCache();
    }

    return gdk_display_get_default() != nullptr;
#else
    // Other platforms always have one to give
    return true;
#endif
}
} // namespace


bool KI_TEST::CanDoDisplayTests()
{
    if( openDisplay() )
        return true;

    const boost::unit_test::test_unit_id current = boost::unit_test::framework::current_test_case_id();

    if( current != boost::unit_test::INV_TEST_UNIT_ID )
        s_skippedForDisplay.insert( current );

    return false;
}


boost::test_tools::assertion_result KI_TEST::HasDisplay( boost::unit_test::test_unit_id aUnit )
{
    if( openDisplay() )
        return true;

    // The precondition of a suite stands for every case in it
    struct CASES : public boost::unit_test::test_tree_visitor
    {
        void visit( const boost::unit_test::test_case& aCase ) override { s_skippedForDisplay.insert( aCase.p_id ); }
    } cases;

    boost::unit_test::traverse_test_tree( aUnit, cases );

    boost::test_tools::assertion_result result( false );
    result.message() << "no display";
    return result;
}


int KI_TEST::ReportDisplaySkips( int aResult )
{
    if( s_skippedForDisplay.empty() )
        return aResult;

    std::cerr << s_skippedForDisplay.size() << " test cases were skipped for want of a display" << std::endl;

    // On CI there is a display, or one was meant to be there: a skip would pass for a run
    wxString ci;

    if( aResult == boost::exit_success && wxGetEnv( wxS( "CI" ), &ci ) && !ci.IsEmpty() )
    {
        std::cerr << "This fails the run, as CI is set" << std::endl;
        return boost::exit_test_failure;
    }

    return aResult;
}


KI_TEST::WINDOW_APP_FIXTURE::WINDOW_APP_FIXTURE() :
        m_moduleApp( wxApp::GetInstance() ),
        m_windowApp( nullptr )
{
    // Read without GetActiveTarget(), which would create a target where the module has none yet. Where it has none, the
    // test logs to stderr: the target a wxApp would make is a wxLogGui, whose messages the idle processing at the end
    // put in a modal message box, which waited for a click that never came
    m_moduleLog = wxLog::SetActiveTarget( nullptr );
    wxLog::SetActiveTarget( m_moduleLog ? m_moduleLog : new wxLogStderr );

    // A module that runs a wxApp already keeps it
    if( m_moduleApp && m_moduleApp->IsGUI() )
        return;

    // Nothing of the module's application may cross into the test's: a handler with events pending is listed with the
    // application it queued them in, and one deleted under the other application stayed in that list, freed
    if( m_moduleApp )
        m_moduleApp->ProcessPendingEvents();

    m_windowApp = new wxApp;
    wxApp::SetInstance( m_windowApp );
}


KI_TEST::WINDOW_APP_FIXTURE::~WINDOW_APP_FIXTURE()
{
    if( wxApp* app = m_windowApp ? m_windowApp : dynamic_cast<wxApp*>( m_moduleApp ) )
        app->ProcessIdle();

    if( wxLog* windowLog = wxLog::SetActiveTarget( m_moduleLog ); windowLog != m_moduleLog )
        delete windowLog;

    if( !m_windowApp )
        return;

    // Deleting an application clears the global one, so the module's is put back after
    delete m_windowApp;
    wxApp::SetInstance( m_moduleApp );
}


KI_TEST::DISPLAY_FOR_WIDGETS::DISPLAY_FOR_WIDGETS() :
        m_isAvailable( CanDoDisplayTests() )
{
}
