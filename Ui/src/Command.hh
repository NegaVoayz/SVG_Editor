#pragma once

#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Read.hh"
#include "Syntax.hh"

// The frontend's command extension point. Core commands are compiled into the executable,
// but every one registers through the same table a future command plugin would use. The
// registry, not a translation unit's anonymous array, owns the vocabulary and help order.

namespace svg_editor::interpreter {
struct ParsedCommandView;
}

// Read commands use the IR flow but return a normal IR result. The composition root wraps
// this narrow callback in the plugin-facing UserReadFn without making every core command
// module depend on the full plugin/backend headers.
using CoreReadHandler = svg_editor::ir::Result (*)(
    svg_editor::interpreter::ParsedCommandView, svg_editor::ir::ReadFlow&);

enum class CommandSection {
    View,
    Change,
    Context,
};

struct CoreCommand {
    std::string name;
    Reader read = nullptr;
    CoreReadHandler read_flow = nullptr;
};

struct CoreHelpLine {
    CommandSection section;
    std::size_t order;
    std::string text;
};

class CoreCommandRegistry {
public:
    // Core composition is a programmer error, so duplicate or unnamed registrations are
    // rejected immediately instead of becoming a runtime routing ambiguity.
    void add_command(std::string_view name, Reader read);
    void add_read_command(std::string_view name, CoreReadHandler read_flow);
    void add_help(CommandSection section, std::size_t order, std::string text);

    [[nodiscard]] const CoreCommand* find(std::string_view name) const;
    [[nodiscard]] std::span<const CoreCommand> commands() const { return commands_; }
    [[nodiscard]] std::string usage() const;

private:
    struct StringHash {
        using is_transparent = void;

        [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
            return std::hash<std::string_view>{}(value);
        }
    };

    std::vector<CoreCommand> commands_;
    std::unordered_map<std::string, std::size_t, StringHash, std::equal_to<>>
        command_indices_;
    std::vector<CoreHelpLine> help_;
};

// One compiled command module. The central list calls every register function explicitly,
// which keeps initialization deterministic and makes the set of core plugins visible in one
// place without relying on static constructors.
struct CoreCommandPlugin {
    std::string_view name;
    void (*register_commands)(CoreCommandRegistry&);
};

[[nodiscard]] std::span<const CoreCommandPlugin> core_command_plugins();
[[nodiscard]] CoreCommandRegistry make_core_command_registry();
