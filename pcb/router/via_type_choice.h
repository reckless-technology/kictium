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

#ifndef VIA_TYPE_CHOICE_H
#define VIA_TYPE_CHOICE_H

#include <vector>

#include <layer_ids.h>
#include <pcb_track_types.h>

class BOARD_STACKUP;

/**
 * The via types a route can change layer through, while a via is on the cursor (R10, #528): what `6` steps through and
 * `8` lists, as Altium's "all possible via types that could be used during that layer change".
 *
 * A through via always.  A blind via when one of the two layers is outside and the other inside, a buried via when both
 * are inside; between the two outside layers a through via is the only one.  A micro via when the stackup puts exactly
 * one dielectric between the two layers and it is not core, as the micro via checks of DRC have it.  The order is the
 * order `6` steps in: through, then blind or buried, then micro.
 *
 * @param aStackup the board's stackup, or its default one
 * @param aFrom the layer the route is on
 * @param aTo the layer the via takes it to
 * @return the possible types, through first
 */
std::vector<VIATYPE> PossibleViaTypes( const BOARD_STACKUP& aStackup, PCB_LAYER_ID aFrom, PCB_LAYER_ID aTo );


/**
 * The via type `6` steps to.
 *
 * @param aTypes the possible types, from PossibleViaTypes()
 * @param aCurrent the via's type now
 * @return the type after @a aCurrent in @a aTypes, round to the first; the first when @a aCurrent is not among them
 */
VIATYPE NextViaType( const std::vector<VIATYPE>& aTypes, VIATYPE aCurrent );

#endif // VIA_TYPE_CHOICE_H
