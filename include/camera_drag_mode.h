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

#ifndef CAMERA_DRAG_MODE_H
#define CAMERA_DRAG_MODE_H

/// What a mouse drag in the 3D viewer does to the camera.
enum class CAMERA_DRAG_MODE
{
    NONE,  ///< the drag does nothing
    ORBIT, ///< the drag rotates the board
    PAN    ///< the drag moves the board in the view
};

/**
 * What a drag with these buttons held does to the 3D viewer's camera. The left button always orbits, and so does
 * Shift+right-drag; the right button without Shift, and the middle button, pan when their setting
 * (\a aDoesRightDragPan, \a aDoesMiddleDragPan) says so.
 */
inline CAMERA_DRAG_MODE Camera3DDragMode( bool aIsLeftDown, bool aIsMiddleDown, bool aIsRightDown, bool aIsShiftHeld,
                                          bool aDoesMiddleDragPan, bool aDoesRightDragPan )
{
    if( aIsLeftDown )
        return CAMERA_DRAG_MODE::ORBIT;

    if( aIsRightDown && aIsShiftHeld )
        return CAMERA_DRAG_MODE::ORBIT;

    if( ( aIsMiddleDown && aDoesMiddleDragPan ) || ( aIsRightDown && aDoesRightDragPan ) )
        return CAMERA_DRAG_MODE::PAN;

    return CAMERA_DRAG_MODE::NONE;
}

#endif // CAMERA_DRAG_MODE_H
