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


/**
 * @file
 * An edit in the Properties grid that gives every item the value it already holds is no edit (#506): the Width editor
 * commits on Enter and again on losing the focus, and the second commit must not make an undo entry.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <widgets/properties_panel.h>

#include <wx/variant.h>

BOOST_AUTO_TEST_SUITE( PropertiesPanelEdit )


BOOST_AUTO_TEST_CASE( AValueAlreadyHeldIsNoEdit )
{
    BOOST_CHECK( DoesEditChangeNothing( { wxVariant( 400000L ) }, 1, wxVariant( 400000L ) ) );
    BOOST_CHECK( DoesEditChangeNothing( { wxVariant( 400000L ), wxVariant( 400000L ) }, 2, wxVariant( 400000L ) ) );
}


BOOST_AUTO_TEST_CASE( ADifferentValueIsAnEdit )
{
    BOOST_CHECK( !DoesEditChangeNothing( { wxVariant( 250000L ) }, 1, wxVariant( 400000L ) ) );

    // One item of two differs
    BOOST_CHECK( !DoesEditChangeNothing( { wxVariant( 400000L ), wxVariant( 500000L ) }, 2, wxVariant( 400000L ) ) );
}


BOOST_AUTO_TEST_CASE( AnEditThatCannotBeJudgedIsAnEdit )
{
    // Nothing selected, or a value that could not be read for one of two items
    BOOST_CHECK( !DoesEditChangeNothing( {}, 0, wxVariant( 400000L ) ) );
    BOOST_CHECK( !DoesEditChangeNothing( { wxVariant( 400000L ) }, 2, wxVariant( 400000L ) ) );

    // A cleared (mixed) value is a change from a held one
    wxVariant cleared;
    BOOST_CHECK( !DoesEditChangeNothing( { wxVariant( 400000L ) }, 1, cleared ) );
}


BOOST_AUTO_TEST_SUITE_END()
