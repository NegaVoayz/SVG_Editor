#include "svg_io_test_shared.hh"

int main() {
    using namespace svg_io_test;
    check_schema_and_xml();
    check_full_document();
    check_roundtrip();
    check_validation();
    check_name_assignment();
    check_transform_serialization();

    if (failures != 0) {
        std::printf("svg_io: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("svg_io: all checks passed\n");
    return 0;
}
