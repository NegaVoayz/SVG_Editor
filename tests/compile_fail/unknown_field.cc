#include "IntentCatalog.hh"

namespace {

struct UnknownField {
    static constexpr std::string_view name = "unknown-field";
    using value_type = int;
};

static_assert(svg_editor::intent::listed<Set<UnknownField>,
                                         svg_editor::intent::AllActions>,
              "UNKNOWN_FIELD_FALLBACK_MARKER");

}  // namespace
