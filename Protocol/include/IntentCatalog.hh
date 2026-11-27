#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <string_view>
#include <vector>

#include "Intent.hh"

namespace svg_editor::intent {

template<typename... Values>
struct TypeList {};

template<typename Left, typename Right>
struct concat_lists;

template<typename... Left, typename... Right>
struct concat_lists<TypeList<Left...>, TypeList<Right...>> {
    using type = TypeList<Left..., Right...>;
};

template<typename Left, typename Right>
using concat_lists_t = typename concat_lists<Left, Right>::type;

template<typename Value, typename... Values>
consteval bool contains(TypeList<Values...>*) {
    return (std::same_as<Value, Values> || ...);
}

template<typename Value, typename... Values>
consteval std::size_t index_of(TypeList<Values...>*) {
    static_assert(contains<Value>(static_cast<TypeList<Values...>*>(nullptr)),
                  "the intent is missing from its catalog");
    constexpr std::array<bool, sizeof...(Values)> matches{
        std::same_as<Value, Values>...};
    std::size_t index = 0;
    for (const bool match : matches) {
        if (match) return index;
        ++index;
    }
    return matches.size();
}

template<typename Value, typename List>
concept listed = contains<Value>(static_cast<List*>(nullptr));

using SetActions = TypeList<
    Set<edit_field::X>, Set<edit_field::Y>, Set<edit_field::W>,
    Set<edit_field::H>, Set<edit_field::Cx>, Set<edit_field::Cy>,
    Set<edit_field::R>, Set<edit_field::Rx>, Set<edit_field::Ry>,
    Set<edit_field::X1>, Set<edit_field::Y1>, Set<edit_field::X2>,
    Set<edit_field::Y2>, Set<edit_field::Dx>, Set<edit_field::Dy>,
    Set<edit_field::StrokeWidth>, Set<edit_field::Width>,
    Set<edit_field::Height>, Set<edit_field::StartOffset>,
    Set<edit_field::FontSize>, Set<edit_field::Xmlns>,
    Set<edit_field::Class>, Set<edit_field::Href>,
    Set<edit_field::Text>, Set<edit_field::Content>,
    Set<edit_field::Fill>, Set<edit_field::Stroke>,
    Set<edit_field::ViewBox>, Set<edit_field::TextAnchor>,
    Set<edit_field::Opacity>, Set<edit_field::Transform>,
    Set<edit_field::Points>>;

using TreeActions = TypeList<
    CreateRect, CreateCircle, CreateEllipse, CreateLine, CreatePolygon,
    CreateText, CreateGroup, CreateContainer, CreateTextContainer, Delete,
    Move, ScaleBy, Group, Ungroup, AddTo, Front, Back,
    Set<edit_field::X>, Set<edit_field::Y>, Set<edit_field::W>,
    Set<edit_field::H>, Set<edit_field::Cx>, Set<edit_field::Cy>,
    Set<edit_field::R>, Set<edit_field::Rx>, Set<edit_field::Ry>,
    Set<edit_field::X1>, Set<edit_field::Y1>, Set<edit_field::X2>,
    Set<edit_field::Y2>, Set<edit_field::Dx>, Set<edit_field::Dy>,
    Set<edit_field::StrokeWidth>, Set<edit_field::Width>,
    Set<edit_field::Height>, Set<edit_field::StartOffset>,
    Set<edit_field::FontSize>, Set<edit_field::Xmlns>,
    Set<edit_field::Class>, Set<edit_field::Href>,
    Set<edit_field::Text>, Set<edit_field::Content>,
    Set<edit_field::Fill>, Set<edit_field::Stroke>,
    Set<edit_field::ViewBox>, Set<edit_field::TextAnchor>,
    Set<edit_field::Opacity>, Set<edit_field::Transform>,
    Set<edit_field::Points>, SetModelKind>;

using ChangeActions = TypeList<
    CreateRect, CreateCircle, CreateEllipse, CreateLine, CreatePolygon,
    CreateText, CreateGroup, CreateContainer, CreateTextContainer, Delete,
    Move, ScaleBy, Group, Ungroup, AddTo, Front, Back,
    Set<edit_field::X>, Set<edit_field::Y>, Set<edit_field::W>,
    Set<edit_field::H>, Set<edit_field::Cx>, Set<edit_field::Cy>,
    Set<edit_field::R>, Set<edit_field::Rx>, Set<edit_field::Ry>,
    Set<edit_field::X1>, Set<edit_field::Y1>, Set<edit_field::X2>,
    Set<edit_field::Y2>, Set<edit_field::Dx>, Set<edit_field::Dy>,
    Set<edit_field::StrokeWidth>, Set<edit_field::Width>,
    Set<edit_field::Height>, Set<edit_field::StartOffset>,
    Set<edit_field::FontSize>, Set<edit_field::Xmlns>,
    Set<edit_field::Class>, Set<edit_field::Href>,
    Set<edit_field::Text>, Set<edit_field::Content>,
    Set<edit_field::Fill>, Set<edit_field::Stroke>,
    Set<edit_field::ViewBox>, Set<edit_field::TextAnchor>,
    Set<edit_field::Opacity>, Set<edit_field::Transform>,
    Set<edit_field::Points>, SetModelKind, SetCanvas, Undo, Redo, Checkout>;

using FlowReadActions = TypeList<ShowChildren, Show, HasChanged>;
using FlowActions = concat_lists_t<TreeActions, FlowReadActions>;
using ReadActions = TypeList<ShowChildren, Show, HasChanged, ShowHistory>;
using FileActions = TypeList<Init, Read, Save, ListDirectory>;
using HistoryActions = TypeList<Undo, Redo, Checkout>;
using AllActions = TypeList<
    CreateRect, CreateCircle, CreateEllipse, CreateLine, CreatePolygon,
    CreateText, CreateGroup, CreateContainer, CreateTextContainer, Delete,
    Move, ScaleBy, Group, Ungroup, AddTo, Front, Back,
    Set<edit_field::X>, Set<edit_field::Y>, Set<edit_field::W>,
    Set<edit_field::H>, Set<edit_field::Cx>, Set<edit_field::Cy>,
    Set<edit_field::R>, Set<edit_field::Rx>, Set<edit_field::Ry>,
    Set<edit_field::X1>, Set<edit_field::Y1>, Set<edit_field::X2>,
    Set<edit_field::Y2>, Set<edit_field::Dx>, Set<edit_field::Dy>,
    Set<edit_field::StrokeWidth>, Set<edit_field::Width>,
    Set<edit_field::Height>, Set<edit_field::StartOffset>,
    Set<edit_field::FontSize>, Set<edit_field::Xmlns>,
    Set<edit_field::Class>, Set<edit_field::Href>,
    Set<edit_field::Text>, Set<edit_field::Content>,
    Set<edit_field::Fill>, Set<edit_field::Stroke>,
    Set<edit_field::ViewBox>, Set<edit_field::TextAnchor>,
    Set<edit_field::Opacity>, Set<edit_field::Transform>,
    Set<edit_field::Points>, SetModelKind, SetCanvas, Undo, Redo, Checkout,
    ShowChildren, Show, HasChanged, ShowHistory, Init, Read, Save,
    ListDirectory>;

template<typename Value>
concept IntentLike = listed<Value, AllActions>;

template<typename Value>
concept ChangeIntent = listed<Value, ChangeActions>;

template<typename Value>
concept TreeIntent = listed<Value, TreeActions>;

template<typename Value>
concept ReadIntent = listed<Value, ReadActions>;

template<typename Value>
concept FlowReadIntent = listed<Value, FlowReadActions>;

template<typename Value>
concept FileIntent = listed<Value, FileActions>;

template<typename Value>
concept HistoryIntent = listed<Value, HistoryActions>;

template<typename Value>
concept HasNodeRef = requires(const Value& intent) {
    { intent.node } -> std::convertible_to<const NodeRef&>;
};

template<typename Value>
concept HasParentRef = requires(const Value& intent) {
    { intent.parent } -> std::convertible_to<const NodeRef&>;
};

template<typename Intent>
std::vector<NodeRef> node_refs(const Intent& intent)
    requires HasNodeRef<Intent>
{
    return {intent.node};
}

template<typename Intent>
std::vector<NodeRef> node_refs(const Intent& intent)
    requires HasParentRef<Intent> && (!HasNodeRef<Intent>)
{
    return {intent.parent};
}

inline std::vector<NodeRef> node_refs(const AddTo& intent) {
    return {intent.parent, intent.node};
}

inline std::vector<NodeRef> node_refs(const Group& intent) {
    return intent.nodes;
}

template<typename Intent>
std::vector<NodeRef> node_refs(const Intent&)
    requires (!HasNodeRef<Intent> && !HasParentRef<Intent>)
{
    return {};
}

}  // namespace svg_editor::intent
