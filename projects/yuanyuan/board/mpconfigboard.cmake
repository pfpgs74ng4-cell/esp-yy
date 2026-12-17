set(IDF_TARGET esp32s3)
set(SDKCONFIG_DEFAULTS
    boards/sdkconfig.base
    boards/sdkconfig.ble
    boards/sdkconfig.spiram_quad
    boards/sdkconfig.spiram_oct
    ${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults
)
set(MICROPY_FROZEN_MANIFEST ${MICROPY_BOARD_DIR}/manifest.py)
list(APPEND MICROPY_SOURCE_BOARD ${MICROPY_BOARD_DIR}/startup.c)
list(APPEND IDF_COMPONENTS console)
execute_process(
    COMMAND git -C "$ENV{IDF_PATH}" rev-parse --short=12 HEAD
    OUTPUT_VARIABLE BOARD_IDF_COMMIT
    RESULT_VARIABLE BOARD_IDF_GIT_RESULT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT BOARD_IDF_GIT_RESULT STREQUAL "0" OR NOT BOARD_IDF_COMMIT MATCHES "^[0-9a-fA-F]+$")
    set(BOARD_IDF_COMMIT "unavailable")
endif()
cmake_host_system_information(RESULT BOARD_BUILD_HOST QUERY HOSTNAME)
string(REGEX REPLACE "[^A-Za-z0-9._-]" "_" BOARD_BUILD_HOST "${BOARD_BUILD_HOST}")
if(BOARD_BUILD_HOST STREQUAL "")
    set(BOARD_BUILD_HOST "unknown")
endif()
list(APPEND MICROPY_DEF_BOARD "BOARD_BUILD_HOST=\"${BOARD_BUILD_HOST}\"")
list(APPEND MICROPY_DEF_BOARD "BOARD_IDF_COMMIT=\"${BOARD_IDF_COMMIT}\"")
