#include "MatchCommon.hh"

#include <algorithm>
#include <array>
#include <functional>
#include <span>
#include <utility>
#include <vector>

namespace svg_editor::match_plugin {

namespace {

using plugin_detail::failure;
using plugin_detail::success;
using plugin_detail::write_field;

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

std::optional<ir::Result> create_nodes(const MatchCreate& match, ir::Flow& flow) {
    const std::vector<ir::Operation> creation{
        ir::CreateNode{match.id, "svg:g", match.parent, match.parent_named},
        ir::CreateNode{head_id(match.id), "svg:circle",
                       ir::EntityRef::named(match.id), true},
        ir::CreateNode{body_id(match.id), "svg:rect",
                       ir::EntityRef::named(match.id), true},
    };
    for (const ir::Operation& operation : creation) {
        if (std::optional<ir::Result> failed = run(flow, operation)) {
            return failed;
        }
    }
    return std::nullopt;
}

bool write_match(const MatchCreate& match,
                 interpreter::IntentFlow& intents) {
    const NodeRef match_ref{SvgIdRef{match.id}};
    const NodeRef head_ref{SvgIdRef{head_id(match.id)}};
    const NodeRef body_ref{SvgIdRef{body_id(match.id)}};
    const DataKind kind = *DataKind::parse("match");
    const Color red{Color::Named{Color::NamedColorId::Red}};
    const Color yellow{Color::Named{Color::NamedColorId::Yellow}};
    const std::array writes{
        intents.execute(SetModelKind{match_ref, kind}).ok(),
        write_field<edit_field::Transform>(
            intents, match_ref, translated(match.x, match.y)),
        write_field<edit_field::Cx>(intents, head_ref, user_length(0.0F)),
        write_field<edit_field::Cy>(intents, head_ref, user_length(0.0F)),
        write_field<edit_field::R>(intents, head_ref, user_length(1.0F)),
        write_field<edit_field::Fill>(intents, head_ref, Paint{red}),
        write_field<edit_field::X>(intents, body_ref, user_length(-0.5F)),
        write_field<edit_field::Y>(intents, body_ref, user_length(-3.0F)),
        write_field<edit_field::W>(intents, body_ref, user_length(1.0F)),
        write_field<edit_field::H>(intents, body_ref, user_length(3.0F)),
        write_field<edit_field::Fill>(intents, body_ref, Paint{yellow})};
    return std::ranges::all_of(writes, std::identity{});
}

std::optional<ir::Result> build_match(const MatchCreate& match, ir::Flow& flow,
                                     interpreter::IntentFlow& intents) {
    if (std::optional<ir::Result> failed = create_nodes(match, flow)) {
        return failed;
    }
    if (!write_match(match, intents)) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the match construction");
    }
    return std::nullopt;
}

}  // namespace

interpreter::CommandResult create_match(interpreter::ParsedCommandView command,
                                        ir::Flow& flow,
                                        interpreter::IntentFlow& intents) {
    std::string error;
    const std::optional<MatchCreate> match =
        parse_arguments(command_arguments(command), error);
    if (!match) return failure(plugin_id, "parse", error);
    if (std::optional<ir::Result> failed = build_match(*match, flow, intents)) {
        return std::move(*failed);
    }
    return success("match", "match#" + match->id + " created");
}

}  // namespace svg_editor::match_plugin
