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

#include <dialogs/dialog_altium_export.h>

#include <eda_base_frame.h>
#include <jobs/job_export_altium.h>
#include <kiway.h>
#include <kiway_player.h>
#include <mail_type.h>
#include <reporter.h>
#include <wildcards_and_files_ext.h>

#include <wx/button.h>
#include <wx/collpane.h>
#include <wx/dirdlg.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/intl.h>


DIALOG_ALTIUM_EXPORT::DIALOG_ALTIUM_EXPORT( wxWindow* aParent, const wxString& aTitle, const wxString& aPrompt,
                                            const wxString& aPath, bool aIsDirectory, const wxString& aWildcard ) :
        DIALOG_SHIM( aParent, wxID_ANY, aTitle, wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_isDirectory( aIsDirectory ),
        m_wildcard( aWildcard )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    wxStaticText* prompt = new wxStaticText( this, wxID_ANY, aPrompt );
    prompt->Wrap( 520 );
    mainSizer->Add( prompt, 0, wxEXPAND | wxALL, 10 );

    wxBoxSizer* pathSizer = new wxBoxSizer( wxHORIZONTAL );
    m_path = new wxTextCtrl( this, wxID_ANY, aPath );
    m_path->SetMinSize( wxSize( 460, -1 ) );
    pathSizer->Add( m_path, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5 );

    wxButton* browse = new wxButton( this, wxID_ANY, _( "Browse..." ) );
    pathSizer->Add( browse, 0, wxALIGN_CENTER_VERTICAL );
    mainSizer->Add( pathSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10 );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();
    buttons->AddButton( new wxButton( this, wxID_OK ) );
    buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
    buttons->Realize();
    mainSizer->Add( buttons, 0, wxEXPAND | wxALL, 10 );

    SetSizer( mainSizer );
    SetupStandardButtons( { { wxID_OK, _( "Export" ) } } );
    SetInitialFocus( m_path );

    // The directory offered is the project's own: a value remembered from another project must not replace it
    OptOut( this );

    browse->Bind( wxEVT_BUTTON, &DIALOG_ALTIUM_EXPORT::onBrowse, this );

    finishDialogSettings();
}


wxString DIALOG_ALTIUM_EXPORT::GetPath() const
{
    return m_path->GetValue();
}


void DIALOG_ALTIUM_EXPORT::onBrowse( wxCommandEvent& aEvent [[maybe_unused]] )
{
    if( m_isDirectory )
    {
        wxDirDialog dialog( this, _( "Export Directory" ), m_path->GetValue(), wxDD_DEFAULT_STYLE );

        if( dialog.ShowModal() == wxID_OK )
            m_path->SetValue( dialog.GetPath() );
    }
    else
    {
        wxFileName   file( m_path->GetValue() );
        wxFileDialog dialog( this, _( "Export File" ), file.GetPath(), file.GetFullName(), m_wildcard,
                             wxFD_SAVE | wxFD_OVERWRITE_PROMPT );

        if( dialog.ShowModal() == wxID_OK )
            m_path->SetValue( dialog.GetPath() );
    }
}


