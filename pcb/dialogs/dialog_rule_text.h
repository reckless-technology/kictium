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

#pragma once

#include <dialog_shim.h>

class DRC_RULE_DOCUMENT;
class PANEL_SETUP_RULES;
class PCB_EDIT_FRAME;
class wxStaticText;
class wxTextCtrl;


/**
 * Rules Text (design section 4.1): the whole rule document as text, in upstream's custom rules editor. OK parses the
 * text back into the document. Text that does not parse is not taken: the parser's message is shown and the dialog
 * stays open.
 */
class DIALOG_RULE_TEXT : public DIALOG_SHIM
{
public:
    DIALOG_RULE_TEXT( wxWindow* aParent, PCB_EDIT_FRAME* aFrame, DRC_RULE_DOCUMENT* aDocument );

    /// The text as it stands in the editor
    wxString GetEditedText() const;

private:
    bool TransferDataFromWindow() override;

    DRC_RULE_DOCUMENT* m_document;
    PANEL_SETUP_RULES* m_panel;
    wxStaticText*      m_error;
};


/**
 * Report (design section 4.1): a table as text in a read-only box, with Copy to the clipboard and Save to a file.
 */
class DIALOG_RULE_REPORT : public DIALOG_SHIM
{
public:
    DIALOG_RULE_REPORT( wxWindow* aParent, const wxString& aTitle, const wxString& aReport );

    const wxString& GetReport() const { return m_report; }

private:
    void onCopy();
    void onSave();

    wxString    m_report;
    wxTextCtrl* m_text;
};
