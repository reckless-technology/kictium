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
 * The Properties panel's document mode, taken out of the panel as DOCUMENT_ROWS_VIEW (#920). HasSameShape() decides
 * whether the grid is rebuilt or only given new values, and needs no window: it is tested on every platform. The view's
 * own work on a grid is tested on a frame that is never shown, under the window test's application; those cases skip
 * under GTK, which the test program starts without a display, so they run on macOS and Windows only.
 */

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <base_units.h>
#include <eda_base_frame.h>
#include <frame_type.h>
#include <widgets/document_properties.h>
#include <widgets/document_rows_view.h>
#include <widgets/row_choice_control.h>

#include <wx/arrstr.h>
#include <wx/propgrid/propgrid.h>
#include <wx/sizer.h>


namespace
{
wxArrayString choicesOf( std::initializer_list<const wchar_t*> aNames )
{
    wxArrayString choices;

    for( const wchar_t* name : aNames )
        choices.Add( name );

    return choices;
}


/// A check box and a segmented choice across the whole row, reading and writing the given values
DOCUMENT_PROPERTIES testRows( bool* aSwitch, int* aChoice )
{
    DOCUMENT_PROPERTY toggle = DOCUMENT_PROPERTY::Bool(
            wxT( "Group" ), wxT( "test.switch" ), wxT( "Switch" ),
            [aSwitch]()
            {
                return *aSwitch;
            },
            [aSwitch]( bool aValue )
            {
                *aSwitch = aValue;
            } );

    DOCUMENT_PROPERTY mode = DOCUMENT_PROPERTY::Choice(
            wxT( "Group" ), wxT( "test.mode" ), wxT( "Mode" ), choicesOf( { L"One", L"Two", L"Three" } ),
            [aChoice]()
            {
                return *aChoice;
            },
            [aChoice]( int aValue )
            {
                *aChoice = aValue;
            } );
    mode.presentation = DOCUMENT_PROPERTY::PRESENTATION::SEGMENTED;

    return { toggle, mode };
}


/// A window can be made: not under GTK, which the test program starts wx without (it skips there)
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}


/// The least frame for the view: it has no canvas and is never shown
class ROWS_VIEW_TEST_FRAME : public EDA_BASE_FRAME
{
public:
    ROWS_VIEW_TEST_FRAME() :
            EDA_BASE_FRAME( nullptr, FRAME_PCB_EDITOR, wxT( "Document rows test" ), wxDefaultPosition,
                            wxSize( 400, 600 ), wxDEFAULT_FRAME_STYLE, wxT( "DocumentRowsTestFrame" ), nullptr,
                            unityScale )
    {
    }

    wxWindow* GetToolCanvas() const override { return nullptr; }
};


/// The window test's application comes first and goes last: its idle processing deletes the destroyed windows
struct ROWS_VIEW_FIXTURE : public KI_TEST::WINDOW_APP_FIXTURE
{
    ROWS_VIEW_FIXTURE() :
            m_frame( new ROWS_VIEW_TEST_FRAME() ),
            m_sizer( new wxBoxSizer( wxVERTICAL ) ),
            m_grid( new wxPropertyGrid( m_frame, wxID_ANY ) )
    {
        m_sizer->Add( m_grid, 1, wxEXPAND );
        m_frame->SetSizer( m_sizer );

        m_view = std::make_unique<DOCUMENT_ROWS_VIEW>(
                m_frame, m_sizer, m_grid, m_frame,
                [this]()
                {
                    m_refreshCount++;
                },
                [this]()
                {
                    m_frame->Layout();
                } );
    }

    ~ROWS_VIEW_FIXTURE()
    {
        // The view's table and its controls are the frame's children: the view goes first, then the frame, released
        // with Destroy() (deleting a top-level window here, with no event loop, crashes)
        m_view.reset();
        m_frame->Destroy();
    }

    ROWS_VIEW_TEST_FRAME*               m_frame;
    wxBoxSizer*                         m_sizer;
    wxPropertyGrid*                     m_grid;
    std::unique_ptr<DOCUMENT_ROWS_VIEW> m_view;
    int                                 m_refreshCount = 0;
    bool                                m_switch = false;
    int                                 m_choice = 1;
};
} // namespace


BOOST_AUTO_TEST_SUITE( DocumentRowsView )


BOOST_AUTO_TEST_CASE( TheSameRowsHaveTheSameShape )
{
    bool switchValue = false;
    int  choice = 0;

    BOOST_CHECK(
            DOCUMENT_ROWS_VIEW::HasSameShape( testRows( &switchValue, &choice ), testRows( &switchValue, &choice ) ) );
    BOOST_CHECK( DOCUMENT_ROWS_VIEW::HasSameShape( {}, {} ) );
}


BOOST_AUTO_TEST_CASE( AValueIsNotPartOfTheShape )
{
    // The values come from the closures; two sets reading different values are the same rows
    bool firstSwitch = false;
    bool secondSwitch = true;
    int  firstChoice = 0;
    int  secondChoice = 2;

    BOOST_CHECK( DOCUMENT_ROWS_VIEW::HasSameShape( testRows( &firstSwitch, &firstChoice ),
                                                   testRows( &secondSwitch, &secondChoice ) ) );
}


