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
// build_system_interface  (§7, §10.2 of component_builder_contract.md)
// ---------------------------------------------------------------------------

std::shared_ptr<Interface>
build_system_interface(BuildContext& ctx, IRBlockRef ref)
{
  const IRStore& store = ctx.store(ref);

  // Build via the IRStore constructor.
  // algebraic_mappings (AMPL) is now supported in the IRStore ctor: the ctor
  // records the filename and bind_algebraic_mappings() is called by the model.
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
