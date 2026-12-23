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
 * What each kind of control does with the keys and the focus (#917): the one table (KIUI::TraitsOf), the kind of a real
 * control of each class (KIUI::ControlKindOf), and the answers of the tests that read them. They are pinned as the
 * separate tests gave them, disagreements included: the key router's later steps change those on purpose.
 */

#include <string>
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <key_router.h>
#include <widgets/row_choice_control.h>
#include <widgets/ui_common.h>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/dataview.h>
#include <wx/frame.h>
#include <wx/grid.h>
#include <wx/listbox.h>
#include <wx/listctrl.h>
#include <wx/panel.h>
#include <wx/propgrid/props.h>
#include <wx/propgrid/propgrid.h>
#include <wx/radiobut.h>
#include <wx/slider.h>
#include <wx/spinctrl.h>
#include <wx/srchctrl.h>
#include <wx/stc/stc.h>
#include <wx/textctrl.h>
#include <wx/treectrl.h>

using KIUI::CONTROL_KIND;

namespace
{
/// A window can be made: not under GTK, which the test program starts wx without (it skips there)
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}


/// A hidden frame for a test's controls
struct CONTROLS_FIXTURE : public KI_TEST::WINDOW_APP_FIXTURE
{
    CONTROLS_FIXTURE() :
            m_frame( new wxFrame( nullptr, wxID_ANY, wxS( "ControlKeys" ) ) )
    {
    }

    ~CONTROLS_FIXTURE() { m_frame->Destroy(); }

    wxFrame* m_frame;
};


/// What the tests of the focused control answer for one window.
struct ANSWERS
{
    std::string   name;
    wxWindow*     window;
    CONTROL_KIND  kind;
    bool          isInputControl; ///< IsInputControlFocused(): the canvas leaves it the focus, the dispatcher its keys
    bool          isTextInput;    ///< IsTextInputFocused()
    bool          isKeyConsumer;  ///< IsKeyConsumerFocused(): a panel leaves it the letters and the Ctrl chords
    CONTROL_KEEPS keeps;          ///< KEY_ROUTER::KeysKeptBy()
};


void check( const std::vector<ANSWERS>& aRows )
{
    for( const ANSWERS& row : aRows )
    {
        BOOST_TEST_CONTEXT( row.name )
        {
            BOOST_CHECK( KIUI::ControlKindOf( row.window ) == row.kind );
            BOOST_CHECK_EQUAL( KIUI::IsInputControlFocused( row.window ), row.isInputControl );
            BOOST_CHECK_EQUAL( KIUI::IsTextInputFocused( row.window ), row.isTextInput );
            BOOST_CHECK_EQUAL( KIUI::IsKeyConsumerFocused( row.window ), row.isKeyConsumer );
            BOOST_CHECK( KEY_ROUTER::KeysKeptBy( row.window ) == row.keeps );
        }
    }
}
} // namespace


BOOST_AUTO_TEST_SUITE( ControlKeys )


BOOST_AUTO_TEST_CASE( EachKindOfControlHasItsRow )
{
    struct ROW
    {
        CONTROL_KIND kind;
        bool         isInputControl;
        bool         doesTakeText;
        bool         doesKeepKeysInside;
        bool         doesPassLettersAndChords;
    };

    const std::vector<ROW> rows = {
        { CONTROL_KIND::OTHER, false, false, false, false },
        { CONTROL_KIND::TEXT_BOX, true, true, false, false },
        { CONTROL_KIND::COMBO_BOX, true, true, true, false },
        { CONTROL_KIND::SPIN_BOX, true, true, false, false },
        { CONTROL_KIND::CHECK_BOX, true, false, false, true },
        { CONTROL_KIND::RADIO_BUTTON, true, false, false, true },
        { CONTROL_KIND::CHOICE, true, false, true, false },
        { CONTROL_KIND::LIST_BOX, true, false, true, false },
        { CONTROL_KIND::SLIDER, true, false, true, false },
        { CONTROL_KIND::KEYED_INPUT, true, false, false, false },
        { CONTROL_KIND::DATA_VIEW, false, false, true, false },
        { CONTROL_KIND::LIST_CONTROL, false, false, true, false },
        { CONTROL_KIND::TREE, false, false, true, false },
        { CONTROL_KIND::GRID, false, false, true, false },
        { CONTROL_KIND::PROPERTY_GRID, false, false, true, false },
    };

    BOOST_CHECK_EQUAL( rows.size(), static_cast<size_t>( CONTROL_KIND::PROPERTY_GRID ) + 1 );

    for( const ROW& row : rows )
    {
        BOOST_TEST_CONTEXT( "kind " << static_cast<int>( row.kind ) )
        {
            const KIUI::CONTROL_TRAITS traits = KIUI::TraitsOf( row.kind );

            BOOST_CHECK_EQUAL( traits.isInputControl, row.isInputControl );
            BOOST_CHECK_EQUAL( traits.doesTakeText, row.doesTakeText );
            BOOST_CHECK_EQUAL( traits.doesKeepKeysInside, row.doesKeepKeysInside );
            BOOST_CHECK_EQUAL( traits.doesPassLettersAndChords, row.doesPassLettersAndChords );
        }
    }
}


