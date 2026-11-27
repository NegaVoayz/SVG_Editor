#include "BasicData.hh"

#include <array>
#include <functional>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "BasicCreateIntents.hh"
#include "BasicDescriptors.hh"

namespace svg_editor::basic_plugin {

namespace {

constexpr std::string_view plugin_id = "svg-editor.basic";

struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

template<typename T>
using StringMap =
    std::unordered_map<std::string_view, T, StringHash, std::equal_to<>>;
using CreateMap = StringMap<interpreter::CreateFunction>;
using FieldSet = std::unordered_set<std::string_view, StringHash, std::equal_to<>>;

const CreateMap& create_callbacks() {
    static const CreateMap values{
        {"svg:rect", &create_rect_intent},
        {"svg:circle", &create_circle_intent},
        {"svg:ellipse", &create_ellipse_intent},
        {"svg:line", &create_line_intent},
        {"svg:polygon", &create_polygon_intent},
        {"svg:text", &create_text_intent},
        {"svg:g", &create_group_intent},
        {"svg:defs", &create_defs_intent},
        {"svg:symbol", &create_symbol_intent},
        {"svg:switch", &create_switch_intent},
        {"svg:tspan", &create_span_intent},
        {"svg:textPath", &create_text_path_intent},
    };
    return values;
}

interpreter::CreateFunction create_callback(std::string_view type) {
    const auto found = create_callbacks().find(type);
    return found == create_callbacks().end() ? nullptr : found->second;
}

const StringMap<FieldSet>& fields() {
    static const FieldSet shape_common{"fill", "stroke", "stroke-width", "class", "opacity",
                                       "transform"};
    const auto with = [](std::initializer_list<std::string_view> own) {
        FieldSet result = shape_common;
        result.insert(own);
        return result;
    };
    static const StringMap<FieldSet> values{
        {"svg:svg", {"width", "height", "viewBox", "xmlns", "fill", "stroke",
                     "stroke-width", "class", "opacity", "transform"}},
        {"svg:g", {"fill", "stroke", "stroke-width", "class", "opacity", "transform"}},
        {"svg:defs", shape_common},
        {"svg:symbol", shape_common},
        {"svg:switch", shape_common},
        {"svg:rect", with({"x", "y", "w", "width", "h", "height"})},
        {"svg:circle", with({"cx", "cy", "r"})},
        {"svg:ellipse", with({"cx", "cy", "rx", "ry"})},
        {"svg:line", with({"x1", "y1", "x2", "y2"})},
        {"svg:polygon", with({"points"})},
        {"svg:text",
         with({"x", "y", "dx", "dy", "text-anchor", "font-size", "text", "content",
               "label"})},
        {"svg:tspan",
         with({"x", "y", "dx", "dy", "text-anchor", "font-size", "text", "content",
               "label"})},
        {"svg:textPath", with({"startOffset", "href", "text", "content", "label"})},
    };
    return values;
}

void register_group(interpreter::DataPluginSet& data,
                    const detail::DescriptorMap& group) {
    for (const auto& [type, descriptor] : group) {
        if (!data.add(interpreter::DataRegistration{
                std::string{plugin_id}, descriptor, {},
                nullptr, create_callback(type)})) {
            throw std::runtime_error("could not register SVG type " +
                                     std::string{type});
        }
    }
}

}  // namespace

const ir::TypeDescriptor* descriptor_of(std::string_view type) {
    for (const detail::DescriptorMap* group : detail::descriptor_groups()) {
        const auto found = group->find(type);
        if (found != group->end()) return &found->second;
    }
    return nullptr;
}

bool field_allowed(std::string_view type, std::string_view field) {
    const auto policy = fields().find(type);
    return policy != fields().end() && policy->second.contains(field);
}

void register_data(interpreter::DataPluginSet& data) {
    for (const detail::DescriptorMap* group : detail::descriptor_groups()) {
        register_group(data, *group);
    }
}

}  // namespace svg_editor::basic_plugin
