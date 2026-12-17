set(YUANYUAN_WINDOWS_QSTR ON)
set(qstr_helper "${MICROPY_BOARD_DIR}/windows_qstr.py")
set(qstr_flags "${MICROPY_GENHDR_DIR}/cpp.flags")
set(qstr_sources "${MICROPY_GENHDR_DIR}/cpp.sources")
file(GENERATE OUTPUT "${qstr_flags}" CONTENT "$<JOIN:${MICROPY_CPP_FLAGS},\n>\n")
file(GENERATE OUTPUT "${qstr_sources}" CONTENT "$<JOIN:${MICROPY_SOURCE_QSTR},\n>\n")
add_custom_command(
    OUTPUT ${MICROPY_QSTRDEFS_LAST}
    COMMAND ${Python3_EXECUTABLE} ${qstr_helper} collect ${CMAKE_C_COMPILER}
        ${qstr_flags} ${MICROPY_QSTRDEFS_LAST} ${MICROPY_PY_DIR}/makeqstrdefs.py ${qstr_sources}
    DEPENDS ${MICROPY_MPVERSION} ${MICROPY_SOURCE_QSTR} ${qstr_sources} ${qstr_flags} ${qstr_helper}
    VERBATIM
)
add_custom_command(
    OUTPUT ${MICROPY_QSTRDEFS_PREPROCESSED}
    COMMAND ${Python3_EXECUTABLE} ${qstr_helper} headers ${CMAKE_C_COMPILER}
        ${qstr_flags} ${MICROPY_QSTRDEFS_PREPROCESSED}
        ${MICROPY_QSTRDEFS_PY} ${MICROPY_QSTRDEFS_PORT} ${MICROPY_QSTRDEFS_COLLECTED}
    DEPENDS ${MICROPY_QSTRDEFS_PY} ${MICROPY_QSTRDEFS_PORT} ${MICROPY_QSTRDEFS_COLLECTED}
        ${qstr_flags} ${qstr_helper}
    VERBATIM
)
