---
document_type: implementation-evidence
authority: local-execution
owner: ai-assistant
date: 2026-11-30
status: candidate-for-review
integration_branch: WorkInProgress
implementation_branch: feat/agents-dsm3 (fork Soul-Legend/Genesys-Simulator)
base_commit: 598033b772da6c2d88444c8af71a88064e861673
---

# DSM3 agents branch update and runtime defect fixes

This record covers two pieces of work on the fork branch `feat/agents-dsm3`:
updating it with `origin/WorkInProgress`, and fixing five defects found while
running textual (`.gen`) models in batch mode with `genesys_shell`. Each fix is
a separate commit with its own regression test or evidence. Nothing in this
record has been pushed or reviewed yet.

## 1. Commits

| Commit | Scope |
|---|---|
| `48fc9ee1e` | Merge `origin/WorkInProgress` (`598033b77`) into `feat/agents-dsm3` |
| `b38f9926a` | `fix(trace)`: component simulation traces honor the global trace level (D1) |
| `7ea296da2` | `fix(parser)`: `IDENT` and attribute assignment without a current event (D2) |
| `46465e1f5` | `fix(model)`: keep data definitions referenced only by expressions (D3) |
| `e99c78870` | `fix(Record)`: keep the output file open during the replication (D4) |
| `60de7d543` | `fix(build)`: configure `genesys_worker_core` whenever the GUI is built (D5) |

## 2. Environment

- Windows 11 checkout; builds and tests in WSL Ubuntu (copy of the working tree
  under `~/genesys-fork`, no `.git`).
- GCC 15, CMake 4, Ninja, Qt 6.10.2, GNU Bison 3.8.2, flex 2.6.4.
- Optional plugin system packages are **not** installed: Octave, R, libSBML,
  ngspice and Python `Development.Embed`. This explains the environmental test
  failures listed in Section 9.
- Manual: MiKTeX `xelatex`, `biber` and `makeindex` on Windows.

## 3. Merge of WorkInProgress

The fork was 22 commits ahead and 302 behind `origin/WorkInProgress`
(merge base `6d1c4be0b`). Two textual conflicts and two semantic follow-ups were
resolved in the merge commit:

- `source/plugins/PluginConnectorDummyImpl1.cpp`: kept the Agents
  data-definition includes and took the relocated `EntityGroup` header
  (`plugins/data/DiscreteProcessing/Grouping`).
- `source/tests/unit/test_model_save_diagnostics.cpp`: took the
  WorkInProgress version of the record-serialization test (it also checks
  `SERIALIZATION_FAILED` and that the model stays marked as changed).
- `PersistenceDefaultImpl2::save`: both sides added rejection of failed record
  saves. The fork's `SaveInstanceChecked` result is kept, but a failed record is
  now reported and skipped so that the WorkInProgress end-of-records check
  returns `false` with `SERIALIZATION_FAILED`; previously the fork returned early
  and the diagnostic contract of the merged test was not met.
- `smarts/Agents/PublicConsultation.cpp`: `Create` and `Dispose` moved to
  `plugins/components/DiscreteProcessing/SourceSink`.

After the merge, `tests-unit` built except two GUI test units (Section 9) and
2,131 of 2,154 tests passed; the 23 failures are environmental (Section 9). The
fork's own agent tests and the save-diagnostics tests passed.

## 4. D1 — component traces ignored the trace level

**Problem (confirmed by executed evidence).** Every L8/L9 component message,
such as Assign's `Let tArr = ...` with the full expression text, was printed at
any configured trace level. With large expressions this produced about 1 GB of
standard output per batch run and twice made the WSL instance fail.

**Root cause.** `ModelDataDefinition::traceSimulation` (three overloads) passed
`showAnyway=true` to `TraceManager`. When no element-specific trace level is
enabled, this skips the global level and the per-object exception rules.

**Fix.** Pass `_traceLevelSpecificEnabled` instead. An enabled element-specific
level, already checked by `_checkSpecificTraceLevel`, still overrides the global
level.

