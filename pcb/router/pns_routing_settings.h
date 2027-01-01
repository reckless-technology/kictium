/*
 * KiRouter - a push-and-(sometimes-)shove PCB router
 *
 * Copyright (C) 2013-2014 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * @author Tomasz Wlostowski <tomasz.wlostowski@cern.ch>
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

#ifndef __PNS_ROUTING_SETTINGS
#define __PNS_ROUTING_SETTINGS

#include <cstdio>
#include <optional>

#include <settings/nested_settings.h>
#include <geometry/direction45.h>


class DIRECTION_45;
class TOOL_SETTINGS;

namespace PNS
{

/// Routing modes
enum PNS_MODE
{
    RM_MarkObstacles = 0, ///< Ignore collisions, mark obstacles
    RM_Shove,             ///< Only shove
    RM_Walkaround,        ///< Only walk around
};

/// Optimization effort.
enum PNS_OPTIMIZATION_EFFORT
{
    OE_LOW = 0,
    OE_MEDIUM = 1,
    OE_FULL = 2
};

/**
 * Contain all persistent settings of the router, such as the mode, optimization effort, etc.
 */

class ROUTING_SETTINGS : public NESTED_SETTINGS
{
public:
    ROUTING_SETTINGS( JSON_SETTINGS* aParent, const std::string& aPath );

    /// The stored mode that follows the Altium-style profile's starting mode instead of naming one.
    static constexpr int MODE_FOLLOWS_PROFILE = -1;

    /// The mode the Altium-style profile starts the router in (Altium's HugNPush, which is KiCad's Shove).
    static constexpr PNS_MODE PROFILE_START_MODE = RM_Shove;

    /// Return the routing mode: the one the user chose, or the profile's starting mode while none is stored.
    PNS_MODE Mode() const
    {
        return m_routingModeSetting == MODE_FOLLOWS_PROFILE ? PROFILE_START_MODE
                                                            : static_cast<PNS_MODE>( m_routingModeSetting );
    }

    /// Set the routing mode. It is stored as the user's choice, so it is kept from then on.
    void SetMode( PNS_MODE aMode ) { m_routingModeSetting = static_cast<int>( aMode ); }

    /// The stored mode setting: MODE_FOLLOWS_PROFILE, or a PNS_MODE value.
    int ModeSetting() const { return m_routingModeSetting; }

    /// Return the optimizer effort. Bigger means cleaner traces, but slower routing.
    PNS_OPTIMIZATION_EFFORT OptimizerEffort() const { return m_optimizerEffort; }

    /// Set the optimizer effort. Bigger means cleaner traces, but slower routing.
    void SetOptimizerEffort( PNS_OPTIMIZATION_EFFORT aEffort ) { m_optimizerEffort = aEffort; }

    /// Return true if shoving vias is enabled.
    bool ShoveVias() const { return m_shoveVias; }

    /// Enable/disable shoving vias.
    void SetShoveVias( bool aShoveVias ) { m_shoveVias = aShoveVias; }

    /// Return true if loop removal and completed-route dangling-tail cleanup are enabled.
    bool RemoveLoops() const { return m_removeLoops; }

    /// Enable/disable loop removal and completed-route dangling-tail cleanup.
    void SetRemoveLoops( bool aRemoveLoops ) { m_removeLoops = aRemoveLoops; }

    /// Return true if suggesting the finish of currently placed track is on.
    bool SuggestFinish() { return m_suggestFinish; }

    /// Enable displaying suggestions for finishing the currently placed track.
    void SetSuggestFinish( bool aSuggestFinish ) { m_suggestFinish = aSuggestFinish; }

    /// Return true if Smart Pads (optimized connections) is enabled.
    bool SmartPads() const { return m_smartPads; }

    /// Enable/disable Smart Pads (optimized connections).
    void SetSmartPads( bool aSmartPads ) { m_smartPads = aSmartPads; }

