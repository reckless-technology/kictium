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

#ifndef IPC_FOOTPRINT_BUILDER_H
#define IPC_FOOTPRINT_BUILDER_H

#include "ipc_land_pattern.h"

class FOOTPRINT;

/**
 * Draw a land pattern into a footprint: its pads on the copper, mask and paste layers, the courtyard, the silkscreen
 * and the fabrication outline, the pin 1 marker, the fields' places and the description. The footprint's name,
 * reference and value text are the caller's (a footprint made with CreateNewFootprint has them); an existing pad or
 * graphic of the footprint is left alone.
 */
void PopulateFootprintFromLandPattern( FOOTPRINT& aFootprint, const IPC7351::LAND_PATTERN& aPattern );

#endif
