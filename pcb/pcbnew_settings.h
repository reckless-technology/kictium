/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2020 Jon Evans <jon@craftyjon.com>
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

#pragma once

#include <core/mirror.h> // for FLIP_DIRECTION
#include <geometry/eda_angle.h>
#include <gal/color4d.h>
#include <geometry/geometry_utils.h>
#include <settings/app_settings.h>
#include <settings/snap_settings.h>
#include <pcb_display_options.h>

#include <set>
#include <vector>

namespace PNS
{
class ROUTING_SETTINGS;
}


// Settings for the CONVERT_TOOL.
enum CONVERT_STRATEGY
{
    COPY_LINEWIDTH,
    CENTERLINE,
    BOUNDING_HULL
};


struct CONVERT_SETTINGS
{
    CONVERT_STRATEGY m_Strategy;
    int              m_Gap;
    int              m_LineWidth;
    bool             m_DeleteOriginals;
};


enum class TRACK_DRAG_ACTION
{
    MOVE,
    DRAG,
    DRAG_FREE_ANGLE
};


enum TRACK_CLEARANCE_MODE
{
    DO_NOT_SHOW_CLEARANCE = 0,
    SHOW_WHILE_ROUTING,
    SHOW_WITH_VIA_WHILE_ROUTING,
    SHOW_WITH_VIA_WHILE_ROUTING_OR_DRAGGING,
    SHOW_WITH_VIA_ALWAYS
};


enum PCB_DISPLAY_ORIGIN
{
    PCB_ORIGIN_PAGE = 0,
    PCB_ORIGIN_AUX,
    PCB_ORIGIN_GRID,
};


typedef std::vector<std::pair<wxString, bool>> ACTION_PLUGIN_SETTINGS_LIST;


// base class to handle Pcbnew SETTINGS also used in Cvpcb
class PCB_VIEWERS_SETTINGS_BASE : public APP_SETTINGS_BASE
{
public:
    struct VIEWERS_DISPLAY_OPTIONS
    {
        LEADER_MODE m_AngleSnapMode;
        bool        m_DisplayGraphicsFill;
        bool        m_DisplayTextFill;
        bool        m_DisplayPadNumbers;
        bool        m_DisplayPadFill;
    };

    double m_FootprintViewerZoom;             ///< The last zoom level used (0 for auto)
    bool   m_FootprintViewerAutoZoomOnSelect; ///< true to use automatic zoom on fp selection

    VIEWERS_DISPLAY_OPTIONS m_ViewersDisplay;

    /// Keyed as "family/Property Name"; see MATCH_PROPERTIES_CATALOG.
    std::set<wxString> m_MatchProperties;

    /// The layer tab bar under the canvas: -1 is the default (on), 0 is off and 1 is on
    int m_LayerTabBarMode = -1;

    /// The draw order that follows the layer stack: -1 is the default (on), 0 is off and 1 is on
    int m_StackDrawOrderMode = -1;

    /// How much of a layer's name its tab shows: 0 short, 1 medium, 2 long
    int m_LayerTabNameLength = 2;

    /// The tabs carry the layer's number before its name
    bool m_IsLayerTabNumberShown = false;

    /// The tabs of the copper layers have a box in the layer's color
    bool m_IsElectricalTabBoxShown = true;

    /// The tabs of the mechanical layers (LAYER_TAB_GROUP) have a box in the layer's color
    bool m_IsMechanicalTabBoxShown = true;

    /// The tabs of the other layers have a box in the layer's color
    bool m_IsOtherTabBoxShown = true;

    /// The active layer's tab has its name in bold
    bool m_IsCurrentTabNameBold = true;

    /// The heads-up display over the canvas: -1 is the default (on), 0 is off and 1 is on
    int m_HeadsUpMode = -1;

    /// The heads-up display tracks the cursor instead of sitting at the top left of the canvas
    bool m_IsHeadsUpFollowingCursor = false;

    /// Board Insight's hover mode: a box beside the cursor once it has rested over the board for a while
    bool m_IsHoverOn = true;
    int  m_HoverDelayMilliseconds = 500;
    int  m_HoverOpacityPercent = 75;

    /// Altium's live net highlighting (#222): the net under the cursor is outlined and the rest dimmed, ramping in and
    /// out. By default only while Shift is held; the outline is pale yellow.
    bool           m_IsLiveHighlightOn = false;
    bool           m_IsLiveHighlightShiftOnly = true;
    KIGFX::COLOR4D m_LiveHighlightOutlineColor = KIGFX::COLOR4D( 1.0, 0.96, 0.62, 1.0 );

