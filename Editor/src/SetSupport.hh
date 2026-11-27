#pragma once

#include <cstddef>

#include "Document.hh"
#include "Intent.hh"
#include "Outcome.hh"

namespace svg_editor::editor_set {

Outcome apply(Transaction& document, Id node, const SetX& intent);
Outcome apply(Transaction& document, Id node, const SetY& intent);
Outcome apply(Transaction& document, Id node, const SetW& intent);
Outcome apply(Transaction& document, Id node, const SetH& intent);
Outcome apply(Transaction& document, Id node, const SetCx& intent);
Outcome apply(Transaction& document, Id node, const SetCy& intent);
Outcome apply(Transaction& document, Id node, const SetR& intent);
Outcome apply(Transaction& document, Id node, const SetRx& intent);
Outcome apply(Transaction& document, Id node, const SetRy& intent);
Outcome apply(Transaction& document, Id node, const SetX1& intent);
Outcome apply(Transaction& document, Id node, const SetY1& intent);
Outcome apply(Transaction& document, Id node, const SetX2& intent);
Outcome apply(Transaction& document, Id node, const SetY2& intent);
Outcome apply(Transaction& document, Id node, const SetDx& intent);
Outcome apply(Transaction& document, Id node, const SetDy& intent);
Outcome apply(Transaction& document, Id node, const SetStrokeWidth& intent);
Outcome apply(Transaction& document, Id node, const SetWidth& intent);
Outcome apply(Transaction& document, Id node, const SetHeight& intent);
Outcome apply(Transaction& document, Id node, const SetStartOffset& intent);
Outcome apply(Transaction& document, Id node, const SetXmlns& intent);
Outcome apply(Transaction& document, Id node, const SetViewBox& intent);
Outcome apply(Transaction& document, Id node, const SetTextAnchor& intent);
Outcome apply(Transaction& document, Id node, const SetFontSize& intent);
Outcome apply(Transaction& document, Id node, const SetClass& intent);
Outcome apply(Transaction& document, Id node, const SetFill& intent);
Outcome apply(Transaction& document, Id node, const SetStroke& intent);
Outcome apply(Transaction& document, Id node, const SetOpacity& intent);
Outcome apply(Transaction& document, Id node, const SetTransform& intent);
Outcome apply(Transaction& document, Id node, const SetHref& intent);
Outcome apply(Transaction& document, Id node, const SetText& intent);
Outcome apply(Transaction& document, Id node, const SetContent& intent);
Outcome apply(Transaction& document, Id node, const SetPoints& intent);

}  // namespace svg_editor::editor_set
