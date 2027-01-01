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

#ifndef PCB_HEADS_UP_MODEL_H
#define PCB_HEADS_UP_MODEL_H

#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include <wx/gdicmn.h>
#include <wx/string.h>

#include <core/minoptmax.h>
#include <eda_units.h>
#include <kiid.h>
#include <length_delay_calculation/length_judgment.h>
#include <gal/color4d.h>
#include <geometry/geometry_utils.h>
#include <layer_ids.h>
#include <math/vector2d.h>
#include <pcb_track_types.h>
#include <tools/pcb_measure_model.h>
#include <router/pns_routing_settings.h>
#include <tools/pcb_move_modes.h>
#include <tools/pcb_move_placement.h>

class BASE_SCREEN;
class BOARD;
class DRC_VIOLATION_INDEX;

namespace KIGFX
{
class VIEW;
}

namespace PNS
{
class ITEM_SET;
class NODE;
class ROUTER;
class ROUTING_SETTINGS;
class SIZES_SETTINGS;
typedef void* NET_HANDLE;
} // namespace PNS

/**
 * The decisions behind the heads-up display that need no window (Altium-style note, #pcb-views): what the display says
 * for a given state of the editor, whether it is shown, and which item is under the cursor. The window asks for the
 * lines on a change of state and keeps nothing of the answers.
 */

/// The values of the heads-up display setting: on by default, or explicitly off, or explicitly on.
enum HEADS_UP_SETTING
{
    HEADS_UP_DEFAULT = -1,
    HEADS_UP_OFF = 0,
    HEADS_UP_ON = 1
};

/**
 * Whether the display is shown: it is, unless the setting is stored as off.
 */
bool IsHeadsUpShown( int aSetting );

/// The value to store when the display is toggled: the opposite of what is showing now, stored explicitly.
int ToggledHeadsUpSetting( int aSetting );

/// The corner styles of a route. Free angle is a mode of its own in the router, apart from the four corner modes.
enum class HEADS_UP_CORNER_MODE
{
    FREE_ANGLE,
    MITERED_45,
    ROUNDED_45,
    MITERED_90,
    ROUNDED_90
};

/// How the router treats what is in the way
enum class HEADS_UP_ROUTER_MODE
{
    IGNORE_OBSTACLES, ///< Highlight collisions with violations allowed (Shift+R's Ignore)
    WALK_AROUND,
    SHOVE,
    HIGHLIGHT_COLLISIONS
};

/// Where the track width or the via size being routed with came from
enum class HEADS_UP_WIDTH_SOURCE
{
    NET_CLASS, ///< the net class of the net, through the design rules
    USER,      ///< a size chosen from the track and via size list
    CUSTOM     ///< the custom track and via sizes of the router's size dialog
};

/// How hard the router glosses the track it lays: the router's optimizer effort, as Altium's gloss strength
enum class HEADS_UP_GLOSS
{
    OFF,   ///< no optimizing (PNS::OE_LOW)
    WEAK,  ///< merge segments (PNS::OE_MEDIUM)
    STRONG ///< the full optimizer (PNS::OE_FULL)
};

/// The kind of via a route places
enum class HEADS_UP_VIA_TYPE
{
    THROUGH,
    BLIND,  ///< from an outside layer to an inside one
    BURIED, ///< between two inside layers
    MICRO
};

/// The gloss strength the router's optimizer effort stands for
HEADS_UP_GLOSS HeadsUpGlossFromEffort( PNS::PNS_OPTIMIZATION_EFFORT aEffort );

/// The optimizer effort a gloss strength stands for
PNS::PNS_OPTIMIZATION_EFFORT EffortFromHeadsUpGloss( HEADS_UP_GLOSS aGloss );

/// The optimizer effort after \a aEffort when the gloss key is pressed: off, weak, strong, and round again
PNS::PNS_OPTIMIZATION_EFFORT NextGlossEffort( PNS::PNS_OPTIMIZATION_EFFORT aEffort );

/**
 * Which of the three width sources a router is on.
 *
 * @param aIsCustomSizeInUse the board design settings use the custom track and via size.
 * @param aIsNetClassWidthInUse the board design settings take the width from the net class.
 */
HEADS_UP_WIDTH_SOURCE HeadsUpWidthSource( bool aIsCustomSizeInUse, bool aIsNetClassWidthInUse );

