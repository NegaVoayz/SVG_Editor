add_library(SvgEditorBasicPlugin MODULE
    Basic.cc
    BasicCommon.cc
    BasicCreate.cc
    BasicCreateCommands.cc
    BasicCreateIntents.cc
    BasicData.cc
    BasicOperations.cc
    BasicSet.cc
    BasicTypes.cc)
set_target_properties(SvgEditorBasicPlugin PROPERTIES
    PREFIX ""
    OUTPUT_NAME "basic")

target_link_libraries(SvgEditorBasicPlugin
    PRIVATE
        SvgEditor::PluginApi
        SvgEditor::Model
        SvgEditor::Warnings)

add_dependencies(Cli SvgEditorBasicPlugin)
add_custom_command(TARGET SvgEditorBasicPlugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Cli>/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy
        "$<TARGET_FILE:SvgEditorBasicPlugin>"
        "$<TARGET_FILE_DIR:Cli>/plugins/$<TARGET_FILE_NAME:SvgEditorBasicPlugin>")
