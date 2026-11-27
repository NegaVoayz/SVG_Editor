# SVG Editor

An SVG editor built as a small pipeline: the text front end invokes an open user
command, that command emits zero or more closed frontend IR operations, and the
interpreter either handles them itself or asks the target type's registered handler to
translate them into closed backend intents. Model serves views, the Editor serves tree
edits, and FileSystem serves file and context operations. The design is split by role:
[Structure.md](Structure.md) is the overview and dependency map,
[Pipeline.md](Pipeline.md) covers the command, IR, Intent, and transaction path, and
[Model.md](Model.md) covers the tree, history and storage costs.
[Plugins.md](Plugins.md) defines the frontend IR, interpreter plugins, and runtime DLL ABI
and loading rules. The submission record is
split across [Process.md](Process.md), [QualityAssurance.md](QualityAssurance.md), and
[Consistency.md](Consistency.md); [Submission.md](Submission.md) defines how the tagged
archive is published and built.

## Architecture and extension design

The project separates four extension roles from the closed language between them:

| extension role | registration surface | termination rule |
| --- | --- | --- |
| shape/type provider | `DataPluginSet` with a `TypeDescriptor` and optional `data-kind` projector | produces one projected frontend entity or a typed failure |
| user command | `CommandSet` with a read, write or one-shot callback | produces closed IR operations or terminal command output |
| tree decorator | `BriefPluginSet` | contributes text fragments; the interpreter joins them |
| attribute handler | the target type's `SetProperty` handler | emits concrete typed Intent values |

The command boundary is open, but the language below it is not:

```text
open UserCommand
  -> closed IR operation, open frontend type
  -> interpreter type handler
  -> closed Intent operation, closed operand type
  -> Planner / Editor / FileSystem / Model
```

`ir::Operation` is a fixed variant. Plugins may register frontend types and their
projectors/handlers, but they cannot add an IR alternative, add a route, or emit more IR
from a type handler. The handler is the terminal translator for one
`(TypeId, OperationKind)` pair and receives only the `IntentFlow` actions allowed for
that boundary.

## Plugin assembly

There are two equivalent assembly modes:

- **Code-driven discovery:** the CLI scans the executable-adjacent `plugins` directory
  and loads every valid DLL in deterministic filename order.
- **Configuration-driven assembly:** `--config <file>` loads an ordered module list. A
  relative module path is resolved from the configuration file, `enabled: false` skips
  an entry, and `options` is accepted but ignored because the native ABI has no generic
  option payload.

Both modes use the same staging and publication path. A module exports its registration
functions plus `svg_editor_plugin_manifest`; configuration loading compares the declared
shape, command, decorator and attribute sets with what was actually registered. A
missing module, ABI mismatch, manifest mismatch, duplicate registration or activation
exception rejects the whole configured batch and unloads every module added by it.

```json
{
  "plugins": [
    { "module": "basic" },
    { "module": "stats" },
    { "module": "./directory" },
    { "module": "box", "enabled": false }
  ]
}
```

The detailed ABI, contribution schema and failure policy are in
[Plugins.md](Plugins.md).

## Before and after

The first implementation let frontend behavior remain open too far down the stack:

```text
Ui syntax -> plugin dispatch -> ExtensionOperation -> more dynamic routing -> backend
```

That blurred the distinction between a user command and an IR operation. A later
translator let plugins produce IR from IR, temporarily turning the IR-to-Intent layer
into a recursive interpreter and growing it beyond 1600 lines. Projection also probed
registered types one by one, making a `data-kind` map behave like an O(N) search list.

The current shape closes each boundary at the point where its semantics terminate:

```text
Cli -> Ui command registry -> Interpreter -> Planner -> Editor -> Model -> MVCCHive
                                        \-> FileSystem -> Model
                                                      \-> tinyxml2
```

- command phrases and frontend types are open at their registries;
- IR operations are closed and exhaustively dispatched;
- type handlers translate once into closed typed Intents;
- `data-kind` selection is one hash lookup with exactly one selected projector;
- a failed lookup or handler is terminal, with no order-dependent scan or fallback.

## Design decisions

