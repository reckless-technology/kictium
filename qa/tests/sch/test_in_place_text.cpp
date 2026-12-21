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
 * @file test_in_place_text.cpp
 * Editing the text of schematic items in place (design note, #schematic; step 11 in
 * altium-style-history.md#schematic-history): which items are edited that way, what a commit and a cancel do to a
 * model, the action and its key, and the setting.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <list>
#include <memory>

#include <eeschema_settings.h>
#include <hotkeys_basic.h>
#include <interaction/sch_in_place_editor.h>
#include <interaction/sch_in_place_text.h>
#include <hotkey_defaults.h>
#include <lib_symbol.h>
#include <sch_commit.h>
#include <sch_field.h>
#include <sch_label.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <sch_text.h>
#include <sch_textbox.h>
#include <schematic.h>
#include <schematic_utils/schematic_file_util.h>
#include <settings/json_settings_internals.h>
#include <settings/settings_manager.h>
#include <tool/action_manager.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tools/sch_actions.h>

#include <wx/filename.h>
#include <wx/stdpaths.h>


namespace
{

int keyUnder( const TOOL_ACTION& aAction )
{
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    return ApplyHotKeyLayer( layer, aAction.GetName(), { aAction.GetHotKey(), aAction.GetHotKeyAlt() } ).first;
}


/// A schematic of two units of one annotated symbol, a label and a sheet with a pin, built in memory
struct IN_PLACE_FIXTURE
{
    IN_PLACE_FIXTURE()
    {
        wxString projectPath = wxStandardPaths::Get().GetTempDir() + wxFileName::GetPathSeparator()
                               + wxT( "test_in_place_text.kicad_pro" );

        m_settingsManager.LoadProject( projectPath.ToStdString() );
        m_schematic = std::make_unique<SCHEMATIC>( nullptr );
        m_schematic->SetProject( &m_settingsManager.Prj() );
        m_schematic->CreateDefaultScreens();

        m_sheet = m_schematic->GetTopLevelSheets()[0];
        m_screen = m_sheet->GetScreen();
        m_screen->SetFileName( "in_place_text.kicad_sch" );

        m_path.clear();
        m_path.push_back( m_sheet );

        m_libSymbol = std::make_unique<LIB_SYMBOL>( "OPAMP", nullptr );

        SCH_PIN* pin = new SCH_PIN( m_libSymbol.get() );
        pin->SetNumber( "1" );
        pin->SetType( ELECTRICAL_PINTYPE::PT_PASSIVE );
        m_libSymbol->AddDrawItem( pin );
        m_libSymbol->SetUnitCount( 2, true );

        m_unitA = new SCH_SYMBOL( *m_libSymbol, m_libSymbol->GetLibId(), &m_path, 1, 0, VECTOR2I( 0, 0 ) );
        m_unitA->UpdatePins();
        m_screen->Append( m_unitA );

        m_unitB = new SCH_SYMBOL( *m_libSymbol, m_libSymbol->GetLibId(), &m_path, 2, 0, VECTOR2I( 2540000, 0 ) );
        m_unitB->UpdatePins();
        m_screen->Append( m_unitB );

        m_unitA->SetRef( &m_path, wxS( "U1" ) );
        m_unitB->SetRef( &m_path, wxS( "U1" ) );
        m_unitA->GetField( FIELD_T::VALUE )->SetText( wxS( "OPAMP" ) );
        m_unitB->GetField( FIELD_T::VALUE )->SetText( wxS( "OPAMP" ) );

        m_label = new SCH_LABEL( VECTOR2I( 0, 5080000 ), wxS( "NET_A" ) );
        m_screen->Append( m_label );

        m_text = new SCH_TEXT( VECTOR2I( 0, 7620000 ), wxS( "a note" ) );
        m_screen->Append( m_text );

        m_manager.SetEnvironment( m_schematic.get(), nullptr, nullptr, nullptr, nullptr );
    }

    SETTINGS_MANAGER            m_settingsManager;
    std::unique_ptr<SCHEMATIC>  m_schematic;
    std::unique_ptr<LIB_SYMBOL> m_libSymbol;
    SCH_SHEET*                  m_sheet = nullptr;
    SCH_SCREEN*                 m_screen = nullptr;
    SCH_SHEET_PATH              m_path;
    SCH_SYMBOL*                 m_unitA = nullptr;
    SCH_SYMBOL*                 m_unitB = nullptr;
    SCH_LABEL*                  m_label = nullptr;
    SCH_TEXT*                   m_text = nullptr;
    TOOL_MANAGER                m_manager;
};

} // namespace


BOOST_AUTO_TEST_SUITE( InPlaceText )


BOOST_AUTO_TEST_CASE( TheKindOfEachItemTypeIsDecidedByItsType )
{
    BOOST_CHECK( SCH_IN_PLACE_TEXT::KindOfType( SCH_FIELD_T ) == IN_PLACE_TEXT_KIND::FIELD );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::KindOfType( SCH_LABEL_T ) == IN_PLACE_TEXT_KIND::LABEL );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::KindOfType( SCH_GLOBAL_LABEL_T ) == IN_PLACE_TEXT_KIND::LABEL );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::KindOfType( SCH_HIER_LABEL_T ) == IN_PLACE_TEXT_KIND::LABEL );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::KindOfType( SCH_SHEET_PIN_T ) == IN_PLACE_TEXT_KIND::SHEET_PIN );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::KindOfType( SCH_TEXT_T ) == IN_PLACE_TEXT_KIND::PLAIN_TEXT );

    // What keeps its dialog: text boxes, a directive label (its fields are its text), the symbol and the rest
    for( KICAD_T type : { SCH_TEXTBOX_T, SCH_DIRECTIVE_LABEL_T, SCH_SYMBOL_T, SCH_SHEET_T, SCH_LINE_T, SCH_PIN_T,
                          SCH_TABLE_T, SCH_TABLECELL_T, SCH_BITMAP_T, SCH_SHAPE_T, SCH_JUNCTION_T } )
    {
        BOOST_CHECK_MESSAGE( SCH_IN_PLACE_TEXT::KindOfType( type ) == IN_PLACE_TEXT_KIND::NOT_EDITABLE,
                             "type " << static_cast<int>( type ) << " is edited in place" );
    }
}


