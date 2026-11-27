#include "interpreter_match_test_shared.hh"

int main() {
    match_test::MatchFixture fixture;
    match_test::check_create(fixture);
    match_test::check_properties(fixture);
    match_test::check_structure_and_persistence(fixture);
    return match_test::failures == 0 ? 0 : 1;
}
