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

#include <memory>
#include <vector>
#include <mouse_drag_action.h>
#include <project/board_opacity_defaults.h>
#include <settings/environment.h>
#include <settings/json_settings.h>
#include <template_fieldnames.h>

struct COMMON_SETTINGS_INTERNALS;

enum class ICON_THEME
{
    LIGHT,
    DARK,
    AUTO,
    RECKLESS ///< The house set; appended so the stored numbers stay
};

enum class APP_THEME
{
    LIGHT,
    DARK,
    AUTO
};

enum class BACKUP_FORMAT
{
    INCREMENTAL = 0, ///< Git-based local history (default)
    ZIP = 1          ///< Zip archive snapshots; autosave uses recovery files
};

enum class BACKUP_LOCATION
{
    PROJECT_DIR = 0, ///< Inside the project directory (default)
    USER_DIR = 1     ///< Under the KiCad user data directory
};

enum class TOUCHPAD_MODE
{
    NATIVE_GESTURES = 0,
    SCROLL_GESTURES = 1
};

class KICOMMON_API COMMON_SETTINGS : public JSON_SETTINGS
{
public:
    struct APPEARANCE
    {
        bool       show_scrollbars;
        double     canvas_scale;
        ICON_THEME icon_theme;
        APP_THEME  app_theme;
        bool       use_icons_in_menus;
        bool       apply_icon_scale_to_fonts;
        double     hicontrast_dimming_factor;
        int        text_editor_zoom;
        int        toolbar_icon_size;
        bool       grid_striping;
        bool       use_custom_cursors;
        double     zoom_correction_factor;

        /// Face of the canvas overlay text: pad numbers, net names and the measurement labels.
        /// "KiCad Font" draws the built-in fonts (the bitmap font on OpenGL and Vulkan, the stroke font on Cairo).
        wxString overlay_font;
    };

    struct AUTO_BACKUP
    {
        bool            enabled;            ///< Automatically back up the project when files are saved
        BACKUP_FORMAT   format;             ///< Backup format (incremental git history vs zip archives)
        BACKUP_LOCATION location;           ///< Where backups, history, and autosave files live
        bool            backup_on_autosave; ///< Trigger a backup on autosave
        int             limit_total_files;  ///< Maximum number of backup archives to retain
        int             limit_daily_files;  ///< Maximum files to keep per day, 0 for unlimited
        int             min_interval;       ///< Minimum time, in seconds, between subsequent backups

        /// Maximum total size of backups (bytes), 0 for unlimited
        unsigned long long limit_total_size;

        constexpr static unsigned long long UNLIMITED_SIZE = 0; ///< Value representing unlimited total size
    };

    struct ENVIRONMENT
    {
        ENV_VAR_MAP vars;
    };

    struct INPUT
    {
        bool focus_follow_sch_pcb;
        bool auto_pan;

        /// How fast auto pan scrolls once the pointer is well past the edge of the canvas, in screen pixels a second.
        /// Nearer the edge it scrolls slower (the adaptive style).
        int  auto_pan_speed;
        bool center_on_zoom;
        bool immediate_actions;
        bool warp_mouse_on_move;
        bool horizontal_pan;
        bool hotkey_feedback;

        bool zoom_acceleration;
        int  zoom_speed;
        bool zoom_speed_auto;

        TOUCHPAD_MODE touchpad_mode;

        /// How long a half-typed key sequence waits before its menu is shown, in milliseconds. 0 shows it at once.
        int key_sequence_hint_delay_ms;

        /// A right-click without a drag cancels the running command instead of opening its context menu: 0 is off,
        /// 1 is on (-1, from older files, is on)
        int right_click_cancels;

        /// The Altium-style mouse preset has been applied once, and is never applied again
        bool is_mouse_preset_applied;

        int scroll_modifier_zoom;
        int scroll_modifier_pan_h;
        int scroll_modifier_pan_v;

        int motion_pan_modifier;

        MOUSE_DRAG_ACTION drag_left;
        MOUSE_DRAG_ACTION drag_middle;
        MOUSE_DRAG_ACTION drag_right;

        bool reverse_scroll_zoom;
        bool reverse_scroll_pan_h;
    };

