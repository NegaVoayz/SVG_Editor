#include "Command.hh"

namespace {

Request parse_redo(const Words& words) {
    expect(words.size(), 1, "redo takes no operand");
    return svg_editor::operation::Operation{svg_editor::operation::Redo{}};
}

}  // namespace

void register_redo_command(CoreCommandRegistry& commands) {
    commands.add_command("redo", parse_redo);
}
