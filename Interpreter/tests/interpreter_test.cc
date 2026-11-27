#include "interpreter_test_shared.hh"

int main() {
    using namespace interpreter_test;
    check_directory();
    check_registration();
    check_selection();
    check_projection_failures();
    return failures == 0 ? 0 : 1;
}
