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

#include <map>
#include <string>
#include <vector>

#include <wx/string.h>

#include <wx/ffile.h>
#include <wx/intl.h>


/**
 * What an export to Altium Designer wrote, and what it could not keep: the files, and for each known loss the number
 * of items it touched. Filled by the exports of the editors and the CLI, shown by DIALOG_ALTIUM_EXPORT_SUMMARY and
 * printed by the command line.
 */
struct ALTIUM_EXPORT_REPORT
{
    /// The directory the files were written to
    wxString m_directory;

    /// The full path of every file written
    std::vector<wxString> m_filesWritten;

    /// What was left out or changed, by reason, with how many items
    std::map<wxString, int> m_losses;

    /// What could not be written at all, one line each ("SchLib: Cannot write ..."); the export is then incomplete
    std::vector<wxString> m_failures;

    /// The written log of the export, if one was made
    wxString m_logFile;

    void AddFile( const wxString& aPath ) { m_filesWritten.push_back( aPath ); }

    /// Record a write that failed, prefixed with \a aSource ("SchLib", say)
    void AddFailure( const wxString& aSource, const wxString& aMessage )
    {
        m_failures.push_back( aSource + wxS( ": " ) + aMessage );
    }

    bool HasFailures() const { return !m_failures.empty(); }

    /// Add \a aLosses, each reason prefixed with \a aSource ("PcbDoc", say) when that is not empty; zero counts are dropped.
    void AddLosses( const std::map<wxString, int>& aLosses, const wxString& aSource = wxEmptyString )
    {
        for( const auto& [reason, count] : aLosses )
        {
            if( count > 0 )
                m_losses[aSource.IsEmpty() ? reason : aSource + wxS( ": " ) + reason] += count;
        }
    }

    void AddLosses( const std::map<std::string, int>& aLosses, const wxString& aSource = wxEmptyString )
    {
        std::map<wxString, int> converted;

        for( const auto& [reason, count] : aLosses )
            converted[wxString::FromUTF8( reason.c_str() )] += count;

        AddLosses( converted, aSource );
    }

    /// Add what another export (the board, when this is the schematic) wrote and lost
    void Merge( const ALTIUM_EXPORT_REPORT& aOther )
    {
        m_filesWritten.insert( m_filesWritten.end(), aOther.m_filesWritten.begin(), aOther.m_filesWritten.end() );

        for( const auto& [reason, count] : aOther.m_losses )
            m_losses[reason] += count;

        m_failures.insert( m_failures.end(), aOther.m_failures.begin(), aOther.m_failures.end() );
    }

    /// The number of items left out or changed, over every reason
    int LossCount() const
    {
        int total = 0;

        for( const auto& [reason, count] : m_losses )
            total += count;

        return total;
    }

    /// One line: how many files, and how many items could not be kept.
    wxString Summary() const
    {
        wxString text = wxString::Format( wxPLURAL( "%zu file written", "%zu files written", m_filesWritten.size() ),
                                          m_filesWritten.size() );

        if( !m_failures.empty() )
        {
            text << wxString::Format( wxPLURAL( ", %zu write failed.", ", %zu writes failed.", m_failures.size() ),
                                      m_failures.size() );
        }

        if( m_losses.empty() )
            return m_failures.empty() ? text + wxS( ", nothing left out." ) : text;

        return text
               + wxString::Format(
                       wxPLURAL( ", %d item not kept in %zu way.", ", %d items not kept in %zu ways.", LossCount() ),
                       LossCount(), m_losses.size() );
    }

    /// The files and the losses, one per line, as the log file and the dialog's details show them
    wxString Details() const
    {
        wxString text;

        text << wxS( "Files written to " ) << m_directory << wxS( ":\n" );

        for( const wxString& file : m_filesWritten )
            text << wxS( "  " ) << file.AfterLast( '/' ).AfterLast( '\\' ) << wxS( "\n" );

        if( !m_failures.empty() )
        {
            text << wxS( "\nNot written (the export is incomplete):\n" );

            for( const wxString& failure : m_failures )
                text << wxS( "  " ) << failure << wxS( "\n" );
        }

        if( m_losses.empty() )
        {
            text << wxS( "\nNothing was left out or changed.\n" );
        }
        else
        {
            text << wxS( "\nNot kept in the Altium files (items, reason):\n" );

            for( const auto& [reason, count] : m_losses )
                text << wxString::Format( wxS( "  %d  %s\n" ), count, reason );
        }

        text << wxS( "\nThe files have not been opened in Altium Designer: that they open there without repair is "
                     "not yet verified.\n" );
        return text;
    }

    /// Write Details() to \a aPath and remember it as the log; false if it cannot be written
    bool WriteLog( const wxString& aPath )
    {
        wxFFile  file( aPath, wxS( "wb" ) );
        wxString text = Details();

        if( !file.IsOpened() || !file.Write( text, wxConvUTF8 ) || !file.Close() )
            return false;

        m_logFile = aPath;
        return true;
    }
};
