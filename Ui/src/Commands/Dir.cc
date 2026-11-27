#include "Command.hh"

namespace {

Request parse_dir(const Words& words) {
    expect(words.size(), 1, "dir takes no arguments");
    return svg_editor::ir::Operation{svg_editor::ir::ListDirectory{}};
}

}  // namespace

void register_dir_command(CoreCommandRegistry& commands) {
    commands.add_command("dir", parse_dir);
    commands.add_help(CommandSection::Context, 40,
                      "  context  dir                    list the current directory\n");
}
