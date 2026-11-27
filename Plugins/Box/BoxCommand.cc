#include "BoxCommon.hh"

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

}  // namespace

interpreter::CommandResult create_box(interpreter::ParsedCommandView command,
                                      ir::Flow& flow) {
    std::string error;
    const std::optional<BoxCreate> box =
        parse_arguments(command_arguments(command), error);
    if (!box) return failure(plugin_id, "parse", error);

    const std::vector<ir::Operation> operations{
        ir::CreateNode{box->id, "svg:g", box->parent, box->parent_named},
        ir::WriteProperty{{box->id, "data-kind"}, std::string{"box"}},
        ir::CreateNode{rect_id(box->id), "svg:rect",
                       ir::EntityRef::named(box->id), true},
        ir::WriteProperty{{rect_id(box->id), "x"}, box->x},
        ir::WriteProperty{{rect_id(box->id), "y"}, box->y},
        ir::WriteProperty{{rect_id(box->id), "w"}, box->width},
        ir::WriteProperty{{rect_id(box->id), "h"}, box->height},
        ir::CreateNode{label_id(box->id), "svg:text",
                       ir::EntityRef::named(box->id), true},
        ir::WriteProperty{{label_id(box->id), "x"}, box->x},
        ir::WriteProperty{{label_id(box->id), "y"}, box->y},
        ir::WriteProperty{{label_id(box->id), "content"}, box->label},
    };
    for (const ir::Operation& operation : operations) {
        if (std::optional<ir::Result> failed = run(flow, operation)) {
            return std::move(*failed);
        }
    }
    if (box->fill) {
        if (std::optional<ir::Result> failed = run(
                flow, ir::WriteProperty{{rect_id(box->id), "fill"},
                                        Paint{*box->fill}})) {
            return std::move(*failed);
        }
    }
    return success("box", "box#" + box->id + " created");
}

}  // namespace svg_editor::box_plugin
