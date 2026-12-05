/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

#include "dialog_ipc_footprint_wizard.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/panel.h>
#include <wx/radiobox.h>
#include <wx/sizer.h>
#include <wx/simplebook.h>
#include <wx/statline.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <ipc_land_pattern/ipc_package_diagram.h>

using namespace IPC7351;

namespace
{

wxString formatNumber( double aValue )
{
    return wxString::FromUTF8( FormatDimension( aValue ).c_str() );
}


wxString fromStd( const std::string& aText )
{
    return wxString::FromUTF8( aText.c_str() );
}


std::string toStd( const wxString& aText )
{
    return std::string( aText.utf8_str() );
}


wxStaticText* wrappedText( wxWindow* aParent, const wxString& aText, int aWidth )
{
    wxStaticText* text = new wxStaticText( aParent, wxID_ANY, aText );
    text->Wrap( aWidth );
    return text;
}


/// The lead style that the model's dimensions will be computed with, for the fillet goals the options page lists.
LEAD_STYLE styleOf( const IPC_WIZARD_MODEL& aModel )
{
    if( aModel.m_family == PACKAGE_FAMILY::CHIP )
        return ChipStyleForBodyLength( aModel.m_chip.m_bodyLength.m_nominal );

    if( aModel.m_family == PACKAGE_FAMILY::QFN )
        return LEAD_STYLE::FLAT_NO_LEAD;

    return GullWingStyleForPitch( aModel.m_leaded.m_pitch );
}

}  // anonymous namespace


DIALOG_IPC_FOOTPRINT_WIZARD::DIALOG_IPC_FOOTPRINT_WIZARD( wxWindow* aParent ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "IPC Compliant Footprint Wizard" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE, wxT( "DIALOG_IPC_FOOTPRINT_WIZARD" ) )
{
    m_model = IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::CHIP );

    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    m_book = new wxSimplebook( this, wxID_ANY );
    m_book->SetMinSize( wxSize( 800, 500 ) );

    m_book->AddPage( makeWelcomePage(), _( "Welcome" ) );
    m_book->AddPage( makeComponentTypePage(), _( "Select Component Type" ) );
    m_book->AddPage( makeDimensionsPage(), _( "Dimensions" ) );
    m_book->AddPage( makeOptionsPage(), _( "Options" ) );
    m_book->AddPage( makePreviewPage(), _( "Preview" ) );

    mainSizer->Add( m_book, 1, wxEXPAND | wxALL, 8 );
    mainSizer->Add( new wxStaticLine( this ), 0, wxEXPAND | wxLEFT | wxRIGHT, 8 );

    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );

    m_back = new wxButton( this, wxID_ANY, _( "< Back" ) );
    m_next = new wxButton( this, wxID_ANY, _( "Next >" ) );

    buttons->Add( new wxButton( this, wxID_CANCEL, _( "Cancel" ) ), 0, wxRIGHT, 8 );
    buttons->AddStretchSpacer( 1 );
    buttons->Add( m_back, 0, wxRIGHT, 8 );
    buttons->Add( m_next, 0 );
    mainSizer->Add( buttons, 0, wxEXPAND | wxALL, 8 );

    SetSizer( mainSizer );
    SetEscapeId( wxID_CANCEL );

    m_back->Bind( wxEVT_BUTTON, &DIALOG_IPC_FOOTPRINT_WIZARD::onBack, this );
    m_next->Bind( wxEVT_BUTTON, &DIALOG_IPC_FOOTPRINT_WIZARD::onNext, this );

    mainSizer->SetSizeHints( this );
    Centre();

    goToPage( PAGE_WELCOME );
}


