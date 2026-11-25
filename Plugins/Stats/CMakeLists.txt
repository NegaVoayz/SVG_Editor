add_library(SvgEditorStatsPlugin MODULE Stats.cc)
set_target_properties(SvgEditorStatsPlugin PROPERTIES
    PREFIX ""
    OUTPUT_NAME "stats")

target_link_libraries(SvgEditorStatsPlugin
    PRIVATE
        SvgEditor::PluginApi
        SvgEditor::Warnings)

# Building the CLI should also produce its first command DLL beside the executable.
add_dependencies(Cli SvgEditorStatsPlugin)
add_custom_command(TARGET SvgEditorStatsPlugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Cli>/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:SvgEditorStatsPlugin>"
        "$<TARGET_FILE_DIR:Cli>/plugins/$<TARGET_FILE_NAME:SvgEditorStatsPlugin>"
    COMMENT "Placing stats.dll beside svg-editor.exe")