/// Where a refused Ctrl+click's reason is said: exactly one of the two is set (#518)
struct FINISH_REFUSAL_SAYING
{
    wxString routeNotice; ///< on the routing line, while the heads-up display is shown
    wxString infoBar;     ///< in the info bar, while it is not: there is no other answer
};

/// Say a refused Ctrl+click's reason on the routing line when the heads-up display is shown, else in the info bar
FINISH_REFUSAL_SAYING SayFinishRefusal( const wxString& aReason, bool aIsHeadsUpShown );

/// A rule's limits, as the routing line says them; each absent where the rule sets none
struct HEADS_UP_LIMITS
{
    std::optional<long long> minimum;
    std::optional<long long> target;
    std::optional<long long> maximum;

    bool operator==( const HEADS_UP_LIMITS& aOther ) const = default;
};

/// A rule's limits in the routing line's terms
HEADS_UP_LIMITS HeadsUpLimits( const MINOPTMAX<int>& aLimits );

/// Where the route's net stands against its length rule (#519)
struct HEADS_UP_LENGTH_RULE
{
    HEADS_UP_LIMITS limits;                   ///< as the tuner takes them from the rules
    bool            isTimeDomain = false;     ///< the limits and the figures are delays, not lengths
    long long       routed = 0;               ///< the net as routed, with what is being laid
    long long       estimated = 0;            ///< routed, and the straight line on to the pad the route is heading for
    bool            isJudgedOnRouted = false; ///< the route has reached that pad, or has none left to reach
    LENGTH_JUDGMENT judgment = LENGTH_JUDGMENT::IN_RANGE; ///< as DRC judges, on routed or on the estimate

    bool operator==( const HEADS_UP_LENGTH_RULE& aOther ) const = default;
};

/**
 * Judge a route's net against its length rule as DRC will, on the estimate until the route has reached the pad it is
 * heading for, and on what is routed from then on (#519).
 *
 * @param aRouted the net as routed, with what is being laid: a length, or a delay when \a aIsTimeDomain.
 * @param aToTarget the straight line from the route's end to the pad it is heading for, in the same terms; absent or
 *                  zero once there is no such pad or the route is on it.
 */
HEADS_UP_LENGTH_RULE HeadsUpLengthRule( const MINOPTMAX<int>& aLimits, bool aIsTimeDomain, long long aRouted,
                                        std::optional<long long> aToTarget );

/// A differential pair's two members and their skew, as the routing line says them (#519)
struct HEADS_UP_PAIR_SKEW
{
    long long                      positive = 0;         ///< the positive member as routed, with what is being laid
    long long                      negative = 0;         ///< the negative member, likewise
    long long                      skew = 0;             ///< as DRC computes it: the shorter member less the longer
    bool                           isTimeDomain = false; ///< the figures and limits are delays, not lengths
    std::optional<HEADS_UP_LIMITS> limits;               ///< the skew rule's, absent with none
    bool          isJudged = false; ///< DRC measures this skew between the two members, so the line gives its verdict
    SKEW_JUDGMENT judgment = SKEW_JUDGMENT::IN_RANGE;

    bool operator==( const HEADS_UP_PAIR_SKEW& aOther ) const = default;
};

/**
 * A pair's members judged as DRC's skew check judges the shorter against the longer, its reference (#519).
 *
 * @param aIsBetweenMembers DRC measures the skew between the pair's two members; where it measures it against a
 *                          longer net of the rule's, the limits are shown with no verdict.
 */
HEADS_UP_PAIR_SKEW HeadsUpPairSkew( long long aPositive, long long aNegative, bool aIsTimeDomain,
                                    const std::optional<MINOPTMAX<int>>& aSkewLimits, bool aIsBetweenMembers );

