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

#pragma once

#include <functional>

#include <dialog_shim.h>
#include <io/altium/altium_export_report.h>

class EDA_BASE_FRAME;
class wxButton;
class wxCollapsiblePane;
class wxTextCtrl;


/**
 * Asks where an export to Altium Designer is to be written: a directory for a project, a file for a library.
 */
class DIALOG_ALTIUM_EXPORT : public DIALOG_SHIM
{
public:
    /**
     * @param aTitle is the dialog's title.
     * @param aPrompt says what will be written.
     * @param aPath is the initial directory or file.
     * @param aIsDirectory is true to choose a directory, false a file named with \a aWildcard.
     */
    DIALOG_ALTIUM_EXPORT( wxWindow* aParent, const wxString& aTitle, const wxString& aPrompt, const wxString& aPath,
                          bool aIsDirectory, const wxString& aWildcard = wxEmptyString );

    wxString GetPath() const;

private:
    void onBrowse( wxCommandEvent& aEvent );

    wxTextCtrl* m_path;
    bool        m_isDirectory;
    wxString    m_wildcard;
};


/**
 * Tells what an export to Altium Designer wrote and what it could not keep. The files and each loss are in a
 * "Details" pane that opens on request.
 */
class DIALOG_ALTIUM_EXPORT_SUMMARY : public DIALOG_SHIM
{
public:
    DIALOG_ALTIUM_EXPORT_SUMMARY( wxWindow* aParent, const wxString& aTitle, const ALTIUM_EXPORT_REPORT& aReport );
};


/// What one half of an export (the schematic, the board, a library) does: fills the report, or says what failed.
using ALTIUM_EXPORT_RUNNER =
        std::function<bool( const wxString& aPath, ALTIUM_EXPORT_REPORT& aReport, wxString& aError )>;

/**
 * File > Export > Altium Designer Project: save what is open, ask for a directory, write the schematic and the board
 * (and the libraries of the symbols and footprints they use) there, and show what was written and lost. Run from the
 * project manager and from both editors, it writes the same files.
 *
 * @param aProjectFile is the full name of the project's .kicad_pro file.
 */
void RunProjectExportToAltium( EDA_BASE_FRAME* aFrame, const wxString& aProjectFile );

/**
 * File > Export > Library as Altium: ask for the file, run \a aRun on it, show what was written and lost.
 *
 * @param aDefaultFile is the file offered, with the library's name.
 * @param aWildcard filters the file chooser, as wxFileDialog takes it.
 */
void RunLibraryExportToAltium( EDA_BASE_FRAME* aFrame, const wxString& aTitle, const wxString& aDefaultFile,
                               const wxString& aWildcard, const ALTIUM_EXPORT_RUNNER& aRun );
