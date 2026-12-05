/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2014-2015 Jean-Pierre Charras, jp.charras at wanadoo.fr
 * Copyright (C) 2008-2015 Wayne Stambaugh <stambaughw@verizon.net>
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


#include <executable_names.h>

#include <utility>

// clang-format off
#ifdef __WINDOWS__
const wxString KICAD_EXE           ( wxS( KICAD_MANAGER_PROGRAM ".exe" ) );
const wxString KICAD_CLI_EXE       ( wxS( KICAD_CLI_PROGRAM ".exe" ) );
const wxString CVPCB_EXE           ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_CVPCB ".exe" ) );
const wxString PCBNEW_EXE          ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_PCBNEW ".exe" ) );
const wxString EESCHEMA_EXE        ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_EESCHEMA ".exe" ) );
const wxString GERBVIEW_EXE        ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_GERBVIEW ".exe" ) );
const wxString PCB_CALCULATOR_EXE  ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_PCB_CALCULATOR ".exe" ) );
const wxString PL_EDITOR_EXE       ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_PL_EDITOR ".exe" ) );
#else
const wxString KICAD_EXE           ( wxS( KICAD_MANAGER_PROGRAM ) );
const wxString KICAD_CLI_EXE       ( wxS( KICAD_CLI_PROGRAM ) );
const wxString CVPCB_EXE           ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_CVPCB ) );
const wxString PCBNEW_EXE          ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_PCBNEW ) );
const wxString EESCHEMA_EXE        ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_EESCHEMA ) );
const wxString GERBVIEW_EXE        ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_GERBVIEW ) );
const wxString PCB_CALCULATOR_EXE  ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_PCB_CALCULATOR ) );
const wxString PL_EDITOR_EXE       ( wxS( KICAD_PROGRAM_PREFIX KICAD_SHORT_PL_EDITOR ) );
#endif
// clang-format on


wxString GetStockProgramName( const wxString& aProgramName )
{
    wxString name = aProgramName.Lower();

    // The Windows program names carry .exe (as KiCad's do), which is not part of the program's name
    if( name.EndsWith( wxS( ".exe" ) ) )
        name.RemoveLast( 4 );

    if( name == wxS( KICAD_MANAGER_PROGRAM ) )
        return wxS( "kicad" );

    if( name == wxS( KICAD_CLI_PROGRAM ) )
        return wxS( "kicad-cli" );

    if( name.StartsWith( wxS( KICAD_PROGRAM_PREFIX ) ) )
    {
        // The short names (sch, pcb) stand for the names of the sources and of the build directories
        static const std::pair<const wxChar*, const wxChar*> shortToStock[] = {
            { wxS( KICAD_SHORT_EESCHEMA ), wxS( "eeschema" ) },
            { wxS( KICAD_SHORT_PCBNEW ), wxS( "pcbnew" ) },
            { wxS( KICAD_SHORT_GERBVIEW ), wxS( "gerbview" ) },
            { wxS( KICAD_SHORT_PL_EDITOR ), wxS( "pl_editor" ) },
            { wxS( KICAD_SHORT_PCB_CALCULATOR ), wxS( "pcb_calculator" ) },
            { wxS( KICAD_SHORT_CVPCB ), wxS( "cvpcb" ) },
        };

        name = name.Mid( wxString( wxS( KICAD_PROGRAM_PREFIX ) ).length() );

        for( const auto& [shortName, stockName] : shortToStock )
        {
            if( name == shortName )
                return stockName;
        }

        return name;
    }

    return name;
}
