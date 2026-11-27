#include "IntentServices.hh"

namespace {

struct MissingIntentCallback {};
struct MissingCallbackState {};

static_assert(
    svg_editor::interpreter::intent_detail::StateCallbacks<
        MissingCallbackState, MissingIntentCallback>,
    "MISSING_INTENT_CALLBACK_MARKER");

}  // namespace
