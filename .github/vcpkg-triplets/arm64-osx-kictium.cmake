#
#  This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
#
#  Copyright Reckless Technology.
#
#  This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
#  License as published by the Free Software Foundation, version 3 of the License.
#
#  This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
#  warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
#  details.
#
#  You should have received a copy of the GNU General Public License along with this program.  If not, see
#  <https://www.gnu.org/licenses/>.
#
#  SPDX-License-Identifier: GPL-3.0-only
#

# The libraries of the macOS disk image (#1203): built from source, so that they run on the oldest macOS Kictium claims.
# Homebrew's are built for the macOS of the machine that installs them. Release only, and shared, as Homebrew's are, so
# that the LGPL ones stay replaceable.
set(VCPKG_TARGET_ARCHITECTURE arm64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)
set(VCPKG_BUILD_TYPE release)

set(VCPKG_CMAKE_SYSTEM_NAME Darwin)
set(VCPKG_OSX_ARCHITECTURES arm64)
set(VCPKG_OSX_DEPLOYMENT_TARGET 15.0)
set(VCPKG_FIXUP_MACHO_RPATH ON)

# CMake searches Homebrew's prefix by itself on Apple silicon; a port that found a library there would link it
set(VCPKG_CMAKE_CONFIGURE_OPTIONS -DCMAKE_SYSTEM_IGNORE_PREFIX_PATH=/opt/homebrew)