wxPanel* DIALOG_IPC_FOOTPRINT_WIZARD::makeWelcomePage()
{
    wxPanel*    page = new wxPanel( m_book );
    wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );

    wxStaticText* title = new wxStaticText( page, wxID_ANY, _( "Welcome to the IPC Compliant Footprint Wizard" ) );
    wxFont        font = title->GetFont();
    font.SetWeight( wxFONTWEIGHT_BOLD );
    font.SetPointSize( font.GetPointSize() + 3 );
    title->SetFont( font );

    sizer->Add( title, 0, wxALL, 16 );
    sizer->Add( wrappedText( page,
                             _( "This wizard makes a footprint for a package from the dimensions in its datasheet, "
                                "following the IPC-7351 land pattern standard: each pad is sized from the toleranced "
                                "lead dimensions so that the solder joint has the toe, heel and side fillets the "
                                "density level asks for, with the courtyard, silkscreen and fabrication outlines "
                                "drawn around them." ),
                             700 ),
                0, wxLEFT | wxRIGHT | wxBOTTOM, 16 );
    sizer->Add( wrappedText( page,
                             _( "You will choose the type of component, enter its dimensions (every length is in "
                                "millimeters, with a minimum and a maximum), choose the density level, and look at the "
                                "result before the footprint is added to the open library." ),
                             700 ),
                0, wxLEFT | wxRIGHT | wxBOTTOM, 16 );
    sizer->Add( wrappedText( page, _( "Click Next to continue, or Cancel to leave the wizard." ), 700 ), 0,
                wxLEFT | wxRIGHT, 16 );

    page->SetSizer( sizer );
    return page;
}


wxPanel* DIALOG_IPC_FOOTPRINT_WIZARD::makeComponentTypePage()
{
    wxPanel*    page = new wxPanel( m_book );
    wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );

    sizer->Add( new wxStaticText( page, wxID_ANY, _( "Select the type of component to make a footprint for." ) ), 0,
                wxALL, 8 );

    wxBoxSizer* row = new wxBoxSizer( wxHORIZONTAL );

    m_familyList = new wxListCtrl( page, wxID_ANY, wxDefaultPosition, wxSize( 545, 300 ),
                                   wxLC_REPORT | wxLC_SINGLE_SEL | wxBORDER_SIMPLE );
    m_familyList->AppendColumn( _( "Name" ), wxLIST_FORMAT_LEFT, 90 );
    m_familyList->AppendColumn( _( "Description" ), wxLIST_FORMAT_LEFT, 255 );
    m_familyList->AppendColumn( _( "Included Packages" ), wxLIST_FORMAT_LEFT, 175 );

    long index = 0;

    for( const IPC_WIZARD_FAMILY& family : IpcWizardFamilies() )
    {
        m_familyList->InsertItem( index, fromStd( family.m_name ) );
        m_familyList->SetItem( index, 1, fromStd( family.m_description ) );
        m_familyList->SetItem( index, 2, fromStd( family.m_packages ) );
        ++index;
    }

    m_familyPicture = new IPC_PACKAGE_DIAGRAM( page, wxSize( 240, 240 ) );

    row->Add( m_familyList, 1, wxEXPAND | wxRIGHT, 10 );
    row->Add( m_familyPicture, 0, wxALIGN_TOP );
    sizer->Add( row, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    page->SetSizer( sizer );

    m_familyList->Bind( wxEVT_LIST_ITEM_SELECTED, &DIALOG_IPC_FOOTPRINT_WIZARD::onFamilySelected, this );
    m_familyList->Bind( wxEVT_LIST_ITEM_ACTIVATED, &DIALOG_IPC_FOOTPRINT_WIZARD::onFamilyActivated, this );

    m_familyList->SetItemState( 0, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                                wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED );
    return page;
}


wxPanel* DIALOG_IPC_FOOTPRINT_WIZARD::makeDimensionsPage()
{
    wxPanel* page = new wxPanel( m_book );
    m_dimensionsSizer = new wxBoxSizer( wxHORIZONTAL );

    m_dimensionFields = new wxPanel( page );
    m_dimensionFields->SetMinSize( wxSize( 450, 470 ) );

    wxBoxSizer* right = new wxBoxSizer( wxVERTICAL );

    m_dimensionsPicture = new IPC_PACKAGE_DIAGRAM( page, wxSize( 270, 270 ) );
    m_dimensionsError = new wxStaticText( page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 270, 90 ) );

    right->Add( m_dimensionsPicture, 0, wxBOTTOM, 6 );
    right->Add( m_dimensionsError, 0, wxEXPAND );

    m_dimensionsSizer->Add( m_dimensionFields, 1, wxEXPAND | wxALL, 8 );
    m_dimensionsSizer->Add( right, 0, wxALL, 8 );

    page->SetSizer( m_dimensionsSizer );
    return page;
}


