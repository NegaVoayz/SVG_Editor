# SVG Editor Pipeline

One line of text travels through two deliberately different vocabularies:

```text
Ui
  frontend Operation
Interpreter
  backend Intent / TreeChangeIntent
Planner -> Editor / FileSystem / Model
  backend Outcome
Interpreter
  frontend Result containing IR data, reports, or failures
Ui
```

The frontend never names a backend handle, node payload, backend view, or backend
outcome. The interpreter is the only layer that speaks both vocabularies.

## Separate data and operations

`Ir/` is the data protocol. It contains:

- namespaced `TypeId` and `EntityId`;
- a closed typed property value and `ValueKind`;
- `TypeDescriptor`, `PropertySchema`, `Entity`, `TreeView`, and `NodeView`;
- `Report`, `Failure`, history and zoom views, plugin text, and `Result`.

Property values are text, boolean, integer, number, length, paint, or transform. A type
descriptor declares the properties and their value kinds. Validation rejects malformed
type ids, duplicate or invalid schema entries, undeclared entity properties, duplicate
properties, and values of the wrong kind.

`Operation/` is the action protocol. It contains frontend `EntityRef`, core operations
such as create, delete, move, scale, group, add-to, front, back, set, undo, redo,
checkout, canvas, tree, show, history, zoom, read, and save, plus a generic
`ExtensionOperation`. Every `set` is the same `SetProperty` carrying an entity id, a
property tag, and its unclassified value spelling. Ui never decides whether a tag is core
or plugin-owned and never parses its value.

The two protocols are separate CMake targets. `Operation` depends on `Ir`, not the
reverse, because operations carry frontend entity identities and views/results use the
data vocabulary.

The backend still has `Protocol/`: `Intent`, `TreeChangeIntent`, `View`, `Event`,
`Refusal`, and `Outcome`. Those types stay at or below the interpreter/Planner boundary.

## Interpreter execution

For a core frontend operation the interpreter:

1. Translates frontend entity ids to backend `NodeRef` values.
2. Rebuilds the current projection index.
3. Rejects targets hidden by a data plugin.
4. Finds the target's frontend type and matching operation plugins in load order.
5. For `SetProperty`, gives every matching type plugin the same tag/value assignment
   before parsing it as a core SVG attribute.
6. Accepts the first plugin answer that is not `Pass`.
7. Falls back to the built-in operation-to-backend translation.
8. Executes the result through Planner.
9. Converts backend views, events, history, zoom, text, and refusals into frontend IR.

A plugin answer is one of:

- `Pass`: continue normal translation;
- `Translate`: apply one typed backend instruction or an atomic backend batch;
- `Refuse`: return an IR failure without touching the backend;
- `Report`: return an IR report for an operation that does not mutate the backend.

`Translate` is executed as at most one transaction. A plug-in can create or edit several
backend nodes in one commit and supply the history summary the frontend later sees.

## Extension operations

An operation plugin can declare an exact phrase such as `create box`. The declaration
contains help text plus a parser and translator. Matching uses the longest registered
prefix, so `create box` is checked before the core `create` grammar.

The parser returns a generic `ExtensionOperation` with a type id, phrase, and argument
words. There is no C++ variant alternative per DLL. Compiled create kinds remain
reserved, and the loader rejects a phrase that tries to replace one.

Command help merges core help and extension help. Unknown create kinds are still handled
by the core parser, which is why `create box` is unknown when its plugin is absent.

## Backend dispatch

Below the interpreter, dispatch follows the existing typed backend shapes.

The Planner routes a backend `Intent` to:

- viewing through Model or the configurable tree projector;
- changing through Editor;
- file and context work through FileSystem;
- history navigation through Editor and Model checkouts;
- display-only zoom through Planner-owned state.

The Editor and FileSystem use `variant + std::visit + handle<T>`. A new backend intent
without a route reaches an intentional `static_assert`; there is no silent default.
Editor changes are transactions committed once, or not at all when a refusal or
exception occurs.

The backend outcomes carry structured data rather than prose:

- `View` for reads;
- `Event` for successful changes;
- `Refusal` for a typed reason nothing changed.

The interpreter translates those into IR reports and failures. `Ui/src/Rendering.cc` is
the only layer that turns IR into English.

## Core instructions

| instruction | frontend operation | backend owner |
| --- | --- | --- |
| `tree [id]` | `ShowTree` | Planner/Model |
| `show <id>` | `Show` | Planner/Model |
| `history [n]` | `ShowHistory` | Editor history |
| `zoom <factor>` | `Zoom` | Planner view state |
| `canvas <w> [h]` | `SetCanvas` | Editor/Model baseline |
| `create rect ...` | `CreateRect` | Editor transaction |
| `create circle ...` | `CreateCircle` | Editor transaction |
| `create ellipse ...` | `CreateEllipse` | Editor transaction |
| `create line ...` | `CreateLine` | Editor transaction |
| `create polygon ...` | `CreatePolygon` | Editor transaction |
| `create text ...` | `CreateText` | Editor transaction |
| `create g ...` | `CreateGroup` | Editor transaction |
| `create box ...` | `ExtensionOperation` | box operation plugin |
| `create match ...` | `ExtensionOperation` | match operation plugin |
| `delete <id>` | `Delete` | Editor transaction |
| `move <id> ...` | `Move` | Editor transaction |
| `scale <id> ...` | `ScaleBy` | Editor transaction |
| `set <id> <attribute> <value>` | generic `SetProperty` | target operation plugin, then core attribute translation |
| `group ...` | `Group` | Editor transaction |
| `ungroup ...` | `Ungroup` | Editor transaction |
| `addto ...` | `AddTo` | Editor transaction |
| `front` / `back` | `Front` / `Back` | Editor transaction |
| `undo` / `redo` | `Undo` / `Redo` | Editor history |
| `checkout ...` | `Checkout` | Editor history |
| `init`, `read`, `save` | file operations | FileSystem/Model |

