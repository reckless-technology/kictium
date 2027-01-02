if( UNIX AND KICAD_I18N_UNIX_STRICT_PATH )
    set( KICAD_I18N_PATH ${CMAKE_INSTALL_PREFIX}/share/locale
        CACHE PATH "Location of KiCad i18n files." )
elseif( APPLE )
    set( KICAD_I18N_PATH ${KICAD_DATA}/internat
        CACHE PATH "Location of KiCad i18n files." )
else()
    # Default Unix inconvenient locale lookup path
    set( KICAD_I18N_PATH ${KICAD_DATA}/internat
        CACHE PATH "Location of KiCad i18n files." )
endif()

# Like the other install paths, made relative to the prefix so that "cmake --install --prefix" moves it (#490)
kicad_install_destination( KICAD_I18N_DESTINATION "${KICAD_I18N_PATH}" )

include( folders.cmake )

file(STRINGS pofiles/LINGUAS LANG_ARRAY REGEX "^[^#].*")

# Add the commands to translate each language file
foreach( LANG ${LANG_ARRAY} )
    translation_folder( ${LANG} FOLDER )
    set( OUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/${FOLDER}/kicad.mo" )

    translate_language( ${LANG} ${OUT_FILE} ${FOLDER} )

    # Keep a list of the language files that are created to add to the target
    list( APPEND LANG_FILES "${OUT_FILE}" )
endforeach()

# Add the target that executes the translation commands
add_custom_target( i18n ALL
                   DEPENDS ${LANG_FILES} )