**Evidence.** `fork_repro/g8_trace.gen` (M/M/1 with one Assign, 1,000 s) printed
1,847 lines including 102 `Let tArr` L9 lines; after the fix, 235 lines and no
L9 lines.

**Tests.** `ComponentSimulationTracesHonorGlobalTraceLevel` fails before the fix
(88 traces above L5) and passes after it;
`ElementSpecificTraceLevelStillOverridesGlobalLevel` guards the override.

**Side effect.** The existing test
`BacteriaColonyEmitsFirstChannelCoefficientMismatchDiagnosticOnceWhenSignalGridAttached`
added the colony to the exception list without disabling "all allowed", which
*excludes* the colony; it passed only because exception rules were ignored. The
test now uses the documented whitelist idiom
(`setTraceSimulationRuleAllAllowed(false)`, as in `Smart_BatchSeparate.cpp`).
That example application now filters traces as it was written to do.

## 5. D2 — `IDENT` crashed the model check

**Problem (confirmed).** Any model with `IDENT` in an Assign crashed with a
segmentation fault at `sim start`.

**Root cause.** `Model::check` validates expressions with `parseExpression`,
which fully evaluates them before the simulation has a current event. The
grammar action for `IDENT` and both attribute-assignment actions dereferenced
`getCurrentEvent()->getEntity()` without a check (the grammar already carried a
`@TODO` for the assignment case).

**Fix.** `currentParserEntity()` returns `nullptr` outside event processing.
`IDENT` evaluates to 0 during checking and to the entity id during the
simulation; an attribute assignment without an entity only returns the value.
`GenesysParser.cpp` was regenerated with Bison 3.8.2 and the flags of
`source/parser/CMakeLists.txt`, run from `parserBisonFlex/` as for the committed
file. A clean regeneration of the previous grammar differed from the committed
file only by trailing spaces on eight action lines; those were preserved. The
remaining diff is the new code plus shifted `#line` directives and the debug
rule-line table. `GenesysParser.h` is unchanged. `bisonparser.xml` and
`bisonparser.dot` were not regenerated.

**Evidence.** `fork_repro/g1_ident.gen`: exit 139 before; after, model check
succeeds and the replication finishes.

**Tests.** `IdentIsCheckedWithoutCurrentEventAndEvaluatesDuringSimulation`
segfaults with the old parser and passes with the new one.
`genesys_test_parser_expressions` (35) and `genesys_test_support_parsermanager`
(2) pass.

## 6. D3 — Variables used only in expressions were deleted

**Problem (confirmed).** A `Variable` declared in the model and used only inside
an expression (for example `assignExpr[0]="vBase * 2"`) was removed by the model
check, which then failed with `Literal nao encontrado: "vBase"`.

**Root cause.** `Model::check` runs `_clearOrphanedDataDefinitions` before
checking components. A definition counted as used only when some element held it
as internal or attached data. Only `Decide` and `ModalModel` attach expression
references, and `Decide` does it inside its own `_check`, which runs after the
cleanup. A related detail, not changed here: `checkCreateAttachedReferencedDataDefinition`
uses the key `"Refered_" + type`, so a second reference of the same type replaces
the first.

**Fix.** During the cleanup, a candidate is also kept when its name occurs as a
whole identifier in a text field that a component, or a kept data definition,
would save (`typename`, `name` and `label` are ignored). A kept candidate is
scanned in turn. This covers every plugin without per-plugin changes. The
conservative failure mode is to keep an unused definition whose name appears in
some text field.

**Evidence.** `fork_repro/g7_variable.gen` failed the check before and checks
and runs after.

**Tests.** `VariablesUsedOnlyInExpressionsSurviveModelCheck` covers an Assign
expression and a Decide condition, records `dobro = 42` for every entity, and
confirms an unreferenced Variable is still removed. It fails before the fix.

## 7. D4 — Record reopened its file for every observation

**Problem (confirmed).** `Record` opened its `fileName`, appended one value and
closed it for every observation (the code had a `@TODO`). On slow file systems,
such as a Windows drive mounted in WSL, batch runs were dominated by it.

