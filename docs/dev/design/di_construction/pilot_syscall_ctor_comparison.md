# SysCallApplicInterface Constructor Chain Diff: DB vs IRStore

Analysis date: 2026-12-03  
Chain: Interface -> ApplicationInterface -> ProcessApplicInterface -> SysCallApplicInterface

Key mapping rule: `ProblemDescDB::get<T>("interface.X")` → `IRStore.get<T>("X")` (ir_query strips the block prefix; see `src/IRQuery.hpp`). Cross-block reads (block != "interface.") go to a *different* store and are therefore unavailable in the IRStore path.

---

## 1. Member Table

| Member | Class | DB-side source | IRStore-side source | Verdict |
|--------|-------|---------------|---------------------|---------|
| `interfaceType` | Interface | `problem_db.get<unsigned short>("interface.type")` | `get_or_default<unsigned short>(store,"type",DEFAULT_INTERFACE)` | SAME (IR default = DEFAULT_INTERFACE) |
| `interfaceId` | Interface | `problem_db.get<const String>("interface.id")` | `get_or_default<String>(store,"id","")` → auto-id if empty | SAME |
| `analysisComponents` | Interface | `problem_db.get<const String2DArray>("interface.application.analysis_components")` | `get_or_default<String2DArray>(store,"application.analysis_components",{})` | SAME |
| `algebraicMappings` | ApplicationInterface | reads `interface.algebraic_mappings`; sets `algebraicMappings=true` if non-empty; **does not parse** | reads `algebraic_mappings` from store; same logic | SAME (parsing deferred to `bind_algebraic_mappings()`) |
| `algebraicMappingsFile` | ApplicationInterface | stores filename string | stores filename string | SAME |
| `asl` | ApplicationInterface | `NULL` (parsing deferred) | `NULL` (parsing deferred) | SAME |
| `amplBound` | ApplicationInterface | `false` (not yet bound) | `false` (not yet bound) | SAME |
| `amplHessians` | ApplicationInterface | `false` (not yet bound) | `false` (not yet bound) | SAME |
| `algebraicVarTags`, `algebraicFnTags`, `algebraicFnTypes`, `algebraicConstraintWeights` | ApplicationInterface | empty (populated at bind time) | empty (populated at bind time) | SAME |
| `outputLevel` | Interface | **`method.output`** (cross-block read, block="method") | hard-coded `NORMAL_OUTPUT` | **DIFFERENT** (DakotaInterface.cpp:83 vs 191); differs whenever user specifies `output debug/verbose/quiet/silent` in method block |
| `fineGrainEvalCounters` | Interface | `outputLevel > NORMAL_OUTPUT` (depends on method.output) | `NORMAL_OUTPUT > NORMAL_OUTPUT` = false | **DIFFERENT** (consequence of outputLevel); always false in IRStore path regardless of verbosity (DakotaInterface.cpp:84 vs 192) |
| `currEvalId` | Interface | 0 | 0 | SAME |
| `evalIdCntr`, `newEvalIdCntr`, `evalIdRefPt`, `newEvalIdRefPt` | Interface | 0 | 0 | SAME |
| `multiProcEvalFlag`, `ieDedSchedFlag` | Interface | false | false | SAME |
| `appendIfaceId` | Interface | true | true | SAME |
| `coreMappings` | Interface | true (overridden in AppIface ctor body) | true (same) | SAME |
| `explicitEvalCounters` | Interface | default-init false | default-init false | SAME |
| `sharedStudyServices` | ApplicationInterface | **not initialized** (default null `shared_ptr`) | set to passed `StudyServices` | **DIFFERENT** by design; both paths bind `parallelLib` and `runOptions` to valid references |
| `parallelLib` | ApplicationInterface | `parallel_lib` arg (direct ref) | `*sharedStudyServices->parallel_library_ptr()` | SAME (same underlying library in context) |
| `runOptions` | ApplicationInterface | `const_cast<RunOptions&>(parallelLib.user_modes())` | `*sharedStudyServices->run_options_ptr()` | SAME (same underlying RunOptions in context) |
| `batchEval` | ApplicationInterface | `problem_db.get<bool>("interface.batch")` | `interface_store.get<bool>("batch")` | SAME (IR default = false) |
| `asynchFlag` | ApplicationInterface | `problem_db.get<bool>("interface.asynch")` | `interface_store.get<bool>("asynch")` | SAME (IR default = false) |
| `batchIdCntr` | ApplicationInterface | 0 | 0 | SAME |
| `suppressOutput` | ApplicationInterface | false | false | SAME |
| `evalCommSize`, `evalCommRank`, `evalServerId` | ApplicationInterface | 1, 0, 1 | 1, 0, 1 | SAME |
| `eaDedSchedFlag` | ApplicationInterface | false | false | SAME |
| `analysisCommSize`, `analysisCommRank`, `analysisServerId` | ApplicationInterface | 1, 0, 1 | 1, 0, 1 | SAME |
| `numAnalysisServers` | ApplicationInterface | 1 | 1 | SAME |
| `multiProcAnalysisFlag` | ApplicationInterface | false | false | SAME |
| `asynchLocalEvalFlag`, `asynchLocalAnalysisFlag` | ApplicationInterface | false | false | SAME |
| `asynchLocalEvalConcurrency`, `asynchLocalAnalysisConcurrency` | ApplicationInterface | 1 | 1 | SAME |
| `asynchLocalEvalConcSpec` | ApplicationInterface | `problem_db.get<int>("interface.asynch_local_evaluation_concurrency")` | `interface_store.get<int>("asynch_local_evaluation_concurrency")` | SAME (IR default = 0) |
| `asynchLocalAnalysisConcSpec` | ApplicationInterface | `problem_db.get<int>("interface.asynch_local_analysis_concurrency")` | `interface_store.get<int>("asynch_local_analysis_concurrency")` | SAME (IR default = 0) |
| `numAnalysisDrivers` | ApplicationInterface | `problem_db.get<const StringArray>("interface.application.analysis_drivers").size()` | `interface_store.get<StringArray>("application.analysis_drivers").size()` | SAME |
| `failureMessage` | ApplicationInterface | "Failure captured" | "Failure captured" | SAME |
| `worldSize`, `worldRank` | ApplicationInterface | from `parallelLib.world_size/rank()` | from `parallelLib.world_size/rank()` | SAME |
| `iteratorCommSize`, `iteratorCommRank`, `ieMessagePass` | ApplicationInterface | 1, 0, false | 1, 0, false | SAME |
| `numEvalServers` | ApplicationInterface | 1 | 1 | SAME |
| `numEvalServersSpec` | ApplicationInterface | `problem_db.get<int>("interface.evaluation_servers")` | `interface_store.get<int>("evaluation_servers")` | SAME (IR default = 0) |
| `procsPerEvalSpec` | ApplicationInterface | `problem_db.get<int>("interface.processors_per_evaluation")` | `interface_store.get<int>("processors_per_evaluation")` | SAME (IR default = 0) |
| `eaMessagePass` | ApplicationInterface | false | false | SAME |
| `numAnalysisServersSpec` | ApplicationInterface | `problem_db.get<int>("interface.analysis_servers")` | `interface_store.get<int>("analysis_servers")` | SAME (IR default = 0) |
| `procsPerAnalysisSpec` | ApplicationInterface | `problem_db.get<int>("interface.direct.processors_per_analysis")` | `interface_store.get<int>("direct.processors_per_analysis")` | SAME (IR default = 0) |
| `lenVarsMessage`, `lenVarsActSetMessage`, `lenResponseMessage`, `lenPRPairMessage` | ApplicationInterface | 0 | 0 | SAME |
| `evalScheduling` | ApplicationInterface | `problem_db.get<short>("interface.evaluation_scheduling")` | `interface_store.get<short>("evaluation_scheduling")` | SAME (IR default = DEFAULT_SCHEDULING) |
| `analysisScheduling` | ApplicationInterface | `problem_db.get<short>("interface.analysis_scheduling")` | `interface_store.get<short>("analysis_scheduling")` | SAME (IR default = DEFAULT_SCHEDULING) |
| `asynchLocalEvalStatic` | ApplicationInterface | `problem_db.get<short>("interface.local_evaluation_scheduling") == STATIC_SCHEDULING` | `interface_store.get<short>("local_evaluation_scheduling") == STATIC_SCHEDULING` | SAME (IR default = DEFAULT_SCHEDULING → false) |
| `serializeThreshold` | ApplicationInterface | 1 | 1 | SAME |
| `headerFlag` | ApplicationInterface | true | true | SAME |
| `asvControlFlag` | ApplicationInterface | `problem_db.get<bool>("interface.active_set_vector")` | `interface_store.get<bool>("active_set_vector")` | SAME (IR default = true; `deactivate active_set_vector` → false in both) |
| `evalCacheFlag` | ApplicationInterface | `problem_db.get<bool>("interface.evaluation_cache")` | `interface_store.get<bool>("evaluation_cache")` | SAME (IR default = true) |
| `nearbyDuplicateDetect` | ApplicationInterface | `problem_db.get<bool>("interface.nearby_evaluation_cache")` | `interface_store.get<bool>("nearby_evaluation_cache")` | SAME (IR default = false) |
| `nearbyTolerance` | ApplicationInterface | `problem_db.get<const Real>("interface.nearby_evaluation_cache_tolerance")` | `interface_store.get<Real>("nearby_evaluation_cache_tolerance")` | SAME (IR default = epsilon ~2.22e-16) |
| `restartFileFlag` | ApplicationInterface | `problem_db.get<bool>("interface.restart_file")` | `interface_store.get<bool>("restart_file")` | SAME (IR default = true) |
| `failAction` | ApplicationInterface | `problem_db.get<const String>("interface.failure_capture.action")` | `interface_store.get<String>("failure_capture.action")` | SAME (IR default = "abort") |
| `failRetryLimit` | ApplicationInterface | `problem_db.get<int>("interface.failure_capture.retry_limit")` | `interface_store.get<int>("failure_capture.retry_limit")` | SAME (IR default = 1) |
| `failRecoveryFnVals` | ApplicationInterface | `problem_db.get<const RealVector>("interface.failure_capture.recovery_fn_vals")` | `interface_store.get<RealVector>("failure_capture.recovery_fn_vals")` | SAME (IR default = empty RealVector) |
| `coreMappings` (body) | ApplicationInterface | set to `numAnalysisDrivers > 0` | set to `numAnalysisDrivers > 0` | SAME |
| `fileTagFlag` | ProcessApplicInterface | `problem_db.get<bool>("interface.application.file_tag")` | `store.contains("application.file_tag") ? store.get<bool>("application.file_tag") : false` | SAME (IR default = false; contains() always true) |
| `fileSaveFlag` | ProcessApplicInterface | `problem_db.get<bool>("interface.application.file_save")` | same pattern | SAME (IR default = false) |
| `commandLineArgs` | ProcessApplicInterface | `!problem_db.get<bool>("interface.application.verbatim")` | `!(contains("application.verbatim") && get<bool>(...))` | SAME (IR default verbatim=false → commandLineArgs=true) |
| `paramsFileWriter` | ProcessApplicInterface | `ParametersFileWriter::get_writer(problem_db.get<unsigned short>("interface.application.parameters_file_format"))` | same with IR store | SAME (IR default = PARAMETERS_FILE_STANDARD) |
| `resultsFileReader` | ProcessApplicInterface | `ResultsFileReader::get_reader(format, labeled_results)` | same with IR store | SAME (IR defaults: RESULTS_FILE_STANDARD, labeled_results=false) |
| `multipleParamsFiles` | ProcessApplicInterface | false (overridden in body) | false (same) | SAME |
| `iFilterName` | ProcessApplicInterface | `problem_db.get<const String>("interface.application.input_filter")` | `contains ? get : ""` | SAME (IR default = "") |
| `oFilterName` | ProcessApplicInterface | `problem_db.get<const String>("interface.application.output_filter")` | `contains ? get : ""` | SAME (IR default = "") |
| `programNames` | ProcessApplicInterface | `problem_db.get<const StringArray>("interface.application.analysis_drivers")` | `contains ? get : StringArray()` | SAME (IR default = empty) |
| `specifiedParamsFileName` | ProcessApplicInterface | `problem_db.get<const String>("interface.application.parameters_file")` | `contains ? get : ""` | SAME (IR default = "") |
| `specifiedResultsFileName` | ProcessApplicInterface | `problem_db.get<const String>("interface.application.results_file")` | `contains ? get : ""` | SAME (IR default = "") |
| `allowExistingResults` | ProcessApplicInterface | `problem_db.get<bool>("interface.allow_existing_results")` | `contains ? get : false` | SAME (IR default = false) |
| `useWorkdir` | ProcessApplicInterface | `problem_db.get<bool>("interface.useWorkdir")` | `contains ? get : false` | SAME (IR default = false) |
| `workDirName` | ProcessApplicInterface | `problem_db.get<const String>("interface.workDir")` | `contains ? get : ""` | SAME (IR default = "") |
| `dirTag` | ProcessApplicInterface | `problem_db.get<bool>("interface.dirTag")` | `contains ? get : false` | SAME (IR default = false) |
| `dirSave` | ProcessApplicInterface | `problem_db.get<bool>("interface.dirSave")` | `contains ? get : false` | SAME (IR default = false) |
| `linkFiles` | ProcessApplicInterface | `problem_db.get<const StringArray>("interface.linkFiles")` | `contains ? get : StringArray()` | SAME (IR default = empty) |
| `copyFiles` | ProcessApplicInterface | `problem_db.get<const StringArray>("interface.copyFiles")` | `contains ? get : StringArray()` | SAME (IR default = empty) |
| `templateReplace` | ProcessApplicInterface | `problem_db.get<bool>("interface.templateReplace")` | `contains ? get : false` | SAME (IR default = false) |