wxPanel* DIALOG_IPC_FOOTPRINT_WIZARD::makeOptionsPage()
{
    wxPanel*    page = new wxPanel( m_book );
    wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );

    wxArrayString levels;
    levels.Add( _( "Least (Level C): the smallest land, for the densest boards" ) );
    levels.Add( _( "Nominal (Level B): the standard's default" ) );
    levels.Add( _( "Most (Level A): the largest land, for the most robust solder joint" ) );

    m_density = new wxRadioBox( page, wxID_ANY, _( "Density Level" ), wxDefaultPosition, wxDefaultSize, levels, 1,
                                wxRA_SPECIFY_COLS );
    m_density->SetSelection( 1 );
    sizer->Add( m_density, 0, wxEXPAND | wxALL, 8 );

    m_goals = new wxStaticText( page, wxID_ANY, wxEmptyString );
    sizer->Add( m_goals, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12 );

    wxFlexGridSizer* grid = new wxFlexGridSizer( 2, 8, 10 );

    grid->Add( new wxStaticText( page, wxID_ANY, _( "Fabrication tolerance F (mm)" ) ), 0, wxALIGN_CENTER_VERTICAL );
    m_fabrication = new wxTextCtrl( page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 90, -1 ) );
    grid->Add( m_fabrication );

    grid->Add( new wxStaticText( page, wxID_ANY, _( "Placement tolerance P (mm)" ) ), 0, wxALIGN_CENTER_VERTICAL );
    m_placement = new wxTextCtrl( page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 90, -1 ) );
    grid->Add( m_placement );

    m_overrideCourtyard = new wxCheckBox( page, wxID_ANY, _( "Courtyard excess (mm), instead of the level's" ) );
    grid->Add( m_overrideCourtyard, 0, wxALIGN_CENTER_VERTICAL );
    m_courtyardExcess = new wxTextCtrl( page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 90, -1 ) );
    grid->Add( m_courtyardExcess );

    grid->Add( new wxStaticText( page, wxID_ANY, _( "Footprint name" ) ), 0, wxALIGN_CENTER_VERTICAL );
    m_name = new wxTextCtrl( page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 380, -1 ) );
    grid->Add( m_name );

    sizer->Add( grid, 0, wxLEFT | wxRIGHT | wxTOP, 12 );

    m_optionsError = new wxStaticText( page, wxID_ANY, wxEmptyString );
    sizer->Add( m_optionsError, 0, wxALL, 12 );

    page->SetSizer( sizer );

    m_density->Bind( wxEVT_RADIOBOX, &DIALOG_IPC_FOOTPRINT_WIZARD::onDensityChanged, this );
    m_overrideCourtyard->Bind( wxEVT_CHECKBOX, &DIALOG_IPC_FOOTPRINT_WIZARD::onOptionChanged, this );
    m_name->Bind( wxEVT_TEXT, &DIALOG_IPC_FOOTPRINT_WIZARD::onNameTyped, this );
    return page;
}


wxPanel* DIALOG_IPC_FOOTPRINT_WIZARD::makePreviewPage()
{
    wxPanel*    page = new wxPanel( m_book );
    wxBoxSizer* sizer = new wxBoxSizer( wxHORIZONTAL );

    m_previewPicture = new IPC_PACKAGE_DIAGRAM( page, wxSize( 420, 400 ) );
    m_previewText = new wxStaticText( page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize( 290, 400 ) );

    sizer->Add( m_previewPicture, 0, wxALL, 8 );
    sizer->Add( m_previewText, 1, wxALL, 8 );

    page->SetSizer( sizer );
    return page;
}


void DIALOG_IPC_FOOTPRINT_WIZARD::goToPage( int aPage )
{
    m_page = aPage;
    enterPage( aPage );

    m_book->ChangeSelection( aPage );
    m_back->Enable( aPage > PAGE_WELCOME );
    m_next->SetLabel( aPage == PAGE_PREVIEW ? _( "Finish" ) : _( "Next >" ) );
    m_next->Enable( true );
    Layout();
}


