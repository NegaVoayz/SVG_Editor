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

int main() {
    const std::array expected_names{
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
        std::string_view{"dir"},
    };

    CHECK(core_command_plugins().size() == 23);
    for (const CoreCommandPlugin& plugin : core_command_plugins()) {
        CHECK(!plugin.name.empty());
        CHECK(plugin.register_commands != nullptr);
    }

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

    const std::string help = commands.usage();
    for (const std::string_view name : expected_names) CHECK(help.find(name) != std::string::npos);
    CHECK(help.find("view") < help.find("change"));
    CHECK(help.find("change") < help.find("context"));

    bool duplicate_refused = false;
    try {
        CoreCommandRegistry duplicate;
        duplicate.add_command("same", commands.find("history")->read);
        duplicate.add_command("same", commands.find("history")->read);
    } catch (const std::invalid_argument&) {
        duplicate_refused = true;
    }
    CHECK(duplicate_refused);

    bool unnamed_refused = false;
    try {
        CoreCommandRegistry unnamed;
        unnamed.add_command("", commands.find("history")->read);
    } catch (const std::invalid_argument&) {
        unnamed_refused = true;
    }
    CHECK(unnamed_refused);

    bool readerless_refused = false;
    try {
        CoreCommandRegistry readerless;
        readerless.add_command("readerless", nullptr);
    } catch (const std::invalid_argument&) {
        readerless_refused = true;
    }
    CHECK(readerless_refused);

    bool read_handlerless_refused = false;
    try {
        CoreCommandRegistry read_handlerless;
        read_handlerless.add_read_command("read_handlerless", nullptr);
    } catch (const std::invalid_argument&) {
        read_handlerless_refused = true;
    }
    CHECK(read_handlerless_refused);

    return failures == 0 ? 0 : 1;
}
