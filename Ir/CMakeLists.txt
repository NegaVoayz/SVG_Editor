add_library(Ir
    src/Brief.cc
    src/OperationValues.cc
    src/Read.cc)
add_library(SvgEditor::Ir ALIAS Ir)

target_include_directories(Ir PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(Ir PUBLIC cxx_std_23)
target_link_libraries(Ir
    PUBLIC
        SvgEditor::Model
    PRIVATE
        SvgEditor::Warnings)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