void DIALOG_IPC_FOOTPRINT_WIZARD::enterPage( int aPage )
{
    switch( aPage )
    {
    case PAGE_COMPONENT_TYPE:
    {
        const std::vector<IPC_WIZARD_FAMILY>& families = IpcWizardFamilies();

        for( size_t i = 0; i < families.size(); ++i )
        {
            if( families[i].m_family == m_model.m_family )
                m_familyList->SetItemState( static_cast<long>( i ), wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED );
        }

        m_familyPicture->ShowFamily( m_model.m_family, false );
        break;
    }

    case PAGE_DIMENSIONS:
        rebuildDimensions();
        break;

    case PAGE_OPTIONS:
    {
        const LAND_PATTERN_OPTIONS& options = m_model.m_options;

        m_density->SetSelection( static_cast<int>( options.m_density ) );
        m_fabrication->SetValue( formatNumber( options.m_process.m_fabrication ) );
        m_placement->SetValue( formatNumber( options.m_process.m_placement ) );

        const FILLET_GOALS goals = GetFilletGoals( styleOf( m_model ), options.m_density );

        m_overrideCourtyard->SetValue( options.m_overrideCourtyardExcess );
        m_courtyardExcess->SetValue( formatNumber( options.m_overrideCourtyardExcess ? options.m_courtyardExcess
                                                                                     : goals.m_courtyardExcess ) );

        m_nameTyped = !m_model.m_nameOverride.empty();
        m_name->ChangeValue( fromStd( m_nameTyped ? m_model.m_nameOverride : std::string() ) );
        updateAutomaticName();

        m_optionsError->SetLabel( wxEmptyString );
        updateGoals();
        break;
    }

    case PAGE_PREVIEW:
        updatePreview();
        break;

    default: break;
    }
}


bool DIALOG_IPC_FOOTPRINT_WIZARD::leavePage( int aPage, bool aValidate )
{
    switch( aPage )
    {
    case PAGE_COMPONENT_TYPE:
    {
        long selected = m_familyList->GetNextItem( -1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED );

        if( selected < 0 )
            return !aValidate;

        const PACKAGE_FAMILY family = IpcWizardFamilies()[selected].m_family;

        if( family != m_model.m_family )
        {
            const LAND_PATTERN_OPTIONS options = m_model.m_options;

            m_model = IPC_WIZARD_MODEL::ForFamily( family );
            m_model.m_options = options;
        }

        return true;
    }

    case PAGE_DIMENSIONS:
    {
        wxString error;

        if( !transferDimensions( error ) )
        {
            m_dimensionsError->SetLabel( error );
            m_dimensionsError->Wrap( 260 );
            return !aValidate;
        }

        const std::vector<std::string> problems = m_model.Validate();

        if( !problems.empty() )
        {
            m_dimensionsError->SetLabel( fromStd( problems.front() ) );
            m_dimensionsError->Wrap( 260 );
            return !aValidate;
        }

        m_dimensionsError->SetLabel( wxEmptyString );
        return true;
    }

    case PAGE_OPTIONS:
    {
        double fabrication = 0.0;
        double placement = 0.0;
        double excess = 0.0;

        if( !readNumber( m_fabrication, fabrication ) || !readNumber( m_placement, placement ) )
        {
            m_optionsError->SetLabel( _( "The tolerances are numbers, in millimeters." ) );
            return !aValidate;
        }

        const bool overrideExcess = m_overrideCourtyard->GetValue();

        if( overrideExcess && !readNumber( m_courtyardExcess, excess ) )
        {
            m_optionsError->SetLabel( _( "The courtyard excess is a number, in millimeters." ) );
            return !aValidate;
        }

        m_model.m_options.m_density = static_cast<DENSITY_LEVEL>( m_density->GetSelection() );
        m_model.m_options.m_process.m_fabrication = fabrication;
        m_model.m_options.m_process.m_placement = placement;
        m_model.m_options.m_overrideCourtyardExcess = overrideExcess;
        m_model.m_options.m_courtyardExcess = excess;

        const std::string typed = toStd( m_name->GetValue().Trim().Trim( false ) );

        m_model.m_nameOverride = m_nameTyped && !typed.empty() ? typed : std::string();

        const std::vector<std::string> problems = m_model.Validate();

        if( !problems.empty() )
        {
            m_optionsError->SetLabel( fromStd( problems.front() ) );
            return !aValidate;
        }

        m_optionsError->SetLabel( wxEmptyString );
        return true;
    }

    default: return true;
    }
}


void DIALOG_IPC_FOOTPRINT_WIZARD::onNext( wxCommandEvent& )
{
    if( !leavePage( m_page, true ) )
        return;

    if( m_page == PAGE_PREVIEW )
    {
        m_pattern = m_model.Build();
        EndModal( wxID_OK );
        return;
    }

    goToPage( m_page + 1 );
}


void DIALOG_IPC_FOOTPRINT_WIZARD::onBack( wxCommandEvent& )
{
    if( m_page > PAGE_WELCOME )
    {
        leavePage( m_page, false );
        goToPage( m_page - 1 );
    }
}