    PCB_VIEWERS_SETTINGS_BASE( const std::string& aFilename, int aSchemaVersion ) :
            APP_SETTINGS_BASE( aFilename, aSchemaVersion ),
            m_FootprintViewerZoom( 1.0 ),
            m_FootprintViewerAutoZoomOnSelect( true )
    {
        m_ViewersDisplay.m_AngleSnapMode = LEADER_MODE::DIRECT;
        m_ViewersDisplay.m_DisplayGraphicsFill = true;
        m_ViewersDisplay.m_DisplayTextFill = true;
        m_ViewersDisplay.m_DisplayPadNumbers = true;
        m_ViewersDisplay.m_DisplayPadFill = true;
    }

    virtual ~PCB_VIEWERS_SETTINGS_BASE() {};

protected:
    /// Opt-in.  The two editors share one key and one default.  cvpcb derives from this class
    /// but cannot edit, so it keeps the key out of its file.
    void addMatchPropertiesParam();

    /// Opt-in, like the match properties: cvpcb has no layer tab bar.
    void addLayerTabBarParam();

    /// Opt-in, like the layer tab bar: cvpcb has no tabs to show names on.
    void addLayerTabLabelParams();

    /// Opt-in, like the layer tab bar: cvpcb draws no copper stack.
    void addStackDrawOrderParam();

    /// Opt-in, like the layer tab bar: cvpcb has no heads-up display.
    void addHeadsUpParams();
};


class PCBNEW_SETTINGS : public PCB_VIEWERS_SETTINGS_BASE
{
public:
    struct AUI_PANELS
    {
        int   appearance_panel_tab;
        bool  appearance_expand_layer_display;
        bool  appearance_expand_net_display;
        int   right_panel_width;
        int   properties_panel_width;
        int   net_inspector_width;
        float properties_splitter;
        int   search_panel_height;
        int   search_panel_width;
        int   search_panel_dock_direction;
        bool  show_layer_manager;
        bool  show_properties;
        bool  show_git_commit_pane;
        bool  show_search;
        bool  show_net_inspector;
        bool  design_blocks_show;
        int   design_blocks_panel_docked_width;
        int   design_blocks_panel_float_width;
        int   design_blocks_panel_float_height;
    };

    struct DIALOG_EXPORT_D356
    {
        // Export D356 uses wxFileDialog, so there's no DIALOG_SHIM to save/restore control state
        bool doNotExportUnconnectedPads;
    };

    /// What Positional Re-Annotate was last run with
    struct DIALOG_POSITIONAL_REANNOTATE
    {
        int  order; // POSITIONAL_ORDER
        int  scope; // POSITIONAL_SCOPE
        bool is_protecting_locked;
        int  comparison_threshold; // Internal units
        int  start_index;
    };

    struct DIALOG_DRC
    {
        bool report_all_track_errors;
        bool crossprobe;
        bool scroll_on_crossprobe;

        // The Design Rule Checker's Report Options (design section 5.1)
        bool refill_zones;       ///< Refill all pours before checking
        bool test_parity;        ///< Test for parity between the board and the schematic
        bool create_violations;  ///< Off: report only, no markers are left on the board
        bool create_report_file; ///< Write the text report beside the project after a run
        int  violation_limit;    ///< Stop reporting a kind of violation when this many are found
    };

    struct FOOTPRINT_CHOOSER
    {
        // Footprint chooser is a FRAME, so there's no DIALOG_SHIM to save/restore control state
        int  width;
        int  height;
        int  sash_h;
        int  sash_v;
        int  sort_mode;
        bool use_fp_filters;
        bool filter_on_pin_count;
    };

    struct DISPLAY_OPTIONS
    {
        // Note: Display options common to  Cvpcb and Pcbnew are stored in
        // VIEWERS_DISPLAY_OPTIONS m_ViewersDisplay, because the section DISPLAY_OPTIONS
        // exists only for Pcbnew
        bool m_DisplayViaFill;
        bool m_DisplayPcbTrackFill;

        TRACK_CLEARANCE_MODE m_TrackClearance;
        bool                 m_PadClearance;
        bool                 m_UseViaColorForNormalTHPadstacks;

        int m_NetNames;

        RATSNEST_MODE m_RatsnestMode;

        int    m_MaxLinksShowed;
        bool   m_ShowModuleRatsnest;
        bool   m_ShowGlobalRatsnest;
        bool   m_DisplayRatsnestLinesCurved;
        double m_RatsnestThickness;

        PCB_DISPLAY_ORIGIN m_DisplayOrigin;
        bool               m_DisplayInvertXAxis;
        bool               m_DisplayInvertYAxis;

