# The plugin API is header-only so a command DLL needs no host symbols. The runtime links
# the Planner and installs plain callbacks for the guarded sessions the DLL calls.
add_library(PluginApi INTERFACE)
add_library(SvgEditor::PluginApi ALIAS PluginApi)
target_include_directories(PluginApi INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(PluginApi INTERFACE cxx_std_23)
target_link_libraries(PluginApi
    INTERFACE
        SvgEditor::InterpreterApi
        SvgEditor::Model
        SvgEditor::Warnings)

add_library(Plugin
    src/Runtime.cc
    src/PluginRuntimeLoad.cc
    src/PluginRegistration.cc
    src/PluginConfig.cc)
add_library(SvgEditor::Plugin ALIAS Plugin)
target_link_libraries(Plugin
    PUBLIC
        SvgEditor::PluginApi
        SvgEditor::Interpreter
        SvgEditor::Planner
    PRIVATE
        SvgEditor::Warnings)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