**Fix.** An `std::ofstream` member is opened by `_initBetweenReplications`
(which already writes the header and `#ReplicationNumber=`), reused by
`_onDispatchEvent`, reopened at each replication start or when the file name
changes, and closed by the destructor. Each line is still flushed, so readers
see every value at once, as before.

**Evidence.** `strace -e openat` on `fork_repro/g9_record.gen` (1,002
observations): 1,003 opens of the output file before, 1 after; the file has the
same 1,014 lines.

**Tests.** `RecordFileKeepsHeaderAndAllObservationsAcrossReplications` checks
the file content over two replications. It passes with old and new code; it
guards the content, and the open count is the strace evidence above.

**Remaining limitation.** Components have no end-of-replication hook, and
`OnEventManager` cannot unregister the handler of a deleted component, so the
file stays open after the run until the next replication or model destruction.
On Windows this can block deleting the file while the model is open.

## 8. D5 — GUI-only configuration did not link

**Problem (confirmed).** Configuring with only `GENESYS_BUILD_GUI_APPLICATION=ON`
succeeded, but `genesys-gui` failed to link: it links `genesys_worker_core`,
whose subdirectory was added only with `GENESYS_BUILD_WORKER_APPLICATION=ON`
(default OFF). `build.ninja` contained a bare `-lgenesys_worker_core`.

**Fix.** The worker subdirectory is added when either option is ON; the
`genesys-worker` executable and its install rule are created only with
`GENESYS_BUILD_WORKER_APPLICATION=ON`. The tools libraries already followed the
same rule.

**Evidence.** Release, tests OFF, only the GUI option ON: after the fix the
target is generated, no `genesys_worker_app` target exists, and `genesys-gui`
links (394/394 steps).

## 9. Validation of the branch head

Executed on the head `60de7d543` plus the documentation in the WSL copy:

- `cmake --build --preset tests-unit -- -k 0`: everything builds except the two
  GUI test units below. `ctest --preset tests-unit`: 2,128 of 2,151 passed. The
  23 failures are exactly the environmental set seen right after the merge; no
  new failure, none fixed.
- `cmake --preset tests-kernel-unit` and build: same two GUI units fail to
  compile; the `genesys_test_persistence_atomic_save_run` custom target fails
  because that binary contains the two environmental `SourceCodePropertyTest`
  failures. `ctest --preset tests-kernel-unit`: 2,140 of 2,164 passed; the 24
  failures are the same 23 plus the `genesys_test_gui_gmdd_layout_NOT_BUILT`
  placeholder.
- New `genesys_test_model_runtime_regressions`: 5/5 passed.
- Release `genesys_shell` on the four reproduction models: all pass the model
  check and finish the replication; `g8_trace.gen` prints 235 lines.
- GUI-only configuration (Section 8): `genesys-gui` links.
- Not run: `tests-smoke`, sanitizers, hosted CI, the GUI with a display.

Counting note: right after the merge, `ctest -N` listed 2,154 tests including
disabled ones, and the merge commit message quotes that number.

Environmental limits, unchanged by this work:

- 23 `tests-unit` tests fail in this host because optional plugin packages are
  missing (Octave, R, libSBML, ngspice, Python `Development.Embed`):
  `SourceCodePropertyTest` (2), whole-cell/biochemical `SimulatorRuntimeTest`
  (13), Python runtime (4), and four tests that expect an empty error list after
  `autoInsertPlugins()` (`TransferFixture.GenRoundTrip...`, three `Read...`).
  The plugin manager reports the missing packages as errors, so these four fail
  whenever any optional package is missing.
- `test_gui_submodel_level.cpp` and `test_gui_efsm_diagram_persistence.cpp` do
  not compile with Qt 6.10: `QObject::findChild` is called with a class that
  lacks `Q_OBJECT`, which Qt 6.10 rejects with a static assertion. CI uses an
  older Qt. Not touched by this branch.

## 10. Problems found but not fixed

