#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <system_error>

#include "Command.hh"

namespace {

Request parse_checkout(const Words& words) {
    expect_between(words.size(), 2, 3, "checkout takes '<commit>' and an optional timeline count");
    CommitId commit = 0;
    const std::string& word = words[1];
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), commit);
    if (error != std::errc{} || end != word.data() + word.size() || commit == 0) {
        throw ParseFailed{"cannot read '" + word + "' as a commit id"};
    }
    svg_editor::operation::Checkout intent{commit, std::nullopt};
    if (words.size() == 3) {
        std::size_t limit = 0;
        const std::string& count = words[2];
        const auto [count_end, count_error] =
            std::from_chars(count.data(), count.data() + count.size(), limit);
        if (count_error != std::errc{} || count_end != count.data() + count.size()) {
            throw ParseFailed{"cannot read '" + count + "' as a checkout timeline count"};
        }
        intent.limit = limit;
    }
    return svg_editor::operation::Operation{intent};
}

}  // namespace

void register_checkout_command(CoreCommandRegistry& commands) {
    commands.add_command("checkout", parse_checkout);
    commands.add_help(CommandSection::Change, 100,
                      "           checkout <commit> [n]  move to a commit and show its timeline, 20 by default\n");
}
