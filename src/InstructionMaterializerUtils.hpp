/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#pragma once

#include <nlohmann/json_fwd.hpp>

#include <string_view>
#include <vector>

namespace Dakota::InstructionMaterializerUtils {

const nlohmann::json& required_path(const nlohmann::json& block_json,
                                    std::string_view path);

const nlohmann::json* optional_path(const nlohmann::json& block_json,
                                    std::string_view path);

/// Broadcast a length-1 elements_per_variable vector to num_vars entries.
///
/// compare_len1 no longer expands length-1 arrays, so materializer handlers
/// that read elements_per_variable must call this before iterating over the
/// per-variable counts.
inline std::vector<int> broadcast_epv(std::vector<int> epv, int num_vars) {
    if (epv.size() == 1 && num_vars > 1)
        epv.assign(num_vars, epv[0]);
    return epv;
}

} // namespace Dakota::InstructionMaterializerUtils

