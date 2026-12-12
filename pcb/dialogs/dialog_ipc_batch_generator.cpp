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

#include "dialog_ipc_batch_generator.h"

#include <wx/button.h>
#include <wx/ffile.h>
#include <wx/filepicker.h>
#include <wx/listctrl.h>
#include <wx/log.h>
#include <wx/sizer.h>
#include <wx/stattext.h>


DIALOG_IPC_BATCH_GENERATOR::DIALOG_IPC_BATCH_GENERATOR( wxWindow* aParent, const wxString& aLibraryName ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "IPC Compliant Footprints Batch Generator" ), wxDefaultPosition,
                     wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    mainSizer->Add( new wxStaticText( this, wxID_ANY,
                                      wxString::Format( _( "Each row of a batch file is one footprint, made as the IPC "
                                                           "Compliant Footprint Wizard makes it and added to '%s'." ),
                                                        aLibraryName ) ),
                    0, wxEXPAND | wxALL, 8 );

    wxBoxSizer* fileSizer = new wxBoxSizer( wxHORIZONTAL );
    fileSizer->Add( new wxStaticText( this, wxID_ANY, _( "Batch file:" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    m_file = new wxFilePickerCtrl( this, wxID_ANY, wxEmptyString, _( "Choose a Batch File" ),
                                   _( "Batch files (*.csv)|*.csv|All files|*" ), wxDefaultPosition, wxDefaultSize,
                                   wxFLP_OPEN | wxFLP_FILE_MUST_EXIST | wxFLP_USE_TEXTCTRL );
    fileSizer->Add( m_file, 1, wxEXPAND );
    mainSizer->Add( fileSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    m_list = new wxListCtrl( this, wxID_ANY, wxDefaultPosition, FromDIP( wxSize( 640, 260 ) ),
                             wxLC_REPORT | wxLC_SINGLE_SEL );
    m_list->AppendColumn( _( "Line" ) );
    m_list->AppendColumn( _( "Footprint" ), wxLIST_FORMAT_LEFT, FromDIP( 260 ) );
    m_list->AppendColumn( _( "Status" ), wxLIST_FORMAT_LEFT, FromDIP( 320 ) );
    mainSizer->Add( m_list, 1, wxEXPAND | wxLEFT | wxRIGHT, 8 );

    m_summary = new wxStaticText( this, wxID_ANY, _( "Choose a batch file." ) );
    mainSizer->Add( m_summary, 0, wxEXPAND | wxALL, 8 );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();
    m_generate = new wxButton( this, wxID_OK, _( "Generate" ) );
    buttons->AddButton( m_generate );
    buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
    buttons->Realize();
    mainSizer->Add( buttons, 0, wxEXPAND | wxALL, 8 );

    m_generate->Enable( false );

    SetSizer( mainSizer );

    m_file->Bind( wxEVT_FILEPICKER_CHANGED,
                  [this]( wxFileDirPickerEvent& aEvent )
                  {
                      LoadFile( aEvent.GetPath() );
                  } );

    finishDialogSettings();
}


void DIALOG_IPC_BATCH_GENERATOR::LoadFile( const wxString& aPath )
{
    wxString text;

    // The dialog says itself when the file cannot be read, so wx's own log window is kept out of it
    wxLogNull noLog;
    wxFFile   file( aPath, wxS( "rb" ) );

    m_batch = IPC_BATCH();

    if( !file.IsOpened() || !file.ReadAll( &text, wxConvUTF8 ) )
        m_batch.m_errors.push_back( "The file could not be read." );
    else
        m_batch = ReadIpcBatch( text.ToStdString( wxConvUTF8 ) );

    fillList();
}


void DIALOG_IPC_BATCH_GENERATOR::fillList()
{
    m_list->DeleteAllItems();

    for( const IPC_BATCH_ROW& row : m_batch.m_rows )
    {
        const long item = m_list->InsertItem( m_list->GetItemCount(), wxString::Format( wxS( "%d" ), row.m_line ) );

        m_list->SetItem( item, 1, wxString::FromUTF8( row.Name() ) );
        m_list->SetItem( item, 2, row.IsValid() ? _( "Will be made" ) : wxString::FromUTF8( row.m_errors.front() ) );
    }

    const int valid = m_batch.ValidCount();

    if( !m_batch.m_errors.empty() )
    {
        m_summary->SetLabel( wxString::FromUTF8( m_batch.m_errors.front() ) );
    }
    else
    {
        m_summary->SetLabel(
                wxString::Format( _( "%d of %d footprints will be made; the rows with errors are left out." ), valid,
                                  static_cast<int>( m_batch.m_rows.size() ) ) );
    }

    m_generate->Enable( valid > 0 );
    Layout();
}
