# SVG Editor Pipeline

The frontend has three deliberately different kinds of extensibility:

```text
open UserCommand
  -> closed ir::Operation
  -> open type-specific interpretation
  -> closed backend Intent
  -> Planner / Editor / FileSystem / Model
```

A user command may emit any number of IR operations. The IR vocabulary itself is
closed: plugins cannot add an operation alternative or change the dynamic meaning of
an operation. A type plugin extends only how one already-defined operation is
interpreted for one registered `TypeId`.

The interpreter is the only component that understands both vocabularies. It owns
command transactions, projection, target resolution, type-handler dispatch, and the
translation from backend `Outcome` back to `ir::Result`.

## Closed IR

`Ir/` owns the frontend protocol:

- `TypeId`, `EntityId`, and frontend references;
- the closed `ir::Operation` variant;
- typed property values, schemas, projected entities, views, reports, failures, and
  results;
- `ir::Flow` for command handlers and `ir::ReadFlow` for read-only command handlers.

Every operation declares its routing facts in its own type:

```C++
struct Move {
    static constexpr OperationKind kind = OperationKind::Move;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Node;
    // ...
};
```

`ir::operation_kind`, `ir::operation_access`, and `ir::operation_level` are one-line
visitors over those constants. There is no `OperationRoute`, `DispatchTarget`, or
`route()` function to maintain separately.

`OperationKind` is the stable identity of an operation family. It is used in three
places:

- the core interpreter's finite dispatch;
- the `(TypeId, OperationKind)` type-handler registry key;
- the versioned plugin ABI.

It does not carry a target, access/level policy, or plugin extension payload.

The closed variant is:

```C++
using Operation =
    std::variant<CreateNode, Delete, Move, ScaleBy, Group, Ungroup, AddTo,
                 Front, Back, SetProperty, ReadProperty, Undo,
                 Redo, Checkout, SetCanvas, Init, Show, ShowChildren,
                 ShowHistory, Read, Save, HasChanged, Brief>;
```

There is no `ExtensionOperation` and no extension parser in the host. Adding a
user-facing command does not require adding an IR alternative.

The references stop at the same resource boundary:

| reference | level | meaning |
| --- | --- | --- |
| `FileRef` | file | a path |
| `TreeRef` | tree | a tree root |
| `NodeRef` | node | one frontend entity |
| `PropertyRef` | property | an entity id and property name |

A compact plugin type is a projection over those resources, not a fifth IR level.

## User commands

The Runtime command registry indexes exact phrases and uses longest-prefix matching.
Each registration contains one of three callback shapes:

```C++
using UserReadFn =
    CommandResult (*)(ParsedCommandView, ir::ReadFlow&);

using UserWriteFn =
    CommandResult (*)(ParsedCommandView, ir::Flow&);

using UserOneShotFn =
    std::expected<ir::Operation, ir::Failure> (*)(ParsedCommandView);

using UserCommandHandler =
    std::variant<UserReadFn, UserWriteFn, UserOneShotFn>;
```

Parameter parsing remains inside the callback for now. A handler can parse a
dynamic command such as `say <id>` and decide how many IR operations to emit.

### Read commands

A `UserReadFn` receives `ir::ReadFlow`. Every submitted operation must declare
`Access::Read`; a write is rejected with `write-in-read-flow` before any type handler
or backend edit can run. `stats` uses this seam with the shared `ir::read_tree` helper
and returns `CommandOutput`.

### Write commands

A `UserWriteFn` receives `ir::Flow` and runs inside one editor transaction. IR
operations execute immediately against the staged tree, so a callback can read a
property, branch on it, create nodes, and write properties in any order.

All writes remain visible to later commands in the same callback. Success commits
once, creating at most one history entry. A failed result, refusal, or exception rolls
back every staged write. File operations and history navigation are refused inside
this flow.

This is the seam used by a command such as:

```text
say paint
  read paint.fill
  choose "green"
  create text paint-color
  write paint-color.content = "green"
```

The complete `say` invocation is one transaction even though it emits four IR
operations.

