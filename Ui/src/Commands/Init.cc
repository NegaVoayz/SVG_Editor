#include "Command.hh"

namespace {

Request parse_init(const Words& words) {
    expect_between(words.size(), 1, 3, "init takes an optional width and height, 800x600 by default");
    svg_editor::operation::Init intent;
    if (words.size() >= 2) intent.width = maybe_length_percentage(length_of(words[1]));
    if (words.size() == 3) intent.height = maybe_length_percentage(length_of(words[2]));
    return svg_editor::operation::Operation{intent};
}

}  // namespace

void register_init_command(CoreCommandRegistry& commands) {
    commands.add_command("init", parse_init);
    commands.add_help(CommandSection::Context, 10,
                      "  context  init [w] [h]           a fresh document, 800x600 by default\n");
}
