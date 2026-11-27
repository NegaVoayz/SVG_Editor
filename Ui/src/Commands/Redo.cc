#include "Command.hh"

namespace {

Request parse_redo(const Words& words) {
    expect(words.size(), 1, "redo takes no operand");
    return svg_editor::ir::Operation{svg_editor::ir::Redo{}};
}

}  // namespace

void register_redo_command(CoreCommandRegistry& commands) {
    commands.add_command("redo", parse_redo);
}