---

## 2. Body Side Effects

### Interface(ProblemDescDB) ctor body
- Assigns `interfaceId` auto-id if empty. No AMPL parsing (moved to `bind_algebraic_mappings()`).

### Interface(IRStore) ctor body
- Same as DB ctor body. No AMPL parsing.

### ApplicationInterface ctor bodies — identical on both sides
- Both read `algebraic_mappings` filename, set `algebraicMappings`, initialize `asl=NULL`, `amplBound=false`. **No file parsing.**
- Both set `coreMappings = (numAnalysisDrivers > 0)`.
- Both emit `Cerr` / `abort_handler(-1)` if `!coreMappings && !algebraicMappings && interfaceType > DEFAULT_INTERFACE`.
- Both emit `Cerr` / `abort_handler(INTERFACE_ERROR)` if `batchEval && failAction == "continuation"`.

### ProcessApplicInterface ctor bodies — identical on both sides
- If `useWorkdir`, converts relative driver paths to absolute via `WorkdirHelper::resolve_driver_path`.
- May emit `Cout` messages at `DEBUG_OUTPUT` level about adjusted paths. NOTE: since `outputLevel` is NORMAL_OUTPUT on the IRStore path, the debug message is never emitted even if the user requested debug output — a minor behavioral difference in log output.
- Sets `multipleParamsFiles = true` if `num_programs > 1 && !analysisComponents.empty()`.
- For concurrent eval scenarios (`require_unique`), may emit `Cout` warnings and auto-enable `dirTag` or `fileTagFlag`. Logic is identical.

