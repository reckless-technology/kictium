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


#include <boost/test/unit_test.hpp>

#include <cmath>

#include <eda_units.h>
#include <tools/pcb_snap_grid.h>
#include <tools/pcb_grid_menu.h>

BOOST_AUTO_TEST_SUITE( PcbSnapGrid )

namespace
{
const EDA_IU_SCALE& scale()
{
    return pcbIUScale;
}


GRID_SETTINGS makeSettings()
{
    GRID_SETTINGS settings{};

    settings.grids = { GRID{ "100 mil", "2.54", "2.54" }, GRID{ "50 mil", "1.27", "1.27" },
                       GRID{ "25 mil", "0.635", "0.635" }, GRID{ "1 mm", "1", "1" }, GRID{ "Wide", "2.54", "1.27" } };
    settings.last_size_idx = 2;
    settings.style = KIGFX::GRID_STYLE::DOTS;
    settings.major_multiplier = 10;
    return settings;
}


/// The steps of the current grid in millimeters
VECTOR2D currentStep( const GRID_SETTINGS& aSettings )
{
    const VECTOR2D size = aSettings.grids[aSettings.last_size_idx].ToDouble( scale() );
    return VECTOR2D( scale().IUTomm( size.x ), scale().IUTomm( size.y ) );
}
} // namespace


BOOST_AUTO_TEST_CASE( AStepAGridOfTheListHasSelectsThatGrid )
{
    GRID_SETTINGS settings = makeSettings();

    // The current grid is 25 mil square; setting both steps to 1 mm selects the grid that has it
    BOOST_CHECK_EQUAL( SetSnapGridStep( settings, scale(), SNAP_GRID_AXIS::BOTH, 1.0 ), 3 );
    BOOST_CHECK_EQUAL( settings.last_size_idx, 3 );
    BOOST_CHECK_EQUAL( settings.grids.size(), 5u );
}


BOOST_AUTO_TEST_CASE( SettingOneAxisKeepsTheOtherAndMakesTheGlobalGridOnce )
{
    GRID_SETTINGS settings = makeSettings();

    // X to 2.54 mm with Y staying at 25 mil: no such grid in the list, so the global snap grid is made
    const int made = SetSnapGridStep( settings, scale(), SNAP_GRID_AXIS::X, 2.54 );

    BOOST_CHECK_EQUAL( made, 5 );
    BOOST_CHECK_EQUAL( settings.grids.size(), 6u );
    BOOST_CHECK( settings.grids[made].name == GlobalSnapGridName() );
    BOOST_CHECK_CLOSE( currentStep( settings ).x, 2.54, 0.01 );
    BOOST_CHECK_CLOSE( currentStep( settings ).y, 0.635, 0.01 );

    // Y to 0.25 mm rewrites the same grid instead of adding another
    BOOST_CHECK_EQUAL( SetSnapGridStep( settings, scale(), SNAP_GRID_AXIS::Y, 0.25 ), made );
    BOOST_CHECK_EQUAL( settings.grids.size(), 6u );
    BOOST_CHECK_CLOSE( currentStep( settings ).x, 2.54, 0.01 );
    BOOST_CHECK_CLOSE( currentStep( settings ).y, 0.25, 0.01 );
}


BOOST_AUTO_TEST_CASE( ASetThatLandsOnAnExistingNonSquareGridSelectsIt )
{
    GRID_SETTINGS settings = makeSettings();

    settings.last_size_idx = 1; // 50 mil square: Y stays at 1.27 mm, X to 2.54 mm is the "Wide" grid
    BOOST_CHECK_EQUAL( SetSnapGridStep( settings, scale(), SNAP_GRID_AXIS::X, 2.54 ), 4 );
    BOOST_CHECK_EQUAL( settings.grids.size(), 5u );
}


BOOST_AUTO_TEST_CASE( ABadStepChangesNothing )
{
    GRID_SETTINGS settings = makeSettings();

    BOOST_CHECK_EQUAL( SetSnapGridStep( settings, scale(), SNAP_GRID_AXIS::BOTH, 0.0 ), -1 );
    BOOST_CHECK_EQUAL( SetSnapGridStep( settings, scale(), SNAP_GRID_AXIS::BOTH, -1.0 ), -1 );
    BOOST_CHECK_EQUAL( settings.last_size_idx, 2 );
    BOOST_CHECK_EQUAL( settings.grids.size(), 5u );

    GRID_SETTINGS empty{};
    BOOST_CHECK_EQUAL( SetSnapGridStep( empty, scale(), SNAP_GRID_AXIS::BOTH, 1.0 ), -1 );
}


BOOST_AUTO_TEST_CASE( EveryAltiumStepCanBeSetOnEitherAxis )
{
    for( double step : AltiumGridStepsMillimeters() )
    {
        for( SNAP_GRID_AXIS axis : { SNAP_GRID_AXIS::X, SNAP_GRID_AXIS::Y } )
        {
            GRID_SETTINGS settings = makeSettings();
            BOOST_REQUIRE_GE( SetSnapGridStep( settings, scale(), axis, step ), 0 );

            const VECTOR2D now = currentStep( settings );

            BOOST_CHECK_CLOSE( axis == SNAP_GRID_AXIS::X ? now.x : now.y, step, 0.01 );
            BOOST_CHECK_CLOSE( axis == SNAP_GRID_AXIS::X ? now.y : now.x, 0.635, 0.01 );
        }
    }
}


