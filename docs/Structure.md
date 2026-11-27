# SVG Editor Design Overview

This document maps module ownership, extension boundaries, and dependency direction.
[Pipeline.md](Pipeline.md) describes command execution,
[Plugins.md](Plugins.md) defines the registration ABI, and
[Model.md](Model.md) covers the persistent tree and history.

## Modules

| module | responsibility | depends on |
| --- | --- | --- |
| `Model/` | SVG tree, transactions, history, storage | MVCCHive |
| `FileSystem/` | SVG/XML syntax, paths, file/context baselines | Model, Protocol, tinyxml2 |
| `Protocol/` | closed backend intent, view, event, refusal, outcome vocabulary | Model values |
| `Editor/` | staged backend tree changes and commits | Model, Protocol |
| `Planner/` | closed backend intent routing and display state | Model, Editor, FileSystem, Protocol |
| `Ir/` | closed frontend operations, data, references, flows, results | Model values |
| `Interpreter/` | commands, projection, target resolution, IR/Intent translation | Ir, Planner |
| `Plugin/` | DLL discovery, ABI checks, command registry, guarded calls | Interpreter |
| `Plugins/Basic/` | ordinary SVG descriptors, creates, type handlers | PluginApi |
| `Plugins/Star/` | global `modified-star` brief decorator | PluginApi |
| `Plugins/Box/` | box data, command, and type handlers | PluginApi |
| `Plugins/Match/` | match data, command, and type handlers | PluginApi |
| `Plugins/Stats/` | read-only IR command plugin | PluginApi |
| `Plugins/Directory/` | standalone `dir` command plugin | PluginApi |
| `Ui/` | text syntax, native directives, rendering, core command table | Ir, Interpreter |
| `Cli` executable | composition root and prompt | Ui, Interpreter, Plugin, Model, Editor, FileSystem |

The primary ownership rules are:

- storage and history belong to Model;
- XML DOM syntax belongs to FileSystem;
- frontend operations and values belong to IR;
- backend actions belong to Protocol;
- only the interpreter translates between IR and Intent;
- only Ui renders IR results into human-facing sentences.

### Implementation layout

The module boundaries are mirrored by focused translation units rather than pimpl or
forwarding facades:

- `Interpreter/src` separates command sessions, registration, projection, typed
  translation, result conversion, and event/refusal presentation;
- `Model/src` separates tree reads, edits, history/name synchronization, and value
  parsing;
- `Editor/src` separates create, the typed `Set` families, reads, and history sync;
- `Ui/src/Session.*` owns the CLI composition root while rendering remains a separate
  module;
- Box and Match each separate command, projector, property handler, and plugin entry;
- large integration tests use shared fixture headers plus scenario source files.

Internal headers stay under the owning module's `src` directory when no external caller
exists. Public headers contain only interfaces used across module boundaries.

## Three boundaries

```mermaid
flowchart LR
    Text[text / plugin command] --> Command[open UserCommand]
    Command -->|zero or more| IR[closed ir::Operation]
    IR --> Core[core interpreter handlers]
    IR --> Type[registered type handler]
    Type -->|multiple, dynamic order| Intent[closed backend Intent]
    Core --> Intent
    Intent --> Planner
    Planner --> Editor
    Planner --> FileSystem
    Planner --> Model
    Editor --> Model
    FileSystem --> Model
    Model --> MVCCHive
    Planner -->|Outcome| IRResult[ir::Result]
    IRResult --> Renderer[Ui rendering]
```

The openness differs at each stage:

| boundary | openness | extension mechanism |
| --- | --- | --- |
| UserCommand | open | registered read/write/one-shot callbacks |
| `ir::Operation` | closed | fixed variant; no extension alternative |
| frontend types | open | registered `TypeId`, schema, projector and `(TypeId, OperationKind)` handlers |
| backend Intent operations | closed | fixed typed actions and exhaustive Planner handlers |
| backend Intent operand types | closed | typed fields, member pointers and the compile-time `IntentCatalog` |

This is intentional. Commands and type semantics need extension; the language spoken
between them must stay analyzable. The frontend type set is open only until the
interpreter resolves a target. After that resolution, a handler emits closed Intent
values; it cannot re-enter the IR language or add a backend operand type at runtime.

## Extension points

The four Phase-2 extension roles map to closed registries and typed callbacks:

