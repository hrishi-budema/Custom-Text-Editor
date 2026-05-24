add_executable(custom_text_editor
    dialogs.c
    editor.c
    main.c
    piece_table.c
    system_info.c
    ui.c
)

set_target_properties(custom_text_editor PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

target_include_directories(custom_text_editor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(custom_text_editor PRIVATE PkgConfig::GTK4)