    /// Return true if follow mouse mode is active (permanently on for the moment).
    bool FollowMouse() const { return m_followMouse && !( Mode() == RM_MarkObstacles ); }

    /// Return true if smoothing segments during dragging is enabled.
    bool SmoothDraggedSegments() const { return m_smoothDraggedSegments; }

    /// Enable/disable smoothing segments during dragging.
    void SetSmoothDraggedSegments( bool aSmooth ) { m_smoothDraggedSegments = aSmooth; }

    /// Return true if jumping over unmovable obstacles is on.
    bool JumpOverObstacles() const { return m_jumpOverObstacles; }
    void SetJumpOverObstacles( bool aJump ) { m_jumpOverObstacles = aJump; }

    void SetStartDiagonal( bool aStartDiagonal ) { m_startDiagonal = aStartDiagonal; }

    bool AllowDRCViolations() const { return Mode() == PNS_MODE::RM_MarkObstacles && m_allowDRCViolations; }

    bool GetAllowDRCViolationsSetting() const { return m_allowDRCViolations; }
    void SetAllowDRCViolations( bool aViolate ) { m_allowDRCViolations = aViolate; }

    bool GetFreeAngleMode() const { return m_freeAngleMode; }

    void SetFreeAngleMode( bool aEnable ) { m_freeAngleMode = aEnable; }

    const DIRECTION_45 InitialDirection() const;

    int ShoveIterationLimit() const;

    /**
     * The time budget of one step of the router (a mouse move, or a click or key that routes again), in milliseconds.
     * Every stage of the step shares it (see MOVE_DEADLINE). The settings file keeps the name it had when it bounded
     * only the shove, "shove_time_limit".
     */
    int MoveTimeLimit() const { return m_moveTimeLimit; }

    int WalkaroundIterationLimit() const { return m_walkaroundIterationLimit; };

    void SetSnapToTracks( bool aSnap ) { m_snapToTracks = aSnap; }
    void SetSnapToPads( bool aSnap ) { m_snapToPads = aSnap; }

    bool GetSnapToTracks() const { return m_snapToTracks; }
    bool GetSnapToPads() const { return m_snapToPads; }

    DIRECTION_45::CORNER_MODE GetCornerMode() const { return m_cornerMode; }
    void                      SetCornerMode( DIRECTION_45::CORNER_MODE aMode ) { m_cornerMode = aMode; }

    /// The radius of the arcs of rounded corners, kept for the session; without one they take the largest that fits
    std::optional<int> GetCornerRadius() const { return m_cornerRadius; }
    void               SetCornerRadius( std::optional<int> aRadius ) { m_cornerRadius = aRadius; }

    bool GetOptimizeEntireDraggedTrack() const { return m_optimizeEntireDraggedTrack; }
    void SetOptimizeEntireDraggedTrack( bool aEnable ) { m_optimizeEntireDraggedTrack = aEnable; }

    bool GetAutoPosture() const { return m_autoPosture; }
    void SetAutoPosture( bool aEnable ) { m_autoPosture = aEnable; }

    /// Whether a click fixes every segment up to the cursor (look-ahead off). The session's choice (see
    /// ToggleSessionFixAllSegments()) when there is one, else the stored setting.
    bool GetFixAllSegments() const { return m_sessionFixAllSegments.value_or( m_fixAllSegments ); }

    /// The stored setting, which the session's choice does not touch.
    bool GetStoredFixAllSegments() const { return m_fixAllSegments; }

    /// Set the stored setting and drop the session's choice, so that the setting is what is in force.
    void SetFixAllSegments( bool aEnable )
    {
        m_fixAllSegments = aEnable;
        m_sessionFixAllSegments.reset();
    }

    /// Flip GetFixAllSegments() until the program ends. Nothing is stored, so the setting is what the next run starts with.
    void ToggleSessionFixAllSegments() { m_sessionFixAllSegments = !GetFixAllSegments(); }

    /// Whether GetFixAllSegments() is a choice made for this session and not the stored setting.
    bool IsFixAllSegmentsSessionChoice() const { return m_sessionFixAllSegments.has_value(); }