BOOST_FIXTURE_TEST_CASE( TheItemsThatAreEditedInPlaceAreTheSingleLineOnes, IN_PLACE_FIXTURE )
{
    BOOST_CHECK( SCH_IN_PLACE_TEXT::IsEditable( m_unitA->GetField( FIELD_T::REFERENCE ) ) );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::IsEditable( m_unitA->GetField( FIELD_T::VALUE ) ) );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::IsEditable( m_unitA->GetField( FIELD_T::FOOTPRINT ) ) );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::IsEditable( m_label ) );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::IsEditable( m_text ) );

    // The symbol itself has no text of its own
    BOOST_CHECK( !SCH_IN_PLACE_TEXT::IsEditable( m_unitA ) );
    BOOST_CHECK( !SCH_IN_PLACE_TEXT::IsEditable( nullptr ) );

    // Several lines keep the dialog
    SCH_TEXT multiLine( VECTOR2I( 0, 0 ), wxS( "one\ntwo" ) );
    BOOST_CHECK( !SCH_IN_PLACE_TEXT::IsEditable( &multiLine ) );

    // So does a text box, which is not one of the kinds
    SCH_TEXTBOX box;
    box.SetText( wxS( "single" ) );
    BOOST_CHECK( !SCH_IN_PLACE_TEXT::IsEditable( &box ) );

    // A directive label has no text of its own: its fields are what it says
    SCH_DIRECTIVE_LABEL directive( VECTOR2I( 0, 0 ) );
    BOOST_CHECK( !SCH_IN_PLACE_TEXT::IsEditable( &directive ) );
}


BOOST_FIXTURE_TEST_CASE( F2OnASymbolEditsItsVisibleValue, IN_PLACE_FIXTURE )
{
    SCH_FIELD* valueField = m_unitA->GetField( FIELD_T::VALUE );

    valueField->SetVisible( true );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::ValueFieldToEdit( m_unitA ) == valueField );

    // Another unit of the package has a value field of its own
    BOOST_CHECK( SCH_IN_PLACE_TEXT::ValueFieldToEdit( m_unitB ) == m_unitB->GetField( FIELD_T::VALUE ) );

    // A hidden value is not on the canvas to put the box over
    valueField->SetVisible( false );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::ValueFieldToEdit( m_unitA ) == nullptr );

    // Nor is an empty one
    valueField->SetVisible( true );
    valueField->SetText( wxEmptyString );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::ValueFieldToEdit( m_unitA ) == nullptr );

    // Only a symbol has a value to choose
    BOOST_CHECK( SCH_IN_PLACE_TEXT::ValueFieldToEdit( m_label ) == nullptr );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::ValueFieldToEdit( m_text ) == nullptr );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::ValueFieldToEdit( m_unitB->GetField( FIELD_T::VALUE ) ) == nullptr );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::ValueFieldToEdit( nullptr ) == nullptr );
}