BOOST_AUTO_TEST_CASE( NoWindowIsNoControl )
{
    BOOST_CHECK( KIUI::ControlKindOf( nullptr ) == CONTROL_KIND::OTHER );
    BOOST_CHECK( KEY_ROUTER::KeysKeptBy( nullptr ) == CONTROL_KEEPS::NO_KEYS );
}


BOOST_FIXTURE_TEST_CASE( EachControlIsOfItsKind, CONTROLS_FIXTURE,
                         *boost::unit_test::precondition( canRunDisplayTests ) )
{
    wxPanel*    panel = new wxPanel( m_frame );
    wxTextCtrl* readOnlyText =
            new wxTextCtrl( panel, wxID_ANY, wxS( "text" ), wxDefaultPosition, wxDefaultSize, wxTE_READONLY );

    wxArrayString choices;
    choices.Add( wxS( "Solid" ) );
    choices.Add( wxS( "Hatched" ) );

    ROW_CHOICE_CONTROL* rowChoice =
            new ROW_CHOICE_CONTROL( panel, ROW_CHOICE_CONTROL::STYLE::SEGMENTED, wxS( "Fill Style" ), choices );

    // A row with a text box and a button. The grid asks whether the focus is its text box or its button, and with
    // neither made, no focus at all (as in this test) would count as that.
    wxPropertyGrid* propertyGrid = new wxPropertyGrid( panel, wxID_ANY );
    propertyGrid->SelectProperty( propertyGrid->Append( new wxLongStringProperty( wxS( "Notes" ) ) ) );
    BOOST_REQUIRE( !propertyGrid->IsEditorFocused() );

    using KIND = CONTROL_KIND;
    using KEEPS = CONTROL_KEEPS;

    check( {
            { "panel", panel, KIND::OTHER, false, false, false, KEEPS::NO_KEYS },
            { "button", new wxButton( panel, wxID_ANY, wxS( "B" ) ), KIND::OTHER, false, false, false, KEEPS::NO_KEYS },
            { "text box", new wxTextCtrl( panel, wxID_ANY ), KIND::TEXT_BOX, true, true, true, KEEPS::TYPED_TEXT },
            { "read-only text", readOnlyText, KIND::TEXT_BOX, true, true, true, KEEPS::TEXT_TO_READ },
            { "search", new wxSearchCtrl( panel, wxID_ANY ), KIND::TEXT_BOX, true, true, true, KEEPS::TYPED_TEXT },
            { "code", new wxStyledTextCtrl( panel ), KIND::TEXT_BOX, true, true, true, KEEPS::TYPED_TEXT },
            { "combo", new wxComboBox( panel, wxID_ANY ), KIND::COMBO_BOX, true, true, true, KEEPS::TYPED_TEXT },
            { "spin", new wxSpinCtrl( panel ), KIND::SPIN_BOX, true, true, true, KEEPS::TYPED_TEXT },
            { "spin, real", new wxSpinCtrlDouble( panel ), KIND::SPIN_BOX, true, true, true, KEEPS::TYPED_TEXT },
            { "check box", new wxCheckBox( panel, wxID_ANY, wxS( "C" ) ), KIND::CHECK_BOX, true, false, false,
              KEEPS::NO_KEYS },
            { "radio button", new wxRadioButton( panel, wxID_ANY, wxS( "R" ) ), KIND::RADIO_BUTTON, true, false, false,
              KEEPS::NO_KEYS },
            { "choice", new wxChoice( panel, wxID_ANY ), KIND::CHOICE, true, false, true, KEEPS::NAVIGATION },
            { "list box", new wxListBox( panel, wxID_ANY ), KIND::LIST_BOX, true, false, true, KEEPS::NAVIGATION },
            { "slider", new wxSlider( panel, wxID_ANY, 0, 0, 9 ), KIND::SLIDER, true, false, true, KEEPS::NAVIGATION },

            // The panels' test does not know the row choice, and the dispatcher leaves it its keys all the same
            { "row choice", rowChoice, KIND::KEYED_INPUT, true, false, false, KEEPS::NAVIGATION },

            // These keep their keys in a panel, but neither the focus against the canvas nor the dispatcher's keys
            { "list control", new wxListCtrl( panel, wxID_ANY ), KIND::LIST_CONTROL, false, false, true,
              KEEPS::LIST_KEYS },
            { "tree", new wxTreeCtrl( panel, wxID_ANY ), KIND::TREE, false, false, true, KEEPS::LIST_KEYS },
            { "grid", new wxGrid( panel, wxID_ANY ), KIND::GRID, false, false, true, KEEPS::LIST_KEYS },
            { "data view", new wxDataViewCtrl( panel, wxID_ANY ), KIND::DATA_VIEW, false, false, true,
              KEEPS::NAVIGATION },
            { "property grid", propertyGrid, KIND::PROPERTY_GRID, false, false, true, KEEPS::PROPERTY_GRID_KEYS },
    } );
}


