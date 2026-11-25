#include "Command.hh"

namespace {

Request parse_show(const Words& words) {
    expect(words.size(), 2, "show takes '<id>'");
    return svg_editor::operation::Operation{
        svg_editor::operation::Show{reference_of(words[1])}};
}

}  // namespace

void register_show_command(CoreCommandRegistry& commands) {
    commands.add_command("show", parse_show);
    commands.add_help(CommandSection::View, 20,
                      "           show <id>              one element's attributes and parent\n");
}
