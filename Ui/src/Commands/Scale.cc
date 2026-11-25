#include "CommandSelectors.hh"
#include "Command.hh"

namespace {

Request parse_scale(const Words& words) {
    expect_between(words.size(), 3, 5, "scale takes '<id> <factor> [transform|params] [cascade|restrict]'");
    const CommandSelectors selectors = edit_selectors(words, 3, "scale");
    return svg_editor::operation::Operation{svg_editor::operation::ScaleBy{
        reference_of(words[1]), factor_of(words[2]), selectors.target, selectors.scope}};
}

}  // namespace

void register_scale_command(CoreCommandRegistry& commands) {
    commands.add_command("scale", parse_scale);
    commands.add_help(CommandSection::Change, 40,
                      "           scale <id> <factor> [transform|params] [cascade|restrict]\n"
                      "             params changes values directly; transform changes the node's transform\n"
                      "             defaults are params + cascade; a node with a transform uses its transform\n"
                      "             a leaf's cascade changes that leaf\n");
}
