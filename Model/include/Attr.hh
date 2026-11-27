#pragma once

#include <optional>
#include <string>

#include "BasicType.hh"
#include "Color.hh"
#include "SvgId.hh"
#include "Transform.hh"

struct IdentityAttr {
    std::string id;
    std::string class_;
};

struct PaintAttr {
    std::optional<Paint> fill;
    std::optional<Paint> stroke;
    MaybeLengthPercentage stroke_width;
    std::optional<float> opacity;
};

// The identity is the absence of a transform attribute, so a node version carries
// everything an undo snapshot needs.
struct TransformAttr {
    Transform transform{};
};

// The two ends of an element's child list. Each child keeps its own sibling links, so
// placing, moving, or removing a child writes only the links that change.
struct ChildAttr {
    Id first_child = no_id;
    Id last_child = no_id;
};
