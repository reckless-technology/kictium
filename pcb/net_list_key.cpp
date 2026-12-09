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

#include "net_list_key.h"

#include <board.h>
#include <board_design_settings.h>
#include <netclass.h>
#include <netinfo.h>
#include <project.h>
#include <project/net_settings.h>
#include <project/project_local_settings.h>

#include <fmt/format.h>


std::string NetListKey( const BOARD& aBoard, const std::set<int>& aHiddenNets )
{
    // The Net Inspector has a column per copper layer, under the layer's name
    std::string key = fmt::format( "layers {}", aBoard.GetCopperLayerCount() );

    for( PCB_LAYER_ID layer : aBoard.GetEnabledLayers().CuStack() )
        key += fmt::format( " {}:{}", static_cast<int>( layer ), aBoard.GetLayerName( layer ).ToUTF8().data() );

    // The net classes, their colors, and the ones whose ratsnest is hidden
    if( const std::shared_ptr<NET_SETTINGS>& netSettings = aBoard.GetDesignSettings().m_NetSettings )
    {
        auto appendNetclass = [&]( const std::shared_ptr<NETCLASS>& aNetclass )
        {
            if( aNetclass )
            {
                key += fmt::format( "\nclass {} {}", aNetclass->GetName().ToUTF8().data(),
                                    aNetclass->GetPcbColor().ToHexString().ToUTF8().data() );
            }
        };

        appendNetclass( netSettings->GetDefaultNetclass() );

        for( const auto& [name, netclass] : netSettings->GetNetclasses() )
            appendNetclass( netclass );

        for( const auto& [net, color] : netSettings->GetNetColorAssignments() )
            key += fmt::format( "\ncolor {} {}", net.ToUTF8().data(), color.ToHexString().ToUTF8().data() );
    }

    if( PROJECT* project = aBoard.GetProject() )
    {
        for( const wxString& name : project->GetLocalSettings().m_HiddenNetclasses )
            key += fmt::format( "\nhidden class {}", name.ToUTF8().data() );
    }

    for( int netCode : aHiddenNets )
        key += fmt::format( "\nhidden net {}", netCode );

    // Each net, by name, with the net class it was given
    for( const NETINFO_ITEM* net : aBoard.GetNetInfo() )
    {
        const NETCLASS* netclass = net->GetNetClass();
        key += fmt::format( "\nnet {} {} {}", net->GetNetCode(), net->GetNetname().ToUTF8().data(),
                            netclass ? netclass->GetName().ToUTF8().data() : "" );
    }

    return key;
}
