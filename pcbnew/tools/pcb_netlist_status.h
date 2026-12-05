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

#ifndef PCB_NETLIST_STATUS_H
#define PCB_NETLIST_STATUS_H

#include <cstdint>
#include <map>
#include <set>
#include <vector>

#include <wx/string.h>

#include <eda_units.h>
#include <layer_ids.h>

class BOARD;

/**
 * The Netlist Status report (issue 302) and the net lengths of the Board Report. Both read what the board already
 * knows: the connectivity engine's ratsnest for what is left to route, and the length calculator the Net Inspector
 * uses for what is routed. Nothing here touches the schematic.
 */

/// What the board knows about one net
struct NET_STATUS
{
    int      netCode = 0;
    wxString name;
    int      padCount = 0;
    int      viaCount = 0;

    int64_t                         routedLength = 0; ///< tracks, vias and pad-to-die, internal units
    std::map<PCB_LAYER_ID, int64_t> layerLengths;     ///< the track length on each copper layer

    int     unroutedConnections = 0; ///< ratsnest edges, the connections still to be made
    int64_t unroutedLength = 0;      ///< their airline length, internal units

    bool IsComplete() const { return unroutedConnections == 0; }
};

/**
 * Every net with something on it (a pad, a track or a via), ordered by name.
 *
 * @param aOnlyNetCodes when not null, only these nets
 */
std::vector<NET_STATUS> CollectNetStatus( const BOARD& aBoard, const std::set<int>* aOnlyNetCodes = nullptr );

/// The report behind Reports > Netlist Status: totals, then one line per net
wxString BuildNetlistStatusReport( const BOARD& aBoard, EDA_UNITS aUnits );

/// One net's line in that report
wxString BuildNetStatusLine( const BOARD& aBoard, const NET_STATUS& aStatus, EDA_UNITS aUnits );

#endif // PCB_NETLIST_STATUS_H
