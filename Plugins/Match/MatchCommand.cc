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

struct ParentArgument {
    ir::EntityRef parent = ir::EntityRef::root();
    bool named = false;
    std::size_t count = 0;
};

bool has_parent_argument(std::span<const std::string> words) {
    return words.size() >= 2 && words[words.size() - 2] == "in";
}

ParentArgument parent_argument(std::span<const std::string> words) {
    ParentArgument result;
    result.count = words.size();
    if (!has_parent_argument(words)) return result;
    result.parent = words.back() == "/" ? ir::EntityRef::root()
                                        : ir::EntityRef::named(words.back());
    result.named = true;
    result.count -= 2;
    return result;
}

std::optional<LengthPercentage> length_word(std::string_view word,
                                            std::string& error) {
    const std::optional<LengthPercentage> parsed = ir::parse_length(word);
    if (!parsed) error = "cannot read '" + std::string{word} + "' as a length";
    return parsed;
}

std::optional<std::array<LengthPercentage, 2>> match_point(
    std::span<const std::string> words, std::string& error) {
    return length_word(words[1], error).and_then(
        [&](const LengthPercentage& x) {
            return length_word(words[2], error).transform(
                [&](const LengthPercentage& y) {
                    return std::array<LengthPercentage, 2>{x, y};
                });
        });
}

std::optional<MatchCreate> parse_arguments(
    std::span<const std::string> words, std::string& error) {
    const ParentArgument where = parent_argument(words);
    if (where.count != 3) {
        error = "create match takes '<id> <x> <y> [in <gid>]'";
        return std::nullopt;
    }
    const std::optional<std::array<LengthPercentage, 2>> point =
        match_point(words, error);
    if (!point) return std::nullopt;
    return MatchCreate{words[0], (*point)[0], (*point)[1], where.parent,
                       where.named};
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
