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

# CI's x64-windows: the repository's own triplet (tools/custom_vcpkg_triplets), building the release libraries only.
# The jobs build RelWithDebInfo, which links the release libraries, so the debug ones would only cost disk space and
# hours on a hosted runner.
include("${CMAKE_CURRENT_LIST_DIR}/../../tools/custom_vcpkg_triplets/x64-windows.cmake")

set(VCPKG_BUILD_TYPE release)