/// What the router is doing, as the display's routing line shows it. Read from the router, never kept beside it.
struct HEADS_UP_ROUTE
{
    HEADS_UP_CORNER_MODE cornerMode = HEADS_UP_CORNER_MODE::MITERED_45;
    HEADS_UP_ROUTER_MODE routerMode = HEADS_UP_ROUTER_MODE::SHOVE;
    bool isLookAheadOn = false; ///< the segment ahead of the last click is shown but not fixed (fix_all_segments off)
    int  trackWidth = 0;        ///< internal units
    HEADS_UP_WIDTH_SOURCE widthSource = HEADS_UP_WIDTH_SOURCE::NET_CLASS;
    int                   viaDiameter = 0; ///< internal units
    int                   viaDrill = 0;    ///< internal units
    HEADS_UP_WIDTH_SOURCE viaSizeSource = HEADS_UP_WIDTH_SOURCE::NET_CLASS;
    HEADS_UP_VIA_TYPE     viaType = HEADS_UP_VIA_TYPE::THROUGH;
    HEADS_UP_GLOSS        gloss = HEADS_UP_GLOSS::WEAK;
    wxString              layerFrom;
    wxString              layerTo;                   ///< the layer a via takes the route to
    wxString              netName;                   ///< the net being routed
    long long             netLength = 0;             ///< internal units: the net as routed, with what is being laid
    long long             segmentLength = 0;         ///< internal units: the segment on the cursor
    bool                  isLengthGaugeShown = true; ///< the net length is said (Shift+G while routing toggles it)
    bool                  isDiffPair = false;        ///< a differential pair is being routed, which adds its gap
    int                   diffPairGap = 0;           ///< internal units: the gap between the pair's tracks
    HEADS_UP_WIDTH_SOURCE gapSource = HEADS_UP_WIDTH_SOURCE::NET_CLASS; ///< where the pair's gap came from
    std::optional<HEADS_UP_LENGTH_RULE> lengthRule;        ///< the net's length rule, when one applies (#519)
    std::optional<HEADS_UP_PAIR_SKEW>   pairSkew;          ///< a pair's two members and their skew (#519)
    std::optional<HEADS_UP_LENGTH_RULE> coupledLengthRule; ///< a pair's other member against its own length rule
    wxString           notice; ///< why the last Ctrl+click did not finish the route (#518), until the route moves on
    wxString           coupledNetName;      ///< that member's net
    std::optional<int> cornerRadius;        ///< the radius set for rounded corners' arcs, internal units
    std::optional<int> largestCornerRadius; ///< the largest that fits the corner on the cursor, if it has one

    bool operator==( const HEADS_UP_ROUTE& aOther ) const = default;
};

/// "radius 10mil", and what is shown instead when that does not fit the corner
wxString HeadsUpCornerRadiusText( int aRadius, std::optional<int> aLargest, EDA_UNITS aUnits );

/// How long the route being laid is, as the router has it now
struct HEADS_UP_ROUTE_LENGTHS
{
    long long laid = 0;    ///< the whole trace being laid, internal units
    long long segment = 0; ///< its last segment, the one on the cursor, internal units
};

/**
 * The lengths of the trace the router is laying.
 *
 * @param aTraces the placer's traces. A differential pair is two lines of the same length, so the first stands for it.
 */
HEADS_UP_ROUTE_LENGTHS HeadsUpRouteLengths( const PNS::ITEM_SET& aTraces );

/**
 * The length of copper the route being laid has already fixed, or has moved, on its own net: what the router's node
 * holds beyond the board as it was when the route began. The fixed segments of a route are in neither the board, which
 * the net length was measured from, nor the placer's trace, which starts at the last fixing click (#218).
 *
 * Tracks and arcs by their length; a via counts nothing here, as the board's measure of the net counts its vias.
 *
 * @param aNode the placer's current node, a branch of the router's world.
 * @param aNet the route's net.
 * @return the added length less the removed, in internal units; negative when the route has shortened the net.
 */
long long HeadsUpFixedRouteLength( PNS::NODE* aNode, PNS::NET_HANDLE aNet );

/**
 * The via type the routing line names. Every via command sets its own type when it puts its via on the cursor, and
 * nothing puts the router's sizes back once that via is placed, toggled off or left behind by the route's end, so
 * between vias the line names the type the next layer change would give (#1108): through, or the type chosen with `6`
 * or `8` where that change allows it (#1109). Its diameter and drill are then the ones that type takes, not the last
 * via's.
 *
 * @param aSizesViaType the type in the router's sizes.
 * @param aIsPlacingVia whether a via is on the cursor now.
 * @param aNextViaType the type the next layer change would give.
 */
VIATYPE HeadsUpViaType( VIATYPE aSizesViaType, bool aIsPlacingVia, VIATYPE aNextViaType );

/**
 * Make @a aSizes, a copy of the router's, say the via the routing line names: the via on the cursor as it is, or with
 * none there, a via of HeadsUpViaType() with the diameter and drill @a aSizesForType gives that type (#1108).
 *
 * @param aNextViaType the type the next layer change would give.
 * @param aSizesForType the diameter and drill a via of the given type takes between the layers the line shows.
 */
