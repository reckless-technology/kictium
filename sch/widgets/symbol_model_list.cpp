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
#include "symbol_model_list.h"

#include <wx/intl.h>

#include <lib_id.h>
#include <lib_symbol.h>
#include <sch_field.h>
#include <sim/sim_model.h>


std::vector<wxString> SymbolModelColumns()
{
    return { _( "Model" ), _( "Type" ), _( "Location" ), _( "Description" ) };
}


namespace
{

wxString fieldText( const LIB_SYMBOL& aSymbol, const wxString& aName )
{
    const SCH_FIELD* field = aSymbol.GetField( aName );
    wxString         text = field ? field->GetText() : wxString();

    return text.Trim().Trim( false );
}

} // namespace


std::vector<SYMBOL_MODEL_ROW> SymbolModelRows( const LIB_SYMBOL& aSymbol )
{
    std::vector<SYMBOL_MODEL_ROW> rows;

    wxString footprint = aSymbol.GetFootprintField().GetText();
    footprint.Trim().Trim( false );

    if( !footprint.IsEmpty() )
    {
        SYMBOL_MODEL_ROW row{ SYMBOL_MODEL_KIND::FOOTPRINT, footprint, _( "Footprint" ), wxString(), wxString() };
        LIB_ID           footprintId;

        // A footprint named without its library is listed by the name alone
        if( footprintId.Parse( footprint ) == -1 && !footprintId.GetLibNickname().empty() )
        {
            row.m_model = footprintId.GetLibItemName().wx_str();
            row.m_location = footprintId.GetLibNickname().wx_str();
        }

        rows.push_back( row );
    }

    wxString device = fieldText( aSymbol, SIM_DEVICE_FIELD );
    wxString subtype = fieldText( aSymbol, SIM_DEVICE_SUBTYPE_FIELD );
    wxString library = fieldText( aSymbol, SIM_LIBRARY_FIELD );
    wxString name = fieldText( aSymbol, SIM_NAME_FIELD );

    if( !device.IsEmpty() || !library.IsEmpty() || !name.IsEmpty() )
    {
        wxString description = device;

        if( !subtype.IsEmpty() )
            description << ( description.IsEmpty() ? wxString() : wxString( wxS( " " ) ) ) << subtype;

        rows.push_back( { SYMBOL_MODEL_KIND::SIMULATION, name.IsEmpty() ? description : name, _( "Simulation" ),
                          library.IsEmpty() ? _( "Built-in" ) : library, description } );
    }

    return rows;
}


std::vector<wxString> SimulationModelFieldNames()
{
    return { SIM_DEVICE_FIELD, SIM_DEVICE_SUBTYPE_FIELD, SIM_PINS_FIELD, SIM_DECOMPOSITION_FIELD,
             SIM_PARAMS_FIELD, SIM_LIBRARY_FIELD,        SIM_NAME_FIELD, SIM_NODES_FORMAT_FIELD };
}