BOOST_AUTO_TEST_CASE( EveryPartOfARowsShapeCounts )
{
    bool switchValue = false;
    int  choice = 0;

    const DOCUMENT_PROPERTIES base = testRows( &switchValue, &choice );

    auto changed = [&]( const std::function<void( DOCUMENT_PROPERTY& )>& aChange )
    {
        DOCUMENT_PROPERTIES rows = base;
        aChange( rows[1] );
        return rows;
    };

    using KIND = DOCUMENT_PROPERTY::KIND;
    using PRESENTATION = DOCUMENT_PROPERTY::PRESENTATION;

    // clang-format off
    const std::vector<std::pair<const char*, DOCUMENT_PROPERTIES>> differences = {
        { "key",          changed( []( DOCUMENT_PROPERTY& aRow ) { aRow.key = wxT( "test.other" ); } ) },
        { "kind",         changed( []( DOCUMENT_PROPERTY& aRow ) { aRow.kind = KIND::TEXT; } ) },
        { "presentation", changed( []( DOCUMENT_PROPERTY& aRow ) { aRow.presentation = PRESENTATION::CELL; } ) },
        { "label",        changed( []( DOCUMENT_PROPERTY& aRow ) { aRow.label = wxT( "Other" ); } ) },
        { "choices",      changed( []( DOCUMENT_PROPERTY& aRow ) { aRow.choices.Add( wxT( "Four" ) ); } ) },
        { "short choices", changed( []( DOCUMENT_PROPERTY& aRow ) { aRow.shortChoices.Add( wxT( "1" ) ); } ) },
        { "read-only",    changed( []( DOCUMENT_PROPERTY& aRow ) { aRow.setIndex = nullptr; } ) },
    };
    // clang-format on

    for( const auto& [what, rows] : differences )
        BOOST_CHECK_MESSAGE( !DOCUMENT_ROWS_VIEW::HasSameShape( base, rows ),
                             "a different " << what << " counted the same" );

    DOCUMENT_PROPERTIES shorter = base;
    shorter.pop_back();
    BOOST_CHECK( !DOCUMENT_ROWS_VIEW::HasSameShape( base, shorter ) );

    DOCUMENT_PROPERTIES reordered = { base[1], base[0] };
    BOOST_CHECK( !DOCUMENT_ROWS_VIEW::HasSameShape( base, reordered ) );
}


BOOST_FIXTURE_TEST_CASE( AFullWidthRowGetsItsControlAndKeepsItOnAnUpdate, ROWS_VIEW_FIXTURE,
                         *boost::unit_test::precondition( canRunDisplayTests ) )
{
    BOOST_CHECK( !m_view->IsShown() );

    m_view->Build( testRows( &m_switch, &m_choice ) );

    BOOST_CHECK( m_view->IsShown() );
    BOOST_CHECK( m_grid->GetPropertyByName( wxT( "test.switch" ) ) );
    BOOST_REQUIRE( m_grid->GetPropertyByName( wxT( "test.mode" ) ) );

    // The full-width row's cell is empty, and its control covers it
    ROW_CHOICE_CONTROL* control = m_view->FindRowControl( wxT( "test.mode" ) );
    BOOST_REQUIRE( control );
    BOOST_CHECK_EQUAL( control->GetSelection(), 1 );
    BOOST_CHECK( m_grid->GetPropertyByName( wxT( "test.mode" ) )->GetValueAsString().IsEmpty() );
    BOOST_CHECK( !m_view->FindRowControl( wxT( "test.switch" ) ) );
    BOOST_CHECK( m_view->FindDocumentProperty( wxT( "test.switch" ) ) );

    // Same rows, a new value: the same control follows it, and no row was shown or hidden
    m_choice = 2;
    BOOST_CHECK( !m_view->Update( testRows( &m_switch, &m_choice ), true ) );
    BOOST_CHECK( m_view->FindRowControl( wxT( "test.mode" ) ) == control );
    BOOST_CHECK_EQUAL( control->GetSelection(), 2 );
}


BOOST_FIXTURE_TEST_CASE( LeavingForgetsTheRowsAndTheirControls, ROWS_VIEW_FIXTURE,
                         *boost::unit_test::precondition( canRunDisplayTests ) )
{
    m_view->Build( testRows( &m_switch, &m_choice ) );

    DOCUMENT_TABLE table;
    table.title = wxT( "Corners" );
    table.key = wxT( "test.table" );
    table.columns = { wxT( "X" ), wxT( "Y" ) };
    table.getRows = []()
    {
        return std::vector<std::vector<wxString>>{ { wxT( "1" ), wxT( "2" ) } };
    };

    m_view->ShowTable( table );
    BOOST_CHECK_EQUAL( m_view->Table().key, wxT( "test.table" ) );

    // What the panel does as a selection's rows replace the document's
    m_view->ClearRowControls();
    m_grid->Clear();
    m_view->HideTable();
    m_view->Leave();

    BOOST_CHECK( !m_view->IsShown() );
    BOOST_CHECK( m_view->Rows().empty() );
    BOOST_CHECK( !m_view->FindRowControl( wxT( "test.mode" ) ) );
    BOOST_CHECK( m_view->Table().IsEmpty() );
}

BOOST_AUTO_TEST_SUITE_END()
