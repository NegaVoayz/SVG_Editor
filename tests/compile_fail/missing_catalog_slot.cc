#include "IntentCatalog.hh"

namespace {

struct MissingCatalogSlot {};

static_assert(svg_editor::intent::listed<MissingCatalogSlot,
                                         svg_editor::intent::AllActions>,
              "MISSING_CATALOG_SLOT_MARKER");

}  // namespace
