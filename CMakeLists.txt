
cmake_minimum_required(VERSION 3.16)

project(MiniCCompiler
    VERSION 1.0
    LANGUAGES CXX
)

# 使用 C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 编译器警告
if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# 独立的 MiniC 前端：词法、AST、语法和语义，不依赖 LLVM。
add_library(minic_frontend STATIC
    src/frontend/lexer.cpp
    src/frontend/ast.cpp
    src/frontend/parser.cpp
    src/frontend/symbol_table.cpp
    src/frontend/semantic.cpp
)
target_include_directories(minic_frontend PUBLIC include)

# 保留 minic 命令：驱动选择输出阶段，代码生成层负责构造 LLVM IR。
add_executable(minic
    src/driver/main.cpp
    src/driver/rv64_driver.cpp
    src/codegen/llvm_context.cpp
    src/codegen/llvm_generator.cpp
)
target_link_libraries(minic PRIVATE minic_frontend)

# LLVM 14 Integration

# Ubuntu 的 LLVMConfig.cmake 用 C 探测 FFI 和 Terminfo。
enable_language(C)
find_package(LLVM 14 REQUIRED CONFIG)

message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION}")
message(STATUS "LLVM include dirs: ${LLVM_INCLUDE_DIRS}")

# LLVM 编译定义
separate_arguments(
    LLVM_DEFINITIONS_LIST
    NATIVE_COMMAND
    "${LLVM_DEFINITIONS}"
)

# Both targets use the same LLVM 14 Core and Support configuration.
llvm_map_components_to_libnames(LLVM_LIBS Core Support)
function(use_llvm target)
    target_compile_features(${target} PRIVATE cxx_std_17)
    target_include_directories(${target} SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})
    target_compile_options(${target} PRIVATE ${LLVM_DEFINITIONS_LIST})
    target_link_libraries(${target} PRIVATE ${LLVM_LIBS})
endfunction()

use_llvm(minic)

# The Clang preprocessor invocation uses these headers next to the binary.
set_property(TARGET minic APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/compat/stdio.h")
add_custom_command(TARGET minic POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/compat"
            "$<TARGET_FILE_DIR:minic>/compat"
    COMMENT "Copying MiniC compatibility headers"
    VERBATIM
)

# Keep the small memory example independent of the MiniC frontend.
add_executable(test_llvm tests/test_llvm.cpp)
use_llvm(test_llvm)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_semantic tests/test_semantic.cpp)
    target_link_libraries(test_semantic PRIVATE minic_frontend)
    # Existing semantic assertions should also run in Release builds.
    if(MSVC)
        target_compile_options(test_semantic PRIVATE /UNDEBUG)
    else()
        target_compile_options(test_semantic PRIVATE -UNDEBUG)
    endif()
    add_test(NAME semantic COMMAND test_semantic)
    add_test(NAME llvm_memory_ir COMMAND test_llvm)

    find_program(MINIC_LLVM_AS NAMES llvm-as-14 llvm-as HINTS "${LLVM_TOOLS_BINARY_DIR}")
    find_program(MINIC_LLI NAMES lli-14 lli HINTS "${LLVM_TOOLS_BINARY_DIR}")
    if(MINIC_LLVM_AS AND MINIC_LLI)
        add_test(NAME llvm_codegen COMMAND "${CMAKE_COMMAND}"
            "-DMINIC=$<TARGET_FILE:minic>" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/llvm-codegen"
            "-DLLVM_AS=${MINIC_LLVM_AS}" "-DLLI=${MINIC_LLI}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/llvm_codegen.cmake")
    endif()

    find_program(MINIC_CLANG_14 NAMES clang-14)
    find_program(MINIC_OPT_14 NAMES opt-14)
    find_program(MINIC_LLC_14 NAMES llc-14)
    find_program(MINIC_RV64_AS NAMES riscv64-linux-gnu-as)
    find_program(MINIC_RV64_GCC NAMES riscv64-linux-gnu-gcc)
    find_program(MINIC_QEMU_RV64 NAMES qemu-riscv64 qemu-riscv64-static
                 HINTS "${CMAKE_CURRENT_SOURCE_DIR}/.tools" "${CMAKE_CURRENT_BINARY_DIR}")
    if(MINIC_OPT_14 AND MINIC_LLC_14 AND MINIC_RV64_AS AND MINIC_RV64_GCC AND MINIC_QEMU_RV64)
        add_test(NAME rv64_executable COMMAND "${CMAKE_COMMAND}"
            "-DMINIC=$<TARGET_FILE:minic>" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/rv64-test"
            "-DQEMU=${MINIC_QEMU_RV64}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/rv64_executable.cmake")
        if(MINIC_CLANG_14)
            add_test(NAME simple_c_driver COMMAND "${CMAKE_COMMAND}"
                "-DMINIC=$<TARGET_FILE:minic>" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/simple-c-test"
                "-DQEMU=${MINIC_QEMU_RV64}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/simple_c_driver.cmake")
        endif()
    endif()
endif()
