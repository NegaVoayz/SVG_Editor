#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Syntax.hh"

// The frontend's command extension point. Core commands are compiled into the executable,
// but every one registers through the same table a future command plugin would use. The
// registry, not a translation unit's anonymous array, owns the vocabulary and help order.

enum class CommandSection {
    View,
    Change,
    Context,
};

struct CoreCommand {
    std::string name;
    Reader read = nullptr;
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
    void add_help(CommandSection section, std::size_t order, std::string text);

    [[nodiscard]] const CoreCommand* find(std::string_view name) const;
    [[nodiscard]] std::span<const CoreCommand> commands() const { return commands_; }
    [[nodiscard]] std::string usage() const;

private:
    std::vector<CoreCommand> commands_;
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
