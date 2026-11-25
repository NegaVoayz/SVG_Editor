// The core command registry is the frontend extension point. These checks keep its
// composition deterministic and make duplicate or incomplete command modules visible.
#include <array>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <string_view>

#include "Command.hh"
#include "Create.hh"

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
    };

    CHECK(core_command_plugins().size() == 22);
    for (const CoreCommandPlugin& plugin : core_command_plugins()) {
        CHECK(!plugin.name.empty());
        CHECK(plugin.register_commands != nullptr);
    }

    const CoreCommandRegistry commands = make_core_command_registry();
    CHECK(commands.commands().size() == expected_names.size());
    for (const std::string_view name : expected_names) {
        const CoreCommand* command = commands.find(name);
        CHECK(command != nullptr);
        if (command != nullptr) CHECK(command->read != nullptr);
    }
    CHECK(commands.find("missing") == nullptr);

    const std::string help = commands.usage();
    for (const std::string_view name : expected_names) CHECK(help.find(name) != std::string::npos);
    CHECK(help.find("view") < help.find("change"));
    CHECK(help.find("change") < help.find("context"));

    std::string kinds;
    for (const std::string_view kind : element_kind_names()) {
        if (!kinds.empty()) kinds += " | ";
        kinds += kind;
    }
    CHECK(help.find("             " + kinds + "\n") != std::string::npos);

    bool duplicate_refused = false;
    try {
        CoreCommandRegistry duplicate;
        duplicate.add_command("same", commands.find("tree")->read);
        duplicate.add_command("same", commands.find("tree")->read);
    } catch (const std::invalid_argument&) {
        duplicate_refused = true;
    }
    CHECK(duplicate_refused);

    bool unnamed_refused = false;
    try {
        CoreCommandRegistry unnamed;
        unnamed.add_command("", commands.find("tree")->read);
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

    return failures == 0 ? 0 : 1;
}