- **IR is closed in operations and open in frontend types.** This keeps command syntax
  extensible without letting plugins invent a second executable language.
- **Intent is closed in operations and operand types.** A handler cannot add a backend
  field or reach around the Editor, FileSystem or Model.
- **Translation is direct.** A handler never emits IR, starts another command or asks a
  fallback handler to continue. The flow closes on the first failed Intent.
- **Mutually exclusive semantics run once.** A group cannot be probed as box, then match,
  then a generic shape; the selected `data-kind` determines the single path.
- **`Set<Field>` uses typed descriptors and member pointers.** Per-field template
  explosion and a runtime field-name table were both rejected. The plugin owns the
  mapping from its user-facing property to a concrete host field action.
- **Small units are enforced.** New or substantially modified source files stay below
  300 lines, functions stay below 80 lines with cyclomatic complexity below 4, and
  headers expose only APIs with real cross-file callers.
- **Type dispatch stays explicit.** Closed runtime data uses
  `std::variant + std::visit + handle<T>`; compile-time type mappings use
  primary-specialized templates with `static_assert(always_false<T>, ...)`. New
  `switch`, `constexpr if` or long same-value `if` chains require review.

## AI collaboration checks

The architecture rules were refined in response to concrete failures, not only style
preferences:

| failure | correction |
| --- | --- |
| An underspecified IR extension point became an open operation/parser/router design. | Commands are open; IR operations are fixed; frontend types close when they become Intent values. |
| A plugin translator generated IR from IR and the translator exceeded 1600 lines. | Handlers translate directly to closed Intent values; translator responsibilities were split into smaller units. |
| Projectors were tried in registration order. | Globally unique `data-kind` selectors use a hash lookup and select exactly one path. |
| Field-generated `Set` templates became combinatorial, while a runtime name table removed plugin ownership. | `Set<Field>` carries a member-bound typed descriptor, and the type's registered handler owns property dispatch. |
| Large `switch`, `constexpr if` and `if` chains spread closed-type handling across files. | Exhaustive visitors and primary-specialized templates replace them; additions require an explicit review of the lower-complexity alternatives. |

