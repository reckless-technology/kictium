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

#ifndef VIEW_PRESETS_H
#define VIEW_PRESETS_H

#include <project/board_opacity_defaults.h>

#include <wx/string.h>

class APP_SETTINGS_BASE;

/**
 * The two built-in 2D view presets: a color theme with the board object opacities that go with it. Standard draws
 * everything opaque; Transparent is Altium's transparent 2D view.
 */
enum class VIEW_PRESET_2D
{
    STANDARD_2D,
    TRANSPARENT_2D
};

/**
 * Make the Kictium Transparent 2D color theme the theme of \a aSettings (one application's) the first time this is
 * called for it, and never again: what the user picks afterwards is theirs.
 *
 * The caller saves the settings and reloads the colors.
 *
 * @return true when the theme was set by this call; false when it was set before.
 */
bool ApplyDefaultColorThemeOnce( APP_SETTINGS_BASE& aSettings );

/// The key of the built-in color theme of \a aPreset.
wxString ViewPresetThemeId( VIEW_PRESET_2D aPreset );

/// The name \a aPreset is shown under: the name of its color theme.
wxString ViewPresetName( VIEW_PRESET_2D aPreset );

/**
 * The board object opacities of \a aPreset: tracks and arcs, vias, pads, zones and filled shapes. Standard 2D is
 * all 1.00. Transparent 2D is Altium's: tracks and arcs 0.85, vias 0.80, pads 0.80, zones 0.25 and shapes 0.60.
 * The other opacities (images, items outside the entered group) keep KiCad's defaults.
 */
BOARD_OPACITY_DEFAULTS ViewPresetOpacities( VIEW_PRESET_2D aPreset );

/**
 * Choose \a aPreset: make its color theme the theme of \a aSettings, and return the opacities that go with it for
 * the caller to set on the board view. The caller saves the settings and reloads the colors.
 */
BOARD_OPACITY_DEFAULTS ApplyViewPreset( APP_SETTINGS_BASE& aSettings, VIEW_PRESET_2D aPreset );

/**
 * Whether \a aPreset is the active one in \a aSettings: whether the color theme is the preset's. A theme that is
 * neither preset (a custom one) makes neither active. The View menu's 2D View Presets items check on this.
 */
bool IsViewPresetActive( const APP_SETTINGS_BASE& aSettings, VIEW_PRESET_2D aPreset );

/// How far one press of the mask level keys moves `appearance.hicontrast_dimming_factor`.
constexpr double DIMMING_FACTOR_STEP = 0.1;

/// \a aDimmingFactor moved by \a aSteps of DIMMING_FACTOR_STEP, held between 0 and 1 and rounded to the step.
double SteppedDimmingFactor( double aDimmingFactor, int aSteps );

#endif // VIEW_PRESETS_H