void DIALOG_IPC_FOOTPRINT_WIZARD::onFamilySelected( wxListEvent& aEvent )
{
    const long index = aEvent.GetIndex();

    if( index >= 0 && index < static_cast<long>( IpcWizardFamilies().size() ) )
        m_familyPicture->ShowFamily( IpcWizardFamilies()[index].m_family, false );
}


void DIALOG_IPC_FOOTPRINT_WIZARD::onFamilyActivated( wxListEvent& )
{
    wxCommandEvent next;
    onNext( next );
}


void DIALOG_IPC_FOOTPRINT_WIZARD::onDensityChanged( wxCommandEvent& )
{
    m_model.m_options.m_density = static_cast<DENSITY_LEVEL>( m_density->GetSelection() );

    if( !m_overrideCourtyard->GetValue() )
    {
        const FILLET_GOALS goals = GetFilletGoals( styleOf( m_model ), m_model.m_options.m_density );
        m_courtyardExcess->SetValue( formatNumber( goals.m_courtyardExcess ) );
    }

    updateGoals();
    updateAutomaticName();
}


void DIALOG_IPC_FOOTPRINT_WIZARD::onOptionChanged( wxCommandEvent& )
{
    m_courtyardExcess->Enable( m_overrideCourtyard->GetValue() );
}


void DIALOG_IPC_FOOTPRINT_WIZARD::onNameTyped( wxCommandEvent& )
{
    m_nameTyped = true;
}


void DIALOG_IPC_FOOTPRINT_WIZARD::updateAutomaticName()
{
    if( m_nameTyped )
        return;

    // The name the land pattern generates at the level chosen: it carries the level when it is not the nominal one
    IPC_WIZARD_MODEL automatic = m_model;

    automatic.m_nameOverride.clear();
    automatic.m_options.m_density = static_cast<DENSITY_LEVEL>( m_density->GetSelection() );

    m_name->ChangeValue( fromStd( automatic.Build().m_name ) );
}


void DIALOG_IPC_FOOTPRINT_WIZARD::updateGoals()
{
    const LEAD_STYLE   style = styleOf( m_model );
    const FILLET_GOALS goals = GetFilletGoals( style, m_model.m_options.m_density );

    m_goals->SetLabel( wxString::Format( _( "Fillet goals at this level: toe %s mm, heel %s mm, side %s mm, "
                                            "courtyard excess %s mm." ),
                                         formatNumber( goals.m_toe ), formatNumber( goals.m_heel ),
                                         formatNumber( goals.m_side ), formatNumber( goals.m_courtyardExcess ) ) );
    m_courtyardExcess->Enable( m_overrideCourtyard->GetValue() );
}


void DIALOG_IPC_FOOTPRINT_WIZARD::updatePreview()
{
    const LAND_PATTERN pattern = m_model.Build();

    m_previewPicture->ShowLandPattern( pattern );

    int    signalPads = 0;
    double padWidth = 0.0;
    double padHeight = 0.0;

    for( const LAND_PAD& pad : pattern.m_pads )
    {
        if( pad.m_kind == LAND_PAD::KIND::SIGNAL )
        {
            if( signalPads == 0 )
            {
                padWidth = pad.m_width;
                padHeight = pad.m_height;
            }

            ++signalPads;
        }
    }

    double minX, minY, maxX, maxY;
    LAND_PATTERN::Bounds( pattern.m_courtyard, minX, minY, maxX, maxY );

    wxString text;
    text << _( "Footprint" ) << wxS( "\n" ) << fromStd( pattern.m_name ) << wxS( "\n\n" );
    text << wxString::Format( _( "Density level: %s" ), fromStd( DensityName( m_model.m_options.m_density ) ) )
         << wxS( "\n" );
    text << wxString::Format( _( "Pads: %d" ), signalPads ) << wxS( "\n" );
    text << wxString::Format( _( "First pad: %s x %s mm" ), formatNumber( padWidth ), formatNumber( padHeight ) )
         << wxS( "\n" );
    text << wxString::Format( _( "Courtyard: %s x %s mm" ), formatNumber( maxX - minX ), formatNumber( maxY - minY ) )
         << wxS( "\n\n" );
    text << _( "Finish adds this footprint to the open library." );

    m_previewText->SetLabel( text );
    m_previewText->Wrap( 280 );
}


