/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, you may find one here:
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.html
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#include <tools/sch_find_similar.h>

#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_pin.h>
#include <sch_sheet_path.h>
#include <sch_symbol.h>


std::vector<EDA_ITEM*> CollectSchFindSimilarCandidates( SCH_SCREEN* aScreen, const SCH_SHEET_PATH* aSheetPath )
{
    std::vector<EDA_ITEM*> items;

    if( !aScreen )
        return items;

    for( SCH_ITEM* item : aScreen->Items() )
    {
        items.push_back( item );

        if( item->Type() == SCH_SYMBOL_T )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            for( SCH_FIELD& field : symbol->GetFields() )
                items.push_back( &field );

            for( SCH_PIN* pin : symbol->GetPins( aSheetPath ) )
                items.push_back( pin );
        }
        else if( item->Type() == SCH_SHEET_T )
        {
            SCH_SHEET* sheet = static_cast<SCH_SHEET*>( item );

            for( SCH_FIELD& field : sheet->GetFields() )
                items.push_back( &field );

            for( SCH_SHEET_PIN* pin : sheet->GetPins() )
                items.push_back( pin );
        }
    }

    return items;
}
