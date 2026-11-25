#include "Command.hh"

namespace {

Request parse_undo(const Words& words) {
    expect(words.size(), 1, "undo takes no operand");
    return svg_editor::operation::Operation{svg_editor::operation::Undo{}};
}

}  // namespace

void register_undo_command(CoreCommandRegistry& commands) {
    commands.add_command("undo", parse_undo);
    commands.add_help(CommandSection::Change, 90, "           undo | redo            one edit back or forward\n");
}