| Problem | Evidence | Proposed correction |
|---|---|---|
| Expressions are parsed again on every evaluation, and Assign builds its trace strings before the level is checked | Batch run profile: a `disc()` with about 1,000 pairs costs about 1 ms per entity | Cache the parsed form per expression; build trace text only when the level passes |
| `"Refered_" + type` key in `checkCreateAttachedReferencedDataDefinition` keeps only the last reference of each type | Code inspection | Include the referenced name in the key |
| The random-number seed is fixed (`SamplerDefaultImpl1.h`, 16021974) and cannot be set from a `.gen` model | Code inspection; identical results across processes | Add a model-level seed field to `ModelSimulation` |
| GUI Data Definitions panel shows wrong names for some ids | Observed once in a GUI screenshot; not investigated | Investigate the panel's id-to-name mapping |
| "Plugins with problems" dialog appears even with `checkSystemPackagesAtStart: false`; "saved model version differs" warning on every load | Observed in GUI and shell runs | Honor the setting; compare versions with the intended tolerance |
| Shell default trace level is L7 (`GenesysShell.cpp`) | Code inspection | Design decision for the maintainer; `trace level <n>` changes it |
| Tests that expect an empty error list after `autoInsertPlugins()` fail when an optional package is missing | Section 9 | Assert on the specific diagnostic, or skip when the dependency is absent |

## 11. Reproduction material

The reproduction models (`g8_trace.gen`, `g1_ident.gen`, `g7_variable.gen`,
`g9_record.gen`), the runner and the parser regeneration script were kept
outside the repository with the local project files. The regression tests in
`source/tests/unit/test_model_runtime_regressions.cpp` encode the same cases.

## 12. Manual impact

The Developer and User Manual sources were updated: trace filtering and the
Record file behavior (`chapter_results_traces_and_reports.tex`), orphan cleanup
during Model Check (`chapter_model_editing_in_the_gui.tex`), `ident` outside
event processing (`chapter_expression_language_reference.tex`), and the GUI and
worker CMake options (`appendix_cmake_options_and_presets.tex`).
The manual was rebuilt on Windows with MiKTeX: `xelatex`, `biber`, `makeindex`
(default style, as `latexmk` in `make.sh` uses it; the template's
`StyleInd.ist` is not in the repository) and two more `xelatex` passes. The
result has 400 pages and no undefined references; it was copied to
`docs/ManualGenESyS.pdf`, as `make.sh` does. `latexmk` itself could not run
because MiKTeX's `latexmk` needs Perl, which is not installed. The new text was
checked in the PDF with `pdftotext`.

## 13. Application to `feat/agents-dsm4` (2026-12-02)

`feat/agents-dsm4` (fork Vitor-Calegari/Genesys-Simulator, tip `3368b9566`) is a
separate rewrite of the agent work. It already contains `origin/WorkInProgress`
up to `598033b77`, which was still the WorkInProgress tip on 2026-12-02, so no
merge was needed. The branch does not change any file touched by the fixes;
in particular the parser grammar is unchanged, so the regenerated
`GenesysParser.cpp` still matches it. The five fixes and the documentation
commit `f77405f40` were cherry-picked without conflicts:

| Commit on `feat/agents-dsm4` | Fix |
|---|---|
| `618e3fd72` | D1, trace level |
| `e5f60b572` | D2, `IDENT` without a current event |
| `a21aec5cc` | D3, expression-only data definitions |
| `1084c5102` | D4, Record output file |
| `3841d0067` | D5, GUI-only build |

Validation on this branch (fresh WSL copy, same environment as Section 2):

- `tests-unit`: 2,132 of 2,155 passed; the 23 failures are exactly the
  environmental set of Section 9. The two Qt 6.10 GUI test units still do not
  compile.
- `ctest -L abm` (agent tests of this branch): 31/31 passed.
- `genesys_test_model_runtime_regressions`: 5/5 passed.
- `tests-kernel-unit`: 2,143 of 2,167 passed; the same 23 plus the
  `genesys_test_gui_gmdd_layout_NOT_BUILT` placeholder.
- Release `genesys_shell`: the four reproduction models pass the check and
  finish; `g8_trace.gen` prints 235 lines.
- Not run: `tests-smoke`, sanitizers, hosted CI, the GUI with a display.
