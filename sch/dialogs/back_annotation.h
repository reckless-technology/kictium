/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

class SCH_EDIT_FRAME;

/**
 * Back annotation (board to schematic), Altium's Design > Update Schematics: count the differences, offer an
 * automatic change order for them, and show it in the Engineering Change Order dialog.
 *
 * The unmatched footprints and symbols are rows of the order (Altium shows match dialogs for them, which needs a way
 * to pair a footprint with a symbol by hand that back annotation does not have).
 */
void ShowBackAnnotationChangeOrder( SCH_EDIT_FRAME* aFrame );
