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

#ifndef NET_LIST_KEY_H
#define NET_LIST_KEY_H

#include <set>
#include <string>

class BOARD;

/**
 * What the editor's lists of nets show, as one comparable value.
 *
 * The Appearance panel's nets and net classes, the Net Inspector and the search pane's nets list show each net's name
 * and net class, each net class's color and visibility, each net's own color and visibility, and (in the Net
 * Inspector) a column per copper layer. When none of that changed, rebuilding those lists and the connectivity behind
 * the ratsnest gives the same result: on a large board that is a noticeable part of the time an OK in the rules editor
 * takes (#491).
 *
 * @param aBoard is the board, with its nets already given their net classes (BOARD::SynchronizeNetsAndNetClasses).
 * @param aHiddenNets is the set of net codes whose ratsnest is hidden.
 * @return the key.
 */
std::string NetListKey( const BOARD& aBoard, const std::set<int>& aHiddenNets );

#endif // NET_LIST_KEY_H
