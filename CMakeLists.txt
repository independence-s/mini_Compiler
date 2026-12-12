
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

# 主程序
add_executable(minic
    src/main.cpp
    src/lexer.cpp
    src/ast.cpp
    src/parser.cpp
    src/symbol_table.cpp
    src/semantic.cpp
)

target_include_directories(minic PRIVATE include)

# ====================================
# LLVM 14 Integration
# ====================================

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

target_sources(minic PRIVATE src/llvm_context.cpp src/llvm_generator.cpp)
use_llvm(minic)

# Keep the small memory example independent of the MiniC frontend.
add_executable(test_llvm tests/test_llvm.cpp)
use_llvm(test_llvm)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_semantic tests/test_semantic.cpp src/semantic.cpp src/symbol_table.cpp)
    target_include_directories(test_semantic PRIVATE include)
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
endif()