DIALOG_ALTIUM_EXPORT_SUMMARY::DIALOG_ALTIUM_EXPORT_SUMMARY( wxWindow* aParent, const wxString& aTitle,
                                                            const ALTIUM_EXPORT_REPORT& aReport ) :
        DIALOG_SHIM( aParent, wxID_ANY, aTitle, wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    wxStaticText* headline = new wxStaticText( this, wxID_ANY, aReport.Summary() );
    wxFont        font = headline->GetFont();
    font.SetWeight( wxFONTWEIGHT_BOLD );
    headline->SetFont( font );
    mainSizer->Add( headline, 0, wxEXPAND | wxALL, 10 );

    wxStaticText* where = new wxStaticText( this, wxID_ANY, aReport.m_directory );
    mainSizer->Add( where, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10 );

    // The losses are the point of the dialog: they are listed here, and the files go in the details
    if( !aReport.m_losses.empty() )
    {
        wxString losses = _( "Not kept in the Altium files:" ) + wxS( "\n" );

        for( const auto& [reason, count] : aReport.m_losses )
            losses << wxString::Format( wxS( "  %d  %s\n" ), count, reason );

        wxTextCtrl* lossText = new wxTextCtrl( this, wxID_ANY, losses, wxDefaultPosition, wxSize( 560, 130 ),
                                               wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP );
        mainSizer->Add( lossText, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10 );
    }

    wxCollapsiblePane* details = new wxCollapsiblePane( this, wxID_ANY, _( "Details" ) );
    wxWindow*          pane = details->GetPane();
    wxBoxSizer*        paneSizer = new wxBoxSizer( wxVERTICAL );
    wxTextCtrl* detailText = new wxTextCtrl( pane, wxID_ANY, aReport.Details(), wxDefaultPosition, wxSize( 560, 200 ),
                                             wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP );
    paneSizer->Add( detailText, 1, wxEXPAND );
    pane->SetSizer( paneSizer );
    mainSizer->Add( details, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10 );

    if( !aReport.m_logFile.IsEmpty() )
    {
        wxStaticText* log = new wxStaticText( this, wxID_ANY, _( "Log file:" ) + wxS( " " ) + aReport.m_logFile );
        mainSizer->Add( log, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10 );
    }

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();
    buttons->AddButton( new wxButton( this, wxID_OK ) );
    buttons->Realize();
    mainSizer->Add( buttons, 0, wxEXPAND | wxALL, 10 );

    SetSizer( mainSizer );
    SetupStandardButtons();
    OptOut( this );

    details->Bind( wxEVT_COLLAPSIBLEPANE_CHANGED,
                   [this]( wxCollapsiblePaneEvent& )
                   {
                       Layout();
                       Fit();
                   } );

    finishDialogSettings();
}


/// Save every open editor of the project the export reads; false when a save did not happen.
static bool saveOpenEditors( EDA_BASE_FRAME* aFrame, const wxString& aTitle )
{
    KIWAY_PLAYER* schFrame = aFrame->Kiway().Player( FRAME_SCH, false );
    KIWAY_PLAYER* pcbFrame = aFrame->Kiway().Player( FRAME_PCB_EDITOR, false );

    bool isSchModified = schFrame && schFrame->IsContentModified();
    bool isPcbModified = pcbFrame && pcbFrame->IsContentModified();

    if( !isSchModified && !isPcbModified )
        return true;

    // The export reads the saved files, so they have to match what is on screen.
    int answer = wxMessageBox( _( "You have unsaved changes. Save them before exporting?" ), aTitle,
                               wxYES_NO | wxCANCEL | wxICON_WARNING, aFrame );

    if( answer == wxCANCEL )
        return false;

    if( answer == wxNO )
        return true;

    if( isSchModified )
    {
        std::string payload;
        aFrame->Kiway().ExpressMail( FRAME_SCH, MAIL_SCH_SAVE, payload );

        if( payload != "success" )
        {
            wxMessageBox( _( "The schematic was not saved. Nothing was exported." ), aTitle, wxOK | wxICON_ERROR,
                          aFrame );
            return false;
        }
    }

    if( isPcbModified )
    {
        std::string payload;
        aFrame->Kiway().ExpressMail( FRAME_PCB_EDITOR, MAIL_PCB_SAVE, payload );

        if( payload != "success" )
        {
            wxMessageBox( _( "The board was not saved. Nothing was exported." ), aTitle, wxOK | wxICON_ERROR, aFrame );
            return false;
        }
    }

    return true;
}