BOOST_FIXTURE_TEST_CASE( AFieldOfAPowerSymbolIsEditedButItsFootprintIsNot, IN_PLACE_FIXTURE )
{
    LIB_SYMBOL powerSymbol( "GND", nullptr );
    powerSymbol.SetGlobalPower();

    SCH_SYMBOL* power = new SCH_SYMBOL( powerSymbol, powerSymbol.GetLibId(), &m_path, 1, 0, VECTOR2I( 0, 10160000 ) );
    m_screen->Append( power );

    BOOST_REQUIRE( power->IsPower() );

    // The value is the net name, and is edited like any value
    BOOST_CHECK( SCH_IN_PLACE_TEXT::IsEditable( power->GetField( FIELD_T::VALUE ) ) );

    // The "edit footprint" command refuses a power symbol, so this does too
    BOOST_CHECK( !SCH_IN_PLACE_TEXT::IsEditable( power->GetField( FIELD_T::FOOTPRINT ) ) );
}


BOOST_FIXTURE_TEST_CASE( AValueEditedInPlaceIsOneStagedChangeAndTheOtherUnitFollows, IN_PLACE_FIXTURE )
{
    SCH_FIELD* value = m_unitA->GetField( FIELD_T::VALUE );
    SCH_COMMIT commit( &m_manager );
    wxString   error;

    BOOST_CHECK_EQUAL( SCH_IN_PLACE_TEXT::InitialText( value ), wxS( "OPAMP" ) );
    BOOST_CHECK( commit.Empty() );

    BOOST_CHECK( SCH_IN_PLACE_TEXT::Apply( commit, m_screen, value, wxS( "TL072" ), &m_path, nullptr, &error )
                 == IN_PLACE_TEXT_RESULT::CHANGED );

    BOOST_CHECK( error.IsEmpty() );
    BOOST_CHECK_EQUAL( m_unitA->GetValue( &m_path, RAW_VALUE ), wxS( "TL072" ) );
    BOOST_CHECK_EQUAL( m_unitB->GetValue( &m_path, RAW_VALUE ), wxS( "TL072" ) );

    // The two units are the staged changes (a field is staged through its symbol), which one push makes one undo step
    BOOST_CHECK( !commit.Empty() );
    BOOST_CHECK_EQUAL( commit.GetStatus( m_unitA, m_screen ), CHT_MODIFY );
    BOOST_CHECK_EQUAL( commit.GetStatus( m_unitB, m_screen ), CHT_MODIFY );
    BOOST_CHECK_EQUAL( commit.GetStatus( m_label, m_screen ), 0 );
    BOOST_CHECK_EQUAL( commit.GetStatus( m_text, m_screen ), 0 );
}


BOOST_FIXTURE_TEST_CASE( ACancelStagesNothingAndChangesNothing, IN_PLACE_FIXTURE )
{
    // Cancelling is not calling Apply(): the box is closed with what the item had, and the commit stays empty
    SCH_COMMIT commit( &m_manager );

    BOOST_CHECK( commit.Empty() );
    BOOST_CHECK_EQUAL( m_unitA->GetValue( &m_path, RAW_VALUE ), wxS( "OPAMP" ) );

    // And committing the text the item started with is not a change either
    wxString error;

    for( SCH_ITEM* item : std::initializer_list<SCH_ITEM*>{ m_unitA->GetField( FIELD_T::VALUE ), m_label, m_text } )
    {
        BOOST_CHECK( SCH_IN_PLACE_TEXT::Apply( commit, m_screen, item, SCH_IN_PLACE_TEXT::InitialText( item ), &m_path,
                                               nullptr, &error )
                     == IN_PLACE_TEXT_RESULT::UNCHANGED );
    }

    BOOST_CHECK( commit.Empty() );
}


