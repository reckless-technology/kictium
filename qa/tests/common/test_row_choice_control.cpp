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

#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <widgets/row_choice_control.h>
#include <widgets/ui_common.h>

#include <wx/frame.h>

// The row choices of the Properties panel (#760): the segmented control and the drop-down across a row. Their colors
// read by luminance on every theme, the keys step the choice, and a change sends one event.

using KIGFX::COLOR4D;

namespace
{
/// A color as the screen gets it: each channel rounded to 8 bits
COLOR4D drawn( const COLOR4D& aColor )
{
    return COLOR4D( aColor.ToColour() );
}


COLOR4D hex( const char* aHex )
{
    return COLOR4D( wxColour( aHex ) );
}


/// A window can be made: not under GTK, which the test program starts wx without (it skips there)
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}
} // namespace


BOOST_AUTO_TEST_SUITE( RowChoiceControl )


BOOST_AUTO_TEST_CASE( TheChosenSegmentAndEveryNameReadByLuminanceOnEachTheme )
{
    struct THEME
    {
        const char* name;
        COLOR4D     background;
        COLOR4D     highlight;
        COLOR4D     text;
    };

    // The house accent on its light and dark panels, the platforms' own highlights, and the worst case: a highlight
    // the same as the background
    const std::vector<THEME> themes = {
        { "house accent, light", hex( "#ffffff" ), hex( "#e0a038" ), hex( "#000000" ) },
        { "house accent, dark panel", hex( "#1b1a1d" ), hex( "#e0a038" ), hex( "#e8dcc8" ) },
        { "macOS blue, light", hex( "#ffffff" ), hex( "#0064e1" ), hex( "#000000" ) },
        { "macOS blue, dark", hex( "#1e1e1e" ), hex( "#0059d1" ), hex( "#ffffff" ) },
        { "GTK Adwaita, light", hex( "#ffffff" ), hex( "#3584e4" ), hex( "#000000" ) },
        { "GTK Adwaita, dark", hex( "#242424" ), hex( "#15539e" ), hex( "#ffffff" ) },
        { "Windows, light", hex( "#ffffff" ), hex( "#0078d7" ), hex( "#000000" ) },
        { "highlight as the background", hex( "#808080" ), hex( "#808080" ), hex( "#000000" ) },
    };

    for( const THEME& theme : themes )
    {
        ROW_CHOICE_COLORS colors = RowChoiceColors( theme.background, theme.highlight, theme.text );

        double shape = COLOR4D::ContrastRatio( drawn( colors.chosenFill ), drawn( colors.background ) );
        double border = COLOR4D::ContrastRatio( drawn( colors.border ), drawn( colors.background ) );
        double chosenText = COLOR4D::ContrastRatio( drawn( colors.chosenText ), drawn( colors.chosenFill ) );
        double text = COLOR4D::ContrastRatio( drawn( colors.text ), drawn( colors.background ) );

        BOOST_TEST_MESSAGE( theme.name << ": chosen against unchosen " << shape << ":1, chosen name " << chosenText
                                       << ":1, unchosen name " << text << ":1, fill " << colors.chosenFill.ToHexString()
                                       << ", chosen name " << colors.chosenText.ToHexString() );

        BOOST_CHECK_MESSAGE( shape >= ROW_CHOICE_COLORS::SHAPE_CONTRAST, theme.name );
        BOOST_CHECK_MESSAGE( border >= ROW_CHOICE_COLORS::SHAPE_CONTRAST, theme.name );
        BOOST_CHECK_MESSAGE( chosenText >= ROW_CHOICE_COLORS::TEXT_CONTRAST, theme.name );
        BOOST_CHECK_MESSAGE( text >= ROW_CHOICE_COLORS::TEXT_CONTRAST, theme.name );
    }

    // A highlight that already stands out is the fill as it is, as a checked toolbar button's
    ROW_CHOICE_COLORS dark = RowChoiceColors( hex( "#1b1a1d" ), hex( "#e0a038" ), hex( "#e8dcc8" ) );
    BOOST_CHECK_EQUAL( dark.chosenFill.ToHexString(), hex( "#e0a038" ).ToHexString() );
}