Every core create accepts `in <gid>`. Without it, the new element is the last root child.
A node is named by its SVG id; `/` or `svg` names the root. Backend handles never enter
the frontend operation language.

## Data projection

Every backend SVG node gets a standard frontend projection. Shapes, containers, and text
become standard `svg:<kind>` entities with typed properties. This keeps ordinary SVG data
inside the same IR path as plugin-defined entities.

A data plugin may replace that projection for an anchor node. It returns a virtual
entity and a list of hidden backend children. Plugin order is deterministic. A hidden
child and all of its descendants are removed from frontend tree views and cannot be
resolved as operation targets. The fallback standard projection still has access to the
generic group property `data-kind`.

Projection is recomputed after every query and every backend document change. Undo, redo,
checkout, save, read, and restart do not preserve a separate frontend model, so they
cannot leave virtual identity state behind.

## The box

`Plugins/Box` is the first data and operation plugin:

```text
g#status data-kind="box"
  rect#status-rect
  text#status-label
```

The frontend sees one `svg-editor.box` entity with id `status`; the rectangle and label
are hidden. `create box` writes the four backend edits
`CreateGroup`, `SetModelKind`, `CreateRect`, and `CreateText` in one atomic commit.
`SetModelKind` is backend-only and is not in the frontend operation protocol.

Box property assignments reach one plugin hook, which maps each tag and value to concrete
backend fields:

- outline: `x`, `y`, `w`/`width`, `h`/`height`;
- label: `text`/`content`/`label`;
- fill: group and outline;
- structure: move, scale, add-to, front, back, delete, group;
- group attributes: transform, opacity, class, stroke;
- pass-through: history, file, canvas, zoom;
- refusal: unsupported properties and ungroup.

If an SVG contains a marked group but no label, the box is still projected with the
properties it has. A label edit returns a typed plugin failure, while a fill edit can
still update the available group and outline. Without the box plugin, `create box` is an
unknown shape kind and a marked group is an ordinary visible `g`.

## The match

`Plugins/Match` projects this backend anchor as one `svg-editor.match` entity:

```text
g#m data-kind="match" transform="translate(10 20)"
  circle#m-head  cx=0 cy=0 r=1 fill=red
  rect#m-body    x=-0.5 y=-3 width=1 height=3 fill=yellow
```

`create match m 10 20` writes the group, marker, transform, circle, and rectangle in one
commit. The two children are hidden from frontend tree, show, and target resolution. The
visible entity has two plugin-owned size properties:

- `head-radius`: red circle radius, default `1`;
- `body-length`: yellow rectangle height, default `3`.

`set m head-radius R` changes only the circle. `set m body-length L` changes both the
rectangle height and its negative top edge so the bottom remains at the group anchor.
The same hook handles the match's ordinary `class` and `opacity` properties, so exported
data properties do not have a separate operation path. Both sizes must be greater than
zero. Unknown properties, ungroup, and malformed values return typed plugin failures.
Move, scale, delete, grouping, ordering, add-to, history, file,
canvas, and zoom use the same generic operations as other virtual entities.

## Runtime commands

A DLL may export command, data, and operation registrations independently. The loader
stages all of them before publishing any. Command callbacks receive an IR-only
`PluginSession`:

```C++
ir::TreeView tree();
std::optional<ir::Entity> entity(std::string_view id);
std::optional<ir::Entity> parent(std::string_view id);
ir::Result submit(const operation::Operation&);
```

This is the supported plugin-facing API. Command plugins do not dispatch backend
intents or construct backend transactions. Their requests re-enter the interpreter as
frontend operations.

The ABI is `5`. Plugins link `SvgEditor::PluginApi`, use the same toolchain as the host,
and are loaded from the executable-adjacent `plugins` directory. Registration
exceptions, bad ABI versions, malformed schemas, invalid ids, and reserved operation
phrases reject the current module without unloading or corrupting earlier plugins.

See [Plugins.md](Plugins.md) for the full registration and projection API.

## Rendering

IR rendering is generic. Ui does not know plugin-owned types or read backend DOM payloads. It
renders:

- tree rows from `ir::TreeView`;
- one entity and optional parent from `ir::NodeView`;
- history and zoom views;
- text reports;
- typed failures.

A plugin failure is rendered as:

```text
error: plugin "<plugin-id>": <message>
```

The owner, failure code, result kind, and message remain available to a graphical
frontend; the CLI only chooses the sentence form.

## Session example

```text
svg> init
canvas 800x600 created
svg> create box status 10 20 120 40 "Ready" #00ff00
box#status created
svg> tree
svg (800 x 600 user units)
└── box#status  x=10 y=20 w=120 h=40 fill=#00ff00 label=Ready
svg> set status content "Updated"
box#status updated: text="Updated"
svg> show status-rect
error: no such shape: status-rect
```

The SVG file still contains the group, rectangle, label text, and marker. The frontend
tree contains neither hidden child id.

## History and failures

History and undo/redo are backend-owned. The interpreter snapshots their visible reports
and reprojects the current backend tree after every checkout. A plugin summary becomes
the report for the commit it created, including when undo or redo replays that commit.

The frontend failure vocabulary covers ordinary backend refusals plus plugin failures.
Backend exception text never becomes a separate frontend protocol type. Parse,
translation, projection, and command exceptions are contained at the plugin boundary and
returned as typed failures. A failure never commits a partial tree change.