### SysCallApplicInterface ctor bodies — both empty; only delegate to ProcessApplicInterface.

---

## 3. Cross-Block Reads on the DB Side

These are `ProblemDescDB::get<T>` calls where the block prefix is NOT `"interface."`:

| DB block.key | Used for member | IRStore status |
|---|---|---|
| `method.output` | `outputLevel` (Interface, DakotaInterface.cpp:83) | **MISSING** — IRStore path hard-codes `NORMAL_OUTPUT` (DakotaInterface.cpp:191) |
| `responses.hessian_type` | Hessian mode for AMPL `asl` allocation | read from injected `Response` in `bind_algebraic_mappings()` — not a cross-block read |

No other cross-block reads exist in the four constructor chains.

---

## 4. IRStore Key Name Verification

Mapping rule: `ProblemDescDB::get<T>("block.X")` → `ir_query::get(state, "block.X")` → strips block prefix → `active_store(block).get<T>("X")`.

All `interface.` keys used in the constructor chain (ProcessApplicInterface, ApplicationInterface) have been verified against `generated_ir_interface.cpp`. Each IRStore key in the IRStore ctors matches its corresponding `ProblemDescDB` key after stripping the `"interface."` prefix. No mismatches found.

The IRStore ProcessApplicInterface ctor uses `contains()` guards before each `get()` call. All keys have contract defaults in the generated IR tables (from `initialize_store_defaults`), so `contains()` is always `true` and the guards are harmless but redundant. This pattern differs from the ApplicationInterface IRStore ctor which calls `get()` directly without `contains()`; both are safe since defaults are always populated.