BOOST_AUTO_TEST_CASE( TheKeysStepTheChoice )
{
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 1, 3, WXK_RIGHT ), 2 );
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 2, 3, WXK_RIGHT ), 2 ); // no wrap
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 1, 3, WXK_LEFT ), 0 );
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 1, 3, WXK_UP ), 1 ); // Up and Down leave the row instead
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 1, 3, WXK_DOWN ), 1 );
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 0, 3, WXK_LEFT ), 0 );
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 1, 4, WXK_HOME ), 0 );
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 1, 4, WXK_END ), 3 );
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 2, 3, WXK_SPACE ), 0 ); // Space goes round
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 1, 3, WXK_SPACE ), 2 );
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 1, 3, 'A' ), 1 );
    BOOST_CHECK_EQUAL( RowChoiceAfterKey( 0, 0, WXK_RIGHT ), 0 );
}


BOOST_AUTO_TEST_CASE( ShortFormsShowInEverySegmentOnceOneFullNameDoesNotFitItsOwn )
{
    const int padding = 6;

    // Each name fits with its padding, the widest exactly
    BOOST_CHECK( !RowChoiceShowsShortForms( { 60, 88, 40 }, { 100, 100, 100 }, padding ) );

    // One a pixel too wide: every segment goes short, not just that one
    BOOST_CHECK( RowChoiceShowsShortForms( { 60, 89, 40 }, { 100, 100, 100 }, padding ) );

    // Each name against its own segment, not the narrowest
    BOOST_CHECK( !RowChoiceShowsShortForms( { 40, 88 }, { 52, 100 }, padding ) );
    BOOST_CHECK( RowChoiceShowsShortForms( { 41, 88 }, { 52, 100 }, padding ) );

    // No segments to measure, as before the control is laid out: short
    BOOST_CHECK( RowChoiceShowsShortForms( { 40 }, {}, padding ) );
    BOOST_CHECK( !RowChoiceShowsShortForms( {}, {}, padding ) );
}


BOOST_FIXTURE_TEST_CASE( ArrowsAndClicksChangeTheSegmentAndItsName, KI_TEST::WINDOW_APP_FIXTURE,
                         *boost::unit_test::precondition( canRunDisplayTests ) )
{
    // Never shown: the control is made, sized and sent its events
    wxFrame* frame = new wxFrame( nullptr, wxID_ANY, wxS( "RowChoiceControl" ) );

    wxArrayString choices;
    choices.Add( wxS( "Solid" ) );
    choices.Add( wxS( "Hatched" ) );
    choices.Add( wxS( "None" ) );

    ROW_CHOICE_CONTROL* control =
            new ROW_CHOICE_CONTROL( frame, ROW_CHOICE_CONTROL::STYLE::SEGMENTED, wxS( "Fill Style" ), choices );
    control->SetSize( 0, 0, 300, 24 );

    std::vector<int>  sent;
    std::vector<bool> left; ///< each Up (false) and Down (true) handed back to the grid
    control->SetLeaveHandler(
            [&left]( bool aIsDown )
            {
                left.push_back( aIsDown );
            } );

    control->Bind( wxEVT_CHOICE,
                   [&sent]( wxCommandEvent& aEvent )
                   {
                       sent.push_back( aEvent.GetInt() );
                   } );

    BOOST_CHECK_EQUAL( control->GetSelection(), 0 );
    BOOST_CHECK_EQUAL( control->GetLabel(), wxString( wxS( "Fill Style: Solid" ) ) );

    auto press = [&]( int aKeyCode )
    {
        wxKeyEvent key( wxEVT_KEY_DOWN );
        key.m_keyCode = aKeyCode;
        key.SetEventObject( control );
        control->ProcessWindowEvent( key );
    };

    press( WXK_RIGHT );
    BOOST_CHECK_EQUAL( control->GetSelection(), 1 );
    BOOST_CHECK_EQUAL( control->GetLabel(), wxString( wxS( "Fill Style: Hatched" ) ) );

    press( WXK_RIGHT );
    press( WXK_RIGHT ); // at the end: no change, no event
    BOOST_CHECK_EQUAL( control->GetSelection(), 2 );

    press( WXK_LEFT );
    BOOST_CHECK_EQUAL( control->GetSelection(), 1 );

    // Up and Down leave the row, the choice as it was
    press( WXK_DOWN );
    press( WXK_UP );
    BOOST_CHECK_EQUAL( control->GetSelection(), 1 );
    BOOST_REQUIRE_EQUAL( left.size(), 2U );
    BOOST_CHECK( left[0] );
    BOOST_CHECK( !left[1] );

    // Each segment a third of the width
    BOOST_CHECK_EQUAL( control->ChoiceAt( wxPoint( 10, 12 ) ), 0 );
    BOOST_CHECK_EQUAL( control->ChoiceAt( wxPoint( 150, 12 ) ), 1 );
    BOOST_CHECK_EQUAL( control->ChoiceAt( wxPoint( 290, 12 ) ), 2 );
    BOOST_CHECK_EQUAL( control->ChoiceAt( wxPoint( 150, 30 ) ), -1 );

    wxMouseEvent click( wxEVT_LEFT_DOWN );
    click.m_x = 290;
    click.m_y = 12;
    click.SetEventObject( control );
    control->ProcessWindowEvent( click );
    BOOST_CHECK_EQUAL( control->GetSelection(), 2 );

    // Setting the choice from the setting sends nothing
    control->SetSelection( 0 );
    BOOST_CHECK_EQUAL( control->GetLabel(), wxString( wxS( "Fill Style: Solid" ) ) );

    const std::vector<int> expected = { 1, 2, 1, 2 };
    BOOST_CHECK_EQUAL_COLLECTIONS( sent.begin(), sent.end(), expected.begin(), expected.end() );

    // A drawn control that keeps the keys while it has the focus, as a choice does, so the canvas does not take them
    BOOST_CHECK( KIUI::IsInputControlFocused( control ) );

    frame->Destroy();
}