void HeadsUpShowNextVia( PNS::SIZES_SETTINGS& aSizes, bool aIsPlacingVia, VIATYPE aNextViaType,
                         const std::function<std::pair<int, int>( VIATYPE )>& aSizesForType );

/**
 * Where a via of @a aType takes its diameter and drill from, as ViaSizesForType() takes them: a micro via always from
 * the rules, any other from the custom size, the net class or the size list, as a track's width.
 */
HEADS_UP_WIDTH_SOURCE HeadsUpViaSizeSource( VIATYPE aType, bool aIsCustomSizeInUse, bool aIsNetClassViaInUse );

/**
 * Build the routing lines' state from the router's own settings.
 *
 * @param aIsDiffPair the router is laying a differential pair, so the width is the pair's and its gap and where that
 *                    came from (the same source as the width) are said too.
 * @param aNetName the net being routed.
 * @param aRoutedNetLength the length of the net before this route, internal units; the route being laid is added.
 * @param aLengths the route being laid.
 * @param aIsLengthGaugeShown whether the net length is said.
 */
HEADS_UP_ROUTE HeadsUpRouteFromRouter( const PNS::ROUTING_SETTINGS& aSettings, const PNS::SIZES_SETTINGS& aSizes,
                                       bool aIsDiffPair, HEADS_UP_WIDTH_SOURCE aWidthSource,
                                       HEADS_UP_WIDTH_SOURCE aViaSizeSource, const wxString& aLayerFrom,
                                       const wxString& aLayerTo, const wxString& aNetName, long long aRoutedNetLength,
                                       const HEADS_UP_ROUTE_LENGTHS& aLengths, bool aIsLengthGaugeShown );

/// What a drag of the router's has hold of
enum class HEADS_UP_DRAG_ITEM
{
    TRACK,  ///< a segment, slid with its neighbors keeping their angles
    CORNER, ///< the corner between two segments
    ARC,
    VIA,
    SEVERAL ///< several segments at once (PNS::MULTI_DRAGGER)
};

/// Which of the router's draggers a drag is in: what a click does depends on it
enum class HEADS_UP_DRAGGER
{
    SINGLE, ///< one track, corner, arc or via (PNS::DRAGGER)
    SEVERAL ///< several segments at once (PNS::MULTI_DRAGGER)
};

/// What the drag is, as it stands now, and what a click does with it (the dragger's FixRoute)
enum class HEADS_UP_DRAG_RESULT
{
    LEGAL,              ///< clear of the rules where it is, and a click puts it down there
    HELD,               ///< the router cannot resolve the cursor's place and shows the last legal one, which a click
                        ///< puts down
    BLOCKED,            ///< the router cannot resolve the cursor's place, and a click puts nothing down
    VIOLATION,          ///< it breaks the rules where it is, and a click puts nothing down
    VIOLATION_FORCIBLE, ///< it breaks the rules where it is, and only Ctrl+click puts it down
    VIOLATION_PUT_DOWN  ///< it breaks the rules where it is, and a click puts it down all the same
};

/// A drag of the router's in progress, as the display's drag lines show it. Read from the router, never kept beside it.
struct HEADS_UP_DRAG
{
    HEADS_UP_DRAG_ITEM   item = HEADS_UP_DRAG_ITEM::TRACK;
    bool                 isFreeAngle = false;                      ///< a free-angle drag, not a 45 degree one
    HEADS_UP_ROUTER_MODE routerMode = HEADS_UP_ROUTER_MODE::SHOVE; ///< how this drag treats what is in its way
    HEADS_UP_DRAG_RESULT result = HEADS_UP_DRAG_RESULT::LEGAL;
    wxString             netName;                   ///< the net being dragged
    long long            netLength = 0;             ///< internal units: the net as the drag has it now
    bool                 isLengthGaugeShown = true; ///< the net length is said (Shift+G toggles it, as in a route)

    bool operator==( const HEADS_UP_DRAG& aOther ) const = default;
};

/**
 * What a dragger has hold of, from its mode once it has started (PNS::DRAG_ALGO::Mode()).
 */
HEADS_UP_DRAG_ITEM HeadsUpDragItem( int aDragMode );