bool DIALOG_IPC_FOOTPRINT_WIZARD::readNumber( wxTextCtrl* aField, double& aValue ) const
{
    wxString text = aField->GetValue().Trim().Trim( false );
    text.Replace( wxS( "," ), wxS( "." ) );

    return !text.IsEmpty() && text.ToCDouble( &aValue );
}


wxTextCtrl* DIALOG_IPC_FOOTPRINT_WIZARD::addNumberField( const wxString& aLabel, double aValue )
{
    return addTextField( aLabel, formatNumber( aValue ) );
}


wxTextCtrl* DIALOG_IPC_FOOTPRINT_WIZARD::addTextField( const wxString& aLabel, const wxString& aValue )
{
    wxSizer* grid = m_dimensionFields->GetSizer();

    grid->Add( new wxStaticText( m_dimensionFields, wxID_ANY, aLabel ), 0, wxALIGN_CENTER_VERTICAL );

    wxTextCtrl* field = new wxTextCtrl( m_dimensionFields, wxID_ANY, aValue, wxDefaultPosition, wxSize( 100, -1 ) );
    grid->Add( field );
    grid->AddSpacer( 0 );
    return field;
}


void DIALOG_IPC_FOOTPRINT_WIZARD::addDimensionRow( const wxString& aLabel, TOLERANCED_VALUE* aValue, bool aRange )
{
    wxSizer* grid = m_dimensionFields->GetSizer();

    DIMENSION_ROW row;
    row.m_value = aValue;
    row.m_label = aLabel;

    grid->Add( new wxStaticText( m_dimensionFields, wxID_ANY, aLabel ), 0, wxALIGN_CENTER_VERTICAL );

    row.m_min = new wxTextCtrl( m_dimensionFields, wxID_ANY, formatNumber( aValue->m_min ), wxDefaultPosition,
                                wxSize( 100, -1 ) );
    row.m_max = new wxTextCtrl( m_dimensionFields, wxID_ANY, formatNumber( aValue->m_max ), wxDefaultPosition,
                                wxSize( 100, -1 ) );

    grid->Add( row.m_min );
    grid->Add( row.m_max );

    m_rows.push_back( row );
    (void) aRange;
}


