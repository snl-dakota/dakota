/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#include "BuildContext.hpp"
#include "ProblemDescDB.hpp"
#include "ParallelLibrary.hpp"
#include "OutputManager.hpp"
#include "StudyServices.hpp"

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

  // Per-hierarchy registries are created lazily by registry<T>().

  // --- Register this context in the static map (keyed by DB rep) --------
  const ProblemDescDB* key = problem_db.get_rep().get();
  s_registry[key] = this;
}


BuildContext::~BuildContext()
{
  // Unregister from the static map so that find() returns nullptr after
  // this context is destroyed.  Objects may still hold shared_ptr<StudyServices>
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
// File cleanup
// ---------------------------------------------------------------------------

void BuildContext::file_cleanup()
{
  for (auto& [_, cb] : m_cleanup_callbacks)
    cb();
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
