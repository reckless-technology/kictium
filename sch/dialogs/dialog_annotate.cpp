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


#include "dialog_annotate.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/checklst.h>
#include <wx/choice.h>
#include <wx/filedlg.h>
#include <wx/ffile.h>
#include <wx/display.h>
#include <wx/listctrl.h>
#include <wx/msgdlg.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/valtext.h>

#include <confirm.h>
#include <dialogs/dialog_change_order.h>
#include <eco/eco_change_order.h>
#include <project.h>
#include <sch_edit_frame.h>
#include <schematic.h>
#include <tool/tool_manager.h>
#include <tools/sch_editor_control.h>
#include <widgets/processing_order_picture.h>


namespace
{
/// The four processing orders as the dialog lists them: the order, its caption and the picture's direction.
struct ORDER_ROW
{
    ANNOTATE_ORDER_T order;
    const wxChar*    label;
    bool             areColumns;
    bool             isVisitedTowardsHigh;
    bool             isArrowTowardsHigh;
};

const ORDER_ROW ORDER_ROWS[] = {
    { SORT_BY_X_POSITION_UP, wxT( "Up Then Across" ), true, true, false },
    { SORT_BY_X_POSITION, wxT( "Down Then Across" ), true, true, true },
    { SORT_BY_Y_POSITION_UP, wxT( "Across Then Up" ), false, false, true },
    { SORT_BY_Y_POSITION, wxT( "Across Then Down" ), false, true, true },
};

const int ACCEPT_BUTTON_ID = wxID_HIGHEST + 1;
const int UPDATE_BUTTON_ID = wxID_HIGHEST + 2;
const int RESET_ALL_BUTTON_ID = wxID_HIGHEST + 3;
const int RESET_DUPLICATES_BUTTON_ID = wxID_HIGHEST + 4;
const int BACK_ANNOTATE_BUTTON_ID = wxID_HIGHEST + 5;


/// The options the project remembers, for Annotate Quietly and as the dialog's start.
SCH_ANNOTATE_OPTIONS rememberedOptions( SCH_EDIT_FRAME* aFrame )
{
    const SCHEMATIC_SETTINGS& settings = aFrame->Schematic().Settings();
    SCH_ANNOTATE_OPTIONS      options;

    options.m_order = static_cast<ANNOTATE_ORDER_T>( settings.m_AnnotateSortOrder );

    if( options.m_order == UNSORTED )
        options.m_order = SORT_BY_Y_POSITION;

    options.m_numbering = static_cast<ANNOTATE_ALGO_T>( settings.m_AnnotateMethod );
    options.m_startIndex = settings.m_AnnotateStartNum + 1; // the project keeps the number before the first

    std::vector<KIID_PATH> hierarchy;

    for( const SCH_SHEET_PATH& path : aFrame->Schematic().Hierarchy() )
        hierarchy.push_back( path.Path() );

    options.m_ignoredSheets = IgnoredSheetsFromProject( settings.m_AnnotateIgnoredSheets, hierarchy );
    options.m_isByDesignatorLocation = settings.m_AnnotateByDesignatorLocation;
    options.m_packageCompletion =
            static_cast<PACKAGE_COMPLETION>( std::clamp( settings.m_AnnotateCompletePackages, 0, 2 ) );

    options.m_sheetStartIndexes = SheetStartIndexesFromProject( settings.m_AnnotateSheetStartIndexes, hierarchy );
    return options;
}
} // namespace


