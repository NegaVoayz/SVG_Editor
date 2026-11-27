#include "BoxCommon.hh"

#include <algorithm>
#include <array>
#include <functional>
#include <span>
#include <utility>
#include <vector>

#include "../Common/StructuralIntent.hh"

namespace svg_editor::box_plugin {

namespace {

using plugin_detail::failure;
using plugin_detail::success;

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

bool box_arity(std::size_t count) { return count >= 6 && count <= 7; }

std::optional<std::array<LengthPercentage, 4>> box_geometry(
    std::span<const std::string> words, std::string& error) {
    return length_word(words[1], error).and_then(
        [&](const LengthPercentage& x) {
            return length_word(words[2], error).and_then(
                [&](const LengthPercentage& y) {
                    return length_word(words[3], error).and_then(
                        [&](const LengthPercentage& width) {
                            return length_word(words[4], error).transform(
                                [&](const LengthPercentage& height) {
                                    return std::array<LengthPercentage, 4>{
                                        x, y, width, height};
                                });
                        });
                });
        });
}

std::optional<BoxCreate> box_with_fill(BoxCreate box,
                                       std::span<const std::string> words,
                                       std::size_t count,
                                       std::string& error) {
    if (count != 7) return box;
    const std::optional<Color> fill = ir::parse_color(words[6]);
    if (!fill) {
        error = "cannot read '" + words[6] + "' as a fill";
        return std::nullopt;
    }
    box.fill = *fill;
    return box;
}

std::optional<BoxCreate> parse_arguments(std::span<const std::string> words,
                                         std::string& error) {
    const ParentArgument where = parent_argument(words);
    if (!box_arity(where.count)) {
        error = "create box takes '<id> <x> <y> <w> <h> \"label\" [fill] "
                "[in <gid>]'";
        return std::nullopt;
    }
    const std::optional<std::array<LengthPercentage, 4>> geometry =
        box_geometry(words, error);
    if (!geometry) return std::nullopt;
    BoxCreate box{words[0], (*geometry)[0], (*geometry)[1], (*geometry)[2],
                  (*geometry)[3], words[5], std::nullopt, where.parent,
                  where.named};
    return box_with_fill(std::move(box), words, where.count, error);
}

std::optional<ir::Result> run(ir::Flow& flow, ir::Operation operation) {
    ir::Result result = flow.execute(std::move(operation));
    if (!result.ok()) return result;
    return std::nullopt;
}

bool write_geometry(const BoxCreate& box,
                    interpreter::IntentFlow& intents) {
    const NodeRef rect{SvgIdRef{rect_id(box.id)}};
    const NodeRef label{SvgIdRef{label_id(box.id)}};
    const std::array writes{
        plugin_detail::write_field<edit_field::X>(intents, rect, box.x),
        plugin_detail::write_field<edit_field::Y>(intents, rect, box.y),
        plugin_detail::write_field<edit_field::W>(intents, rect, box.width),
        plugin_detail::write_field<edit_field::H>(intents, rect, box.height),
        plugin_detail::write_field<edit_field::X>(intents, label, box.x),
        plugin_detail::write_field<edit_field::Y>(intents, label, box.y),
        plugin_detail::write_field<edit_field::Content>(
            intents, label, box.label)};
    return std::ranges::all_of(writes, std::identity{});
}

bool write_fill(const BoxCreate& box,
                interpreter::IntentFlow& intents) {
    if (!box.fill) return true;
    const Paint paint{*box.fill};
    return plugin_detail::write_field<edit_field::Fill>(
               intents, NodeRef{SvgIdRef{rect_id(box.id)}}, paint);
}

std::optional<ir::Result> create_nodes(const BoxCreate& box, ir::Flow& flow) {
    const std::vector<ir::Operation> operations{
        ir::CreateNode{box.id, "svg:g", box.parent, box.parent_named},
        ir::CreateNode{rect_id(box.id), "svg:rect",
                       ir::EntityRef::named(box.id), true},
        ir::CreateNode{label_id(box.id), "svg:text",
                       ir::EntityRef::named(box.id), true},
    };
    for (const ir::Operation& operation : operations) {
        if (std::optional<ir::Result> failed = run(flow, operation)) {
            return failed;
        }
    }
    return std::nullopt;
}

bool write_box(const BoxCreate& box, interpreter::IntentFlow& intents) {
    const DataKind kind = *DataKind::parse("box");
    return intents.execute(SetModelKind{NodeRef{SvgIdRef{box.id}}, kind}).ok() &&
           write_geometry(box, intents) && write_fill(box, intents);
}

std::optional<ir::Result> build_box(const BoxCreate& box, ir::Flow& flow,
                                   interpreter::IntentFlow& intents) {
    if (std::optional<ir::Result> failed = create_nodes(box, flow)) {
        return failed;
    }
    if (!write_box(box, intents)) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the box construction");
    }
    return std::nullopt;
}

}  // namespace

interpreter::CommandResult create_box(interpreter::ParsedCommandView command,
                                      ir::Flow& flow,
                                      interpreter::IntentFlow& intents) {
    std::string error;
    const std::optional<BoxCreate> box =
        parse_arguments(command_arguments(command), error);
    if (!box) return failure(plugin_id, "parse", error);
    if (std::optional<ir::Result> failed = build_box(*box, flow, intents)) {
        return std::move(*failed);
    }
    return success("box", "box#" + box->id + " created");
}

}  // namespace svg_editor::box_plugin
