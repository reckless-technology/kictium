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

#ifndef COMMON_CONTROL_H
#define COMMON_CONTROL_H

#include <tool/tool_interactive.h>

#include <vector>

class EDA_BASE_FRAME;

/**
 * Handle actions that are shared between different applications
 */

class COMMON_CONTROL : public TOOL_INTERACTIVE
{
public:
    COMMON_CONTROL() :
            TOOL_INTERACTIVE( "common.SuiteControl" ),
            m_frame( nullptr )
    {
    }

    ~COMMON_CONTROL() override {}

    /// @copydoc TOOL_BASE::Reset()
    void Reset( RESET_REASON aReason ) override;

    int OpenPreferences( const TOOL_EVENT& aEvent );
    int ConfigurePaths( const TOOL_EVENT& aEvent );
    int ShowLibraryTable( const TOOL_EVENT& aEvent );

    int ShowPlayer( const TOOL_EVENT& aEvent );
    int Quit( const TOOL_EVENT& aEvent );
    int Execute( const TOOL_EVENT& aEvent );
    int ShowProjectManager( const TOOL_EVENT& aEvent );

    int ShowHelp( const TOOL_EVENT& aEvent );
    int About( const TOOL_EVENT& aEvent );
    int ListHotKeys( const TOOL_EVENT& aEvent );
    int GetInvolved( const TOOL_EVENT& aEvent );
    int Donate( const TOOL_EVENT& aEvent );
    int ReportBug( const TOOL_EVENT& aEvent );
    int ReloadPlugins( const TOOL_EVENT& aEvent );
    int ShowPluginFolder( const TOOL_EVENT& aEvent );

    /// A key-sequence root ran: wait for the sequence's next key (Altium-style note, #key-sequences)
    int KeySequence( const TOOL_EVENT& aEvent );

    /// Sets up handlers for various events.
    void setTransitions() override;

    int Execute( const wxString& aExecutible, const wxString& aParam );

private:
    /// Pointer to the currently used edit frame.
    EDA_BASE_FRAME* m_frame;

    /// The common roots of the frame's own key sequences (TOOLS_HOLDER::GetKeySequenceSpec()), read at each Reset().
    /// This tool takes those roots only: a root the frame lacks is taken by no tool there, so its key goes on to the
    /// frame's own action on that key or as if unbound (#901, #938).
    std::vector<const TOOL_ACTION*> m_keySequenceRoots;

    static wxString m_bugReportTemplate;
};

#endif
