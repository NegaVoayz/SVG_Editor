add_library(SvgEditorDirectoryPlugin MODULE Directory.cc)
set_target_properties(SvgEditorDirectoryPlugin PROPERTIES
    PREFIX ""
    OUTPUT_NAME "directory")

target_link_libraries(SvgEditorDirectoryPlugin
    PRIVATE
        SvgEditor::PluginApi
        SvgEditor::Warnings)

add_dependencies(Cli SvgEditorDirectoryPlugin)
add_custom_command(TARGET SvgEditorDirectoryPlugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Cli>/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy
        "$<TARGET_FILE:SvgEditorDirectoryPlugin>"
        "$<TARGET_FILE_DIR:Cli>/plugins/$<TARGET_FILE_NAME:SvgEditorDirectoryPlugin>")
