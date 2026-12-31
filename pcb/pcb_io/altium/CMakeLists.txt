
# Sources for the pcbnew PLUGIN called ALTIUM_DESIGNER_PLUGIN, ALTIUM_CIRCUIT_STUDIO_PLUGIN and ALTIUM_CIRCUIT_MAKER_PLUGIN

set( ALTIUM2PCB_SRCS
    altium_design_rules.cpp
    altium_parser_pcb.cpp
    altium_pcb.cpp
    altium_pcb_compound_file.cpp
    altium_pcb_layer_plan.cpp
    altium_pcb_primitive_writer.cpp
    altium_pcb_regions.cpp
    altium_pcb_custom_rules.cpp
    altium_pcb_rule_records.cpp
    altium_pcb_writing.cpp
    altium_pcbdoc_writer.cpp
    altium_pcblib_writer.cpp
    altium_rule_transformer.cpp
    pcb_io_altium_circuit_maker.cpp
    pcb_io_altium_circuit_studio.cpp
    pcb_io_altium_designer.cpp
    pcb_io_solidworks.cpp
    )

add_library( altium2pcb STATIC ${ALTIUM2PCB_SRCS} )

target_link_libraries( altium2pcb
    pcbcommon
    compoundfilereader )

target_include_directories( altium2pcb
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR} )

target_include_directories( altium2pcb PRIVATE
    $<TARGET_PROPERTY:magic_enum,INTERFACE_INCLUDE_DIRECTORIES>
    )
