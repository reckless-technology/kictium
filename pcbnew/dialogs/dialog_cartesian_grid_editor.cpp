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


#include "dialog_cartesian_grid_editor.h"

#include <algorithm>
#include <cmath>

#include <widgets/color_swatch.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <tools/pcb_grid_menu.h>


namespace
{
/// The smallest and largest steps the editor accepts, in millimeters (the grid settings dialog's limits)
constexpr double MIN_STEP_MM = 0.001;
constexpr double MAX_STEP_MM = 1000.0;


wxString unitTitle( EDA_UNITS aUnits )
{
    switch( aUnits )
    {
    case EDA_UNITS::MM: return wxS( "mm" );
    case EDA_UNITS::MILS: return wxS( "mil" );
    case EDA_UNITS::INCH: return wxS( "in" );
    default: return EDA_UNIT_UTILS::GetLabel( aUnits ).Trim( false );
    }
}
} // namespace


DIALOG_CARTESIAN_GRID_EDITOR::DIALOG_CARTESIAN_GRID_EDITOR( wxWindow* aParent, const EDA_IU_SCALE& aScale,
                                                            EDA_UNITS aUnits, const CARTESIAN_GRID_VALUES& aValues,
                                                            const KIGFX::COLOR4D& aDefaultColor,
                                                            const KIGFX::COLOR4D& aBackground, APPLY_FUNCTION aApply ) :
        DIALOG_SHIM( aParent, wxID_ANY, wxString::Format( _( "Cartesian Grid Editor [%s]" ), unitTitle( aUnits ) ),
                     wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE ),
        m_scale( aScale ),
        m_units( aUnits ),
        m_defaultColor( aDefaultColor ),
        m_apply( std::move( aApply ) )
{
    // The editor shows the grid as it is, not what the last editing left in the controls
    OptOut( this );

    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );

    // Settings
    wxStaticBoxSizer* settings = new wxStaticBoxSizer( wxVERTICAL, this, _( "Settings" ) );
    wxFlexGridSizer*  settingsGrid = new wxFlexGridSizer( 2, 6, 8 );

    settingsGrid->AddGrowableCol( 1 );
    settingsGrid->Add( new wxStaticText( settings->GetStaticBox(), wxID_ANY, _( "Name" ) ), 0,
                       wxALIGN_CENTER_VERTICAL );
    m_name = new wxTextCtrl( settings->GetStaticBox(), wxID_ANY, GlobalSnapGridName() );
    m_name->Enable( false );
    settingsGrid->Add( m_name, 1, wxEXPAND );
    settings->Add( settingsGrid, 0, wxEXPAND | wxALL, 6 );
    top->Add( settings, 0, wxEXPAND | wxALL, 8 );

    // Steps: X, the link, Y
    wxStaticBoxSizer* steps = new wxStaticBoxSizer( wxHORIZONTAL, this, _( "Steps" ) );
    wxWindow*         stepsBox = steps->GetStaticBox();

    m_stepX = new wxComboBox( stepsBox, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP( wxSize( 150, -1 ) ) );
    m_stepY = new wxComboBox( stepsBox, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP( wxSize( 150, -1 ) ) );
    m_link = new wxCheckBox( stepsBox, wxID_ANY, _( "Link" ) );
    m_link->SetToolTip( _( "Keep Step Y equal to Step X" ) );
    fillSteps( m_stepX );
    fillSteps( m_stepY );

    steps->Add( new wxStaticText( stepsBox, wxID_ANY, _( "Step X" ) ), 0, wxALIGN_CENTER_VERTICAL | wxALL, 6 );
    steps->Add( m_stepX, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    steps->Add( m_link, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    steps->Add( new wxStaticText( stepsBox, wxID_ANY, _( "Step Y" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    steps->Add( m_stepY, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    top->Add( steps, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    // Display: style and color, the multiplier, and the three buttons
    wxStaticBoxSizer* display = new wxStaticBoxSizer( wxVERTICAL, this, _( "Display" ) );
    wxWindow*         displayBox = display->GetStaticBox();
    wxFlexGridSizer*  displayGrid = new wxFlexGridSizer( 3, 6, 8 );

    m_style = new wxChoice( displayBox, wxID_ANY );
    m_style->Append( _( "Dots" ) );
    m_style->Append( _( "Lines" ) );
    m_style->Append( _( "Small Crosses" ) );

    m_swatch = new COLOR_SWATCH( displayBox, aValues.m_color, wxID_ANY, aBackground, aDefaultColor, SWATCH_SMALL );

    m_multiplier = new wxChoice( displayBox, wxID_ANY );

    for( int multiplier : CoarseGridMultipliers() )
        m_multiplier->Append( multiplierText( multiplier ) );

    displayGrid->Add( new wxStaticText( displayBox, wxID_ANY, _( "Style" ) ), 0, wxALIGN_CENTER_VERTICAL );
    displayGrid->Add( m_style, 0, wxEXPAND );
    displayGrid->Add( m_swatch, 0, wxALIGN_CENTER_VERTICAL );
    displayGrid->Add( new wxStaticText( displayBox, wxID_ANY, _( "Multiplier" ) ), 0, wxALIGN_CENTER_VERTICAL );
    displayGrid->Add( m_multiplier, 0, wxEXPAND );
    displayGrid->AddSpacer( 0 );
    display->Add( displayGrid, 0, wxEXPAND | wxALL, 6 );

    wxBoxSizer* displayButtons = new wxBoxSizer( wxHORIZONTAL );
    wxButton*   reset = new wxButton( displayBox, wxID_ANY, _( "Reset to Default" ) );
    wxButton*   lighter = new wxButton( displayBox, wxID_ANY, _( "Lighter" ) );
    wxButton*   darker = new wxButton( displayBox, wxID_ANY, _( "Darker" ) );

    displayButtons->Add( reset, 0, wxRIGHT, 6 );
    displayButtons->Add( lighter, 0, wxRIGHT, 6 );
    displayButtons->Add( darker, 0 );
    display->Add( displayButtons, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6 );
    top->Add( display, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    wxStaticText* note = new wxStaticText( this, wxID_ANY,
                                           _( "The snap grid is the grid the cursor snaps to. A step that no grid of "
                                              "the list has is kept in a grid named Global Board Snap Grid. The "
                                              "origin of the grid is the grid origin." ) );
    note->Wrap( FromDIP( 420 ) );
    top->Add( note, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    top->Add( CreateStdDialogButtonSizer( wxOK | wxCANCEL | wxAPPLY ), 0, wxEXPAND | wxALL, 8 );

    SetSizerAndFit( top );

    // The values
    setStep( m_stepX, aValues.m_stepX );
    setStep( m_stepY, aValues.m_stepY );
    m_link->SetValue( aValues.m_isLinked );
    m_style->SetSelection( static_cast<int>( aValues.m_style ) );

    const std::vector<int>& multipliers = CoarseGridMultipliers();
    auto                    found = std::find( multipliers.begin(), multipliers.end(), aValues.m_multiplier );

    if( found == multipliers.end() )
    {
        m_multiplier->Append( multiplierText( aValues.m_multiplier ) );
        m_multiplier->SetSelection( m_multiplier->GetCount() - 1 );
    }
    else
    {
        m_multiplier->SetSelection( static_cast<int>( found - multipliers.begin() ) );
    }

    updateLinked();

    // Step X follows into Step Y while they are linked
    auto followX = [this]( wxCommandEvent& )
    {
        if( m_link->GetValue() )
            m_stepY->SetValue( m_stepX->GetValue() );
    };

    m_stepX->Bind( wxEVT_TEXT, followX );
    m_stepX->Bind( wxEVT_COMBOBOX, followX );
    m_link->Bind( wxEVT_CHECKBOX,
                  [this]( wxCommandEvent& )
                  {
                      updateLinked();
                  } );

    reset->Bind( wxEVT_BUTTON,
                 [this]( wxCommandEvent& )
                 {
                     CARTESIAN_GRID_VALUES values;
                     ResetCartesianGridDisplay( values, m_defaultColor );
                     m_style->SetSelection( static_cast<int>( values.m_style ) );
                     m_multiplier->SetStringSelection( multiplierText( values.m_multiplier ) );
                     m_swatch->SetSwatchColor( values.m_color, false );
                 } );
    lighter->Bind( wxEVT_BUTTON,
                   [this]( wxCommandEvent& )
                   {
                       m_swatch->SetSwatchColor( StepGridColor( m_swatch->GetSwatchColor(), true ), false );
                   } );
    darker->Bind( wxEVT_BUTTON,
                  [this]( wxCommandEvent& )
                  {
                      m_swatch->SetSwatchColor( StepGridColor( m_swatch->GetSwatchColor(), false ), false );
                  } );
    Bind(
            wxEVT_BUTTON,
            [this]( wxCommandEvent& )
            {
                onApply();
            },
            wxID_APPLY );

    SetInitialFocus( m_stepX );
    finishDialogSettings();
}


wxString DIALOG_CARTESIAN_GRID_EDITOR::multiplierText( int aMultiplier ) const
{
    return wxString::Format( _( "%dx Grid Step" ), aMultiplier );
}


void DIALOG_CARTESIAN_GRID_EDITOR::fillSteps( wxComboBox* aCombo )
{
    for( double stepMillimeters : AltiumGridStepsMillimeters() )
    {
        aCombo->Append(
                EDA_UNIT_UTILS::UI::MessageTextFromValue( m_scale, m_units, m_scale.mmToIU( stepMillimeters ), true ) );
    }
}


void DIALOG_CARTESIAN_GRID_EDITOR::setStep( wxComboBox* aCombo, double aStepMillimeters )
{
    aCombo->SetValue(
            EDA_UNIT_UTILS::UI::MessageTextFromValue( m_scale, m_units, m_scale.mmToIU( aStepMillimeters ), true ) );
}


bool DIALOG_CARTESIAN_GRID_EDITOR::readStep( wxComboBox* aCombo, double& aStepMillimeters ) const
{
    const wxString text = aCombo->GetValue().Trim().Trim( false );

    if( text.IsEmpty() )
        return false;

    const double iu = EDA_UNIT_UTILS::UI::DoubleValueFromString( m_scale, m_units, text );

    aStepMillimeters = m_scale.IUTomm( iu );
    return aStepMillimeters >= MIN_STEP_MM && aStepMillimeters <= MAX_STEP_MM;
}


void DIALOG_CARTESIAN_GRID_EDITOR::updateLinked()
{
    const bool isLinked = m_link->GetValue();

    if( isLinked )
        m_stepY->SetValue( m_stepX->GetValue() );

    m_stepY->Enable( !isLinked );
}


bool DIALOG_CARTESIAN_GRID_EDITOR::GetValues( CARTESIAN_GRID_VALUES& aValues, wxString* aError ) const
{
    double stepX = 0.0;
    double stepY = 0.0;

    if( !readStep( m_stepX, stepX ) )
    {
        if( aError )
            *aError = _( "Step X is not a size between 0.001 mm and 1000 mm." );

        return false;
    }

    if( !m_link->GetValue() && !readStep( m_stepY, stepY ) )
    {
        if( aError )
            *aError = _( "Step Y is not a size between 0.001 mm and 1000 mm." );

        return false;
    }

    aValues.m_stepX = stepX;
    aValues.m_isLinked = m_link->GetValue();
    aValues.m_stepY = aValues.m_isLinked ? stepX : stepY;
    aValues.m_style = static_cast<KIGFX::GRID_STYLE>( std::max( 0, m_style->GetSelection() ) );
    aValues.m_color = m_swatch->GetSwatchColor();

    const int               selected = m_multiplier->GetSelection();
    const std::vector<int>& multipliers = CoarseGridMultipliers();

    if( selected >= 0 && selected < static_cast<int>( multipliers.size() ) )
    {
        aValues.m_multiplier = multipliers[selected];
    }
    else
    {
        // The multiplier the dialog was given, which the list did not have, is the last item
        long parsed = 10;
        m_multiplier->GetStringSelection().BeforeFirst( 'x' ).ToLong( &parsed );
        aValues.m_multiplier = static_cast<int>( parsed );
    }

    return true;
}


bool DIALOG_CARTESIAN_GRID_EDITOR::TransferDataFromWindow()
{
    CARTESIAN_GRID_VALUES values;
    wxString              error;

    if( !GetValues( values, &error ) )
    {
        wxMessageBox( error, _( "Error" ), wxOK | wxICON_ERROR, this );
        return false;
    }

    if( m_apply )
        m_apply( values );

    return true;
}


void DIALOG_CARTESIAN_GRID_EDITOR::onApply()
{
    CARTESIAN_GRID_VALUES values;
    wxString              error;

    if( !GetValues( values, &error ) )
    {
        wxMessageBox( error, _( "Error" ), wxOK | wxICON_ERROR, this );
        return;
    }

    if( m_apply )
        m_apply( values );
}
