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

#ifndef LIBRARY_REVISION_H
#define LIBRARY_REVISION_H

#include <cstdint>

/**
 * A value that changes whenever the contents a library panel would list from a library change (#864): the symbol
 * library manager's hash of a library, or the footprint library adapter's revision of one. It is opaque: two values are
 * only compared for equality, never ordered, and an unchanged value means unchanged contents.
 */
using LIBRARY_REVISION = uint64_t;

#endif // LIBRARY_REVISION_H
