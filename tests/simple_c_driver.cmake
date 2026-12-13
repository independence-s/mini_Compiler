cmake_minimum_required(VERSION 3.16)
file(MAKE_DIRECTORY "${WORK}")
set(examples "${CMAKE_CURRENT_LIST_DIR}/../examples")

function(compile)
    execute_process(COMMAND "${MINIC}" ${ARGN} WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 30)
    if(NOT result STREQUAL "0" OR NOT stdout STREQUAL "" OR NOT stderr STREQUAL "")
        message(FATAL_ERROR "minic ${ARGN}: exit ${result}\n${stdout}\n${stderr}")
    endif()
endfunction()

function(check_qemu executable expected_exit expected_output)
    execute_process(COMMAND "${QEMU}" "${WORK}/${executable}"
        RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 10)
    if(NOT result STREQUAL expected_exit OR NOT stdout STREQUAL expected_output OR NOT stderr STREQUAL "")
        message(FATAL_ERROR "${executable}: wanted exit ${expected_exit} and '${expected_output}', got ${result} and '${stdout}'\n${stderr}")
    endif()
endfunction()

# A real translation unit with a prototype, recursion, local arrays and pointers.
compile(-S -O0 "${examples}/array_function.c")
file(READ "${WORK}/array_function.s" assembly)
if(NOT assembly MATCHES "(^|\n)main:" OR NOT assembly MATCHES "(^|\n)fib:")
    message(FATAL_ERROR "-S did not emit the expected RV64 function labels")
endif()
compile(-c -O1 -o "array functions.o" "${examples}/array_function.c")
file(READ "${WORK}/array functions.o" elf LIMIT 6 HEX)
file(READ "${WORK}/array functions.o" kind OFFSET 16 LIMIT 4 HEX)
if(NOT elf STREQUAL "7f454c460201" OR NOT kind STREQUAL "0100f300")
    message(FATAL_ERROR "-c did not emit an RV64 relocatable ELF")
endif()
compile("array functions.o" -o array_function)
check_qemu(array_function 22 "")

# Use the exact same statically linked symbol with either two sources or a .c/.o pair.
file(WRITE "${WORK}/helper.c" "int add(int a, int b) { return a + b; }\n")
file(WRITE "${WORK}/entry.c" "extern int add(int, int);\nint main(void) { return add(20, 22); }\n")
compile(entry.c helper.c -O3 -o two_sources)
check_qemu(two_sources 42 "")
compile(-c helper.c)
compile(entry.c helper.o -o mixed)
check_qemu(mixed 42 "")

# Real libc puts, not a language intrinsic. Exercise the built-in compatible
# header as well as a user -I directory and -D macro in independent sources.
compile(--emit-llvm "${examples}/hello.c" -o hello.ll)
file(READ "${WORK}/hello.ll" ir)
if(NOT ir MATCHES "declare [^\n]*@puts\\(i8\\*" OR NOT ir MATCHES "call [^\n]*@puts\\(")
    message(FATAL_ERROR "Expected the actual libc puts prototype and call in LLVM IR")
endif()
compile("${examples}/hello.c" -o hello)
check_qemu(hello 0 "Hello\n")
file(MAKE_DIRECTORY "${WORK}/local headers")
file(WRITE "${WORK}/local headers/message.h" "#define MESSAGE TEXT\n")
file(WRITE "${WORK}/message.c" "#include <stdio.h>\n#include <message.h>\nint main(void) { puts(MESSAGE); return 0; }\n")
compile(-I "local headers" "-DTEXT=\"Macro OK\"" message.c -o message)
check_qemu(message 0 "Macro OK\n")

file(SHA256 "${WORK}/mixed" before)
execute_process(COMMAND "${MINIC}" entry.c -o mixed WORKING_DIRECTORY "${WORK}"
    RESULT_VARIABLE failed ERROR_VARIABLE error TIMEOUT 30)
file(SHA256 "${WORK}/mixed" after)
if(NOT failed STREQUAL "1" OR NOT error MATCHES "undefined reference" OR NOT before STREQUAL after)
    message(FATAL_ERROR "Unresolved external symbol must fail linking without replacing output\n${error}")
endif()
