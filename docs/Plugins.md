# Runtime Plugins and the Frontend IR

The frontend talks to the interpreter, not directly to the backend tree vocabulary:

```text
Ui -> Interpreter -> Planner -> Editor / FileSystem / Model
```

The interpreter has two independent frontend protocols. `Ir/` owns data: namespaced
type ids, entity ids, typed property values, schemas, tree and node views, reports,
history and zoom views, and failures. `Operation/` owns actions: frontend entity
references plus the complete core operation vocabulary. Neither protocol contains a
backend handle. Backend `Intent` values and tree transactions remain on the
interpreter/Planner side.

DLLs can extend both protocols. A data plugin projects an existing backend node into a
virtual frontend entity. An operation plugin parses new operation phrases and can
intercept core operations aimed at one of its types. The backend never stores the virtual
type; it keeps the original SVG nodes.

## ABI

The current ABI version is `5`. Plugins must use the host's C++23 compiler, standard
library, and process runtime. The ABI is versioned but is not stable across unrelated
compilers.

Every module exports:

```C++
extern "C" std::uint32_t svg_editor_plugin_abi_version();
```

It may export any combination of these independently staged registration functions:

```C++
extern "C" void svg_editor_register_commands(CommandSet&);
extern "C" void svg_editor_register_data(DataPluginSet&);
extern "C" void svg_editor_register_operations(OperationPluginSet&);
```

At least one registration function must exist. The loader calls every exported
registration function into temporary staging sets before publishing the module. If any
callback throws or any staged registration is malformed, the module is rejected and
earlier plugins remain available. Command names, help text, plugin ids, type ids,
schemas, and operation phrases are copied by the host; no DLL-defined C++ object remains
referenced after registration.

The loader rejects:

- a missing or mismatched ABI version;
- a module with no registration entry point;
- invalid plugin ids, type ids, property schemas, or operation phrases;
- attempts to replace a compiled core command or reserved create kind;
- duplicate registrations according to each registry's first-wins policy.

One module may contribute commands, data, and operations together. Registration is
atomic: a failed callback publishes none of the three.

## Data plugins

A data registration supplies an `ir::TypeDescriptor` and a projection callback:

```C++
struct DataRegistration {
    std::string plugin_id;
    ir::TypeDescriptor descriptor;
    ProjectFunction project;
};
```

The descriptor contains a stable namespaced type id such as `svg-editor.box`, a display
label such as `box`, and a property schema. A schema entry names one exported property
and its closed `ValueKind`: text, boolean, integer, number, length, paint, or transform.
No C++ variant alternative is added to the host for each DLL-defined type.

The project callback receives a backend anchor id and a guarded `BackendSession`. It
returns either no projection, so the next plugin or the standard SVG projector answers,
or a `ProjectedEntity` containing:

- a frontend entity id;
- its namespaced type, display name, typed properties, text, and transform;
- backend child ids hidden from every frontend view and target lookup.

The interpreter rebuilds all projections from the current backend tree for each frontend
query. There is no interpreter-maintained identity state. Undo, redo, checkout, save,
read, and process restart therefore reconstruct the same virtual entity from its backend
anchor.

Every ordinary SVG node also passes through a built-in projector. Shapes, containers, and
text become standard `svg:<kind>` frontend entities with typed properties. This means Ui
never renders a backend node payload.

## Operation plugins

An operation registration names a plugin, a frontend type id, an optional extension
declaration, an optional interceptor, and an optional plugin-property hook:

```C++
struct OperationRegistration {
    std::string plugin_id;
    std::string type_id;
    std::optional<ExtensionDeclaration> extension;
    InterceptFunction intercept;
    PropertyFunction set_property;
};
```

An extension declaration supplies an exact operation phrase, help text, a parser, and a
translator. Matching is deterministic and longest-prefix first. A registered phrase such
as `create box` is checked before core `create` parsing. Compiled create kinds
(`rect`, `circle`, `ellipse`, `line`, `polygon`, `text`, and `g`) are reserved and cannot
be replaced. The parser returns a generic `ExtensionOperation` carrying a frontend type
id, phrase, and typed argument words; it does not add a host variant.

For core operations, the interpreter first resolves the frontend entity named by the
operation and then asks the matching operation plugin for that type in plugin-load order.
A plugin returns one of four dispositions:

- `Pass`: use normal operation-to-backend translation.
- `Translate`: return one backend instruction or an atomic backend batch.
- `Refuse`: return a frontend `Failure` without touching the backend.
- `Report`: return a frontend `Report` for an operation that does not mutate the backend.

Translation is committed at most once. A `Translate` batch is applied through the Planner
as one transaction and one history entry. The plugin owns its history summary, and the
interpreter reprojects the resulting document before the frontend sees the report.

Frontend entity ids, not backend handles, are the protocol identity. Hidden projected
children cannot be targeted directly, including descendants of hidden children.

Ui carries every `set` as the same frontend `SetProperty` containing an entity id, a
property tag, and the value's original text. Neither the tag nor the value is classified
by the command parser. After resolving the target entity, the interpreter calls that
type's `set_property` hook with that assignment. The plugin decides whether the tag
belongs to it, parses the value according to its data schema, and returns the same
`PluginResult` dispositions as other operation callbacks. A `Pass` result sends the same
tag and value to the interpreter's core SVG translator. If no hook or core translation
claims it, the frontend gets a normal typed `unknown-attribute` failure.

