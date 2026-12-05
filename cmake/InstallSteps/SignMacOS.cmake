
function( sign_kicad_bundle target signing_id use_secure_timestamp use_hardened_runtime entitlements_file use_sentry
          native_model_preview_enabled preview_entitlements thumbnail_entitlements )

    # If the signing ID wasn't passed in, use - which means adhoc signing
    if ( NOT signing_id )
        set( signing_id "-")
    endif()

    MESSAGE( STATUS "Signing ${target} with ${signing_id}, hardened runtime: ${use_hardened_runtime}, secure timestamp: ${use_secure_timestamp}, entitlements file: ${entitlements_file}, sentry: ${use_sentry}" )

    # --deep doesn't really work and is officially deprecated as of macos 13
    # https://developer.apple.com/library/archive/technotes/tn2206/_index.html#//apple_ref/doc/uid/DTS40007919-CH1-TNTAG201

    # collect a list of things to sign, in order
    # The editors are bundles of their own inside the main one, each signed after the program inside it. They are found
    # by looking, because their names are the product's: kicad's (eeschema.app) or Kictium's (kictium-sch.app).
    set( sign_list )
    file( GLOB application_bundles "${target}/Contents/Applications/*.app" )

    foreach( application_bundle ${application_bundles} )
        get_filename_component( application_name "${application_bundle}" NAME_WLE )
        list( APPEND sign_list "${application_bundle}/Contents/MacOS/${application_name}" "${application_bundle}" )
    endforeach()

    # add all the dylibs from contents/frameworks
    file( GLOB framework_dylibs "${target}/Contents/Frameworks/*.dylib" )

    # Add ordinary plug-ins. App extensions are signed separately as bundles.
    file( GLOB_RECURSE plugins "${target}/Contents/PlugIns/*" )
    list( FILTER plugins EXCLUDE REGEX "\\.appex(/|$)" )

    file( GLOB_RECURSE translations "${target}/Contents/SharedSupport/internat/*.mo" )

    # add all the files in Contents/MacOS/
    # But we've gotta sign kicad-cli before signing kicad, at least on x86_64
    # (the command-line program is the one whose name ends in -cli: kicad-cli or kictium-cli)
    file( GLOB main_programs "${target}/Contents/MacOS/*" )
    set( kicad_bins )
    set( kicad_manager_bins )

    foreach( main_program ${main_programs} )
        if( main_program MATCHES "-cli$" )
            list( APPEND kicad_bins "${main_program}" )
        elseif( NOT main_program MATCHES "crashpad_handler" )
            list( APPEND kicad_manager_bins "${main_program}" )
        endif()
    endforeach()

    list( APPEND kicad_bins ${kicad_manager_bins} )

    if( use_sentry )
        set( sign_list ${sign_list} "${target}/Contents/MacOS/crashpad_handler" )
    endif()

    set( sign_list ${sign_list} ${plugins} ${translations} ${kicad_bins} )

    # add kicad.app!
    set( sign_list ${sign_list} "${target}" )

    # build the command used for signing
    set( command codesign --force --sign "${signing_id}" )

    if( use_secure_timestamp )
        set( command ${command} --timestamp )
    endif( )

    if( use_hardened_runtime )
        if ( signing_id STREQUAL "-" )
            message( FATAL_ERROR "Hardened runtime requires a (non-ad-hoc) signing identity." )
        endif( )

        set( command ${command} --options runtime )
    endif( )

    file( GLOB nested_frameworks "${target}/Contents/Frameworks/*.framework" )

    foreach( item ${framework_dylibs} )
        execute_process( COMMAND ${command} "${item}" RESULT_VARIABLE codesign_result )

        if( NOT codesign_result EQUAL 0 )
            message( FATAL_ERROR "macOS bundled library signing failed for ${item}" )
        endif()
    endforeach()

    foreach( framework ${nested_frameworks} )
        get_filename_component( framework_name "${framework}" NAME_WE )
        file( GLOB framework_executables "${framework}/Versions/*/${framework_name}" )

        set( canonical_framework_executables )

        foreach( item ${framework_executables} )
            file( REAL_PATH "${item}" canonical_item )
            list( APPEND canonical_framework_executables "${canonical_item}" )
        endforeach()

        list( REMOVE_DUPLICATES canonical_framework_executables )

        foreach( item ${canonical_framework_executables} )
            execute_process( COMMAND ${command} "${item}" RESULT_VARIABLE codesign_result )

            if( NOT codesign_result EQUAL 0 )
                message( FATAL_ERROR "macOS nested framework signing failed for ${item}" )
            endif()
        endforeach()
    endforeach()

    foreach( item ${nested_frameworks} )
        execute_process( COMMAND ${command} "${item}" RESULT_VARIABLE codesign_result )

        if( NOT codesign_result EQUAL 0 )
            message( FATAL_ERROR "macOS nested framework signing failed for ${item}" )
        endif()
    endforeach()

    # The extensions are named for the product (KiCadModelPreview.appex, KictiumModelPreview.appex)
    set( preview_extension "${target}/Contents/PlugIns/ModelPreview.appex" )
    set( thumbnail_extension "${target}/Contents/PlugIns/ModelThumbnail.appex" )
    file( GLOB found_extensions "${target}/Contents/PlugIns/*ModelPreview.appex" )

    if( found_extensions )
        list( GET found_extensions 0 preview_extension )
    endif()

    file( GLOB found_extensions "${target}/Contents/PlugIns/*ModelThumbnail.appex" )

    if( found_extensions )
        list( GET found_extensions 0 thumbnail_extension )
    endif()

    foreach( extension "${preview_extension}" "${thumbnail_extension}" )
        if( "${extension}" STREQUAL "${preview_extension}" )
            set( extension_entitlements "${preview_entitlements}" )
        else()
            set( extension_entitlements "${thumbnail_entitlements}" )
        endif()

        if( native_model_preview_enabled AND NOT EXISTS "${extension}" )
            message( FATAL_ERROR "Required macOS app extension is missing: ${extension}" )
        endif()

        if( native_model_preview_enabled )
            if( NOT extension_entitlements OR NOT EXISTS "${extension_entitlements}" )
                message( FATAL_ERROR "Required macOS app extension entitlements are missing: ${extension_entitlements}" )
            endif()

            set( extension_command ${command} )
            list( APPEND extension_command --entitlements "${extension_entitlements}" )

            execute_process( COMMAND ${extension_command} "${extension}" RESULT_VARIABLE codesign_result )

            if( NOT codesign_result EQUAL 0 )
                message( FATAL_ERROR "macOS app extension signing failed for ${extension}" )
            endif()
        endif()
    endforeach()

    if( entitlements_file )
        set( command ${command} --entitlements "${entitlements_file}" )
    endif( )

    foreach( item ${sign_list} )
        set( cmd ${command} "${item}" )

        # MESSAGE( STATUS "Running ${cmd}")
        execute_process( COMMAND ${cmd}
                RESULT_VARIABLE codesign_result)

        if( NOT codesign_result EQUAL 0 )
            message( FATAL_ERROR "macOS signing failed; ${cmd} returned ${codesign_result}" )
        endif( )
    endforeach( )
endfunction()


function( verify_signing target )
    set( cmd codesign --verify --deep --strict --verbose=3 "${target}" )

    execute_process( COMMAND ${cmd} RESULT_VARIABLE verify_result )
    if( NOT verify_result EQUAL 0 )
        message( FATAL_ERROR "macOS signing verification failed; ran ${cmd}" )
    endif( )
endfunction( )
