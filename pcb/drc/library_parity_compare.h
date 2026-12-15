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
#ifndef LIBRARY_PARITY_COMPARE_H
#define LIBRARY_PARITY_COMPARE_H

class PAD;
class PCB_SHAPE;
class REPORTER;
class ZONE;

/*
 * The item comparisons of the library parity check (drc_test_provider_library_parity.cpp), for the other code that
 * compares a board footprint with its library footprint (footprint_library_diff.h). Each is true when the board's item
 * differs from the library's; the shapes are expected to have been normalized (NormalizeForCompare) first.
 */

bool padNeedsUpdate( const PAD* a, const PAD* bLib, REPORTER* aReporter );

bool shapeNeedsUpdate( const PCB_SHAPE& curr_shape, const PCB_SHAPE& ref_shape );

bool zoneNeedsUpdate( const ZONE* a, const ZONE* b, REPORTER* aReporter );

#endif // LIBRARY_PARITY_COMPARE_H