## Command plugins

The command ABI returns `ir::Result` and receives an IR-only `PluginSession`:

```C++
ir::Result command(
    svg_editor::plugin::ParsedCommandView command,
    svg_editor::plugin::PluginSession& session);
```

`ParsedCommandView::words` contains the command name followed by tokenized arguments.
The view is valid only for the call.

`PluginSession` exposes:

```C++
bool has_document();
ir::TreeView tree();
std::optional<ir::Entity> entity(std::string_view id);
std::optional<ir::Entity> parent(std::string_view id);
ir::Result submit(const operation::Operation&);
```

Plugins read projected frontend entities and submit frontend operations. They do not
receive backend node payloads, backend views, `Intent`, backend handles, transactions, or
storage access.

## Discovery

The CLI resolves plugins from the `plugins` directory beside `svg-editor.exe`. This can be
overridden with `SVG_EDITOR_PLUGINS_DIR`, which is useful for testing deployments where
box or match is absent. A missing directory means no plugins.

DLLs are loaded in case-insensitive filename order. Modules stay loaded until process
shutdown; hot reload and explicit unload are not supported. Built-in command names win,
and the first successful DLL registration wins among duplicate runtime registrations.

The normal build places `stats.dll`, `box.dll`, and `match.dll` under:

```text
build/<preset>/Ui/plugins/
```

## The box plugin

`Plugins/Box` is the first dual data/operation plugin. It registers the namespaced type
`svg-editor.box` and the operation phrase `create box`.

The backend representation is always ordinary SVG:

```text
g#status data-kind="box"
  rect#status-rect
  text#status-label
```

The projector recognizes a group carrying `data-kind="box"`, uses the group's SVG id as
the frontend entity id, derives properties from `<id>-rect` and `<id>-label`, and hides
those owned children and their descendants. The frontend tree contains one `box`
entity; raw backend assertions can still find all three stored elements.

`create box <id> <x> <y> <w> <h> "<label>" [fill] [in <gid>]` translates to
`CreateGroup`, `SetModelKind`, `CreateRect`, and `CreateText` in one atomic backend
commit. `SetModelKind` is a backend-only tree operation; it is not part of the frontend
operation protocol.

The box's property hook uses the group as the durable anchor and maps every assignment to
concrete backend fields:

- `x`, `y`, `w`/`width`, and `h`/`height` update the outline rectangle.
- `text`, `content`, and `label` update the label text.
- `fill` updates both the group and outline.
- `move`, `scale`, `addto`, `front`, `back`, `delete`, and grouping use the group anchor.
- `transform`, `opacity`, `class`, stroke, and other group-level attributes use the group.
- Unsupported properties and `ungroup` return typed plugin failures without changing the
  backend.
- History, file, canvas, and zoom operations pass through normally.

A marked group is interpreted after an SVG read even if it was not created interactively.
If the box plugin is absent, `create box` is an unknown create kind and a marked group
renders through the standard projector as an ordinary `g` with its `data-kind` property
and visible children.

## The match plugin

`Plugins/Match` registers the frontend type `svg-editor.match`, the operation phrase
`create match`, and the same generic property hook used by every plugin type. Its backend
representation is:

```text
g#m data-kind="match"
  circle#m-head  r=1 fill=red
  rect#m-body    x=-0.5 y=-3 width=1 height=3 fill=yellow
```

The group carries the creation position as `translate(x y)`. The children stay in local
coordinates, so the circle remains centered on the anchor and the body rectangle runs
from the anchor upward by its length.

`create match <id> <x> <y> [in <gid>]` writes the group marker, group transform, circle,
and rectangle in one atomic commit. The projector exposes one `match` entity and hides
the two owned children. Its exported size properties are:

- `head-radius`: the red circle's radius;
- `body-length`: the yellow rectangle's height.

`set <id> head-radius <length>` updates the circle. `set <id> body-length <length>`
updates the rectangle's height and its negative top offset together. Both values must be
greater than zero; malformed or non-positive values return typed plugin failures without
committing. `class` and `opacity`, which the data descriptor also exports, go through the
same hook and update the group anchor. Move, scale, add-to, order, delete, grouping, and
ordinary views use the group anchor. `ungroup` is refused. SVG save/read reconstructs the
same virtual match.

## Stats

`stats` is a command-only plugin migrated to the IR session. It reads the frontend tree and
reports:

```text
stats
rect: 3  circle: 1  text: 2  (total 6, containers 1)
```

The root and character-data nodes are excluded. Containers are counted together and are
not included in `total`. Without a document, the command returns the normal no-document
failure.

## Tests

The plugin fixtures exercise command-only, data-only, operation-only, and combined DLLs;
ABI rejection; malformed registrations; registration and execution exceptions; duplicate
first-wins behavior; dynamic help; extension precedence; and IR command sessions.

`interpreter_box_test` covers one-commit creation, projection, hidden members, property
mapping, move and scale, add-to and grouping, front and back, delete, typed refusals,
undo/redo, save/read round trips, and a fresh interpreter reconstructing the same virtual
entity. `interpreter_match_test` does the same for match geometry, fixed colors,
`head-radius` and `body-length`, invalid sizes, and atomic derived-id collisions. CLI tests
cover loaded and absent behavior for both plugins. The `layering` check verifies that
plugin-specific phrases and type ids do not leak into host code.
