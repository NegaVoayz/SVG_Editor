#include "Command.hh"

namespace {

Request parse_save(const Words& words) {
    expect_between(words.size(), 1, 2, "save takes an optional '<file.svg>', and none means the file it was read from");
    svg_editor::operation::Save intent;
    if (words.size() == 2) intent.path = words[1];
    return svg_editor::operation::Operation{intent};
}

}  // namespace

void register_save_command(CoreCommandRegistry& commands) {
    commands.add_command("save", parse_save);
    commands.add_help(CommandSection::Context, 30,
                      "           save [file.svg]        write it, and the history starts over\n");
}
