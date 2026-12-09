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

# The names a package is installed under: programs, kiface modules, install directories and bundles.
#
# Nothing a Kictium package installs can have the name of something an installed KiCad package installs, so the two can
# be installed side by side
# (docs/reckless/kictium-release.md, sections 2.2 to 2.5 and decisions 2 and 5).
#
# Variables set here:
#
#   KICAD_INSTALL_NAME        the directory name under share/, lib/ and doc: "kicad" or "kictium"
#   KICAD_APP_ID              the application identifier: "com.recklesstechnology.kictium" (reverse domain, then name)
#   KICAD_PROGRAM_PREFIX      what every program but the manager starts with: "" or "kictium-"
#   KICAD_PROGRAM_KICAD       the project manager: "kicad" or "kictium"
#   KICAD_PROGRAM_CLI         "kicad-cli" or "kictium-cli"
#   KICAD_PROGRAM_EESCHEMA, _PCBNEW, _GERBVIEW, _PL_EDITOR, _PCB_CALCULATOR, _CVPCB
#                             the editors: the prefix and a short name (kictium-sch, kictium-pcb, kictium-gbr,
#                             kictium-dws, kictium-calc, kictium-fp); the CMake targets keep their names
#   KICAD_SHORT_EESCHEMA, _PCBNEW, _GERBVIEW, _PL_EDITOR, _PCB_CALCULATOR, _CVPCB
#                             the short names alone (sch, pcb, gbr, dws, calc, fp); a kiface module's file name is
#                             KICAD_KIFACE_PREFIX and its short name, so _kictium-pcb.kiface
#   KICAD_KIFACE_PREFIX       the start of a kiface module's file name: "_" or "_kictium-"
#   KICAD_DISPLAY_NAME        the product name in a launcher's Name: "KiCad" or "Kictium"
#   KICAD_BUNDLE_ID_BASE      what an editor's macOS bundle identifier starts with: "org.kicad" or the app id
#   KICAD_BUNDLE_TITLE_PREFIX what an editor's bundle display name starts with: "" or "Kictium "
#   KICAD_COPYRIGHT           the copyright line of a bundle or a Windows resource: extended, never replaced
#   KICAD_BUNDLE_NAME         the macOS bundle name, "KiCad" or "Kictium"
#
# The CMake targets keep their names (kicad, eeschema, pcbnew, ...): only what is built and installed is renamed.

set( KICAD_INSTALL_NAME "kictium" )
set( KICAD_APP_ID "com.recklesstechnology.kictium" )
set( KICAD_PROGRAM_PREFIX "kictium-" )
set( KICAD_PROGRAM_KICAD "kictium" )
set( KICAD_PROGRAM_CLI "kictium-cli" )
set( KICAD_KIFACE_PREFIX "_kictium-" )
set( KICAD_BUNDLE_NAME "Kictium" )
set( KICAD_DISPLAY_NAME "Kictium" )
set( KICAD_BUNDLE_ID_BASE "${KICAD_APP_ID}" )
set( KICAD_BUNDLE_TITLE_PREFIX "Kictium " )
set( KICAD_COPYRIGHT "Copyright The KiCad Developers and Reckless Technology" )

set( KICAD_SHORT_EESCHEMA "sch" )
set( KICAD_SHORT_PCBNEW "pcb" )
set( KICAD_SHORT_GERBVIEW "gbr" )
set( KICAD_SHORT_PL_EDITOR "dws" )
set( KICAD_SHORT_PCB_CALCULATOR "calc" )
set( KICAD_SHORT_CVPCB "fp" )

set( KICAD_PROGRAM_EESCHEMA "${KICAD_PROGRAM_PREFIX}${KICAD_SHORT_EESCHEMA}" )
set( KICAD_PROGRAM_PCBNEW "${KICAD_PROGRAM_PREFIX}${KICAD_SHORT_PCBNEW}" )
set( KICAD_PROGRAM_GERBVIEW "${KICAD_PROGRAM_PREFIX}${KICAD_SHORT_GERBVIEW}" )
set( KICAD_PROGRAM_PL_EDITOR "${KICAD_PROGRAM_PREFIX}${KICAD_SHORT_PL_EDITOR}" )
set( KICAD_PROGRAM_PCB_CALCULATOR "${KICAD_PROGRAM_PREFIX}${KICAD_SHORT_PCB_CALCULATOR}" )
set( KICAD_PROGRAM_CVPCB "${KICAD_PROGRAM_PREFIX}${KICAD_SHORT_CVPCB}" )
