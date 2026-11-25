#include "Command.hh"

namespace {

Request parse_front(const Words& words) {
    expect(words.size(), 2, "front takes '<id>'");
    return svg_editor::operation::Operation{
        svg_editor::operation::Front{reference_of(words[1])}};
}

}  // namespace

void register_front_command(CoreCommandRegistry& commands) {
    commands.add_command("front", parse_front);
    commands.add_help(CommandSection::Change, 80,
                      "           front <id> | back <id>   the ends of the child order, last child in front\n");
}
