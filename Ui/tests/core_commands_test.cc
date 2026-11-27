// The core command registry is the frontend extension point. These checks keep its
// composition deterministic and make duplicate or incomplete command modules visible.
#include <array>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <string_view>

#include "Command.hh"

namespace {

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

namespace {

constexpr auto expected_names = std::array{
        std::string_view{"tree"},
        std::string_view{"show"},
        std::string_view{"history"},
        std::string_view{"zoom"},
        std::string_view{"canvas"},
        std::string_view{"help"},
        std::string_view{"exit"},
        std::string_view{"quit"},
        std::string_view{"create"},
        std::string_view{"delete"},
        std::string_view{"move"},
        std::string_view{"scale"},
        std::string_view{"set"},
        std::string_view{"group"},
        std::string_view{"ungroup"},
        std::string_view{"addto"},
        std::string_view{"front"},
        std::string_view{"back"},
        std::string_view{"undo"},
        std::string_view{"redo"},
        std::string_view{"checkout"},
        std::string_view{"init"},
        std::string_view{"read"},
        std::string_view{"save"},
};

void check_plugins() {
    CHECK(core_command_plugins().size() == 22);
    for (const CoreCommandPlugin& plugin : core_command_plugins()) {
        CHECK(!plugin.name.empty());
        CHECK(plugin.register_commands != nullptr);
    }
}

void check_commands() {
    const CoreCommandRegistry commands = make_core_command_registry();
    CHECK(commands.commands().size() == expected_names.size());
    for (const std::string_view name : expected_names) {
        const CoreCommand* command = commands.find(name);
        CHECK(command != nullptr);
        if (command != nullptr) {
            CHECK(command->read != nullptr || command->read_flow != nullptr);
        }
    }
    CHECK(commands.find("missing") == nullptr);
}

void check_help() {
    const CoreCommandRegistry commands = make_core_command_registry();
    const std::string help = commands.usage();
    for (const std::string_view name : expected_names) CHECK(help.find(name) != std::string::npos);
    CHECK(help.find("view") < help.find("change"));
    CHECK(help.find("change") < help.find("context"));
}

template <typename AddCommand>
void check_refused(AddCommand add_command) {
    bool refused = false;
    try {
        CoreCommandRegistry commands;
        add_command(commands);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    CHECK(refused);
}

void check_invalid_commands(const CoreCommandRegistry& commands) {
    const CoreCommand* history = commands.find("history");
    check_refused([history](CoreCommandRegistry& registry) {
        registry.add_command("same", history->read);
        registry.add_command("same", history->read);
    });

    check_refused([history](CoreCommandRegistry& registry) {
        registry.add_command("", history->read);
    });

    check_refused([](CoreCommandRegistry& registry) {
        registry.add_command("readerless", nullptr);
    });

    check_refused([](CoreCommandRegistry& registry) {
        registry.add_read_command("read_handlerless", nullptr);
    });
}

}  // namespace

int main() {
    check_plugins();
    check_commands();
    check_help();
    check_invalid_commands(make_core_command_registry());

    return failures == 0 ? 0 : 1;
}
