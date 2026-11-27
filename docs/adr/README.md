# Architecture Decision Records

These ADRs record decisions that are easy to misread from the code alone because the
repository previously contained rejected alternatives.

| ADR | status | decision |
| --- | --- | --- |
| [0001](0001-attribute-extension-contract.md) | accepted | Attribute behavior is owned by one plugin-registered `SetProperty` handler and translated directly into typed field actions. |
| [0002](0002-unknown-type-readback.md) | accepted | Unknown optional `data-kind` values stay raw SVG; a selected projector that fails is terminal. |
| [0003](0003-dirty-and-decorator-semantics.md) | accepted | Dirty markers derive from the retained MVCC predecessor, and decorators combine in deterministic registration order. |

The ADRs use the current repository vocabulary. Historical TypeScript-style names such
as `AttributeHandler` are mapped to the native C++ registration and flow types rather
than recreated as a second interface layer.
