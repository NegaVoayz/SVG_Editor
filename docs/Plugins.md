# Runtime Plugins and the Frontend Protocol

The editor separates three kinds of extension:

```text
open user command
  -> closed IR
  -> type-specific interpretation
  -> closed backend Intent
```

Plugins may add command phrases, project registered types, and interpret existing IR
operations for those types. They cannot add IR alternatives, emit additional IR from a
type handler, or expose backend handles to Ui.

## ABI

The current ABI version is `14`. Relative to ABI 13, backend intents are carried by
ordinary typed actions and compile-time catalogs instead of aggregate runtime variants
and virtual flows. `Set` is now `Set<Field>`, and each field has its own callback slot.
The plugin-side call shape changed, so every plugin and host must be rebuilt together.

Plugins must use the host's C++23 compiler, standard library, and process runtime.
Every module exports:

```C++
extern "C" std::uint32_t svg_editor_plugin_abi_version();
```

It may export any combination of:

```C++
extern "C" void svg_editor_register_commands(CommandSet&);
extern "C" void svg_editor_register_data(DataPluginSet&);
extern "C" void svg_editor_register_operations(OperationPluginSet&);
extern "C" void svg_editor_register_briefs(BriefPluginSet&);
```

It may also export a contribution manifest used by configuration loading:

```C++
struct PluginManifest {
    std::string_view name;
    std::span<const std::string_view> shapes;
    std::span<const std::string_view> commands;
    std::span<const std::string_view> decorators;
    std::span<const std::string_view> attributes;
};

extern "C" const PluginManifest* svg_editor_plugin_manifest();
```

At least one registration function must exist. The loader calls every exported
function into temporary staging sets. A malformed facet, invalid schema, invalid type
operation, duplicate/reserved command, mismatched ABI, or callback exception rejects
the entire module. Previously loaded modules remain usable. Configuration loading
additionally requires the manifest and rejects it when its declared contribution sets
differ from the callbacks that were actually staged.

## Closed operation model

`Ir/` owns frontend data, the closed operation variant, references, results, and
command flows. Every operation contains static metadata:

```C++
struct Delete {
    static constexpr OperationKind kind = OperationKind::Delete;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;

    EntityRef node;
};
```

The frontend vocabulary is a fixed variant:

```C++
using Operation =
    std::variant<CreateNode, Delete, Move, ScaleBy, Group, Ungroup, AddTo,
                 Front, Back, SetProperty, ReadProperty, Undo,
                 Redo, Checkout, SetCanvas, Init, Show, ShowChildren,
                 ShowHistory, Read, Save, HasChanged, Brief>;
```

There is no `ExtensionOperation`, extension parser, dynamic access/level, route table,
or dispatch-target variant. `operation_kind`, `operation_access`, and
`operation_level` read the operation type's constants.

`OperationKind` is the ABI-stable operation-family key used by core dispatch and by
the `(TypeId, OperationKind)` plugin registry. It is not an extensibility mechanism:
both the operation variant and the set of kind values remain closed.

Access is one of `Read`, `Write`, or `ReadWrite`; level is one of `File`, `Tree`,
`Node`, or `Property`. Frontend references also stop at property granularity.

## Data plugins

A data registration supplies a `TypeDescriptor`. A virtual type names the group
`data-kind` that selects it and supplies a projector:

```C++
struct TypeDescriptor {
    TypeId id;
    TypeId base_type;
    std::string display_name;
    std::vector<PropertySchema> properties;
};

using ProjectFunction =
    std::expected<ProjectedEntity, ir::Failure> (*)(
        ir::EntityRef node,
        ReadIntentFlow& intents);

struct DataRegistration {
    std::string plugin_id;
    ir::TypeDescriptor descriptor;
    std::optional<DataKind> data_kind;
    ProjectFunction project;
};
```

A projector can query only the backend read intents:

```C++
intents.execute(ShowChildren{node});
intents.execute(Show{node});
intents.execute(HasChanged{node});
```

`ReadIntentFlow` has no write overload, file access, history access, transaction, or
mutable document. It is a concrete `IntentServices` facade with a fixed compile-time
action list and ordinary function-pointer callbacks, so the projector's read-only role
is checked without a vtable. The flow reads the current tree, including staged changes
when projection occurs inside a transaction.

`ProjectedEntity` contains the virtual entity and the backend child ids owned by it.
Those hidden children and their descendants are absent from projected `show` views and
target resolution, while the owning type handler may address their concrete backend
ids through the Intent values it emits. `tree` deliberately uses the raw SVG projection
and never substitutes a virtual node for its stored anchor.

Virtual types are selected only by a group `data-kind`; an unmarked group never
receives a projector. Box and Match use `svg:g` as `base_type` and `box` / `match` as
their selectors. The selector is global: loading rejects a `data-kind` already claimed by
any projected type, even if another registration names a different base type. The
interpreter then performs one hash lookup per anchored group.

