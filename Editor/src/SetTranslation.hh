#pragma once

#include "SetFields.hh"
#include "SetLengthGeometryFields.hh"
#include "SetLengthTextFields.hh"
#include "SetValueFields.hh"

template<svg_editor::edit_field::FieldLike Field>
Outcome Editor::handle(const Set<Field>& intent) {
    const std::expected<Id, Refusal> node = resolve(intent.node);
    if (!node) return refused(Kind::Change, node.error());
    return svg_editor::editor_set::FieldEdit<Field>::apply(
        transaction(), *node, intent);
}