DIALOG_ANNOTATE::DIALOG_ANNOTATE( SCH_EDIT_FRAME* aParent, const wxString& aMessage ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Annotate" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER, wxT( "DIALOG_ANNOTATE" ) ),
        m_frame( aParent )
{
    wxFlexGridSizer* mainSizer = new wxFlexGridSizer( 1, 0, 0 );
    mainSizer->AddGrowableCol( 0 );
    m_mainSizer = mainSizer;

    if( !aMessage.IsEmpty() )
        mainSizer->Add( new wxStaticText( this, wxID_ANY, aMessage ), 0, wxALL, 8 );

    wxBoxSizer* topSizer = new wxBoxSizer( wxHORIZONTAL );

    // The processing order, one picture each
    wxStaticBoxSizer* orderSizer = new wxStaticBoxSizer( wxVERTICAL, this, _( "Order of Processing" ) );
    wxStaticBox*      orderBox = orderSizer->GetStaticBox();
    wxFlexGridSizer*  orderGrid = new wxFlexGridSizer( 0, 2, 4, 12 );

    orderGrid->AddGrowableCol( 0 );

    for( int row = 0; row < ORDER_COUNT; ++row )
    {
        m_orderButtons[row] = new wxRadioButton( orderBox, wxID_ANY, wxGetTranslation( ORDER_ROWS[row].label ),
                                                 wxDefaultPosition, wxDefaultSize, row == 0 ? wxRB_GROUP : 0 );

        wxStaticBitmap* picture = new wxStaticBitmap(
                orderBox, wxID_ANY,
                MakeProcessingOrderPicture( orderBox, ORDER_ROWS[row].areColumns, ORDER_ROWS[row].isVisitedTowardsHigh,
                                            ORDER_ROWS[row].isArrowTowardsHigh ) );

        orderGrid->Add( m_orderButtons[row], 1, wxALIGN_CENTER_VERTICAL );
        orderGrid->Add( picture, 0, wxALIGN_CENTER_VERTICAL );
    }

    orderSizer->Add( orderGrid, 1, wxEXPAND | wxALL, 5 );

    // Where a symbol is taken to be: Altium's "by part location" or "by designator location" (#230)
    wxBoxSizer* locationSizer = new wxBoxSizer( wxHORIZONTAL );
    locationSizer->Add( new wxStaticText( orderBox, wxID_ANY, _( "Location of:" ) ), 0,
                        wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    m_location = new wxChoice( orderBox, wxID_ANY );
    m_location->Append( _( "Part" ) );
    m_location->Append( _( "Designator" ) );
    locationSizer->Add( m_location, 1, wxEXPAND );
    orderSizer->Add( locationSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5 );

    topSizer->Add( orderSizer, 0, wxEXPAND | wxRIGHT, 8 );

    // The numbering and what is left alone
    wxBoxSizer* rightSizer = new wxBoxSizer( wxVERTICAL );

    wxStaticBoxSizer* numberingSizer = new wxStaticBoxSizer( wxVERTICAL, this, _( "Numbering" ) );
    wxStaticBox*      numberingBox = numberingSizer->GetStaticBox();
    wxFlexGridSizer*  numberingGrid = new wxFlexGridSizer( 0, 2, 4, 6 );

    numberingGrid->AddGrowableCol( 1 );
    numberingGrid->Add( new wxStaticText( numberingBox, wxID_ANY, _( "Start index:" ) ), 0, wxALIGN_CENTER_VERTICAL );
    m_startIndex = new wxTextCtrl( numberingBox, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0,
                                   wxTextValidator( wxFILTER_DIGITS ) );
    numberingGrid->Add( m_startIndex, 1, wxEXPAND );

    numberingGrid->Add( new wxStaticText( numberingBox, wxID_ANY, _( "Number sheets:" ) ), 0, wxALIGN_CENTER_VERTICAL );
    m_numbering = new wxChoice( numberingBox, wxID_ANY );
    m_numbering->Append( _( "Continuously" ) );
    m_numbering->Append( _( "From the sheet number x 100" ) );
    m_numbering->Append( _( "From the sheet number x 1000" ) );
    numberingGrid->Add( m_numbering, 1, wxEXPAND );

    // In PACKAGE_COMPLETION's order
    numberingGrid->Add( new wxStaticText( numberingBox, wxID_ANY, _( "Complete existing packages:" ) ), 0,
                        wxALIGN_CENTER_VERTICAL );
    m_packageCompletion = new wxChoice( numberingBox, wxID_ANY );
    m_packageCompletion->Append( _( "None" ) );
    m_packageCompletion->Append( _( "Per Sheet" ) );
    m_packageCompletion->Append( _( "Whole Project" ) );
    m_packageCompletion->SetToolTip( _( "Which packages already holding an annotated unit a new unit may join: none, "
                                        "only those wholly on its sheet, or any in the project." ) );
    numberingGrid->Add( m_packageCompletion, 1, wxEXPAND );

    numberingSizer->Add( numberingGrid, 0, wxEXPAND | wxALL, 4 );

    m_protectLocked = new wxCheckBox( numberingBox, wxID_ANY, _( "Protect Locked Designators" ) );
    m_protectLocked->SetToolTip( _( "A locked symbol keeps its designator, and no other symbol takes it." ) );
    numberingSizer->Add( m_protectLocked, 0, wxALL, 4 );
    rightSizer->Add( numberingSizer, 0, wxEXPAND | wxBOTTOM, 8 );

    wxStaticBoxSizer* sheetSizer = new wxStaticBoxSizer( wxVERTICAL, this, _( "Schematic Sheets To Annotate" ) );

    m_sheets = new wxCheckListBox( sheetSizer->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize( -1, 90 ) );
    m_sheets->SetToolTip( _( "A sheet that is not ticked is left alone: its symbols keep their designators." ) );
    sheetSizer->Add( m_sheets, 1, wxEXPAND | wxALL, 4 );

    // Altium's per-sheet Start Index, for the sheet selected above; left blank, the numbering method's start
    wxBoxSizer* sheetStartSizer = new wxBoxSizer( wxHORIZONTAL );
    sheetStartSizer->Add( new wxStaticText( sheetSizer->GetStaticBox(), wxID_ANY, _( "Sheet start index:" ) ), 0,
                          wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    m_sheetStart = new wxTextCtrl( sheetSizer->GetStaticBox(), wxID_ANY, wxEmptyString, wxDefaultPosition,
                                   wxDefaultSize, 0, wxTextValidator( wxFILTER_DIGITS ) );
    m_sheetStart->SetToolTip( _( "The first number given on the selected sheet. It wins over the numbering method; "
                                 "left blank, the sheet starts where the method starts it." ) );
    sheetStartSizer->Add( m_sheetStart, 1, wxALIGN_CENTER_VERTICAL );
    sheetSizer->Add( sheetStartSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4 );

    wxButton* copyStarts = new wxButton( sheetSizer->GetStaticBox(), wxID_ANY, _( "Give Each Copy a Start" ) );
    copyStarts->SetToolTip( _( "Give each copy of a repeated sheet, with the sheets below it, a range of designators "
                               "of its own. Only the start indexes are filled in." ) );
    copyStarts->Bind( wxEVT_BUTTON,
                      [this]( wxCommandEvent& )
                      {
                          GiveEachCopyAStart();
                      } );
    sheetSizer->Add( copyStarts, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4 );
    rightSizer->Add( sheetSizer, 1, wxEXPAND );

    topSizer->Add( rightSizer, 1, wxEXPAND );
    m_sheetsRow = static_cast<int>( mainSizer->GetItemCount() );
    mainSizer->Add( topSizer, 0, wxEXPAND | wxALL, 8 );

    // The proposed change list
    wxStaticBoxSizer* listSizer = new wxStaticBoxSizer( wxVERTICAL, this, _( "Proposed Change List" ) );

    m_list = new wxListCtrl( listSizer->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize( 560, 190 ),
                             wxLC_REPORT | wxLC_SINGLE_SEL );
    m_list->AppendColumn( _( "Current Designator" ), wxLIST_FORMAT_LEFT, 150 );
    m_list->AppendColumn( _( "Proposed Designator" ), wxLIST_FORMAT_LEFT, 150 );
    m_list->AppendColumn( _( "Location of Part" ), wxLIST_FORMAT_LEFT, 240 );
    listSizer->Add( m_list, 1, wxEXPAND | wxALL, 4 );

    m_summary = new wxStaticText( listSizer->GetStaticBox(), wxID_ANY, wxEmptyString );
    listSizer->Add( m_summary, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6 );
    mainSizer->AddGrowableRow( mainSizer->GetItemCount(), 1 );
    mainSizer->Add( listSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    // The buttons
    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );

    buttons->Add( new wxButton( this, UPDATE_BUTTON_ID, _( "Update Changes List" ) ), 0, wxRIGHT, 6 );
    buttons->Add( new wxButton( this, RESET_ALL_BUTTON_ID, _( "Reset All" ) ), 0, wxRIGHT, 6 );
    buttons->Add( new wxButton( this, RESET_DUPLICATES_BUTTON_ID, _( "Reset Duplicates" ) ), 0, wxRIGHT, 6 );
    buttons->Add( new wxButton( this, BACK_ANNOTATE_BUTTON_ID, _( "Back Annotate..." ) ), 0, wxRIGHT, 6 );
    buttons->AddStretchSpacer();
    m_acceptButton = new wxButton( this, ACCEPT_BUTTON_ID, _( "Accept Changes (Create ECO)" ) );
    buttons->Add( m_acceptButton, 0, wxRIGHT, 6 );
    buttons->Add( new wxButton( this, wxID_CANCEL, _( "Close" ) ), 0 );
    mainSizer->Add( buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    SetSizer( mainSizer );
    finishDialogSettings();

    m_sheets->Bind( wxEVT_LISTBOX,
                    [this]( wxCommandEvent& )
                    {
                        showSheetStart();
                    } );

    m_sheetStart->Bind( wxEVT_TEXT,
                        [this]( wxCommandEvent& )
                        {
                            takeSheetStart();
                        } );

    // The hint shows the method's start, which follows the numbering
    m_numbering->Bind( wxEVT_CHOICE,
                       [this]( wxCommandEvent& aEvent )
                       {
                           showSheetStart();
                           aEvent.Skip();
                       } );

    Bind(
            wxEVT_BUTTON,
            [this]( wxCommandEvent& )
            {
                UpdateChangesList();
            },
            UPDATE_BUTTON_ID );
    Bind(
            wxEVT_BUTTON,
            [this]( wxCommandEvent& )
            {
                ResetAll();
            },
            RESET_ALL_BUTTON_ID );
    Bind(
            wxEVT_BUTTON,
            [this]( wxCommandEvent& )
            {
                ResetDuplicates();
            },
            RESET_DUPLICATES_BUTTON_ID );
    Bind(
            wxEVT_BUTTON,
            [this]( wxCommandEvent& )
            {
                backAnnotate();
            },
            BACK_ANNOTATE_BUTTON_ID );
    Bind(
            wxEVT_BUTTON,
            [this]( wxCommandEvent& )
            {
                AcceptChanges();
            },
            ACCEPT_BUTTON_ID );
}


DIALOG_ANNOTATE::~DIALOG_ANNOTATE()
{
    storeOptions();
}


bool DIALOG_ANNOTATE::TransferDataToWindow()
{
    const SCH_ANNOTATE_OPTIONS options = rememberedOptions( m_frame );

    for( int row = 0; row < ORDER_COUNT; ++row )
        m_orderButtons[row]->SetValue( ORDER_ROWS[row].order == options.m_order );

    m_numbering->SetSelection( std::clamp<int>( options.m_numbering, 0, 2 ) );
    m_location->SetSelection( options.m_isByDesignatorLocation ? 1 : 0 );
    m_packageCompletion->SetSelection( static_cast<int>( options.m_packageCompletion ) );
    m_startIndex->ChangeValue( wxString::Format( wxT( "%d" ), options.m_startIndex ) );
    m_protectLocked->SetValue( true );

    m_sheetPaths.clear();
    m_sheetNames.clear();
    m_sheetNumbers.clear();
    m_sheets->Clear();
    m_sheetStarts = options.m_sheetStartIndexes;
    m_repeatedSheetNames.clear();

    std::map<const SCH_SCREEN*, int> uses;

    for( const SCH_SHEET_PATH& path : m_frame->Schematic().Hierarchy() )
        uses[path.LastScreen()]++;

    for( const SCH_SHEET_PATH& path : m_frame->Schematic().Hierarchy() )
    {
        wxString name = path.PathHumanReadable( true, false );

        m_sheetPaths.push_back( path.Path() );
        m_sheetNames.push_back( name.IsEmpty() ? wxString( wxT( "/" ) ) : name );
        m_sheetNumbers.push_back( path.GetVirtualPageNumber() );

        if( uses[path.LastScreen()] > 1 )
            m_repeatedSheetNames[path.Path()] = m_sheetNames.back();

        int index = m_sheets->Append( sheetLabel( m_sheetPaths.size() - 1 ) );

        // A sheet left out last time is left out again (#230)
        m_sheets->Check( index, !options.m_ignoredSheets.contains( path.Path() ) );
    }

    if( m_sheets->GetCount() > 0 )
        m_sheets->SetSelection( 0 );

    showSheetStart();

    UpdateChangesList();
    return true;
}


SCH_ANNOTATE_OPTIONS DIALOG_ANNOTATE::ReadOptions() const
{
    SCH_ANNOTATE_OPTIONS options;

    for( int row = 0; row < ORDER_COUNT; ++row )
    {
        if( m_orderButtons[row]->GetValue() )
            options.m_order = ORDER_ROWS[row].order;
    }

    options.m_numbering = static_cast<ANNOTATE_ALGO_T>( std::max( 0, m_numbering->GetSelection() ) );
    options.m_packageCompletion =
            static_cast<PACKAGE_COMPLETION>( std::clamp( m_packageCompletion->GetSelection(), 0, 2 ) );

    long startIndex = 1;

    m_startIndex->GetValue().ToLong( &startIndex );
    options.m_startIndex = static_cast<int>( std::max( 0L, startIndex ) );
    options.m_isProtectingLocked = m_protectLocked->GetValue();
    options.m_isByDesignatorLocation = m_location->GetSelection() == 1;

    // Only the sheets still in the hierarchy
    for( const KIID_PATH& path : m_sheetPaths )
    {
        if( auto start = m_sheetStarts.find( path ); start != m_sheetStarts.end() )
            options.m_sheetStartIndexes[path] = start->second;
    }

    for( size_t index = 0; index < m_sheetPaths.size(); ++index )
    {
        if( !m_sheets->IsChecked( static_cast<unsigned>( index ) ) )
            options.m_ignoredSheets.insert( m_sheetPaths[index] );
    }

    return options;
}


bool DIALOG_ANNOTATE::Show( bool aShow )
{
    const bool isChanged = DIALOG_SHIM::Show( aShow );

    // A row's height is known only once the list is on screen
    if( aShow )
        CallAfter( &DIALOG_ANNOTATE::fitSheetList );

    return isChanged;
}


void DIALOG_ANNOTATE::fitSheetList()
{
    const int sheetCount = static_cast<int>( m_sheets->GetCount() );

    if( sheetCount == 0 )
        return;

    // Measured on the list itself: where the first row begins, and where the next one does
    const int clientHeight = m_sheets->GetClientSize().GetHeight();
    const int x = m_sheets->GetClientSize().GetWidth() / 2;
    int       top = 0;

    while( top < clientHeight && m_sheets->HitTest( wxPoint( x, top ) ) != 0 )
        ++top;

    int next = top;

    while( next < clientHeight && m_sheets->HitTest( wxPoint( x, next ) ) == 0 )
        ++next;

    const int pitch = next - top;

    if( top == clientHeight || pitch == 0 || ( sheetCount > 1 && next == clientHeight ) )
        return;

    // A hit test does not see the line the list draws around itself, at least a pixel above and below
    const int frame = 2 * std::max( top, 1 ) + m_sheets->GetSize().GetHeight() - clientHeight;
    int       rows = std::min( sheetCount, 10 );

    // A screen too low for the window takes rows away, down to three
    const wxRect screen = wxDisplay( this ).GetClientArea();
    const int    spare = screen.GetHeight() - GetSize().GetHeight() + m_sheets->GetSize().GetHeight() - frame;

    rows = std::min( rows, std::max( 3, spare / pitch ) );

    const int height = rows * pitch + frame;
    m_sheets->SetMinSize( wxSize( -1, height ) );

    // With sheets out of sight, a window made larger gives the list its share of the height
    if( rows < sheetCount && !m_mainSizer->IsRowGrowable( m_sheetsRow ) )
        m_mainSizer->AddGrowableRow( m_sheetsRow, 1 );

    growToContent();
}


void DIALOG_ANNOTATE::growToContent()
{
    SetMinSize( wxDefaultSize );
    SetMinSize( m_mainSizer->ComputeFittingWindowSize( this ) );

    // A window the user made larger stays as large
    wxSize size = GetSize();
    size.IncTo( GetMinSize() );
    SetSize( size );
    Layout();
}


wxString DIALOG_ANNOTATE::sheetLabel( size_t aIndex ) const
{
    auto start = m_sheetStarts.find( m_sheetPaths[aIndex] );

    if( start == m_sheetStarts.end() )
        return m_sheetNames[aIndex];

    return wxString::Format( _( "%s (from %d)" ), m_sheetNames[aIndex], start->second );
}


int DIALOG_ANNOTATE::methodStart( size_t aIndex ) const
{
    long startIndex = 1;
    m_startIndex->GetValue().ToLong( &startIndex );

    switch( m_numbering->GetSelection() )
    {
    case SHEET_NUMBER_X_100: return m_sheetNumbers[aIndex] * 100 + 1;
    case SHEET_NUMBER_X_1000: return m_sheetNumbers[aIndex] * 1000 + 1;
    default: return static_cast<int>( std::max( 1L, startIndex ) );
    }
}


void DIALOG_ANNOTATE::showSheetStart()
{
    const int selection = m_sheets->GetSelection();

    m_sheetStart->Enable( selection != wxNOT_FOUND );

    if( selection == wxNOT_FOUND )
    {
        m_sheetStart->ChangeValue( wxEmptyString );
        return;
    }

    const size_t index = static_cast<size_t>( selection );
    auto         start = m_sheetStarts.find( m_sheetPaths[index] );

    m_sheetStart->ChangeValue( start == m_sheetStarts.end() ? wxString()
                                                            : wxString::Format( wxT( "%d" ), start->second ) );
    m_sheetStart->SetHint( wxString::Format( wxT( "%d" ), methodStart( index ) ) );
}


void DIALOG_ANNOTATE::takeSheetStart()
{
    const int selection = m_sheets->GetSelection();

    if( selection == wxNOT_FOUND )
        return;

    const unsigned index = static_cast<unsigned>( selection );
    long           start = 0;

    if( m_sheetStart->GetValue().ToLong( &start ) && start >= 1 )
        m_sheetStarts[m_sheetPaths[index]] = static_cast<int>( start );
    else
        m_sheetStarts.erase( m_sheetPaths[index] );

    // Relabeling may clear the tick on some ports, so it is put back
    const bool isChecked = m_sheets->IsChecked( index );
    m_sheets->SetString( index, sheetLabel( index ) );
    m_sheets->Check( index, isChecked );
}


void DIALOG_ANNOTATE::GiveEachCopyAStart()
{
    const SCH_MODULE_STARTS proposal = ProposeModuleStarts( m_frame->Schematic(), ReadOptions() );

    if( !proposal.m_refusal.IsEmpty() )
    {
        DisplayInfoMessage( this, proposal.m_refusal );
        return;
    }

    m_sheetStarts = proposal.m_starts;

    for( unsigned index = 0; index < m_sheetPaths.size(); ++index )
    {
        // Relabeling may clear the tick on some ports, so it is put back
        const bool isChecked = m_sheets->IsChecked( index );
        m_sheets->SetString( index, sheetLabel( index ) );
        m_sheets->Check( index, isChecked );
    }

    showSheetStart();
    UpdateChangesList();

    if( proposal.m_isReplacing )
    {
        DisplayInfoMessage( this, _( "The starts which copies had could not stay, so every copy has a new one. "
                                     "Reset All and then Annotate to move the designators." ) );
    }
}


void DIALOG_ANNOTATE::storeOptions()
{
    SCHEMATIC_SETTINGS&        settings = m_frame->Schematic().Settings();
    const SCH_ANNOTATE_OPTIONS options = ReadOptions();
    bool                       isModified = false;

    auto remember = [&]( int& aStored, int aValue )
    {
        if( aStored != aValue )
        {
            aStored = aValue;
            isModified = true;
        }
    };

    remember( settings.m_AnnotateSortOrder, options.m_order );
    remember( settings.m_AnnotateMethod, options.m_numbering );
    remember( settings.m_AnnotateCompletePackages, static_cast<int>( options.m_packageCompletion ) );
    remember( settings.m_AnnotateStartNum, std::max( 0, options.m_startIndex - 1 ) );

    if( std::vector<wxString> ignored = IgnoredSheetsForProject( options.m_ignoredSheets );
        ignored != settings.m_AnnotateIgnoredSheets )
    {
        settings.m_AnnotateIgnoredSheets = std::move( ignored );
        isModified = true;
    }

    if( settings.m_AnnotateByDesignatorLocation != options.m_isByDesignatorLocation )
    {
        settings.m_AnnotateByDesignatorLocation = options.m_isByDesignatorLocation;
        isModified = true;
    }

    if( std::vector<wxString> starts = SheetStartIndexesForProject( options.m_sheetStartIndexes );
        starts != settings.m_AnnotateSheetStartIndexes )
    {
        settings.m_AnnotateSheetStartIndexes = std::move( starts );
        isModified = true;
    }

    if( isModified )
        m_frame->OnModify();
}


void DIALOG_ANNOTATE::setChanges( std::function<std::vector<SCH_ANNOTATION_CHANGE>()> aPlanner )
{
    m_planner = std::move( aPlanner );
    m_problems.clear();
    m_changes = m_planner();
    fillList();
}


void DIALOG_ANNOTATE::fillList()
{
    m_list->DeleteAllItems();

    for( const SCH_ANNOTATION_CHANGE& change : m_changes )
    {
        long row = m_list->InsertItem( m_list->GetItemCount(), change.m_currentDesignator );

        m_list->SetItem( row, 1, change.m_proposedDesignator );
        auto repeated = m_repeatedSheetNames.find( change.m_sheetPath );

        m_list->SetItem( row, 2, repeated == m_repeatedSheetNames.end() ? change.m_sheetName : repeated->second );
    }

    if( m_changes.empty() )
        m_summary->SetLabel( _( "No changes are needed." ) );
    else
        m_summary->SetLabel( wxString::Format(
                wxPLURAL( "%d designator will change.", "%d designators will change.", m_changes.size() ),
                static_cast<int>( m_changes.size() ) ) );

    bool isBlocked = false;

    if( !m_problems.empty() )
    {
        isBlocked = std::any_of( m_problems.begin(), m_problems.end(),
                                 []( const SCH_RANGE_PROBLEM& aProblem )
                                 {
                                     return aProblem.IsBlocking();
                                 } );

        const wxString problems = RangeProblemsText( m_frame->Schematic(), m_problems );

        // A clash which stops the numbering leaves the list empty, and changes may well be needed
        m_summary->SetLabel( isBlocked && m_changes.empty() ? problems
                                                            : m_summary->GetLabel() + wxS( "\n" ) + problems );
        m_summary->Wrap( m_list->GetSize().GetWidth() );
    }

    m_acceptButton->Enable( !m_changes.empty() && !isBlocked );
    Layout();

    // The lines about a problem make the summary taller, and the buttons below it must stay whole
    if( IsShown() )
        growToContent();
}


void DIALOG_ANNOTATE::UpdateChangesList()
{
    m_changeTitle = _( "Annotate" );
    setChanges(
            [this]()
            {
                return PlanAnnotation( m_frame->Schematic(), ReadOptions(), &m_problems );
            } );
}


void DIALOG_ANNOTATE::ResetAll()
{
    m_changeTitle = _( "Reset Designators" );
    setChanges(
            [this]()
            {
                return PlanResetAll( m_frame->Schematic(), ReadOptions() );
            } );
}


void DIALOG_ANNOTATE::ResetDuplicates()
{
    m_changeTitle = _( "Reset Duplicate Designators" );
    setChanges(
            [this]()
            {
                return PlanResetDuplicates( m_frame->Schematic(), ReadOptions() );
            } );
}


void DIALOG_ANNOTATE::backAnnotate()
{
    wxFileDialog fileDialog( this, _( "Back Annotate From a Record" ), m_frame->Prj().GetProjectPath(), wxEmptyString,
                             _( "Record files" ) + wxT( " (*.WAS)|*.WAS" ), wxFD_OPEN | wxFD_FILE_MUST_EXIST );

    if( fileDialog.ShowModal() != wxID_OK )
        return;

    wxFFile  file( fileDialog.GetPath(), wxT( "rb" ) );
    wxString text;

    if( !file.IsOpened() || !file.ReadAll( &text, wxConvAuto() ) )
    {
        DisplayErrorMessage( this, _( "The record could not be read." ) );
        return;
    }

    std::vector<std::pair<wxString, wxString>> record = ParseAnnotationRecord( text );

    m_changeTitle = _( "Back Annotate" );
    setChanges(
            [this, record]()
            {
                return PlanBackAnnotationFromRecord( m_frame->Schematic(), record, nullptr );
            } );
}


void DIALOG_ANNOTATE::AcceptChanges()
{
    if( m_changes.empty() )
        return;

    // The change order of the list as it is, which Validate Changes builds again from the same plan
    ECO_CHANGE_ORDER order = BuildAnnotationChangeOrder( m_changes );

    DIALOG_CHANGE_ORDER::CALLBACKS                      callbacks;
    std::function<std::vector<SCH_ANNOTATION_CHANGE>()> planner = m_planner;

    callbacks.m_rebuild = [planner]() -> ECO_CHANGE_ORDER
    {
        return BuildAnnotationChangeOrder( planner() );
    };

    callbacks.m_apply = [this]( ECO_CHANGE_ORDER& aOrder )
    {
        m_frame->CommitAnnotationChanges( m_changes, &aOrder, m_changeTitle );
    };

    callbacks.m_crossProbe = [this]( const ECO_CHANGE& aChange )
    {
        wxString reference = aChange.GetReference();

        if( reference.IsEmpty() )
            return;

        m_frame->GetToolManager()->GetTool<SCH_EDITOR_CONTROL>()->FindSymbolAndItem( nullptr, &reference, true,
                                                                                     HIGHLIGHT_SYMBOL, wxEmptyString );
    };

    callbacks.m_logPath =
            m_frame->Prj().GetProjectPath()
            + ECO_CHANGE_ORDER::GetLogFileName( m_frame->Prj().GetProjectName(), true, wxDateTime::Now() );
    callbacks.m_reportName = m_frame->Prj().GetProjectName() + wxS( " SCH ECO.txt" );

    DIALOG_CHANGE_ORDER dialog( this, _( "Engineering Change Order" ), order, callbacks );
    dialog.ShowModal();

    // What is still to do is what the list shows now
    setChanges( m_planner );
}


void SCH_EDIT_FRAME::OnAnnotate()
{
    DIALOG_ANNOTATE dialog( this, wxEmptyString );

    dialog.ShowModal();
}


int SCH_EDIT_FRAME::ModalAnnotate( const wxString& aMessage )
{
    DIALOG_ANNOTATE dialog( this, aMessage );

    return dialog.ShowModal();
}


void SCH_EDIT_FRAME::AnnotateQuietly()
{
    SCH_ANNOTATE_OPTIONS               options = rememberedOptions( this );
    std::vector<SCH_RANGE_PROBLEM>     problems;
    std::vector<SCH_ANNOTATION_CHANGE> changes = PlanAnnotation( Schematic(), options, &problems );
    // Nothing is changed where something does not fit (#1363)
    if( std::any_of( problems.begin(), problems.end(),
                     []( const SCH_RANGE_PROBLEM& aProblem )
                     {
                         return aProblem.IsBlocking();
                     } ) )
    {
        DisplayErrorMessage( this, _( "Nothing was annotated." ), RangeProblemsText( Schematic(), problems ) );
        return;
    }

    if( !problems.empty() )
        ShowInfoBarWarning( RangeProblemsText( Schematic(), problems ) );

    if( changes.empty() )
    {
        DisplayInfoMessage( this, _( "No annotation changes are needed." ) );
        return;
    }

    CommitAnnotationChanges( changes, nullptr, _( "Annotate" ) );
}


void SCH_EDIT_FRAME::ResetDesignators( bool aDuplicatesOnly )
{
    SCH_ANNOTATE_OPTIONS               options = rememberedOptions( this );
    std::vector<SCH_ANNOTATION_CHANGE> changes =
            aDuplicatesOnly ? PlanResetDuplicates( Schematic(), options ) : PlanResetAll( Schematic(), options );
    wxString title = aDuplicatesOnly ? _( "Reset Duplicate Designators" ) : _( "Reset Designators" );

    if( changes.empty() )
    {
        DisplayInfoMessage( this, _( "No designators need to be reset." ) );
        return;
    }

    if( !IsOK( this, wxString::Format( wxPLURAL( "Reset %d designator?", "Reset %d designators?", changes.size() ),
                                       static_cast<int>( changes.size() ) ) ) )
    {
        return;
    }

    CommitAnnotationChanges( changes, nullptr, title );
}
