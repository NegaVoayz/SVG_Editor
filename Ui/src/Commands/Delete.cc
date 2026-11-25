#include "Command.hh"

namespace {

Request parse_delete(const Words& words) {
    expect(words.size(), 2, "delete takes '<id>'");
    return svg_editor::operation::Operation{
        svg_editor::operation::Delete{reference_of(words[1])}};
}

}  // namespace

void register_delete_command(CoreCommandRegistry& commands) {
    commands.add_command("delete", parse_delete);
    commands.add_help(CommandSection::Change, 20,
                      "           delete <id>            the node and its descendants\n");
}
