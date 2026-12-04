/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#include "BuildContext.hpp"
#include "interface_utils.hpp"   // complete type for InterfaceRegistry
#include "ProblemDescDB.hpp"
#include "ParallelLibrary.hpp"
#include "OutputManager.hpp"
#include "StudyServices.hpp"
#include "DakotaInterface.hpp"
#include "interface_builders.hpp"

#include <cstdlib>  // std::getenv

namespace Dakota {

// ---------------------------------------------------------------------------
// Static member definitions
// ---------------------------------------------------------------------------

std::unordered_map<const ProblemDescDB*, BuildContext*> BuildContext::s_registry;

// ---------------------------------------------------------------------------
// BuildContext constructor / destructor
// ---------------------------------------------------------------------------

BuildContext::BuildContext(ProblemDescDB& problem_db,
                           ParallelLibrary& parallel_lib,
                           OutputManager& output_mgr)
  : problemDescDB(problem_db),
    parallelLib(parallel_lib)
{
  // --- Read strict mode from environment variable (§6) --------------------
  const char* strict_env = std::getenv("DAKOTA_DI_STRICT");
  strictMode = (strict_env && std::string(strict_env) == "1");

  // --- Build non-owning shared_ptrs for StudyServices (§3) ---------------
  // These shared_ptrs use a no-op deleter so that the Environment's members
  // are not double-deleted when StudyServices is destroyed.
  auto pl_ptr = std::shared_ptr<ParallelLibrary>(&parallel_lib,
                                                  [](ParallelLibrary*){});
  auto om_ptr = std::shared_ptr<OutputManager>(&output_mgr,
                                                [](OutputManager*){});
  // RunOptions (= UserModes): same object ApplicationInterface binds to
  // (ApplicationInterface.cpp:90: const_cast<RunOptions&>(parallelLib.user_modes())).
  auto ro_ptr = std::shared_ptr<RunOptions>(
      &const_cast<RunOptions&>(parallel_lib.user_modes()),
      [](RunOptions*){});

  sharedStudyServices = std::make_shared<StudyServices>(pl_ptr, om_ptr, ro_ptr);

  // --- Build the interface registry --------------------------------------
  interfaceRegistry = std::make_unique<InterfaceRegistry>();

  // --- Register this context in the static map (keyed by DB rep) --------
  const ProblemDescDB* key = problem_db.get_rep().get();
  s_registry[key] = this;
}


BuildContext::~BuildContext()
{
  // Unregister from the static map so that find() returns nullptr after
  // this context is destroyed.  Interfaces may still hold shared_ptr<StudyServices>
  // but those have no-op deleters and do not dangle.
  const ProblemDescDB* key = problemDescDB.get_rep().get();
  s_registry.erase(key);
}

// ---------------------------------------------------------------------------
// Accessors
// ---------------------------------------------------------------------------

const IRStore& BuildContext::store(IRBlockRef ref) const
{
  return problemDescDB.ir_store(ref);
}

// ---------------------------------------------------------------------------
// Legacy-mode tracking (§6)
// ---------------------------------------------------------------------------

void BuildContext::note_legacy(IRBlockRef ref)
{
  m_legacy_log.push_back(ref);
  if (strictMode)
    throw error(ref, "built by legacy ProblemDescDB constructor (strict mode)");
}


BuildError BuildContext::error(IRBlockRef ref, const std::string& reason) const
{
  // Best effort: the ref may not name an existing block (e.g. a bad index).
  std::string id;
  try {
    const IRStore& s = store(ref);
    if (s.contains("id"))
      id = s.get<String>("id");
  } catch (...) {}
  return BuildError(ref.type, ref.index, id, reason);
}

// ---------------------------------------------------------------------------
// Interface builds
// ---------------------------------------------------------------------------

std::shared_ptr<Interface> BuildContext::get_interface(IRBlockRef ref)
{
  // Cache hit
  auto it = m_ref_cache.find(ref);
  if (it != m_ref_cache.end())
    return it->second;

  // Cycle check
  if (m_in_progress.count(ref))
    throw error(ref, "pointer cycle detected");

  m_in_progress.insert(ref);

  std::shared_ptr<Interface> iface;
  try {
    // Dispatch via the InterfaceRegistry
    const IRStore& s = store(ref);
    unsigned short itype =
      s.contains("type") ? s.get<unsigned short>("type")
                         : static_cast<unsigned short>(DEFAULT_INTERFACE);
    iface = interfaceRegistry->dispatch(itype, *this, ref);
  } catch (...) {
    m_in_progress.erase(ref);
    throw;
  }

  m_in_progress.erase(ref);

  if (iface) {
    m_ref_cache[ref] = iface;
    // Also index by interface id string for interface_cache() compatibility
    m_id_cache[iface->interface_id()] = iface;
  }

  return iface;
}


void BuildContext::file_cleanup()
{
  for (auto& [_, iface] : m_ref_cache)
    iface->file_cleanup();
}

// ---------------------------------------------------------------------------
// Static registry
// ---------------------------------------------------------------------------

BuildContext* BuildContext::find(const ProblemDescDB& db)
{
  const ProblemDescDB* key = db.get_rep().get();
  auto it = s_registry.find(key);
  return (it != s_registry.end()) ? it->second : nullptr;
}


void BuildContext::file_cleanup_all()
{
  for (auto& [_, ctx] : s_registry)
    ctx->file_cleanup();
}

} // namespace Dakota
