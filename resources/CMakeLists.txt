#################################################
# Generate platform metadata files
#################################################
if( APPLE )
    # The house accent color (KICAD_HOUSE_THEME) sets a variable the Info.plist templates use, so it comes first
    include( ${KICAD_CMAKE_MODULE_PATH}/KiCadMacAccentColor.cmake )

    #TODO Generate this at runtime as well
    include( ${KICAD_CMAKE_MODULE_PATH}/WritePlatformMetadata_macos.cmake )
elseif( UNIX )
    include( ${KICAD_CMAKE_MODULE_PATH}/KiCadAppNames.cmake )

    # Add the command to configure the linux metainfo file with the version information
    add_custom_command(
        OUTPUT ${PROJECT_BINARY_DIR}/resources/linux/metainfo/org.kicad.kicad.metainfo.xml.in
        COMMAND ${CMAKE_COMMAND}
            -DSRC_PATH=${PROJECT_SOURCE_DIR}
            -DBUILD_PATH=${PROJECT_BINARY_DIR}
            -DKICAD_CMAKE_MODULE_PATH=${PROJECT_SOURCE_DIR}/cmake
            -DKICAD_APP_NAME=${KICAD_APP_NAME}
            -DKICAD_PROVIDES_APP_ID=${KICAD_PROVIDES_APP_ID}
            -P ${KICAD_CMAKE_MODULE_PATH}/BuildSteps/WritePlatformMetadata_linux.cmake
        DEPENDS ${KICAD_CMAKE_MODULE_PATH}/BuildSteps/WritePlatformMetadata_linux.cmake
                ${PROJECT_SOURCE_DIR}/resources/linux/metainfo/com.recklesstechnology.kictium.metainfo.xml.in
        COMMENT "Configuring Linux metainfo"
        )

    # Read the metainfo from the binary directory because it has been configured by Cmake already
    # to have the version string in it
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/metainfo/org.kicad.kicad.metainfo.xml.in
                                ${PROJECT_BINARY_DIR}/resources/linux/metainfo/${KICAD_APP_NAME}.metainfo.xml
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    # House fixed-width font (Reckless build): "monospace" resolves to Monaspace Xenon in KiCad's own processes only. The
    # desktop entries start every program through env with FONTCONFIG_FILE pointing at a file from this prefix, so
    # nothing outside KiCad changes, and a build without the option is untouched. The proportional font is not set
    # here: on X11 GTK takes it from the desktop's XSETTINGS, which no environment variable or settings file
    # beats without touching other programs.
    if( KICAD_HOUSE_FONTS )
        configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/fonts/fonts.conf.in
                        ${PROJECT_BINARY_DIR}/resources/linux/fonts/fonts.conf
                        @ONLY )
        install( FILES ${PROJECT_BINARY_DIR}/resources/linux/fonts/fonts.conf
                 DESTINATION ${CMAKE_INSTALL_DATADIR}/${KICAD_INSTALL_NAME}/fonts
                 COMPONENT resources )
        set( KICAD_DESKTOP_EXEC_ENV
             "env FONTCONFIG_FILE=${CMAKE_INSTALL_FULL_DATADIR}/${KICAD_INSTALL_NAME}/fonts/fonts.conf " )
    else()
        set( KICAD_DESKTOP_EXEC_ENV "" )
    endif()

    # All the desktop files take two passes: First they are configured to replace the variables,
    # then they are translated from the binary directory
    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/launchers/org.kicad.eeschema.desktop.in
                    ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.eeschema.desktop.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.eeschema.desktop.in
                                ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.sch.desktop
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/launchers/org.kicad.gerbview.desktop.in
                    ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.gerbview.desktop.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.gerbview.desktop.in
                                ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.gbr.desktop
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/launchers/org.kicad.kicad.desktop.in
                    ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.kicad.desktop.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.kicad.desktop.in
                                ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_NAME}.desktop
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/launchers/org.kicad.pcbcalculator.desktop.in
                    ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.pcbcalculator.desktop.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.pcbcalculator.desktop.in
                                ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.calc.desktop
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/launchers/org.kicad.pcbnew.desktop.in
                    ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.pcbnew.desktop.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.pcbnew.desktop.in
                                ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.pcb.desktop
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    # Translate the MIME info. Both are configured first, to replace the icon prefix...
    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/mime/kicad-gerbers.xml.in
                    ${PROJECT_BINARY_DIR}/resources/linux/mime/kicad-gerbers.xml.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/mime/kicad-gerbers.xml.in
                                ${PROJECT_BINARY_DIR}/resources/linux/mime/${KICAD_MIME_FILE_PREFIX}-gerbers.xml
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/mime/kicad-kicad.xml.in
                    ${PROJECT_BINARY_DIR}/resources/linux/mime/kicad-kicad.xml.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/mime/kicad-kicad.xml.in
                                ${PROJECT_BINARY_DIR}/resources/linux/mime/${KICAD_MIME_FILE_PREFIX}-kicad.xml
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    # Installed under a name that sorts before freedesktop.org.xml: the file says why.
    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/mime/kictium-gerber-parents.xml
                    ${PROJECT_BINARY_DIR}/resources/linux/mime/${KICAD_APP_ID}-gerber-parents.xml
                    COPYONLY )

    add_custom_target( metadata ALL
                       DEPENDS ${PROJECT_BINARY_DIR}/resources/linux/metainfo/${KICAD_APP_NAME}.metainfo.xml
                               ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.sch.desktop
                               ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.gbr.desktop
                               ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_NAME}.desktop
                               ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.calc.desktop
                               ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.pcb.desktop
                               ${PROJECT_BINARY_DIR}/resources/linux/mime/${KICAD_MIME_FILE_PREFIX}-gerbers.xml
                               ${PROJECT_BINARY_DIR}/resources/linux/mime/${KICAD_MIME_FILE_PREFIX}-kicad.xml
                      )


    # Copy icons to binary dir, where they can be renamed for flatpak (or Kictium), if needed
    # Start from nothing: a configure that runs again must not rename the icons it renamed last time.
    file( REMOVE_RECURSE ${PROJECT_BINARY_DIR}/resources/linux/icons )
    file( COPY ${PROJECT_SOURCE_DIR}/resources/linux/icons/
          DESTINATION ${PROJECT_BINARY_DIR}/resources/linux/icons
          FILES_MATCHING
          PATTERN "*.png"
          PATTERN "*.svg"
          )

    # KiCad's program icons are named for KiCad's programs (eeschema, pcbnew ...). Kictium's own are installed below under
    # the programs' short names, so none of KiCad's is installed under its name.
    file( GLOB_RECURSE _KICTIUM_STOCK_APP_ICONS LIST_DIRECTORIES false
          ${PROJECT_BINARY_DIR}/resources/linux/icons/*.png
          ${PROJECT_BINARY_DIR}/resources/linux/icons/*.svg )
    foreach( _KICTIUM_STOCK_ICON ${_KICTIUM_STOCK_APP_ICONS} )
        get_filename_component( _KICTIUM_STOCK_ICON_NAME ${_KICTIUM_STOCK_ICON} NAME_WE )

        if( _KICTIUM_STOCK_ICON MATCHES "/apps/" AND _KICTIUM_STOCK_ICON_NAME MATCHES "^(eeschema|pcbnew|gerbview|pcbcalculator)$" )
            file( REMOVE ${_KICTIUM_STOCK_ICON} )
        endif()
    endforeach()

    # Kictium's file-type icons replace KiCad's MIME icons outright, at every size KiCad had: the theme then finds
    # nothing of KiCad's to fall back to at the sizes Kictium does not draw (24 and 64 px scale from 32 and 48).
    # The names are the generic-icon names the MIME packages declare (resources/linux/mime/).
    file( GLOB _KICTIUM_STOCK_MIME_ICON_DIRECTORIES
          LIST_DIRECTORIES true
          ${PROJECT_BINARY_DIR}/resources/linux/icons/hicolor/*/mimetypes )
    file( REMOVE_RECURSE ${_KICTIUM_STOCK_MIME_ICON_DIRECTORIES} )

    # file type id | MIME icon name
    set( _KICTIUM_FILE_ICONS
         "project|application-x-kicad-project"
         "schematic|application-x-kicad-schematic"
         "pcb|application-x-kicad-pcb"
         "symbol|application-x-kicad-symbol"
         "footprint|application-x-kicad-footprint"
         "drawing-sheet|application-x-kicad-worksheet"
         "design-rules|application-x-kicad-design-rules"
         "project-settings|application-x-kicad-project-settings"
         "gerber|application-x-gerber"
         "gerber-job|application-x-gerber-job"
         "drill|application-x-excellon" )
    foreach( _KICTIUM_FILE_ICON ${_KICTIUM_FILE_ICONS} )
        string( REPLACE "|" ";" _KICTIUM_FILE_ICON ${_KICTIUM_FILE_ICON} )
        list( GET _KICTIUM_FILE_ICON 0 _KICTIUM_FILE_TYPE )
        list( GET _KICTIUM_FILE_ICON 1 _KICTIUM_MIME_ICON )

        foreach( _KICTIUM_SIZE 16 32 48 128 )
            configure_file( ${PROJECT_SOURCE_DIR}/resources/kictium/files/png/kictium-file-${_KICTIUM_FILE_TYPE}-${_KICTIUM_SIZE}.png
                            ${PROJECT_BINARY_DIR}/resources/linux/icons/hicolor/${_KICTIUM_SIZE}x${_KICTIUM_SIZE}/mimetypes/${_KICTIUM_MIME_ICON}.png
                            COPYONLY )
        endforeach()

        configure_file( ${PROJECT_SOURCE_DIR}/resources/kictium/files/svg/kictium-file-${_KICTIUM_FILE_TYPE}.svg
                        ${PROJECT_BINARY_DIR}/resources/linux/icons/hicolor/scalable/mimetypes/${_KICTIUM_MIME_ICON}.svg
                        COPYONLY )
    endforeach()

    # Kictium's icons go in under the names the launchers ask for, over KiCad's, so the .desktop files and the
    # flatpak renaming below need no change. Each is the program's own: the project manager's Kt, the schematic
    # editor's Sc, and so on.
    foreach( _KICTIUM_PROGRAM kicad sch pcb gbr calc )
        foreach( _KICTIUM_SIZE 16 24 32 48 64 128 256 512 )
            configure_file( ${PROJECT_SOURCE_DIR}/resources/kictium/png/kictium-${_KICTIUM_PROGRAM}-${_KICTIUM_SIZE}.png
                            ${PROJECT_BINARY_DIR}/resources/linux/icons/hicolor/${_KICTIUM_SIZE}x${_KICTIUM_SIZE}/apps/${_KICTIUM_PROGRAM}.png
                            COPYONLY )
        endforeach()

        if( _KICTIUM_PROGRAM STREQUAL "kicad" )
            set( _KICTIUM_SVG ${PROJECT_SOURCE_DIR}/resources/kictium/kictium-svg11.svg )
        else()
            set( _KICTIUM_SVG ${PROJECT_SOURCE_DIR}/resources/kictium/variants/kictium-${_KICTIUM_PROGRAM}.svg )
        endif()

        configure_file( ${_KICTIUM_SVG}
                        ${PROJECT_BINARY_DIR}/resources/linux/icons/hicolor/scalable/apps/${_KICTIUM_PROGRAM}.svg
                        COPYONLY )
    endforeach()

    # Rename all icons to start with KICAD_ICON_PREFIX
    file( GLOB_RECURSE _ALL_ICONS
          LIST_DIRECTORIES false
          ${PROJECT_BINARY_DIR}/resources/linux/icons/*.png
          ${PROJECT_BINARY_DIR}/resources/linux/icons/*.svg
          )
    foreach( _ICON ${_ALL_ICONS} )
        get_filename_component( _ICON_PATH ${_ICON} DIRECTORY )
        get_filename_component( _ICON_NAME ${_ICON} NAME_WE )
        get_filename_component( _ICON_EXT ${_ICON} EXT )
        if( _ICON_NAME STREQUAL "kicad" )
            set( _RENAMED_ICON "${_ICON_PATH}/${KICAD_APP_NAME}${_ICON_EXT}" )
        else()
            set( _RENAMED_ICON "${_ICON_PATH}/${KICAD_ICON_PREFIX}.${_ICON_NAME}${_ICON_EXT}" )
        endif()
        file( RENAME ${_ICON} ${_RENAMED_ICON} )
    endforeach()

    # Install icons from binary dir, as they might have been renamed above
    install( DIRECTORY ${PROJECT_BINARY_DIR}/resources/linux/icons/
             DESTINATION ${CMAKE_INSTALL_DATADIR}/icons
             COMPONENT resources
             FILES_MATCHING
             PATTERN "${KICAD_ICON_PREFIX}*.png"
             PATTERN "${KICAD_ICON_PREFIX}*.svg"
             )

    # Install MIME type files
    install( DIRECTORY ${PROJECT_BINARY_DIR}/resources/linux/mime/
             DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages
             COMPONENT resources
             FILES_MATCHING
             PATTERN "*.xml"
             PATTERN "*.in" EXCLUDE
             )

    # Install application launchers (.desktop files)
    install( DIRECTORY ${PROJECT_BINARY_DIR}/resources/linux/launchers/
             DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
             COMPONENT resources
             FILES_MATCHING
             PATTERN "*.desktop"
             PATTERN "*.in" EXCLUDE
             )

    # Install appstream metadata (app store entry)
    install( DIRECTORY ${PROJECT_BINARY_DIR}/resources/linux/metainfo/
             DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
             COMPONENT resources
             FILES_MATCHING
             PATTERN "*metainfo.xml"
             PATTERN "*.in" EXCLUDE
             )

    # Install bash and zsh completion. Both are for the command-line program, whose name a Kictium build changes, so the
    # copy that is installed names that program: the generated functions keep their own names.
    file( READ ${PROJECT_SOURCE_DIR}/resources/linux/autocomplete/kicad-cli-completion.bash _KICAD_CLI_BASH_COMPLETION )
    string( REGEX REPLACE "complete -F _kicad_cli kicad-cli" "complete -F _kicad_cli ${KICAD_PROGRAM_CLI}"
            _KICAD_CLI_BASH_COMPLETION "${_KICAD_CLI_BASH_COMPLETION}" )
    file( WRITE ${PROJECT_BINARY_DIR}/resources/linux/autocomplete/${KICAD_PROGRAM_CLI}-completion.bash
          "${_KICAD_CLI_BASH_COMPLETION}" )

    file( READ ${PROJECT_SOURCE_DIR}/resources/linux/autocomplete/_kicad-cli _KICAD_CLI_ZSH_COMPLETION )
    string( REGEX REPLACE "^#compdef kicad-cli" "#compdef ${KICAD_PROGRAM_CLI}"
            _KICAD_CLI_ZSH_COMPLETION "${_KICAD_CLI_ZSH_COMPLETION}" )
    file( WRITE ${PROJECT_BINARY_DIR}/resources/linux/autocomplete/_${KICAD_PROGRAM_CLI} "${_KICAD_CLI_ZSH_COMPLETION}" )

    install( FILES ${PROJECT_BINARY_DIR}/resources/linux/autocomplete/${KICAD_PROGRAM_CLI}-completion.bash
             DESTINATION ${CMAKE_INSTALL_DATADIR}/bash-completion/completions
             RENAME ${KICAD_PROGRAM_CLI}
             COMPONENT resources
             )

    install( FILES ${PROJECT_BINARY_DIR}/resources/linux/autocomplete/_${KICAD_PROGRAM_CLI}
             DESTINATION ${CMAKE_INSTALL_DATADIR}/zsh/site-functions
             COMPONENT resources
             )
endif()

add_subdirectory(bitmaps_png)
add_subdirectory(project_template)
# House fonts (Reckless build): Noto Serif and Monaspace Xenon, with their OFL texts, install into KiCad's data
# directory on every platform (inside the bundle's SharedSupport on macOS), where KiCad registers them with its own
# fontconfig at startup (FONTCONFIG::AddApplicationFontDirectory). A build without the option installs none.
if( KICAD_HOUSE_FONTS )
    file( GLOB _KICAD_HOUSE_FONT_FILES
          ${PROJECT_SOURCE_DIR}/resources/fonts/house/*.ttf
          ${PROJECT_SOURCE_DIR}/resources/fonts/house/*.otf
          ${PROJECT_SOURCE_DIR}/resources/fonts/house/OFL-*.txt )

    install( FILES ${_KICAD_HOUSE_FONT_FILES}
             DESTINATION ${KICAD_DATA_DESTINATION}/fonts/house
             COMPONENT resources )

    # A build tree run from its own directory (KICAD_RUN_FROM_BUILD_DIR, and the tests) finds data in the build root
    file( COPY ${_KICAD_HOUSE_FONT_FILES} DESTINATION ${PROJECT_BINARY_DIR}/fonts/house )
endif()