void RunProjectExportToAltium( EDA_BASE_FRAME* aFrame, const wxString& aProjectFile )
{
    const wxString title = _( "Export to Altium Designer" );
    wxFileName     project( aProjectFile );

    if( !saveOpenEditors( aFrame, title ) )
        return;

    wxFileName defaultDirectory( project.GetPath(), wxEmptyString );
    defaultDirectory.AppendDir( project.GetName() + wxS( "-altium" ) );

    DIALOG_ALTIUM_EXPORT chooser( aFrame, title,
                                  _( "Write the schematic sheets, the board and the libraries of the symbols and "
                                     "footprints they use as an Altium Designer project (.PrjPcb) in this "
                                     "directory." ),
                                  defaultDirectory.GetPath(), true );

    if( chooser.ShowModal() != wxID_OK )
        return;

    wxString directory = chooser.GetPath();

    if( !wxFileName::DirExists( directory ) && !wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL ) )
    {
        wxMessageBox( wxString::Format( _( "The directory '%s' cannot be made." ), directory ), title,
                      wxOK | wxICON_ERROR, aFrame );
        return;
    }

    ALTIUM_EXPORT_REPORT report;
    report.m_directory = directory;

    wxFileName schematic( project );
    schematic.SetExt( FILEEXT::KiCadSchematicFileExtension );
    wxFileName board( project );
    board.SetExt( FILEEXT::KiCadPcbFileExtension );

    wxBusyCursor busy;

    // The schematic first: it makes the project file, and the board adds itself to it
    auto run = [&]( KIWAY::FACE_T aFace, JOB_EXPORT_ALTIUM& aJob, const wxFileName& aInput ) -> bool
    {
        if( !aInput.FileExists() )
            return true;

        aJob.m_filename = aInput.GetFullPath();
        aJob.m_projectName = project.GetName();
        aJob.SetConfiguredOutputPath( directory );

        WX_STRING_REPORTER reporter;

        if( aFrame->Kiway().ProcessJob( aFace, &aJob, &reporter ) != 0 )
        {
            wxMessageBox( reporter.GetMessages(), title, wxOK | wxICON_ERROR, aFrame );
            return false;
        }

        report.Merge( aJob.m_report );
        return true;
    };

    JOB_EXPORT_SCH_ALTIUM schJob;
    JOB_EXPORT_PCB_ALTIUM pcbJob;

    if( !run( KIWAY::FACE_SCH, schJob, schematic ) || !run( KIWAY::FACE_PCB, pcbJob, board ) )
        return;

    if( report.m_filesWritten.empty() )
    {
        wxMessageBox( _( "The project has no schematic or board file to export." ), title, wxOK | wxICON_WARNING,
                      aFrame );
        return;
    }

    wxFileName log( directory, project.GetName() + wxS( "-altium-export.txt" ) );
    report.WriteLog( log.GetFullPath() );

    DIALOG_ALTIUM_EXPORT_SUMMARY summary( aFrame, title, report );
    summary.ShowModal();
}


void RunLibraryExportToAltium( EDA_BASE_FRAME* aFrame, const wxString& aTitle, const wxString& aDefaultFile,
                               const wxString& aWildcard, const ALTIUM_EXPORT_RUNNER& aRun )
{
    DIALOG_ALTIUM_EXPORT chooser( aFrame, aTitle, _( "Write this library as an Altium Designer library file." ),
                                  aDefaultFile, false, aWildcard );

    if( chooser.ShowModal() != wxID_OK )
        return;

    wxFileName file( chooser.GetPath() );
    wxString   error;

    ALTIUM_EXPORT_REPORT report;
    report.m_directory = file.GetPath();

    {
        wxBusyCursor busy;

        if( !aRun( file.GetFullPath(), report, error ) )
        {
            wxMessageBox( error, aTitle, wxOK | wxICON_ERROR, aFrame );
            return;
        }
    }

    wxFileName log( file.GetPath(), file.GetName() + wxS( "-altium-export.txt" ) );
    report.WriteLog( log.GetFullPath() );

    DIALOG_ALTIUM_EXPORT_SUMMARY summary( aFrame, aTitle, report );
    summary.ShowModal();
}
