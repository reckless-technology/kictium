# translation_folder( LANG OUT ): the folder of the installed catalogs under which wxWidgets looks for a language of
# pofiles/LINGUAS.  It is the language's code but for Norwegian, which wxWidgets knows as Bokmål (#1373).
function( translation_folder LANG OUT )
    set( FOLDER "${LANG}" )

    if( LANG STREQUAL "no" )
        set( FOLDER "nb" )
    endif()

    set( ${OUT} "${FOLDER}" PARENT_SCOPE )
endfunction()
