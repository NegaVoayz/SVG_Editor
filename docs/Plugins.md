# Runtime Command Plugins

The frontend has two extension levels. Every basic command is a compiled core plugin
registered through `CoreCommandRegistry`; DLL modules loaded from the `plugins` directory
beside the executable add complete first-word commands without rebuilding the host. The
first DLL extension is `stats.dll`.

## Compiled core commands

`Ui/src/Command.cc` owns the registry and an explicit composition list. Each command module
under `Ui/src/Commands/` registers its reader and ordered help contribution; this is not
dynamic loading and does not change the typed `Intent` boundary. Core registrations are
checked for duplicate names and missing readers while the registry is built. `create` and
`set` keep their nested kind/attribute tables in their own modules.

The core registry wins every first word it contains. A DLL can therefore add new command
names but cannot replace a core command.

## Discovery and loading

- The CLI resolves the plugin directory from its own executable path, not from the
  shell's current directory.
- A missing directory means no plugins.
- Files with the `.dll` extension are loaded in case-insensitive filename order.
- An unloadable DLL, missing ABI symbol, version mismatch, registration exception, or
  duplicate command produces a warning and the remaining plugins stay available.
- Built-in commands cannot be replaced. Among plugins, the first successful registration
  of a name wins.
- Modules stay loaded until process shutdown. Hot reload and explicit unload are not
  supported.

The build places the demonstration plugin at:

```text
build/<preset>/Ui/plugins/stats.dll
```

## ABI

Plugins use the host's C++23 compiler, standard library, and process runtime. The ABI is
versioned but is not cross-compiler stable.

Every DLL exports:

```C++
extern "C" std::uint32_t svg_editor_plugin_abi_version();
extern "C" void svg_editor_register_commands(svg_editor::plugin::CommandSet& commands);
```

The public header is `Plugin.hh`. The register function receives a temporary command set
owned by the loader. It copies command names and help text, so the DLL does not retain
references into registration storage.

Each command registers a name, a short help line, an effect hint (`Reads` or `MayChange`),
and a function with this shape:

```C++
Outcome command(
    svg_editor::plugin::ParsedCommandView command,
    svg_editor::plugin::PluginSession& session);
```

`ParsedCommandView::words` contains the command name at index zero and every parsed
argument after it. Quotes and brackets have already been handled by the normal tokenizer.
The view is valid only for the duration of the call.

The effect hint is not trusted as a correctness claim. It can be used for help grouping
and fast-path preparation, but the `Outcome` returned by execution says whether the
command produced a view, an event, or a refusal.

## Session API

`PluginSession` is a guarded host object. It exposes:

- document existence, root, node payloads, parent, children, SVG-id lookup, transform, and
  element count;
- `dispatch(const Intent&)` for one complete built-in-style instruction, including views,
  file operations, history navigation, and context changes;
- `apply(span<const TreeChangeIntent>, summary)` for one atomic tree transaction.

`TreeChangeIntent` is the batchable subset: `Create`, `Delete`, `Move`, `ScaleBy`,
`Group`, `Ungroup`, `AddTo`, `Front`, `Back`, and `Set`. History navigation and canvas
baseline changes remain single `dispatch` calls.

Within an `apply`, later steps read the transaction overlay. A group created in the first
step can therefore be named by its SVG id when its rectangle and text are created in
later steps. A refusal or exception rolls back every staged edit. A successful apply
performs one MVCCHive commit, adds one history position, and returns
`event::PluginTransaction`.

The summary supplied to `apply` is plugin-owned presentation text. It is retained in the
history event, so undo and redo replay the same description.

## Stats

`stats` takes no operands and reports the current document:

```text
stats
rect: 3  circle: 1  text: 2  (total 6, containers 1)
```

The root and character-data nodes are excluded. Non-container kinds are printed in
canonical order and zero-count kinds are omitted. All non-root containers are counted
together by the `containers` value and are excluded from `total`.

Without a document, the command returns the normal `NoDocument` refusal.

## Adding a plugin

Create a shared module that links `SvgEditor::PluginApi`, export the two ABI functions,
and register commands. The host does not link a plugin import library and plugins do not
receive raw MVCCHive access. All document operations cross the `PluginSession` virtual
boundary, which keeps tree storage, transaction rules, and history ownership in the host.

The fixtures under `Plugin/tests/` exercise first-wins registration, reserved names,
malformed and version-mismatched DLLs, registration and execution exceptions, parsed
argument views, incorrect effect hints, and atomic staged-id batches.
