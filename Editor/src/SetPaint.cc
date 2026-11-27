#include "SetShared.hh"

#include <utility>

namespace svg_editor::editor_set {

Outcome apply(Transaction& document, Id node, const SetClass& intent) {
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        element.identity_attr.class_ = intent.value;
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetFill& intent) {
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        element.paint_attr.fill = intent.value;
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetStroke& intent) {
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        element.paint_attr.stroke = intent.value;
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetOpacity& intent) {
    if (std::optional<Refusal> problem = opacity_problem(intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        element.paint_attr.opacity = intent.value;
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetTransform& intent) {
    if (!is_finite(intent.value)) {
        return refused(Kind::Change, fault::NonFiniteValue{"transform"});
    }
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        element.transform_attr.transform = intent.value;
        return true;
    });
}

}  // namespace svg_editor::editor_set