BOOST_FIXTURE_TEST_CASE( ARefusedTextIsNotAppliedAndStagesNothing, IN_PLACE_FIXTURE )
{
    SCH_COMMIT commit( &m_manager );
    wxString   error;

    // An empty reference is refused as the field dialog refuses it
    SCH_FIELD*     reference = m_unitA->GetField( FIELD_T::REFERENCE );
    const wxString before = SCH_IN_PLACE_TEXT::InitialText( reference );

    BOOST_CHECK( SCH_IN_PLACE_TEXT::Apply( commit, m_screen, reference, wxEmptyString, &m_path, nullptr, &error )
                 == IN_PLACE_TEXT_RESULT::REJECTED );
    BOOST_CHECK( !error.IsEmpty() );
    BOOST_CHECK_EQUAL( SCH_IN_PLACE_TEXT::InitialText( reference ), before );

    // A reference may not hold a space
    error.clear();
    BOOST_CHECK( SCH_IN_PLACE_TEXT::Apply( commit, m_screen, reference, wxS( "U 2" ), &m_path, nullptr, &error )
                 == IN_PLACE_TEXT_RESULT::REJECTED );
    BOOST_CHECK( !error.IsEmpty() );

    // A label may not be empty, nor only blank
    error.clear();
    BOOST_CHECK( SCH_IN_PLACE_TEXT::Apply( commit, m_screen, m_label, wxS( "   " ), &m_path, nullptr, &error )
                 == IN_PLACE_TEXT_RESULT::REJECTED );
    BOOST_CHECK_EQUAL( error, wxS( "Label can not be empty." ) );
    BOOST_CHECK_EQUAL( m_label->GetText(), wxS( "NET_A" ) );

    BOOST_CHECK( commit.Empty() );
}


BOOST_FIXTURE_TEST_CASE( AReferenceEditedInPlaceIsStoredAsTheReferenceAndAnnotationFollows, IN_PLACE_FIXTURE )
{
    SCH_COMMIT commit( &m_manager );
    wxString   error;
    SCH_FIELD* reference = m_unitA->GetField( FIELD_T::REFERENCE );

    BOOST_CHECK_EQUAL( SCH_IN_PLACE_TEXT::InitialText( reference ), wxS( "U1" ) );

    BOOST_CHECK( SCH_IN_PLACE_TEXT::Apply( commit, m_screen, reference, wxS( "U7" ), &m_path, nullptr, &error )
                 == IN_PLACE_TEXT_RESULT::CHANGED );

    BOOST_CHECK_EQUAL( m_unitA->GetRef( &m_path ), wxS( "U7" ) );
    BOOST_CHECK_EQUAL( commit.GetStatus( m_unitA, m_screen ), CHT_MODIFY );
}


BOOST_FIXTURE_TEST_CASE( ALabelIsEscapedAsTheDialogEscapesIt, IN_PLACE_FIXTURE )
{
    SCH_COMMIT commit( &m_manager );
    wxString   error;

    BOOST_CHECK( SCH_IN_PLACE_TEXT::Apply( commit, m_screen, m_label, wxS( "A/B" ), &m_path, nullptr, &error )
                 == IN_PLACE_TEXT_RESULT::CHANGED );

    // A slash is stored escaped and shown as typed
    BOOST_CHECK_EQUAL( m_label->GetText(), wxS( "A{slash}B" ) );
    BOOST_CHECK_EQUAL( SCH_IN_PLACE_TEXT::InitialText( m_label ), wxS( "A/B" ) );
    BOOST_CHECK_EQUAL( commit.GetStatus( m_label, m_screen ), CHT_MODIFY );
}


BOOST_FIXTURE_TEST_CASE( PlainTextIsEditedAsItIs, IN_PLACE_FIXTURE )
{
    SCH_COMMIT commit( &m_manager );
    wxString   error;

    BOOST_CHECK( SCH_IN_PLACE_TEXT::Apply( commit, m_screen, m_text, wxS( "another note" ), &m_path, nullptr, &error )
                 == IN_PLACE_TEXT_RESULT::CHANGED );

    BOOST_CHECK_EQUAL( m_text->GetText(), wxS( "another note" ) );
    BOOST_CHECK_EQUAL( commit.GetStatus( m_text, m_screen ), CHT_MODIFY );
}


