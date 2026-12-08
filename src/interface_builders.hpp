/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#pragma once

/// @file interface_builders.hpp
/// Interface builder functions (§9 of component_builder_contract.md).
/// One builder per registry key; registered in InterfaceRegistry::InterfaceRegistry().

#include "IRBlockRef.hpp"
#include <memory>

namespace Dakota {

class Interface;
class BuildContext;

/// Builder for SYSTEM_INTERFACE (§10 of component_builder_contract.md).
/// Constructs a SysCallApplicInterface via the IRStore constructor.
/// AMPL is fully supported in the IRStore ctor (§8); no special-casing needed.
std::shared_ptr<Interface> build_system_interface(BuildContext& ctx, IRBlockRef ref);

} // namespace Dakota