    /// Which objects Cross Select Mode mirrors into the other editor (Altium's "Objects for cross selection").
    struct CROSS_SELECT_KINDS
    {
        bool components;
        bool nets;
        bool pins;
    };

    /**
     * Cross Select Mode: what is selected in one editor is selected in the other at once. The sub-options only apply
     * while the mode is on, and all of them are off by default.
     */
    struct CROSS_SELECT
    {
        bool enabled;        ///< The mode itself (Shift+Ctrl+X)
        bool dimming;        ///< Dim what the mirrored selection leaves out
        bool zooming;        ///< Zoom the other editor to the mirrored selection
        bool reposition;     ///< Center the other editor on the mirrored component, without zooming (Ctrl+Shift+Y)
        bool focus_document; ///< Bring the other editor's window forward if it is showing
        CROSS_SELECT_KINDS kinds;
    };

    /// Preferences > Common > Navigation, the counterpart of Altium's Preferences > System > Navigation.
    struct NAVIGATION
    {
        bool         highlight_zoom;        ///< Cross Probe zooms the other editor in on the object
        int          highlight_zoom_level;  ///< 0 (far) to 100 (close): how tightly it zooms
        bool         highlight_dim;         ///< Cross Probe dims everything but the object
        int          highlight_dim_percent; ///< 0 (none) to 100 (invisible): how far the rest is dimmed
        CROSS_SELECT cross_select;
    };

    struct SPACEMOUSE
    {
        int  rotate_speed;
        int  pan_speed;
        bool reverse_rotate;
        bool reverse_pan_x;
        bool reverse_pan_y;
        bool reverse_zoom;
    };

    struct GRAPHICS
    {
        int canvas_type; ///< EDA_DRAW_PANEL_GAL::GAL_TYPE_* value, see gal_options_panel.cpp
        int aa_mode;
    };

    struct SESSION
    {
        bool                  remember_open_files;
        std::vector<wxString> pinned_symbol_libs;
        std::vector<wxString> pinned_fp_libs;
        std::vector<wxString> pinned_design_block_libs;
    };

    struct SYSTEM
    {
        int      local_history_debounce;
        wxString text_editor;
        wxString file_explorer;
        int      file_history_size;
        wxString language;
        wxString pdf_viewer_name;
        bool     use_system_pdf_viewer;
        wxString working_dir;
        int      clear_3d_cache_interval;
    };

    struct DO_NOT_SHOW_AGAIN
    {
        bool zone_fill_warning;
        bool env_var_overwrite_warning;
        bool scaled_3d_models_warning;
        bool data_collection_prompt;
        bool update_check_prompt;
        bool migrate_wrl_prompt;
    };

    // Sticky "Embed file" choice, remembered per file-picker context.
    struct EMBED_FILE_DEFAULTS
    {
        bool datasheet;
        bool drawing_sheet;
        bool model_3d;
        bool sim_model;
    };

    // Sticky "Use relative path" choice, remembered per file-picker context.
    struct RELATIVE_PATH_DEFAULTS
    {
        bool drawing_sheet;
        bool jobset_destination;
    };

    struct PACKAGE_MANAGER
    {
        int sash_pos;
    };

    struct GIT_REPOSITORY
    {
        wxString name;
        wxString path;
        wxString authType;
        wxString username;
        wxString ssh_path;
        bool     active;
        bool     checkValid;
    };

    struct GIT
    {
        std::vector<GIT_REPOSITORY> repositories;
        bool                        enableGit;
        int                         updatInterval;
        bool                        useDefaultAuthor;
        wxString                    authorName;
        wxString                    authorEmail;
        bool                        showContributorAvatars;
    };

    struct API
    {
        wxString python_interpreter;
        bool     enable_server;
    };

    COMMON_SETTINGS();

    virtual ~COMMON_SETTINGS();

    COMMON_SETTINGS_INTERNALS&       CsInternals() { return *m_csInternals; }
    const COMMON_SETTINGS_INTERNALS& CsInternals() const { return *m_csInternals; }

    virtual bool MigrateFromLegacy( wxConfigBase* aLegacyConfig ) override;

    /**
     * Creates the built-in environment variables and sets their default values
     */
    void InitializeEnvironment();

