#include "Command.hh"
#include "InterpreterApi.hh"
#include "Read.hh"

namespace {

svg_editor::ir::Result read_tree(
    svg_editor::interpreter::ParsedCommandView command,
    svg_editor::ir::ReadFlow& flow) {
    if (command.arguments().size() > 1) {
        return svg_editor::ir::Result{
            svg_editor::ir::ResultKind::Unknown,
            svg_editor::ir::Failure{
                "", "parse", "tree takes an optional '<id>'"}};
    }
    const svg_editor::ir::EntityRef root =
        command.arguments().empty()
            ? svg_editor::ir::EntityRef::root()
            : reference_of(command.arguments().front());
    return svg_editor::ir::read_tree(flow, root);
}

}  // namespace

void register_tree_command(CoreCommandRegistry& commands) {
    commands.add_read_command("tree", &read_tree);
    commands.add_help(CommandSection::View, 10,
                      "  view     tree [id]              the tree, the whole document by default\n");
}
