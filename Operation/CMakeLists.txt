add_library(Operation src/OperationValues.cc)
add_library(SvgEditor::Operation ALIAS Operation)

target_include_directories(Operation PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(Operation PUBLIC cxx_std_23)
target_link_libraries(Operation
    PUBLIC
        SvgEditor::Ir
    PRIVATE
        SvgEditor::Warnings)
