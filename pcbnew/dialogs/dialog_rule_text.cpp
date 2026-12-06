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

#include "dialog_rule_text.h"

#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_texts.h>
#include <pcb_edit_frame.h>
#include <wx/button.h>
#include <wx/clipbrd.h>
#include <wx/filedlg.h>
#include <wx/ffile.h>
#include <wx/font.h>
#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "panel_setup_rules.h"


DIALOG_RULE_TEXT::DIALOG_RULE_TEXT( wxWindow* aParent, PCB_EDIT_FRAME* aFrame, DRC_RULE_DOCUMENT* aDocument ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Rules Text" ), wxDefaultPosition, wxSize( 900, 640 ),
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_document( aDocument )
{
    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );

    m_panel = new PANEL_SETUP_RULES( this, aFrame, aDocument );
    top->Add( m_panel, 1, wxEXPAND | wxALL, 6 );

    m_error = new wxStaticText( this, wxID_ANY, wxEmptyString );
    m_error->SetFont( m_error->GetFont().Bold() );
    top->Add( m_error, 0, wxEXPAND | wxLEFT | wxRIGHT, 8 );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();

    buttons->AddButton( new wxButton( this, wxID_OK ) );
    buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
    buttons->Realize();
    top->Add( buttons, 0, wxEXPAND | wxALL, 8 );

    SetSizer( top );
    SetupStandardButtons();
    m_panel->RefreshFromDocument();
    finishDialogSettings();
    SetSize( wxSize( 900, 640 ) );
    Centre();
}


wxString DIALOG_RULE_TEXT::GetEditedText() const
{
    return m_panel->GetText();
}


bool DIALOG_RULE_TEXT::TransferDataFromWindow()
{
    wxString text = m_panel->GetText();
    wxString problem;

    if( text == m_document->GetText() )
        return true;

    if( !DRC_RULE_TEXTS::Apply( *m_document, text, &problem ) )
    {
        // The parser's message already starts with its own "ERROR:"
        m_error->SetLabel( problem.StartsWith( wxS( "ERROR" ) ) ? problem : _( "Error: " ) + problem );
        m_error->SetToolTip( problem );
        Layout();
        return false;
    }

    return true;
}


DIALOG_RULE_REPORT::DIALOG_RULE_REPORT( wxWindow* aParent, const wxString& aTitle, const wxString& aReport ) :
        DIALOG_SHIM( aParent, wxID_ANY, aTitle, wxDefaultPosition, wxSize( 1000, 520 ),
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_report( aReport )
{
    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );

    m_text = new wxTextCtrl( this, wxID_ANY, aReport, wxDefaultPosition, wxDefaultSize,
                             wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP );
    m_text->SetFont( wxFont( 10, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL ) );
    m_text->ShowPosition( 0 ); // a long report opens at its top, not scrolled to the end SetValue leaves it at
    OptOut( m_text );          // and says what it was given, not what the last report said
    top->Add( m_text, 1, wxEXPAND | wxALL, 8 );

    wxBoxSizer* row = new wxBoxSizer( wxHORIZONTAL );

    wxButton* copy = new wxButton( this, wxID_ANY, _( "Copy" ) );
    wxButton* save = new wxButton( this, wxID_ANY, _( "Save..." ) );
    wxButton* close = new wxButton( this, wxID_OK, _( "Close" ) );

    row->Add( copy, 0, wxRIGHT, 6 );
    row->Add( save, 0, wxRIGHT, 6 );
    row->AddStretchSpacer( 1 );
    row->Add( close, 0 );
    top->Add( row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    SetSizer( top );
    SetAffirmativeId( wxID_OK );
    SetEscapeId( wxID_OK );
    finishDialogSettings();
    SetSize( wxSize( 1000, 520 ) );
    Centre();

    copy->Bind( wxEVT_BUTTON,
                [this]( wxCommandEvent& )
                {
                    onCopy();
                } );
    save->Bind( wxEVT_BUTTON,
                [this]( wxCommandEvent& )
                {
                    onSave();
                } );
}


void DIALOG_RULE_REPORT::onCopy()
{
    if( wxTheClipboard->Open() )
    {
        wxTheClipboard->SetData( new wxTextDataObject( m_report ) );
        wxTheClipboard->Close();
    }
}


void DIALOG_RULE_REPORT::onSave()
{
    wxFileDialog dialog( this, _( "Save Report" ), wxEmptyString, wxS( "rules-report.txt" ),
                         _( "Text files" ) + wxS( " (*.txt)|*.txt" ), wxFD_SAVE | wxFD_OVERWRITE_PROMPT );

    if( dialog.ShowModal() != wxID_OK )
        return;

    wxFFile file( dialog.GetPath(), wxS( "wb" ) );

    if( !file.IsOpened() || !file.Write( m_report, wxConvUTF8 ) )
        wxMessageBox( _( "The report could not be saved." ), _( "Report" ), wxOK | wxICON_ERROR, this );
}