| role | host registry | termination point |
| --- | --- | --- |
| shape provider | `DataPluginSet` and a `DataRegistration` projector | a projected `ir::Entity` or typed `ir::Failure` |
| user command | `CommandSet` with `UserReadFn`, `UserWriteFn`, or `UserOneShotFn` | closed `ir::Operation` sequence or terminal `CommandOutput` |
| tree decorator | `BriefPluginSet` | fragments joined by the Interpreter into one brief string |
| attribute handler | the target type's `OperationKind::SetProperty` handler | typed `Set<Field>` intents |

The names are intentionally different from the TypeScript-facing assignment vocabulary,
but the ownership is the same. A provider never manufactures a new IR alternative, a
decorator never renders the tree, and an attribute handler never reaches into the
backend store. The registry validates identities and publishes a closed type image; the
host does not contain a fallback dispatcher for unknown extension kinds.

## Closed frontend IR

`Ir/` owns:

```C++
struct Entity {
    EntityId id;
    TypeId type;
    std::string display_name;
    std::vector<Property> properties;
    std::string text;
    Transform transform;
};

using Operation =
    std::variant<CreateNode, Delete, Move, ScaleBy, Group, Ungroup, AddTo,
                 Front, Back, SetProperty, ReadProperty, Undo,
                 Redo, Checkout, SetCanvas, Init, Show, ShowChildren,
                 ShowHistory, Read, Save, HasChanged, Brief>;
```

Ui never receives a storage handle or backend payload. The interpreter resolves
frontend ids against fresh projections and translates the result back.

Each operation contains:

```C++
static constexpr OperationKind kind;
static constexpr Access access;
static constexpr Level level;
```

The helper visitors read those constants in one line. No operation-side routing table
duplicates them.

### Why there is no OperationRoute

The earlier `route(operation)` function tried to answer four different questions in
one static table:

- operation identity;
- access/level capability;
- whether the target came from an entity or a direct type;
- which interpreter subsystem should execute it.

Only the first is intrinsic to every operation. Access and level are also per
alternative and are now declared beside the alternative. Target ownership is not one
static value: `SetProperty`, `Move`, and related operations resolve a projected entity;
`AddTo` resolves its destination; `Group` selects the group type; primitive operations
are executed by the core interpreter.

A second static route table would therefore duplicate intrinsic metadata and split one
dispatch decision across the operation definition and a separate function. The
function also grew as every operation accumulated special target/parent logic.
`OperationKind` plus the per-type handler registry make the same decision locally:

```text
closed kind -> core handler
closed kind + projected TypeId -> type handler
```

The operation variant is still exhaustively centralized for small projections such as
`operation_kind`. There is no need to duplicate that visitor in Ui or plugins.

## UserCommand boundary

The command registry is the open frontend seam:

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

This lets a command decide dynamically how many IR operations to emit.

- Read callbacks can submit only `Access::Read` operations.
- Write callbacks execute one staged transaction, can branch on results, and commit
  once on success.
- One-shot callbacks produce exactly one IR operation at an independent boundary.

Basic, Box, and Match `create` commands use WriteFn. Stats uses ReadFn and Directory
uses the one-shot form. Core document commands are installed into the same registry;
`tree` and `show` use the read-command form, while operations with their own boundary
use one-shot callbacks. `help`, `exit`, comments, and `zoom` stay native in Ui.

Type-specific parameter registration is not part of this round; each callback parses
its `ParsedCommandView` directly.

## Type interpretation boundary

The closed operations whose semantics depend on a projected type are:

```text
Move, ScaleBy, Delete, Group, Ungroup, AddTo, Front, Back, SetProperty
```

After target resolution, the interpreter looks up:

```C++
(TypeId, OperationKind) -> TypeOperationHandler
```

The handler receives the operation, `TargetContext`, and `IntentFlow`. It translates
the operation into any number of backend actions:

```C++
template<class Field>
struct Set {
    static constexpr std::string_view name = Field::name;
    NodeRef node;
    typename Field::value_type value;
};

template<class Intent>
Outcome IntentServices::execute(const Intent& intent) const;
```

The type handler cannot produce IR. It is the terminal interpreter extension for that
type operation, not another parser. Re-emitting IR would make the interpreter a
recursive language engine and allow type plugins to manufacture commands that do not
exist in the closed frontend vocabulary.

