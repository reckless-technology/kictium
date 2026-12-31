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
#include <qa_utils/wx_utils/unit_test_utils.h>
#include <boost/test/unit_test.hpp>

#include <stdexcept>
#include <string>

#include <gal/gal_display_options.h>
#include <gal/graphics_abstraction_layer.h>


namespace
{

/// A GAL whose context dies: closing a drawing or an update raises an error
class FAILING_GAL : public KIGFX::GAL
{
public:
    explicit FAILING_GAL( KIGFX::GAL_DISPLAY_OPTIONS& aOptions ) :
            KIGFX::GAL( aOptions )
    {
    }

    void EndDrawing() override { throw std::runtime_error( "end of drawing" ); }

protected:
    void endUpdate() override { throw std::runtime_error( "end of update" ); }
};


/// @return the message of the error which leaves a scope of type CONTEXT, after a first one if @p aDoesBodyThrow
template <typename CONTEXT>
std::string errorLeaving( bool aDoesBodyThrow )
{
    KIGFX::GAL_DISPLAY_OPTIONS options;
    FAILING_GAL                gal( options );

    try
    {
        CONTEXT context( &gal );

        if( aDoesBodyThrow )
            throw std::runtime_error( "first" );
    }
    catch( const std::runtime_error& error )
    {
        return error.what();
    }

    return std::string();
}

} // namespace


BOOST_AUTO_TEST_SUITE( GalContextUnwinding )


// A second error leaving a destructor while the first unwinds would end the program
BOOST_AUTO_TEST_CASE( FirstErrorSurvives )
{
    BOOST_CHECK_EQUAL( errorLeaving<KIGFX::GAL_DRAWING_CONTEXT>( true ), "first" );
    BOOST_CHECK_EQUAL( errorLeaving<KIGFX::GAL_UPDATE_CONTEXT>( true ), "first" );
}


BOOST_AUTO_TEST_CASE( LoneErrorLeaves )
{
    BOOST_CHECK_EQUAL( errorLeaving<KIGFX::GAL_DRAWING_CONTEXT>( false ), "end of drawing" );
    BOOST_CHECK_EQUAL( errorLeaving<KIGFX::GAL_UPDATE_CONTEXT>( false ), "end of update" );
}


BOOST_AUTO_TEST_SUITE_END()
