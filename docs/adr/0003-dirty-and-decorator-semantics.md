# ADR-0003: Dirty State and Decorator Ordering

- Status: accepted
- Date: 2026-11-27

## Context

Tree rows may carry independently contributed suffixes such as `(box)`, `(match)`, and
`*`. The suffix state must be deterministic and must not introduce module-global plugin
state that can disagree with document history.

## Decision

- Dirty state means that the visible row has a retained predecessor in the current MVCC
  snapshot. A newly inserted row has no predecessor and is not marked immediately.
- `HasChanged` is a read-only core intent. It queries one backend row and returns a
  typed `ChangeView`; it does not remap a virtual type or include hidden children.
- Saving, reading, initialization, canvas checkpoints, and history clearing establish a
  new baseline. Returning to that baseline removes the star.
- `modified-star` is stateless and derives its output from `HasChanged`. It stores no
  dirty-id set and no module-global mutable state.
- A container row is marked when its own row changed or one direct child row changed.
  Ancestor propagation is intentionally one level and is not transitive.
- Registered brief contributors run in deterministic registration order. The interpreter
  trims fragments, drops empty output, and joins survivors with one space.
- With the default filename-order discovery, type-specific Basic/Box/Match fragments
  precede the global `modified-star`, so `*` is last. Configuration order can change
  contributor order, and the resulting text follows that declared order.

## Consequences

- Undo back to the saved baseline restores the exact non-star state.
- Newly created nodes do not receive a star until a later retained edit changes them.
- Deep descendant edits mark the immediate affected ancestors according to the stored
  row diffs, not every transitive container.
- The renderer and core do not know any decorator names; ordering is an interpreter
  composition rule.

## Evidence

- `Plugins/Star/Star.cc` derives the marker from `HasChanged` and direct children.
- `docs/Model.md` defines `has_previous_version` and retained-row semantics.
- `docs/Pipeline.md` defines brief registration and joining.
- `tests/CMakeLists.txt` covers the marker after save, an undo back to baseline, box
  labels, and the modified-text case.
