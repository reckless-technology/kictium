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

#ifndef SLOW_CLICK_H
#define SLOW_CLICK_H

/// Whether the item a click lands on is the one thing selected, for the slow second click that edits text in place.
enum class CLICK_SELECTION_STATE
{
    NOT_SELECTED,         ///< the item is not selected
    SELECTED_WITH_OTHERS, ///< the item is selected along with others
    ONLY_SELECTED         ///< the item is the only thing selected
};

/// The longest a second click may wait and still be the slow second click that edits text in place.
constexpr int SLOW_CLICK_LIMIT_MILLISECONDS = 3000;

/**
 * Whether a click is the slow second click that opens in-place editing of text: a click on an item that is already
 * the only thing selected, \a aMillisecondsSinceLastClick after the click before (negative when there was none),
 * which is more than the system's double-click time \a aDoubleClickMilliseconds, since a faster one is a double
 * click, and not more than SLOW_CLICK_LIMIT_MILLISECONDS. The pointer must not have moved by more than the drag
 * threshold between the two clicks: \a aMotionPixels is how far it moved, \a aDragThresholdPixels the threshold.
 */
inline bool IsSlowSecondClick( int aMillisecondsSinceLastClick, int aDoubleClickMilliseconds, double aMotionPixels,
                               double aDragThresholdPixels, CLICK_SELECTION_STATE aSelectionState )
{
    if( aSelectionState != CLICK_SELECTION_STATE::ONLY_SELECTED || aMillisecondsSinceLastClick < 0 )
        return false;

    if( aMillisecondsSinceLastClick <= aDoubleClickMilliseconds
        || aMillisecondsSinceLastClick > SLOW_CLICK_LIMIT_MILLISECONDS )
    {
        return false;
    }

    return aMotionPixels <= aDragThresholdPixels;
}

#endif // SLOW_CLICK_H
