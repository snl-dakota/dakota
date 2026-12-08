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
/// docs/dev/design/di_construction/component_builder_contract.md).

#include "IRBlockRef.hpp"      // IRBlockRef, BuildError
#include "ProblemDescDB.hpp"   // complete type for legacy_db_ctor<T> template

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Dakota {

class ParallelLibrary;
class OutputManager;
class StudyServices;
class IRStore;

// ---------------------------------------------------------------------------
// BuildTraits<T>  (§2 of component_builder_contract.md)
// ---------------------------------------------------------------------------

/// Primary template — intentionally left undefined.
/// Each hierarchy specializes this in its own registry header, providing:
///   static constexpr IRBlockType block_type;
///   using Registry = <per-hierarchy registry type>;
///   static std::shared_ptr<T> build(Registry&, BuildContext&, IRBlockRef);
///   // Optional:
///   static void post_build(Registry&, std::shared_ptr<T>);
template <typename T>
struct BuildTraits;

// ---------------------------------------------------------------------------
// BuildContext  (§3 of component_builder_contract.md)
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

  // --- Generic build dispatch (§3) --------------------------------------

  /// Return a cached object for `ref`, building it via BuildTraits<T> if needed.
  /// Performs a cycle check and dispatches to BuildTraits<T>::build(registry<T>(), ...).
  /// Requires BuildTraits<T> to be specialized (include the hierarchy header).
  template <typename T>
  std::shared_ptr<T> get(IRBlockRef ref);

  /// Return (or lazily create) the per-context registry for hierarchy T.
  /// Requires BuildTraits<T> to be specialized (include the hierarchy header).
  template <typename T>
  typename BuildTraits<T>::Registry& registry();

  /// Make a BuildError for `ref` whose message names the block type and id
  /// (or "<no id> #index" if the block has none), per §5.
  BuildError error(IRBlockRef ref, const std::string& reason) const;

  /// Call file_cleanup() on every cached object in every registry that
  /// supports it.
  void file_cleanup();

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

  /// Generic cache keyed by IRBlockRef; values stored type-erased as void.
  std::unordered_map<IRBlockRef, std::shared_ptr<void>> m_ref_cache;

  /// Per-hierarchy registries stored type-erased, keyed by IRBlockType.
  std::unordered_map<IRBlockType, std::shared_ptr<void>> m_registries;

  /// Cleanup callbacks registered by registry<T>() for hierarchies that
  /// declare Registry::file_cleanup().
  std::unordered_map<IRBlockType, std::function<void()>> m_cleanup_callbacks;

  /// Refs currently being built (cycle detection).
  std::unordered_set<IRBlockRef> m_in_progress;

  /// Log of refs built by legacy ctors.
  std::vector<IRBlockRef> m_legacy_log;

  bool strictMode = false;

  // Static registry: DB-rep raw pointer -> BuildContext*
  static std::unordered_map<const ProblemDescDB*, BuildContext*> s_registry;
};

// ---------------------------------------------------------------------------
// BuildContext::get<T>  (§3 of component_builder_contract.md)
// ---------------------------------------------------------------------------

template <typename T>
std::shared_ptr<T> BuildContext::get(IRBlockRef ref)
{
  if (ref.type != BuildTraits<T>::block_type)
    throw error(ref, "get<T>: ref block type does not match BuildTraits<T>");

  // Cache hit: return existing object cast to T.
  auto it = m_ref_cache.find(ref);
  if (it != m_ref_cache.end())
    return std::static_pointer_cast<T>(it->second);

  // Cycle check.
  if (m_in_progress.count(ref))
    throw error(ref, "pointer cycle detected");

  m_in_progress.insert(ref);

  std::shared_ptr<T> obj;
  try {
    obj = BuildTraits<T>::build(registry<T>(), *this, ref);
  } catch (...) {
    m_in_progress.erase(ref);
    throw;
  }

  m_in_progress.erase(ref);

  if (obj) {
    m_ref_cache[ref] = obj;   // shared_ptr<T> -> shared_ptr<void> is implicit
    // Post-build hook (optional; specializations that need it define it).
    if constexpr (requires {
        BuildTraits<T>::post_build(
            std::declval<typename BuildTraits<T>::Registry&>(),
            std::declval<std::shared_ptr<T>>());
    }) {
      BuildTraits<T>::post_build(registry<T>(), obj);
    }
  }

  return obj;
}

// ---------------------------------------------------------------------------
// BuildContext::registry<T>  (§3 of component_builder_contract.md)
// ---------------------------------------------------------------------------

template <typename T>
typename BuildTraits<T>::Registry& BuildContext::registry()
{
  constexpr IRBlockType bt = BuildTraits<T>::block_type;
  auto it = m_registries.find(bt);
  if (it == m_registries.end()) {
    auto reg = std::make_shared<typename BuildTraits<T>::Registry>();

    // Register a cleanup callback if the registry type has file_cleanup().
    if constexpr (requires { reg->file_cleanup(); }) {
      typename BuildTraits<T>::Registry* raw = reg.get();
      m_cleanup_callbacks[bt] = [raw]() { raw->file_cleanup(); };
    }

    it = m_registries.emplace(bt, std::move(reg)).first;
  }
  return *std::static_pointer_cast<typename BuildTraits<T>::Registry>(it->second);
}

// ---------------------------------------------------------------------------
// legacy_db_ctor<T>  (§2 of component_builder_contract.md)
// ---------------------------------------------------------------------------

/// Wrapper that makes a ProblemDescDB-constructor class participate in the
/// new BuildContext-based registry.  Calls ctx.note_legacy(ref) (which throws
/// in strict mode), positions the DB cursor on ref using a ScopedCursor RAII
/// guard, then delegates to T(problem_db, parallel_lib, extra...).
///
/// The cursor guard saves the full cursor state on entry and restores it on
/// scope exit — including when an exception is thrown — so a caller whose
/// cursor points at a different block is unaffected.
template <typename T, typename... Extra>
std::shared_ptr<T> legacy_db_ctor(BuildContext& ctx, IRBlockRef ref,
                                   Extra&&... extra)
{
  ctx.note_legacy(ref);
  ProblemDescDB::ScopedCursor cursor(ctx.problem_db(), ref);
  return std::make_shared<T>(ctx.problem_db(), ctx.parallel_library(),
                              std::forward<Extra>(extra)...);
}

} // namespace Dakota
