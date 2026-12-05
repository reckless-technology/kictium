# Stage the bitmap folder for the image archive with the Kictium art laid over the project manager's icons and the
# splash. Run in script mode by resources/bitmaps_png/CMakeLists.txt:
#
#   cmake -DBITMAP_DIR=<resources/bitmaps_png/png> -DKICTIUM_PNG_DIR=<resources/kictium/png> -DSTAGE_DIR=<out> -P ...
#
# The KiCad files stay as they are in the source tree: only the staged copy, and so the archive, carries Kictium's
# renders under the names the program asks for. Each program's icon (icon_kicad, icon_eeschema and so on) in every
# theme and size becomes that program's Kictium icon of the same pixel size (the last number in the file name), and
# every splash becomes the Kictium splash.

file( REMOVE_RECURSE "${STAGE_DIR}" )
file( COPY "${BITMAP_DIR}/" DESTINATION "${STAGE_DIR}" )

# The KiCad bitmap name (without "icon_") of every program with an icon, and the Kictium icon that replaces it. The
# project manager's nightly icon gets the same Kictium icon, since Kictium has no nightly look.
set( _programs kicad kicad_nightly eeschema libedit pcbnew modedit gerbview pcbcalculator pagelayout_editor cvpcb 3d pcm )

foreach( _program ${_programs} )
    if( _program STREQUAL "kicad_nightly" )
        set( _kictium_program kicad )
    elseif( _program STREQUAL "eeschema" )
        set( _kictium_program sch )
    elseif( _program STREQUAL "pcbnew" )
        set( _kictium_program pcb )
    elseif( _program STREQUAL "gerbview" )
        set( _kictium_program gbr )
    elseif( _program STREQUAL "pcbcalculator" )
        set( _kictium_program calc )
    elseif( _program STREQUAL "pagelayout_editor" )
        set( _kictium_program dws )
    elseif( _program STREQUAL "cvpcb" )
        set( _kictium_program fp )
    else()
        set( _kictium_program ${_program} )
    endif()

    file( GLOB _icon_files RELATIVE "${BITMAP_DIR}" "${BITMAP_DIR}/icon_${_program}*.png" )

    foreach( _icon_file ${_icon_files} )
        if( _icon_file MATCHES "^icon_${_program}(_16|_24|_32)?(_dark|_reckless)?(_[0-9]+)?\\.png$" )

            if( NOT _icon_file MATCHES "_([0-9]+)\\.png$" )
                message( FATAL_ERROR "${_icon_file} has no pixel size in its name" )
            endif()

            set( _size ${CMAKE_MATCH_1} )
            set( _kictium_file "${KICTIUM_PNG_DIR}/kictium-${_kictium_program}-${_size}.png" )

            if( NOT EXISTS "${_kictium_file}" )
                message( FATAL_ERROR "No Kictium icon of ${_size} px for ${_icon_file}" )
            endif()

            file( COPY_FILE "${_kictium_file}" "${STAGE_DIR}/${_icon_file}" )
        endif()
    endforeach()
endforeach()

foreach( _splash splash.png splash_dark.png splash_reckless.png )
    file( COPY_FILE "${KICTIUM_PNG_DIR}/kictium-splash.png" "${STAGE_DIR}/${_splash}" )
endforeach()