/**
 * How a drag treats what is in its way. A free-angle drag of one item, and one that could not resolve collisions where
 * it was grabbed, only highlight them whatever the router's mode (PNS::DRAGGER::Drag).
 *
 * @param aMode the mode the dragger drags in (DRAG_ALGO::CurrentMode()), which a drag keeps from its start.
 * @param aIsOnlyHighlighting the dragger was forced to highlight collisions (DRAG_ALGO::GetForceMarkObstaclesMode).
 * @param aAreViolationsAllowed the router allows violations (ROUTING_SETTINGS::AllowDRCViolations): highlighting them,
 *                              the drag is Shift+R's Ignore obstacles.
 */
HEADS_UP_ROUTER_MODE HeadsUpDragRouterMode( PNS::PNS_MODE aMode, bool aIsFreeAngle, bool aIsOnlyHighlighting,
                                            bool aAreViolationsAllowed = false );

/**
 * What a drag is where it stands, and what a click does with it: each dragger's FixRoute, read without running it.
 *
 * - One item (PNS::DRAGGER): a legal step is put down where it is. Otherwise a drag forced to highlight collisions is
 *   put down only by Ctrl+click; one that highlights them by its mode is not put down; and one that shoves or walks
 *   around is put down at the last place it reached legally.
 * - Several segments (PNS::MULTI_DRAGGER): a legal step is put down where it is, and so is any step when the router
 *   allows violations; otherwise nothing is put down.
 *
 * @param aIsDragLegal the dragger's status after its last step (DRAG_ALGO::GetForceMarkObstaclesMode).
 * @param aIsColliding the dragged copper collides where it is: a dragger whose status is legal commits it all the same
 *                     (the router allows violations).
 * @param aIsForced the dragger was forced to highlight collisions.
 * @param aMode how the drag treats what is in its way (HeadsUpDragRouterMode).
 * @param aAreViolationsAllowed the router allows violations (ROUTING_SETTINGS::AllowDRCViolations).
 */
HEADS_UP_DRAG_RESULT HeadsUpDragResult( HEADS_UP_DRAGGER aDragger, bool aIsDragLegal, bool aIsColliding, bool aIsForced,
                                        HEADS_UP_ROUTER_MODE aMode, bool aAreViolationsAllowed );

/**
 * Build the drag lines' state from the router while it drags.
 *
 * @param aRouter a router with a drag in progress; nothing when it has none.
 * @param aIsFreeAngle the drag was started free-angle (PNS::DM_FREE_ANGLE); several segments are dragged at 45 degrees
 *                     whatever it says.
 * @param aBoardNetLength the length of the dragged net on the board before the drag, internal units; what the drag has
 *                        added or taken away is added to it (HeadsUpFixedRouteLength).
 * @param aIsLengthGaugeShown whether the net length is said.
 */
std::optional<HEADS_UP_DRAG> HeadsUpDragFromRouter( PNS::ROUTER& aRouter, bool aIsFreeAngle, long long aBoardNetLength,
                                                    bool aIsLengthGaugeShown );

/**
 * The drag lines: what is dragged and how, and whether it can be put down; then the dragged net and its length.
 */
std::vector<wxString> BuildHeadsUpDragLines( const HEADS_UP_DRAG& aDrag, EDA_UNITS aUnits );

/**
 * A move in progress, as the display's move lines show it. Only what a move has today: the count, the offset, the
 * rotation and the side, and how the net lines are shown. The push and re-route fields come with the features they
 * report.
 */
struct HEADS_UP_MOVE
{
    wxString prompt;          ///< what a command that waits for a click says ("Moving Component"); empty once moving
    int      objectCount = 0; ///< top-level objects on the cursor; 0 while only the prompt shows
    std::optional<COMPONENT_PUSH_MODE> pushMode; ///< what the moving components do about the others ("R" cycles it)
    std::optional<bool> isComponentRerouteOn;    ///< whether the moving components' tracks follow them (Shift+R)
    VECTOR2D offset; ///< from where they were picked up, internal units (the frame applies the user origin's axes)
    std::optional<double> rotationDegrees; ///< since the pick-up, counterclockwise; set for a single footprint
    std::optional<bool>   isOnBackSide;    ///< where the footprint is now; set for a single footprint
    std::optional<NET_LINE_CONNECT_MODE> netLineMode; ///< how the net lines are shown ("N" cycles it)
    bool     isSnapSuspended = false;                 ///< Ctrl is held: no snapping, so the display has no snap line
    wxString notice; ///< a refused key's reason, one row per line of text, until the move ends

