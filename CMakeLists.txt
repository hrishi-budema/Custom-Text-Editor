cmake_minimum_required(VERSION 3.20)
project(CustomTextEditor C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)

add_executable(custom_text_editor
    src/main.c
)

target_link_libraries(custom_text_editor PRIVATE PkgConfig::GTK4)
