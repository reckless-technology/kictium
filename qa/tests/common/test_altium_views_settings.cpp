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

/**
 * @file test_altium_views_settings.cpp
 * The settings side of the Altium-style profile's views (design note, 5.7): the mask level steps and stops at both
 * ends, the two Kictium 2D color themes are built in and carry Altium's colors, Kictium Transparent 2D becomes an
 * editor's theme once and never again, a retired theme key moves to it, choosing a preset sets a theme and five
 * opacities, and a new project's opacities follow the profile.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <hotkey_defaults.h>
#include <view_presets.h>
#include <layer_ids.h>
#include <pcb_display_options.h>
#include <settings/app_settings.h>
#include <settings/color_settings.h>
#include <settings/common_settings.h>

#include <memory>
#include <vector>


namespace
{

/// Owns the built-in themes, and finds one by its key.
struct BUILTIN_THEMES
{
    BUILTIN_THEMES()
    {
        for( COLOR_SETTINGS* theme : COLOR_SETTINGS::CreateBuiltinColorSettings() )
            themes.emplace_back( theme );
    }

    COLOR_SETTINGS* Find( const wxString& aFilename ) const
    {
        for( const std::unique_ptr<COLOR_SETTINGS>& theme : themes )
        {
            if( theme->GetFilename() == aFilename )
                return theme.get();
        }

        return nullptr;
    }

    std::vector<std::unique_ptr<COLOR_SETTINGS>> themes;
};


KIGFX::COLOR4D rgb( int aRed, int aGreen, int aBlue )
{
    return KIGFX::COLOR4D( aRed / 255.0, aGreen / 255.0, aBlue / 255.0, 1.0 );
}

} // namespace


BOOST_AUTO_TEST_SUITE( AltiumViewsSettings )


BOOST_AUTO_TEST_CASE( TheMaskLevelStepsByTenthsAndStopsAtBothEnds )
{
    BOOST_CHECK_CLOSE( SteppedDimmingFactor( 0.8, 1 ), 0.9, 1e-9 );
    BOOST_CHECK_CLOSE( SteppedDimmingFactor( 0.8, -1 ), 0.7, 1e-9 );

    // The ends hold
    BOOST_CHECK_EQUAL( SteppedDimmingFactor( 1.0, 1 ), 1.0 );
    BOOST_CHECK_EQUAL( SteppedDimmingFactor( 0.95, 1 ), 1.0 );
    BOOST_CHECK_EQUAL( SteppedDimmingFactor( 0.0, -1 ), 0.0 );
    BOOST_CHECK_EQUAL( SteppedDimmingFactor( 0.04, -1 ), 0.0 );

    // A stored value that is off the tenths is brought onto them, and a long run of presses never drifts off them
    BOOST_CHECK_CLOSE( SteppedDimmingFactor( 0.83, 1 ), 0.9, 1e-9 );

    double factor = 0.0;

    for( int press = 0; press < 3; ++press )
        factor = SteppedDimmingFactor( factor, 1 );

    BOOST_CHECK_CLOSE( factor, 0.3, 1e-9 );

    for( int press = 0; press < 25; ++press )
        factor = SteppedDimmingFactor( factor, 1 );

    BOOST_CHECK_EQUAL( factor, 1.0 );

    for( int press = 0; press < 25; ++press )
        factor = SteppedDimmingFactor( factor, -1 );

    BOOST_CHECK_EQUAL( factor, 0.0 );
}


BOOST_AUTO_TEST_CASE( TheKictiumThemesAreBuiltInAndReadOnlyBesideTheOthers )
{
    BUILTIN_THEMES  builtins;
    COLOR_SETTINGS* standard = builtins.Find( COLOR_SETTINGS::COLOR_BUILTIN_KICTIUM_STANDARD_2D );
    COLOR_SETTINGS* transparent = builtins.Find( COLOR_SETTINGS::COLOR_BUILTIN_KICTIUM_TRANSPARENT_2D );

    BOOST_REQUIRE( standard );
    BOOST_REQUIRE( transparent );
    BOOST_CHECK_EQUAL( standard->GetName(), wxString( wxS( "Kictium Standard 2D" ) ) );
    BOOST_CHECK_EQUAL( transparent->GetName(), wxString( wxS( "Kictium Transparent 2D" ) ) );
    BOOST_CHECK( standard->IsReadOnly() );
    BOOST_CHECK( transparent->IsReadOnly() );

    // The theme names are the presets' names
    BOOST_CHECK_EQUAL( standard->GetName(), ViewPresetName( VIEW_PRESET_2D::STANDARD_2D ) );
    BOOST_CHECK_EQUAL( transparent->GetName(), ViewPresetName( VIEW_PRESET_2D::TRANSPARENT_2D ) );

    BOOST_CHECK( builtins.Find( COLOR_SETTINGS::COLOR_BUILTIN_DEFAULT ) );
    BOOST_CHECK( builtins.Find( COLOR_SETTINGS::COLOR_BUILTIN_CLASSIC ) );
    BOOST_CHECK( builtins.Find( COLOR_SETTINGS::COLOR_BUILTIN_RECKLESS ) );

    // Altium classic is gone
    BOOST_CHECK( !builtins.Find( COLOR_SETTINGS::COLOR_BUILTIN_ALTIUM_CLASSIC_RETIRED ) );
}


BOOST_AUTO_TEST_CASE( BothKictiumThemesCarryAltiumsColorsOnKeyLayers )
{
    BUILTIN_THEMES builtins;

    for( const wxString& id :
         { COLOR_SETTINGS::COLOR_BUILTIN_KICTIUM_STANDARD_2D, COLOR_SETTINGS::COLOR_BUILTIN_KICTIUM_TRANSPARENT_2D } )
    {
        COLOR_SETTINGS* theme = builtins.Find( id );

        BOOST_REQUIRE( theme );
        BOOST_TEST_CONTEXT( id )
        {
            // Copper: top red, bottom blue, the mid layers in order and then again from the first
            BOOST_CHECK( theme->GetColor( F_Cu ) == rgb( 0xFF, 0x00, 0x00 ) );
            BOOST_CHECK( theme->GetColor( B_Cu ) == rgb( 0x00, 0x00, 0xFF ) );
            BOOST_CHECK( theme->GetColor( In1_Cu ) == rgb( 0xBC, 0x8E, 0x00 ) );
            BOOST_CHECK( theme->GetColor( In2_Cu ) == rgb( 0x70, 0xDB, 0xFA ) );
            BOOST_CHECK( theme->GetColor( In3_Cu ) == rgb( 0x00, 0xCC, 0x66 ) );
            BOOST_CHECK( theme->GetColor( In4_Cu ) == rgb( 0x99, 0x66, 0xFF ) );
            BOOST_CHECK( theme->GetColor( In5_Cu ) == rgb( 0x00, 0xFF, 0xFF ) );
            BOOST_CHECK( theme->GetColor( In6_Cu ) == rgb( 0x80, 0x00, 0x80 ) );
            BOOST_CHECK( theme->GetColor( In7_Cu ) == rgb( 0xFF, 0x00, 0xFF ) );
            BOOST_CHECK( theme->GetColor( In8_Cu ) == rgb( 0x80, 0x80, 0x00 ) );
            BOOST_CHECK( theme->GetColor( In9_Cu ) == rgb( 0xBC, 0x8E, 0x00 ) );
            BOOST_CHECK( theme->GetColor( In16_Cu ) == rgb( 0x80, 0x80, 0x00 ) );
            BOOST_CHECK( theme->GetColor( In30_Cu ) == theme->GetColor( In6_Cu ) );

            // Paste, mask and mechanical layers
            BOOST_CHECK( theme->GetColor( F_Paste ) == rgb( 0x80, 0x80, 0x80 ) );
            BOOST_CHECK( theme->GetColor( B_Paste ) == rgb( 0x80, 0x00, 0x00 ) );
            BOOST_CHECK( theme->GetColor( Dwgs_User ) == rgb( 0xFF, 0x00, 0xFF ) );
            BOOST_CHECK( theme->GetColor( Cmts_User ) == rgb( 0x80, 0x00, 0x80 ) );
            BOOST_CHECK( theme->GetColor( Eco1_User ) == rgb( 0xFF, 0x00, 0x2A ) );
            BOOST_CHECK( theme->GetColor( Eco2_User ) == rgb( 0x80, 0x00, 0x00 ) );

            // Holes, connection lines, markers, grid and the canvas.  The pad and via holes are Altium's hues at about
            // half the value (#009190 and #816200 became #004848 and #403100, #199), and the via hole then darkened to
            // #1D1600 so it is darker than the pad hole by 1.5:1 (#471)
            BOOST_CHECK( theme->GetColor( LAYER_NON_PLATEDHOLES ) == rgb( 0x00, 0x48, 0x48 ) );
            BOOST_CHECK( theme->GetColor( LAYER_VIA_HOLES ) == rgb( 0x1D, 0x16, 0x00 ) );
            BOOST_CHECK( theme->GetColor( LAYER_VIA_HOLEWALLS ) == rgb( 0xC0, 0xC0, 0xC0 ) );
            BOOST_CHECK( theme->GetColor( LAYER_RATSNEST ) == rgb( 0x9E, 0xA1, 0x75 ) );
            BOOST_CHECK( theme->GetColor( LAYER_DRC_HIGHLIGHTED ) == rgb( 0xFF, 0xFF, 0xFF ) );
            BOOST_CHECK( theme->GetColor( LAYER_GRID ) == rgb( 0x91, 0x8D, 0x90 ) );
            BOOST_CHECK( theme->GetColor( LAYER_SUBGRIDS ) == rgb( 0x4D, 0x4D, 0x5C ) );
            BOOST_CHECK( theme->GetColor( LAYER_GRID_AXES ) == rgb( 0xFF, 0xFF, 0xFF ) );
            BOOST_CHECK( theme->GetColor( LAYER_PCB_BACKGROUND ) == rgb( 0, 0, 0 ) );

            // The red and the green of the markers keep a translucency
            const KIGFX::COLOR4D drcError = theme->GetColor( LAYER_DRC_ERROR );
            BOOST_CHECK( drcError.WithAlpha( 1.0 ) == rgb( 0x00, 0xFF, 0x00 ) );
            const KIGFX::COLOR4D waived = theme->GetColor( LAYER_DRC_EXCLUSION );
            BOOST_CHECK( waived.WithAlpha( 1.0 ) == rgb( 0xB0, 0xE0, 0x20 ) );

            // The schematic colors are those of the retired Altium classic theme: a white sheet, blue wires
            BOOST_CHECK( theme->GetColor( LAYER_SCHEMATIC_BACKGROUND ) == rgb( 255, 255, 255 ) );
            BOOST_CHECK( theme->GetColor( LAYER_WIRE ) == rgb( 0, 0, 128 ) );
            BOOST_CHECK( theme->GetColor( LAYER_DEVICE ) == rgb( 0, 0, 255 ) );
            BOOST_CHECK( theme->GetColor( LAYER_LOCLABEL ) == rgb( 128, 0, 0 ) );
            BOOST_CHECK( theme->GetColor( LAYER_GLOBLABEL ) == rgb( 128, 0, 0 ) );
        }
    }

    // Neither is another dark theme
    BOOST_CHECK( builtins.Find( COLOR_SETTINGS::COLOR_BUILTIN_KICTIUM_STANDARD_2D )->GetColor( F_Cu )
                 != builtins.Find( COLOR_SETTINGS::COLOR_BUILTIN_RECKLESS )->GetColor( F_Cu ) );
}


BOOST_AUTO_TEST_CASE( OnlyTheOverlayAndTheOutlineDifferBetweenTheTwoThemes )
{
    BUILTIN_THEMES  builtins;
    COLOR_SETTINGS* standard = builtins.Find( COLOR_SETTINGS::COLOR_BUILTIN_KICTIUM_STANDARD_2D );
    COLOR_SETTINGS* transparent = builtins.Find( COLOR_SETTINGS::COLOR_BUILTIN_KICTIUM_TRANSPARENT_2D );

    BOOST_REQUIRE( standard );
    BOOST_REQUIRE( transparent );

    // Standard: opaque. Transparent: Altium's overlay transparency on the silkscreen, its keep-out transparency on the
    // outline
    BOOST_CHECK_EQUAL( standard->GetColor( F_SilkS ).a, 1.0 );
    BOOST_CHECK_EQUAL( standard->GetColor( B_SilkS ).a, 1.0 );
    BOOST_CHECK_CLOSE( transparent->GetColor( F_SilkS ).a, 0.85, 0.2 );
    BOOST_CHECK_CLOSE( transparent->GetColor( B_SilkS ).a, 0.85, 0.2 );
    BOOST_CHECK_CLOSE( transparent->GetColor( Edge_Cuts ).a, 0.80, 0.2 );

    BOOST_CHECK( transparent->GetColor( F_SilkS ).WithAlpha( 1.0 ) == rgb( 0xFF, 0xFF, 0x00 ) );
    BOOST_CHECK( transparent->GetColor( B_SilkS ).WithAlpha( 1.0 ) == rgb( 0x80, 0x80, 0x00 ) );

    // The copper is the same opaque color in both: the translucency of the copper is the opacity sliders'
    BOOST_CHECK( standard->GetColor( F_Cu ) == transparent->GetColor( F_Cu ) );
    BOOST_CHECK( standard->GetColor( B_Cu ) == transparent->GetColor( B_Cu ) );
}


BOOST_AUTO_TEST_CASE( TheThemeIsSetOnceAndNeverAgain )
{
    APP_SETTINGS_BASE settings( "altium_theme_apply_once_test", 0 );
    settings.m_ColorTheme = COLOR_SETTINGS::COLOR_BUILTIN_DEFAULT;
    settings.m_AltiumColorThemeApplied = false;

    // The theme, once
    BOOST_CHECK( ApplyDefaultColorThemeOnce( settings ) );
    BOOST_CHECK_EQUAL( settings.m_ColorTheme, COLOR_SETTINGS::COLOR_BUILTIN_KICTIUM_TRANSPARENT_2D );
    BOOST_CHECK( settings.m_AltiumColorThemeApplied );

    // The user picks another theme: it stays
    settings.m_ColorTheme = COLOR_SETTINGS::COLOR_BUILTIN_RECKLESS;
    BOOST_CHECK( !ApplyDefaultColorThemeOnce( settings ) );
    BOOST_CHECK_EQUAL( settings.m_ColorTheme, COLOR_SETTINGS::COLOR_BUILTIN_RECKLESS );

    // ... and across a restart
    settings.Store();
    settings.m_AltiumColorThemeApplied = false;
    settings.Load();
    BOOST_CHECK( settings.m_AltiumColorThemeApplied );
}


BOOST_AUTO_TEST_CASE( ANewProjectOpensTransparentUnlessTheSettingSaysOtherwise )
{
    COMMON_SETTINGS settings;
    settings.ResetToDefaults();

    // The default is on
    BOOST_CHECK_EQUAL( settings.m_BoardOpacityProfileLook, 1 );
    BOOST_CHECK( settings.DoesProjectOpenTransparent() );

    settings.m_BoardOpacityDefaults.m_PadOpacity = 0.4;

    BOARD_OPACITY_DEFAULTS look = settings.GetNewProjectOpacities();

    BOOST_CHECK_EQUAL( look.m_PadOpacity, 0.80 );
    BOOST_CHECK_EQUAL( look.m_ViaOpacity, 0.80 );
    BOOST_CHECK_EQUAL( look.m_TrackOpacity, 0.85 );
    BOOST_CHECK_EQUAL( look.m_ZoneOpacity, 0.25 );
    BOOST_CHECK_EQUAL( look.m_ShapeOpacity, 0.60 );

    const BOARD_OPACITY_DEFAULTS preset = ViewPresetOpacities( VIEW_PRESET_2D::TRANSPARENT_2D );

    BOOST_CHECK_EQUAL( look.m_TrackOpacity, preset.m_TrackOpacity );
    BOOST_CHECK_EQUAL( look.m_ZoneOpacity, preset.m_ZoneOpacity );

    // Off: the user's own project defaults
    settings.m_BoardOpacityProfileLook = 0;
    BOOST_CHECK( !settings.DoesProjectOpenTransparent() );
    BOOST_CHECK_EQUAL( settings.GetNewProjectOpacities().m_PadOpacity, 0.4 );

    // -1, which older files hold for "follow the profile", is on
    settings.m_BoardOpacityProfileLook = -1;
    BOOST_CHECK( settings.DoesProjectOpenTransparent() );
}


BOOST_AUTO_TEST_SUITE_END()
