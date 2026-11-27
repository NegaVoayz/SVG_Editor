#include "SetFields.hh"

namespace {

struct MissingEditorBinding {
    static constexpr std::string_view name = "missing-editor-binding";
    using value_type = int;
};

void apply_unbound(Transaction& transaction, Id node,
                   const Set<MissingEditorBinding>& intent) {
    svg_editor::editor_set::FieldEdit<MissingEditorBinding>::apply(
        transaction, node, intent);
}

}  // namespace
