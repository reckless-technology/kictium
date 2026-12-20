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

#pragma once

#include <layer_ids.h>
#include <optional>
#include <vector>

#include <wx/arrstr.h> // for MSVC to see std::vector<wxString> is exported from wx
#include <wx/string.h>

#include <geometry/eda_angle.h>
#include <math/vector2d.h>
#include <zone_settings.h>

class BOARD;
class ZONE;
class ZONE_SETTINGS;


/**
 * What the Altium-style polygon pour commands count (Tools > Polygon Pours, #298).
 *
 * A polygon pour is a copper zone of the board: not a rule area, not a teardrop area and not a footprint's. KiCad's
 * zone filler does the pouring; these are the states around it.
 *
 * *Modified* is the zone's own "needs refill" flag (set whenever its outline or its settings change, cleared by a
 * fill), or a pour that has no fill at all, as a new or restored pour has. A *shelved* pour is hidden, outline
 * included, and has no fill; the shelved state is saved in the board file, as the custom property
 * "kictium_shelved" of each shelved pour.
 */
namespace POLYGON_POURS
{
/// True for a zone the pour commands manage.
bool IsPour( const ZONE& aZone );

/// True for a pour that has changed since it was last poured, or has not been poured: "Modified".
bool IsModified( const ZONE& aZone );

/// True for a polygon pour cutout, Altium's Place > Polygon Pour Cutout: a rule area of the board that keeps copper
/// pours out and nothing else. It is drawn as a dashed outline with no fill (#298).
bool IsPourCutout( const ZONE& aZone );

/// The width, in board units, the dashes of a placed cutout's outline are sized from (a dash is a few times it long)
int PourCutoutDashWidth();

/// The three fill styles of a pour, Altium's Solid, Hatched and None tabs
enum class POUR_FILL_STYLE
{
    SOLID,
    HATCHED,
    NONE ///< an outline only, never filled
};

/// The fill style of \a aZone or of \a aSettings.
POUR_FILL_STYLE FillStyleOf( const ZONE& aZone );
POUR_FILL_STYLE FillStyleOf( const ZONE_SETTINGS& aSettings );

/// Set the fill style of \a aZone, which then needs refilling, or of \a aSettings.
void SetFillStyle( ZONE& aZone, POUR_FILL_STYLE aStyle );
void SetFillStyle( ZONE_SETTINGS& aSettings, POUR_FILL_STYLE aStyle );

/// The translated names of the fill styles, in the order of POUR_FILL_STYLE: Solid, Hatched, None.
wxArrayString FillStyleNames();

/// A hatched pour's Grid Size, Altium's: the pitch of its lines, a line's width and the gap between two.
int HatchGridSize( const ZONE_SETTINGS& aSettings );

/// Set a hatched pour's Grid Size, the line width kept; a grid narrower than a line leaves no gap.
void SetHatchGridSize( ZONE_SETTINGS& aSettings, int aGridSize );

/// Set a hatched pour's Track Width, the Grid Size kept where it can be.
void SetHatchTrackWidth( ZONE_SETTINGS& aSettings, int aWidth );

/// The translated names of the hatch modes, in the order of HATCH_MODE: 90 Degree, 45 Degree, Horizontal, Vertical.
wxArrayString HatchModeNames();

/// The short forms of HatchModeNames(), for a row too narrow for the names: 90°, 45°, Horiz., Vert.
wxArrayString HatchModeShortNames();

/**
 * Copy the fill of \a aFrom to \a aTo, or to \a aZone: the style and its fields (island removal and area, minimum
 * width, the hatch's width, gap, orientation and lines, the pads' surround, the minimum primitive length) and what it
 * pours over; nothing else.
 */
void CopyPourFill( const ZONE_SETTINGS& aFrom, ZONE_SETTINGS& aTo );
void CopyPourFill( const ZONE_SETTINGS& aFrom, ZONE& aZone );

/// What Place > Polygon Pour Cutout makes: a rule area on \a aLayer that keeps copper pours out and allows
/// everything else, with no hatching.
void MakePourCutoutSettings( ZONE_SETTINGS& aSettings, PCB_LAYER_ID aLayer );

/// How many pours there are of each state; the numbers in the captions of the Tools > Polygon Pours menu.
struct COUNTS
{
    int m_all = 0;       ///< pours, shelved or not
    int m_shelvable = 0; ///< pours that are not shelved: what "Shelve" acts on
    int m_shelved = 0;   ///< pours that are shelved: what "Restore" acts on
    int m_modified = 0;  ///< pours that are modified and not shelved: what "Repour Modified" acts on
    int m_selected = 0;  ///< pours among the selected items that are not shelved: what "Repour Selected" acts on
    int m_violating = 0; ///< pours a DRC marker names, not shelved: what "Repour Violating Polygons" acts on
};

/// Count the pours of \a aBoard. \a aSelected is the zones among the selected items (null for none).
COUNTS Count( const BOARD& aBoard, const std::vector<ZONE*>* aSelected = nullptr );

/// The pours that are modified and not shelved, in board order.
std::vector<ZONE*> ModifiedPours( const BOARD& aBoard );

/// The pours that are not shelved, in board order.
std::vector<ZONE*> ShelvablePours( const BOARD& aBoard );

/// The pours that are shelved, in board order.
std::vector<ZONE*> ShelvedPours( const BOARD& aBoard );

/// The pours that are not shelved and that a DRC marker of \a aBoard names, a waived marker aside, in board order.
std::vector<ZONE*> ViolatingPours( const BOARD& aBoard );

/// Shelve \a aZone: hidden and unfilled, and no longer refilled. Nothing is committed; the caller owns the undo step.
void Shelve( ZONE& aZone );

/// Restore \a aZone: shown again, unfilled, so that it is modified until it is repoured.
void Restore( ZONE& aZone );

/// @name The captions of Tools > Polygon Pours, with the counts they show and the `&` mnemonic of each entry.
///@{
wxString RepourAllCaption( const COUNTS& aCounts );
wxString RepourSelectedCaption( const COUNTS& aCounts );
wxString RepourModifiedCaption( const COUNTS& aCounts );
wxString RepourViolatingCaption( const COUNTS& aCounts );
wxString ShelveCaption( const COUNTS& aCounts );
wxString RestoreCaption( const COUNTS& aCounts );
///@}

/// The status bar's text while Repour All or Repour Modified runs, as Altium shows it beside its progress bar (#298)
wxString RepouringStatusText();

/// @name The Polygon Pour Manager's Outline Vertices table (#298)
///@{

/// One corner of a pour's outline, as a row of the table lists it
struct OUTLINE_VERTEX
{
    int      m_outline;  ///< which outline of the pour; a pour drawn as one shape has only outline 0
    int      m_hole;     ///< which hole of that outline, or -1 for the outline itself
    int      m_index;    ///< the corner's place in its outline or hole
    VECTOR2I m_position; ///< where it is, in board units
};

/// The corners of \a aZone's outlines and holes, in order: the table's rows
std::vector<OUTLINE_VERTEX> OutlineVertices( const ZONE& aZone );

/// Move the corner of row \a aRow to \a aPosition. False, and nothing changed, for a row that is not there.
bool MoveOutlineVertex( ZONE& aZone, size_t aRow, const VECTOR2I& aPosition );

/// Add a corner after row \a aRow, halfway along the edge to the next corner of the same outline or hole ("Add").
bool InsertOutlineVertex( ZONE& aZone, size_t aRow );

/// Remove the corner of row \a aRow. False, and nothing changed, where its outline or hole would be left with fewer
/// than three corners.
bool RemoveOutlineVertex( ZONE& aZone, size_t aRow );

///@}

/// @name Altium's pour options on KiCad's settings (#298)
///@{

/**
 * Remove Dead Copper and Remove Islands Less Than as KiCad's one island setting, whose islands are copper connected to
 * nothing. Dead copper removed is Always; otherwise small islands removed is Below area limit; neither is Never. With
 * dead copper removed, small islands that are connected stay: KiCad removes no connected copper.
 */
ISLAND_REMOVAL_MODE IslandRemovalFor( bool aIsRemovingDeadCopper, bool aIsRemovingSmallIslands );

/// The two check boxes for KiCad's island setting, the other way round
bool IsRemovingDeadCopper( ISLAND_REMOVAL_MODE aMode );
bool IsRemovingSmallIslands( ISLAND_REMOVAL_MODE aMode );

/// Remove Necks Less Than as KiCad's minimum width, always on: unticked is the smallest width the filler accepts
int  MinimumWidthFor( bool aIsRemovingNecks, int aNeckWidth );
bool IsRemovingNecks( int aMinimumWidth );

/// Altium's Hatch Mode, on KiCad's hatch orientation and the pour's hatch lines (`ZONE::GetHatchFillLines`)
enum class HATCH_MODE
{
    DEGREES_90, ///< lines both ways, square to the axes
    DEGREES_45, ///< lines both ways, at 45 degrees
    HORIZONTAL, ///< lines one way only, along the orientation
    VERTICAL    ///< lines one way only, across the orientation
};

/**
 * The mode a pour's hatch shows. Horizontal and Vertical are their lines at any orientation. Lines both ways are 90
 * Degree at an orientation of 0 or 90 (and their turns by 180), 45 Degree at 45 or 135, and no mode at any other
 * angle, which KiCad's orientation alone says.
 */
std::optional<HATCH_MODE> HatchModeFor( HATCH_FILL_LINES aLines, const EDA_ANGLE& aOrientation );

/**
 * Pick \a aMode: 90 Degree and 45 Degree set lines both ways at an orientation of 0 and 45; Horizontal and Vertical
 * set their lines and leave the orientation as it is.
 */
void ApplyHatchMode( HATCH_MODE aMode, HATCH_FILL_LINES& aLines, EDA_ANGLE& aOrientation );

///@}

/// @name The Polygon Pour Manager's menus (T G M, #298)
///@{

/// What an entry of the manager's Shelving..., Locking... and Violations... menus does to a pour
enum class POUR_CHANGE
{
    SHELVE,
    UNSHELVE, ///< Restore: shown again, unpoured
    LOCK,
    UNLOCK,
    IGNORE_VIOLATIONS, ///< Ignore On-Line DRC Violations
    KEEP_VIOLATIONS
};

/// True when \a aChange would alter \a aZone: a pour not already in the state the change makes.
bool IsChangedBy( const ZONE& aZone, POUR_CHANGE aChange );

/// Make \a aChange to the pours of \a aZones it alters, and return them. Nothing is committed.
std::vector<ZONE*> Change( const std::vector<ZONE*>& aZones, POUR_CHANGE aChange );

/// Which pours an entry of the manager's Repour... menu fills
enum class REPOUR_SCOPE
{
    MODIFIED_POURS,  ///< Modified Polygons
    SELECTED_POURS,  ///< Selected Polygons
    VIOLATING_POURS, ///< Violating Polygons: those a DRC marker names
    ALL_POURS        ///< Force Repour All Polygons
};

/**
 * The pours of \a aZones that \a aScope repours, leaving out shelved ones. \a aSelected is the manager's selected
 * pour (null for none); \a aBoard's DRC markers, those excluded aside, say which pours are violating.
 */
std::vector<ZONE*> PoursToRepour( const BOARD& aBoard, const std::vector<ZONE*>& aZones, const ZONE* aSelected,
                                  REPOUR_SCOPE aScope );

/**
 * The pours an edit repours at once, by the two Polygon Rebuild preferences (Altium's Repour Polygons After
 * Modification and Repour all dependent polygons after editing). With \a aIsRepouringModified on, the pours the edit
 * modified are repoured. With \a aIsRepouringDependent on, so are the pours that depend on what the edit changed:
 * those \a aDamagedPours names (the pours the edit changed and every pour its copper reaches) that the edit did not
 * itself modify. With both off nothing is. A shelved pour, an outline-only pour and anything that is not a polygon
 * pour is never repoured. The result is in the order of the lists, each pour once (by UUID: the before-image of a
 * modified pour is not a dependent pour, #882).
 *
 * @param aModifiedPours the zones the edit modified
 * @param aDamagedPours the zones the edit changed or whose area on a layer it changed
 */
std::vector<ZONE*> PoursToRepourAfterEdit( bool aIsRepouringModified, bool aIsRepouringDependent,
                                           const std::vector<ZONE*>& aModifiedPours,
                                           const std::vector<ZONE*>& aDamagedPours );

/**
 * What a commit does with the pours its edit damages: the auto refill refills them all; without it, the two Polygon
 * Rebuild preferences repour some (#PoursToRepourAfterEdit); with all three off, the damage is not even tracked.
 */
struct REPOUR_POLICY
{
    bool isAutoRefilling = false;      ///< Preferences > Editing Options, refill zones automatically
    bool isRepouringModified = false;  ///< Polygon Rebuild, repour polygons after modification
    bool isRepouringDependent = false; ///< Polygon Rebuild, repour all dependent polygons after editing

