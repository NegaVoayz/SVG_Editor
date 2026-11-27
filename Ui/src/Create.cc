#include "Create.hh"

#include <string>
#include <string_view>

#include "Command.hh"
#include "Quoting.hh"
#include "Syntax.hh"

namespace {

namespace op = svg_editor::ir;

}  // namespace

// Loaded operation DLLs are consulted before this fallback. It contains no element-kind
// table: when no DLL recognizes the phrase, it only explains that the kind is unavailable.
Request parse_create(const Words& words) {
    expect_least(words.size(), 3,
                 "create takes an element kind and an id: 'create rect box 0 0 10 10', or "
                 "'create g layer'");
    throw ParseFailed{"error: unknown shape type: " + quote_if_needed(words[1]) +
                      " (is the plugin loaded?)"};
}

void register_create_command(CoreCommandRegistry& commands) {
    commands.add_command("create", parse_create);
    commands.add_help(
        CommandSection::Change, 10,
        "  change   create <kind> <id> [values] [in <gid>]\n"
        "             element kinds are supplied by operation DLLs\n");
}
