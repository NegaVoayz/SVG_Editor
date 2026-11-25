#include <cstddef>

#include "Command.hh"

namespace {

Request parse_group(const Words& words) {
    expect_least(words.size(), 3, "group takes '<newGid> <id> <id> ...': at least one node to put inside");
    svg_editor::operation::Group intent;
    intent.id = words[1];
    for (std::size_t index = 2; index < words.size(); ++index) intent.nodes.push_back(reference_of(words[index]));
    return svg_editor::operation::Operation{intent};
}

}  // namespace

void register_group_command(CoreCommandRegistry& commands) {
    commands.add_command("group", parse_group);
    // The three tree-structure commands share one documented row.
    commands.add_help(CommandSection::Change, 60,
                      "           group <newGid> <id> <id> ... | ungroup <gid> | addto <gid> <id>\n");
}