---

## 5. What Study Does After Construction

`Study::interface(const IRStore&)` at `src/Study.cpp:265` only dispatches to the appropriate constructor and returns the `shared_ptr<Interface>`. It does **not** call `output_level()` or any other setter on the constructed interface after construction.

The `Interface::output_level(short level)` setter exists (DakotaInterface.cpp:233–241) and is used by other callers (e.g. iterators that may lower output level), but `Study::interface()` does not invoke it. Therefore, the `outputLevel = NORMAL_OUTPUT` set in the IRStore ctor is never patched to match the method's output level.

---

## Summary of DIFFERENT / MISSING Items

| # | Item | File:line (DB side) | File:line (IRStore side) | Impact |
|---|------|---------------------|--------------------------|--------|
| 1 | `outputLevel` DIFFERENT | DakotaInterface.cpp:83 (reads `method.output`) | DakotaInterface.cpp:191 (hard-codes NORMAL_OUTPUT) | Affects verbosity of all Cout/Cerr inside the interface at non-NORMAL output levels |
| 2 | `fineGrainEvalCounters` DIFFERENT | DakotaInterface.cpp:84 | DakotaInterface.cpp:192 (always false) | Fine-grained per-function eval counters never activated in IRStore path |
| 3 | ~~AMPL block MISSING~~ | — | — | **RESOLVED**: AMPL state moved to `ApplicationInterface`; both ctors record filename; parsing deferred to `bind_algebraic_mappings()`. Both paths are equivalent. |
| 4 | `sharedStudyServices` DIFFERENT | ApplicationInterface.cpp:86–146 (nullptr) | ApplicationInterface.cpp:183–244 (set) | Design difference; `parallelLib`/`runOptions` equivalently bound in both paths |
