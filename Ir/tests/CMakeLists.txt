add_executable(ir_test
    ir_test.cc
    ir_test_read.cc)
target_link_libraries(ir_test PRIVATE SvgEditor::Ir SvgEditor::Warnings)
add_test(NAME ir COMMAND ir_test)
