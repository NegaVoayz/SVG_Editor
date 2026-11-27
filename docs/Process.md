# Development Process Record

This record describes how the SVG editor was specified, changed and checked. It is part of
the submission, not a tutorial: [README.md](README.md) explains how to use the program,
[QualityAssurance.md](QualityAssurance.md) records the verification strategy, and
[Consistency.md](Consistency.md) describes the automated self-check. The
[project construction log](Process.md#project-construction-log) traces the architecture
from the first module map through the released structure. The
[AI-assisted iteration review](Process.md#ai-assisted-iteration-review) records
representative problems found in AI-produced advice, documents and code and the evidence
used to correct them. [Submission.md](Submission.md) records how the tagged archive is
retargeted, refreshed and built.

## Scope and baseline

The submission baseline for the A-08 through A-13 issue round was commit `3bd350437bf1ebf36022ce1445e3964e028951d3`.
Before making changes, every reported defect was reproduced against the built CLI, and
every design claim was traced to its implementation or test. The resulting work kept the
existing architecture:

- `Ui` owns text syntax and user-facing wording.
- `Planner` routes typed backend intents.
- `Editor` turns one change intent into one Model transaction.
- `FileSystem` owns SVG/XML parsing, serialization, paths and context baselines.
- `Model` owns the tree, history, and storage.
- `Protocol` contains the typed vocabulary shared by those modules.

The later runtime-command extension kept those boundaries. `Editor` staging was first
factored into a caller-owned transaction in `a91b427`, and `741564a` added the versioned
plugin ABI, executable-adjacent DLL loader, dynamic help and the `stats` plugin. Its
initial guarded `PluginSession` was later replaced by the capability-specific read,
write, projector, and intent flows described below. Plugins never receive the raw hive.

## Closed IR and Intent-only type translation

The 2026-11-25 frontend split established the boundary:

```text
Ui -> Interpreter -> Planner -> Editor / FileSystem / Model
```

`Ir` owned frontend data, operations, references, results, and transaction flows;
`Protocol` remained internal to the interpreter/Planner boundary. The follow-up review
found that operation extensibility had crossed that boundary: an `ExtensionOperation`
alternative, extension parser registry, dynamic access/level, and `route()` table
described plugin syntax inside the supposed closed frontend protocol.

The 2026-11-26 redesign fixed the boundary:

```text
open UserCommand
  -> closed IR
  -> type-specific interpretation
  -> closed Intent
  -> backend
```

User commands now register as read, write, or one-shot callbacks. A write callback can
request `ir::Flow`, parse dynamically, read staged data, and emit arbitrary numbers of
closed IR operations in one transaction. A one-shot callback returns exactly one IR
operation at an independent boundary.

`ExtensionOperation`, its parser registry, dynamic `access`/`level`,
`OperationRoute`, `DispatchTarget`, `route()`, and the separate `SetFunction` were
removed. Each operation alternative declares `kind`, `access`, and `level` as
`constexpr` members. `OperationKind` remains the stable key for core dispatch, the
`(TypeId, OperationKind)` handler registry, and the ABI.

Type plugins no longer translate IR to more IR. They register one handler per supported
operation and receive `TargetContext` plus `IntentFlow`; each handler emits any ordered
sequence of closed typed actions. Missing handlers are final and do not fall back to
`base_type`. Data projectors similarly receive the concrete `ReadIntentFlow` facade and
can query `ShowChildren`, `Show`, and the direct `HasChanged` row check.

Basic's `create ...` forms and Box/Match creation moved to write command callbacks that
emit closed `CreateNode` and property operations. Core document commands moved into the
same command registry as one-shot handlers, while `tree` and `show` became read
commands; `help`, `exit`, comments, and `zoom` remain native Ui directives. The breaking
command and handler signatures first moved the plugin
ABI to version `9`. Adding `HasChanged` and `ChangeView` to the IR, Protocol read
vocabulary, and backend views moved it to version `10`; the check passes the entity row
through without virtual-type remapping.

The display split then reduced both frontend and backend reads to `Show` and
`ShowChildren`; the recursive `ShowTree` operation was removed. `tree` and `show` are
read commands: `ir::read_tree` recursively emits ordinary reads and `ir::read_node`
emits the same node-plus-brief sequence. Model `children()` exposes
`std::generator<Id>`, preserving the linked sibling order and avoiding a materialized
child vector at each level. Compact node text moved to ordered brief contributors: the
core emits the name, while Basic, Box, Match, and the global star plugin decorate it.
Tree reads use raw SVG projection; virtual types remain visible through `show` and
targeted operations. Empty fragments are skipped and the interpreter joins the rest
with single spaces. This added the brief registration entry point and moved the plugin
ABI to version `11`.

The review covered all three extensibility boundaries: dynamic commands may emit many
IR operations, type semantics may emit many typed actions, and neither may add
vocabulary to their closed catalogs. Flow tests cover read/write isolation, a dynamic `say`
command, rollback and exception recovery, staged read visibility, one-shot history
navigation, and a type handler that queries and writes multiple intents in dynamic
order.

The next boundary pass removed the virtual intent hierarchy. `Set` became
`Set<Field>`, `IntentCatalog` became a compile-time list, and each host session now
owns a tuple of ordinary callbacks over an opaque context. Planner, Editor, and
FileSystem dispatch through concepts and template specializations. Plugin ABI 14
requires every host and plugin to be rebuilt together. The same pass added negative
compile contracts for a missing catalog slot, Editor field binding, or host callback,
so a new field cannot silently fall through an unknown runtime type.

## Change method

Each issue followed the same loop:

1. Reproduce the behavior with the CLI or a focused unit test.
2. Identify the layer that owns the invariant, rather than patching only the visible
   command.
3. Represent invalid states with explicit types and compile-time dispatch.
4. Add a regression test at the narrowest useful level and an end-to-end CLI test when
   output or history behavior was involved.
5. Build with warnings as errors and run the full test suite.
6. Commit one coherent change with the `Type: concise description` message convention.

This kept fixes reviewable and made regressions attributable to a single decision.

## Project construction log

This log groups the commit history into architecture-level phases. It is deliberately not
a list of every feature: each row records what shape the system had, what structural work
moved it forward, and which problem or violated boundary forced the next correction. It
also distinguishes user-directed redesigns from changes initiated by the implementation
work, because both affected the architecture and the second kind sometimes produced
layers that had to be removed later. The commit sequence can be reconstructed with:

```sh
git log --reverse --date=short --format='%h %ad %s'
```

| period | structure and work | problem or design correction | key commits |
| --- | --- | --- | --- |
| 2026-10-16: designed skeleton | The project began as a module map and empty CMake targets. The initial design had a typed `Ui -> Planner -> Editor -> Model -> SwapDiffHive` pipeline, an RAII transaction around every user edit, Protocol values shared across the boundary, and the text front end as composition root. Model alone could use the hive. | The design claims had no executable counterpart yet. The first vertical slice and pipeline test made the ownership and routing rules testable instead of aspirational. | `f6e121f`, `d744116`, `8b60141`, `1857581`, `91418f5`, `602eae6`, `ba7b012` |
| 2026-10-16: first vertical feature path | Model gained a tree, lengths, canvas resets, sibling order and shape vocabulary. Views became data rather than pre-rendered strings, so UI alone owned wording. The Editor vocabulary expanded to create, move, scale, group, ungroup and reorder operations. | The first files mixed several decisions as features accumulated. Handlers, protocol types and parsing responsibilities needed smaller structural boundaries before more commands were added. | `d24a646`, `0ebc161`, `05becb9`, `8648fec`, `282b23b`, `b16a985`, `2ce964f` |
| 2026-10-16 to 2026-10-17: modular decomposition | The Editor was split by the decision being made: create, history, payload and structure. Protocol was split into intents, node references, outcomes and views. The UI parser was split into command, create, syntax and value files; verb readers became table rows, and create became one intent with six element alternatives. | Per-command `if` chains and declaration-only helper layers made additions easy to route inconsistently. Explicit tables and primary-template `static_assert` failures replaced duplication, while the help test made the verb table observable. | `92bb10a`, `bb05270`, `9bbbcfb`, `d5b837c`, `7017912`, `e6b5abc`, `4612f2e`, `bd7608d` |
| 2026-10-18: user-directed storage-engine pivot | On the user's direction, the tree moved from four `SwapDiffHive` arenas - nodes, parent links, child links and sibling edges - to one MVCCHive of `Node` records that carry their own tree links. Diff ids became MVCCHive virtual ids, and history moved to exact hive checkouts. | The four-way layout had split one logical edit into several small records and parallel histories. It minimized individual rows while increasing write amplification, coordination, and the number of places that had to agree about one edit. One record store and one checkout removed that cost and left a substantially smaller, more direct model: the node and its place in the tree travel together, and one commit describes one edit. | `0a2b289`, `073f25a`, `ded772b`, `2e8b9e0`, `ad3b588`, `ae5d53a`, `55162dd` |
| 2026-10-18: protocol semantics and temporary I/O debt | The protocol gained structured outcomes and refusals, set-attribute intents and touched-node results for undo/redo. A tinyxml2 adapter, SVG reader, writer and assigned-id reporting were added under `Model/FileSystem`, so file I/O could grow behind a seam. | Model still owned the tree, and the temporary placement gave Model knowledge of XML, file paths and a parser dependency. This was usable feature growth but violated the intended top-level I/O role and became explicit architectural debt. | `eed2a6e`, `d2449ef`, `a71ca99`, `f1a3ef1`, `2fb35bf`, `60ac415`, `42695c6`, `50945e9`, `dd36a1b` |
| 2026-10-19: coordinate systems and history semantics | Transform lists became linked semantic operations that materialize as matrices. The Editor distinguished `params`, `transform`, `cascade` and `restrict`, stopped cascades at transformed descendants, and added rotate-center and skew support with stable decomposition and formatting. | Early moves mixed local and parent spaces, transformed containers behaved differently from leaves, and empty or restricted container edits could be invisible. The corrected rule is that a coordinate-system boundary receives the operation in its own matrix. | `dcb5ef1`, `7968156`, `a489d01`, `01e03bd`, `2c2d7cd`, `5ac82f2`, `2eeb662`, `20642d7`, `878851f` |
| 2026-10-19 to 2026-10-22: replayable history and one output model | History gained replayable edit outcomes, one explicitly assigned MVCCHive commit id, checkout, baseline windows and capped timelines. Node fields, event targets, tree/show/save order and user-facing sentences were unified around Protocol data. | The UI and Model had drifted in field order and message forms, while undo/redo could lose the event that described a commit. The first replay implementation then added a second `GlobalCommitId` and a global-to-local hive mapping; the user exposed that compensating layer by asking whether MVCCHive itself accepted an explicit commit id. `d56184e` removed the second identity and used the hive's native commit id for every participating hive. | `9b7236a`, `90b828c`, `d56184e`, `d6beeff`, `f1eedb6`, `37970cc`, `435284d`, `adf7b3b`, `cface72` |
| 2026-10-22: compile-time and ownership audit | Element naming became an explicit type-to-name mapping; exhaustive dispatch was enforced across visitors; source audit fixes removed nullable or accidental paths. Floating and transform formatting gained exact read-back behavior. | Duplicate stateless naming visitor structs had already accumulated in `SVGNode.hh` and the writer. The first consolidation still put an overloaded `of()` facade over a nested template, so a missing mapping failed through ordinary overload resolution before it reached the intended `static_assert`. The public primary template became the single failure point, and audit rules were written into the structure. | `0cd4efb`, `d754d9e`, `95db9b5`, `87c1424` |
| 2026-10-23: composites, schema and the I/O boundary repair | Atomic box creation introduced a composite that writes several nodes in one transaction. SVG kind registration and composite edits were made exhaustive. `if constexpr` chains in SVG reading and several projections became explicit function-template dispatch. A reflection-cpp schema attempt using empty marker fields was replaced by descriptors that bind an SVG name directly to a member; line rendering moved toward FileSystem. Staged tree replacement then let FileSystem become a top-level peer of Editor, with Planner routing typed file intents. | The accepted Model-owned I/O debt became the main violation to repair. The final graph has one write owner for tree edits and another for context/file operations, while both reach Model through explicit APIs. | `e32b68c`, `585da16`, `9b1cc75`, `cb406ef`, `31ef2d1`, `89ba608`, `94dbc1e`, `299451a`, `dd132b5`, `c6013ab` |
| 2026-10-24: value ownership and live views | Nullable schema pointers became optional values, `get_if` inspections became alternative checks, history views became references to the Editor's live deque and cursor, and undo/redo outcomes became `std::optional` values. Absent lengths became explicit, and stored event names were reduced to their required size. | Shared pointers and copied history snapshots obscured ownership and could show stale history after an edit. The corrected model is value ownership for retained entries, references for live views, and explicit alternatives instead of nullable type inspection. | `829c31e`, `137c3f7`, `f49e009`, `ea0ae42`, `4595db4`, `c8b13fb` |
| 2026-10-25: completed feature set and release engineering | Polygons, opacity, bare polygon coordinates, non-committing zoom and precise malformed-box diagnostics completed the implemented SVG subset. MinGW large-object support made the growing translation units build. Process, quality, consistency and submission chapters introduced executable delivery checks. | The self-check itself exposed stale untracked notes, a misclassified CLI launch failure and a non-reproducible build path. Those were repaired, and A-17 and A-18 added the broader construction record and the moving-tag archive policy. | `1de962e`, `dadf0b2`, `99d3aea`, `4e36e4c`, `0ce542d`, `80ee9d2`, `6b673dd`, `f370c29`, `13ad4ad`, `b399ccd`, `bb18563`, `06313dc` |
| 2026-11-27: closed typed boundaries and the 2.2.0 storage refresh | MVCCHive is pinned to `v2.2.0`; plugin ABI 13 introduced validated `DataKind` selectors and typed container/text creation; `Set` and the shared `ModelValue` parser keep editable values typed; plugin registration publishes atomically; and a failed Intent remains sticky on its flow. Large Editor, Interpreter, storage, plugin, UI and test translation units were split under the repository size gate. | Selector probing could make plugin order observable, unchecked marker strings could bypass the closed type model, and a plugin could ignore a nested failure and still let its outer flow commit. MVCCHive 2.2.0 also changed automatic commit-id behavior, so real edits now take the process-wide next id while an argument-free empty transaction remains a no-op. | `de43107` |
| 2026-11-27: vtable-free typed intent contracts | `Set<Field>` replaced the field-wide runtime `Set` variant; a compile-time `IntentCatalog` and function-pointer `IntentServices` tuple replaced the virtual `ReadFlow`/`ReadIntentFlow` hierarchy; ABI moved to 14; Basic now binds an SVG element name to its create callback only during registration; Match computes `temperature` into a head fill without adding stored state. | A field-name set would require `M*N` variants or unsafe name collisions, while a virtual intent facade kept the vtable the design was intended to remove. The catalog/function-pointer form keeps concrete action types, compile-time completeness, and a stable plugin boundary without runtime type tags. | `b57b91f` |
| 2026-11-27: extension-point audit and quality gate | All existing functions were brought under the strict cyclomatic and line limits; `dir` became the standalone `directory.dll` one-shot command plugin; configuration loading gained ordered module selection, ignored options, exported contribution manifests, exact manifest validation, and batch rollback; a repository-wide `complexity` CTest now enforces both omen's cyclomatic gate and the 80-line rule. | The Phase-2 comparison exposed two remaining mismatches: `dir` was still compiled into the core, and plugins could only be selected by scanning one directory. The four conceptual extension roles already had typed registries, so the correction kept that closed design and only moved authority to the correct boundary rather than adding a second dispatcher. | `a3c9bea`, `ac20d0c`, `5fa310e` |

The structural trajectory can be read as two graphs:

```text
initial:  Ui/Cli -> Planner -> Editor -> Model -> SwapDiffHive
                                \-> Model/FileSystem (I/O seam)

current:  Cli -> Planner -> Editor -----> Model -> MVCCHive
                          \-> FileSystem -> Model
                                         -> TinyXml2
```

### User interventions and rejected `A over A` layers

The storage pivot was a user-triggered architectural decision, not an implementation-side
discovery. The earlier design could be patched indefinitely, but the user rejected the
premise of maintaining four linked stores for one tree and directed the project toward one
MVCCHive. The result addressed a real performance problem - one edit no longer had to
produce and align several histories - while also producing the cleaner model described
above. That intervention is part of the design history because later work built on it.

An `A over A` layer is parallel state or a renamed API added above an existing abstraction
to compensate for something it does not expose directly. It looks like a local fix, but
it creates two representations that must agree. The project repeatedly accepted such a
layer, found the second source of truth, and then removed it:

| rejected compensating layer | why it was the wrong shape | final correction | commits |
| --- | --- | --- | --- |
| `std::vector<Snapshot> checkpoints_` plus `rewind_head_to_view()` in Model | MVCCHive 1.x did not yet expose the checkout operation Model needed, so Model kept its own history list and rewrote the hive head to the visible snapshot before an edit after undo. This duplicated history state and turned one history operation into ordinary commits. | After adopting MVCCHive's checkout, `TreeStore` kept only the current snapshot and depth/position counters; the checkpoint vector and head-rewind path disappeared. | `073f25a`, `55162dd` |
| A synthetic `Removed` alternative in `Node` | Erasure was represented as a fabricated payload so an older snapshot could still materialize the record. Storage tombstone semantics leaked into the document type, and every node visitor had to know about a value that was not an SVG node. | The hive erase became the representation; snapshots retained old versions, and `Node` returned to only SVG elements and plain text. | `073f25a`, `55162dd` |
| `GlobalCommitId` plus `Checkout { global, hive }` mapping and `hive_commit()` lookup | History replay needed one checkout across several hives, so the implementation introduced a second identifier layer above MVCCHive's `CommitId`. Every commit then had to maintain and validate two identities, and the mapping could disagree with the hive. | The user asked whether MVCCHive could accept a caller-supplied commit id. It could, so one process-wide allocator passes the same native `CommitId` to every participating hive; the extra type, pair and lookup were deleted. | `90b828c`, `d56184e` |

The recurring rule is to inspect the dependency's actual interface before adding a Model
type beside it. If the missing primitive is legitimate, expose it at the dependency
boundary and keep one owner. A parallel snapshot list, tombstone payload or second commit
identifier is only cheap at the point it is introduced; thereafter every edit has to keep
both representations honest.

### Stateless helper objects and checked type dispatch

A stateless `operator()` is not forbidden by the design. It is the accepted shape when an
object is actually passed to `std::visit`, carries a generic `operator()` with
`static_assert(always_false<T>, ...)`, and reports an unknown variant alternative through
that assertion. The recurring mistake was different: using an overload set or a collection
of empty structs as the extension mechanism for a type-to-value mapping. Overload
resolution can fail before the intended fallback, and a marker object with no state makes
two declarations pretend to be one field.

The project corrected that pattern several times:

| rejected helper shape | why it did not provide the promised compile-time check | final shape | commits |
| --- | --- | --- | --- |
| `ShapeElementName`, `ContainerElementName`, `ElementName`, and duplicate writer visitors | These classes held no state and were only bags of overloads for a one-way name mapping. The same kind was registered separately in model and writer code, and a missing overload produced an ordinary "no matching call" error rather than the project's named assertion. | One primary `element_name<T>` function template with explicit type specializations; the primary definition owns the failure assertion. | `0cd4efb`, `d754d9e` |
| `element_name_detail::of<T>()` called through a forwarding `of(const Alternative&)` overload | The code looked template-driven, but ordinary overload resolution selected the forwarding overload first. A newly added alternative without a mapping could therefore miss the primary `static_assert` and fail as an unavailable implementation. | The mapping moved to the public primary `element_name<T>` template, with no overload facade in front of it. | `0cd4efb`, `d754d9e` |
| `if constexpr` type chains in `SvgReader::read_shape`, `read_text`, `read_container`, `edit_event_of`, `ShapeOf`, and `ElementDataName` | Each mapping spread its closed set of alternatives through a function body. The known branches looked explicit, but adding a type required finding every chain, and the fallback did not always make the missing specialization the first compiler error. | Explicit `read_*_payload<T>`, `edit_event_of<T>` and projection templates, each with a primary `static_assert` and type specializations. | `9b1cc75` |
| Reflection-generated definitions such as `TextPathAttributes` made entirely of empty `AttributeField<>` members | The empty members had no state of their own and existed only so aggregate reflection could recover identifiers. The result duplicated every field declaration and made identifier spelling indirect, while reader, writer and schema still had to agree after reflection. | Field descriptors store the SVG identifier and member pointer together. The same value drives reading, writing and schema validation, with compile-time uniqueness and coverage checks. | `31ef2d1`, `94dbc1e` |

The boundary between these forms is explicit: use a primary-specialized function template
for a type question whose failure must be an intentional compile error; use a visitor
object when the operation is genuinely visiting a variant, provided it has the checked
generic fallback. A stateless object is not an error by itself, but an overload-only
extension point that promises exhaustiveness is.

The largest decisions were cumulative rather than replacements. The closed typed
backend vocabulary survived every phase, moving from virtual flows to a compile-time
catalog with concrete callbacks. `variant + visit + handle<T>` remains where model or
IR data is genuinely a closed runtime sum. The transaction boundary became a single
MVCCHive edit. The I/O code moved from a nested seam to a peer module. Views moved from
copied snapshots to a live history reference only where the viewport semantics require
it. Each change narrowed one ambiguity: who owns the state, who may mutate it, and which
type makes an invalid route fail before runtime.

## AI-assisted iteration review

The construction log above is the broad project path. This table is a focused evidence
appendix for representative places where advice, prose or generated code disagreed with
the structure. Each row records the faulty artefact, the evidence that exposed it and the
durable correction; commit hashes identify the exact changes, while the quoted commands
and output make the discovery reviewable.

### Boundary ambiguity and over-generalization

The most expensive AI-produced changes did not come from isolated coding mistakes. They
came from treating an underspecified boundary as an invitation to invent a general
mechanism. Once an invariant was left implicit, the generated implementation often chose
the most extensible-looking shape, and later work had to remove the resulting second
language or second dispatcher.

| ambiguous starting point | generated interpretation | why it violated the design | durable correction |
| --- | --- | --- | --- |
| IR should support extensible frontend behavior. | An open extension operation, extension parser, dynamic route/access metadata and plugin-owned command syntax were introduced in the closed frontend protocol. | If commands and IR can both acquire plugin-defined operations, the command layer no longer has a purpose as the open boundary. The interpreter also loses a finite vocabulary that can be exhaustively checked. | User commands are open. `ir::Operation` is a fixed operation set. Frontend data types remain open through registration, but types terminate at the interpreter. Backend Intent has both closed operations and closed operand types. |
| Type handlers should be extensible translators. | A plugin handler emitted more IR, effectively asking the interpreter to recursively interpret plugin-generated frontend operations. The translator then grew beyond 1600 lines while accumulating routing and recursion concerns. | A translator that accepts IR and returns IR is another interpreter, not a terminal IR-to-Intent translation boundary. It also lets plugins manufacture commands that do not exist in the command vocabulary. | Each `(TypeId, OperationKind)` handler is terminal and emits only closed typed Intent values through `IntentFlow`. Re-emitted IR, core-flow fallback and `handled/unsupported` continuation were removed. Translation responsibilities were split into focused units. |
| The registered `data-kind` should select a projector. | Projection tried registered projectors one at a time in registration order until one matched. | This made a semantic map look like a search list: lookup was O(N), plugin order became observable, and mutually exclusive box/match style checks could execute in sequence on one path. | Selectors are globally unique and indexed by hash. The interpreter performs one lookup, selects exactly one projector, and treats failure as terminal. A missing selector keeps the raw SVG entity; an unmarked or unknown group never probes unrelated projectors. |
| `set` should have one concrete operation per editable field. | Generator-style `Set` types multiplied templates across fields and types, while a later runtime name table prevented plugins from owning their own property vocabulary. | The first form produced combinatorial declarations and still had same-name/different-field ambiguity. The second moved type semantics back into a closed host table and made the Basic plugin's responsibility unclear. | `Set<Field>` carries a typed field descriptor and member pointer. `IntentCatalog` stays a closed host inventory, while the target type's registered `SetProperty` handler owns the mapping from a user-facing property to one of those concrete actions. |
| Closed type sets should be handled with switches, `if constexpr` chains or long `if` ladders. | Type questions were spread across function bodies, making additions touch many dispatch sites and producing hard-to-audit control flow. | The syntax hid the distinction between a genuine runtime sum, a compile-time type mapping and a sequence of unrelated conditions. It also encouraged missing-case fallbacks instead of a named assertion. | Use `std::variant + std::visit + handle<T>` for closed runtime data and primary-specialized function templates with `static_assert(always_false<T>, ...)` for type mappings. A new `switch`, `constexpr if`, or three-or-more-way same-value `if` chain requires explicit review and a lower-complexity alternative check first. |

These failures explain why the repository rules are unusually specific. The rules are not
stylistic preferences layered on top of the architecture; they encode corrections that
were required when an ambiguous instruction was implemented as a new generalized
mechanism instead of a constrained change at the owning boundary.

| proposal or artefact | what was wrong | how it was confirmed | how it was corrected | how it is prevented from recurring |
| --- | --- | --- | --- | --- |
| The storage chapter claimed that a quoted run could not contain a quote. | Quote and backslash escaping were already implemented and tested. | `build/ninja-local-dep/Ui/svg-editor.exe 'init; create text t 0 0 "a\"b"; show t'` printed `text="a\"b"`. | The obsolete claim was removed in `0f8a329`. | The parser and rendering tests retain escaped-input coverage, and `consistency` executes the quoted-text transcript. |
| An AI-proposed naming refactor first accumulated stateless visitor structs, then put `element_name` over a nested `of()` table. | The structs were only overload sets for a type-to-name mapping. The replacement claimed a missing mapping was a compile error, but ordinary overload resolution could report only that no implementation existed; the detail template was not the public failure point. | <code>git show --format= --unified=0 d754d9e -- Model/include/ElementName.hh</code> showed <code>-constexpr ... of()</code> and <code>-namespace element_name_detail</code> replaced by <code>+constexpr ... element_name(const T&amp;)</code> with <code>static_assert(always_false&lt;T&gt;, ...)</code>. | `0cd4efb` removed the duplicate model and writer visitor structs, and `d754d9e` made the public primary template the single checked mapping. | Adding an alternative without an element specialization now fails in that primary template, rather than producing an unrelated overload error. |
| AI-produced SVG readers and projections used long `if constexpr` chains over closed types. | A new alternative required editing each chain, and the fallback path did not consistently make the missing type specialization the intentional first failure. | <code>git show --format= --unified=0 9b1cc75 -- Model/src/SvgReader.cc</code> showed the `<code>if constexpr</code>` branches being replaced by calls such as <code>read_shape_payload&lt;T&gt;</code>. The same commit introduced explicit projection templates in the Editor, Planner and Ui. | `9b1cc75` replaced the chains with primary-specialized function templates carrying `static_assert` fallbacks. | A new alternative now reaches a named primary template, and the docs distinguish this mapping form from a valid checked visitor object. |
| An AI issue report said the three-point polygon rule held at every entry point. | It held for `create`, but both the UI `set points` parser and the FileSystem SVG reader still accepted fewer than three points. | <code>git show --format= --unified=0 35f88af -- Ui/src/SvgValue.cc FileSystem/src/SvgValueReader.cc</code> showed both <code>-if (values.size() % 2 != 0)</code> checks becoming <code>+if (values.size() &lt; 6 &#124;&#124; values.size() % 2 != 0)</code>. | The invariant moved into both value parsers in `35f88af`, with `set` and `read` refusal tests. | `consistency` executes both refusal paths, and parser-level tests reject short lists before an edit transaction or file replacement. |
| AI-produced history outcomes used nullable shared ownership for values copied from the replay log. | A copied undo/redo outcome needed one owner for one event, not shared storage; `std::shared_ptr` obscured that lifetime and left stale snapshot handling around live history. | <code>git grep -n shared_ptr ea0ae42^ -- Protocol Editor</code> reported the pointers in both the history implementation and undo/redo events; <code>git show --format= --unified=0 ea0ae42 -- Protocol/include/Event.hh</code> showed both fields changing to <code>std::optional&lt;EditEvent&gt;</code>. | `f49e009` made history views read the live replay log and cursor, and `ea0ae42` stored the selected edit outcome by value. | History entries retain values, the view refers to the current deque and its parameters, and rendering resolves an entry only when the view is used. |
| The self-check reported `CLI transcript 'polygon' does not match`. | The CLI binary could not start because its runtime directory was absent from `PATH`; the transcript was never produced. | <code>cmake "-DSOURCE_DIR=$PWD" "-DBINARY_DIR=$PWD/build/ninja-local-dep" -DCTEST_COMMAND=ctest -DCLI=missing-cli -P cmake/CheckDocumentation.cmake</code> prints <code>cannot run CLI transcript 'polygon' (status no such file or directory)</code>, while running the generated command by hand succeeds. | `13ad4ad` classified launch failures separately from transcript mismatches. | The checker validates launch status before comparing output while preserving intentional nonzero command results. |
| `docs/Consistency.md` told readers to use `build/ninja-clang-local-dep`. | No committed preset created that build directory, so the self-check's own command was not reproducible from the repository. | <code>git grep -n ninja-clang-local-dep 13ad4ad -- docs/Consistency.md</code> printed the old command; <code>CMakePresets.json</code> defines only <code>default</code>, <code>release</code> and <code>local-dep</code>. The replacement <code>ctest --preset local-dep -R '^consistency$' --output-on-failure</code> passes. | `b399ccd` changed the instruction to the committed preset. | The documented command names a preset rather than duplicating a local build directory. |

## A-08 through A-13 record

| issue | decision and evidence |
| --- | --- |
| A-08 | Moved the three-point minimum into both points value parsers. Creation, `set points`, and SVG loading now reject one- and two-point polygons; the Editor keeps `InvalidPoints` as its structured guard. |
| A-09 | Removed the stale claim that quoted text could not contain a quote. Escaped quotes and backslashes are already implemented and tested. |
| A-10 | Added bare coordinate operands to `create polygon` while preserving the quoted-list form. A trailing fill is recognized only after a complete pair sequence. |
| A-11 | Added `zoom` as explicit Ui display state. A positive factor updates the Ui session, requires no document, and creates no history commit. |
| A-12 | Distinguished a marked box with a missing derived label from a node that does not support text. The refusal now names the malformed composite and its missing `label` child. |
| A-13 | Added this process record, a quality-assurance chapter, a consistency chapter, and an automated documentation check registered with CTest. |

The earlier issues A-01 through A-07 remain closed by the instruction guard, empty-stage
refusal, shared field descriptors, composite ungroup guard, composite text routing, and
composite marker rendering. Their exact behavior continues to be covered by
`transaction_atomicity`, `pipeline`, `svg_io`, and CLI tests.

## Design decisions

**Parsing belongs to the boundary that owns the vocabulary.** Ui parses command structure
and the values of compiled operations such as `create`. A `set` property tag and value
cross unchanged; the target type plugin interprets them first, then the interpreter's core
SVG property translator handles an unclaimed tag. File syntax becomes a staged tree in
`FileSystem`. Backend layers never parse command strings.

**Invalid input fails before mutation.** Polygon count checks, opacity range checks,
invalid SVG reads, and missing composite children all complete before a transaction or
document replacement can partially apply.

**View state is not document state.** `zoom` demonstrates the separation directly: it
changes the Ui session's display factor but leaves the Document and Editor untouched.

**Compile-time closure is preferred over fallback behavior.** Variants, exhaustive
visitors, and `static_assert` sites make a missing route, payload, attribute spelling, or
renderer case a build error.

**Tests own executable promises.** User-facing examples are paired with parser, rendering,
or CLI tests. The consistency check adds a second pass over documentation links, source
references, recorded metrics, and selected transcript excerpts.

## Process limits

This is a single-machine, single-writer project. There is no issue tracker integration,
reviewer assignment, or CI service record. The repository itself is the process record:
commits are small, build and test commands are reproducible, and the CTest suite is the
acceptance gate.
