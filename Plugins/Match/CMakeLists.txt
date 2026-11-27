add_library(SvgEditorMatchPlugin MODULE
    MatchCommand.cc
    MatchPlugin.cc
    MatchProjection.cc
    MatchProperties.cc)
set_target_properties(SvgEditorMatchPlugin PROPERTIES
    PREFIX ""
    OUTPUT_NAME "match")

target_link_libraries(SvgEditorMatchPlugin
    PRIVATE
        SvgEditor::PluginApi
        SvgEditor::InterpreterApi
        SvgEditor::Protocol
        SvgEditor::Model
        SvgEditor::Warnings)

add_dependencies(Cli SvgEditorMatchPlugin)
add_custom_command(TARGET SvgEditorMatchPlugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Cli>/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy
        "$<TARGET_FILE:SvgEditorMatchPlugin>"
        "$<TARGET_FILE_DIR:Cli>/plugins/$<TARGET_FILE_NAME:SvgEditorMatchPlugin>")