void DIALOG_IPC_FOOTPRINT_WIZARD::rebuildDimensions()
{
    m_rows.clear();
    m_chipType = m_chipSize = nullptr;
    m_imperialCode = m_metricCode = m_packageName = m_pinsAcross = m_pinsDown = m_pitch = nullptr;
    m_exposedPad = nullptr;
    m_exposedPadX = m_exposedPadY = nullptr;

    m_dimensionFields->DestroyChildren();

    wxFlexGridSizer* grid = new wxFlexGridSizer( 3, 4, 10 );
    m_dimensionFields->SetSizer( grid );

    auto heading = [&]( const wxString& aText )
    {
        wxStaticText* text = new wxStaticText( m_dimensionFields, wxID_ANY, aText );
        wxFont        font = text->GetFont();
        font.SetWeight( wxFONTWEIGHT_BOLD );
        text->SetFont( font );
        grid->Add( text );
    };

    if( m_model.m_family == PACKAGE_FAMILY::CHIP )
    {
        grid->Add( new wxStaticText( m_dimensionFields, wxID_ANY, _( "Component" ) ), 0, wxALIGN_CENTER_VERTICAL );
        m_chipType = new wxChoice( m_dimensionFields, wxID_ANY );
        m_chipType->Append( _( "Resistor" ) );
        m_chipType->Append( _( "Capacitor" ) );
        m_chipType->SetSelection( m_model.m_chip.m_prefix == "C" ? 1 : 0 );
        grid->Add( m_chipType );
        grid->AddSpacer( 0 );

        grid->Add( new wxStaticText( m_dimensionFields, wxID_ANY, _( "Size" ) ), 0, wxALIGN_CENTER_VERTICAL );
        m_chipSize = new wxChoice( m_dimensionFields, wxID_ANY );

        const std::vector<CHIP_SIZE> sizes = ChipSizes( m_model.m_chip.m_prefix[0] );
        int                          selected = -1;

        for( size_t i = 0; i < sizes.size(); ++i )
        {
            m_chipSize->Append( wxString::Format( wxS( "%s (%s metric)" ), sizes[i].m_imperial, sizes[i].m_metric ) );

            if( m_model.m_chip.m_imperialCode == sizes[i].m_imperial )
                selected = static_cast<int>( i );
        }

        m_chipSize->SetSelection( selected );
        grid->Add( m_chipSize );
        grid->AddSpacer( 0 );

        m_chipType->Bind( wxEVT_CHOICE, &DIALOG_IPC_FOOTPRINT_WIZARD::onChipType, this );
        m_chipSize->Bind( wxEVT_CHOICE, &DIALOG_IPC_FOOTPRINT_WIZARD::onChipSize, this );

        m_imperialCode = addTextField( _( "Size code (imperial)" ), fromStd( m_model.m_chip.m_imperialCode ) );
        m_metricCode = addTextField( _( "Size code (metric)" ), fromStd( m_model.m_chip.m_metricCode ) );

        grid->AddSpacer( 0 );
        heading( _( "Minimum (mm)" ) );
        heading( _( "Maximum (mm)" ) );

        addDimensionRow( _( "L  Body length" ), &m_model.m_chip.m_bodyLength );
        addDimensionRow( _( "W  Body width" ), &m_model.m_chip.m_bodyWidth );
        addDimensionRow( _( "T  Terminal length" ), &m_model.m_chip.m_terminalLength );
    }
    else
    {
        LEADED_SPEC& spec = m_model.m_leaded;

        m_packageName = addTextField( _( "Package" ), fromStd( spec.m_package ) );

        if( m_model.m_family == PACKAGE_FAMILY::SOIC )
        {
            m_pinsDown = addTextField( _( "Pins on each side" ), wxString::Format( wxS( "%d" ), spec.m_pinsY ) );
        }
        else
        {
            m_pinsAcross = addTextField( _( "Pins on the top and the bottom" ),
                                         wxString::Format( wxS( "%d" ), spec.m_pinsX ) );
            m_pinsDown = addTextField( _( "Pins on the left and the right" ),
                                       wxString::Format( wxS( "%d" ), spec.m_pinsY ) );
        }

        m_pitch = addNumberField( _( "e  Pitch (mm)" ), spec.m_pitch );

        grid->AddSpacer( 0 );
        heading( _( "Minimum (mm)" ) );
        heading( _( "Maximum (mm)" ) );

        addDimensionRow( _( "D  Body length" ), &spec.m_bodyY );
        addDimensionRow( _( "E1  Body width" ), &spec.m_bodyX );

        if( m_model.m_family != PACKAGE_FAMILY::QFN )
        {
            addDimensionRow( _( "E  Lead span across" ), &spec.m_overallX );

            if( m_model.m_family == PACKAGE_FAMILY::QFP )
                addDimensionRow( _( "D1  Lead span down" ), &spec.m_overallY );
        }

        addDimensionRow( _( "L  Lead length" ), &spec.m_leadLength );
        addDimensionRow( _( "b  Lead width" ), &spec.m_leadWidth );

        if( m_model.m_family == PACKAGE_FAMILY::QFN )
        {
            m_exposedPad = new wxCheckBox( m_dimensionFields, wxID_ANY, _( "Exposed pad" ) );
            m_exposedPad->SetValue( spec.m_hasExposedPad );
            grid->Add( m_exposedPad );
            grid->AddSpacer( 0 );
            grid->AddSpacer( 0 );

            m_exposedPadX = addNumberField( _( "D2  Exposed pad across" ), spec.m_exposedPadX );
            m_exposedPadY = addNumberField( _( "E2  Exposed pad down" ), spec.m_exposedPadY );
        }
    }

    m_dimensionsPicture->ShowFamily( m_model.m_family, true );
    m_dimensionsError->SetLabel( wxEmptyString );

    m_dimensionFields->Layout();
    m_dimensionsSizer->Layout();
}


void DIALOG_IPC_FOOTPRINT_WIZARD::showChipSize( int aIndex )
{
    const std::vector<CHIP_SIZE> sizes = ChipSizes( m_model.m_chip.m_prefix[0] );

    if( aIndex < 0 || aIndex >= static_cast<int>( sizes.size() ) )
        return;

    const CHIP_SIZE& size = sizes[aIndex];

    m_model.m_chip.m_imperialCode = size.m_imperial;
    m_model.m_chip.m_metricCode = size.m_metric;
    m_model.m_chip.m_bodyLength = size.m_bodyLength;
    m_model.m_chip.m_bodyWidth = size.m_bodyWidth;
    m_model.m_chip.m_terminalLength = size.m_terminalLength;

    m_imperialCode->SetValue( fromStd( m_model.m_chip.m_imperialCode ) );
    m_metricCode->SetValue( fromStd( m_model.m_chip.m_metricCode ) );

    for( const DIMENSION_ROW& row : m_rows )
    {
        row.m_min->SetValue( formatNumber( row.m_value->m_min ) );
        row.m_max->SetValue( formatNumber( row.m_value->m_max ) );
    }
}


