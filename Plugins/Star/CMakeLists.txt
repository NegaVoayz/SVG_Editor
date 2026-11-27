add_library(SvgEditorStarPlugin MODULE Star.cc)
set_target_properties(SvgEditorStarPlugin PROPERTIES
    PREFIX ""
    OUTPUT_NAME "star")

target_link_libraries(SvgEditorStarPlugin
    PRIVATE
        SvgEditor::PluginApi
        SvgEditor::Warnings)

add_dependencies(Cli SvgEditorStarPlugin)
add_custom_command(TARGET SvgEditorStarPlugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Cli>/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy
        "$<TARGET_FILE:SvgEditorStarPlugin>"
        "$<TARGET_FILE_DIR:Cli>/plugins/$<TARGET_FILE_NAME:SvgEditorStarPlugin>")
