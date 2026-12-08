
# Sources for the pcbnew PLUGIN called PADS_PLUGIN

set( PADS2PCB_SRCS
    pads_binary_parser.cpp
    pads_sdb.cpp
    pads_layer_mapper.cpp
    pads_parser.cpp
    pads_pcb_converter.cpp
    pcb_io_pads.cpp
    pcb_io_pads_binary.cpp
    )

add_library( pads2pcb STATIC ${PADS2PCB_SRCS} )

target_link_libraries( pads2pcb
    pcbcommon
    pads_common
)

# Make all headers be prefixed by pads/ to differentiate them
target_include_directories( pads2pcb PRIVATE
                            "${CMAKE_CURRENT_SOURCE_DIR}/../" )
