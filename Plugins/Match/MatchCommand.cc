#include "MatchCommon.hh"

#include <span>
#include <utility>
#include <vector>

namespace svg_editor::match_plugin {

namespace {

using plugin_detail::failure;
using plugin_detail::success;

std::span<const std::string> command_arguments(
    interpreter::ParsedCommandView command) {
    const std::span<const std::string> arguments = command.arguments();
    return arguments.empty() ? arguments : arguments.subspan(1);
}

std::optional<MatchCreate> parse_arguments(
    std::span<const std::string> words, std::string& error) {
    std::size_t count = words.size();
    ir::EntityRef parent = ir::EntityRef::root();
    bool parent_named = false;
    if (count >= 2 && words[count - 2] == "in") {
        parent = words.back() == "/"
                     ? ir::EntityRef::root()
                     : ir::EntityRef::named(words.back());
        parent_named = true;
        count -= 2;
    }
    if (count != 3) {
        error = "create match takes '<id> <x> <y> [in <gid>]'";
        return std::nullopt;
    }
    const auto length = [&](std::string_view word)
        -> std::optional<LengthPercentage> {
        const std::optional<LengthPercentage> parsed = ir::parse_length(word);
        if (!parsed) error = "cannot read '" + std::string{word} + "' as a length";
        return parsed;
    };
    const std::optional<LengthPercentage> x = length(words[1]);
    const std::optional<LengthPercentage> y = length(words[2]);
    if (!x || !y) return std::nullopt;
    return MatchCreate{words[0], *x, *y, parent, parent_named};
}

std::optional<ir::Result> run(ir::Flow& flow, ir::Operation operation) {
    ir::Result result = flow.execute(std::move(operation));
    if (!result.ok()) return result;
    return std::nullopt;
}

}  // namespace

interpreter::CommandResult create_match(interpreter::ParsedCommandView command,
                                        ir::Flow& flow) {
    std::string error;
    const std::optional<MatchCreate> match =
        parse_arguments(command_arguments(command), error);
    if (!match) return failure(plugin_id, "parse", error);

    const Color red{Color::Named{Color::NamedColorId::Red}};
    const Color yellow{Color::Named{Color::NamedColorId::Yellow}};
    const std::vector<ir::Operation> operations{
        ir::CreateNode{match->id, "svg:g", match->parent, match->parent_named},
        ir::WriteProperty{{match->id, "data-kind"}, std::string{"match"}},
        ir::WriteProperty{{match->id, "transform"},
                          translated(match->x, match->y)},
        ir::CreateNode{head_id(match->id), "svg:circle",
                       ir::EntityRef::named(match->id), true},
        ir::WriteProperty{{head_id(match->id), "cx"}, user_length(0.0F)},
        ir::WriteProperty{{head_id(match->id), "cy"}, user_length(0.0F)},
        ir::WriteProperty{{head_id(match->id), "r"}, user_length(1.0F)},
        ir::WriteProperty{{head_id(match->id), "fill"}, Paint{red}},
        ir::CreateNode{body_id(match->id), "svg:rect",
                       ir::EntityRef::named(match->id), true},
        ir::WriteProperty{{body_id(match->id), "x"}, user_length(-0.5F)},
        ir::WriteProperty{{body_id(match->id), "y"}, user_length(-3.0F)},
        ir::WriteProperty{{body_id(match->id), "w"}, user_length(1.0F)},
        ir::WriteProperty{{body_id(match->id), "h"}, user_length(3.0F)},
        ir::WriteProperty{{body_id(match->id), "fill"}, Paint{yellow}},
    };
    for (const ir::Operation& operation : operations) {
        if (std::optional<ir::Result> failed = run(flow, operation)) {
            return std::move(*failed);
        }
    }
    return success("match", "match#" + match->id + " created");
}

}  // namespace svg_editor::match_plugin
