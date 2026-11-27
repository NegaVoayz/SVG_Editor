# ADR-0001: Attribute Extension Contract

- Status: accepted
- Date: 2026-11-27

## Context

`set <id> <attribute> <value>` must support both ordinary SVG fields and domain-specific
properties on projected types. The earlier assignment sketch described a standalone
`AttributeHandler` with `handles` and `apply`, plus a fallback to the Phase-1 attribute
whitelist. That shape would introduce a second handler registry beside the existing
`(TypeId, OperationKind)` registry and would let one failed semantic handler fall
through to a different interpretation.

The later repository rules require one closed IR operation, direct IR-to-Intent
translation, and one selected semantic path.

## Decision

1. Every user `set` becomes the closed `ir::SetProperty` operation. Ui does not look up
   shape-specific attribute handlers.
2. The interpreter resolves the projected target and performs one lookup for
   `(TypeId, OperationKind::SetProperty)`.
3. A registration owns exactly one `SetProperty` handler for its type. Duplicate
   `(TypeId, SetProperty)` registrations are rejected during module staging.
4. The handler maps the user-facing attribute name to one concrete typed action such as
   `Set<edit_field::Fill>`, `Set<edit_field::X>`, or a plugin-owned field binding.
5. Basic handles ordinary SVG descriptors. Box and Match handle their virtual property
   vocabularies and may address owned backend children through typed intents.
6. A missing handler, unsupported attribute, invalid value, or failed nested intent is
   terminal. There is no fallback to `base_type`.
7. All intents emitted by one `set` share the outer command transaction. Success commits
   at most once; failure rolls back every field change and history entry.

`Set<Field>` carries a typed field descriptor and member pointer. `IntentCatalog` remains
a closed host inventory, while the plugin registration owns the mapping from its
frontend property vocabulary to those actions.

## Consequences

- A type that claims `SetProperty` must explicitly support or reject every reachable
  attribute. Silent fallback cannot hide a plugin-owned mismatch.
- Multiple handlers cannot race or compose implicitly for one attribute.
- Virtual types can give an existing name such as `fill` a different internal meaning
  without modifying the core attribute whitelist.
- The design intentionally supersedes the earlier Phase-1 fallback wording.

## Evidence

- `Plugins/Basic/BasicSet.cc` translates ordinary SVG attributes.
- `Plugins/Box/BoxProperties.cc` maps box `fill` and `label` to owned children.
- `Plugins/Match/MatchProperties.cc` maps match-specific properties and computed
  temperature.
- `Interpreter/include/InterpreterApi.hh` defines the type-operation registration.
- `tests/CMakeLists.txt` covers successful, unsupported and rollback paths.