BOOST_FIXTURE_TEST_CASE( ASheetPinNameMayNotBeEmptyAndIsEscaped, IN_PLACE_FIXTURE )
{
    SCH_SHEET* sheet = new SCH_SHEET( m_sheet, VECTOR2I( 10160000, 0 ), VECTOR2I( 5080000, 5080000 ) );
    m_screen->Append( sheet );

    SCH_SHEET_PIN* pin = new SCH_SHEET_PIN( sheet, VECTOR2I( 10160000, 2540000 ), wxS( "IN" ) );
    sheet->AddPin( pin );

    SCH_COMMIT commit( &m_manager );
    wxString   error;

    BOOST_CHECK( SCH_IN_PLACE_TEXT::IsEditable( pin ) );

    BOOST_CHECK( SCH_IN_PLACE_TEXT::Apply( commit, m_screen, pin, wxEmptyString, &m_path, nullptr, &error )
                 == IN_PLACE_TEXT_RESULT::REJECTED );
    BOOST_CHECK_EQUAL( error, wxS( "Sheet pin name can not be empty." ) );

    BOOST_CHECK( SCH_IN_PLACE_TEXT::Apply( commit, m_screen, pin, wxS( "OUT/2" ), &m_path, nullptr, &error )
                 == IN_PLACE_TEXT_RESULT::CHANGED );
    BOOST_CHECK_EQUAL( pin->GetText(), wxS( "OUT{slash}2" ) );

    // The sheet is what the undo list keeps for its pin
    BOOST_CHECK_EQUAL( commit.GetStatus( sheet, m_screen ), CHT_MODIFY );

    // The sheet's file name has its own dialog, and its name is a field like any other
    BOOST_CHECK( !SCH_IN_PLACE_TEXT::IsEditable( sheet->GetField( FIELD_T::SHEET_FILENAME ) ) );
    BOOST_CHECK( SCH_IN_PLACE_TEXT::IsEditable( sheet->GetField( FIELD_T::SHEET_NAME ) ) );
}


BOOST_AUTO_TEST_CASE( TheActionIsRegisteredAndBoundToF2OnlyUnderTheAltiumProfile )
{
    const std::list<TOOL_ACTION*>& registered = ACTION_MANAGER::GetActionList();

    BOOST_CHECK_EQUAL( SCH_ACTIONS::editTextInPlace.GetName(), "sch.InteractiveEdit.editTextInPlace" );
    BOOST_CHECK( std::find( registered.begin(), registered.end(), &SCH_ACTIONS::editTextInPlace ) != registered.end() );

    // No compiled key of its own; the profile table gives it F2
    BOOST_CHECK_EQUAL( SCH_ACTIONS::editTextInPlace.GetHotKey(), 0 );
    BOOST_CHECK_EQUAL( SCH_ACTIONS::editTextInPlace.GetHotKeyAlt(), 0 );

    BOOST_CHECK_EQUAL( keyUnder( SCH_ACTIONS::editTextInPlace ), static_cast<int>( WXK_F2 ) );

    // F2 was Zoom Out; the profile moves that to PgDn and so frees the key
    BOOST_CHECK_EQUAL( keyUnder( ACTIONS::zoomOut ), static_cast<int>( WXK_PAGEDOWN ) );

    // Nothing else is on F2 under the profile
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    for( const auto& [name, keys] : layer.m_bindings )
    {
        if( name == SCH_ACTIONS::editTextInPlace.GetName() )
            continue;

        BOOST_CHECK_MESSAGE( keys.first != WXK_F2 && keys.second != WXK_F2, name << " shares F2" );
    }
}


BOOST_AUTO_TEST_CASE( TheSettingIsOnUntilTheUserChangesIt )
{
    EESCHEMA_SETTINGS settings;

    // Untouched, it is on; so is the -1 older files hold
    BOOST_CHECK_EQUAL( settings.m_Input.in_place_editing, 1 );
    BOOST_CHECK( settings.IsInPlaceEditingEnabled() );

    settings.m_Input.in_place_editing = -1;
    BOOST_CHECK( settings.IsInPlaceEditingEnabled() );

    // It is stored under its own key, as a number
    settings.Store();
    BOOST_CHECK_EQUAL( settings.Internals()->Get<int>( "input.in_place_editing" ), -1 );

    settings.m_Input.in_place_editing = 0;
    settings.Store();
    BOOST_CHECK_EQUAL( settings.Internals()->Get<int>( "input.in_place_editing" ), 0 );
    BOOST_CHECK( !settings.IsInPlaceEditingEnabled() );

    settings.m_Input.in_place_editing = 1;
    BOOST_CHECK( settings.IsInPlaceEditingEnabled() );
}