    bool operator==( const HEADS_UP_MOVE& aOther ) const = default;
};

/// The net and the footprint reference of what is under the cursor. An empty string is "none".
struct HEADS_UP_ITEM
{
    wxString netName;
    wxString reference;

    /// The ids whose violations the display lists (DRC_VIOLATION_INDEX::IdsFor). Empty for none.
    std::vector<KIID> violationIds;

    bool operator==( const HEADS_UP_ITEM& aOther ) const = default;
};

/// The net a Ctrl+click highlighted: what the display says about it beside the cursor's lines.
struct HEADS_UP_HIGHLIGHT
{
    wxString netName;
    int64_t  length = 0;    ///< routed length of the net, internal units: tracks, vias and pad-to-die
    int      nodeCount = 0; ///< pads on the net

    bool operator==( const HEADS_UP_HIGHLIGHT& aOther ) const = default;
};

/// Everything the display says. Two equal states say the same thing, so the window repaints only when they differ.
struct HEADS_UP_STATE
{
    EDA_UNITS units = EDA_UNITS::MM;

    VECTOR2D cursor; ///< absolute, as the status bar shows it: internal units with the user origin applied
    VECTOR2D delta;  ///< from the local origin, internal units with the user origin's axes applied

    wxString       layerName;
    KIGFX::COLOR4D layerColor;

    double gridX = 0.0; ///< internal units
    double gridY = 0.0; ///< internal units
    bool   isSnapEnabled = false;

    HEADS_UP_ITEM item;

    /// What the violations at the cursor say, one line each (DRC_VIOLATION_TEXT::HoverLines), shown above the net line.
    /// None when the cursor is over nothing with a violation.
    std::optional<std::vector<wxString>> violationLines;

    std::optional<HEADS_UP_ROUTE>   route;
    std::optional<HEADS_UP_DRAG>    drag;
    std::optional<HEADS_UP_MOVE>    move;
    std::optional<HEADS_UP_MEASURE> measure; ///< a measuring command's prompt and the distance it is showing

    /// The highlighted net when exactly one net is highlighted
    std::optional<HEADS_UP_HIGHLIGHT> highlight;

    bool operator==( const HEADS_UP_STATE& aOther ) const = default;
};

/// One line of the display. The line that names the layer is drawn with a swatch in the layer's color.
struct HEADS_UP_LINE
{
    wxString text;
    bool     isLayerLine = false;

    bool operator==( const HEADS_UP_LINE& aOther ) const = default;
};

/// The most characters of the routing line in one row of the display
constexpr int HEADS_UP_ROUTE_ROW_CHARACTERS = 60;

/**
 * Break a line of comma-separated parts into rows of at most @a aMaxCharacters, breaking after a comma and a space
 * only. A part longer than that stays whole on a row of its own. Joined with a space, the rows say what the line did.
 */
std::vector<wxString> WrapAtCommas( const wxString& aLine, int aMaxCharacters );

/**
 * Break a line of parts separated by two spaces into rows of at most @a aMaxCharacters, between parts where they fit
 * and, for a part longer than a row, after its commas as WrapAtCommas() does. The routing line's lengths row is so
 * broken, so that a pair with its skew and length rules does not run across the board (#517).
 */
std::vector<wxString> WrapAtParts( const wxString& aLine, int aMaxCharacters );

/**
 * The lines the display says, top to bottom. The routing line comes last, and only while there is a route; it is as
 * wide as the router's state needs, so it is wrapped at commas into rows that fit the canvas. The drag lines come in
 * the same place while the router drags.
 */
std::vector<HEADS_UP_LINE> BuildHeadsUpLines( const HEADS_UP_STATE& aState );

/// The name, routed length and pad count of a net, for the highlight line. Empty for a net the board does not have.
std::optional<HEADS_UP_HIGHLIGHT> HeadsUpHighlight( const BOARD& aBoard, int aNetCode );

/// The lines of a move: "Moving 1 Object(s)", the offset, then the rotation and side of a single footprint. A prompt
/// with no objects on the cursor is the prompt alone.
std::vector<wxString> BuildHeadsUpMoveLines( const HEADS_UP_MOVE& aMove, EDA_UNITS aUnits );

/// The corner mode of an outline being drawn as Altium words it: "Line 90/45", "Line 90" or "Line Any Angle".
wxString HeadsUpCornerModeName( LEADER_MODE aMode );

