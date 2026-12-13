cmake_minimum_required(VERSION 3.16)
file(MAKE_DIRECTORY "${WORK}")
set(source "${CMAKE_CURRENT_LIST_DIR}/../examples/basic.c")
set(output "${WORK}/basic binary")

function(build_and_run expected_stdout expected_exit)
    execute_process(COMMAND "${MINIC}" ${ARGN} RESULT_VARIABLE result
                    OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 20)
    if(NOT result STREQUAL "0" OR NOT stdout STREQUAL "" OR NOT stderr STREQUAL "")
        message(FATAL_ERROR "RV64 compilation failed (${result}):\n${stdout}\n${stderr}")
    endif()

    file(READ "${output}" identity LIMIT 6 HEX)
    file(READ "${output}" type OFFSET 16 LIMIT 4 HEX)
    if(NOT identity STREQUAL "7f454c460201" OR NOT type STREQUAL "0200f300")
        message(FATAL_ERROR "Expected a little-endian RV64 ELF executable")
    endif()

    execute_process(COMMAND "${QEMU}" "${output}" RESULT_VARIABLE result
                    OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 10)
    if(NOT result STREQUAL expected_exit OR NOT stdout STREQUAL expected_stdout OR NOT stderr STREQUAL "")
        message(FATAL_ERROR "Expected QEMU output '${expected_stdout}' and exit ${expected_exit}; got '${stdout}' (${result})\n${stderr}")
    endif()
endfunction()

build_and_run("30" 0 "${source}" -o "${output}")
file(REMOVE "${output}")
build_and_run("30" 0 -o "${output}" "${source}")
build_and_run("" 42 "${CMAKE_CURRENT_LIST_DIR}/../examples/return.c" -o "${output}")

file(SHA256 "${output}" original)
execute_process(COMMAND "${MINIC}" "${CMAKE_CURRENT_LIST_DIR}/../examples/type_error.c" -o "${output}"
                RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 10)
file(SHA256 "${output}" after_failure)
if(NOT result STREQUAL "1" OR NOT stdout STREQUAL "" OR NOT stderr MATCHES "Semantic error"
   OR NOT after_failure STREQUAL original)
    message(FATAL_ERROR "A semantic error must not overwrite an existing executable")
endif()