### One-shot commands

A `UserOneShotFn` returns exactly one closed IR operation. The interpreter dispatches
that operation immediately with its normal boundary semantics. `undo`, `redo`,
`checkout`, `init`, `read`, and `save` use this form because they must form their own
command boundary and cannot be nested in a general flow.

`help`, `exit`/`quit`, comments, and `zoom` remain native Ui directives. They do not
enter the IR.

## Core and type dispatch

The interpreter first reads the operation's static `OperationKind`. File operations,
history navigation, reads, primitive property operations, generic node creation, and
the `HasChanged` SVG row check have core handlers.

`HasChanged` has `Access::Read`, `Level::Node`, and returns `ir::ChangeView`. It is a
direct pass-through: the interpreter translates its `EntityRef` to the backend
`NodeRef`, the Planner asks the current checkout snapshot whether that row has a
retained predecessor, and the boolean comes back without type remapping.

Operations whose meaning depends on a projected type are:

```text
Move, ScaleBy, Delete, Group, Ungroup, AddTo, Front, Back, SetProperty
```

For these operations the interpreter resolves the target entity, reads its projected
`TypeId`, and looks up:

```C++
(TypeId, OperationKind) -> TypeOperationHandler
```

A type handler has this signature:

```C++
using TypeOperationHandler = ir::Result (*)(
    ir::OperationKind kind,
    const ir::Operation& operation,
    const TargetContext& target,
    IntentFlow& intents);
```

`TargetContext` supplies the effective type and, when available, the projected target
and parent. `AddTo` dispatches on the destination container; `Group` dispatches on the
group type.

Every registered type must register each operation it supports separately. A missing
handler fails immediately with `unsupported-operation`. There is no fallback to
`base_type` and no implicit core interpretation.

## Intent-only type translation

A type handler cannot emit IR. It receives closed backend intents directly:

```C++
template<class Field>
struct Set {
    static constexpr std::string_view name = Field::name;
    NodeRef node;
    typename Field::value_type value;
};

template<class T>
concept IntentLike = /* listed in the compile-time IntentCatalog */;

template<class Intent>
Outcome execute(IntentServices& services, const Intent& intent);
```

A projector receives only `ReadIntentFlow`, so its compile-time access domain is read
queries. A type handler receives `IntentFlow`, which can issue any number of reads and
tree writes in dynamic order.

`Set<edit_field::X>`, `Set<edit_field::Width>`, and `Set<edit_field::Fill>` are
different ordinary types. `IntentCatalog` is a compile-time type list; it is not a
runtime aggregate object. `IntentServices` derives each action's callback slot at
compile time and stores the callbacks in a tuple of plain function pointers. There is
no aggregate `Intent`/`TreeIntent` variant, no runtime intent tag, and no virtual
interface in this path.

The service type selected by the interpreter is the authorization boundary:

- `ReadIntentFlow` lists only `ShowChildren`, `Show`, and `HasChanged`;
- `IntentFlow` lists the allowed read and tree actions, including each `Set<Field>`;
- file, canvas, history, and checkout intents are absent from both service lists;
- a handler cannot recursively reinterpret an IR operation as its own type;
- a handler cannot commit a history entry or open a nested transaction;
- staged reads see all writes already issued by the same top-level transaction.

The interpreter-owned intent flow forwards to the Planner's staged path. It does not
construct another `ir::Operation` internally.

Failure follows TCP reset semantics for the lifetime of one flow. Once a read or write
intent fails, the flow is closed: every later `execute` call returns that same failure
without reaching the Planner. A plugin cannot clear the failure by ignoring a returned
`Outcome`, and the outer command therefore rolls back rather than committing work around
a failed intent.

## Transactions

The three command forms have distinct transaction ownership:

| command form | transaction | visibility | commit rule |
| --- | --- | --- | --- |
| `UserReadFn` | read-only session | current tree | never |
| `UserWriteFn` | one outer transaction | immediate staged reads | once after the first successful write |
| `UserOneShotFn` | normal operation boundary | operation-specific | operation-specific |

