#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <system_error>

#include "Command.hh"

namespace {

Request parse_history(const Words& words) {
    expect_between(words.size(), 1, 2, "history takes an optional count");
    svg_editor::operation::ShowHistory intent;
    if (words.size() == 2) {
        std::size_t limit = 0;
        const std::string& word = words[1];
        const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), limit);
        if (error != std::errc{} || end != word.data() + word.size()) {
            throw ParseFailed{"cannot read '" + word + "' as a history count"};
        }
        intent.limit = limit;
    }
    return svg_editor::operation::Operation{intent};
}

}  // namespace

void register_history_command(CoreCommandRegistry& commands) {
    commands.add_command("history", parse_history);
    commands.add_help(CommandSection::View, 30,
                      "           history [n]            edits around HEAD, capped at 20 by default\n");
}
