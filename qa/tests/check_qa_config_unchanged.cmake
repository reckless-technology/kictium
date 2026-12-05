# Fingerprint the committed QA settings directory (qa/data/config) so a test run can prove it left the files alone.
# The suites read these settings but must write to a temporary copy (see KI_TEST::SetMockConfigDir).
#
# Usage: cmake -DMODE=snapshot|verify -DCONFIG_DIR=<qa/data/config> -DSNAPSHOT_FILE=<file> -P check_qa_config_unchanged.cmake

if( NOT CONFIG_DIR OR NOT SNAPSHOT_FILE OR NOT MODE )
    message( FATAL_ERROR "MODE, CONFIG_DIR and SNAPSHOT_FILE must be set" )
endif()

file( GLOB_RECURSE config_files LIST_DIRECTORIES false RELATIVE "${CONFIG_DIR}" "${CONFIG_DIR}/*" )
list( SORT config_files )

set( fingerprint "" )

foreach( relative_path ${config_files} )
    file( SHA256 "${CONFIG_DIR}/${relative_path}" file_hash )
    string( APPEND fingerprint "${file_hash}  ${relative_path}\n" )
endforeach()

if( MODE STREQUAL "snapshot" )
    file( WRITE "${SNAPSHOT_FILE}" "${fingerprint}" )
elseif( MODE STREQUAL "verify" )
    file( READ "${SNAPSHOT_FILE}" expected )

    if( NOT expected STREQUAL fingerprint )
        message( FATAL_ERROR "The tests changed the committed QA settings under ${CONFIG_DIR}.\n"
                             "Before:\n${expected}\nAfter:\n${fingerprint}" )
    endif()
else()
    message( FATAL_ERROR "MODE must be snapshot or verify, not ${MODE}" )
endif()
