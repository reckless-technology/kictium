/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2022 Mikolaj Wielgus.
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

#include "netlist_exporter_spice_model.h"
#include <sim/spice_name_codec.h>

#include <set>

#include <sch_screen.h>
#include <string_utils.h>
#include <project.h>
#include <richio.h>


void NETLIST_EXPORTER_SPICE_MODEL::WriteHead( OUTPUTFORMATTER& aFormatter, unsigned aNetlistOptions [[maybe_unused]] )
{
    aFormatter.Print( 0, "*\n" );
    aFormatter.Print( 0, "\n" );
    aFormatter.Print( 0, ".subckt %s\n", TO_UTF8( m_schematic->Project().GetProjectName() ) );

    std::set<std::string> names;

    for( const wxString& net : GetNets() )
        names.insert( net.utf8_string() );

    const std::map<std::string, std::string> spiceNames = SPICE_NAME_CODEC::NetNames( names );

    for( auto const& [key, port] : m_ports )
    {
        wxString portDir;

        switch( port.m_dir )
        {
        case L_INPUT: portDir = "input"; break;
        case L_OUTPUT: portDir = "output"; break;
        case L_BIDI: portDir = "inout"; break;
        case L_TRISTATE: portDir = "tristate"; break;
        case L_UNSPECIFIED: portDir = "passive"; break;
        default: wxFAIL_MSG( "Invalid port direction" ); break;
        }

        // The port as the body names its node
        const auto renamed = GetNetNames().find( key );
        wxString   netName = port.m_name;

        if( renamed != GetNetNames().end() )
            netName = renamed->second;
        else
            ConvertToSpiceMarkup( &netName );

        const auto        it = spiceNames.find( netName.utf8_string() );
        const std::string node =
                it != spiceNames.end() ? it->second : SPICE_NAME_CODEC::EncodeNetName( netName.utf8_string() );

        aFormatter.Print( 0, "+       %s ; %s\n", node.c_str(), TO_UTF8( portDir ) );
    }

    aFormatter.Print( 0, "\n\n" );
}


void NETLIST_EXPORTER_SPICE_MODEL::WriteTail( OUTPUTFORMATTER& aFormatter, unsigned aNetlistOptions [[maybe_unused]] )
{
    aFormatter.Print( 0, "\n.ends\n" );
}


bool NETLIST_EXPORTER_SPICE_MODEL::ReadSchematicAndLibraries( unsigned aNetlistOptions, REPORTER& aReporter )
{
    CONNECTIVITY_SCOPE connectivity( *this );

    readPorts( aNetlistOptions );

    return NETLIST_EXPORTER_SPICE::ReadSchematicAndLibraries( aNetlistOptions, aReporter );
}


wxString NETLIST_EXPORTER_SPICE_MODEL::GenerateItemPinNetName( const wxString& aNetName, int& aNcCounter ) const
{
    wxString netName = aNetName;

    if( m_ports.count( netName ) )
        netName = m_ports.at( netName ).m_name;

    return NETLIST_EXPORTER_SPICE::GenerateItemPinNetName( netName, aNcCounter );
}


bool NETLIST_EXPORTER_SPICE_MODEL::isTopPort( const wxString& aNetName ) const
{
    const auto port = m_ports.find( aNetName );

    return port != m_ports.end() && port->second.m_isTop;
}


void NETLIST_EXPORTER_SPICE_MODEL::readPorts( unsigned aNetlistOptions )
{
    for( const SCH_SHEET_PATH& sheet : BuildSheetList( aNetlistOptions ) )
    {
        for( SCH_ITEM* item : sheet.LastScreen()->Items().OfType( SCH_HIER_LABEL_T ) )
        {
            SCH_LABEL_BASE* label = static_cast<SCH_LABEL_BASE*>( item );

            if( const auto netName = itemNetName( *label, sheet ) )
            {
                wxString   labelText = label->GetShownText( &sheet, FOR_NETNAME );
                const auto port =
                        m_ports.try_emplace( *netName, PORT_INFO{ labelText, label->GetShape(), false } ).first;

                port->second.m_isTop |= sheet.size() == 1;
            }
        }
    }
}
