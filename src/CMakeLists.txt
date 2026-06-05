cmake_minimum_required(VERSION 3.16)
project(custom_text_editor C)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED gtk4)

add_executable(custom_text_editor
    autocorrect.c
    dialogs.c
    editor.c
    features.c
    highlight.c
    history.c
    main.c
    piece_table.c
    search.c
    system_info.c
    tabs.c
    ui.c
    ui_callbacks.c
    ui_menu.c
)

set_target_properties(custom_text_editor PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

target_include_directories(custom_text_editor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(custom_text_editor PRIVATE PkgConfig::GTK4)
