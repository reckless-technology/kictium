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

#include "drc_rule_texts.h"

#include <algorithm>

#include <drc/drc_rule.h>
#include <drc/drc_rule_parser.h>
#include <ki_exception.h>
#include <wx/intl.h>

#include "drc_re_loaded_rule.h"
#include "drc_rule_document.h"
#include "drc_rule_kinds.h"
#include "drc_rule_view.h"


namespace
{

wxString padded( const wxString& aText, size_t aWidth )
{
    wxString text = aText;

    text.Replace( wxS( "\n" ), wxS( " " ) );

    while( text.length() < aWidth )
        text += wxS( " " );

    return text;
}

} // namespace


wxString DRC_RULE_TEXTS::Report( const DRC_RULE_VIEW& aView, const DRC_RULE_DOCUMENT& aDocument, const wxString& aTitle,
                                 const std::vector<int>& aRows )
{
    const size_t COLUMNS = 7;

    std::vector<std::vector<wxString>> lines;

    lines.push_back( { _( "Name" ), _( "Priority" ), _( "Enabled" ), _( "Type" ), _( "Category" ), _( "Scope" ),
                       _( "Attributes" ) } );

    for( int index : aRows )
    {
        if( index < 0 || index >= (int) aView.Rows().size() )
            continue;

        const DRC_RULE_ROW&  row = aView.Rows()[index];
        const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( row.m_kind );
        bool                 isEnabled = true;

        if( row.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE && row.m_documentIndex >= 0
            && row.m_documentIndex < (int) aDocument.Entries().size() )
        {
            isEnabled = aDocument.Entries()[row.m_documentIndex].enabled;
        }

        wxString scope = row.m_firstScopeText;

        if( !row.m_secondScopeText.IsEmpty() )
            scope += wxS( " - " ) + row.m_secondScopeText;

        lines.push_back( { row.m_name, wxString::Format( wxS( "%d" ), row.m_priority ),
                           isEnabled ? _( "Yes" ) : _( "No" ), kind.GetName(),
                           DRC_RULE_KINDS::CategoryName( kind.m_category ), scope, row.m_attributeSummary } );
    }

    std::vector<size_t> widths( COLUMNS, 0 );

    for( const std::vector<wxString>& line : lines )
    {
        for( size_t column = 0; column < COLUMNS; ++column )
            widths[column] = std::max( widths[column], line[column].length() );
    }

    wxString report = aTitle + wxS( "\n" );

    for( const std::vector<wxString>& line : lines )
    {
        wxString text;

        for( size_t column = 0; column < COLUMNS; ++column )
            text += padded( line[column], column + 1 < COLUMNS ? widths[column] : 0 )
                    + ( column + 1 < COLUMNS ? wxS( "  " ) : wxS( "" ) );

        text.Trim();
        report += text + wxS( "\n" );
    }

    return report;
}


wxString DRC_RULE_TEXTS::CheckSyntax( const wxString& aText )
{
    wxString text = aText;

    // The loader supplies the version line a file lacks, so the check does too
    if( !text.Contains( wxS( "(version" ) ) )
        text.Prepend( wxS( "(version 2)\n" ) );

    try
    {
        std::vector<std::shared_ptr<DRC_RULE>> rules;
        DRC_RULES_PARSER                       parser( text, wxS( "Rules Text" ) );

        parser.Parse( rules, nullptr );
    }
    catch( const PARSE_ERROR& error )
    {
        return error.Problem();
    }
    catch( const IO_ERROR& error )
    {
        return error.Problem();
    }

    return wxEmptyString;
}


bool DRC_RULE_TEXTS::Apply( DRC_RULE_DOCUMENT& aDocument, const wxString& aText, wxString* aError )
{
    wxString problem = CheckSyntax( aText );

    if( !problem.IsEmpty() )
    {
        if( aError )
            *aError = problem;

        return false;
    }

    wxString before = aDocument.GetText();

    aDocument.SetText( aText );

    // Text the rules parser takes but the editor cannot read into rules would be held as raw text: say so
    if( aDocument.HasUnparsedText() )
    {
        aDocument.SetText( before );

        if( aError )
            *aError = _( "The rules editor could not read these rules." );

        return false;
    }

    return true;
}
