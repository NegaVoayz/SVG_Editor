#pragma once

#include <cstddef>
#include <span>
#include <string_view>

namespace svg_editor::basic_plugin {

struct TypeSpec {
    std::string_view id;
    std::string_view display_name;
    std::string_view phrase;
    std::string_view usage;
    std::span<const std::string_view> length_fields;
    std::size_t required = 1;
    std::size_t optional = 0;
    std::string_view paint;
    bool text = false;
};

extern const TypeSpec svg_type;
extern const TypeSpec rect_type;
extern const TypeSpec circle_type;
extern const TypeSpec ellipse_type;
extern const TypeSpec line_type;
extern const TypeSpec polygon_type;
extern const TypeSpec text_type;
extern const TypeSpec group_type;
extern const TypeSpec defs_type;
extern const TypeSpec symbol_type;
extern const TypeSpec switch_type;
extern const TypeSpec tspan_type;
extern const TypeSpec text_path_type;

}  // namespace svg_editor::basic_plugin
