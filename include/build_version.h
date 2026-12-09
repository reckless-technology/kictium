/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2007-2014 Jean-Pierre Charras, jp.charras at wanadoo.fr
 * Copyright The KiCad Developers, see AUTHORS.TXT for contributors.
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
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/* Date for kicad build version */

#ifndef KICAD_BUILD_VERSION_H
#define KICAD_BUILD_VERSION_H

#include <kicommon.h>
#include <tuple>

class wxString;

/**
 * Get the full KiCad version string. This string contains platform-specific information
 * added by the packagers. It is created by CMake in the KICAD_FULL_VERSION variable.
 *
 * @return the full version string
 */
KICOMMON_API wxString GetBuildVersion();

/**
 * Get the KiCad version string without the information added by the packagers.
 * It is created by CMake in the KICAD_VERSION variable.
 *
 * @return the base version string
 */
KICOMMON_API wxString GetBaseVersion();

/**
 * @return the bitness name string (like "Little endian")
 */
KICOMMON_API wxString GetPlatformGetBitnessName();

/**
 * Get the semantic version string for KiCad defined inside the KiCadVersion.cmake file in
 * the variable KICAD_SEMANTIC_VERSION.
 *
 * @return the semantic version string
 */
KICOMMON_API wxString GetSemanticVersion();

/**
 * Get only the major and minor version in a string major.minor.
 * This is extracted by CMake from the KICAD_SEMANTIC_VERSION variable.
 *
 * @return the major and minor version as a string
 */
KICOMMON_API wxString GetMajorMinorVersion();

/**
 * Get the major, minor and patch version in a string major.minor.patch
 * This is extracted by CMake from the KICAD_SEMANTIC_VERSION variable.
 *
 * @return the major.minor.patch version as a string
 */
KICOMMON_API wxString GetMajorMinorPatchVersion();

/**
 * Get the build date as a string.
 *
 * @return the build date string
 */
KICOMMON_API wxString GetBuildDate();

/**
 * Get the commit hash as a string.
 *
 * @return the commit hash string
 */
KICOMMON_API wxString GetCommitHash();

/**
 * Get the build version numbers as a tuple
 *
 * @return A tuple with three ints for major/minor/patch revisions
 */
KICOMMON_API const std::tuple<int, int, int>& GetMajorMinorPatchTuple();

/**
 * Check if the build is meant to be nightly
 * @return true if running nightly build
 */
KICOMMON_API bool IsNightlyVersion();

/**
 * Get the name of the product the user is running: "Kictium".
 * This is the name that replaces the {product} token in a translated string (see SubstituteProductName()). It is not
 * the name of the file formats, libraries or interfaces, which stay KiCad's.
 *
 * @return the product name
 */
KICOMMON_API wxString GetProductName();

/**
 * Get the Kictium version, major.minor.build, such as 1.0.57. It comes from the newest vMAJOR.MINOR tag and the number
 * of commits since it (cmake/KictiumVersion.cmake). It is kept apart from the KiCad base version, which every
 * file-format, settings and package-compatibility use still takes from GetMajorMinorVersion() and the like.
 *
 * @return the Kictium version
 */
KICOMMON_API wxString GetKictiumVersion();

/**
 * Get the Kictium major and minor version as major.minor, such as 1.0.
 *
 * @return the major.minor version
 */
KICOMMON_API wxString GetKictiumMajorMinorVersion();

/**
 * Get the Kictium version with the KiCad base version it is built from, such as
 * "Kictium 1.0.57 (based on KiCad 10.99.0-7145-g61340fa14e)".
 *
 * @return the full Kictium version string
 */
KICOMMON_API wxString GetKictiumVersionFull();

/**
 * Get the major.minor version the user knows the product by: the Kictium one (1.0). Use it where a window or a message
 * names the product and its version. A file format, a settings directory or a package check must keep using
 * GetMajorMinorVersion().
 *
 * @return the product's major.minor version
 */
KICOMMON_API wxString GetProductMajorMinorVersion();

/**
 * Get the version string for the product the user is running, as About and bug reports show it: the full Kictium
 * version.
 *
 * @return the product's build version string
 */
KICOMMON_API wxString GetProductBuildVersion();

/**
 * Get the version text an exported file carries for the program that wrote it, for a field that sits beside a
 * vendor or application field: "1.0.57 (based on KiCad
 * 10.99.0-7145-g61340fa14e)". The KiCad it is based on stays in the text, so a downstream tool that
 * looks for "KiCad" still finds it (docs/reckless/kictium-release.md, decision 7).
 *
 * @return the version text for a file's generator field
 */
KICOMMON_API wxString GetGeneratorVersion();

/**
 * Get the product name for a field where a downstream tool may look for "KiCad": "Kictium (based on KiCad)".
 *
 * @return the product name, with the KiCad it is based on
 */
KICOMMON_API wxString GetProductNameWithBase();

/**
 * Get the whole generator text an exported file carries: GetProductName() and GetGeneratorVersion(), such as
 * "Kictium 1.0.57 (based on KiCad 10.99.0-7145-g61340fa14e)".
 *
 * @return the generator text for a file that has one free-form field
 */
KICOMMON_API wxString GetGeneratorText();

/**
 * Get the sentence that credits KiCad, "Based on KiCad 10.99.0-7145-g61340fa14e", that a modified version must carry
 * (GNU GPL version 3, section 5).
 *
 * @return the notice
 */
KICOMMON_API wxString GetBasedOnKiCadNotice();

/**
 * The public home of the source of this program and of every release of it, as the written source offer names it.
 */
KICOMMON_API wxString GetSourceCodeUrl();

/**
 * A setter for OpenGL info when it's initialized.
 */
KICOMMON_API void SetOpenGLInfo( const char* aRenderer, const char* aVendor, const char* aVersion );

/**
 * A setter for OpenGL backend info after the canvas is created.
 */
KICOMMON_API void SetOpenGLBackendInfo( wxString aBackend );

/**
 * Get the address of the bug tracker: this repository's issues. It is the only place the address is written, so a
 * repository rename changes one line.
 *
 * @return the bug tracker address
 */
KICOMMON_API wxString GetBugTrackerUrl();

/**
 * Get the address that opens a new bug report with its description filled in.
 *
 * @param aEscapedBody is the report text, already percent-escaped
 * @return a new-issue address on this repository's GitHub issues form (issues/new?body=).
 */
KICOMMON_API wxString GetBugReportUrl( const wxString& aEscapedBody );

/**
 * Create a version info string for bug reports and the about dialog
 * @param aTitle is the application title to include at the top of the report
 * @param aBrief = true to condense information for the bug report URL
 * @param aHtml = true to use a minimal HTML format, false for plan text
 * @return the version info string
 */
KICOMMON_API wxString GetVersionInfoData( const wxString& aTitle, bool aHtml = false, bool aBrief = false );

#endif // KICAD_BUILD_VERSION_H
