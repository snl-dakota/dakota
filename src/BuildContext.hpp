/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#pragma once

/// @file BuildContext.hpp
/// BuildContext — per-study context for DI builder dispatch (§3 of
/// docs/dev/design/di_construction/builder_contract.md).

#include "IRBlockRef.hpp"      // IRBlockRef, BuildError
#include "ProblemDescDB.hpp"   // complete type for legacy_db_ctor<T> template

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Dakota {

class Interface;
class ParallelLibrary;
class OutputManager;
class StudyServices;
class IRStore;
class InterfaceRegistry; // forward-declared; defined in interface_utils.hpp

// ---------------------------------------------------------------------------
// BuildContext  (§3 of builder_contract.md)
// ---------------------------------------------------------------------------

/// One BuildContext per study (per ProblemDescDB rep), owned by Environment.
/// Created in Environment::construct() before the top-level iterator is built.
class BuildContext {
public:
  /// Construct and register for the given study triple.
  /// Builds a StudyServices from non-owning shared_ptrs to the Environment's
  /// own members (§3: parallel_lib, output_mgr, run_options).
  BuildContext(ProblemDescDB& problem_db,
               ParallelLibrary& parallel_lib,
               OutputManager& output_mgr);

  /// Unregisters this context from the static find() map.
  ~BuildContext();

  // Not copyable or movable.
  BuildContext(const BuildContext&) = delete;
  BuildContext& operator=(const BuildContext&) = delete;

  // --- Accessors ---------------------------------------------------------

  ProblemDescDB&  problem_db()      const noexcept { return problemDescDB; }
  ParallelLibrary& parallel_library() const noexcept { return parallelLib; }

  /// Shared StudyServices handed to IRStore constructors.
  std::shared_ptr<StudyServices> services() const noexcept
  { return sharedStudyServices; }

  /// Return the IR store for the given block ref (via problem_db().ir_store(ref)).
  const IRStore& store(IRBlockRef ref) const;

  /// Return true if strict mode is on (DAKOTA_DI_STRICT=1).
  bool strict() const noexcept { return strictMode; }

  // --- Legacy-mode tracking (§6) ----------------------------------------

  /// Record that the given block was built by a legacy ProblemDescDB constructor.
  /// In strict mode (DAKOTA_DI_STRICT=1) this throws BuildError instead.
  void note_legacy(IRBlockRef ref);

  // --- Interface builds (§3) --------------------------------------------

  /// Return a cached interface for `ref`, building it if needed.
  /// Performs a cycle check and dispatches to the InterfaceRegistry.
  std::shared_ptr<Interface> get_interface(IRBlockRef ref);

  /// Make a BuildError for `ref` whose message names the block type and id
  /// (or "<no id> #index" if the block has none), per §5.
  BuildError error(IRBlockRef ref, const std::string& reason) const;

  /// The interface registry used by this context (test hook: see
  /// InterfaceRegistry::replace_entry).
  InterfaceRegistry& interface_registry() noexcept { return *interfaceRegistry; }

  /// Call file_cleanup() on every cached interface.
  void file_cleanup();

  /// Return the interface cache keyed by interface-id string.
  /// Provides backward-compatibility for Interface::interface_cache().
  const std::unordered_map<std::string, std::shared_ptr<Interface>>&
  interface_cache() const noexcept
  { return m_id_cache; }

  // --- Static per-DB registry -------------------------------------------

  /// Find the BuildContext registered for the given problem_db; returns nullptr
  /// if none is registered (e.g. code paths that bypass Environment::construct).
  static BuildContext* find(const ProblemDescDB& db);

  /// Call file_cleanup() on every registered context (used by abort handler).
  static void file_cleanup_all();

private:
  ProblemDescDB&  problemDescDB;
  ParallelLibrary& parallelLib;
  std::shared_ptr<StudyServices> sharedStudyServices;

  /// Registry of interface builders and legacy entries.
  std::unique_ptr<InterfaceRegistry> interfaceRegistry;

  /// Cache by IRBlockRef (lookup during builds).
  std::unordered_map<IRBlockRef, std::shared_ptr<Interface>> m_ref_cache;
  /// Cache by interface-id string (for interface_cache() compatibility).
  std::unordered_map<std::string, std::shared_ptr<Interface>> m_id_cache;

  /// Refs currently being built (cycle detection).
  std::unordered_set<IRBlockRef> m_in_progress;

  /// Log of refs built by legacy ctors.
  std::vector<IRBlockRef> m_legacy_log;

  bool strictMode = false;

  // Static registry: DB-rep raw pointer -> BuildContext*
  static std::unordered_map<const ProblemDescDB*, BuildContext*> s_registry;
};

// ---------------------------------------------------------------------------
// legacy_db_ctor<T>  (§2 of builder_contract.md)
// ---------------------------------------------------------------------------

/// Wrapper that makes a ProblemDescDB-constructor class participate in the
/// new BuildContext-based registry.  Calls ctx.note_legacy(ref) (which throws
/// in strict mode) then delegates to T(problem_db, parallel_lib).
///
/// A debug-mode assertion verifies that the DB cursor's active interface index
/// matches ref.index — this is always true at the current call sites.
template <typename T>
std::shared_ptr<Interface> legacy_db_ctor(BuildContext& ctx, IRBlockRef ref)
{
  ctx.note_legacy(ref);
#ifndef NDEBUG
  if (ref.type == IRBlockType::Interface) {
    int active = ctx.problem_db().get_active_interface_index();
    if (static_cast<size_t>(active) != ref.index)
      throw ctx.error(ref,
        "legacy_db_ctor: DB cursor interface index (" +
        std::to_string(active) + ") != ref.index (" +
        std::to_string(ref.index) + ")");
  }
#endif
  return std::make_shared<T>(ctx.problem_db(), ctx.parallel_library());
}

} // namespace Dakota
