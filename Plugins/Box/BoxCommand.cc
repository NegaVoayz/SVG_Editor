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

std::optional<BoxCreate> parse_arguments(std::span<const std::string> words,
                                         std::string& error) {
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
    if (count < 6 || count > 7) {
        error = "create box takes '<id> <x> <y> <w> <h> \"label\" [fill] "
                "[in <gid>]'";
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
    const std::optional<LengthPercentage> width = length(words[3]);
    const std::optional<LengthPercentage> height = length(words[4]);
    if (!x || !y || !width || !height) return std::nullopt;

    BoxCreate box{words[0], *x, *y, *width, *height, words[5], std::nullopt,
                  parent, parent_named};
    if (count == 7) {
        std::optional<Color> fill = ir::parse_color(words[6]);
        if (!fill) {
            error = "cannot read '" + words[6] + "' as a fill";
            return std::nullopt;
        }
        box.fill = *fill;
    }
    return box;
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
