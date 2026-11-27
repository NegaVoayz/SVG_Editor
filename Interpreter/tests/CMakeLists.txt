add_executable(interpreter_test
    interpreter_test.cc
    interpreter_test_registration.cc
    interpreter_test_projection.cc)
target_link_libraries(interpreter_test PRIVATE
    SvgEditor::Interpreter
    SvgEditor::Planner
    SvgEditor::Warnings)
add_test(NAME interpreter COMMAND interpreter_test)