The review evidence and commit-level history are recorded in
[Process.md](Process.md#boundary-ambiguity-and-over-generalization), and the automated
size, complexity and documentation gates are described in
[QualityAssurance.md](QualityAssurance.md#structural-limits).

## Architecture decision records

The decisions that are easiest to misread from the implementation are recorded as ADRs:

- [ADR-0001](adr/0001-attribute-extension-contract.md): one plugin-registered
  `SetProperty` handler owns its type's attribute mapping and emits typed field actions.
- [ADR-0002](adr/0002-unknown-type-readback.md): unknown optional `data-kind` values
  remain raw SVG, while a selected projector failure is terminal.
- [ADR-0003](adr/0003-dirty-and-decorator-semantics.md): dirty markers come from retained
  MVCC predecessors, and decorator fragments combine in registration order.

The [ADR index](adr/README.md) records status and scope.

## Generated metrics

The repository includes a Git-ref-based generator for production source inventory and
complexity deltas:

```sh
python docs/metrics/generate_metrics.py --base final --target HEAD
```

It measures `.cc` and `.hh` files from Git archives, excludes tests/build output and
splits the result into `core`, `assembly` (`Plugin/` plus the CLI composition root) and
`plugin` (`Plugins/`). The generated [metrics snapshot](metrics/snapshot.md) is committed
with the generator so figures are reproducible rather than hand-maintained.

## Requirements

- A C++23 toolchain. That is the language this project is written in;
  [MVCCHive](https://github.com/NegaVoayz/MVCCHive) is written in C++23 too.
  P2593 - a `static_assert(false, ...)` in a discarded branch of an `if constexpr`,
  which is what makes an instruction with no handler a build error here - is one of the
  C++23 features the code relies on rather than merely benefits from, so the floor is
  GCC 13 or Clang 17 and up.
- CMake 3.28 or newer, which is the floor MVCCHive itself declares.

## Building

```sh
cmake --preset default
cmake --build --preset default -- -j 16
ctest --preset default --output-on-failure -j 16
```

The first configure fetches MVCCHive and tinyxml2 at the versions pinned in
`Model/cmake/` and `FileSystem/cmake/`. A package config found by `find_package` or a checkout pointed at by the
matching `FETCHCONTENT_SOURCE_DIR_*` variable avoids a download:

```sh
# uses ../MVCCHive as it is; tinyxml2 still needs a package or local source
cmake --preset local-dep
cmake --build --preset local-dep -- -j 16
ctest --preset local-dep --output-on-failure -j 16
```

`release` is the same as `default` with `CMAKE_BUILD_TYPE=Release`. To move the
dependency instead of taking it from next door:

```sh
cmake --preset default \
  -DSVG_EDITOR_MVCCHIVE_REPOSITORY=https://host/mirror/MVCCHive.git \
  -DSVG_EDITOR_MVCCHIVE_TAG=v2.2.0 \
  -DSVG_EDITOR_TINYXML2_REPOSITORY=https://host/mirror/tinyxml2.git \
  -DSVG_EDITOR_TINYXML2_TAG=11.0.0
```

The normal build also creates `Ui/plugins/basic.dll`, `Ui/plugins/stats.dll`,
`Ui/plugins/directory.dll`, `Ui/plugins/star.dll`, `Ui/plugins/box.dll`, and
`Ui/plugins/match.dll` beside the executable. Plugin modules must be built with the
same C++ toolchain as the host.

## Running

```sh
build/ninja-local-dep/Ui/svg-editor.exe     # the prompt, one instruction per line
build/ninja-local-dep/Ui/svg-editor.exe "init; create g markers; create rect box 0 0 10 10 #ff0000 in markers; tree"
build/ninja-local-dep/Ui/svg-editor.exe --config plugins.config.json "init; stats; dir"
```

The interactive prompt starts with `svg-editor <version> — type 'help' for commands`.
The prompt is `svg>`, `help` lists the commands, and one line may hold several
instructions separated by `;`. A view is printed as what it describes; a change comes
back as a structured event, and a refusal as a typed reason, both rendered here by the
ui layer. A line whose first non-space character is `#` is a comment and runs to the end
of the line. Quoted text accepts `\"` and `\\`. `transform=""`, a whitespace-only
transform value and `transform="none"` all mean the identity transform. A session starts
without a document:

A create reports the element as `kind#id`. It reports the parent only when the command
named one: a default root insertion is `g#markers created`, while an explicit position is
`rect#box created in g#markers`.

`zoom <factor>` sets the text front end's display scale and answers `zoom 2x`, for
example. The factor must be finite and positive. Zoom is view state: it can be set before
`init` or `read`, changes no node, and adds no commit to `history`.

`init` makes an empty document, and `read` makes one from a file. Before either,
document commands are refused with `error: no document. use 'init' or 'read' first`;
`help` and `dir` are answered without a document.

```
svg> init
canvas 800x600 created
svg> create g markers
g#markers created
svg> create rect box 0 0 10 10 #ff0000 in markers
rect#box created in g#markers
svg> create text title 20 40 "My Diagram"
text#title created
svg> tree
svg (800 x 600 user units)
├── g#markers
│   └── rect#box  fill=#ff0000 x=0 y=0 w=10 h=10
└── text#title    (20,40) text="My Diagram"
```

The instructions are:

| what                                            | what it does                                              |
| ----------------------------------------------- | --------------------------------------------------------- |
| `tree [id]`                                     | the tree, the whole document by default                    |
| `show <id>`                                     | one element's attributes, and the parent it hangs from     |
| `history [n]`                                   | edits around HEAD, newest first; 20 by default |
| `zoom <factor>`                                 | the display scale, without changing the document            |
| `stats`                                         | count non-root elements by kind, loaded from `stats.dll`    |
| `canvas` / `canvas <w> [h]`                     | read the document's size / set it, and start the history over |
| `create rect <id> <x> <y> <w> <h> [fill]`       | a rectangle                                                |
| `create circle <id> <cx> <cy> <r> [fill]`       | a circle                                                   |
| `create ellipse <id> <cx> <cy> <rx> <ry> [fill]` | an ellipse                                                |
| `create line <id> <x1> <y1> <x2> <y2> [stroke]` | a line                                                     |
| `create polygon <id> "<x,y ...>" \| <x> <y> ... [fill]` | a closed polygon from at least three coordinate pairs |
| `create text <id> <x> <y> "content"`            | a text element, and the character data inside it           |
| `create g <id>`                                 | a group                                                    |
| `create box <id> <x> <y> <w> <h> "label" [fill]` | a labelled box: a marked group with a rectangle and text |
| `create match <id> <x> <y>`                     | a red-headed match with a yellow body                      |
| `delete <id>`                                   | the node and its descendants                               |
| `move <id> <dx> <dy> [transform\|params] [cascade\|restrict]` | a node's params or transform, or a container's descendants |
| `scale <id> <factor> [transform\|params] [cascade\|restrict]` | a node's params or transform, or a container's descendants |
| `set <id> <attr> <value>`                       | one editable attribute; `id`, parent and children are not attributes |
| `group <newGid> <id> <id> ...`                  | a new group, taking those nodes' place                     |
| `ungroup <gid>`                                 | the group's children, back in its place; top-level groups are refused |
| `addto <gid> <id>`                              | the node, as the last child (the front) of a container     |
| `front <id>` / `back <id>`                      | the ends of the child order, the last child in front       |
| `undo` / `redo` / `checkout <commit> [n]`       | one instruction back, forward, or to a commit shown by `history`; checkout also prints its timeline |
| `init [w] [h]`                                  | a fresh document, 800x600 by default                       |
| `read <file.svg>`                               | read a document                                            |
| `save [file.svg]`                               | write it, where it was read from by default                |
| `dir`                                           | list the process's current directory, loaded from `directory.dll` |
| `help` / `exit`                                 | show the command list / leave the editor                   |

`dir` lists the direct children of the CLI process's current working directory. It
does not use the last read or save path and does not change the worktree, document,
source path, dirty state, or history. Directories are printed first, then ordinary
files, then other entries; each group is sorted by UTF-8 name bytes. A symbolic link is
classified by its target without descending into a linked directory: a link to a
directory prints `[DIR]`, a link to a regular file prints `[FILE]`, and a broken link or
another special entry prints `[OTHER]`. Hidden entries are included, `.` and `..` are not,
and an empty directory prints `(empty directory)`. `dir` takes no path arguments; a
listing failure prints `error: cannot read directory: <absolute-current-path>` and leaves
the session ready for the next instruction.

`stats` is a read-command plugin, `dir` is a one-shot command plugin, and `box` and
`match` are combined data/command/type-handler plugins. Core document commands and plugin
commands share one registry with
read/write/one-shot capability variants. The CLI tokenizes a line once, checks registered
multi-word phrases such as `create box`, and otherwise reports an unknown command.
Plugins placed in the directory next to `svg-editor.exe` appear in `help`; malformed DLLs
and invalid registrations are rejected without preventing the editor or other plugins
from running. `SVG_EDITOR_PLUGINS_DIR` overrides the directory, which is useful for
checking behavior with no plugins. `--config <file>` selects an ordered plugin list
instead, with manifest validation and all-or-nothing batch rollback. See
[Plugins.md](Plugins.md) for the ABI, configuration format, command flows, closed IR,
Intent-only handlers, and projections.

Every `set` line becomes the same closed `SetProperty` frontend operation carrying an
entity id, property tag, and original value text. The interpreter resolves the projected
type and invokes its registered `SetProperty` handler. Basic parses ordinary SVG fields;
Box and Match map their virtual properties to owned backend fields. A missing or unknown
type handler is a final failure and never falls back to `base_type`. Virtual types are
selected by a unique group `data-kind` lookup; an unknown marker or an unloaded projector
plugin leaves the group as ordinary SVG.

Every `create` also takes `in <gid>`, which is where the element goes: without it, the
element is the last child of the root. A node is named by its SVG id; `/` or `svg` names
the root. `svg` is reserved for the root: `create` and `group` refuse it as an id, and
`read` renames a non-root element that carries it, printing a warning with the new id.
The hive's internal handle is not part of the command language.

A box is a virtual frontend entity supplied by `box.dll`. It is one instruction and one
history entry even though the backend stores three ordinary elements. `status-rect` and
`status-label` are owned children of `g#status`, which carries `data-kind="box"`.
`tree` always follows the stored SVG structure, so it shows `g#status`, `status-rect`,
and `status-label`. `show status` exposes the virtual `box#status` entity. The
`data-kind` value remains in the stored SVG to reconstruct the virtual type; `box.dll`
adds `(box)` to the raw anchor row.
Reading an SVG reconstructs the same virtual box without interpreter-maintained identity
state. Setting the box's fill updates its group and outline together, while `x`, `y`,
`width`, `height`, `text`, `content`, and `label` edit the outline or label. A box cannot
be ungrouped and unsupported properties return typed plugin errors. If the label child is
missing, a text edit is refused by the plugin rather than falling through to a backend
selector error. Without `box.dll`, a marked group is just an ordinary `g` with visible
children, and the ordinary generic brief may show its `data-kind` property.

A match is a virtual frontend entity supplied by `match.dll`. `create match m 10 20`
writes one marked group, a red circle, and a yellow rectangle in one transaction flow.
The circle defaults to radius `1`; the rectangle is `(-0.5,0)` to `(0.5,-3)` in the
group's local coordinates. The frontend exposes one `match#m` entity with typed
`head-radius` and `body-length` properties:

```text
svg> create match m 10 20
match#m created
svg> show m
match#m  parent=svg
  head-radius=1
  body-length=3
  transform=translate(10 20)
svg> set m head-radius 2
match#m updated: head-radius=2
svg> set m body-length 5
match#m updated: body-length=5
```

Changing `body-length` updates the rectangle's height and top edge together so its lower
edge stays at the group origin. Both sizes must be greater than zero. The circle and
rectangle ids are hidden from frontend targeting, and SVG save/read reconstructs the same
virtual match. Without `match.dll`, the marked group renders as an ordinary `g`.

### Polygon elements

A polygon is a closed shape defined by an ordered list of points. Both forms below create
the same polygon:

```text
svg> init
canvas 800x600 created
svg> create polygon tri "0,0 10,0 5,10" #336699
polygon#tri created
svg> create polygon bare 0 0 10 0 5 10 red
polygon#bare created
svg> show tri
polygon#tri  parent=svg
  points="0,0 10,0 5,10"
  fill=#336699
```

The quoted form is `create polygon <id> "<x,y ...>" [fill] [in <gid>]`; the bare form is
`create polygon <id> <x> <y> ... [fill] [in <gid>]`. In the bare form, pair words such as
`0,0 10,0 5,10` are accepted too. A trailing fill is recognized after a complete sequence
of coordinate pairs, so the two forms produce identical structured intents and saved SVG.

Each coordinate uses the normal geometry syntax, including user units, percentages and
named length units. Coordinates can therefore retain units independently per point value.
A new polygon needs at least three coordinate pairs; an odd number of coordinate values
is invalid. The closing edge back to the first point is implicit, so the first point must
not be repeated at the end of the list.

Replace the list with `set <id> points "<points>"`:

```text
svg> set tri points "0,0 20,0 10,20"
polygon#tri updated: points="0,0 20,0 10,20"
```

`move` and `scale` update every point when they edit the polygon's parameters. A polygon
that already carries a transform follows the transform-boundary rule described below.
The point list appears in `show` and `save`, and reading the saved `<polygon>` restores the
same ordered points.

### Element opacity

Every SVG element represented by the editor supports `opacity`. Set it with
`set <id> opacity <number>`, where the number is finite and lies in the inclusive range
`0` through `1`. A value of `0` makes the element fully transparent; `1` is fully opaque.

```text
svg> set tri opacity 0.5
polygon#tri updated: opacity=0.5
svg> show tri
polygon#tri  parent=svg
  points="0,0 20,0 10,20"
  fill=#336699
  opacity=0.5
```

The value is a property of the whole element, not of its fill or stroke colour. On a
group it applies to the composited group and therefore to its rendered descendants, as
SVG defines. It is independent of colour alpha; this supported SVG subset does not accept
alpha-bearing colour values such as `rgba(...)`.

Omitting `opacity` means SVG's initial value of `1`. Setting or reading it stores the
attribute explicitly, including `opacity=1`, and `save` serializes that stored value.
Values below `0` or above `1` are refused before a transaction with
`error: opacity must be between 0 and 1, not <value>`. Text that is not a finite floating
point number, such as `nan` or `inf`, is rejected at the command boundary with
`error: cannot read '<value>' as opacity: a finite number from 0 to 1`. In either case,
the element and its history remain unchanged.

Quotes group words that contain spaces, which is how text content and file paths are
written. A quote or backslash inside one is written `\"` or `\\`, and the same escaping
is used when the front end prints a value, so the displayed field can be pasted back
unchanged. Quotes do not make an SVG id valid: an id is an XML name, so
`create g "a b"` is refused.

`transform` applies the move or scale to the node's transform matrix. Every SVG node has
that field, so it works for a shape, a text, a group and the root alike. `params` changes values
directly. `restrict` limits the edit to the node itself: on a leaf that is its params, and
on a container it is the container's own transform, so the message is
`g#node2 moved by (0, 100)`. `cascade` changes every descendant's params. A non-container
has no container descendants, so its cascade changes that node's own params. With no
selector, `move` and `scale` use `params` and `cascade`. A node that already carries a
transform is a coordinate-system boundary too: a parent-space offset written into its
params would be read in its local units, so the operation pre-multiplies its matrix
instead. This applies to the node the instruction
named as well as to a transformed descendant; an untransformed node still changes its
params by default. When a cascade reaches such a descendant, it pre-multiplies the move
or scale into that descendant's matrix and leaves the subtree below alone, because the
new matrix already covers it.

A `move` answer uses one sentence for every mode: `<target> moved by (x, y)`. A cascade
adds how many inner elements changed: `g#g1 moved by (5, 7) (3 elements)`. The
mode is still in `event::Moved`, but is not repeated in the prose.

Other edit answers keep the subject first as well: `g#gg created (2 elements)`,
`g#gg ungrouped into g#layer (2 elements)`, and `circle#c1 scaled by 2`. A text edit
reports its value directly: `text#t updated: text="Hello World"`.

A transform list is one or more of `translate(x [y])`, `scale(x [y])`,
`rotate(deg [cx cy])`, `skewX(deg)`, `skewY(deg)` and `matrix(a b c d e f)`.
The list is composed into one matrix when it is read. `show` and a saved file print that
matrix in TRS+skew form - `translate(...) rotate(...) scale(...) skewX(...)` or
`skewY(...)` - leaving out identity steps. Both skew decompositions are exact, so the
shorter rendering is printed; a tie prefers the smaller absolute skew angle. A plain
`skewX(15)` or `skewY(15)` therefore reads back unchanged, while `rotate(30 10 20)` reads
back as `translate(11.339746 -2.320507) rotate(30)`.

Moving or scaling an empty container is refused with
`error: cannot move or scale an empty group: g#node2`; a loaded-only container kind
names its element in the same sentence. Such an edit would be
invisible, but a shape inserted into that container later would inherit the displaced
coordinate system.

`init`, `read`, `save`, and `canvas` establish an IO baseline. At that baseline `undo`
says `error: undo not allowed after io command`; once an edit has been made, undo works
until the baseline is reached again. Undo and redo report the edit outcome they move:
`undo: rect#box moved by (5, 7) (HEAD 2)` and
`redo: rect#box moved by (5, 7) (HEAD 3)`.

`history [n]` shows newest commits first and the baseline last. `n` counts neighboring
checkpoints, split between the future above HEAD and the past below it; when one side
reaches an end, the other side grows. Baseline, HEAD, and the newest commit remain visible
as anchors even when they fall outside that window. A line such as
`... 7 commits folded ...` reports an omitted range between visible checkpoints, and is
omitted when that range is empty.
`init`, `read`, `save`, and `canvas` establish a new baseline and therefore cut the
editable part of the list back to nothing.
`checkout <commit> [n]` moves straight to that commit, keeping the rest of the branch
available for redo, then prints the retained timeline with the new HEAD marked. The
timeline uses the same default cap of 20 neighboring commits as `history`; `n` overrides
it. Checking out the commit that is already HEAD answers
`checked out <commit> (no effect)` before the timeline.

Checkpoints reuse the checkout id they preserve, while `init`, `canvas`, and a `read`
chunk create real commits. A read creates its root in the first load commit rather than
creating and then replacing a throwaway root, so a one-chunk read advances the visible
sequence by one.

`show` prints the node's parent on its heading when it is not the root, then one
indented line for each group of attributes:

```text
svg> show c1
circle#c1  parent=g#markers
  cx=100 cy=100 r=20
  fill=red
```

Two lengths only add up inside one system: mm and cm are metric, in, pt and px are
defined against the inch, and the two are never mixed - not even where the arithmetic
is exact, because a document holding `1mm + 1in = 26.4mm` no longer says that two
systems were written. The refusal names the two sides, so `1in` against `1cm` says
which of them is imperial.

Canvas sides must be positive. Shape dimensions and radii may be zero, but not
negative. Display text uses up to six decimal places, falls back to the exact spelling
when rounding would show a present value as zero, and suppresses negative zero.
Files use the shortest spelling that reads back as the same `float`, so a sub-micro
geometry value is not rounded away and float32 noise does not become a long decimal.

`read` parses the SVG subset the model represents and assigns ids to unnamed
non-root elements, printing one `warning:` line for each generated id. `save` writes
that model tree back as deterministic UTF-8 SVG. Elements or attributes outside the
subset are refused rather than silently dropped; [Model.md](Model.md#svg-file-io) lists
the accepted syntax. The root keeps its `xmlns` and `viewBox`; text elements keep
`text-anchor` and `font-size`. Both commands report the number of non-root SVG elements:
`read diagram.svg (12 elements)` and `saved to diagram.svg (12 elements)`.

## Modules and dependency rules

| target              | directory           | links                              |
| ------------------- | ------------------- | ---------------------------------- |
| `SvgEditor::Model`  | `Model/`            | MVCCHive                           |
| `SvgEditor::FileSystem` | `FileSystem/`   | Model, Protocol, tinyxml2          |
| `SvgEditor::Protocol`   | `Protocol/`     | Model; backend-only vocabulary     |
| `SvgEditor::Ir`         | `Ir/`           | Model values; frontend data, operations, flows and results |
| `SvgEditor::Editor` | `Editor/`           | Model, Protocol                    |
| `SvgEditor::Planner`| `Planner/`          | Model, Editor, FileSystem, Protocol |
| `SvgEditor::Interpreter` | `Interpreter/` | Ir, Planner                        |
| `SvgEditor::Plugin` | `Plugin/`           | PluginApi, Interpreter             |
| `SvgEditor::PluginApi` | `Plugin/`        | Ir, Interpreter API                |
| `SvgEditor::Ui`     | `Ui/`               | Ir, Interpreter                    |
| `Cli`               | `Ui/`               | Ui, Interpreter, Plugin, Model, FileSystem |

`Ui/` holds the text front end, value syntax, native directives, core command
adapters, and rendering. Basic owns the ordinary SVG `create` commands and type-specific
`set` interpretation. `Cli` is the small executable around it and the composition root:
it owns the document, constructs Editor and FileSystem, gives Planner to the Interpreter,
and loads commands, data, and operation handlers into their registries. What it must not
do is decide what an instruction means.

The CLI links `SvgEditor::Plugin`, which loads DLLs from the executable-adjacent `plugins`
directory. Read command callbacks receive `ir::ReadFlow`, write callbacks receive
`ir::Flow`, projectors receive `ReadIntentFlow`, and type handlers receive `IntentFlow`.
Those intent facades are ordinary structs backed by function-pointer tuples; they have
no virtual functions or vtable. No plugin receives a backend handle, mutable frontend
model, or nested transaction. The plugin API is header-only so a plugin does not need
host imports.

Only `Model/` may *use* MVCCHive: its transactions, commit ids and virtual ids are
Model's business, and an edit or a read from any other module goes through Model's
own API. `Document` holds the arena by value, so the hive's headers are on every
module's include path and the link line cannot express that rule - the `layering`
test reads the sources instead and fails if a module outside `Model/` names it.