BOOST_FIXTURE_TEST_CASE( ANarrowRowShowsTheShortFormsAndAWideOneTheNames, KI_TEST::WINDOW_APP_FIXTURE,
                         *boost::unit_test::precondition( canRunDisplayTests ) )
{
    wxFrame* frame = new wxFrame( nullptr, wxID_ANY, wxS( "RowChoiceControl" ) );

    wxArrayString names;
    wxArrayString shortNames;

    for( const char* name : { "90 Degree", "45 Degree", "Horizontal", "Vertical" } )
        names.Add( wxString::FromUTF8( name ) );

    for( const char* name : { "90°", "45°", "Horiz.", "Vert." } )
        shortNames.Add( wxString::FromUTF8( name ) );

    ROW_CHOICE_CONTROL* control =
            new ROW_CHOICE_CONTROL( frame, ROW_CHOICE_CONTROL::STYLE::SEGMENTED, wxS( "Hatch Mode" ), names );

    // Too narrow for the names: the short forms, while the label keeps the full name for a screen reader
    control->SetShortChoices( shortNames );
    control->SetSize( 0, 0, 4 * ( control->GetTextExtent( wxS( "Horizontal" ) ).x / 2 ), 24 );
    BOOST_CHECK( control->IsShowingShortChoices() );
    BOOST_CHECK_EQUAL( control->ShownChoice( 2 ), wxString( wxS( "Horiz." ) ) );
    BOOST_CHECK_EQUAL( control->ShownChoice( 3 ), wxString( wxS( "Vert." ) ) );
    BOOST_CHECK_EQUAL( control->GetLabel(), wxString( wxS( "Hatch Mode: 90 Degree" ) ) );

    // Wide enough for every name with room to spare: the names
    control->SetSize( 0, 0, 4 * ( 2 * control->GetTextExtent( wxS( "Horizontal" ) ).x ), 24 );
    BOOST_CHECK( !control->IsShowingShortChoices() );
    BOOST_CHECK_EQUAL( control->ShownChoice( 2 ), wxString( wxS( "Horizontal" ) ) );

    // Short forms of another count than the choices are not taken
    wxArrayString tooFew;
    tooFew.Add( wxS( "90" ) );
    control->SetShortChoices( tooFew );
    control->SetSize( 0, 0, 40, 24 );
    BOOST_CHECK( !control->IsShowingShortChoices() );
    BOOST_CHECK_EQUAL( control->ShownChoice( 2 ), wxString( wxS( "Horizontal" ) ) );

    frame->Destroy();
}


BOOST_AUTO_TEST_SUITE_END()
