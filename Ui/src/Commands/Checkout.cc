#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <system_error>

#include "Command.hh"

namespace {

bool whole_number(std::errc error, const char* end, std::string_view word) {
    return error == std::errc{} && end == word.data() + word.size();
}

CommitId read_commit(std::string_view word) {
    CommitId commit = 0;
    const auto [end, error] =
        std::from_chars(word.data(), word.data() + word.size(), commit);
    if (!whole_number(error, end, word) || commit == 0) {
        throw ParseFailed{"cannot read '" + std::string{word} +
                          "' as a commit id"};
    }
    return commit;
}

std::size_t read_limit(std::string_view word) {
    std::size_t limit = 0;
    const auto [end, error] =
        std::from_chars(word.data(), word.data() + word.size(), limit);
    if (!whole_number(error, end, word)) {
        throw ParseFailed{"cannot read '" + std::string{word} +
                          "' as a checkout timeline count"};
    }
    return limit;
}

Request parse_checkout(const Words& words) {
    expect_between(words.size(), 2, 3, "checkout takes '<commit>' and an optional timeline count");
    svg_editor::ir::Checkout intent{read_commit(words[1]), std::nullopt};
    if (words.size() == 3) intent.limit = read_limit(words[2]);
    return svg_editor::ir::Operation{intent};
}

}  // namespace

void register_checkout_command(CoreCommandRegistry& commands) {
    commands.add_command("checkout", parse_checkout);
    commands.add_help(CommandSection::Change, 100,
                      "           checkout <commit> [n]  move to a commit and show its timeline, 20 by default\n");
}