void DIALOG_IPC_FOOTPRINT_WIZARD::onChipType( wxCommandEvent& )
{
    const std::string code = m_model.m_chip.m_imperialCode;

    m_model.m_chip.m_prefix = m_chipType->GetSelection() == 1 ? "C" : "R";

    const std::vector<CHIP_SIZE> sizes = ChipSizes( m_model.m_chip.m_prefix[0] );
    int                          selected = 0;

    m_chipSize->Clear();

    for( size_t i = 0; i < sizes.size(); ++i )
    {
        m_chipSize->Append( wxString::Format( wxS( "%s (%s metric)" ), sizes[i].m_imperial, sizes[i].m_metric ) );

        if( code == sizes[i].m_imperial )
            selected = static_cast<int>( i );
    }

    m_chipSize->SetSelection( selected );
    showChipSize( selected );
}


void DIALOG_IPC_FOOTPRINT_WIZARD::onChipSize( wxCommandEvent& )
{
    showChipSize( m_chipSize->GetSelection() );
}


bool DIALOG_IPC_FOOTPRINT_WIZARD::transferDimensions( wxString& aError )
{
    for( const DIMENSION_ROW& row : m_rows )
    {
        TOLERANCED_VALUE value;

        if( !readNumber( row.m_min, value.m_min ) || !readNumber( row.m_max, value.m_max ) )
        {
            aError = wxString::Format( _( "Enter a number, in millimeters, for the minimum and the maximum of %s." ),
                                       row.m_label );
            return false;
        }

        if( value.m_min > value.m_max )
        {
            aError = wxString::Format( _( "%s: the minimum is bigger than the maximum." ), row.m_label );
            return false;
        }

        value.m_nominal = ( value.m_min + value.m_max ) / 2.0;
        *row.m_value = value;
    }

    if( m_model.m_family == PACKAGE_FAMILY::CHIP )
    {
        m_model.m_chip.m_imperialCode = toStd( m_imperialCode->GetValue().Trim().Trim( false ) );
        m_model.m_chip.m_metricCode = toStd( m_metricCode->GetValue().Trim().Trim( false ) );
        m_model.m_chip.m_prefix = m_chipType->GetSelection() == 1 ? "C" : "R";
        return true;
    }

    LEADED_SPEC& spec = m_model.m_leaded;

    spec.m_package = toStd( m_packageName->GetValue().Trim().Trim( false ) );

    if( !readNumber( m_pitch, spec.m_pitch ) )
    {
        aError = _( "Enter a number, in millimeters, for the pitch e." );
        return false;
    }

    auto readCount = [&]( wxTextCtrl* aField, int& aCount )
    {
        long count = 0;

        if( !aField->GetValue().Trim().Trim( false ).ToLong( &count ) || count < 0 || count >= 1000 )
            return false;

        aCount = static_cast<int>( count );
        return true;
    };

    if( m_model.m_family == PACKAGE_FAMILY::SOIC )
    {
        spec.m_pinsX = 0;

        if( !readCount( m_pinsDown, spec.m_pinsY ) )
        {
            aError = _( "Enter the number of pins on each side, a whole number." );
            return false;
        }

        // A dual package has the same lead span down as across
        spec.m_overallY = spec.m_overallX;
    }
    else if( !readCount( m_pinsAcross, spec.m_pinsX ) || !readCount( m_pinsDown, spec.m_pinsY ) )
    {
        aError = _( "Enter the number of pins on each side, a whole number." );
        return false;
    }

    if( m_model.m_family == PACKAGE_FAMILY::QFN )
    {
        spec.m_hasExposedPad = m_exposedPad->GetValue();

        if( spec.m_hasExposedPad
            && ( !readNumber( m_exposedPadX, spec.m_exposedPadX ) || !readNumber( m_exposedPadY, spec.m_exposedPadY ) ) )
        {
            aError = _( "Enter the size of the exposed pad, in millimeters." );
            return false;
        }
    }

    spec.m_family = m_model.m_family;
    return true;
}
