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

#ifndef ZONE_NEW_POUR_H
#define ZONE_NEW_POUR_H

#include <memory>

#include <layer_ids.h>

class BOARD;
class ZONE;


/**
 * The Polygon Pour Manager's New Polygon from... (Altium's, #298): a new pour copied from the selected one, or one that
 * follows the board's outline. The new pour is the caller's to name, add to the board and commit.
 */
namespace POLYGON_POURS
{

/**
 * Selected Polygon: the pour's outline, layers, net, settings and custom properties (its class among them) in a new
 * pour of its own id, unpoured, neither shelved nor locked, so it lists as modified.
 */
std::unique_ptr<ZONE> NewPourFromPour( const ZONE& aPour );

/**
 * Board Outline: a new pour whose outline is each outer outline of the board, holes left out (the filler keeps a pour
 * off the board's cut-outs). With \a aTemplate, the new pour has its layers, net, settings and custom properties, as
 * NewPourFromPour gives; without, it is on \a aLayer with the board's default pour settings and no net. Null when the
 * board has no closed outline.
 */
std::unique_ptr<ZONE> NewPourFromBoardOutline( BOARD& aBoard, PCB_LAYER_ID aLayer, const ZONE* aTemplate );

} // namespace POLYGON_POURS

#endif // ZONE_NEW_POUR_H
