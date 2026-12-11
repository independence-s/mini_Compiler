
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
)

target_include_directories(minic PRIVATE include)
