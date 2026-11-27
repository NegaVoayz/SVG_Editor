#pragma once

#include <array>
#include <concepts>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "EditAttributes.hh"
#include "EditSelectors.hh"
#include "History.hh"
#include "NodeRef.hh"
#include "SVGNode.hh"

struct CreateRect {
    std::string id;
    LengthPercentage x, y, width, height;
    std::optional<Color> fill;
    NodeRef parent = RootRef{};
    bool parent_named = false;
};
struct CreateCircle {
    std::string id;
    LengthPercentage cx, cy, r;
    std::optional<Color> fill;
    NodeRef parent = RootRef{};
    bool parent_named = false;
};
struct CreateEllipse {
    std::string id;
    LengthPercentage cx, cy, rx, ry;
    std::optional<Color> fill;
    NodeRef parent = RootRef{};
    bool parent_named = false;
};
struct CreateLine {
    std::string id;
    LengthPercentage x1, y1, x2, y2;
    std::optional<Color> stroke;
    NodeRef parent = RootRef{};
    bool parent_named = false;
};
struct CreatePolygon {
    std::string id;
    std::vector<Shape::Point> points;
    std::optional<Color> fill;
    NodeRef parent = RootRef{};
    bool parent_named = false;
};
struct CreateText {
    std::string id;
    LengthPercentage x, y;
    std::string content;
    NodeRef parent = RootRef{};
    bool parent_named = false;
};
struct CreateGroup {
    std::string id;
    NodeRef parent = RootRef{};
    bool parent_named = false;
};
struct CreateContainer {
    std::string id;
    Container::Kinds kind;
    NodeRef parent = RootRef{};
    bool parent_named = false;
};
struct CreateTextContainer {
    std::string id;
    Text::Kinds kind;
    NodeRef parent = RootRef{};
    bool parent_named = false;
};
struct Delete {
    NodeRef node;
};
struct Move {
    NodeRef node;
    LengthPercentage dx, dy;
    EditTarget target = EditTarget::Default;
    EditScope scope = EditScope::Default;
};
struct ScaleBy {
    NodeRef node;
    float factor;
    EditTarget target = EditTarget::Default;
    EditScope scope = EditScope::Default;
};
struct Group {
    std::string id;
    std::vector<NodeRef> nodes;
};
struct Ungroup {
    NodeRef node;
};
struct AddTo {
    NodeRef parent, node;
};
struct Front {
    NodeRef node;
};
struct Back {
    NodeRef node;
};
struct Undo {};
struct Redo {};
struct Checkout {
    CommitId commit;
    std::optional<std::size_t> limit = std::nullopt;
};
struct SetCanvas {
    MaybeLengthPercentage width, height;
};
struct Init {
    MaybeLengthPercentage width, height;
};
struct ShowChildren {
    NodeRef node;
};
struct Show {
    NodeRef node;
};
struct HasChanged {
    NodeRef node;
};
struct ShowHistory {
    std::optional<std::size_t> limit;
};
struct Read {
    std::string path;
};
struct Save {
    std::optional<std::string> path;
};
struct ListDirectory {};

#include "IntentCatalog.hh"
