# SVG Editor Design Overview

This document maps the modules, ownership rules, and dependency directions. The command
pipeline and protocols are described in [Pipeline.md](Pipeline.md); storage, history, and
tree costs are in [Model.md](Model.md); plugin registration is in
[Plugins.md](Plugins.md).

## Modules

| module | responsibility | depends on |
| --- | --- | --- |
| `Model/` | SVG tree, transactions, history, storage | MVCCHive |
| `FileSystem/` | SVG/XML parsing and serialization, paths, context baselines | Model, backend Protocol, tinyxml2 |
| `Protocol/` | internal backend intent, view, event, refusal, outcome vocabulary | Model values |
| `Editor/` | one backend change intent to one tree transaction | Model, backend Protocol |
| `Planner/` | backend intent routing, display-only view state | Model, Editor, FileSystem, backend Protocol |
| `Ir/` | frontend data protocol: typed entities, properties, views, reports, failures | Model values |
| `Operation/` | frontend action protocol and extension-operation value | Ir |
| `Interpreter/` | projection registry, plugin interception, frontend/backend translation | Ir, Operation, Planner |
| `Plugin/` | DLL discovery, ABI validation, staged registries, guarded sessions | Interpreter |
| `Plugins/Box/` | box data and operation plugin | PluginApi |
| `Plugins/Match/` | match data, operation, and property plugin | PluginApi |
| `Plugins/Stats/` | IR command plugin | PluginApi |
| `Ui/` | text syntax, IR rendering, core command registry | Ir, Operation, Interpreter |
| `Cli` executable | prompt and composition root | Ui, Interpreter, Plugin, Model, Editor, FileSystem |

Three ownership rules hold the design together:

- **Storage belongs to Model.** Only Model uses MVCCHive.
- **XML syntax belongs to FileSystem.** Only its TinyXml2 adapter sees the XML library's
  pointer DOM.
- **Frontend identity and wording belong to Ui/IR.** Backend handles, node payloads,
  backend views, and backend outcomes do not cross the interpreter into Ui.

## Pipeline

```mermaid
flowchart LR
    Text[CLI text] --> Ui
    Ui -->|frontend Operation| Interpreter
    Interpreter -->|backend Intent| Planner
    Planner --> Editor
    Planner --> FileSystem
    Planner --> Model
    Editor --> Model
    FileSystem --> Model
    Model --> MVCCHive
    Planner -->|backend Outcome| Interpreter
    Interpreter -->|IR Result| Ui
    Plugins[DLL plugins] --> CommandRegistry[command registry]
    Plugins --> DataRegistry[data projection registry]
    Plugins --> OperationRegistry[operation registry]
    CommandRegistry --> Ui
    DataRegistry --> Interpreter
    OperationRegistry --> Interpreter
```

There are two intentionally different interfaces:

1. The frontend/interpreter interface uses `Ir` data and `Operation` actions.
2. The interpreter/backend interface uses `Intent`, `TreeChangeIntent`, `Outcome`,
   Editor, FileSystem, and Model.

The interpreter is the adapter between them. It is not a second document model. It
resolves frontend ids against fresh projections of the current backend tree on demand.

## Data and operations stay separate

`Ir` answers "what exists and what does the frontend see?"

```C++
struct Entity {
    EntityId id;
    TypeId type;
    std::string display_name;
    std::vector<Property> properties;
    std::string text;
    Transform transform;
};
```

`Operation` answers "what does the frontend want to do?"

```C++
using Operation = std::variant<
    Create, Delete, Move, ScaleBy, Group, Ungroup, AddTo, Front, Back,
    SetProperty, Undo, Redo, Checkout, SetCanvas, Init, ShowTree, Show,
    ShowHistory, Zoom, Read, Save, ExtensionOperation>;
```

Neither target exposes a storage `Id` or a backend node payload to Ui. `EntityRef`
contains a frontend entity id or the root marker. The interpreter owns translation to
`NodeRef`. A property assignment is one generic `SetProperty` with an entity id, tag, and
unclassified value text; the target plugin receives it before any core attribute parser.

Separate targets let the data protocol evolve without adding operation alternatives and
let the operation parser evolve without changing entity/view structures. It also makes
the plugin staging API clear: data plugins register descriptors and projectors;
operation plugins register parsers, translators, interceptors, and plugin-owned property
hooks.

## Backend dispatch

Backend dispatch keeps the project's `variant + visit + handle<T>` form:

```C++
Outcome dispatch(const Intent& intent) {
    return std::visit([](const auto& value) { return handle(value); }, intent);
}
```

The backend variants are closed and exhaustive. A missing route reaches an intentional
`static_assert`; a visited alternative cannot silently fall into a `default` branch.

The Planner routes by backend category:

- view: model reads or configurable projection;
- change: Editor;
- file/context: FileSystem;
- history: Editor and Model checkout;
- display-only zoom: Planner state.

Editor changes use one transaction. A successful instruction commits once and creates
one history entry. A refusal or exception rolls back every staged edit.

## Frontend dispatch

The frontend operation variant is parsed in Ui, then handled by the interpreter:

```C++
Result Interpreter::dispatch(const operation::Operation& operation);
```

The interpreter first translates the frontend operation into backend work. For a target
visible through a plugin-owned type, it can instead ask that type's operation plugin.
Plugin interception is deterministic in plugin-load order and returns `Pass`,
`Translate`, `Refuse`, or `Report`.

Extension operations are open to DLLs without changing the host's C++ variant:

```C++
struct ExtensionOperation {
    TypeId type;
    std::string name;
    std::vector<std::string> arguments;
};
```

The exact phrase mapping is a registry, but the parsed instruction is still a typed
frontend value. There is no map from command strings directly to backend handles.

## Projection

The interpreter builds a projection index from the current backend tree:

1. Standard projection creates a frontend entity for each SVG node.
2. Data plugins get a chance to replace the projection for their anchor node.
3. A plugin result can mark backend children hidden.
4. Hidden children and their descendants are removed from tree traversal and target
   resolution.

The index is transient. It is not stored beside the backend tree and is rebuilt after
every query or commit. That prevents undo, checkout, read, restart, or two interpreters
from disagreeing about a virtual entity.

Ordinary SVG shapes and containers use the same IR path. Ui rendering has no standard
backend-node branch; it renders `ir::Entity` generically.

## Plugin loading

A DLL may export:

```C++
svg_editor_register_commands(CommandSet&);
svg_editor_register_data(DataPluginSet&);
svg_editor_register_operations(OperationPluginSet&);
```

These are independent registration entry points; at least one must exist. The loader
calls each exported function into staging sets. It validates the module and commits all
staged registrations only after every callback succeeds.

Registration failure policy:

- malformed DLL or callback exception: reject this module;
- bad ABI: reject this module;
- invalid ids, schemas, or operation phrases: reject this module;
- duplicate runtime names or types: keep the first successful registration and warn;
- reserved core command or create kind: reject the attempted registration.

Command plugins see an IR-only session. Data and operation plugins see a tightly scoped
backend projection session for the interpreter's internal work. No plugin receives the
raw hive or a mutable frontend model.

## History

History remains backend-owned. The interpreter does not store an alternative undo model.
Undo, redo, and checkout move the backend checkout and the interpreter then:

1. receives the backend history/event result;
2. translates the visible timeline and replay summary to IR;
3. rebuilds projections from the current backend tree.

Plugin history summaries are retained by the backend event, so undo and redo replay the
same user-visible description. A virtual entity remains valid across history moves as
long as its durable backend anchor exists in the selected snapshot.

## Error boundaries

- Ui syntax errors are frontend failures before an operation is dispatched.
- Backend refusals are translated to IR failures by the interpreter.
- Plugin parse, interception, projection, and command exceptions are caught at the
  plugin boundary and become typed failures.
- Backend exceptions retained by the Planner become backend refusals before crossing the
  interpreter.
- A failure cannot leave a partially committed plugin batch.

The frontend failure carries an owner, code, result kind, and message. Rendering chooses
the human sentence; other frontends can react to the typed fields.

## Dependency graph

```text
Cli -> Ui -> Interpreter -> Planner -> Editor -> Model -> MVCCHive
                         \-> FileSystem -> Model
                                      \-> tinyxml2
Ui -> Ir -> Model values
Ui -> Operation -> Ir
Interpreter -> Ir
Interpreter -> Operation
Interpreter -> Protocol -> Model values
Plugin -> Interpreter
plugin DLL -> PluginApi -> Ir + Operation + interpreter interfaces
```

The target graph is intentionally acyclic. The `layering` CTest checks additional rules
that include paths cannot express:

- only Model may use MVCCHive;
- only FileSystem may use tinyxml2;
- plugin-specific type ids, create phrases, and data-kind markers exist only in their
  plugins and generic tests, not in host code.

## Design patterns

| pattern | current form |
| --- | --- |
| Interpreter | `Interpreter` translates a frontend operation language into backend intents and projects backend data into frontend IR |
| Adapter | interpreter translations, plugin callbacks, and FileSystem's XML adapter |
| Command | `Operation` and backend `Intent` are data commands; Editor/FileSystem are executors |
| Variant dispatch | backend `Intent`, `Create`, `Set`, node payload, events, refusals |
| Strategy/registry | core command registry and plugin data/operation registries |
| Composite | the tree is a recursive node/child structure |
| Facade | `Document` hides TreeStore/MVCCHive |
| Memento substitute | MVCCHive checkout replaces per-command inverse state |

The Interpreter pattern is now live. It is not an AST evaluator for a general language;
it is the layer that owns projection and translation between two typed protocols.

## Change guide

| change | where it belongs |
| --- | --- |
| new frontend property on an existing virtual type | plugin `TypeDescriptor` and projector; property schema validation |
| new plugin-defined type | data registration with a namespaced `TypeId` |
| new plugin-owned create form | operation extension exact phrase, parser, translator |
| new plugin-owned attribute | `TypeDescriptor` schema plus the target type's generic `SetProperty` hook |
| new backend attribute shared by ordinary SVG and plugins | backend Protocol/Editor change, then normal IR projection |
| new backend-only tree primitive | backend Intent, Editor/Planner route, and `TreeChangeIntent` only if plugins need atomic batches |
| box or match behavior | its corresponding `Plugins/<Kind>` directory only |
| new core command | Ui parser plus frontend `Operation`; interpreter translation; backend route if needed |
| new UI kind display | generic IR renderer or descriptor field, not a backend node branch |
| new frontend process/network transport | not currently defined; IR is in-process C++ with no wire codec |

The key rule for future changes is to choose the layer that owns the concept. A virtual
type belongs to a data plugin. An extension syntax belongs to an operation plugin. A
backend storage primitive belongs below the interpreter. A user-facing sentence belongs
to Ui rendering, derived from IR data.
