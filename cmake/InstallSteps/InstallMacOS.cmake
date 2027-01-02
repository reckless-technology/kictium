# The install scripts set no policy version; IN_LIST below needs CMP0057
cmake_policy( PUSH )
cmake_policy( SET CMP0057 NEW )

# Copies a dependency once under its real filename and preserves the requested
# basename as a bundle-local alias.
function( install_runtime_file file dest )
    file( REAL_PATH "${file}" _real_file )
    get_filename_component( _real_name "${_real_file}" NAME )
    get_filename_component( _file_name "${file}" NAME )
    file( MAKE_DIRECTORY "${dest}" )
    file( COPY_FILE "${_real_file}" "${dest}/${_real_name}" ONLY_IF_DIFFERENT )
    file( CHMOD "${dest}/${_real_name}"
          PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE )

    if( NOT _file_name STREQUAL _real_name )
        file( REMOVE "${dest}/${_file_name}" )
        file( CREATE_LINK "${_real_name}" "${dest}/${_file_name}" SYMBOLIC )
    endif()
endfunction()

# Copies the runtime dependencies for a given target into the bundle

function( install_runtime_deps exe libs dest )
    # set(CMAKE_MESSAGE_LOG_LEVEL DEBUG)
    message( DEBUG "install_runtime_deps ${exe}\n  libs: ${libs}\n  dest: ${dest}" )

    file( GET_RUNTIME_DEPENDENCIES
        LIBRARIES ${libs}
        EXECUTABLES ${exe}
        RESOLVED_DEPENDENCIES_VAR _r_deps
        UNRESOLVED_DEPENDENCIES_VAR _u_deps
        POST_EXCLUDE_FILES Python
    )

    if( "${dest}" STREQUAL "" )
        set( dest "${OSX_BUNDLE_INSTALL_LIB_DIR}" )
        message( DEBUG ".... Updated dest to ${dest}" )
    endif()

    foreach( _file ${_r_deps} )
        message( DEBUG ".... install dep ${_file}" )
        install_runtime_file( "${_file}" "${dest}" )
    endforeach()

    # A library named relative to @rpath is found here only when the file that names it says where to look, as the
    # programs and kiface modules do not for libraries outside the bundle.  Homebrew's name themselves by a full path;
    # vcpkg's do not (#1203).  Those are looked for in KICAD_RUNTIME_LIBRARY_DIRS, each with what it needs in turn.
    foreach( _name ${_u_deps} )
        if( NOT _name MATCHES "^@rpath/(.+)$" )
            continue()
        endif()

        set( _relative "${CMAKE_MATCH_1}" )

        foreach( _directory ${KICAD_RUNTIME_LIBRARY_DIRS} )
            if( EXISTS "${_directory}/${_relative}" )
                get_property( _seen GLOBAL PROPERTY KICAD_RUNTIME_SEEN )

                if( NOT "${_directory}/${_relative}" IN_LIST _seen )
                    set_property( GLOBAL APPEND PROPERTY KICAD_RUNTIME_SEEN "${_directory}/${_relative}" )
                    install_runtime_file( "${_directory}/${_relative}" "${dest}" )
                    install_runtime_deps( "" "${_directory}/${_relative}" "${dest}" )
                endif()

                break()
            endif()
        endforeach()
    endforeach()
endfunction()

cmake_policy( POP )