A selected projector returns either a `ProjectedEntity` or a typed `ir::Failure`.
Failure, an exception, a mismatched entity id, an invalid schema, or a hidden id that is
not a direct child fails the whole projection chain; no later registration or raw
fallback is attempted. A `data-kind` with no loaded projector is deliberately different:
it remains an ordinary SVG group so files stay readable without the optional plugin.

The Basic DLL registers ordinary SVG descriptors with no projector, including `svg:svg`,
`svg:g`, `svg:rect`, `svg:circle`, `svg:ellipse`, `svg:line`, `svg:polygon`,
`svg:text`, and the related container/text types.

`base_type` describes the storage/projection ancestry. It is not a handler fallback.

## Type-specific interpretation

An operation registration names one type and one handler per supported operation:

```C++
using TypeOperationHandler = ir::Result (*)(
    ir::OperationKind kind,
    const ir::Operation& operation,
    const TargetContext& target,
    IntentFlow& intents);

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

The only type-specific operation kinds are:

```text
Move, ScaleBy, Delete, Group, Ungroup, AddTo, Front, Back, SetProperty
```

The interpreter resolves the target first:

- direct node operations use the projected target entity;
- `AddTo` uses the projected destination container;
- `Group` uses the registered group type.

It then performs one hash lookup by `(TypeId, OperationKind)`. A missing handler is an
immediate `unsupported-operation` failure. It never retries the operation on
`base_type`.

The handler owns the type-specific translation. For example, a container's
`SetProperty` handler can inspect the semantic property and emit
`Set<edit_field::Fill>` or another concrete `Set<Field>`; a structure handler can
choose the exact `Create`, `Delete`, `Move`, or ordering intents needed by that type.

## Intent-only handler output

A handler receives a concrete `IntentFlow`:

```C++
template<class Field>
struct Set {
    static constexpr std::string_view name = Field::name;
    NodeRef node;
    typename Field::value_type value;
};

template<class T>
concept IntentLike = /* present in IntentCatalog */;

template<class Intent>
Outcome IntentServices::execute(const Intent& intent) const;
```

Each `Set<Field>` is a distinct ordinary type. `IntentCatalog` is a compile-time list
used for completeness checks and callback indexing. Service construction instantiates
the missing-callback constraint; a state without a matching `execute(Intent)` does not
compile. A handler may issue intents in any dynamic order and may branch on returned
outcomes. Reads see all writes already staged by the same outer transaction.

There is no aggregate `Intent` or `TreeIntent` variant in this path, and
`ReadIntentFlow`/`IntentFlow` are not polymorphic types. The function-pointer tuple is
the ABI boundary; plugin code never receives an Editor, storage handle, or vtable.

The first failed intent closes the flow with TCP-reset semantics. Later `execute` calls
return that same failure without dispatching another action, so ignoring a rejected
nested result cannot let the command report success or commit partial work.

The closed intent sets enforce the boundary:

- a type handler cannot produce IR;
- it cannot start a nested command;
- it cannot commit history;
- it cannot read/write files or change context;
- a projector cannot issue tree mutations.

`HasChanged` is a core read, not a type-specific operation. The interpreter passes its
entity reference to the backend and returns `ChangeView`; it does not ask the target
type's handler to remap the element or include hidden owned rows.

`IntentFlow::last_result()` exposes the last successful intent result as an IR result
for a handler that wants to return backend data it just queried.

## Brief plugins

A brief plugin decorates compact node text for one registered frontend type:

```C++
using BriefGenerator = std::generator<std::string> (*)(
    const ir::Entity& entity, ReadIntentFlow& intents);

