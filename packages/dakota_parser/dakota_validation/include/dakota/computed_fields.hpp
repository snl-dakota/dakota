// dakota/computed_fields.hpp
// Computed field functions for Dakota variable types
// Used by both Python (via pybind11) and C++ DSL reader

#define _USE_MATH_DEFINES // required for MSVS
#ifndef DAKOTA_COMPUTED_FIELDS_HPP
#define DAKOTA_COMPUTED_FIELDS_HPP

#include <nlohmann/json.hpp>
#include <string>
#include <functional>
#include <unordered_map>
#include <stdexcept>
#include <math.h>

namespace dakota::computed_fields {

using json = nlohmann::json;

// ============================================================================
// Computed Field Signatures
// ============================================================================

/// Standard (no-args) computed field function signature.
using ComputedFieldFn = std::function<json(const json& instance)>;

/// Args-taking computed field function signature.
/// Used by generic functions that differ only by constants or field names.
/// The args come from the "args" property in the x-computed-fields schema entry.
///
/// Special arg values (strings) for constants JSON cannot represent:
///   "-inf"      → -std::numeric_limits<double>::infinity()
///   "inf"       → +std::numeric_limits<double>::infinity()
///   "INT32_MIN" → std::numeric_limits<int>::min()
///   "INT32_MAX" → std::numeric_limits<int>::max()
using ComputedFieldFnArgs = std::function<json(const json& instance, const json& args)>;

// ============================================================================
// Computed Field Registry
// ============================================================================

/// Registry for computed field functions (both no-args and args variants).
///
/// The DSL reader uses this to compute derived fields based on JSON schema's
/// x-computed-fields entries.  When a schema entry carries "args", the args
/// overload is called; otherwise the no-args overload is used.
class ComputedFieldRegistry {
public:
    /// Get the singleton instance
    static ComputedFieldRegistry& instance();

    /// Register a no-args computed field function
    void register_function(const std::string& name, ComputedFieldFn fn);

    /// Register an args-taking computed field function
    void register_function(const std::string& name, ComputedFieldFnArgs fn);

    /// Check if a function is registered (either variant)
    bool has_function(const std::string& name) const;

    /// Compute a field by name (no-args variant).
    /// Also works for args functions called without args (empty args object).
    /// @throws std::runtime_error if function not found
    json compute(const json& instance, const std::string& function_name) const;

