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

# The notices every Kictium package carries (docs/reckless/kictium-release.md, section 6; GPLv3 sections 4 to 6):
#
#   SOURCE-OFFER.txt         where to get the Corresponding Source (GPLv3 section 6(d)), from SOURCE-OFFER.txt.in
#   THIRD-PARTY-LICENSES.txt generated here, at configure time, from what the configure found, never hand-kept
#   LIBRARIES-NOTICE.txt     the CC-BY-SA 4.0 credit and exception for KiCad's stock libraries
#   NOTICE, LICENSE*         the tree's own, verbatim
#
# Where they go: Linux and Windows install them in ${KICAD_DOCS} (share/doc/kictium on Linux), the library notice also
# beside the stock libraries; macOS puts them in the application's Resources and on the disk image's root.  The
# installer's license page (Windows) and the disk image (macOS) are made by packaging that this tree does not hold, so
# this file hands them one finished text, KICTIUM_INSTALLER_LICENSE_FILE, and sets CPACK_RESOURCE_FILE_LICENSE to it.
#
# Input (set by the top-level CMakeLists.txt after every find_package): KICTIUM_VERSION.
# Output: the files under ${CMAKE_BINARY_DIR}/kictium-notices, their install rules, KICTIUM_NOTICES_DIRECTORY and
#         KICTIUM_INSTALLER_LICENSE_FILE.

set( KICTIUM_SOURCE_URL "https://github.com/reckless-technology/kictium" )
set( KICTIUM_NOTICES_DIRECTORY ${CMAKE_BINARY_DIR}/kictium-notices )

set( SRC_PATH ${PROJECT_SOURCE_DIR} )
include( ${KICAD_CMAKE_MODULE_PATH}/KictiumSourceReference.cmake )

configure_file( ${PROJECT_SOURCE_DIR}/resources/reckless/SOURCE-OFFER.txt.in
                ${KICTIUM_NOTICES_DIRECTORY}/SOURCE-OFFER.txt @ONLY )
configure_file( ${PROJECT_SOURCE_DIR}/resources/reckless/LIBRARIES-NOTICE.txt
                ${KICTIUM_NOTICES_DIRECTORY}/LIBRARIES-NOTICE.txt COPYONLY )

# -- the third-party list ------------------------------------------------------------------------------------------

set( _kictium_report "" )

# One component: its name, the version this build found (empty when the build does not report one), its license, and
# where the license text is.  The text is a file of this tree's top level when it is one of those (every package
# installs them), and otherwise the package that provides the library.
function( kictium_report_component aName aVersion aLicense aTextFile )
    if( NOT "${aVersion}" STREQUAL "" )
        set( version " ${aVersion}" )
    else()
        set( version "" )
    endif()

    if( NOT "${aTextFile}" STREQUAL "" )
        set( text "${aTextFile}, installed beside this list" )
    elseif( WIN32 AND KICTIUM_VCPKG_SHARE_DIRECTORY )
        set( text "the port's copyright file under vcpkg/, installed beside this list" )
    elseif( APPLE )
        set( text "the library's own license file, in the package it comes from (Homebrew or vcpkg)" )
    else()
        set( text "the copyright file of the package that provides it (/usr/share/doc/<package>/copyright on Debian)" )
    endif()

    set( _kictium_report "${_kictium_report}${aName}${version}\n    License: ${aLicense}\n    License text: ${text}\n\n"
        PARENT_SCOPE )
endfunction()

function( kictium_first_defined aResultName )
    foreach( name ${ARGN} )
        if( DEFINED ${name} AND NOT "${${name}}" STREQUAL "" )
            set( ${aResultName} "${${name}}" PARENT_SCOPE )
            return()
        endif()
    endforeach()

    set( ${aResultName} "" PARENT_SCOPE )
endfunction()

