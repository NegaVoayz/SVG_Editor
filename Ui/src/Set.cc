// `set <id> <attribute> <value>`: both words travel unchanged. The interpreter offers the
// assignment to the target type's plugin and only then reads core SVG attribute syntax.
#include "Set.hh"

#include <string>

#include "Command.hh"

namespace {

namespace op = svg_editor::operation;

}  // namespace

Request parse_set(const Words& words) {
    expect(words.size(), 4, "set takes '<id> <attribute> <value>'");
    const op::EntityRef node = reference_of(words[1]);
    return op::Operation{op::SetProperty{node, words[2], words[3]}};
}

void register_set_command(CoreCommandRegistry& commands) {
    commands.add_command("set", parse_set);
    commands.add_help(CommandSection::Change, 50,
                      "           set <id> <attr> <value>   one attribute; id, parent and children are not attributes\n");
}
