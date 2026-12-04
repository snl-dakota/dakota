/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#pragma once

/// @file interface_builders.hpp
/// Interface builder functions (§9 of builder_contract.md).
/// One builder per registry key; registered in InterfaceRegistry::InterfaceRegistry().

#include "IRBlockRef.hpp"
#include <memory>

namespace Dakota {

class Interface;
class BuildContext;

/// Builder for SYSTEM_INTERFACE (§10.2 of builder_contract.md).
/// Constructs a SysCallApplicInterface via the IRStore constructor unless the
/// spec contains algebraic_mappings (which are AMPL and out of scope; see §8).
std::shared_ptr<Interface> build_system_interface(BuildContext& ctx, IRBlockRef ref);

} // namespace Dakota
