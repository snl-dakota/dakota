# DI construction: builder conversion guide (DP-1421)

Companion to `builder_contract.md` (the "why") and `inventory.md` (what
exists). This guide walks you through converting one registry key from a
legacy `ProblemDescDB` entry to a builder. The worked example is
`SYSTEM_INTERFACE` / `SysCallApplicInterface`.

---

## Step 1 — Before you start

1. Find the class in `inventory.md`. Confirm it has an IRStore constructor
   (signature column). If the IRStore ctor is missing, it must be added before
   conversion (out of scope for this guide; file a separate story).

2. Read the **Self-built sub-objects** cell. If the class builds sub-objects
   that are named by pointer keywords (e.g. `sub_method_pointer`), the builder
   must build them and pass them in; the IRStore ctor must accept them as
   arguments. Add the parameter to both the IRStore and DB ctors, or extract a
   shared helper both call. `SysCallApplicInterface` has no such sub-objects.

3. Read the **Reads DB after ctor** cell. If yes, those post-construction
   reads remain on the DB path; a builder story for that class must address
   them before the class can be fully converted. For now the builder can
   exist alongside the residual legacy code.

---

## Step 2 — Compare the two constructor chains field by field

Do this once per class, covering every base class in the chain. The
`pilot_syscall_ctor_comparison.md` file is the reference
example. Use the same table format:

| Member | Class | DB-side source | IRStore-side source | Verdict |
|--------|-------|---------------|---------------------|---------|
| `outputLevel` | Interface | `problem_db.get<short>("method.output")` | hard-coded `NORMAL_OUTPUT` | **DIFFERENT** — cross-block read (see §7 of contract) |
| `algebraicMappings` | Interface | reads AMPL file, sets true | always false | **MISSING** — AMPL not supported (see §8 of contract) |
| `batchEval` | ApplicationInterface | `problem_db.get<bool>("interface.batch")` | `store.get<bool>("batch")` | SAME |

Verdict guide:

- **SAME** — no action needed.
- **DIFFERENT (cross-block read)** — the IRStore ctor cannot read another
  block's data directly ([builder_contract.md §7](builder_contract.md#7-values-from-other-blocks)).
  Apply one of:
  - Inject the owning object (already built) and read the value from it.
  - Have the owner call a setter after construction (the `output_level`
    pattern; mark the TRANSITION line `// TRANSITION(DP-NNNN)` with the story
    that removes it).
  - If the owner is still legacy, read the active block via
    `ctx.problem_db().ir_active(BlockType)` as a temporary shim (see the
    `method.output` handling in `interface_builders.cpp`).
- **MISSING (feature gap)** — fix the IRStore ctor by extracting a helper
  shared by both ctors, OR fall back to `legacy_db_ctor<T>(ctx, ref)` with a
  comment naming the follow-up story. The pilot falls back for `algebraic_mappings`
  (see `build_system_interface`).

Verify every IRStore key name against the generated IR tables
(`generated_ir_interface.cpp` etc.). Strip the block prefix (`"interface."`)
to get the IRStore key. All block keys have contract defaults, so
`contains()` guards are safe but redundant.

---

## Step 3 — Write the builder

Add the declaration to `src/interface_builders.hpp` (or the matching
`*_builders.hpp` for other hierarchies) and the definition to
`src/interface_builders.cpp`. Follow this pattern exactly:

```cpp
// interface_builders.hpp
std::shared_ptr<Interface> build_fork_interface(BuildContext& ctx, IRBlockRef ref);
```

```cpp
// interface_builders.cpp
std::shared_ptr<Interface>
build_fork_interface(BuildContext& ctx, IRBlockRef ref)
{
  const IRStore& store = ctx.store(ref);   // §2 of contract: single source

  // Fall back for inputs the IRStore ctor does not yet support.
  // TODO(DP-NNNN): remove once AMPL is handled.
  if (store.contains("algebraic_mappings") &&
      !store.get<String>("algebraic_mappings").empty())
    return legacy_db_ctor<ForkApplicInterface>(ctx, ref);

  // If this key depends on another registry object (e.g. a model named by
  // "interface_pointer"), resolve and build it here, then pass it to the ctor:
  //   IRBlockRef dep = ctx.problem_db().ir_pointer(ref, "interface_pointer",
  //                                                IRBlockType::Interface);
  //   auto dep_iface = ctx.get_interface(dep);

  auto iface = std::make_shared<ForkApplicInterface>(store, ctx.services());

  // TRANSITION(DP-1429): match method.output until iterators push it down.
  const IRStore& method_store =
    ctx.store(ctx.problem_db().ir_active(IRBlockType::Method));
  iface->output_level(method_store.get<short>("output"));

  return iface;
}
```

The worked example `build_system_interface` lives in
`src/interface_builders.cpp` and is the reference implementation.

Key rules:
- Call `ctx.store(ref)` to obtain the `IRStore`; never construct an `IRStore`
  directly in a builder.
- Call `ctx.services()` to pass `StudyServices` to the IRStore ctor.
- Build dependencies through `ctx.get_interface(dep_ref)` (not through
  `Interface::get_interface(problem_db, parallel_lib)`). For other hierarchies,
  the equivalent `ctx.get_model()` / `ctx.get_iterator()` methods are
  not yet available; note that in the builder and fall back to legacy if needed.