`Set<Field>` is the result of correcting two rejected extremes. One generated a concrete
`Set` template per field and type, producing a combinatorial declaration surface and
ambiguous same-name/different-field cases. The other used a runtime field-name table,
which removed plugin authority over its own property vocabulary and blurred the Basic
plugin's responsibility. The final form keeps one typed descriptor per host field, uses
member pointers to bind the value at the Editor boundary, and lets the registered
`SetProperty` handler choose the concrete field action for its frontend type.

`IntentCatalog` is a compile-time type list, not a runtime aggregate. Each
`Set<edit_field::X>`, `Set<edit_field::Width>`, and other field action is an ordinary
type with its own function-pointer slot in `IntentServices`. A missing catalog entry,
Editor binding, or host callback is a compile-time failure. The production path has no
virtual functions or vtable dispatch.

The two stream styles serve different needs:

1. A command can request `ir::Flow` and emit multiple IR operations in arbitrary
   order.
2. A type handler can already receive the exact semantic operation and emits multiple
   Intent values directly.

There is no `Translation::handled/unsupported`, `Flow::execute_core`, or fallback to
`base_type`. A missing handler is final.

The first failed action closes the flow like a TCP reset. Later calls return the same
failure without dispatching, so an ignored nested error still fails and rolls back the
enclosing command.

## Backend dispatch

The backend keeps `variant + std::visit + handle<T>` for model and IR data, while typed
actions route through constrained template entry points:

```C++
template<class Intent>
Outcome dispatch(const Intent& intent) {
    return handle(intent);
}
```

The Planner uses `IntentTraits<T>`; Editor and FileSystem use `handle<T>`
specializations. It routes:

- views to Model;
- tree changes to Editor;
- file/context work to FileSystem;
- history navigation to Editor/Model.

Editor, FileSystem, and Planner primary templates reject a missing backend handler at
compile time. Backend actions never contain plugin command text or an open extension
payload.

## Transactions

The interpreter owns command transaction boundaries:

1. `UserReadFn` uses a read-only IR session and commits nothing.
2. `UserWriteFn` starts one editor transaction, runs the callback, and commits once if
   at least one write completed.
3. `UserOneShotFn` dispatches its single operation through the normal operation
   boundary.

A top-level typed operation likewise runs inside one transaction. Its handler issues
intents immediately against the staged tree. Reads in that handler see earlier writes
in the same transaction.

Failure, refusal, or exception rolls back every staged write and preserves history.
File and history operations are rejected inside a general tree flow.

## Projection

The interpreter builds a transient projection index from the current backend tree:

1. A storage-independent raw projection creates one entity per SVG node.
2. A group's non-empty durable `data-kind` selects at most one registered projector.
   The selector is globally unique across projected types. Unmarked and unknown markers
   keep the standard projection.
3. A projection may hide backend children owned by the virtual entity.
4. Hidden descendants are excluded from projected views and target lookup and are
   marked during the same DFS that constructs the index. `tree`
   bypasses the virtual replacement and enumerates the raw stored SVG structure.

Projectors use the concrete `ReadIntentFlow` facade, which exposes one-node `Show`,
one-level `ShowChildren`, and the direct `HasChanged` row check through a fixed
function-pointer callback tuple. They cannot write, inspect backend handles, or mutate
the transaction. `HasChanged` does not remap a virtual type or inspect its hidden
members.

The frontend has no recursive `ShowTree` operation. `ir::read_tree` is a read-command
helper that emits raw-projection `Show`, `ShowChildren`, and `Brief` operations;
`ir::read_node` emits the same pair without the raw flag for virtual `show`. Recursion
is therefore outside the interpreter handlers, and both commands share one
brief-generation path.

The projection index is cached until an interpreter-visible write, registration merge,
history/file operation, or restart invalidates it. One cached index serves target
resolution, views, properties, and Brief generation. Undo, redo, checkout, save/read,
and restart do not preserve a separate virtual model.

Projector selection is a hash lookup, never a registration-order scan. The rejected
linear probe made lookup O(N), exposed plugin load order and allowed logically exclusive
types to be tested one after another. A matched selector has exactly one projector; a
projector failure is terminal and no later registration or raw fallback is attempted.

## Plugin loading

A DLL may export:

