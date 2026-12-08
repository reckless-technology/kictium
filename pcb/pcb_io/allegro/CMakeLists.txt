
# Sources for the ALLEGRO Pcbnew plugin

set( ALLEGRO_CONVERT_SRCS
    convert/allegro_db.cpp
    convert/allegro_parser.cpp
)

add_library( allegro_convert STATIC ${ALLEGRO_CONVERT_SRCS} )

target_include_directories( allegro_convert
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries( allegro_convert
   PUBLIC
        kicommon
)


set( ALLEGRO2PCB_SRCS
    allegro_builder.cpp
    allegro_db_utils.cpp
    pcb_io_allegro.cpp
)

add_library( allegro2pcb STATIC ${ALLEGRO2PCB_SRCS} )

target_link_libraries( allegro2pcb
    PUBLIC
        pcbcommon
        allegro_convert
    PRIVATE
        magic_enum
)

target_include_directories( allegro2pcb
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)