BOOST_AUTO_TEST_CASE( TheEditorReadsTheCurrentGridAndDisplay )
{
    GRID_SETTINGS settings = makeSettings();
    settings.style = KIGFX::GRID_STYLE::LINES;
    settings.major_multiplier = 5;

    CARTESIAN_GRID_VALUES values = ReadCartesianGrid( settings, scale(), KIGFX::COLOR4D( 0.5, 0.5, 0.5, 1.0 ) );

    BOOST_CHECK_CLOSE( values.m_stepX, 0.635, 0.01 );
    BOOST_CHECK_CLOSE( values.m_stepY, 0.635, 0.01 );
    BOOST_CHECK( values.m_isLinked );
    BOOST_CHECK( values.m_style == KIGFX::GRID_STYLE::LINES );
    BOOST_CHECK_EQUAL( values.m_multiplier, 5 );
    BOOST_CHECK_CLOSE( values.m_color.r, 0.5, 0.01 );

    settings.last_size_idx = 4;
    values = ReadCartesianGrid( settings, scale(), KIGFX::COLOR4D() );
    BOOST_CHECK( !values.m_isLinked );
    BOOST_CHECK_CLOSE( values.m_stepX, 2.54, 0.01 );
    BOOST_CHECK_CLOSE( values.m_stepY, 1.27, 0.01 );
}


BOOST_AUTO_TEST_CASE( TheEditorWritesStepsStyleAndMultiplier )
{
    GRID_SETTINGS settings = makeSettings();

    CARTESIAN_GRID_VALUES values = ReadCartesianGrid( settings, scale(), KIGFX::COLOR4D() );
    values.m_stepX = 0.5;
    values.m_isLinked = true;
    values.m_stepY = 99.0; // a linked Y follows X, whatever it holds
    values.m_style = KIGFX::GRID_STYLE::SMALL_CROSS;
    values.m_multiplier = 5;

    WriteCartesianGrid( settings, scale(), values );

    BOOST_CHECK_CLOSE( currentStep( settings ).x, 0.5, 0.01 );
    BOOST_CHECK_CLOSE( currentStep( settings ).y, 0.5, 0.01 );
    BOOST_CHECK( settings.style == KIGFX::GRID_STYLE::SMALL_CROSS );
    BOOST_CHECK_EQUAL( settings.major_multiplier, 5 );

    // Unlinked, X and Y are their own
    values.m_isLinked = false;
    values.m_stepX = 1.0;
    values.m_stepY = 0.25;
    WriteCartesianGrid( settings, scale(), values );

    BOOST_CHECK_CLOSE( currentStep( settings ).x, 1.0, 0.01 );
    BOOST_CHECK_CLOSE( currentStep( settings ).y, 0.25, 0.01 );

    // The multiplier stays in the range the settings accept
    values.m_multiplier = 1;
    WriteCartesianGrid( settings, scale(), values );
    BOOST_CHECK_EQUAL( settings.major_multiplier, 2 );
    values.m_multiplier = 1000;
    WriteCartesianGrid( settings, scale(), values );
    BOOST_CHECK_EQUAL( settings.major_multiplier, 100 );
}


BOOST_AUTO_TEST_CASE( ResetToDefaultRestoresTheDisplayAndNotTheSteps )
{
    CARTESIAN_GRID_VALUES values;
    values.m_stepX = 0.5;
    values.m_stepY = 0.25;
    values.m_style = KIGFX::GRID_STYLE::LINES;
    values.m_multiplier = 50;
    values.m_color = KIGFX::COLOR4D( 1, 0, 0, 1 );

    ResetCartesianGridDisplay( values, KIGFX::COLOR4D( 0.2, 0.3, 0.4, 1.0 ) );

    BOOST_CHECK( values.m_style == KIGFX::GRID_STYLE::DOTS );
    BOOST_CHECK_EQUAL( values.m_multiplier, 10 );
    BOOST_CHECK_CLOSE( values.m_color.g, 0.3, 0.01 );
    BOOST_CHECK_CLOSE( values.m_stepX, 0.5, 0.01 );
    BOOST_CHECK_CLOSE( values.m_stepY, 0.25, 0.01 );
}


BOOST_AUTO_TEST_CASE( LighterAndDarkerStepTheColorAndKeepItsAlpha )
{
    const KIGFX::COLOR4D base( 0.4, 0.4, 0.4, 0.6 );
    const KIGFX::COLOR4D lighter = StepGridColor( base, true );
    const KIGFX::COLOR4D darker = StepGridColor( base, false );

    BOOST_CHECK_GT( lighter.r, base.r );
    BOOST_CHECK_LT( darker.r, base.r );
    BOOST_CHECK_CLOSE( lighter.a, 0.6, 0.01 );
    BOOST_CHECK_CLOSE( darker.a, 0.6, 0.01 );

    // Black does not go darker and white does not go lighter
    BOOST_CHECK_EQUAL( StepGridColor( KIGFX::COLOR4D( 0, 0, 0, 1 ), false ).r, 0.0 );
    BOOST_CHECK_CLOSE( StepGridColor( KIGFX::COLOR4D( 1, 1, 1, 1 ), true ).r, 1.0, 0.01 );
}


BOOST_AUTO_TEST_CASE( TheMultipliersAreInRange )
{
    for( int multiplier : CoarseGridMultipliers() )
    {
        BOOST_CHECK_GE( multiplier, 2 );
        BOOST_CHECK_LE( multiplier, 100 );
    }
}


BOOST_AUTO_TEST_CASE( SnapGridStepParametersRoundTrip )
{
    const int steps = static_cast<int>( AltiumGridStepsMillimeters().size() );

    for( int index = 0; index < steps; ++index )
    {
        BOOST_CHECK_EQUAL( EncodeSnapGridStep( false, index ), index );
        BOOST_CHECK_EQUAL( EncodeSnapGridStep( true, index ), SNAP_GRID_STEP_Y_OFFSET + index );
    }

    BOOST_CHECK_LT( steps, SNAP_GRID_STEP_Y_OFFSET );
}

BOOST_AUTO_TEST_SUITE_END()
