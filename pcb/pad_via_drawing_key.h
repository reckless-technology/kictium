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

#ifndef PAD_VIA_DRAWING_KEY_H
#define PAD_VIA_DRAWING_KEY_H

#include <optional>
#include <string>

class BOARD;

/**
 * The board-wide settings that decide how pads and vias draw on the mask and paste layers, as one comparable value.
 *
 * A pad or via on a mask or paste layer takes its outline from the solder mask expansion and the paste margins, and
 * whether a via shows there at all from the tenting, covering, plugging, capping and filling defaults. Each comes from
 * the board's design settings or from the rules for those constraints. With net colors shown, a pad or via also draws
 * in its net class's or its net's color, so those are part of the key too. When none of them changed, every pad and via
 * draws as it did, and the view need not rebuild them: on a large board that rebuild is a noticeable part of the time
 * the rules editor's OK takes (#491).
 *
 * A mask or paste rule with a condition can match differently after any change to the board's classes, so its key is
 * never equal to an earlier one: the caller rebuilds, as it always did.
 *
 * @param aBoard is the board, with its DRC engine compiled from the current rules (if it has one).
 * @return the key, or nothing when the board's mask and paste drawing cannot be compared with an earlier state.
 */
std::optional<std::string> PadViaDrawingKey( const BOARD& aBoard );

#endif // PAD_VIA_DRAWING_KEY_H