struct BriefRegistration {
    std::string plugin_id;
    ir::TypeId type_id;
    BriefGenerator generate;
};
```

All matching contributors run in deterministic registration order. An empty `type_id`
is the global decorator form used by `star.dll`; a non-empty type restricts a
contributor to that type. Each may yield multiple fragments, including none. The
interpreter trims each non-empty fragment, skips empty or whitespace-only output, and
joins the survivors with one space. It then publishes the result as
`ir::BriefView{entity, text}` or stores it in a tree/node row. Ui renders the finished
text and has no decorator registry of its own.

Basic contributes ordinary SVG fields, Box adds `(box)` to either the virtual box or
its raw group anchor, Match adds `(match)`, and the independently loaded
`modified-star` plugin appends `*` at the end of an unsaved row.

## User command plugins

Command registration stores one of three callback forms:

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

`CommandResult` is `std::variant<ir::Result, CommandOutput>`. `CommandOutput` is
terminal text owned by the command/UI boundary; it is not an IR document value.

### Read callback

`UserReadFn` receives only `ir::ReadFlow`. A submitted write fails with
`write-in-read-flow` before any type handler or backend mutation. The callback may
query multiple closure-bounded reads and return either an IR view/result or
`CommandOutput`.

### Write callback

`UserWriteFn` receives `ir::Flow` inside one interpreter-owned transaction. It may
parse arguments dynamically and emit arbitrary numbers of IR reads and writes. Each
operation is visible to later operations in that callback.

If the callback returns a failure or throws, the interpreter rolls back the transaction.
If at least one write completes, success commits once and creates at most one history
entry. File and history IR operations are rejected inside this flow.

This supports commands whose output is not known before reading the document. A
`say <id>` command can read the target's `fill`, choose text, create a text node, and
write its properties as one atomic command.

### One-shot callback

`UserOneShotFn` returns exactly one closed IR operation. The host dispatches it through
the normal operation boundary. This form is used for history navigation, file/context
operations, and other commands that must not be nested in a general transaction.

`help`, `exit`/`quit`, comments, and `zoom` are Ui-native and do not enter the command
registry or IR.

## Creation commands

The Basic DLL registers seven write commands:

```text
create rect, create circle, create ellipse, create line,
create polygon, create text, create g
```

Each parses its own syntax and emits a closed `CreateNode` followed by typed
`Set<Field>` actions. Box and Match follow the same command seam for `create box` and
`create match`; their create tables bind one SVG element name to the concrete create
callback only while registration is staged.

There is no host `create` extension table and no generic extension parser. A missing
create phrase is simply an unknown command or the retained core diagnostic for an
unavailable element kind.

## Structure handlers

`Move`, `ScaleBy`, `Delete`, `Group`, `Ungroup`, `AddTo`, `Front`, and `Back` are
ordinary closed IR operations. Their plugin handlers decide the target type's
structural interpretation and emit the corresponding backend tree intents.

The handler still receives the resolved target and parent. This keeps operations such
as ungrouping or moving a virtual anchor type-specific without introducing a second IR
language or a fallback to the anchor's base SVG type.

## Box and Match

Box and Match are dual data/operation plugins. Their projectors query through the
read-only `ReadIntentFlow` facade; their operation handlers submit typed actions
directly through `IntentFlow`.

The Box representation is:

```text
g#status [data-kind="box" in the stored SVG]
  rect#status-rect
  text#status-label
```

`create box` is a WriteFn command that creates the group, marker, rectangle, text, and
requested properties in one transaction. The projector exposes one `box#status`
entity. Its `SetProperty` handler translates properties such as fill and geometry into
the required concrete typed `Set` alternatives.

The stored `data-kind` property is a durable Model marker. The Box brief plugin adds
`(box)` after either the projected box fields or the raw `g#status` anchor. A modified
retained row ends with `*` from the star plugin.

The Match representation similarly creates a marked group, a circle head, and a body
rectangle. Its `SetProperty` handler maps `head-radius` and `body-length` to the owned
backend fields. A `body-length` write updates both `y` and `h`.

Match also accepts the computed `temperature` property. A value from 1000 to 40000 K is
converted to an approximate black-body RGB colour and emitted as
`Set<edit_field::Fill>` on the head; temperature is not added to stored SVG state.

Both are atomic under derived-id collisions and later failures, and both reconstruct
from ordinary SVG data after save/read and interpreter restart.

## Stats

`stats` is a command-only plugin. It registers a `UserReadFn`, calls the shared
`ir::read_tree` helper through its read-only IR flow, counts the resulting projected
rows, and returns `CommandOutput`:

```text
stats
rect: 3  circle: 1  text: 2  (total 6, containers 1)
```

## Directory

`dir` is a command-only plugin in `directory.dll`. Its `UserOneShotFn` returns the
closed `ir::ListDirectory` operation, so directory access still passes through the
FileSystem adapter and IR boundary. It does not require an initialized document and
does not alter document state or history. Without the DLL the command is absent from
help and is an unknown instruction.

## Configuration loading

The default code-driven composition discovers every DLL in the executable-adjacent
plugins directory. The equivalent configuration-driven composition selects an ordered
list with `--config`:

```json
{
  "plugins": [
    { "module": "basic" },
    { "module": "stats" },
    { "module": "./directory", "options": {} },
    { "module": "box", "enabled": false }
  ]
}
```

`module` is resolved relative to the configuration file; an omitted extension means
`.dll`. Entries load in file order, `enabled: false` skips an entry completely, and
`options` is deliberately ignored by the native loader because there is no generic
option payload in the closed type model.

Configuration loading is one batch transaction. A missing module, missing manifest,
manifest mismatch, ABI failure, duplicate registration, or activation exception
unloads every module added by that batch and restores the previous command and
interpreter registries. The parser rejects malformed JSON or a missing `plugins` array
with `error: invalid plugin config`. Per-module failures are reported as `error:` and
the CLI continues with the previous registry.

## Discovery

The CLI resolves plugins from the `plugins` directory beside `svg-editor.exe`.
`SVG_EDITOR_PLUGINS_DIR` overrides that directory; a missing directory means no
plugins. DLLs load in case-insensitive filename order and remain loaded until process
shutdown. `--config <file>` instead selects the ordered configuration list described
above.

Core command names win. A DLL with an ABI other than version `14` is rejected before
any host callback is made. Each module's registrations are validated and published
atomically.
