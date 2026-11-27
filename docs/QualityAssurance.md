# Quality Assurance

Quality is enforced at four levels: compilation, focused tests, end-to-end pipeline tests,
and documentation checks. A change is complete only when all four agree.

## Test layers

| layer | what it proves | representative targets |
| --- | --- | --- |
| Compile-time structure | every closed IR, backend action, payload, attribute, and render path is exhaustively handled; missing catalog, Editor binding, callback, or field cases fail syntax-only contract tests | `static_assert` sites plus `compile_fail_*` CTest registrations |
| Unit tests | IR schema/value validation, operation parsing, generic IR rendering, value parsing, geometry, transforms, storage, history and SVG round trips | `ir`, `interpreter`, `rendering`, `svg_io`, `file_system` |
| Integration tests | open user commands emit closed IR, type handlers emit Intent values, and transaction flows preserve read/write capability and atomicity | `pipeline`, `create_atomicity`, `transaction_atomicity`, `flow`, `interpreter_box`, `interpreter_match` |
| Command/plugin tests | compiled core registration, DLL discovery, ABI checks, staged registration failure policy, duplicate precedence, IR command sessions and runtime failures | `core_commands`, `plugin_runtime` |
| CLI tests | documented command chains, exact structured output, refusals, files and exit behavior | the `cli_*` registrations in CTest |
| Architecture checks | MVCCHive stays in Model, tinyxml2 stays in FileSystem, and plugin-backed shape behavior stays in its plugin and generic tests | `layering` |
| Documentation checks | links, paths, SHAs, recorded metrics and selected command transcripts stay current | `consistency` |

The test suite includes positive and negative paths. Examples include invalid polygon
point counts, opacity outside `[0,1]`, incomplete projected boxes, unsupported box
properties, failed SVG replacement, empty transactions, duplicate ids, invalid units,
transformed-container movement, hidden-member targeting, history checkout, and save/read
round trips.

## Measured snapshot

| metric | recorded value |
| --- | ---: |
| Source commits at the validated snapshot | 203 |
| CTest registrations | 159 |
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
```

```sh
cmake --preset release
cmake --build --preset release -- -j 16
ctest --preset release --output-on-failure -j 16
```

The Clang and GCC local-dependency builds are both used during review. Clang is the
current primary compiler for warning diagnostics; GCC guards the MinGW toolchain used by
the project.

## Acceptance rules

- Do not commit with compiler warnings; warnings are errors for project sources.
- Do not accept a new user-facing command without parser, rendering and CLI coverage.
- Do not accept a new frontend type without IR projection and schema validation.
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
