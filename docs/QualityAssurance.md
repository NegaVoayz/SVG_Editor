# Quality Assurance

Quality is enforced at five levels: compilation, focused tests, end-to-end pipeline tests,
static size/complexity checks, and documentation checks. A change is complete only when
all five agree.

## Test layers

| layer | what it proves | representative targets |
| --- | --- | --- |
| Compile-time structure | every closed IR, backend action, payload, attribute, and render path is exhaustively handled; missing catalog, Editor binding, callback, or field cases fail syntax-only contract tests | `static_assert` sites plus `compile_fail_*` CTest registrations |
| Unit tests | IR schema/value validation, operation parsing, generic IR rendering, value parsing, geometry, transforms, storage, history and SVG round trips | `ir`, `interpreter`, `rendering`, `svg_io`, `file_system` |
| Integration tests | open user commands emit closed IR, type handlers emit Intent values, and transaction flows preserve read/write capability and atomicity | `pipeline`, `create_atomicity`, `transaction_atomicity`, `flow`, `interpreter_box`, `interpreter_match` |
| Command/plugin tests | compiled core registration, DLL discovery, configuration loading, manifest mismatch, ABI checks, batch rollback, duplicate precedence, IR command sessions and runtime failures | `core_commands`, `plugin_runtime`, `cli_config_*` |
| CLI tests | documented command chains, exact structured output, refusals, files and exit behavior | the `cli_*` registrations in CTest |
| Architecture checks | MVCCHive stays in Model, tinyxml2 stays in FileSystem, plugin-backed shape behavior stays in its plugin and generic tests, and every function stays below the cyclomatic/line gates | `layering`, `complexity` |
| Documentation checks | links, paths, SHAs, recorded metrics and selected command transcripts stay current | `consistency` |

The test suite includes positive and negative paths. Examples include invalid polygon
point counts, opacity outside `[0,1]`, incomplete projected boxes, unsupported box
properties, failed SVG replacement, empty transactions, duplicate ids, invalid units,
transformed-container movement, hidden-member targeting, history checkout, and save/read
round trips. Plugin loading also covers enabled/disabled entries, ignored options,
missing modules, malformed JSON, manifest mismatch, and all-or-nothing rollback.

## Measured snapshot

| metric | recorded value |
| --- | ---: |
| Source commits at the validated snapshot | 208 |
| CTest registrations | 164 |
| static_assert occurrences | 89 |
| source files containing static_assert | 30 |

The `consistency` test recomputes these values. A mismatch fails the suite so the recorded
facts cannot silently drift.

## Required local verification

Builds use at most 16 parallel jobs. The local dependency preset avoids network access;
the default and Release presets verify the normal build paths.

```sh
cmake --preset local-dep
cmake --build --preset local-dep -- -j 16
ctest --preset local-dep --output-on-failure -j 16
```

```sh
cmake --preset default
cmake --build --preset default -- -j 16
ctest --preset default --output-on-failure -j 16
omen -p . complexity --changed-since <base-ref> --top 0
omen -p . complexity --changed-since <base-ref> --gate error --max-cyclomatic 3
```

```sh
cmake --preset release
cmake --build --preset release -- -j 16
ctest --preset release --output-on-failure -j 16
```

The Clang and GCC local-dependency builds are both used during review. Clang is the
current primary compiler for warning diagnostics; GCC guards the MinGW toolchain used by
the project.

## Structural limits

The size and dispatch rules exist to keep extension boundaries reviewable and to reduce
incremental compilation cost:

- a new or substantially modified source file is split until every resulting source file
  is strictly below 300 lines;
- every function stays strictly below 80 lines and cyclomatic complexity 4;
- public headers expose only APIs that already have cross-file callers;
- a new `switch`, `constexpr if`, or three-or-more-way `if` chain over one condition
  requires prior review and an explanation of why a closed-variant visitor, template
  specialization, lookup table or simpler control flow is insufficient;
- mutually exclusive type checks run once on the selected path rather than as an ordered
  probe chain;
- type selection and registration lookup use hash maps when the key space is open;
- translator handlers emit closed Intent values directly and never generate more IR.

These limits also prevent two failure modes observed during implementation: a translator
growing into a 1600-line recursive interpreter, and per-field template expansion becoming
larger than the vocabulary it represented. The target is small modules with one reason to
change, not merely short functions produced by compressing code.

## Acceptance rules

- Do not commit with compiler warnings; warnings are errors for project sources.
- Do not accept a new user-facing command without parser, rendering and CLI coverage.
- Do not accept a new frontend type without IR projection and schema validation.
- Do not accept a configured plugin batch unless a later failure rolls back every
  command, type, operation, decorator, and loaded module from that batch.
- Do not accept a projector without a globally unique `data-kind` selector, explicit
  failure propagation, and coverage proving unrelated projectors are not invoked.
- Do not accept a new `(TypeId, OperationKind)` handler without positive coverage and
  rollback after a later intent or command failure.
- Do not add a plugin type whose exported properties bypass its `SetProperty` handler;
  test plugin-owned and ordinary properties through the same closed IR path.
- Do not accept a tree edit without an undo/redo atomicity check for the affected verb.
- Do not accept an SVG subset change without reader and writer round-trip coverage.
- Do not weaken exhaustive dispatch or compile-time assertions to make a new case build.
- Run `git diff --check` before each commit.
- Keep every function strictly below 80 lines and cyclomatic complexity 4; the
  repository-wide `complexity` CTest enforces both thresholds.
- Keep newly added or substantially modified source files strictly below 300 lines, and
  keep headers limited to interfaces with real cross-file callers.
- Run the full CTest suite after the final change in a round.

## Manual review

Automated tests cannot prove that prose is persuasive or that an architecture choice is
appropriate. Review therefore also checks:

- the dependency direction in [Structure.md](Structure.md);
- vocabulary and command routing in [Pipeline.md](Pipeline.md);
- storage and cost claims in [Model.md](Model.md);
- development history and decisions in [Process.md](Process.md);
- the self-check coverage and limits in [Consistency.md](Consistency.md);
- the moving-tag refresh and archive checks in [Submission.md](Submission.md).
