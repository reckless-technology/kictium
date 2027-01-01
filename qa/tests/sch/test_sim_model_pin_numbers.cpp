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
 * The pin numbers of a simulation model do not depend on the computer's character set (#1267): the model's serializer
 * works in UTF-8, and the pin numbers went between it and the fields through the locale's conversion.
 */

#include <qa_utils/wx_utils/latin1_locale.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <memory>
#include <vector>

#include <lib_symbol.h>
#include <reporter.h>
#include <sch_field.h>
#include <sim/sim_model.h>
#include <sim/spice_generator.h>


BOOST_AUTO_TEST_SUITE( SimModelPinNumbers )


BOOST_AUTO_TEST_CASE( PinNumbersBeyondAsciiAreReadAndWrittenAsTheyAre )
{
    // One letter which Latin-1 holds, and one which it does not
    const std::vector<wxString> pins = { wxString::FromUTF8( "\xC3\xA9"
                                                             "1" ),
                                         wxString::FromUTF8( "\xCE\xA9"
                                                             "2" ) };
    const wxString              pinMap = pins[0] + wxS( "=+ " ) + pins[1] + wxS( "=-" );

    KI_TEST::SCOPED_LATIN1_LOCALE latin1;

    LIB_SYMBOL symbol( wxS( "symbol" ), nullptr );
    symbol.GetReferenceField().SetText( wxS( "R1" ) );

    std::vector<SCH_FIELD> fields = { symbol.GetReferenceField() };

    SetFieldValue( fields, SIM_DEVICE_FIELD, "R" );
    SetFieldValue( fields, SIM_PINS_FIELD, "" );
    fields.emplace_back( &symbol, FIELD_T::USER, SIM_PINS_FIELD );
    fields.back().SetText( pinMap );

    WX_STRING_REPORTER         reporter;
    std::unique_ptr<SIM_MODEL> model = SIM_MODEL::Create( fields, false, 0, pins, reporter );

    BOOST_REQUIRE_EQUAL( model->GetPins().size(), 2 );
    BOOST_CHECK( model->GetPins()[0].get().symbolPinNumber == pins[0] );
    BOOST_CHECK( model->GetPins()[1].get().symbolPinNumber == pins[1] );

    // The simulator finds each pin's net under the pin number, which its netlist items hold in UTF-8
    SPICE_ITEM item;
    item.refName = "R1";
    item.pinNumbers = { pins[1].utf8_string(), pins[0].utf8_string() };
    item.pinNetNames = { "second", "first" };
    BOOST_CHECK_EQUAL( model->SpiceGenerator().ItemPins( item ), " first second" );

    model->WriteFields( fields );

    SCH_FIELD* written = FindField( fields, SIM_PINS_FIELD );
    BOOST_REQUIRE( written );
    BOOST_CHECK_MESSAGE( written->GetText() == pinMap, "written as " << written->GetText().utf8_string() );
}


BOOST_AUTO_TEST_SUITE_END()
