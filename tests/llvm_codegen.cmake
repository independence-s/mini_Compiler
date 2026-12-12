cmake_minimum_required(VERSION 3.16)
file(MAKE_DIRECTORY "${WORK}")
set(ir "${WORK}/test.ll")
set(bc "${WORK}/test.bc")

function(check_program source expected)
    execute_process(COMMAND "${MINIC}" --emit-llvm "${source}" -o "${ir}"
                    RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 10)
    if(NOT result STREQUAL "0" OR NOT stdout STREQUAL "" OR NOT stderr STREQUAL "")
        message(FATAL_ERROR "IR generation failed: ${result}\n${stdout}\n${stderr}")
    endif()
    execute_process(COMMAND "${LLVM_AS}" "${ir}" -o "${bc}"
                    RESULT_VARIABLE result ERROR_VARIABLE stderr TIMEOUT 10)
    if(NOT result STREQUAL "0")
        message(FATAL_ERROR "llvm-as failed: ${result}\n${stderr}")
    endif()
    execute_process(COMMAND "${LLI}" "${bc}"
                    RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 10)
    if(NOT result STREQUAL "0" OR NOT stdout STREQUAL expected OR NOT stderr STREQUAL "")
        message(FATAL_ERROR "${source}: expected exit 0 and '${expected}', got ${result} and '${stdout}'\n${stderr}")
    endif()
endfunction()

function(check_failure source diagnostic)
    file(WRITE "${ir}" "do not overwrite\n")
    execute_process(COMMAND "${MINIC}" --emit-llvm "${source}" -o "${ir}"
                    RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 10)
    file(READ "${ir}" artifact)
    if(NOT result STREQUAL "1" OR NOT stdout STREQUAL "" OR NOT stderr MATCHES "${diagnostic}"
       OR NOT artifact STREQUAL "do not overwrite\n")
        message(FATAL_ERROR "Expected failure matching '${diagnostic}'; got ${result}\n${stdout}\n${stderr}")
    endif()
endfunction()

check_program("${CMAKE_CURRENT_LIST_DIR}/../examples/basic.c" "30")
check_program("${CMAKE_CURRENT_LIST_DIR}/llvm_codegen.c" "7-3-12552562.59.511-2147483648")
file(READ "${ir}" text)
if(NOT text MATCHES "phi i1" OR NOT text MATCHES "load i8, i8\\*"
   OR NOT text MATCHES "load float, float\\*" OR NOT text MATCHES "fpext float")
    message(FATAL_ERROR "Expected typed loads, float varargs promotion and a short-circuit phi")
endif()

check_failure("${CMAKE_CURRENT_LIST_DIR}/../examples/type_error.c" "Semantic error")
file(WRITE "${WORK}/bad_literal.c" "int main() { write(2147483648); }\n")
check_failure("${WORK}/bad_literal.c" "line 1, column 20: integer literal is out of range for i32")
file(WRITE "${WORK}/bad_char.c" "int main() { write('ab'); }\n")
check_failure("${WORK}/bad_char.c" "line 1, column 20: invalid single-byte character literal")
file(WRITE "${WORK}/bad_float.c" "int main() { write(9999999999999999999999999999999999999999.0); }\n")
check_failure("${WORK}/bad_float.c" "line 1, column 20: float literal is out of range")
