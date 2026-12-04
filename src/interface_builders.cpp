/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#include "interface_builders.hpp"
#include "BuildContext.hpp"
#include "ProblemDescDB.hpp"
#include "SysCallApplicInterface.hpp"
#include "StudyServices.hpp"
#include "IRStore.hpp"

namespace Dakota {

// ---------------------------------------------------------------------------
// build_system_interface  (§7, §10.2 of builder_contract.md)
// ---------------------------------------------------------------------------

std::shared_ptr<Interface>
build_system_interface(BuildContext& ctx, IRBlockRef ref)
{
  const IRStore& store = ctx.store(ref);

  // AMPL algebraic_mappings: out of scope for builders (see builder_contract.md §8).
  // The IRStore interface constructor does not support AMPL; delegate to the
  // legacy ProblemDescDB constructor path instead.
  // IRStore key: "algebraic_mappings" (block prefix "interface." is stripped).
  const String algmap = store.contains("algebraic_mappings")
                      ? store.get<String>("algebraic_mappings")
                      : String();
  if (!algmap.empty()) {
    // AMPL: out of scope for builders (see builder_contract.md §8)
    return legacy_db_ctor<SysCallApplicInterface>(ctx, ref);
  }

  // Build via the IRStore constructor.
  auto iface = std::make_shared<SysCallApplicInterface>(store, ctx.services());

  // TRANSITION(DP-1429): the legacy Interface(ProblemDescDB) ctor reads
  // method.output from the active method (DakotaInterface.cpp, Interface ctor).
  // Apply the same value until owner iterators push it down through
  // propagate_output_level(). Like the legacy read, this fails if no method
  // is active.
  const IRStore& method_store =
    ctx.store(ctx.problem_db().ir_active(IRBlockType::Method));
  iface->output_level(method_store.get<short>("output"));

  return iface;
}

} // namespace Dakota