- Throw errors via `ctx.error(ref, "...")`, keeping the user-visible wording
  that regression tests may compare (see §5 of contract).

---

## Step 4 — Register the builder

In `src/interface_utils.cpp`, inside `InterfaceRegistry::InterfaceRegistry()`,
replace the lambda that calls `legacy_db_ctor<T>` with the builder function:

Before:
```cpp
m_factory.register_key(FORK_INTERFACE,
  [](BuildContext& ctx, IRBlockRef ref) -> std::shared_ptr<Interface> {
#if defined(HAVE_SYS_WAIT_H) && defined(HAVE_UNISTD_H)
    return legacy_db_ctor<ForkApplicInterface>(ctx, ref);
    ...
  });
```

After:
```cpp
// FORK_INTERFACE: converted in DP-NNNN
m_factory.register_key(FORK_INTERFACE, &build_fork_interface);
```

If the builder handles the platform `#ifdef` internally (as `FORK_INTERFACE`
must), keep those guards inside `build_fork_interface` itself.

For other hierarchies (Model, Iterator) the registry will be in the
equivalent `model_builders.cpp` / `iterator_builders.cpp` files paired with
their own `InterfaceRegistry` analogue; those files do not exist yet.

---

## Step 5 — Error handling

Use `ctx.error(ref, "reason string")` to construct a `BuildError` that names
the block type and id in its message. Throw the result:

```cpp
throw ctx.error(ref,
  "Fork interface requested, but not enabled in this Dakota executable.");
```

For disabled features, copy the existing `Cerr` text verbatim (minus the
`std::endl`) to preserve regression test output.

---

## Step 6 — Mark the legacy constructor

If the class's `ProblemDescDB` constructor declaration is not already marked,
add `DAKOTA_LEGACY_DB_CTOR` and a one-line comment:

```cpp
// In SomeInterface.hpp:
/// Legacy ProblemDescDB constructor (see builder_contract.md); remove in DP-1433.
DAKOTA_LEGACY_DB_CTOR SomeInterface(const ProblemDescDB& problem_db,
                                     ParallelLibrary& parallel_lib);
```

The macro expands to nothing today (see `dakota_global_defs.hpp`). It may be
redefined as `[[deprecated]]` in story 9b to surface remaining callers.

Rule: **no new features in legacy constructors.** Any change to the class
during the transition goes into both constructors, or into a shared helper
that both call.

---

## Step 7 — Test

**Unit tests.** A gtest suite for `BuildContext` and interface builders is
being written in `src/unit/dakota_build_context/`. When it exists, add a
test that:
- Builds the new key in a minimal in-memory JSON study
  (`ProblemDescDB::enable_json_input`).
- Verifies the same id returns the cached object (request it twice).
- Sets `DAKOTA_DI_STRICT=1` and confirms the builder path does not throw
  (i.e. the new builder is used, not the legacy entry).

**Strict-mode smoke test.** Run a test whose input uses the converted key
with `DAKOTA_DI_STRICT=1` set, e.g.
```sh
DAKOTA_DI_STRICT=1 ctest -R <test_name> -j 1 --output-on-failure
```
Strict mode makes *every* legacy-built object in the study an error, so pick
(or write) an input where all objects that go through converted registries
are converted. A `BuildError` naming your block means the builder isn't
being reached (check the registration and the key value); one naming a
different block just means that block isn't converted yet.

**Regression suite.** Compare against a failure list from the commit your
branch starts from, not against zero: the suite has pre-existing failures
(70 of 702 on 2026-12-03). In the build directory, for both the baseline
build and your build:
```sh
ctest -j 8 > ctest.log 2>&1
sed -n '/The following tests FAILED/,$p' ctest.log \
  | grep -o "^\s*[0-9]* - [a-z_0-9]*" | awk '{print $3}' | sort > failures.txt
```
Then `comm -13 baseline_failures.txt failures.txt` lists new failures.
No new failures should appear.

---

## Checklist

- [ ] Class found in `inventory.md`; IRStore ctor confirmed present.
- [ ] Sub-objects built via pointer keywords identified; builder builds and
      injects them (or a follow-up story is filed if the IRStore ctor needs
      extending).
- [ ] Field-by-field comparison done (format of `syscall_ctor_diff.md`).
- [ ] Every DIFFERENT/MISSING verdict resolved: TRANSITION shim added,
      shared helper extracted, or `legacy_db_ctor` fallback with a TODO story.
- [ ] Builder function written in the hierarchy's `*_builders.cpp`.
- [ ] Builder declared in the matching `*_builders.hpp`.
- [ ] Registry entry in `InterfaceRegistry::InterfaceRegistry()` (or the
      hierarchy's equivalent) changed from lambda to `&build_<key>`.
- [ ] `DAKOTA_LEGACY_DB_CTOR` added to the DB ctor declaration if not present.
- [ ] `ctx.error(ref, "...")` used for all error paths; existing wording preserved.
- [ ] Unit test added in `src/unit/dakota_build_context/`.
- [ ] `DAKOTA_DI_STRICT=1` smoke test passes on the converted key.
- [ ] `comm -13 baseline.txt after.txt` shows no new failures.
