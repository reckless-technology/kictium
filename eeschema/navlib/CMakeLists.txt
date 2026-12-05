
add_library(sch_navlib STATIC
    "nl_schematic_plugin.cpp"
    "nl_schematic_plugin_impl.cpp"
)

# sch_navlib depends on make_lexer outputs in common
add_dependencies( sch_navlib common )

# Find the 3DxWare SDK component 3DxWare::NlClient
# find_package(TDxWare_SDK 4.0 REQUIRED COMPONENTS 3DxWare::Navlib)
target_compile_definitions(sch_navlib PRIVATE
    $<TARGET_PROPERTY:3DxWare::Navlib,INTERFACE_COMPILE_DEFINITIONS>
)
target_compile_options(sch_navlib PRIVATE
    $<TARGET_PROPERTY:3DxWare::Navlib,INTERFACE_COMPILE_OPTIONS>
)
target_include_directories(sch_navlib PRIVATE
    $<TARGET_PROPERTY:3DxWare::Navlib,INTERFACE_INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:sch_kiface_objects,INCLUDE_DIRECTORIES>
)

if( MINGW )
    set( extra_libs "kicommon" )
endif()

target_link_libraries(sch_navlib
    kiplatform # Needs kiplatform to check versioning
    $<TARGET_PROPERTY:3DxWare::Navlib,INTERFACE_LINK_LIBRARIES>
    3DxWare::Navlib
    ${extra_libs}
)