/// What the display says while a polygon pour is placed: the command and the corner mode.
wxString BuildHeadsUpPourPrompt( LEADER_MODE aMode );

/**
 * The violation lines for what is under the cursor: a pure function of the violation index and the texts of the
 * violation (DRC_VIOLATION_TEXT), none when the item has no violation.
 */
std::optional<std::vector<wxString>> HeadsUpViolationLines( const DRC_VIOLATION_INDEX& aIndex, const BOARD& aBoard,
                                                            const HEADS_UP_ITEM& aItem, EDA_UNITS aUnits );

/// The Board Insight hover mode (Altium-style note, #pcb-views): the box beside a resting cursor
constexpr int HOVER_DEFAULT_DELAY_MS = 500;
constexpr int HOVER_MINIMUM_DELAY_MS = 100;
constexpr int HOVER_MAXIMUM_DELAY_MS = 5000;
constexpr int HOVER_DEFAULT_OPACITY_PERCENT = 75;
constexpr int HOVER_MINIMUM_OPACITY_PERCENT = 10;
constexpr int HOVER_MAXIMUM_OPACITY_PERCENT = 100;

/// The net and component details of what is under the resting cursor. An empty string is "none".
struct HOVER_DETAILS
{
    wxString netName;
    wxString netClass;
    wxString reference;
    wxString value;
    wxString footprint; ///< the name of the footprint in its library, without the library's nickname

    bool operator==( const HOVER_DETAILS& aOther ) const = default;
};

/// The details of a hovered item: its net's class, and the value and footprint of the component it belongs to
HOVER_DETAILS HoverDetailsFor( const BOARD& aBoard, const HEADS_UP_ITEM& aItem );

/**
 * The lines of the hover box, top to bottom: the cursor, the delta from the last click, the layer and the snap grid
 * of the heads-up display, then what the violations of the item say, its net details and its component details.
 */
std::vector<HEADS_UP_LINE> BuildHoverLines( const HEADS_UP_STATE& aState, const HOVER_DETAILS& aDetails );

/**
 * Say whether the hover box may open: the canvas has seen a real motion event (@a aLastMotion), the pointer is still
 * where that event left it and it is over the canvas. Before the first motion, such as straight after the window opens
 * or maximizes, the cursor position is unknown and a box would draw at the canvas corner with blank fields.
 */
bool MayShowHover( const std::optional<wxPoint>& aLastMotion, const wxPoint& aPointer, const wxRect& aCanvas );

/// What the box over the canvas says while an on-line design rule check runs long (Altium-style note, #pcb-views)
struct DRC_RUN_BOX_STATE
{
    int      violations = 0; ///< How many violations the run has found so far
    wxString checking;       ///< What the run is checking now
    double   fraction = 0.0; ///< How far along the run is, from 0 to 1

    bool operator==( const DRC_RUN_BOX_STATE& aOther ) const = default;
};

/// The text rows of the box, top to bottom: "DRC", "Violations : N" and "Checking : ..."; the bar and Cancel follow them
std::vector<wxString> BuildDrcRunBoxLines( const DRC_RUN_BOX_STATE& aState );

/// The Checking line alone, which the status bar shows as well
wxString BuildDrcCheckingLine( const wxString& aChecking );

/**
 * The routing lines alone: first the modes and sources (corner, conflict, width, via size, via, gloss; wrapped at commas
 * into rows that fit), then the net length with the track being laid.
 */
std::vector<wxString> BuildHeadsUpRouteLines( const HEADS_UP_ROUTE& aRoute, EDA_UNITS aUnits );

/// The cursor's offset from the local origin (what #ACTIONS::resetLocalCoords sets to the cursor)
VECTOR2D HeadsUpDelta( const VECTOR2D& aCursor, const BASE_SCREEN& aScreen );

/**
 * The net and reference of what is under a point, by asking the view's spatial index once.
 *
 * Pads win over vias, vias over tracks, tracks over zones and zones over footprint bodies, and within a kind an item
 * on the active layer wins over one that is not. Items on layers the view does not draw are not hit.
 *
 * @param aMargin how far from an item the point may be and still hit it, in internal units.
 */
HEADS_UP_ITEM FindHeadsUpItem( const KIGFX::VIEW& aView, const VECTOR2I& aPosition, int aMargin,
                               PCB_LAYER_ID aActiveLayer );

#endif // PCB_HEADS_UP_MODEL_H
