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

#include <json_common.h>
#include <symbol_editor/symbol_editor_settings.h>


BOOST_AUTO_TEST_SUITE( SymbolEditorSettings )


/// The library fields table's columns were renamed; what was saved under the old names is still found (#1298)
BOOST_AUTO_TEST_CASE( TheFieldsTableKeepsWhatWasSavedUnderTheOldColumnNames )
{
    SYMBOL_EDITOR_SETTINGS settings;
    settings.Store();

    settings.Set<nlohmann::json>( "lib_field_editor.field_widths",
                                  { { "Symbol Name", 111 }, { "Keywords", 222 }, { "Power", 33 } } );
    nlohmann::json preset = { { "name", "mine" },
                              { "sort_field", "Keywords" },
                              { "fields_ordered", { { { "name", "Symbol Name" } }, { { "name", "LocalPower" } } } } };
    settings.Set<nlohmann::json>( "lib_field_editor.bom_presets", nlohmann::json::array( { preset } ) );
    settings.Set<int>( "meta.version", 1 );

    BOOST_REQUIRE( settings.Migrate() );

    std::optional<nlohmann::json> widths = settings.Get<nlohmann::json>( "lib_field_editor.field_widths" );
    BOOST_REQUIRE( widths );
    BOOST_CHECK_EQUAL( widths->value( "${SYMBOL_NAME}", 0 ), 111 );
    BOOST_CHECK_EQUAL( widths->value( "${SYMBOL_KEYWORDS}", 0 ), 222 );
    BOOST_CHECK_EQUAL( widths->value( "${SYMBOL_IS_POWER}", 0 ), 33 );

    std::optional<nlohmann::json> presets = settings.Get<nlohmann::json>( "lib_field_editor.bom_presets" );
    BOOST_REQUIRE( presets );
    const nlohmann::json& saved = presets->at( 0 );
    BOOST_CHECK_EQUAL( saved["sort_field"], "${SYMBOL_KEYWORDS}" );
    BOOST_CHECK_EQUAL( saved["fields_ordered"][0]["name"], "${SYMBOL_NAME}" );
    BOOST_CHECK_EQUAL( saved["fields_ordered"][1]["name"], "${SYMBOL_IS_LOCAL_POWER}" );
}


BOOST_AUTO_TEST_SUITE_END()