    /// Whether a commit must find the pours its edit damages
    bool IsTrackingDamage() const { return isAutoRefilling || isRepouringModified || isRepouringDependent; }
};

/**
 * The pours a commit marks for refilling: with the auto refill, every one of \a aDamagedPours, as it is (rule areas
 * and repeats included); without it, #PoursToRepourAfterEdit's, by the two Polygon Rebuild preferences.
 */
std::vector<ZONE*> PoursToRefillAfterCommit( const REPOUR_POLICY& aPolicy, const std::vector<ZONE*>& aModifiedPours,
                                             const std::vector<ZONE*>& aDamagedPours );

/// The caption of a Repour... entry, with its live count, "Modified Polygons (3)"; the last has none
wxString RepourScopeCaption( REPOUR_SCOPE aScope, int aCount );

///@}

/// Shelves the pours whose ids are listed. The old home of the shelved state was the project's local settings
/// (`board.shelved_pours`); this reads it.
void ApplyShelvedIds( BOARD& aBoard, const std::vector<wxString>& aIds );

/// Moves the shelved state out of the project's local settings, once: when the board holds no shelved pour and the
/// ids are not empty, shelves those pours. Returns true when any pour was shelved, so the board has changed and its
/// next save writes the state into the board file.
bool MigrateShelvedIds( BOARD& aBoard, const std::vector<wxString>& aIds );

/// Unfills the shelved and outline-only pours that carry a fill, as a program that does not know those states may have
/// refilled them. Neither has a fill in the file's fill state or in memory.
void UnfillShelved( BOARD& aBoard );

} // namespace POLYGON_POURS
