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


#ifndef PCB_CONNECTING_COPPER_H
#define PCB_CONNECTING_COPPER_H

#include <set>
#include <vector>

class BOARD;
class FOOTPRINT;
class PCB_TRACK;

/**
 * The copper that joins the given footprints to each other: the tracks, arcs and vias on the shortest way, through
 * connected copper, from a pad of one of the footprints to a pad of another of them on the same net. It is what
 * Altium's Shift+Tab while moving takes along with the parts. A branch off that way to a pad that stays is not on it,
 * so it is left. Zones are not copper of this kind.
 *
 * @param aBoard the board, whose connectivity is built.
 * @param aMoving the footprints that move.
 */
std::vector<PCB_TRACK*> ConnectingCopper( BOARD& aBoard, const std::set<const FOOTPRINT*>& aMoving );

#endif // PCB_CONNECTING_COPPER_H
