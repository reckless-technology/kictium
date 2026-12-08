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

#ifndef SCH_FIND_SIMILAR_H
#define SCH_FIND_SIMILAR_H

#include <vector>

class EDA_ITEM;
class SCH_SCREEN;
class SCH_SHEET_PATH;

/**
 * Every object on a sheet that Find Similar Objects can look at: the sheet's items, and what sits inside them (a
 * symbol's fields and pins, a sheet's fields and pins).
 *
 * @param aScreen is the sheet's screen.
 * @param aSheetPath is the path the sheet is shown by, which says which unit of a shared symbol is meant.
 */
std::vector<EDA_ITEM*> CollectSchFindSimilarCandidates( SCH_SCREEN* aScreen, const SCH_SHEET_PATH* aSheetPath );

#endif
