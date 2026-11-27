#include "interpreter_box_test_shared.hh"

int main() {
    box_test::BoxFixture fixture;
    box_test::check_create(fixture);
    box_test::check_properties(fixture);
    box_test::check_structure(fixture);
    box_test::check_persistence(fixture);
    return box_test::failures == 0 ? 0 : 1;
}
