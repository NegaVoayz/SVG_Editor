add_library(InterpreterApi INTERFACE)
add_library(SvgEditor::InterpreterApi ALIAS InterpreterApi)
target_include_directories(InterpreterApi INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(InterpreterApi INTERFACE cxx_std_23)
target_link_libraries(InterpreterApi
    INTERFACE
        SvgEditor::Ir
        SvgEditor::Protocol
        SvgEditor::Warnings)

add_library(Interpreter
    src/Commands.cc
    src/InterpreterDispatch.cc
    src/InterpreterRegistration.cc
    src/InterpreterProjection.cc
    src/InterpreterProjectionViews.cc
    src/InterpreterRawProjection.cc
    src/InterpreterProperties.cc
    src/InterpreterResults.cc
    src/InterpreterSessions.cc
    src/InterpreterTyped.cc
    src/PresentationEvent.cc
    src/PresentationEventText.cc
    src/PresentationRefusal.cc
    src/PresentationRefusalText.cc)
add_library(SvgEditor::Interpreter ALIAS Interpreter)
target_include_directories(Interpreter PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(Interpreter
    PUBLIC
        SvgEditor::InterpreterApi
        SvgEditor::Planner
    PRIVATE
        SvgEditor::Warnings)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