    /**
     * Ctrl+W in a route (R7, #516): whether the route in hand shows its clearance outline, for the rest of the
     * session; unset, the display option decides. Kept here, beside the look-ahead's session choice, because the
     * router's interface is made anew each time the router tool starts, and nothing is stored.
     */
    std::optional<bool> RouteClearanceChoice() const { return m_sessionRouteClearance; }
    void                SetRouteClearanceChoice( std::optional<bool> aChoice ) { m_sessionRouteClearance = aChoice; }

    bool GetRestrictAngles() const { return m_restrictAngles; }
    void SetRestrictAngles( bool aEnable ) { m_restrictAngles = aEnable; }

    double WalkaroundHugLengthThreshold() const { return m_walkaroundHugLengthThreshold; }

    int  ViaForcePropIterationLimit() const { return m_viaForcePropIterationLimit; }
    void SetViaForcePropIterationLimit( int aLimit ) { m_viaForcePropIterationLimit = aLimit; }

    double DiffPairGapPickupRatioThreshold() const { return m_diffPairGapPickupRatioThreshold; }
    double DiffPairGapCouplingRecognitionThreshold() const { return m_diffPairGapCouplingRecognitionThreshold; }
    double DiffPairWidthToMiterRatio() const { return m_diffPairWidthToMiterRatio; }

    void SetKeepDPCouplingWhenDragging( bool aSet ) { m_keepDPCouplingWhenDragging = aSet; }
    bool GetKeepDPCouplingWhenDragging() const { return m_keepDPCouplingWhenDragging; }

    int  GetSpreadTracksDistance() const { return m_spreadTracksDistance; }
    void SetSpreadTracksDistance( int aDistance ) { m_spreadTracksDistance = aDistance; }

private:
    bool m_shoveVias;
    bool m_startDiagonal;
    bool m_removeLoops;
    bool m_smartPads;
    bool m_suggestFinish;
    bool m_followMouse;
    bool m_jumpOverObstacles;
    bool m_smoothDraggedSegments;
    bool m_allowDRCViolations;
    bool m_freeAngleMode;
    bool m_snapToTracks;
    bool m_snapToPads;
    bool m_optimizeEntireDraggedTrack;
    bool m_autoPosture;
    bool m_fixAllSegments;

    /// Not a parameter: never stored, never loaded
    std::optional<bool> m_sessionFixAllSegments;
    std::optional<bool> m_sessionRouteClearance; ///< RouteClearanceChoice()
    bool                m_restrictAngles;
    bool                m_keepDPCouplingWhenDragging;

    DIRECTION_45::CORNER_MODE m_cornerMode;
    std::optional<int>        m_cornerRadius;

    int                     m_routingModeSetting; ///< MODE_FOLLOWS_PROFILE, or a PNS_MODE value
    PNS_OPTIMIZATION_EFFORT m_optimizerEffort;

    int    m_walkaroundIterationLimit;
    int    m_shoveIterationLimit;
    int    m_viaForcePropIterationLimit;
    int    m_spreadTracksDistance;
    double m_diffPairGapPickupRatioThreshold;
    double m_diffPairGapCouplingRecognitionThreshold;
    double m_walkaroundHugLengthThreshold;
    double m_diffPairWidthToMiterRatio;

    int m_moveTimeLimit; ///< milliseconds for a whole step of the router
};

/**
 * The corner radius after one press of a radius key.
 *
 * @param aSet the session's value.
 * @param aLargest the largest radius that fits the corner being routed, when there is a corner.
 * @param aIsUp true to grow, false to shrink.
 * @param aStep the step: the result is the next multiple of it in that direction, from the radius shown.
 * @return the new value: none, the largest that fits, when growing reaches that; never below 0.
 */
std::optional<int> StepCornerRadius( std::optional<int> aSet, std::optional<int> aLargest, bool aIsUp, int aStep );

} // namespace PNS

#endif