```C++
svg_editor_register_commands(CommandSet&);
svg_editor_register_data(DataPluginSet&);
svg_editor_register_operations(OperationPluginSet&);
svg_editor_register_briefs(BriefPluginSet&);
svg_editor_plugin_manifest();
```

At least one entry point must exist. The runtime stages all registrations from one
module, validates `DataKind` ownership and every other registry key, and publishes only
after every callback succeeds. A conflicting marker or late callback failure leaves the
already loaded registry unchanged.

Failure policy:

- ABI mismatch or no registration entry point: reject module;
- malformed callback, schema, type id, operation pair, or command: reject module;
- duplicate command/type/projection-selector/type-operation registration: reject the
  staged module;
- reserved core command: reject the attempted registration;
- callback exception: reject the whole module.

The default loader scans the executable-adjacent directory. The alternative
`--config` loader stages the listed modules as one batch, checks each manifest against
its staged contributions, and rolls every newly loaded module back if any entry fails.

No plugin receives a frontend mutation API outside its declared flow capability.

## History

History remains backend-owned. Undo, redo, and checkout are top-level one-shot
operations. After navigation, the interpreter translates the backend event/history
view and rebuilds projections.

The backend event stores the summary of the original commit, so undo and redo replay
the same user-visible report. A virtual type survives a history move as long as its
durable SVG anchor exists in the selected snapshot.

## Error boundaries

- Ui syntax errors fail before IR is dispatched.
- Read-only command write attempts fail at the flow boundary.
- Type handler failures stop the handler and roll back earlier intents.
- Backend refusals become typed IR failures through the interpreter.
- Plugin exceptions become typed failures at the Runtime boundary.
- A failed WriteFn or top-level operation leaves tree and history unchanged.

Rendering selects the English sentence from typed IR failure fields; lower layers do
not format user-facing prose.

## Dependency graph

```text
Cli -> Ui -> Interpreter -> Planner -> Editor -> Model -> MVCCHive
                         \-> FileSystem -> Model
                                      \-> tinyxml2
Ui -> Ir -> Model values
Interpreter -> Ir
Interpreter -> Protocol -> Model values
Plugin -> Interpreter
plugin DLL -> PluginApi -> Ir + interpreter interfaces
```

The target graph is acyclic. The `layering` test additionally checks:

- only Model may use MVCCHive;
- only FileSystem may use tinyxml2;
- plugin ids, create phrases, and marker fields stay in their plugin directories and
  generic fixtures rather than host code;
- lower layers do not include Ui/rendering headers.

## Design patterns

| pattern | current form |
| --- | --- |
| Interpreter | frontend IR and type-specific interpretation become closed backend Intents |
| Adapter | interpreter projection/result translation; FileSystem XML and directory adapters |
| Command | UserCommand callbacks and IR operations are requests; flows execute them |
| Variant dispatch | IR projection, payload, event, refusal, and other closed data |
| Strategy/registry | command registry and `(TypeId, OperationKind)` handlers |
| Decorator | ordered brief generators contribute fragments to one interpreter-owned string |
| Composite | recursive SVG node/child tree |
| Facade | `Document` hides TreeStore/MVCCHive |
| Memento substitute | MVCCHive checkout replaces per-command inverse state |

## Change guide

| change | where it belongs |
| --- | --- |
| new frontend property on a virtual type | descriptor schema, projector, and that type's `SetProperty` handler emitting a concrete `Set<Field>` |
| new plugin-defined type | namespaced descriptor, group `data-kind` selector, and projector |
| new plugin-owned command | `UserCommandHandler` registration; parse arguments in the callback |
| new create form | WriteFn command that emits closed `CreateNode`/property IR; register the element-to-create callback with the owning type |
| new operation-specific type semantic | register `(TypeId, OperationKind)` and emit concrete closed actions |
| new ordinary SVG type | Basic descriptor/projection/create/handlers, plus Model support for a new payload |
| new closed frontend operation | IR alternative with static metadata; core interpreter branch or type-handler dispatch; tests |
| new backend-only primitive | typed Protocol action plus catalog entry, Planner/Editor/FileSystem handling, and an `IntentServices` callback slot |
| new node brief decoration | `BriefRegistration` generator for that type; fragments are joined by the interpreter |
| new human-facing sentence | Ui rendering from typed IR, not plugin or backend text |

The key rule is to extend the boundary that owns the concept. User syntax and type
semantics may be open; IR and Intent remain closed, exhaustive vocabularies.
