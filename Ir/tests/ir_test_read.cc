#include "ir_test_shared.hh"

namespace {

using namespace svg_editor;

void check_node_read() {
    ir_test::TraceFlow trace;
    ir::ReadFlow flow{&trace, &ir_test::TraceFlow::callback};
    const ir::Result result =
        ir::read_node(flow, ir::EntityRef::named("a"));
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

const ir::TreeView* tree_rows(const ir::Result& result) {
    const auto* view = std::get_if<ir::View>(&result.result);
    if (view == nullptr) return nullptr;
    return std::get_if<ir::TreeView>(view);
}

void check_tree_read() {
    ir_test::TraceFlow trace;
    ir::ReadFlow flow{&trace, &ir_test::TraceFlow::callback};
    const ir::Result result = ir::read_tree(flow);
    CHECK(result.ok());
    CHECK((trace.operations ==
          std::vector<ir::OperationKind>{
              ir::OperationKind::ShowNode, ir::OperationKind::Brief,
              ir::OperationKind::ShowChildren, ir::OperationKind::Brief,
              ir::OperationKind::ShowChildren, ir::OperationKind::Brief,
              ir::OperationKind::ShowChildren}));
    CHECK((trace.raw_projection ==
          std::vector<bool>{true, true, true, true, true, true, true}));
    const ir::TreeView* rows = tree_rows(result);
    CHECK(rows != nullptr);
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
