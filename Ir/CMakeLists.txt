add_library(Ir INTERFACE)
add_library(SvgEditor::Ir ALIAS Ir)

target_include_directories(Ir INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(Ir INTERFACE cxx_std_23)
target_link_libraries(Ir
    INTERFACE
        SvgEditor::Model
        SvgEditor::Warnings)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
