#include "Command.hh"

namespace {

Request parse_ungroup(const Words& words) {
    expect(words.size(), 2, "ungroup takes '<gid>'");
    return svg_editor::operation::Operation{
        svg_editor::operation::Ungroup{reference_of(words[1])}};
}

}  // namespace

void register_ungroup_command(CoreCommandRegistry& commands) {
    commands.add_command("ungroup", parse_ungroup);
}