kictium_first_defined( _wx_version wxWidgets_VERSION_STRING wxWidgets_VERSION wxWidgets_REQ_VERSION )
kictium_first_defined( _boost_version Boost_VERSION_STRING Boost_VERSION )
kictium_first_defined( _occ_version OCC_VERSION_STRING OCC_VERSION OCE_VERSION )
kictium_first_defined( _python_version PYTHON_VERSION_STRING PYTHONINTERP_VERSION_STRING PYTHON_VERSION )
kictium_first_defined( _ngspice_version NGSPICE_BUILD_VERSION )
kictium_first_defined( _libgit2_version LIBGIT2_VERSION libgit2_VERSION )
kictium_first_defined( _curl_version CURL_VERSION_STRING CURL_VERSION )
kictium_first_defined( _protobuf_version Protobuf_VERSION PROTOBUF_VERSION )
kictium_first_defined( _nng_version nng_VERSION NNG_VERSION )
kictium_first_defined( _cairo_version CAIRO_VERSION )
kictium_first_defined( _pixman_version PIXMAN_VERSION )
kictium_first_defined( _freetype_version FREETYPE_VERSION_STRING )
kictium_first_defined( _harfbuzz_version HarfBuzz_VERSION )
kictium_first_defined( _sqlite_version SQLite3_VERSION )
kictium_first_defined( _zlib_version ZLIB_VERSION_STRING ZLIB_VERSION )
kictium_first_defined( _zstd_version ZSTD_VERSION )
kictium_first_defined( _glm_version GLM_VERSION )

kictium_report_component( "wxWidgets" "${_wx_version}"
    "wxWindows Library Licence 3.1 (LGPL-2 or later with an exception)" "" )
kictium_report_component( "OpenCascade Technology" "${_occ_version}" "LGPL-2.1 with the OCCT exception" "" )
kictium_report_component( "Boost" "${_boost_version}" "Boost Software License 1.0" "LICENSE.BOOSTv1_0" )
kictium_report_component( "Python" "${_python_version}" "Python Software Foundation License 2.0" "" )
kictium_report_component( "ngspice" "${_ngspice_version}"
    "BSD-3-Clause (the library, with parts under other free licenses)" "" )
kictium_report_component( "nng" "${_nng_version}" "MIT" "LICENSE.MIT" )
kictium_report_component( "libgit2" "${_libgit2_version}" "GPL-2.0 with the linking exception" "" )
kictium_report_component( "libcurl" "${_curl_version}" "curl license (MIT-style)" "" )
kictium_report_component( "Protocol Buffers" "${_protobuf_version}" "BSD-3-Clause" "LICENSE.3-CLAUSE-BSD" )
kictium_report_component( "Cairo" "${_cairo_version}" "LGPL-2.1 or MPL-1.1" "" )
kictium_report_component( "Pixman" "${_pixman_version}" "MIT" "LICENSE.MIT" )
kictium_report_component( "FreeType" "${_freetype_version}" "FreeType License or GPL-2.0" "" )
kictium_report_component( "HarfBuzz" "${_harfbuzz_version}" "MIT (the Old MIT license)" "LICENSE.MIT" )
kictium_report_component( "Fontconfig" "" "MIT-style" "" )
kictium_report_component( "SQLite" "${_sqlite_version}" "public domain" "" )
kictium_report_component( "zlib" "${_zlib_version}" "zlib license" "" )
kictium_report_component( "Zstandard" "${_zstd_version}" "BSD-3-Clause or GPL-2.0" "" )
kictium_report_component( "GLM" "${_glm_version}" "MIT (Happy Bunny or MIT)" "LICENSE.MIT" )

# vcpkg (Windows): every port the build installed has its license text in share/<port>/copyright.
set( KICTIUM_VCPKG_SHARE_DIRECTORY "" )

if( WIN32 )
    foreach( _prefix ${VCPKG_INSTALLED_DIR} ${CMAKE_PREFIX_PATH} )
        foreach( _triplet ${VCPKG_TARGET_TRIPLET} "" )
            if( IS_DIRECTORY "${_prefix}/${_triplet}/share" )
                set( KICTIUM_VCPKG_SHARE_DIRECTORY "${_prefix}/${_triplet}/share" )
                break()
            endif()
        endforeach()

        if( KICTIUM_VCPKG_SHARE_DIRECTORY )
            break()
        endif()
    endforeach()
