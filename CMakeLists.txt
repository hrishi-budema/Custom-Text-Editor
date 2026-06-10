cmake_minimum_required(VERSION 3.20)
project(CustomTextEditor C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)
include(CTest)

find_package(Doxygen)
if(DOXYGEN_FOUND)
    file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}" DOXYGEN_SOURCE_DIR)
    file(TO_CMAKE_PATH "${CMAKE_CURRENT_BINARY_DIR}" DOXYGEN_BINARY_DIR)

    set(DOXYGEN_CONFIG_IN "${CMAKE_CURRENT_SOURCE_DIR}/.doxygen/Doxyfile.in")
    set(DOXYGEN_CONFIG_OUT "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile")

    configure_file("${DOXYGEN_CONFIG_IN}" "${DOXYGEN_CONFIG_OUT}" @ONLY)

    add_custom_target(docs
        COMMAND "${DOXYGEN_EXECUTABLE}" "${DOXYGEN_CONFIG_OUT}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Generating HTML documentation with Doxygen"
        VERBATIM
    )
else()
    message(STATUS "Doxygen not found. Install Doxygen and rerun CMake to enable the docs target.")
endif()

add_subdirectory(src)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