BOOST_FIXTURE_TEST_CASE( AWindowInsideAControlIsJudgedByBoth, CONTROLS_FIXTURE,
                         *boost::unit_test::precondition( canRunDisplayTests ) )
{
    wxGrid*         grid = new wxGrid( m_frame, wxID_ANY );
    wxDataViewCtrl* dataView = new wxDataViewCtrl( m_frame, wxID_ANY );
    wxPropertyGrid* propertyGrid = new wxPropertyGrid( m_frame, wxID_ANY );

    using KIND = CONTROL_KIND;
    using KEEPS = CONTROL_KEEPS;

    check( {
            { "a grid's own window", grid->GetGridWindow(), KIND::OTHER, false, false, true, KEEPS::LIST_KEYS },
            { "a grid's text editor", new wxTextCtrl( grid, wxID_ANY ), KIND::TEXT_BOX, true, true, true,
              KEEPS::TYPED_TEXT },

            // Alone it passes the letters on; in a grid they are the grid's
            { "a grid's check box", new wxCheckBox( grid, wxID_ANY, wxS( "C" ) ), KIND::CHECK_BOX, true, false, true,
              KEEPS::LIST_KEYS },

            // A letter chooses one of its entries, so it is not passed on where a list's is
            { "a grid's choice", new wxChoice( grid, wxID_ANY ), KIND::CHOICE, true, false, true, KEEPS::NAVIGATION },

            // As the main window of a data view that wxWidgets draws
            { "a window in a data view", new wxWindow( dataView, wxID_ANY ), KIND::OTHER, true, false, true,
              KEEPS::NAVIGATION },
            { "a property grid's button", new wxButton( propertyGrid, wxID_ANY, wxS( "B" ) ), KIND::OTHER, false, false,
              true, KEEPS::NAVIGATION },
    } );
}


BOOST_FIXTURE_TEST_CASE( AControlNamedToLoseTheFocusIsNoInputControl, CONTROLS_FIXTURE,
                         *boost::unit_test::precondition( canRunDisplayTests ) )
{
    wxListBox* listBox = new wxListBox( m_frame, wxID_ANY );
    listBox->SetName( KIUI::s_FocusStealableInputName );

    // The name is about the focus only: the kind and the keys are a list box's
    check( { { "list box", listBox, CONTROL_KIND::LIST_BOX, false, false, true, CONTROL_KEEPS::NAVIGATION } } );
}


BOOST_AUTO_TEST_SUITE_END()