A top-level typed operation not entered through a command callback uses the same
single-transaction rules: resolve target, invoke the type handler, run its intent
sequence, then commit once or roll back everything.

A successful zero-write flow commits nothing. A failed or exceptional flow restores
the pre-command tree and history. File and history operations remain separate
boundaries and are rejected from `ir::Flow`.

## Plugin registrations

A data registration supplies a `TypeDescriptor`. A virtual type additionally names the
durable group marker that selects it and supplies a projector:

```C++
using ProjectFunction =
    std::expected<ProjectedEntity, ir::Failure> (*)(
        ir::EntityRef node,
        ReadIntentFlow& intents);

struct DataRegistration {
    std::string plugin_id;
    ir::TypeDescriptor descriptor;
    std::string data_kind;
    ProjectFunction project;
};
```

Only a `svg:g` anchor with a non-empty `data-kind` selects a projector. The selector is
unique across all loaded projected types rather than scoped by base type. The interpreter
performs one hash lookup and invokes exactly one projector; it never probes registrations
in order. A selected projector's failure is final. An unmarked group or a marker with no
loaded projector remains an ordinary `svg:g`.

The projector may query tree and node views but cannot mutate the document.

An operation registration names one `TypeId` and a list of operation handlers:

```C++
struct TypeOperationRegistration {
    ir::OperationKind kind;
    TypeOperationHandler handle;
};

struct OperationRegistration {
    std::string plugin_id;
    std::string type_id;
    std::vector<TypeOperationRegistration> handlers;
};
```

The Basic DLL registers ordinary SVG descriptors without projectors. Box and Match
register `box` and `match` projection selectors and intent-only handlers. Basic's seven
`create ...` forms are ordinary `UserWriteFn` commands that parse their arguments and
emit closed `CreateNode` operations. At registration time, Basic binds each SVG element
name to its concrete create-intent callback; that lookup is not repeated per command.
Typed property values are submitted as `Set<Field>` actions.

The runtime is atomic per module. Invalid facets, reserved/duplicate command names,
invalid `(TypeId, OperationKind)` pairs, duplicate type handlers, or an ABI mismatch
reject the module before any registration is published.

## Backend dispatch

The backend keeps its own closed vocabulary in `Protocol/`: typed action values,
`View`, `Event`, `Refusal`, and `Outcome`. These values never cross into Ui.

The Planner routes each action through `IntentTraits<T>` to:

- Model for views;
- Editor for tree changes and history navigation;
- FileSystem for file and context work.

Editor, FileSystem, and Planner use constrained template entry points and
`handle<T>` specializations. A missing backend handler reaches a primary-template
`static_assert`; no vtable is involved.

The interpreter translates backend views, events, history, and refusals into
`ir::Result`; `Ui/src/Rendering.cc` owns the user-facing wording.

## Core command map

| instruction | frontend command seam | primary IR |
| --- | --- | --- |
| `tree [id]` | ReadFn | `Show` + `ShowChildren` + `Brief` |
| `show <id>` | ReadFn | `Show` + `Brief` |
| `history [n]` | OneShot | `ShowHistory` |
| `zoom <factor>` | Ui native | none |
| `canvas <w> [h]` | OneShot | `SetCanvas` |
| `create rect/circle/ellipse/line/polygon/text/g ...` | Basic `UserWriteFn` | `CreateNode` + typed `Set<Field>` |
| `create box ...` | Box `UserWriteFn` | several closed IR writes |
| `create match ...` | Match `UserWriteFn` | several closed IR writes |
| `delete <id>` | OneShot | `Delete` |
| `move <id> ...` | OneShot | `Move` |
| `scale <id> ...` | OneShot | `ScaleBy` |
| `set <id> <attribute> <value>` | OneShot | `SetProperty` |
| `group ...` | OneShot | `Group` |
| `ungroup ...` | OneShot | `Ungroup` |
| `addto ...` | OneShot | `AddTo` |
| `front` / `back` | OneShot | `Front` / `Back` |
| `undo` / `redo` | OneShot | `Undo` / `Redo` |
| `checkout ...` | OneShot | `Checkout` |
| `init`, `read`, `save` | OneShot | file operations |
| `dir` | OneShot | `ListDirectory` |

