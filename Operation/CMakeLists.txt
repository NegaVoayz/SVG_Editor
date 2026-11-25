add_library(Operation INTERFACE)
add_library(SvgEditor::Operation ALIAS Operation)

target_include_directories(Operation INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(Operation INTERFACE cxx_std_23)
target_link_libraries(Operation
    INTERFACE
        SvgEditor::Protocol
        SvgEditor::Ir
        SvgEditor::Warnings)
