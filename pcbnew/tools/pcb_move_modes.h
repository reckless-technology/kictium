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

#ifndef PCB_MOVE_MODES_H
#define PCB_MOVE_MODES_H

#include <map>
#include <vector>

#include <wx/string.h>

#include <math/vector2d.h>
#include <geometry/eda_angle.h>

class FOOTPRINT;


/**
 * @file pcb_move_modes.h
 * The modes of an Altium-style move that need no window to decide: how the moving part's net lines are shown (`N`),
 * and which of several moving parts is on the cursor (`Shift+Tab`).
 */

/// How the ratsnest of the part being moved is drawn, in the order `N` cycles them
enum class NET_LINE_CONNECT_MODE
{
    PAD_TO_PAD, ///< from each pad of the moving part to the nearest pad of the same net that stays
    BREAKS,     ///< one line per net, the shortest connection between the moving part and the rest of the net
    HIDDEN      ///< none
};

/// The mode after this one, the first after the last
NET_LINE_CONNECT_MODE NextNetLineConnectMode( NET_LINE_CONNECT_MODE aMode );

/// The mode as the heads-up display and the status bar word it: "Pad To Pad", "Breaks", "Hidden"
wxString NetLineConnectModeName( NET_LINE_CONNECT_MODE aMode );

/// A pad that moves, as the net lines see it
struct MOVING_PAD_POINT
{
    int      m_netCode = 0;
    VECTOR2I m_position;
};

/// One net line
struct NET_LINE
{
    int      m_netCode = 0;
    VECTOR2I m_from;
    VECTOR2I m_to;
};

/**
 * The Pad To Pad lines: one from each moving pad that has a net (net code above zero) to the nearest staying pad of
 * the same net. A moving pad with no staying pad on its net has no line.
 *
 * @param aStayingPads the positions of the pads that do not move, by net code.
 */
std::vector<NET_LINE> PadToPadLines( const std::vector<MOVING_PAD_POINT>&        aMovingPads,
                                     const std::map<int, std::vector<VECTOR2I>>& aStayingPads );

/// The index of the point nearest \a aPoint (the first of equals), or -1 when there are none
int NearestPointIndex( const std::vector<VECTOR2I>& aPoints, const VECTOR2I& aPoint );

/**
 * How a footprint was turned during a move, to be applied once where the other side of a Shift+R hand-over picks it up.
 * The position is the one it has at the pick-up, with the rotation and flip already applied there, so a move of
 * MOVE_HAND_OVER::offset from it reaches where the part was.
 */
struct MOVE_HAND_OVER_POSE
{
    FOOTPRINT* footprint = nullptr;
    VECTOR2I   position;
    EDA_ANGLE  orientation;
    bool       isFlipped = false;
};

/**
 * What a move and the router's footprint drag pass to one another when Shift+R switches between them (Component
 * Re-route). The board is put back as it was picked up before either starts, so the receiving loop begins from the
 * pick-up, turns the footprints as \a poses say and applies the offset itself, which keeps the whole of the two a
 * single undo step.
 */
struct MOVE_HAND_OVER
{
    VECTOR2I offset;                  ///< how far the parts are from where they were picked up
    bool     isComponentMove = false; ///< the move began as Move Component, which asks for another part after Esc

    /// The footprints that were rotated or flipped, as they are turned at the pick-up. Empty when none was.
    std::vector<MOVE_HAND_OVER_POSE> poses;
};

/// Put the footprint of \a aPose in its flip, orientation and position, whatever it has now
void ApplyMoveHandOverPose( const MOVE_HAND_OVER_POSE& aPose );

#endif // PCB_MOVE_MODES_H
