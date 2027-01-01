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
 * @file test_panel_common_settings_layout.cpp
 *
 * Preferences > Common laid out whole (#243). The dialog is built as EDA_BASE_FRAME::ShowPreferences() builds it,
 * with Common as its first, lazy page, and given its data as ShowModal() gives it, but never shown. Then no two of
 * the page's controls may overlap, and no pop-up may be smaller than it needs to be, nor narrower than the platform
 * needs to draw its widest item whole (#632). It is built twice: with the editor pages collapsed, as the project
 * manager opens it, and with them expanded, as an editor opens it. Then it is built on a small display, where the
 * dialog is held shorter than the page and the page must scroll instead.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <dialogs/panel_common_settings.h>
#include <mock_pgm_base.h>
#include <pgm_base.h>
#include <widgets/paged_dialog.h>
#include <widgets/wx_treebook.h>

#include <kiplatform/ui.h>

#ifdef KICAD_HOUSE_FONTS
#include <paths.h>
#endif

#include <wx/choice.h>
#include <wx/display.h>
#include <wx/evtloop.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/statline.h>

#include <algorithm>
#include <functional>
#include <optional>
#include <vector>


namespace
{
/// Where a window lies within an ancestor, from the positions of the windows between them
wxRect rectWithin( wxWindow* aAncestor, wxWindow* aWindow )
{
    wxRect rect( aWindow->GetPosition(), aWindow->GetSize() );

    for( wxWindow* parent = aWindow->GetParent(); parent && parent != aAncestor; parent = parent->GetParent() )
        rect.Offset( parent->GetPosition() );

    return rect;
}


/// The visible controls under a window that hold no controls of their own; a box or a rule only frames others
void collectControls( wxWindow* aWindow, std::vector<wxWindow*>& aControls )
{
    for( wxWindow* child : aWindow->GetChildren() )
    {
        if( !child->IsShown() || dynamic_cast<wxStaticBox*>( child ) || dynamic_cast<wxStaticLine*>( child ) )
            continue;

        if( child->GetChildren().IsEmpty() )
            aControls.push_back( child );
        else
            collectControls( child, aControls );
    }
}


wxString describe( wxWindow* aWindow )
{
    wxString label = aWindow->GetLabel();

    if( wxChoice* choice = dynamic_cast<wxChoice*>( aWindow ) )
        label = choice->GetStringSelection();

    return wxString::Format( wxS( "%s \"%s\" at %d,%d %dx%d" ), aWindow->GetClassInfo()->GetClassName(), label,
                             aWindow->GetPosition().x, aWindow->GetPosition().y, aWindow->GetSize().x,
                             aWindow->GetSize().y );
}


/**
 * Build Preferences with Common first and an editor's pages after it, give it its data and check the Common page.
 *
 * @param aIsEditorExpanded expand the editor's pages, as Preferences opened from that editor does
 * @param aDisplaySize a display client area, in DIP, to fit the dialog to in place of the real one
 * @param aIsScrollExpected the display is small enough that the page must scroll on every platform
 * @param aIsEveryPageWideEnough the display is wide enough for every page: none of the book's pages may show a
 *                               sideways scroll bar once selected (#632)
 */
void checkCommonPageLayout( bool aIsEditorExpanded, std::optional<wxSize> aDisplaySize = std::nullopt,
                            bool aIsScrollExpected = false, bool aIsEveryPageWideEnough = false )
{
#ifdef KICAD_HOUSE_FONTS
    // The house build's interface font, which DIALOG_SHIM gives the dialog before its pages are made
    KIPLATFORM::UI::RegisterPrivateFonts( PATHS::GetBundledFontsPath() );
    KIPLATFORM::UI::SetInterfaceFontFamily( "Noto Serif" );
#endif

    // What the page asks the program for when it is given its data: no text editor, the system's PDF viewer
    static wxString noTextEditor;
    static wxString noPdfViewer;
    MOCK_PGM_BASE&  program = static_cast<MOCK_PGM_BASE&>( Pgm() );

    MOCK_EXPECT( program.GetTextEditor ).returns( std::ref( noTextEditor ) );
    MOCK_EXPECT( program.UseSystemPdfBrowser ).returns( true );
    MOCK_EXPECT( program.GetPdfBrowserName ).returns( std::ref( noPdfViewer ) );

    // A title of its own for each build: the dialog reopens at the page it was last closed on, by title
    const wxString title = aIsEditorExpanded ? wxS( "Preferences, an editor's" ) : wxS( "Preferences, the manager's" );

    // Heap-allocated and released with Destroy(): deleting a top-level window here, with no event loop, crashes
    PAGED_DIALOG* dialog = new PAGED_DIALOG( nullptr, title, true, true, wxEmptyString,
                                             wxWindow::FromDIP( wxSize( 980, 560 ), nullptr ) );
    WX_TREEBOOK*  book = dialog->GetTreebook();

    dialog->SetEvtHandlerEnabled( false );

    if( aDisplaySize )
        dialog->SetDisplayAreaForTesting( wxRect( wxPoint( 0, 0 ), dialog->FromDIP( *aDisplaySize ) ) );

    book->AddLazyPage(
            []( wxWindow* aParent ) -> wxWindow*
            {
                return new PANEL_COMMON_SETTINGS( aParent );
            },
            _( "Common" ) );

    // An editor's pages, named as the Footprint Editor's are, whose labels widen the tree once expanded
    const size_t editorPage = book->GetPageCount();
    book->AddPage( new wxPanel( book ), _( "Footprint Editor" ) );

    for( const wxString& name : { _( "Display Options" ), _( "Origins & Axes" ), _( "Footprint Defaults" ),
                                  _( "Graphics Defaults" ), _( "User Layer Names" ) } )
    {
        book->AddSubPage( new wxPanel( book ), name );
    }

    for( size_t ii = 0; ii < book->GetPageCount(); ++ii )
        book->GetPage( ii )->Layout();

    if( aIsEditorExpanded )
        book->ExpandNode( editorPage );

    dialog->SetEvtHandlerEnabled( true );

    // What ShowModal() does before the dialog appears: resolve the first page and give the pages their data. The
    // override is protected, so it is reached as ShowModal() reaches it, through wxWindow.
    BOOST_REQUIRE( static_cast<wxWindow*>( dialog )->TransferDataToWindow() );

    // With KICTIUM_SHOW_PREFERENCES_LAYOUT set to a number of seconds, the dialog is also shown for that long, as
    // ShowModal() shows it, and measured on the screen: a run by hand on a Mac (#243). CI leaves it unset, so nothing
    // is ever shown there.
    wxString showSeconds;

    BOOST_TEST_MESSAGE( "fitted: " << dialog->GetSize().x << "x" << dialog->GetSize().y << ", minimum "
                                   << dialog->GetMinSize().x << "x" << dialog->GetMinSize().y );

    if( wxGetEnv( wxS( "KICTIUM_SHOW_PREFERENCES_LAYOUT" ), &showSeconds ) )
    {
        long seconds = 0;
        showSeconds.ToLong( &seconds );
        dialog->Show( true );

        // The window server and wx deliver the size and paint events showing raises while the dialog is up. A timed
        // dispatch, because on macOS Pending() can report an event that Dispatch() then waits for without end.
        wxGUIEventLoop       loop;
        wxEventLoopActivator activator( &loop );
        const wxLongLong     until = wxGetLocalTimeMillis() + 1000 * std::max( 1L, seconds );

        while( wxGetLocalTimeMillis() < until )
            loop.DispatchTimeout( 20 );

        BOOST_TEST_MESSAGE( "shown: " << dialog->GetSize().x << "x" << dialog->GetSize().y << ", minimum "
                                      << dialog->GetMinSize().x << "x" << dialog->GetMinSize().y );
    }

    wxWindow* page = book->GetResolvedPage( 0 );
    BOOST_REQUIRE( dynamic_cast<PANEL_COMMON_SETTINGS*>( page ) );

    std::vector<wxWindow*> controls;
    collectControls( page, controls );

    // What a failure needs to tell a real layout fault from a dialog measured smaller than it would be shown: the
    // sizes of the dialog and the page, the rendering row's sizer, and the scale (#631)
    wxString evidence = wxString::Format( wxS( "; dialog %dx%d client %dx%d minimum %dx%d, page %dx%d minimum %dx%d "
                                               "best %dx%d, DPI scale %.3f, content scale %.3f" ),
                                          dialog->GetSize().x, dialog->GetSize().y, dialog->GetClientSize().x,
                                          dialog->GetClientSize().y, dialog->GetMinSize().x, dialog->GetMinSize().y,
                                          page->GetSize().x, page->GetSize().y, page->GetMinSize().x,
                                          page->GetMinSize().y, page->GetBestSize().x, page->GetBestSize().y,
                                          dialog->GetDPIScaleFactor(), dialog->GetContentScaleFactor() );

    // A dialog's minimum is held inside the display it is on, so a small screen can make it shorter than its page
    const int displayIndex = wxDisplay::GetFromWindow( dialog );

    if( aDisplaySize )
    {
        const wxSize forced = dialog->FromDIP( *aDisplaySize );
        evidence << wxString::Format( wxS( ", display client area forced to %dx%d" ), forced.x, forced.y );
    }
    else if( displayIndex != wxNOT_FOUND )
    {
        const wxRect displayArea = wxDisplay( static_cast<unsigned int>( displayIndex ) ).GetClientArea();
        evidence << wxString::Format( wxS( ", display %d client area %d,%d %dx%d" ), displayIndex, displayArea.x,
                                      displayArea.y, displayArea.width, displayArea.height );
    }
    else
    {
        evidence << wxS( ", on no display" );
    }

    if( wxSizer* pageSizer = page->GetSizer() )
    {
        const wxSize pageSizerMinimum = pageSizer->GetMinSize();
        evidence << wxString::Format( wxS( ", page sizer minimum %dx%d" ), pageSizerMinimum.x, pageSizerMinimum.y );
    }

    for( wxWindow* control : controls )
    {
        wxChoice* choice = dynamic_cast<wxChoice*>( control );

        // The canvas type's choice, alone in the rendering row's sizer
        if( !choice || choice->FindString( _( "Accelerated Graphics" ) ) == wxNOT_FOUND )
            continue;

        if( wxSizer* rendering = choice->GetContainingSizer() )
        {
            const wxPoint position = rendering->GetPosition();
            const wxSize  size = rendering->GetSize();
            const wxSize  minimum = rendering->GetMinSize();

            evidence << wxString::Format( wxS( ", rendering sizer at %d,%d %dx%d minimum %dx%d" ), position.x,
                                          position.y, size.x, size.y, minimum.x, minimum.y );
        }
    }

    // The book's page, which holds the Common panel and scrolls it when the dialog is shorter than it
    wxScrolledWindow* scrolledPage = dynamic_cast<wxScrolledWindow*>( book->GetPage( 0 ) );
    BOOST_REQUIRE( scrolledPage );

    int scrollUnitX = 0;
    int scrollUnitY = 0;
    scrolledPage->GetScrollPixelsPerUnit( &scrollUnitX, &scrollUnitY );

    evidence << wxString::Format(
            wxS( ", scrolled page client %dx%d virtual %dx%d scroll unit %dx%d, scroll bars %s %s" ),
            scrolledPage->GetClientSize().x, scrolledPage->GetClientSize().y, scrolledPage->GetVirtualSize().x,
            scrolledPage->GetVirtualSize().y, scrollUnitX, scrollUnitY,
            scrolledPage->HasScrollbar( wxHORIZONTAL ) ? wxS( "horizontal" ) : wxS( "-" ),
            scrolledPage->HasScrollbar( wxVERTICAL ) ? wxS( "vertical" ) : wxS( "-" ) );

    BOOST_TEST_MESSAGE( "layout" << evidence );

    // The page holds the panel at its full height, and scrolls where the dialog leaves it less (#243)
    if( wxSizer* pageSizer = page->GetSizer() )
    {
        const int needed = pageSizer->GetMinSize().y;

        BOOST_CHECK_MESSAGE( scrolledPage->GetVirtualSize().y >= needed,
                             "the scrolled page holds " << scrolledPage->GetVirtualSize().y << " and the panel needs "
                                                        << needed << evidence );

        if( aIsScrollExpected || scrolledPage->GetClientSize().y < needed )
        {
            BOOST_CHECK_MESSAGE( scrollUnitY > 0 && scrolledPage->HasScrollbar( wxVERTICAL ),
                                 "the page is shorter than the panel and does not scroll" << evidence );
        }

        // The same sideways: the panel keeps its full width, and the page scrolls where the dialog is held narrower
        // than that, as on a display too narrow for pop-ups that draw their widest items whole (#632). Where the page
        // is wide enough, it shows no sideways scroll bar.
        const int neededWidth = pageSizer->GetMinSize().x;

        BOOST_CHECK_MESSAGE( page->GetSize().x >= neededWidth,
                             "the panel is " << page->GetSize().x << " wide and needs " << neededWidth << evidence );

        if( scrolledPage->GetClientSize().x < neededWidth )
        {
            BOOST_CHECK_MESSAGE( scrollUnitX > 0 && scrolledPage->HasScrollbar( wxHORIZONTAL ),
                                 "the page is narrower than the panel and does not scroll sideways" << evidence );
        }
        else
        {
            BOOST_CHECK_MESSAGE( !scrolledPage->HasScrollbar( wxHORIZONTAL ),
                                 "the page is wide enough and still scrolls sideways" << evidence );
        }
    }

    // The page gets the height its sizer needs: a page measured short squeezes its rows onto each other (#243)
    if( wxSizer* pageSizer = page->GetSizer() )
    {
        BOOST_CHECK_MESSAGE( page->GetSize().y >= pageSizer->GetMinSize().y,
                             "the page is " << page->GetSize().y << " high and its sizer needs "
                                            << pageSizer->GetMinSize().y << evidence );
    }


    for( size_t ii = 0; ii < controls.size(); ++ii )
    {
        const wxRect rect = rectWithin( page, controls[ii] );

        for( size_t jj = ii + 1; jj < controls.size(); ++jj )
        {
            BOOST_CHECK_MESSAGE( !rect.Intersects( rectWithin( page, controls[jj] ) ),
                                 describe( controls[ii] ) << " overlaps " << describe( controls[jj] ) << evidence );
        }

        // A pop-up smaller than its best size cuts off its text or is squashed
        if( wxChoice* choice = dynamic_cast<wxChoice*>( controls[ii] ) )
        {
            const wxSize best = choice->GetBestSize();

            BOOST_TEST_MESSAGE( describe( choice ) << ", best " << best.x << "x" << best.y );

            BOOST_CHECK_MESSAGE( choice->GetSize().x >= best.x && choice->GetSize().y >= best.y,
                                 describe( choice )
                                         << " is smaller than its best size " << best.x << "x" << best.y << evidence );

            // wx's best width can be narrower than the platform draws the widest item in (#632)
            const int fittingWidth = KIPLATFORM::UI::GetChoiceFittingWidth( choice );

            BOOST_CHECK_MESSAGE( choice->GetSize().x >= fittingWidth,
                                 describe( choice )
                                         << " cuts its widest item short: it needs " << fittingWidth << evidence );
        }
    }

    if( aIsEveryPageWideEnough )
    {
        for( size_t ii = 0; ii < book->GetPageCount(); ++ii )
        {
            book->ChangeSelection( ii );
            book->GetPage( ii )->Layout();

            if( wxScrolledWindow* scrolled = dynamic_cast<wxScrolledWindow*>( book->GetPage( ii ) ) )
            {
                scrolled->FitInside();

                BOOST_CHECK_MESSAGE( !scrolled->HasScrollbar( wxHORIZONTAL ),
                                     "page " << ii << " \"" << book->GetPageText( ii ) << "\" scrolls sideways: client "
                                             << scrolled->GetClientSize().x << ", virtual "
                                             << scrolled->GetVirtualSize().x << evidence );
            }
        }
    }

    dialog->Hide();
    dialog->Destroy();

    MOCK_RESET( program.GetTextEditor );
    MOCK_RESET( program.UseSystemPdfBrowser );
    MOCK_RESET( program.GetPdfBrowserName );
}
} // namespace


// Each case has an application object, which a window needs and the test program does not have
BOOST_FIXTURE_TEST_SUITE( PanelCommonSettingsLayout, KI_TEST::WINDOW_APP_FIXTURE )


BOOST_AUTO_TEST_CASE( OpenedFromTheProjectManagerEveryControlHasItsRoom )
{
    if( !KI_TEST::CanDoDisplayTests() )
        return;

    checkCommonPageLayout( false );
}


BOOST_AUTO_TEST_CASE( OpenedFromAnEditorEveryControlHasItsRoom )
{
    if( !KI_TEST::CanDoDisplayTests() )
        return;

    checkCommonPageLayout( true );
}


BOOST_AUTO_TEST_CASE( OnA768HighDisplayEveryControlHasItsRoom )
{
    if( !KI_TEST::CanDoDisplayTests() )
        return;

    // The dialog is held 80 short of the display: shorter than the page where the interface font is large
    checkCommonPageLayout( true, wxSize( 1024, 768 ) );
}


BOOST_AUTO_TEST_CASE( OnA600HighDisplayThePageScrolls )
{
    if( !KI_TEST::CanDoDisplayTests() )
        return;

    checkCommonPageLayout( true, wxSize( 1024, 600 ), true );
}


BOOST_AUTO_TEST_CASE( OnA1080HighDisplayNoPageScrollsSideways )
{
    if( !KI_TEST::CanDoDisplayTests() )
        return;

    // Wide enough for every page, with the pop-ups at the width their widest items need: sideways scrolling is only
    // for a display too narrow for that (#632)
    checkCommonPageLayout( true, wxSize( 1920, 1080 ), false, true );
}


BOOST_AUTO_TEST_CASE( ChoicesAreFittedToTheirWidestItem )
{
    if( !KI_TEST::CanDoDisplayTests() )
        return;

    // Heap-allocated and released with Destroy(), as above
    wxDialog* dialog = new wxDialog( nullptr, wxID_ANY, wxS( "Choices" ) );

#ifdef KICAD_HOUSE_FONTS
    KIPLATFORM::UI::RegisterPrivateFonts( PATHS::GetBundledFontsPath() );
    KIPLATFORM::UI::SetInterfaceFontFamily( "Noto Serif" );
    KIPLATFORM::UI::ApplyInterfaceFont( dialog );
#endif

    const wxString items[] = { wxS( "No Antialiasing" ), wxS( "Fast Antialiasing" ),
                               wxS( "High Quality Antialiasing" ) };
    wxPanel*       panel = new wxPanel( dialog );
    wxChoice*      fitted = new wxChoice( panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, 3, items );
    wxChoice*      narrow = new wxChoice( panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, 3, items );

    fitted->SetSelection( 0 );
    narrow->SetSelection( 0 );
    narrow->SetMinSize( wxSize( narrow->GetBestSize().x / 2, -1 ) );

    const int  narrowWidth = narrow->GetMinSize().x;
    const bool isChanged = KIPLATFORM::UI::FitChoicesToLabels( dialog );

    BOOST_TEST_MESSAGE( "wx best " << fitted->GetBestSize().x << ", fitting "
                                   << KIPLATFORM::UI::GetChoiceFittingWidth( fitted ) << ", fitted minimum "
                                   << fitted->GetMinSize().x << ", changed " << isChanged );

    // Whatever wx's best width, the choice now asks for at least the width its widest item is drawn whole in
    BOOST_CHECK_GE( fitted->GetEffectiveMinSize().x, KIPLATFORM::UI::GetChoiceFittingWidth( fitted ) );

    // A choice made narrower than its best size keeps the width it was given
    BOOST_CHECK_EQUAL( narrow->GetMinSize().x, narrowWidth );

    // A second fit finds nothing more to do
    BOOST_CHECK( !KIPLATFORM::UI::FitChoicesToLabels( dialog ) );

    dialog->Destroy();
}


BOOST_AUTO_TEST_SUITE_END()