`dir` is supplied by `directory.dll`, not by the core command table. With that module
unloaded, the command is absent from help and resolves as an unknown instruction.

Type-specific rows resolve the projected type before invoking the registered handler.
The type handler is responsible for translating the semantic operation into intents;
it cannot substitute a different frontend command.

## Projection

The interpreter builds a transient projection index from the current backend tree:

1. A storage-independent raw projection creates an entity for every SVG node.
2. A non-empty group `data-kind` selects its unique registered projector through one
   hash lookup. An unregistered marker leaves the standard projection in place.
3. The plugin may mark owned backend children as hidden.
4. Hidden children and descendants are excluded from projected `show` views and target
   lookup. `tree` opts into raw `Show`, `ShowChildren`, and `Brief` operations, so it
   always reports the stored SVG node structure.

The projection index is cached while the interpreter-visible tree and registrations are
unchanged. Writes, merges, history/file operations, and restart invalidate it. Hidden
state is propagated during the same DFS that builds the lookup maps, and one index
serves target resolution, `show`, `children`, property access, and Brief generation.

There is no frontend `ShowTree` operation. `ir::read_tree(ReadFlow&, root)` is a
read-command helper that explicitly emits `Show`, `Brief`, and `ShowChildren`
operations. `Show` obtains one node, `ShowChildren` obtains one direct level in saved
document order, and `Brief` is the single path that runs brief contributors. Recursion
therefore belongs to the command layer, while every interpreter handler remains a
terminal IR -> Intent translation.

`read_node(ReadFlow&, id)` uses the same `Show` and `Brief` operations for `show`.
Neither `tree` nor `show` owns a second brief generator or recursively invokes a
handler. Model children remain a `std::generator<Id>` over the linked sibling chain,
and the command helper consumes each returned level in order.

## Brief contributors

Node text is assembled at the interpreter's projection boundary, after the backend
rows have been translated to frontend entities. The core contributes the entity name,
and registered brief contributors append their own fragments in registration order.
Each contributor returns `std::generator<std::string>`, so a plugin may emit zero, one,
or several pieces without building an intermediate container.

The interpreter skips empty or whitespace-only fragments and joins the remaining
fragments with exactly one space. A contributor therefore does not need to know
whether another contributor exists, and an empty contribution adds neither text nor a
separator. The resulting single `brief` string is stored in IR; Ui renders that string
and does not know which plugin supplied each part.

Basic contributes ordinary SVG property details, Box adds `(box)` to the virtual entity
or its raw group anchor, and Match adds `(match)`. A global brief contributor in
`star.dll` uses `HasChanged` and appends a trailing `*` when the row or its direct
non-SVG character content has an unsaved predecessor.

## The box and match

`Plugins/Box` registers `svg-editor.box` and the command phrase `create box`.
Its WriteFn creates the marked group, rectangle, text, and requested properties in one
flow. Its projector exposes one compact entity and hides the owned children.

`Plugins/Match` similarly registers `svg-editor.match` and `create match`. A
`body-length` property update emits the required body `y` and `h` intents together, so
the body bottom remains at the anchor.

For both plugins, `set` remains one generic `SetProperty` IR operation. Projection
selects the virtual type, and the matching `SetProperty` handler distributes the
property intents. An unknown property or missing handler is a final plugin failure.

## History and failure

History remains backend-owned. Undo, redo, and checkout replay the backend event and
the interpreter rebuilds projections from the selected tree.

Failure is atomic at the outermost command or operation boundary:

- a read-only command cannot mutate;
- a failed intent stops the handler and rolls back earlier intents;
- a later IR failure or exception rolls back earlier writes;
- a missing type operation handler is a final typed failure;
- plugin exceptions are caught at the runtime/interpreter boundary.

The resulting `ir::Failure` carries an owner, code, result kind, and message. Ui
rendering decides how that typed failure is presented to the user.