endif()

set( _kictium_vcpkg_report "" )
set( _kictium_vcpkg_files "" )

if( KICTIUM_VCPKG_SHARE_DIRECTORY )
    file( GLOB _kictium_copyright_files "${KICTIUM_VCPKG_SHARE_DIRECTORY}/*/copyright" )
    list( SORT _kictium_copyright_files )

    foreach( _file ${_kictium_copyright_files} )
        get_filename_component( _port_directory ${_file} DIRECTORY )
        get_filename_component( _port ${_port_directory} NAME )
        set( _kictium_vcpkg_report "${_kictium_vcpkg_report}${_port}\n    License text: vcpkg/${_port}/copyright\n\n" )
        list( APPEND _kictium_vcpkg_files ${_file} )
    endforeach()
endif()

# The licenses of the code in thirdparty/, found from the files themselves.
file( GLOB_RECURSE _kictium_thirdparty_files RELATIVE ${PROJECT_SOURCE_DIR}
      ${PROJECT_SOURCE_DIR}/thirdparty/*LICENSE* ${PROJECT_SOURCE_DIR}/thirdparty/*COPYING*
      ${PROJECT_SOURCE_DIR}/thirdparty/*COPYRIGHT* )
list( SORT _kictium_thirdparty_files )
list( FILTER _kictium_thirdparty_files EXCLUDE REGEX "\\.(cmake|txt\\.in|c|h|cpp|py)$" )

# sentry-native, and the licenses nested in it, are compiled only with KICAD_USE_SENTRY.
if( NOT KICAD_USE_SENTRY )
    list( FILTER _kictium_thirdparty_files EXCLUDE REGEX "^thirdparty/sentry-native/" )
endif()

# A license is known by its title line, or for the short permissive licenses by their grant, tested most specific
# first.  A phrase from the body of a license is never enough: the GPLv2 text recommends "the GNU Lesser General Public
# License", and the MPL 2.0 text names the GPL and "version 3", so neither may be read as the license it mentions.
# The text is read with its white space folded to single spaces; titles are matched in capitals, as the license texts
# print them, so a mention in a sentence does not match.
function( kictium_license_name aFile aResultName )
    file( READ ${aFile} text LIMIT 6000 )
    string( REGEX REPLACE "[ \t\r\n]+" " " text "${text}" )
    string( TOLOWER "${text}" lower )
    set( name "see the file" )

    # The GNU licenses, from the title at the head of the text: "GNU LESSER GENERAL PUBLIC LICENSE Version 2.1".
    string( REGEX MATCH "^ ?GNU (LESSER |LIBRARY |AFFERO )?GENERAL PUBLIC LICENSE Version ([0-9.]+)" gnu "${text}" )

    if( gnu )
        set( version "${CMAKE_MATCH_2}" )

        if( CMAKE_MATCH_1 STREQUAL "AFFERO " )
            set( name "AGPL-${version}" )
        elseif( CMAKE_MATCH_1 )
            set( name "LGPL-${version}" )
        else()
            set( name "GPL-${version}" )
        endif()

        if( NOT name MATCHES "\\." )
            set( name "${name}.0" )
        endif()
    elseif( text MATCHES "^ ?Mozilla Public License Version 2\\.0" )
        set( name "MPL-2.0" )
    elseif( text MATCHES "SIL OPEN FONT LICENSE Version 1\\.1"
            OR text MATCHES "licensed under the SIL Open Font License, Version 1\\.1" )
        set( name "OFL-1.1" )
    elseif( text MATCHES "^ ?APPLE PUBLIC SOURCE LICENSE Version 2\\.0" )
        set( name "APSL-2.0" )
    elseif( text MATCHES "The \"Clarified Artistic License\"" )
        set( name "Clarified Artistic License" )
    elseif( text MATCHES "Apache License v2\\.0 with LLVM Exceptions" )
        set( name "Apache-2.0 WITH LLVM-exception" )
    elseif( text MATCHES "^ ?Apache License,? Version 2\\.0"
            OR text MATCHES "Apache License Version 2\\.0, January 2004" )
        set( name "Apache-2.0" )
    elseif( lower MATCHES "^ ?boost software license - version 1\\.0"
            OR lower MATCHES "boost software license, version 1\\.0" )
        set( name "BSL-1.0" )
    elseif( text MATCHES "CC0 1\\.0 Universal" )
        set( name "CC0-1.0" )
    elseif( text MATCHES "^ ?% Fonts contributed by: % URW\\+\\+" )
        set( name "GPL, as the URW++ fonts' notice in the file states" )
    elseif( text MATCHES "^ ?Eigen is primarily MPL2 licensed" )
        set( name "MPL-2.0, with the parts under the BSD and LGPL licenses that the file names" )
    elseif( text MATCHES "^ ?Minpack Copyright Notice" )
        set( name "Minpack license (BSD-style)" )
    elseif( text MATCHES "^ ?COPYRIGHT AND PERMISSION NOTICE Copyright \\(c\\) [0-9 -]+, Daniel Stenberg" )
        set( name "curl license (MIT-style)" )
    elseif( text MATCHES "are hereby placed in the public domain" )
        set( name "public domain" )
    elseif( text MATCHES "^ ?COPYRIGHT AND PERMISSION NOTICE \\(ICU" )
        set( name "ICU license (Unicode, MIT-style)" )
    else()
        # The short permissive licenses, by their grants.  A file that holds several texts one after another is named
        # by the first, and says that others follow.
        set( grants
            "ISC|permission to use, copy, modify, and/or distribute this software for any purpose with or without fee"
            "ISC|permission to use, copy, modify, and distribute this software for any purpose with or without fee"
            "MIT|permission is hereby granted, free of charge"
            "Zlib|permission is granted to anyone to use this software for any purpose, including commercial"
            "BSD|redistribution and use in source and binary forms" )
        set( first_position -1 )
        set( found_count 0 )

        foreach( grant ${grants} )
            string( FIND "${grant}" "|" bar )
            string( SUBSTRING "${grant}" 0 ${bar} grant_name )
            math( EXPR bar "${bar} + 1" )
            string( SUBSTRING "${grant}" ${bar} -1 grant_text )
            string( FIND "${lower}" "${grant_text}" position )

            if( position GREATER -1 )
                math( EXPR found_count "${found_count} + 1" )

                if( first_position EQUAL -1 OR position LESS first_position )
                    set( first_position ${position} )
                    set( name "${grant_name}" )
                endif()
            endif()
        endforeach()

        if( name STREQUAL "BSD" )
            if( lower MATCHES "neither the name" OR lower MATCHES "endorse or promote" )
                set( name "BSD-3-Clause" )
            else()
                set( name "BSD-2-Clause" )
            endif()
        endif()

        if( found_count GREATER 1 )
            set( name "${name}, followed by other licenses the file names" )
        endif()
    endif()

    set( ${aResultName} "${name}" PARENT_SCOPE )
endfunction()

set( _kictium_thirdparty_report "" )
set( _kictium_thirdparty_count 0 )

foreach( _relative ${_kictium_thirdparty_files} )
    kictium_license_name( ${PROJECT_SOURCE_DIR}/${_relative} _license_name )
    get_filename_component( _directory ${_relative} DIRECTORY )
    get_filename_component( _file_name ${_relative} NAME )
    string( REGEX REPLACE "^thirdparty/" "" _component ${_directory} )
    string( REGEX REPLACE "^thirdparty/" "" _installed "${_relative}" )
    string( APPEND _kictium_thirdparty_report "${_component}\n    License: ${_license_name}\n"
            "    License text: third-party/${_installed}, installed beside this list\n\n" )
    math( EXPR _kictium_thirdparty_count "${_kictium_thirdparty_count} + 1" )
endforeach()

# Code whose license is stated only in its own source files, so that no license file is found for it above: vendored
# code without a license file, and the parts of the tree's own files that are derived from code under another license.
# Each is named with its copyright line, its license and where the text of the license is.
set( _kictium_source_report "" )

function( kictium_report_source_notice aName aCopyright aLicense aText )
    string( APPEND _kictium_source_report "${aName}\n    Copyright: ${aCopyright}\n    License: ${aLicense}\n"
            "    License text: ${aText}\n\n" )
    set( _kictium_source_report "${_kictium_source_report}" PARENT_SCOPE )
endfunction()

kictium_report_source_notice( "3dxware_sdk (thirdparty/3dxware_sdk, part of the 3Dconnexion 3DxWare SDK)"
    "Copyright (c) 2013-2021 3Dconnexion" "GPL-3.0 or later, as its file headers state"
    "LICENSE.GPLv3, installed beside this list" )
kictium_report_source_notice( "glad (thirdparty/glad, the OpenGL loader generated by glad 2.0.8)"
    "none stated; generated code" "(WTFPL OR CC0-1.0) AND Apache-2.0, as its SPDX tags state"
    "LICENSE.CC0 and LICENSE.APACHE-2.0, installed beside this list" )
kictium_report_source_notice( "glad: EGL platform header (thirdparty/glad/include/EGL/eglplatform.h)"
    "Copyright 2007-2020 The Khronos Group Inc." "Apache-2.0" "LICENSE.APACHE-2.0, installed beside this list" )
kictium_report_source_notice( "glad: Khronos platform header (thirdparty/glad/include/KHR/khrplatform.h)"
    "Copyright (c) 2008-2018 The Khronos Group Inc."
    "the Khronos license (MIT-style: the terms of LICENSE.MIT, granted for \"the Materials\")"
    "LICENSE.MIT, installed beside this list" )
kictium_report_source_notice( "lemon (thirdparty/lemon, the parser generator and its parser template)"
    "none: D. Richard Hipp released it into the public domain" "public domain"
    "none needed; thirdparty/lemon/README.md says so" )
kictium_report_source_notice( "Sundown (thirdparty/markdown2html/md_parser, the Markdown parser)"
    "Copyright (c) 2008, 2009 Natacha Porté; Copyright (c) 2011 Vicent Martí" "ISC, as its file headers state"
    "LICENSE.ISC, installed beside this list" )
kictium_report_source_notice( "planegcs (thirdparty/planegcs, FreeCAD's 2D constraint solver)"
    "Copyright (c) 2011 Konstantinos Poulios; Copyright (c) 2014 Victor Titov (DeepSOIC)"
    "LGPL-2.0 or later, as the text of its file headers states (their SPDX tags say LGPL-2.1-or-later)"
    "the LGPL 2.1 text, third-party/libwmf/COPYING, installed beside this list" )
kictium_report_source_notice( "AltiumSharp, in portions of the Altium writers (sch/sch_io/altium, pcb/pcb_io/altium)"
    "Copyright (c) 2019-2026 Original Circuit Limited"
    "MIT, as the files' headers state" "LICENSE.MIT, installed beside this list" )
kictium_report_source_notice( "Bruce Dawson's floating-point comparison, in libs/kimath/include/math/util.h"
    "(C) Bruce Dawson" "Apache-2.0" "LICENSE.APACHE-2.0, installed beside this list" )
kictium_report_source_notice( "earcut, in libs/kimath/include/geometry/polygon_triangulation.h"
    "Copyright (c) 2016, Mapbox" "ISC" "LICENSE.ISC, installed beside this list" )
kictium_report_source_notice( "the IBIS parser and model, sch/sim/kibis/" "Copyright (C) 2022 Fabien Corona"
    "BSD-3-Clause" "LICENSE.3-CLAUSE-BSD, installed beside this list" )

# The bitmap font compiled into the OpenGL canvas (common/gal/opengl/gl_resources.cpp): an atlas of Monaspace Xenon in
# a build with the house fonts, of Ubuntu Mono otherwise.  Its license text is installed beside this list, below.
if( KICAD_HOUSE_FONTS )
    set( _kictium_gal_font_license common/gal/opengl/monaspace-xenon-ofl.txt )
    kictium_report_source_notice( "Monaspace Xenon, as the bitmap font of the OpenGL canvas (common/gal/opengl)"
        "Copyright (c) 2023, GitHub" "OFL-1.1"
        "third-party/gal-bitmap-font/monaspace-xenon-ofl.txt, installed beside this list" )
else()
    set( _kictium_gal_font_license common/gal/opengl/ubuntu-font-licence-1.0.txt )
    kictium_report_source_notice( "Ubuntu Mono, as the bitmap font of the OpenGL canvas (common/gal/opengl)"
        "none stated in the tree; Ubuntu Mono is a font of the Ubuntu font family" "Ubuntu Font Licence 1.0"
        "third-party/gal-bitmap-font/ubuntu-font-licence-1.0.txt, installed beside this list" )
endif()

# The house fonts (resources/CMakeLists.txt installs them with the program's data).  Their license texts are beside them
# and, from the install rules below, with the other license texts.
set( _kictium_font_report "" )
set( _kictium_house_font_licenses "" )

if( KICAD_HOUSE_FONTS )
    set( _kictium_house_font_licenses
         ${PROJECT_SOURCE_DIR}/resources/fonts/house/OFL-NotoSerif.txt
         ${PROJECT_SOURCE_DIR}/resources/fonts/house/OFL-MonaspaceXenon.txt )

    string( CONCAT _kictium_font_report
        "Fonts installed with this program\n"
        "---------------------------------\n\n"
        "Noto Serif (house font)\n"
        "    Copyright: Copyright 2022 The Noto Project Authors\n"
        "    License: OFL-1.1\n"
        "    License text: third-party/house-fonts/OFL-NotoSerif.txt, installed beside this list\n\n"
        "Monaspace Xenon (house font)\n"
        "    Copyright: Copyright (c) 2023, GitHub\n"
        "    License: OFL-1.1\n"
        "    License text: third-party/house-fonts/OFL-MonaspaceXenon.txt, installed beside this list\n\n" )
endif()

string( CONCAT _kictium_header
    "Kictium ${KICTIUM_VERSION}: third-party components and their licenses\n\n"
    "Kictium as a whole is under the GNU General Public License, version 3 only (LICENSE.GPLv3), and is a\n"
    "modified version of KiCad. This list is generated by the build from what it found, on ${CMAKE_SYSTEM_NAME}.\n"
    "Where a version is shown, it is the one this build found. The texts of the licenses of the top level of the\n"
    "source tree are installed beside this file as LICENSE*; LICENSE.README says which part is under which.\n\n"
    "Libraries this program is built with\n"
    "------------------------------------\n\n" )

string( CONCAT _kictium_bundled
    "Code of the source tree under thirdparty/, by its license files (${_kictium_thirdparty_count} files)\n"
    "--------------------------------------------------------------------------------\n\n"
    "These are compiled in where the feature they belong to is enabled in the build.\n\n" )

string( CONCAT _kictium_source_heading
    "Code of the source tree whose license is stated in its source files\n"
    "-------------------------------------------------------------------\n\n"
    "Vendored code with no license file of its own, and the parts of this program's own files that are derived from\n"
    "code under another license.\n\n" )

# The libraries found after this file is read (libs/kiplatform finds GTK, libsecret, Poppler and Wayland) or inside a
# subdirectory (libwmf and libemf2svg find libpng, libjpeg and iconv; api finds Abseil) are known here only from the
# cache, and only once the whole configure has run, so the list is written by a call deferred to its end.  Each is
# listed only where this configure found or uses it.
function( kictium_report_late_components )
    if( UNIX AND NOT APPLE )
        if( GTK3_FOUND )
            kictium_report_component( "GTK" "${GTK3_VERSION}" "LGPL-2.0 or later" "" )
        endif()

        if( secret_FOUND )
            kictium_report_component( "libsecret" "${secret_VERSION}" "LGPL-2.1 or later" "" )
        endif()

        if( Poppler_Glib_LIBRARY )
            kictium_report_component( "Poppler (poppler-glib)" "${PKG_Poppler_Glib_VERSION}" "GPL-2.0 or GPL-3.0" "" )
        endif()

        if( KICAD_WAYLAND AND WAYLAND_CLIENT_LIBRARIES )
            kictium_report_component( "Wayland (client library)" "${PKG_WAYLAND_wayland-client_VERSION}" "MIT" "" )
        endif()

        if( SPNAV_LIBRARY )
            kictium_report_component( "libspnav" "" "BSD-3-Clause" "" )
        endif()
    endif()

    if( PNG_LIBRARY_RELEASE OR PNG_LIBRARY )
        kictium_report_component( "libpng" "" "PNG Reference Library License (libpng)" "" )
    endif()

    if( JPEG_LIBRARY_RELEASE OR JPEG_LIBRARY )
        kictium_report_component( "libjpeg" ""
            "IJG License (libjpeg-turbo adds parts under BSD-3-Clause and zlib)" "" )
    endif()

    if( Iconv_IS_BUILT_IN AND UNIX AND NOT APPLE )
        kictium_report_component( "iconv, part of the C library" ""
            "the C library's (the GNU C Library: LGPL-2.1 or later)" "" )
    elseif( NOT Iconv_IS_BUILT_IN AND Iconv_LIBRARY )
        kictium_report_component( "libiconv" "" "LGPL-2.1 or later (the library)" "" )
    endif()

    if( absl_DIR )
        kictium_report_component( "Abseil" "" "Apache-2.0" "" )
    endif()

    # The Vulkan Memory Allocator is compiled into common/rhi only when the Vulkan headers are found there.
    if( RHI_HAS_VULKAN )
        kictium_report_source_notice( "Vulkan Memory Allocator (thirdparty/vma)"
            "Copyright (c) 2017-2024 Advanced Micro Devices, Inc." "MIT, as its header states"
            "LICENSE.MIT, installed beside this list" )
    endif()

    file( WRITE ${KICTIUM_NOTICES_DIRECTORY}/THIRD-PARTY-LICENSES.txt
          "${_kictium_header}${_kictium_report}" )

    if( _kictium_vcpkg_report )
        file( APPEND ${KICTIUM_NOTICES_DIRECTORY}/THIRD-PARTY-LICENSES.txt
              "Ports installed by vcpkg\n------------------------\n\n${_kictium_vcpkg_report}" )
    endif()

    file( APPEND ${KICTIUM_NOTICES_DIRECTORY}/THIRD-PARTY-LICENSES.txt
          "${_kictium_bundled}${_kictium_thirdparty_report}${_kictium_source_heading}${_kictium_source_report}"
          "${_kictium_font_report}" )
endfunction()

cmake_language( DEFER DIRECTORY ${PROJECT_SOURCE_DIR} CALL kictium_report_late_components )

# -- what each platform shows --------------------------------------------------------------------------------------

# The installer license page and the disk image's first screen: the offer, then NOTICE, in one text.
file( READ ${KICTIUM_NOTICES_DIRECTORY}/SOURCE-OFFER.txt _offer_text )
file( READ ${PROJECT_SOURCE_DIR}/NOTICE _notice_text )
file( WRITE ${KICTIUM_NOTICES_DIRECTORY}/INSTALLER-LICENSE.txt
      "${_offer_text}\n----------------------------------------------------------------------\n\n${_notice_text}" )
set( KICTIUM_INSTALLER_LICENSE_FILE ${KICTIUM_NOTICES_DIRECTORY}/INSTALLER-LICENSE.txt )
set( CPACK_RESOURCE_FILE_LICENSE ${KICTIUM_INSTALLER_LICENSE_FILE} )

file( GLOB _kictium_license_files ${PROJECT_SOURCE_DIR}/LICENSE* )
set( _kictium_notice_files
    ${KICTIUM_NOTICES_DIRECTORY}/SOURCE-OFFER.txt ${KICTIUM_NOTICES_DIRECTORY}/THIRD-PARTY-LICENSES.txt
    ${KICTIUM_NOTICES_DIRECTORY}/LIBRARIES-NOTICE.txt ${PROJECT_SOURCE_DIR}/NOTICE ${_kictium_license_files} )

if( APPLE )
    set( _kictium_notices_destination ${OSX_BUNDLE_INSTALL_DIR_DESTINATION}/Contents/Resources/notices )
    set( _kictium_notices_at_install ${OSX_BUNDLE_INSTALL_DIR_AT_INSTALL}/Contents/Resources/notices )
else()
    set( _kictium_notices_destination ${KICAD_DOCS_DESTINATION} )
endif()

install( FILES ${_kictium_notice_files} DESTINATION ${_kictium_notices_destination} COMPONENT resources )

foreach( _relative ${_kictium_thirdparty_files} )
    get_filename_component( _directory ${_relative} DIRECTORY )
    string( REGEX REPLACE "^thirdparty/?" "" _directory "${_directory}" )
    install( FILES ${PROJECT_SOURCE_DIR}/${_relative}
             DESTINATION ${_kictium_notices_destination}/third-party/${_directory} COMPONENT resources )
endforeach()

install( FILES ${PROJECT_SOURCE_DIR}/${_kictium_gal_font_license}
         DESTINATION ${_kictium_notices_destination}/third-party/gal-bitmap-font COMPONENT resources )

if( _kictium_house_font_licenses )
    install( FILES ${_kictium_house_font_licenses}
             DESTINATION ${_kictium_notices_destination}/third-party/house-fonts COMPONENT resources )
endif()

foreach( _file ${_kictium_vcpkg_files} )
    get_filename_component( _port_directory ${_file} DIRECTORY )
    get_filename_component( _port ${_port_directory} NAME )
    install( FILES ${_file} DESTINATION ${_kictium_notices_destination}/vcpkg/${_port} COMPONENT resources )
endforeach()

# The library notice goes where the stock libraries are installed, too.
if( DEFINED KICAD_LIBRARY_DATA )
    set( _kictium_library_destination ${KICAD_LIBRARY_DATA_DESTINATION} )
else()
    set( _kictium_library_destination ${KICAD_DATA_DESTINATION} )
endif()

install( FILES ${KICTIUM_NOTICES_DIRECTORY}/LIBRARIES-NOTICE.txt ${PROJECT_SOURCE_DIR}/LICENSE.CC-BY-SA-4.0
         DESTINATION ${_kictium_library_destination} COMPONENT resources )

if( APPLE )
    # The disk image's root holds the offer, so it is read before the application is opened.  Unverified on macOS.
    install( FILES ${KICTIUM_NOTICES_DIRECTORY}/SOURCE-OFFER.txt ${PROJECT_SOURCE_DIR}/NOTICE
             DESTINATION . COMPONENT resources )

    # The frameworks and libraries the bundle carries are known only once they are copied in, so their names are
    # appended to the list then, from the bundle itself.
    install( CODE "
        file( GLOB _bundled \"${OSX_BUNDLE_INSTALL_DIR_AT_INSTALL}/Contents/Frameworks/*.dylib\"
                            \"${OSX_BUNDLE_INSTALL_DIR_AT_INSTALL}/Contents/Frameworks/*.framework\" )
        set( _lines \"Libraries and frameworks bundled in this application\\n\\n\" )

        foreach( _item \${_bundled} )
            get_filename_component( _item_name \${_item} NAME )
            set( _lines \"\${_lines}\${_item_name}\\n\" )
        endforeach()

        file( APPEND \"${_kictium_notices_at_install}/THIRD-PARTY-LICENSES.txt\" \"\\n\${_lines}\" )
    " COMPONENT resources )
endif()

message( STATUS "Kictium notices: ${KICTIUM_NOTICES_DIRECTORY}, installed to ${_kictium_notices_destination}" )
