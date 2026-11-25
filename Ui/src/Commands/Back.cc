#include "Command.hh"

namespace {

Request parse_back(const Words& words) {
    expect(words.size(), 2, "back takes '<id>'");
    return svg_editor::operation::Operation{
        svg_editor::operation::Back{reference_of(words[1])}};
}

}  // namespace

void register_back_command(CoreCommandRegistry& commands) {
    commands.add_command("back", parse_back);
}
