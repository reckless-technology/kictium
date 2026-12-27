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

#ifndef CENTER_BREAK_HANDLE_H
#define CENTER_BREAK_HANDLE_H

#include <optional>

#include <eda_item.h>
#include <kiid.h>
#include <math/box2.h>
#include <math/vector2d.h>

class BOARD;
class PCB_TRACK;
class SELECTION;

/**
 * The center handle of a selected straight track (#1086). A press on it breaks the segment, as Altium's "Break a
 * track segment" does; a press elsewhere on the track slides it. One rule decides both whether a press breaks and
 * whether the handle is drawn, so the dot is shown exactly where the press breaks.
 */
namespace CENTER_BREAK
{
/// How far from the segment's exact center, in screen pixels, a press is on the handle
constexpr double PRESS_RADIUS_PX = 6.0;

/// The shortest segment on screen with room for its corner, center and slide zones to be told apart
constexpr double MIN_LENGTH_PX = 48.0;

/// The dot that shows the handle, across, in screen pixels: its light center, inside the ring
constexpr double DOT_DIAMETER_PX = 5.0;

/// The ring around the dot, wide, in screen pixels, so the whole mark is DOT_DIAMETER_PX + 2 * RING_WIDTH_PX across.
/// Dark around a light dot, light around a dark one, so the dot stands off a track of either shade (Jonny,
/// 2026-12-26: "Darken the ring").
constexpr double RING_WIDTH_PX = 2.0;

/**
 * @param aTrack          a track
 * @param aWorldPerPixel  the view's world units per screen pixel
 * @return whether the track has a center handle at this scale: a straight, unlocked track of no differential pair,
 *         at least MIN_LENGTH_PX long on screen
 */
bool IsOffered( const PCB_TRACK& aTrack, double aWorldPerPixel );

/**
 * @param aTrack          a track
 * @param aPress          where the press is, in world units
 * @param aWorldPerPixel  the view's world units per screen pixel
 * @return whether the press is on the track's center handle at this scale
 */
bool IsPressed( const PCB_TRACK& aTrack, const VECTOR2I& aPress, double aWorldPerPixel );

/**
 * Whether a press breaks the track: only where its handle was showing when the button went down. That is a press on
 * the handle (IsPressed()) of a track selected before the press, not one the press itself selected, and not locked: a
 * locked track shows no handle, and a drag that overrides its lock unlocks it before the press is judged, so the lock
 * is passed as it was.
 *
 * @param aTrack          the track pressed on
 * @param aChosenPress    where the button went down, in world units, for a press on a track selected before it; empty
 *                        for any other drag, which never breaks
 * @param aWorldPerPixel  the view's world units per screen pixel
 * @param aWasLocked      whether the track was locked before the drag overrode its lock
 * @return whether the press breaks the track
 */
bool BreaksOnPress( const PCB_TRACK& aTrack, const std::optional<VECTOR2I>& aChosenPress, double aWorldPerPixel,
                    bool aWasLocked );
} // namespace CENTER_BREAK


/**
 * Draws the center handle of the one selected track while a press there breaks it, and nothing otherwise. It finds
 * the track by its identifier at each draw, so a track deleted or changed since is never drawn from a stale pointer.
 */
class CENTER_BREAK_HANDLE_ITEM : public EDA_ITEM
{
public:
    CENTER_BREAK_HANDLE_ITEM();

    /**
     * Shows the handle of a track, or of none.
     *
     * @param aBoard      the board the track is on, or nullptr for none
     * @param aTrack      the track, or an empty identifier for none
     * @param aSelection  the selection the track is in, read at each draw: no handle is drawn for a hover selection,
     *                    such as the one a right-click on an unselected track makes for its menu, since that track was
     *                    not selected by choice. Nullptr for none.
     */
    void SetTrack( BOARD* aBoard, const KIID& aTrack, const SELECTION* aSelection );

    /// @return the track whose handle may be shown, or nullptr: the track on the board, selected, and not by a hover
    const PCB_TRACK* Track() const;

    const BOX2I ViewBBox() const override;

    std::vector<int> ViewGetLayers() const override;

    void ViewDraw( int aLayer, KIGFX::VIEW* aView ) const override;

    wxString GetClass() const override { return wxT( "CENTER_BREAK_HANDLE_ITEM" ); }

#if defined( DEBUG )
    void Show( int aNestLevel [[maybe_unused]], std::ostream& aStream [[maybe_unused]] ) const override {}
#endif

private:
    BOARD*           m_board;
    KIID             m_track;
    bool             m_hasTrack;
    const SELECTION* m_selection;
};

#endif // CENTER_BREAK_HANDLE_H