    /// Compute a field by name with args.
    /// @throws std::runtime_error if function not found
    json compute(const json& instance, const std::string& function_name,
                 const json& args) const;

private:
    ComputedFieldRegistry();
    std::unordered_map<std::string, ComputedFieldFn>     functions_;
    std::unordered_map<std::string, ComputedFieldFnArgs> args_functions_;
};

// ============================================================================
// Distribution Moment Functions (shared with validators)
// ============================================================================

/// Poisson moments: mean = lambda, std_dev = sqrt(lambda)
inline std::pair<double, double> poisson_moments(double lambda) {
    return {lambda, std::sqrt(lambda)};
}

/// Binomial moments: mean = n*p, std_dev = sqrt(n*p*(1-p))
inline std::pair<double, double> binomial_moments(int n, double p) {
    double mean = n * p;
    double stdev = std::sqrt(n * p * (1.0 - p));
    return {mean, stdev};
}

/// Negative binomial moments (failures before r successes)
inline std::pair<double, double> negative_binomial_moments(int r, double p) {
    double mean = r * (1.0 - p) / p;
    double var = r * (1.0 - p) / (p * p);
    return {mean, std::sqrt(var)};
}

/// Geometric moments (failures before first success)
inline std::pair<double, double> geometric_moments(double p) {
    double mean = (1.0 - p) / p;
    double var = (1.0 - p) / (p * p);
    return {mean, std::sqrt(var)};
}

/// Exponential moments: mean = beta, std_dev = beta
inline std::pair<double, double> exponential_moments(double beta) {
    return {beta, beta};
}

/// Gamma moments: mean = alpha*beta, std_dev = sqrt(alpha)*beta
inline std::pair<double, double> gamma_moments(double alpha, double beta) {
    double mean = alpha * beta;
    double stdev = std::sqrt(alpha) * beta;
    return {mean, stdev};
}

/// Gumbel moments using Pecos/Dakota parameterization:
/// mean = beta + EulerGamma/alpha, std_dev = pi/(sqrt(6)*alpha)
inline std::pair<double, double> gumbel_moments(double alpha, double beta) {
    constexpr double euler_gamma = 0.5772156649015329;
    double mean = beta + euler_gamma / alpha;
    double stdev = M_PI / (std::sqrt(6.0) * alpha);
    return {mean, stdev};
}

/// Frechet moments: mean = beta*Gamma(1-1/alpha), std_dev from variance formula
inline std::pair<double, double> frechet_moments(double alpha, double beta) {
    double mean = (alpha > 1.0) ? beta * std::tgamma(1.0 - 1.0/alpha) : beta;
    double var = (alpha > 2.0) ?
        beta * beta * (std::tgamma(1.0 - 2.0/alpha) -
                       std::pow(std::tgamma(1.0 - 1.0/alpha), 2.0)) :
        beta * beta;
    return {mean, std::sqrt(var)};
}

/// Weibull moments: mean = beta*Gamma(1+1/alpha), std_dev from variance formula
inline std::pair<double, double> weibull_moments(double alpha, double beta) {
    double g1 = std::tgamma(1.0 + 1.0/alpha);
    double g2 = std::tgamma(1.0 + 2.0/alpha);
    double mean = beta * g1;
    double var = beta * beta * (g2 - g1 * g1);
    return {mean, std::sqrt(var)};
}

// ============================================================================
// Continuous Aleatory Uncertain - Computed Fields
// ============================================================================

// Exponential
json exponential_lower_bounds(const json& instance);
json exponential_upper_bounds(const json& instance);

// Gamma
json gamma_lower_bounds(const json& instance);
json gamma_upper_bounds(const json& instance);

// Gumbel
json gumbel_lower_bounds(const json& instance);
json gumbel_upper_bounds(const json& instance);

// Frechet
json frechet_lower_bounds(const json& instance);
json frechet_upper_bounds(const json& instance);

// Weibull
json weibull_lower_bounds(const json& instance);
json weibull_upper_bounds(const json& instance);

// ============================================================================
// Discrete Aleatory Uncertain - Computed Fields
// ============================================================================

// Poisson
json poisson_lower_bounds(const json& instance);
json poisson_upper_bounds(const json& instance);

// Binomial
json binomial_lower_bounds(const json& instance);
json binomial_upper_bounds(const json& instance);

// Negative Binomial
json negative_binomial_lower_bounds(const json& instance);
json negative_binomial_upper_bounds(const json& instance);

// Geometric
json geometric_lower_bounds(const json& instance);
json geometric_upper_bounds(const json& instance);

// Hypergeometric
json hypergeometric_lower_bounds(const json& instance);
json hypergeometric_upper_bounds(const json& instance);

// ============================================================================
// Helper: compute per-variable apportionment from count + optional per_variable
// ============================================================================

/// Broadcast a length-1 per-variable vector to `count` entries.
///
/// compare_len1 no longer expands length-1 arrays; every consumer that
/// iterates over such a vector must call this helper first so that a single
/// value is treated as applying uniformly to all variables.
inline std::vector<int> broadcast_len1(const std::vector<int>& v, int count) {
    if (v.size() == 1 && count > 1)
        return std::vector<int>(count, v[0]);
    return v;
}

/// Given total flat list size, count of variables, and optional per_variable array,
/// return vector of sizes per variable.
inline std::vector<int> get_apportionment(const json& instance,
    const char* per_var_key, const char* flat_key, const char* count_key = "count")
{
    int count = instance.at(count_key).get<int>();
    std::vector<int> sizes;
    if (instance.contains(per_var_key) && !instance[per_var_key].is_null()) {
        sizes = broadcast_len1(instance[per_var_key].get<std::vector<int>>(), count);
    } else {
        int total = instance.at(flat_key).size();
        int per = total / count;
        sizes.assign(count, per);
    }
    return sizes;
}

// ============================================================================
// Histogram Bin Uncertain - Computed Fields
// ============================================================================

json histogram_bin_lower_bounds(const json& instance);
json histogram_bin_upper_bounds(const json& instance);

// ============================================================================
// Generic: Partitioned min or max over a flat list partitioned per variable
// ============================================================================
// args: {"type": "int"|"str"|"real",
//        "direction": "min"|"max",
//        "per_var_key": "<field>",
//        "flat_key": "<field>"}
//
// Replaces:
//   histogram_point_{int,str,real}_{lower,upper}_bounds  (per_var_key="pairs_per_variable", flat_key="abscissas")
//   discrete_set_{int,str,real}_{lower,upper}_bounds     (per_var_key="elements_per_variable", flat_key="elements")
json partitioned_min_max(const json& instance, const json& args);

// ============================================================================
// Normal Uncertain - Computed Fields
// ============================================================================

json normal_uncertain_lower_bounds(const json& instance);
json normal_uncertain_upper_bounds(const json& instance);
json normal_uncertain_inferred_lower_bounds(const json& instance);
json normal_uncertain_inferred_upper_bounds(const json& instance);

// ============================================================================
// Lognormal Uncertain - Computed Fields
// ============================================================================

json lognormal_uncertain_lower_bounds(const json& instance);
json lognormal_uncertain_upper_bounds(const json& instance);
json lognormal_uncertain_inferred_upper_bounds(const json& instance);

// ============================================================================
// Interval Uncertain - Computed Fields (overall bounds across intervals)
// ============================================================================

json continuous_interval_inferred_lower_bounds(const json& instance);
json continuous_interval_inferred_upper_bounds(const json& instance);
json discrete_interval_inferred_lower_bounds(const json& instance);
json discrete_interval_inferred_upper_bounds(const json& instance);

// ============================================================================
// Generic: Constant bound – user field or constant × count (real version)
// ============================================================================
// args: {"field": "<user_field>", "default": <value>}
//   "default" may be "-inf", "inf", or a JSON number.
//
// Replaces:
//   continuous_design_{lower,upper}_bounds  (field=lower_bounds/upper_bounds, default=-inf/inf)
//   continuous_state_{lower,upper}_bounds   (field=lower_bounds/upper_bounds, default=-inf/inf)
//   nln_inequality_{lower,upper}_bounds     (field=lower_bounds/upper_bounds, default=-inf/0.0)
//   nln_equality_targets                    (field=targets, default=0.0)
json constant_real_bound(const json& instance, const json& args);

// ============================================================================
// Generic: Constant bound – user field or constant × count (integer version)
// ============================================================================
// args: {"field": "<user_field>", "default": <value>}
//   "default" may be "INT32_MIN", "INT32_MAX", or a JSON integer.
//
// Replaces:
//   discrete_design_range_{lower,upper}_bounds  (field=lower/upper_bounds, default=INT32_MIN/MAX)
//   discrete_state_range_{lower,upper}_bounds   (same)
json constant_int_bound(const json& instance, const json& args);

// ============================================================================
// Initial Point / State Computed Fields (design/state types)
// ============================================================================

json continuous_design_initial_point(const json& instance);
json continuous_state_initial_state(const json& instance);
json discrete_design_range_initial_point(const json& instance);
json discrete_state_range_initial_state(const json& instance);

// ============================================================================
// Initial Point Computed Fields (uncertain types) - Group 2
// ============================================================================

// Continuous aleatory uncertain
json normal_uncertain_initial_point(const json& instance);
json lognormal_uncertain_initial_point(const json& instance);
json uniform_uncertain_initial_point(const json& instance);
json loguniform_uncertain_initial_point(const json& instance);
json triangular_uncertain_initial_point(const json& instance);
json exponential_uncertain_initial_point(const json& instance);
json beta_uncertain_initial_point(const json& instance);
json gamma_uncertain_initial_point(const json& instance);
json gumbel_uncertain_initial_point(const json& instance);
json frechet_uncertain_initial_point(const json& instance);
json weibull_uncertain_initial_point(const json& instance);

// Discrete aleatory uncertain
json poisson_uncertain_initial_point(const json& instance);
json binomial_uncertain_initial_point(const json& instance);
json negative_binomial_uncertain_initial_point(const json& instance);
json geometric_uncertain_initial_point(const json& instance);
json hypergeometric_uncertain_initial_point(const json& instance);

// Histogram uncertain
json histogram_bin_uncertain_initial_point(const json& instance);
json histogram_point_int_uncertain_initial_point(const json& instance);
json histogram_point_str_uncertain_initial_point(const json& instance);
json histogram_point_real_uncertain_initial_point(const json& instance);

// Interval uncertain
json continuous_interval_uncertain_initial_point(const json& instance);
json discrete_interval_uncertain_initial_point(const json& instance);

// ============================================================================
// Generic: Set initial from elements – middle element of partitioned flat list
// ============================================================================
// args: {"type": "int"|"str"|"real", "field": "initial_point"|"initial_state"}
//
// Replaces:
//   discrete_uncertain_set_{int,str,real}_initial_point  (type=int/str/real, field=initial_point)
//   discrete_design_set_{int,str,real}_initial_point     (same)
//   discrete_state_set_{int,str,real}_initial_state      (type=int/str/real, field=initial_state)
json set_initial_from_elements(const json& instance, const json& args);

// ============================================================================
// Generic: Descriptors – user value or prefix + 1-based index × count
// ============================================================================
// args: {"prefix": "<prefix>"}
//
// Replaces all 35 per-type descriptor functions:
//   continuous_design_descriptors ("cdv_"), discrete_design_range_descriptors ("ddriv_"), ...
json make_descriptors(const json& instance, const json& args);

// ============================================================================
// Response Computed Fields
// ============================================================================

/// Effective response descriptors: user value or generated labels.
/// Navigates response_type union to build labels (obj_fn_N, least_sq_term_N, etc.)
json responses_descriptors(const json& instance);

// nln_inequality_{lower,upper}_bounds and nln_equality_targets are replaced
// by generic constant_real_bound (declared above).

}  // namespace dakota::computed_fields

#endif // DAKOTA_COMPUTED_FIELDS_HPP
