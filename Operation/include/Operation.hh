#pragma once

#include <string>
#include <optional>
#include <variant>
#include <vector>

#include "Intent.hh"
#include "Ir.hh"

// The operation half of the frontend/interpreter protocol. Core operations retain their
// complete typed payloads; a plugin-owned operation is an extension alternative rather
// than a new member of the backend Create variant.
namespace svg_editor::operation {

struct CreateBox {
    std::string id;
    LengthPercentage x, y, width, height;
    std::string label;
    std::optional<Color> fill;
    NodeRef parent = RootRef{};
    bool parent_named = false;
};

// A plugin operation carries one already-parsed word. Box creation is represented by the
// typed alternative above; this envelope leaves room for other operation plugins without
// changing the backend protocol.
struct Extension {
    std::string id;
    std::vector<std::string> words;
};

using Operation = std::variant<Intent, CreateBox, Extension>;

}  // namespace svg_editor::operation
