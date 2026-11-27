# ADR-0002: Unknown Type Readback and Projection Failure

- Status: accepted
- Date: 2026-11-27

## Context

Projected types are stored as ordinary SVG groups with a durable `data-kind` marker.
The plugin that understands a marker is optional. A document must remain readable when
that plugin is absent, but a loaded projector that fails must not silently reinterpret
the same anchor as an unrelated type.

## Decision

- An unmarked SVG group uses the ordinary raw projection.
- A valid `data-kind` with no loaded projector also remains an ordinary SVG group. The
  marker and children are preserved for a later save/read or a session with the plugin
  loaded.
- An invalid `data-kind` spelling is a typed projection failure, not a downgrade.
- If a selector exists, exactly one projector is selected by hash lookup. Projector
  failure, exception, entity-id mismatch, schema violation, or an invalid owned child
  is terminal. No later projector and no raw fallback is attempted.
- Loading rejects a second registration that claims an already-owned `data-kind`.
- Duplicate SVG ids remain a document-level error. Degrading to a raw group does not
  make an otherwise invalid document acceptable.
- Saving a projected anchor writes the marked group and owned children as ordinary SVG,
  so raw readback remains possible without the plugin.

## Consequences

- Optional plugins can be removed without making existing files unreadable.
- A malformed document that names an installed type is rejected rather than partially
  projected, preserving the virtual type's invariants.
- Projection lookup cost is O(1) per anchored group and does not depend on plugin load
  order.

## Evidence

- `Interpreter/src/InterpreterProjectionViews.cc` performs one selector lookup and
  treats a selected projector failure as terminal.
- `Interpreter/include/InterpreterApi.hh` enforces globally unique selectors.
- `docs/Plugins.md` records the raw fallback and installed-type failure policy.
- `tests/CMakeLists.txt` includes marked-group, missing-plugin, malformed-projector and
  round-trip cases.
