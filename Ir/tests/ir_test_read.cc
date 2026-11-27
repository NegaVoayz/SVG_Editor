#include "ir_test_shared.hh"

namespace {

using namespace svg_editor;

void check_node_read() {
    ir_test::TraceFlow trace;
    const ir::Result result =
        ir::read_node(trace, ir::EntityRef::named("a"));
    CHECK(result.ok());
    CHECK((trace.operations ==
          std::vector<ir::OperationKind>{ir::OperationKind::ShowNode,
                                         ir::OperationKind::Brief}));
    CHECK((trace.raw_projection == std::vector<bool>{false, false}));
    const auto* view = std::get_if<ir::View>(&result.result);
    const auto* shown =
        view == nullptr ? nullptr : std::get_if<ir::NodeView>(view);
    CHECK(shown != nullptr && shown->brief == "brief<a>");
}

void check_tree_read() {
    ir_test::TraceFlow trace;
    const ir::Result result = ir::read_tree(trace);
    CHECK(result.ok());
    CHECK((trace.operations ==
          std::vector<ir::OperationKind>{
              ir::OperationKind::ShowNode, ir::OperationKind::Brief,
              ir::OperationKind::ShowChildren, ir::OperationKind::Brief,
              ir::OperationKind::ShowChildren, ir::OperationKind::Brief,
              ir::OperationKind::ShowChildren}));
    CHECK((trace.raw_projection ==
          std::vector<bool>{true, true, true, true, true, true, true}));
    const auto* view = std::get_if<ir::View>(&result.result);
    const auto* rows =
        view == nullptr ? nullptr : std::get_if<ir::TreeView>(view);
    CHECK(rows != nullptr && rows->rows.size() == 3);
    if (rows == nullptr || rows->rows.size() != 3) return;
    CHECK(rows->rows[0].brief == "brief<>");
    CHECK(rows->rows[1].brief == "brief<a>");
    CHECK(rows->rows[1].depth == 1);
    CHECK(rows->rows[2].brief == "brief<b>");
}

void check_directory_read() {
    const ir::Result directory{
        ir::ResultKind::View,
        ir::View{ir::DirectoryView{
            "C:/work",
            {{"docs", ir::DirectoryKind::Directory},
             {"demo.svg", ir::DirectoryKind::File}}}}};
    CHECK(directory.ok());
    const auto* view = std::get_if<ir::View>(&directory.result);
    const auto* listing =
        view == nullptr ? nullptr : std::get_if<ir::DirectoryView>(view);
    CHECK(listing != nullptr && listing->entries.size() == 2);
}

}  // namespace

void check_reads() {
    check_node_read();
    check_tree_read();
    check_directory_read();
}