    /**
     * The backup format is the single switch that selects the autosave mechanism: the
     * incremental format records git local history while the zip format falls back to
     * legacy recovery files.  Either mechanism requires backups to be enabled.
     *
     * @return true when autosave should commit to the git local history.
     */
    bool AutosaveUsesLocalHistory() const { return m_Backup.enabled && m_Backup.format == BACKUP_FORMAT::INCREMENTAL; }

private:
    bool migrateSchema0to1();
    bool migrateSchema1to2();
    bool migrateSchema2to3();
    bool migrateSchema3to4();
    bool migrateSchema4to5();
    bool migrateSchema5to6();
    bool migrateSchema6to7();

    struct LEGACY_3D_SEARCH_PATH
    {
        wxString m_Alias;       // alias to the base path
        wxString m_Pathvar;     // base path as stored in the config file
        wxString m_Pathexp;     // expanded base path
        wxString m_Description; // description of the aliased path
    };

    static bool getLegacy3DHollerith( const std::string& aString, size_t& aIndex, wxString& aResult );
    bool        readLegacy3DResolverCfg( const wxString& aPath, std::vector<LEGACY_3D_SEARCH_PATH>& aSearchPaths );

public:
    APPEARANCE             m_Appearance;
    AUTO_BACKUP            m_Backup;
    ENVIRONMENT            m_Env;
    INPUT                  m_Input;
    NAVIGATION             m_Navigation;
    SPACEMOUSE             m_SpaceMouse;
    GRAPHICS               m_Graphics;
    SESSION                m_Session;
    SYSTEM                 m_System;
    DO_NOT_SHOW_AGAIN      m_DoNotShowAgain;
    EMBED_FILE_DEFAULTS    m_EmbedFileDefaults;
    RELATIVE_PATH_DEFAULTS m_RelativePathDefaults;
    BOARD_OPACITY_DEFAULTS m_BoardOpacityDefaults;
    PACKAGE_MANAGER        m_PackageManager;
    GIT                    m_Git;
    API                    m_Api;

    /// A new project opens with the Altium-style transparent 2D look's board opacities in place of
    /// m_BoardOpacityDefaults: 1 is on (the default), 0 is off; -1, from older files, is on as well
    int m_BoardOpacityTransparentLook = 1;

    /// The opacities of the Altium-style profile's Kictium Transparent 2D look (design note, #pcb-views).
    static BOARD_OPACITY_DEFAULTS TransparentTwoDOpacities();

    /// The opacities of the Kictium Standard 2D look: all opaque.
    static BOARD_OPACITY_DEFAULTS StandardTwoDOpacities();

    /**
     * Whether a new project opens with the transparent 2D look's opacities, from m_BoardOpacityTransparentLook.
     */
    bool DoesProjectOpenTransparent() const;

    /**
     * The board opacities a project with none stored opens with: the transparent 2D look where
     * DoesProjectOpenTransparent() says so, the user's own project defaults otherwise. A project that stores its
     * opacities keeps them, whatever this says.
     */
    BOARD_OPACITY_DEFAULTS GetNewProjectOpacities() const;

    /**
     * Apply the Altium-style mouse preset to the input settings once, and never again: the wheel scrolls vertically,
     * Shift+wheel horizontally, Ctrl+wheel zooms (KiCad's trackpad defaults), right-drag pans and middle-drag zooms.
     * What the user changes afterwards is theirs. The caller says so to the user and saves the settings.
     *
     * A new configuration starts with the preset's values, so it is marked applied with nothing changed.
     *
     * @return true when the preset changed a setting of an existing configuration, which the user is told; false when
     *         it was applied before, and when it changed nothing.
     */
    bool ApplyMousePresetOnce();

    /// Global field name templates shared by all project editors.
    TEMPLATES m_FieldNameTemplates;

    /// Extra directories to search for 3D models, added by the user through
    /// the 3D model migration dialog.  Persists across sessions.
    std::vector<wxString> m_Extra3DSearchDirs;

    /// Preview-component requirements explicitly dismissed by the user.
    std::vector<wxString> m_DeclinedModelPreviewRequirements;

    std::unique_ptr<COMMON_SETTINGS_INTERNALS> m_csInternals;
};
