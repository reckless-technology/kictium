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

#include "dialog_measure_result.h"

#include <wx/button.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>


DIALOG_MEASURE_RESULT::DIALOG_MEASURE_RESULT( wxWindow* aParent, const wxString& aTitle,
                                              const std::vector<wxString>& aLines ) :
        DIALOG_SHIM( aParent, wxID_ANY, aTitle, wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE )
{
    for( const wxString& line : aLines )
        m_text += line + wxS( "\n" );

    m_text.RemoveLast();

    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );

    wxStaticText* text = new wxStaticText( this, wxID_ANY, m_text );
    text->Wrap( 540 );
    top->Add( text, 1, wxEXPAND | wxALL, 12 );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();
    buttons->AddButton( new wxButton( this, wxID_OK ) );
    buttons->Realize();
    top->Add( buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12 );

    SetSizer( top );
    SetupStandardButtons();
    finishDialogSettings();
    Centre();
}
