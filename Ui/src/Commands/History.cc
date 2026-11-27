#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <system_error>

#include "Command.hh"

namespace {

std::size_t history_limit(std::string_view word) {
    std::size_t limit = 0;
    const auto [end, error] =
        std::from_chars(word.data(), word.data() + word.size(), limit);
    const bool parsed = error == std::errc{} && end == word.data() + word.size();
    if (!parsed) {
        throw ParseFailed{"cannot read '" + std::string{word} +
                          "' as a history count"};
    }
    return limit;
}

Request parse_history(const Words& words) {
    expect_between(words.size(), 1, 2, "history takes an optional count");
    svg_editor::ir::ShowHistory intent;
    if (words.size() == 2) intent.limit = history_limit(words[1]);
    return svg_editor::ir::Operation{intent};
}

}  // namespace

void register_history_command(CoreCommandRegistry& commands) {
    commands.add_command("history", parse_history);
    commands.add_help(CommandSection::View, 30,
                      "           history [n]            edits around HEAD, capped at 20 by default\n");
}
