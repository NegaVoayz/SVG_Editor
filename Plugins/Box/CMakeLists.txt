add_library(SvgEditorBoxPlugin MODULE
    BoxCommand.cc
    BoxPlugin.cc
    BoxProjection.cc
    BoxProperties.cc)
set_target_properties(SvgEditorBoxPlugin PROPERTIES
    PREFIX ""
    OUTPUT_NAME "box")

target_link_libraries(SvgEditorBoxPlugin
    PRIVATE
        SvgEditor::PluginApi
        SvgEditor::InterpreterApi
        SvgEditor::Protocol
        SvgEditor::Model
        SvgEditor::Warnings)

add_dependencies(Cli SvgEditorBoxPlugin)
add_custom_command(TARGET SvgEditorBoxPlugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Cli>/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy
        "$<TARGET_FILE:SvgEditorBoxPlugin>"
        "$<TARGET_FILE_DIR:Cli>/plugins/$<TARGET_FILE_NAME:SvgEditorBoxPlugin>")
