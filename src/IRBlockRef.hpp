/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#pragma once

#include "IRState.hpp"
#include <stdexcept>
#include <string>

namespace Dakota {

// ---------------------------------------------------------------------------
// IRBlockRef  (§2 of component_builder_contract.md)
// ---------------------------------------------------------------------------

/// Identity of one IR block: its type and resolved index within that type's list.
/// Used as a cache key in BuildContext and as the argument to builders.
struct IRBlockRef {
  IRBlockType type;
  size_t index;

  bool operator==(const IRBlockRef& o) const noexcept
  { return type == o.type && index == o.index; }
};

} // namespace Dakota

// std::hash specialisation so IRBlockRef can be used as an unordered_map key
namespace std {
template <>
struct hash<Dakota::IRBlockRef> {
  size_t operator()(const Dakota::IRBlockRef& r) const noexcept {
    size_t h1 = std::hash<int>{}(static_cast<int>(r.type));
    size_t h2 = std::hash<size_t>{}(r.index);
    return h1 ^ (h2 << 32) ^ (h2 >> 32);  // mix without UB on 64-bit
  }
};
} // namespace std

namespace Dakota {

// ---------------------------------------------------------------------------
// ir_block_type_name  (§5)
// ---------------------------------------------------------------------------

/// Return the lowercase name of a block type for use in error messages.
inline std::string ir_block_type_name(IRBlockType type)
{
  switch (type) {
  case IRBlockType::Environment: return "environment";
  case IRBlockType::Method:      return "method";
  case IRBlockType::Model:       return "model";
  case IRBlockType::Variables:   return "variables";
  case IRBlockType::Interface:   return "interface";
  case IRBlockType::Responses:   return "responses";
  }
  return "unknown";
}

// ---------------------------------------------------------------------------
// BuildError  (§5)
// ---------------------------------------------------------------------------

/// Exception thrown when a builder fails (§5 of component_builder_contract.md).
/// Message format: "interface 'I1': <reason>"  or  "interface <no id> #2: <reason>".
class BuildError : public std::runtime_error {
public:
  /// Construct from block identity (type, index, id) plus a human-readable reason.
  BuildError(IRBlockType type, size_t index, const std::string& id,
             const std::string& reason)
    : std::runtime_error(
        ir_block_type_name(type) + " " +
        (id.empty() ? ("<no id> #" + std::to_string(index)) : ("'" + id + "'")) +
        ": " + reason)
  {}

  /// Construct with a plain reason string (for cases where the ref is not known yet).
  explicit BuildError(const std::string& reason)
    : std::runtime_error(reason)
  {}
};

} // namespace Dakota