BOOST_AUTO_TEST_CASE( TheBoxFollowsTheTextAndStaysInsideTheCanvas )
{
    const wxSize canvas( 800, 600 );

    // Horizontal text: the box starts at the text's left edge, centered on it, and covers it
    wxRect box = SCH_IN_PLACE_EDITOR::BoxRectangle( wxRect( 100, 200, 120, 14 ), false, 90, 22, canvas );
    BOOST_CHECK_EQUAL( box.x, 100 - 3 );
    BOOST_CHECK_EQUAL( box.y + box.height / 2, 200 + 7 );
    BOOST_CHECK_EQUAL( box.height, 22 );
    BOOST_CHECK( box.width >= 120 );

    // Short text still gets a box a few characters wide
    box = SCH_IN_PLACE_EDITOR::BoxRectangle( wxRect( 100, 200, 10, 14 ), false, 20, 22, canvas );
    BOOST_CHECK( box.width >= 96 );

    // Vertical text: the box is horizontal and centered on the text
    box = SCH_IN_PLACE_EDITOR::BoxRectangle( wxRect( 300, 100, 14, 120 ), true, 90, 22, canvas );
    BOOST_CHECK_EQUAL( box.x + box.width / 2, 300 + 7 );
    BOOST_CHECK_EQUAL( box.y + box.height / 2, 100 + 60 );

    // Never outside the canvas
    box = SCH_IN_PLACE_EDITOR::BoxRectangle( wxRect( 790, 595, 120, 14 ), false, 90, 22, canvas );
    BOOST_CHECK( wxRect( wxPoint( 0, 0 ), canvas ).Contains( box ) );

    box = SCH_IN_PLACE_EDITOR::BoxRectangle( wxRect( -50, -50, 120, 14 ), false, 90, 22, canvas );
    BOOST_CHECK( wxRect( wxPoint( 0, 0 ), canvas ).Contains( box ) );

    // On a canvas narrower than the box, the box is the canvas's width
    box = SCH_IN_PLACE_EDITOR::BoxRectangle( wxRect( 10, 10, 400, 14 ), false, 300, 22, wxSize( 200, 100 ) );
    BOOST_CHECK_EQUAL( box.width, 200 );
    BOOST_CHECK_EQUAL( box.x, 0 );
}


BOOST_AUTO_TEST_CASE( TheBoxFontIsTheTextsHeightHeldBetweenTheLimits )
{
    BOOST_CHECK_EQUAL( SCH_IN_PLACE_EDITOR::FontPixelHeight( 3 ), SCH_IN_PLACE_EDITOR::MIN_FONT_PIXELS );
    BOOST_CHECK_EQUAL( SCH_IN_PLACE_EDITOR::FontPixelHeight( 20 ), 20 );
    BOOST_CHECK_EQUAL( SCH_IN_PLACE_EDITOR::FontPixelHeight( 900 ), SCH_IN_PLACE_EDITOR::MAX_FONT_PIXELS );
}


BOOST_AUTO_TEST_CASE( TheBoxColorsAreTheSystemsWhenTheyReadAndSeparatedByLuminanceWhenTheyDoNot )
{
    wxColour background;
    wxColour foreground;

    // A light theme and a dark one are used as they are
    SCH_IN_PLACE_EDITOR::TextEntryColors( wxColour( 255, 255, 255 ), wxColour( 0, 0, 0 ), background, foreground );
    BOOST_CHECK( background == wxColour( 255, 255, 255 ) && foreground == wxColour( 0, 0, 0 ) );

    SCH_IN_PLACE_EDITOR::TextEntryColors( wxColour( 30, 30, 30 ), wxColour( 230, 230, 230 ), background, foreground );
    BOOST_CHECK( background == wxColour( 30, 30, 30 ) && foreground == wxColour( 230, 230, 230 ) );

    // A theme that gives a light text on a light field, by hue alone, is replaced by black on white; and dark on dark
    // by white on black
    SCH_IN_PLACE_EDITOR::TextEntryColors( wxColour( 250, 250, 250 ), wxColour( 240, 240, 200 ), background,
                                          foreground );
    BOOST_CHECK( background == wxColour( 255, 255, 255 ) && foreground == wxColour( 0, 0, 0 ) );

    SCH_IN_PLACE_EDITOR::TextEntryColors( wxColour( 20, 20, 20 ), wxColour( 40, 20, 20 ), background, foreground );
    BOOST_CHECK( background == wxColour( 0, 0, 0 ) && foreground == wxColour( 255, 255, 255 ) );

    // Whatever the system says, the result reads
    for( int red : { 0, 90, 180, 255 } )
    {
        for( int green : { 0, 120, 255 } )
        {
            SCH_IN_PLACE_EDITOR::TextEntryColors( wxColour( red, green, 40 ), wxColour( green, red, 200 ), background,
                                                  foreground );
            BOOST_CHECK( std::abs( SCH_IN_PLACE_EDITOR::Luminance( background )
                                   - SCH_IN_PLACE_EDITOR::Luminance( foreground ) )
                         >= 0.45 );
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