        bool m_ForceShowFieldsWhenFPSelected;

        /// Refresh an open 3D viewer as the board is edited. The older switch, still read and written; see
        /// m_Live3DRefreshMode.
        bool m_Live3DRefresh;

        /// The same, as 1 is on (the default) and 0 is off; -1, from older files, is on as well. Read it through
        /// IsLive3DRefreshOn().
        int m_Live3DRefreshMode = 1;

        bool m_ShowConstraints; ///< Keep the geometric-constraint overlay shown.
    };

    struct DIFF_PHASE_SKEW_SETTINGS
    {
        KIGFX::COLOR4D m_ZeroSkewColor{ 1.0, 1.0, 1.0, 1.0 };
        KIGFX::COLOR4D m_PositiveSkewColor{ 0.0, 0.0, 1.0, 1.0 };
        KIGFX::COLOR4D m_NegativeSkewColor{ 1.0, 0.0, 0.0, 1.0 };
        KIGFX::COLOR4D m_UnknownSkewColor{ 0.5, 0.5, 0.5, 1.0 };
        bool           m_UseLogScale{ false };
    };

    PCBNEW_SETTINGS();
    virtual ~PCBNEW_SETTINGS();

    /// Whether an open 3D viewer is refreshed as the board is edited.
    bool IsLive3DRefreshOn() const;

    virtual bool MigrateFromLegacy( wxConfigBase* aLegacyConfig ) override;

protected:
    virtual std::string getLegacyFrameName() const override { return "PcbFrame"; }

public:
    AUI_PANELS m_AuiPanels;

    /// Find Similar Objects: how the rest of the board is drawn after a search, 0 Normal, 1 Mask, 2 Dim
    int m_FindSimilarDisplayMode = 0;

    DIALOG_EXPORT_D356           m_ExportD356;
    DIALOG_POSITIONAL_REANNOTATE m_PositionalReannotate;
    DIALOG_DRC                   m_DRCDialog;
    FOOTPRINT_CHOOSER            m_FootprintChooser;

    WINDOW_SETTINGS m_FootprintViewer;
    WINDOW_SETTINGS m_FootprintWizard;

    DISPLAY_OPTIONS m_Display;

    FIELDS_TABLE_SETTINGS m_FieldEditorPanel;

    MAGNETIC_SETTINGS       m_MagneticItems;
    SNAP_INFERENCE_SETTINGS m_SnapInference;
    TRACK_DRAG_ACTION       m_TrackDragAction;
    ARC_EDIT_MODE           m_ArcEditMode;

    bool m_CtrlClickHighlight;

    /// The Altium-style profile's mouse preset has turned Ctrl+click highlight on once, and does not do it again
    bool m_IsMousePresetApplied;

    LEADER_MODE    m_AngleSnapMode; // Constrain tool actions to horizontal/vertical or 45°/90°
    FLIP_DIRECTION m_FlipDirection;

    bool m_AutoConstraints;

    bool m_ESCClearsNetHighlight;

    bool m_PolarCoords;

    EDA_ANGLE m_RotationAngle;

    bool m_ShowPageLimits;
    bool m_ShowCourtyardCollisions;

    /// @todo Implement real auto zone filling (not just after zone properties are edited)
    bool m_AutoRefillZones;         // Fill zones after editing the zone using the Zone Properties dialog
    bool m_OnlineDrc;               // Run the on-line design rule check after each committed edit (off by default)
    bool m_RepourAfterModification; // Repour a polygon pour at once when an edit modifies it (off by default)
    bool m_RepourDependentPolygons; // Repour the polygon pours that depend on the copper an edit changed (off)

    bool m_AllowFreePads; // True: unlocked pads can be moved freely with respect to the footprint.
                          // False (default): all pads are treated as locked for the purposes of
                          // movement and any attempt to move them will move the footprint instead.

    bool m_AreaAnchorPointSelection; // True: every reshapeable item in a multi-selection
    // shows its own anchor point handles

    bool m_ImportKeepKiCadLayerNames;

    std::unique_ptr<PNS::ROUTING_SETTINGS> m_PnsSettings;

    /// The layer drawing order, nearest the viewer first, as class keys (see LAYER_DRAWING_CLASS). Both editors read it.
    std::vector<wxString> m_LayerDrawingOrder;

    int m_FootprintViewerLibListWidth;
    int m_FootprintViewerFPListWidth;

    wxString m_LastFootprintLibDir;
    wxString m_LastFootprint3dDir;

    DIFF_PHASE_SKEW_SETTINGS m_DiffPhaseSkewSettings;
};
