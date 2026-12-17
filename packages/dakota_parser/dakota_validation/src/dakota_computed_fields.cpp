// dakota_computed_fields.cpp
// Implementation of computed field functions

#define _USE_MATH_DEFINES // required for MSVS
#include <dakota/computed_fields.hpp>
#include <dakota/variable_validators.hpp>
#include <math.h>
#include <algorithm>
#include <limits>
namespace dakota::computed_fields {

// ============================================================================
// ComputedFieldRegistry Implementation
// ============================================================================

ComputedFieldRegistry::ComputedFieldRegistry() {
    // Register normal uncertain computed fields
    register_function("normal_uncertain_lower_bounds", normal_uncertain_lower_bounds);
    register_function("normal_uncertain_upper_bounds", normal_uncertain_upper_bounds);
    register_function("normal_uncertain_inferred_lower_bounds", normal_uncertain_inferred_lower_bounds);
    register_function("normal_uncertain_inferred_upper_bounds", normal_uncertain_inferred_upper_bounds);

    // Register lognormal uncertain computed fields
    register_function("lognormal_uncertain_lower_bounds", lognormal_uncertain_lower_bounds);
    register_function("lognormal_uncertain_upper_bounds", lognormal_uncertain_upper_bounds);
    register_function("lognormal_uncertain_inferred_upper_bounds", lognormal_uncertain_inferred_upper_bounds);

    // Register continuous aleatory uncertain computed fields
    register_function("exponential_lower_bounds", exponential_lower_bounds);
    register_function("exponential_upper_bounds", exponential_upper_bounds);
    register_function("gamma_lower_bounds", gamma_lower_bounds);
    register_function("gamma_upper_bounds", gamma_upper_bounds);
    register_function("gumbel_lower_bounds", gumbel_lower_bounds);
    register_function("gumbel_upper_bounds", gumbel_upper_bounds);
    register_function("frechet_lower_bounds", frechet_lower_bounds);
    register_function("frechet_upper_bounds", frechet_upper_bounds);
    register_function("weibull_lower_bounds", weibull_lower_bounds);
    register_function("weibull_upper_bounds", weibull_upper_bounds);

    // Register discrete aleatory uncertain computed fields
    register_function("poisson_lower_bounds", poisson_lower_bounds);
    register_function("poisson_upper_bounds", poisson_upper_bounds);
    register_function("binomial_lower_bounds", binomial_lower_bounds);
    register_function("binomial_upper_bounds", binomial_upper_bounds);
    register_function("negative_binomial_lower_bounds", negative_binomial_lower_bounds);
    register_function("negative_binomial_upper_bounds", negative_binomial_upper_bounds);
    register_function("geometric_lower_bounds", geometric_lower_bounds);
    register_function("geometric_upper_bounds", geometric_upper_bounds);
    register_function("hypergeometric_lower_bounds", hypergeometric_lower_bounds);
    register_function("hypergeometric_upper_bounds", hypergeometric_upper_bounds);

    // Register histogram bin computed fields
    register_function("histogram_bin_lower_bounds", histogram_bin_lower_bounds);
    register_function("histogram_bin_upper_bounds", histogram_bin_upper_bounds);

    // Register histogram point computed fields
    register_function("histogram_point_int_lower_bounds", histogram_point_int_lower_bounds);
    register_function("histogram_point_int_upper_bounds", histogram_point_int_upper_bounds);
    register_function("histogram_point_str_lower_bounds", histogram_point_str_lower_bounds);
    register_function("histogram_point_str_upper_bounds", histogram_point_str_upper_bounds);
    register_function("histogram_point_real_lower_bounds", histogram_point_real_lower_bounds);
    register_function("histogram_point_real_upper_bounds", histogram_point_real_upper_bounds);

    // Register interval computed fields
    register_function("continuous_interval_inferred_lower_bounds", continuous_interval_inferred_lower_bounds);
    register_function("continuous_interval_inferred_upper_bounds", continuous_interval_inferred_upper_bounds);
    register_function("discrete_interval_inferred_lower_bounds", discrete_interval_inferred_lower_bounds);
    register_function("discrete_interval_inferred_upper_bounds", discrete_interval_inferred_upper_bounds);

    // Register discrete set computed fields
    register_function("discrete_set_int_lower_bounds", discrete_set_int_lower_bounds);
    register_function("discrete_set_int_upper_bounds", discrete_set_int_upper_bounds);
    register_function("discrete_set_str_lower_bounds", discrete_set_str_lower_bounds);
    register_function("discrete_set_str_upper_bounds", discrete_set_str_upper_bounds);
    register_function("discrete_set_real_lower_bounds", discrete_set_real_lower_bounds);
    register_function("discrete_set_real_upper_bounds", discrete_set_real_upper_bounds);

    // Register constant bounds computed fields (design/state)
    register_function("continuous_design_lower_bounds", continuous_design_lower_bounds);
    register_function("continuous_design_upper_bounds", continuous_design_upper_bounds);
    register_function("continuous_state_lower_bounds", continuous_state_lower_bounds);
    register_function("continuous_state_upper_bounds", continuous_state_upper_bounds);
    register_function("discrete_design_range_lower_bounds", discrete_design_range_lower_bounds);
    register_function("discrete_design_range_upper_bounds", discrete_design_range_upper_bounds);
    register_function("discrete_state_range_lower_bounds", discrete_state_range_lower_bounds);
    register_function("discrete_state_range_upper_bounds", discrete_state_range_upper_bounds);

    // Register initial point/state computed fields (design/state)
    register_function("continuous_design_initial_point", continuous_design_initial_point);
    register_function("continuous_state_initial_state", continuous_state_initial_state);
    register_function("discrete_design_range_initial_point", discrete_design_range_initial_point);
    register_function("discrete_state_range_initial_state", discrete_state_range_initial_state);

    // Register initial point computed fields (Group 2: uncertain initial points & discrete set types)
    register_function("normal_uncertain_initial_point", normal_uncertain_initial_point);
    register_function("lognormal_uncertain_initial_point", lognormal_uncertain_initial_point);
    register_function("uniform_uncertain_initial_point", uniform_uncertain_initial_point);
    register_function("loguniform_uncertain_initial_point", loguniform_uncertain_initial_point);
    register_function("triangular_uncertain_initial_point", triangular_uncertain_initial_point);
    register_function("exponential_uncertain_initial_point", exponential_uncertain_initial_point);
    register_function("beta_uncertain_initial_point", beta_uncertain_initial_point);
    register_function("gamma_uncertain_initial_point", gamma_uncertain_initial_point);
    register_function("gumbel_uncertain_initial_point", gumbel_uncertain_initial_point);
    register_function("frechet_uncertain_initial_point", frechet_uncertain_initial_point);
    register_function("weibull_uncertain_initial_point", weibull_uncertain_initial_point);
    register_function("poisson_uncertain_initial_point", poisson_uncertain_initial_point);
    register_function("binomial_uncertain_initial_point", binomial_uncertain_initial_point);
    register_function("negative_binomial_uncertain_initial_point", negative_binomial_uncertain_initial_point);
    register_function("geometric_uncertain_initial_point", geometric_uncertain_initial_point);
    register_function("hypergeometric_uncertain_initial_point", hypergeometric_uncertain_initial_point);
    register_function("histogram_bin_uncertain_initial_point", histogram_bin_uncertain_initial_point);
    register_function("histogram_point_int_uncertain_initial_point", histogram_point_int_uncertain_initial_point);
    register_function("histogram_point_str_uncertain_initial_point", histogram_point_str_uncertain_initial_point);
    register_function("histogram_point_real_uncertain_initial_point", histogram_point_real_uncertain_initial_point);
    register_function("continuous_interval_uncertain_initial_point", continuous_interval_uncertain_initial_point);
    register_function("discrete_interval_uncertain_initial_point", discrete_interval_uncertain_initial_point);
    register_function("discrete_uncertain_set_int_initial_point", discrete_uncertain_set_int_initial_point);
    register_function("discrete_uncertain_set_str_initial_point", discrete_uncertain_set_str_initial_point);
    register_function("discrete_uncertain_set_real_initial_point", discrete_uncertain_set_real_initial_point);
    register_function("discrete_design_set_int_initial_point", discrete_design_set_int_initial_point);
    register_function("discrete_design_set_str_initial_point", discrete_design_set_str_initial_point);
    register_function("discrete_design_set_real_initial_point", discrete_design_set_real_initial_point);
    register_function("discrete_state_set_int_initial_state", discrete_state_set_int_initial_state);
    register_function("discrete_state_set_str_initial_state", discrete_state_set_str_initial_state);
    register_function("discrete_state_set_real_initial_state", discrete_state_set_real_initial_state);

    // Register descriptor computed fields (all 35 variable types)
    register_function("continuous_design_descriptors", continuous_design_descriptors);
    register_function("discrete_design_range_descriptors", discrete_design_range_descriptors);
    register_function("discrete_design_set_integer_descriptors", discrete_design_set_integer_descriptors);
    register_function("discrete_design_set_string_descriptors", discrete_design_set_string_descriptors);
    register_function("discrete_design_set_real_descriptors", discrete_design_set_real_descriptors);
    register_function("normal_uncertain_descriptors", normal_uncertain_descriptors);
    register_function("lognormal_uncertain_descriptors", lognormal_uncertain_descriptors);
    register_function("uniform_uncertain_descriptors", uniform_uncertain_descriptors);
    register_function("loguniform_uncertain_descriptors", loguniform_uncertain_descriptors);
    register_function("triangular_uncertain_descriptors", triangular_uncertain_descriptors);
    register_function("exponential_uncertain_descriptors", exponential_uncertain_descriptors);
    register_function("beta_uncertain_descriptors", beta_uncertain_descriptors);
    register_function("gamma_uncertain_descriptors", gamma_uncertain_descriptors);
    register_function("gumbel_uncertain_descriptors", gumbel_uncertain_descriptors);
    register_function("frechet_uncertain_descriptors", frechet_uncertain_descriptors);
    register_function("weibull_uncertain_descriptors", weibull_uncertain_descriptors);
    register_function("histogram_bin_uncertain_descriptors", histogram_bin_uncertain_descriptors);
    register_function("poisson_uncertain_descriptors", poisson_uncertain_descriptors);
    register_function("binomial_uncertain_descriptors", binomial_uncertain_descriptors);
    register_function("negative_binomial_uncertain_descriptors", negative_binomial_uncertain_descriptors);
    register_function("geometric_uncertain_descriptors", geometric_uncertain_descriptors);
    register_function("hypergeometric_uncertain_descriptors", hypergeometric_uncertain_descriptors);
    register_function("histogram_point_integer_descriptors", histogram_point_integer_descriptors);
    register_function("histogram_point_string_descriptors", histogram_point_string_descriptors);
    register_function("histogram_point_real_descriptors", histogram_point_real_descriptors);
    register_function("continuous_interval_uncertain_descriptors", continuous_interval_uncertain_descriptors);
    register_function("discrete_interval_uncertain_descriptors", discrete_interval_uncertain_descriptors);
    register_function("discrete_uncertain_set_integer_descriptors", discrete_uncertain_set_integer_descriptors);
    register_function("discrete_uncertain_set_string_descriptors", discrete_uncertain_set_string_descriptors);
    register_function("discrete_uncertain_set_real_descriptors", discrete_uncertain_set_real_descriptors);
    register_function("continuous_state_descriptors", continuous_state_descriptors);
    register_function("discrete_state_range_descriptors", discrete_state_range_descriptors);
    register_function("discrete_state_set_integer_descriptors", discrete_state_set_integer_descriptors);
    register_function("discrete_state_set_string_descriptors", discrete_state_set_string_descriptors);
    register_function("discrete_state_set_real_descriptors", discrete_state_set_real_descriptors);

    // Register response computed fields
    register_function("responses_descriptors",        responses_descriptors);
    register_function("nln_inequality_lower_bounds",  nln_inequality_lower_bounds);
    register_function("nln_inequality_upper_bounds",  nln_inequality_upper_bounds);
    register_function("nln_equality_targets",         nln_equality_targets);
}

ComputedFieldRegistry& ComputedFieldRegistry::instance() {
    static ComputedFieldRegistry registry;
    return registry;
}

void ComputedFieldRegistry::register_function(const std::string& name, ComputedFieldFn fn) {
    functions_[name] = std::move(fn);
}

bool ComputedFieldRegistry::has_function(const std::string& name) const {
    return functions_.find(name) != functions_.end();
}

ComputedFieldFn ComputedFieldRegistry::get_function(const std::string& name) const {
    auto it = functions_.find(name);
    if (it == functions_.end()) {
        throw std::runtime_error("Unknown computed field function: " + name);
    }
    return it->second;
}

json ComputedFieldRegistry::compute(const json& instance, const std::string& function_name) const {
    auto fn = get_function(function_name);
    return fn(instance);
}

// ============================================================================
// Helper: check if a field is present and non-null in the instance
// ============================================================================

static bool cf_has_field(const json& instance, const std::string& field) {
    return instance.contains(field) && !instance.at(field).is_null();
}

// ============================================================================
// Normal Uncertain Computed Fields
// ============================================================================

json normal_uncertain_lower_bounds(const json& instance) {
    if (cf_has_field(instance, "lower_bounds"))
        return instance.at("lower_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    constexpr double neg_inf = -std::numeric_limits<double>::infinity();
    for (int j = 0; j < count; ++j)
        result.push_back(neg_inf);
    return result;
}

json normal_uncertain_upper_bounds(const json& instance) {
    if (cf_has_field(instance, "upper_bounds"))
        return instance.at("upper_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    constexpr double pos_inf = std::numeric_limits<double>::infinity();
    for (int j = 0; j < count; ++j)
        result.push_back(pos_inf);
    return result;
}

json normal_uncertain_inferred_lower_bounds(const json& instance) {
    if (cf_has_field(instance, "lower_bounds"))
        return instance.at("lower_bounds");
    int count = instance.at("count").get<int>();
    const auto& means = instance.at("means");
    const auto& std_devs = instance.at("std_deviations");
    json result = json::array();
    for (int j = 0; j < count; ++j)
        result.push_back(means[j].get<double>() - 3.0 * std_devs[j].get<double>());
    return result;
}

json normal_uncertain_inferred_upper_bounds(const json& instance) {
    if (cf_has_field(instance, "upper_bounds"))
        return instance.at("upper_bounds");
    int count = instance.at("count").get<int>();
    const auto& means = instance.at("means");
    const auto& std_devs = instance.at("std_deviations");
    json result = json::array();
    for (int j = 0; j < count; ++j)
        result.push_back(means[j].get<double>() + 3.0 * std_devs[j].get<double>());
    return result;
}

// ============================================================================
// Lognormal Uncertain Computed Fields
// ============================================================================

static void lognormal_get_moments(const json& instance, int j,
                                   double& mean, double& stdev) {
    // Determine which parameterization is active
    auto resolve_path = [&](const std::string& path) -> const json* {
        const json* cur = &instance;
        std::string::size_type start = 0;
        while (start < path.size()) {
            auto end = path.find('.', start);
            std::string comp = (end == std::string::npos)
                ? path.substr(start)
                : path.substr(start, end - start);
            if (!cur->is_object() || !cur->contains(comp)) return nullptr;
            cur = &(cur->at(comp));
            if (cur->is_null()) return nullptr;
            if (end == std::string::npos) break;
            start = end + 1;
        }
        return cur;
    };

    const json* opt1_means  = resolve_path("parameters.option_1.means");
    const json* opt1_stdev  = resolve_path("parameters.option_1.std_deviations");
    const json* opt2_means  = resolve_path("parameters.option_2.means");
    const json* opt2_ef     = resolve_path("parameters.option_2.error_factors");
    const json* opt3_lambda = resolve_path("parameters.option_3.lambdas");
    const json* opt3_zeta   = resolve_path("parameters.option_3.zetas");

    if (opt1_means && opt1_stdev) {
        mean  = (*opt1_means)[j].get<double>();
        stdev = (*opt1_stdev)[j].get<double>();
    } else if (opt2_means && opt2_ef) {
        mean  = (*opt2_means)[j].get<double>();
        stdev = validation::lognormal_stdev_from_error_factor(mean, (*opt2_ef)[j].get<double>());
    } else if (opt3_lambda && opt3_zeta) {
        auto [m, s] = validation::lognormal_moments_from_params(
            (*opt3_lambda)[j].get<double>(), (*opt3_zeta)[j].get<double>());
        mean = m; stdev = s;
    } else {
        mean = 1.0; stdev = 0.0; // fallback: no parameterization available
    }
}

json lognormal_uncertain_lower_bounds(const json& instance) {
    if (cf_has_field(instance, "lower_bounds"))
        return instance.at("lower_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    for (int j = 0; j < count; ++j)
        result.push_back(0.0);
    return result;
}

json lognormal_uncertain_upper_bounds(const json& instance) {
    if (cf_has_field(instance, "upper_bounds"))
        return instance.at("upper_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    constexpr double pos_inf = std::numeric_limits<double>::infinity();
    for (int j = 0; j < count; ++j)
        result.push_back(pos_inf);
    return result;
}

json lognormal_uncertain_inferred_upper_bounds(const json& instance) {
    if (cf_has_field(instance, "upper_bounds"))
        return instance.at("upper_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    constexpr double pos_inf = std::numeric_limits<double>::infinity();
    // Check if any parameterization is available
    bool has_params = instance.contains("parameters") && !instance.at("parameters").is_null();
    if (!has_params) {
        for (int j = 0; j < count; ++j)
            result.push_back(pos_inf);
        return result;
    }
    for (int j = 0; j < count; ++j) {
        double mean, stdev;
        lognormal_get_moments(instance, j, mean, stdev);
        result.push_back(stdev > 0.0 ? mean + 3.0 * stdev : pos_inf);
    }
    return result;
}

// ============================================================================
// Exponential Computed Fields
// ============================================================================

json exponential_lower_bounds(const json& instance) {
    int count = instance.at("count").get<int>();
    json result = json::array();
    for (int j = 0; j < count; ++j)
        result.push_back(0.0);
    return result;
}

json exponential_upper_bounds(const json& instance) {
    const auto& betas = instance.at("betas");
    json result = json::array();
    for (const auto& b : betas) {
        auto [mean, stdev] = exponential_moments(b.get<double>());
        result.push_back(mean + 3.0 * stdev);
    }
    return result;
}

// ============================================================================
// Gamma Computed Fields
// ============================================================================

json gamma_lower_bounds(const json& instance) {
    int count = instance.at("count").get<int>();
    json result = json::array();
    for (int j = 0; j < count; ++j)
        result.push_back(0.0);
    return result;
}

json gamma_upper_bounds(const json& instance) {
    const auto& alphas = instance.at("alphas");
    const auto& betas = instance.at("betas");
    json result = json::array();
    for (size_t j = 0; j < alphas.size(); ++j) {
        auto [mean, stdev] = gamma_moments(alphas[j].get<double>(),
                                            betas[j].get<double>());
        result.push_back(mean + 3.0 * stdev);
    }
    return result;
}

// ============================================================================
// Gumbel Computed Fields
// ============================================================================

json gumbel_lower_bounds(const json& instance) {
    const auto& alphas = instance.at("alphas");
    const auto& betas = instance.at("betas");
    json result = json::array();
    for (size_t j = 0; j < alphas.size(); ++j) {
        auto [mean, stdev] = gumbel_moments(alphas[j].get<double>(),
                                             betas[j].get<double>());
        result.push_back(mean - 3.0 * stdev);
    }
    return result;
}

json gumbel_upper_bounds(const json& instance) {
    const auto& alphas = instance.at("alphas");
    const auto& betas = instance.at("betas");
    json result = json::array();
    for (size_t j = 0; j < alphas.size(); ++j) {
        auto [mean, stdev] = gumbel_moments(alphas[j].get<double>(),
                                             betas[j].get<double>());
        result.push_back(mean + 3.0 * stdev);
    }
    return result;
}

// ============================================================================
// Frechet Computed Fields
// ============================================================================

json frechet_lower_bounds(const json& instance) {
    int count = instance.at("count").get<int>();
    json result = json::array();
    for (int j = 0; j < count; ++j)
        result.push_back(0.0);
    return result;
}

json frechet_upper_bounds(const json& instance) {
    const auto& alphas = instance.at("alphas");
    const auto& betas = instance.at("betas");
    json result = json::array();
    for (size_t j = 0; j < alphas.size(); ++j) {
        auto [mean, stdev] = frechet_moments(alphas[j].get<double>(),
                                              betas[j].get<double>());
        result.push_back(mean + 3.0 * stdev);
    }
    return result;
}

// ============================================================================
// Weibull Computed Fields
// ============================================================================

json weibull_lower_bounds(const json& instance) {
    int count = instance.at("count").get<int>();
    json result = json::array();
    for (int j = 0; j < count; ++j)
        result.push_back(0.0);
    return result;
}

json weibull_upper_bounds(const json& instance) {
    const auto& alphas = instance.at("alphas");
    const auto& betas = instance.at("betas");
    json result = json::array();
    for (size_t j = 0; j < alphas.size(); ++j) {
        auto [mean, stdev] = weibull_moments(alphas[j].get<double>(),
                                              betas[j].get<double>());
        result.push_back(mean + 3.0 * stdev);
    }
    return result;
}

// ============================================================================
// Poisson Computed Fields
// ============================================================================

json poisson_lower_bounds(const json& instance) {
    int count = instance.at("count").get<int>();
    return json::array_t(count, 0);
}

json poisson_upper_bounds(const json& instance) {
    const auto& lambdas = instance.at("lambdas");
    json result = json::array();
    
    for (const auto& lam : lambdas) {
        auto [mean, stdev] = poisson_moments(lam.get<double>());
        result.push_back(static_cast<int>(std::ceil(mean + 3.0 * stdev)));
    }
    
    return result;
}

// ============================================================================
// Binomial Computed Fields
// ============================================================================

json binomial_lower_bounds(const json& instance) {
    int count = instance.at("count").get<int>();
    return json::array_t(count, 0);
}

json binomial_upper_bounds(const json& instance) {
    // Upper bound = num_trials (can't have more successes than trials)
    return instance.at("num_trials");
}

// ============================================================================
// Negative Binomial Computed Fields
// ============================================================================

json negative_binomial_lower_bounds(const json& instance) {
    // Lower bound = num_trials (minimum successes needed)
    return instance.at("num_trials");
}

json negative_binomial_upper_bounds(const json& instance) {
    const auto& probs = instance.at("probability_per_trial");
    const auto& trials = instance.at("num_trials");
    json result = json::array();
    
    for (size_t j = 0; j < probs.size(); ++j) {
        int r = trials[j].get<int>();
        double p = probs[j].get<double>();
        auto [mean, stdev] = negative_binomial_moments(r, p);
        result.push_back(static_cast<int>(std::ceil(mean + 3.0 * stdev)));
    }
    
    return result;
}

// ============================================================================
// Geometric Computed Fields
// ============================================================================

json geometric_lower_bounds(const json& instance) {
    int count = instance.at("count").get<int>();
    return json::array_t(count, 0);
}

json geometric_upper_bounds(const json& instance) {
    const auto& probs = instance.at("probability_per_trial");
    json result = json::array();
    
    for (const auto& prob : probs) {
        auto [mean, stdev] = geometric_moments(prob.get<double>());
        result.push_back(static_cast<int>(std::ceil(mean + 3.0 * stdev)));
    }
    
    return result;
}

// ============================================================================
// Hypergeometric Computed Fields
// ============================================================================

json hypergeometric_lower_bounds(const json& instance) {
    int count = instance.at("count").get<int>();
    return json::array_t(count, 0);
}

json hypergeometric_upper_bounds(const json& instance) {
    // Upper bound = min(num_drawn, selected_population)
    const auto& num_drawn = instance.at("num_drawn");
    const auto& selected_pop = instance.at("selected_population");
    json result = json::array();
    
    for (size_t j = 0; j < num_drawn.size(); ++j) {
        int drawn = num_drawn[j].get<int>();
        int selected = selected_pop[j].get<int>();
        result.push_back(std::min(drawn, selected));
    }
    
    return result;
}

// ============================================================================
// Histogram Bin Computed Fields
// ============================================================================

json histogram_bin_lower_bounds(const json& instance) {
    auto sizes = get_apportionment(instance, "pairs_per_variable", "abscissas");
    const auto& abscissas = instance.at("abscissas");
    json result = json::array();
    size_t offset = 0;
    for (int n : sizes) {
        result.push_back(abscissas[offset].get<double>());
        offset += n;
    }
    return result;
}

json histogram_bin_upper_bounds(const json& instance) {
    auto sizes = get_apportionment(instance, "pairs_per_variable", "abscissas");
    const auto& abscissas = instance.at("abscissas");
    json result = json::array();
    size_t offset = 0;
    for (int n : sizes) {
        result.push_back(abscissas[offset + n - 1].get<double>());
        offset += n;
    }
    return result;
}

// ============================================================================
// Histogram Point Computed Fields
// ============================================================================

// Generic min/max over partitioned flat list
template <typename T>
static json partitioned_min(const json& instance, const char* per_var_key,
                            const char* flat_key) {
    auto sizes = get_apportionment(instance, per_var_key, flat_key);
    const auto& values = instance.at(flat_key);
    json result = json::array();
    size_t offset = 0;
    for (int n : sizes) {
        T mn = values[offset].get<T>();
        for (int k = 1; k < n; ++k)
            mn = std::min(mn, values[offset + k].get<T>());
        result.push_back(mn);
        offset += n;
    }
    return result;
}

template <typename T>
static json partitioned_max(const json& instance, const char* per_var_key,
                            const char* flat_key) {
    auto sizes = get_apportionment(instance, per_var_key, flat_key);
    const auto& values = instance.at(flat_key);
    json result = json::array();
    size_t offset = 0;
    for (int n : sizes) {
        T mx = values[offset].get<T>();
        for (int k = 1; k < n; ++k)
            mx = std::max(mx, values[offset + k].get<T>());
        result.push_back(mx);
        offset += n;
    }
    return result;
}

json histogram_point_int_lower_bounds(const json& instance) {
    return partitioned_min<int>(instance, "pairs_per_variable", "abscissas");
}
json histogram_point_int_upper_bounds(const json& instance) {
    return partitioned_max<int>(instance, "pairs_per_variable", "abscissas");
}
json histogram_point_str_lower_bounds(const json& instance) {
    return partitioned_min<std::string>(instance, "pairs_per_variable", "abscissas");
}
json histogram_point_str_upper_bounds(const json& instance) {
    return partitioned_max<std::string>(instance, "pairs_per_variable", "abscissas");
}
json histogram_point_real_lower_bounds(const json& instance) {
    return partitioned_min<double>(instance, "pairs_per_variable", "abscissas");
}
json histogram_point_real_upper_bounds(const json& instance) {
    return partitioned_max<double>(instance, "pairs_per_variable", "abscissas");
}

// ============================================================================
// Interval Computed Fields
// ============================================================================

json continuous_interval_inferred_lower_bounds(const json& instance) {
    auto sizes = get_apportionment(instance, "num_intervals", "lower_bounds");
    const auto& lb = instance.at("lower_bounds");
    json result = json::array();
    size_t offset = 0;
    for (int n : sizes) {
        double mn = lb[offset].get<double>();
        for (int k = 1; k < n; ++k)
            mn = std::min(mn, lb[offset + k].get<double>());
        result.push_back(mn);
        offset += n;
    }
    return result;
}

json continuous_interval_inferred_upper_bounds(const json& instance) {
    auto sizes = get_apportionment(instance, "num_intervals", "upper_bounds");
    const auto& ub = instance.at("upper_bounds");
    json result = json::array();
    size_t offset = 0;
    for (int n : sizes) {
        double mx = ub[offset].get<double>();
        for (int k = 1; k < n; ++k)
            mx = std::max(mx, ub[offset + k].get<double>());
        result.push_back(mx);
        offset += n;
    }
    return result;
}

json discrete_interval_inferred_lower_bounds(const json& instance) {
    auto sizes = get_apportionment(instance, "num_intervals", "lower_bounds");
    const auto& lb = instance.at("lower_bounds");
    json result = json::array();
    size_t offset = 0;
    for (int n : sizes) {
        int mn = lb[offset].get<int>();
        for (int k = 1; k < n; ++k)
            mn = std::min(mn, lb[offset + k].get<int>());
        result.push_back(mn);
        offset += n;
    }
    return result;
}

json discrete_interval_inferred_upper_bounds(const json& instance) {
    auto sizes = get_apportionment(instance, "num_intervals", "upper_bounds");
    const auto& ub = instance.at("upper_bounds");
    json result = json::array();
    size_t offset = 0;
    for (int n : sizes) {
        int mx = ub[offset].get<int>();
        for (int k = 1; k < n; ++k)
            mx = std::max(mx, ub[offset + k].get<int>());
        result.push_back(mx);
        offset += n;
    }
    return result;
}

// ============================================================================
// Discrete Uncertain Set Computed Fields
// ============================================================================

json discrete_set_int_lower_bounds(const json& instance) {
    return partitioned_min<int>(instance, "elements_per_variable", "elements");
}
json discrete_set_int_upper_bounds(const json& instance) {
    return partitioned_max<int>(instance, "elements_per_variable", "elements");
}
json discrete_set_str_lower_bounds(const json& instance) {
    return partitioned_min<std::string>(instance, "elements_per_variable", "elements");
}
json discrete_set_str_upper_bounds(const json& instance) {
    return partitioned_max<std::string>(instance, "elements_per_variable", "elements");
}
json discrete_set_real_lower_bounds(const json& instance) {
    return partitioned_min<double>(instance, "elements_per_variable", "elements");
}
json discrete_set_real_upper_bounds(const json& instance) {
    return partitioned_max<double>(instance, "elements_per_variable", "elements");
}

// ============================================================================
// Constant Bounds Computed Fields (design/state types)
// ============================================================================

json continuous_design_lower_bounds(const json& instance) {
    if (cf_has_field(instance, "lower_bounds"))
        return instance.at("lower_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    constexpr double neg_inf = -std::numeric_limits<double>::infinity();
    for (int j = 0; j < count; ++j) result.push_back(neg_inf);
    return result;
}

json continuous_design_upper_bounds(const json& instance) {
    if (cf_has_field(instance, "upper_bounds"))
        return instance.at("upper_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    constexpr double pos_inf = std::numeric_limits<double>::infinity();
    for (int j = 0; j < count; ++j) result.push_back(pos_inf);
    return result;
}

json continuous_state_lower_bounds(const json& instance) {
    if (cf_has_field(instance, "lower_bounds"))
        return instance.at("lower_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    constexpr double neg_inf = -std::numeric_limits<double>::infinity();
    for (int j = 0; j < count; ++j) result.push_back(neg_inf);
    return result;
}

json continuous_state_upper_bounds(const json& instance) {
    if (cf_has_field(instance, "upper_bounds"))
        return instance.at("upper_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    constexpr double pos_inf = std::numeric_limits<double>::infinity();
    for (int j = 0; j < count; ++j) result.push_back(pos_inf);
    return result;
}

json discrete_design_range_lower_bounds(const json& instance) {
    if (cf_has_field(instance, "lower_bounds"))
        return instance.at("lower_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    for (int j = 0; j < count; ++j) result.push_back(std::numeric_limits<int>::min());
    return result;
}

json discrete_design_range_upper_bounds(const json& instance) {
    if (cf_has_field(instance, "upper_bounds"))
        return instance.at("upper_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    for (int j = 0; j < count; ++j) result.push_back(std::numeric_limits<int>::max());
    return result;
}

json discrete_state_range_lower_bounds(const json& instance) {
    if (cf_has_field(instance, "lower_bounds"))
        return instance.at("lower_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    for (int j = 0; j < count; ++j) result.push_back(std::numeric_limits<int>::min());
    return result;
}

json discrete_state_range_upper_bounds(const json& instance) {
    if (cf_has_field(instance, "upper_bounds"))
        return instance.at("upper_bounds");
    int count = instance.at("count").get<int>();
    json result = json::array();
    for (int j = 0; j < count; ++j) result.push_back(std::numeric_limits<int>::max());
    return result;
}

// ============================================================================
// Initial Point / State Computed Fields (design/state types)
// ============================================================================

// Effective bounds come from calling the bounds functions directly rather than
// reading computed_lower/upper_bounds from the instance, so the result does not
// depend on computed-field evaluation order or on what the caller passes in.
using BoundsFn = json (*)(const json&);

static json make_real_initial_point(const json& instance, const std::string& ip_field,
                                    BoundsFn lower_fn, BoundsFn upper_fn) {
    const json lower = lower_fn(instance);
    const json upper = upper_fn(instance);
    int count = instance.at("count").get<int>();
    bool ip_missing = !instance.contains(ip_field) || instance.at(ip_field).is_null();
    json result = json::array();
    if (ip_missing) {
        for (int j = 0; j < count; ++j) {
            double lb = lower[j].get<double>();
            double ub = upper[j].get<double>();
            double val;
            if (std::isfinite(lb) && std::isfinite(ub)) val = (lb + ub) / 2.0;
            else if (std::isfinite(lb)) val = lb;
            else if (std::isfinite(ub)) val = ub;
            else val = 0.0;
            result.push_back(val);
        }
    } else {
        for (int j = 0; j < count; ++j) {
            double val = instance.at(ip_field)[j].get<double>();
            double lb = lower[j].get<double>();
            double ub = upper[j].get<double>();
            if (val < lb) val = lb;
            else if (val > ub) val = ub;
            result.push_back(val);
        }
    }
    return result;
}

static json make_int_initial_point(const json& instance, const std::string& ip_field,
                                   BoundsFn lower_fn, BoundsFn upper_fn) {
    const json lower = lower_fn(instance);
    const json upper = upper_fn(instance);
    int count = instance.at("count").get<int>();
    bool ip_missing = !instance.contains(ip_field) || instance.at(ip_field).is_null();
    const int int_min = std::numeric_limits<int>::min();
    const int int_max = std::numeric_limits<int>::max();
    json result = json::array();
    if (ip_missing) {
        for (int j = 0; j < count; ++j) {
            int lb = lower[j].get<int>();
            int ub = upper[j].get<int>();
            int val;
            if (int_min < lb && ub < int_max) val = lb + (ub - lb) / 2;
            else if (lb > 0) val = lb;
            else if (ub < 0) val = ub;
            else val = 0;
            result.push_back(val);
        }
    } else {
        for (int j = 0; j < count; ++j) {
            int val = instance.at(ip_field)[j].get<int>();
            int lb = lower[j].get<int>();
            int ub = upper[j].get<int>();
            if (val < lb) val = lb;
            else if (val > ub) val = ub;
            result.push_back(val);
        }
    }
    return result;
}

json continuous_design_initial_point(const json& instance) {
    return make_real_initial_point(instance, "initial_point",
                                   continuous_design_lower_bounds,
                                   continuous_design_upper_bounds);
}
json continuous_state_initial_state(const json& instance) {
    return make_real_initial_point(instance, "initial_state",
                                   continuous_state_lower_bounds,
                                   continuous_state_upper_bounds);
}
json discrete_design_range_initial_point(const json& instance) {
    return make_int_initial_point(instance, "initial_point",
                                  discrete_design_range_lower_bounds,
                                  discrete_design_range_upper_bounds);
}
json discrete_state_range_initial_state(const json& instance) {
    return make_int_initial_point(instance, "initial_state",
                                  discrete_state_range_lower_bounds,
                                  discrete_state_range_upper_bounds);
}

// ============================================================================
// Descriptor Computed Fields (all 35 variable types)
// ============================================================================

static json make_descriptors(const json& instance, const std::string& prefix) {
    if (instance.contains("descriptors") && !instance["descriptors"].is_null()
            && instance["descriptors"].is_array() && !instance["descriptors"].empty()) {
        return instance["descriptors"];
    }
    int count = instance.value("count", 0);
    json labels = json::array();
    for (int i = 1; i <= count; ++i)
        labels.push_back(prefix + std::to_string(i));
    return labels;
}

json continuous_design_descriptors(const json& i) { return make_descriptors(i, "cdv_"); }
json discrete_design_range_descriptors(const json& i) { return make_descriptors(i, "ddriv_"); }
json discrete_design_set_integer_descriptors(const json& i) { return make_descriptors(i, "ddsiv_"); }
json discrete_design_set_string_descriptors(const json& i) { return make_descriptors(i, "ddssv_"); }
json discrete_design_set_real_descriptors(const json& i) { return make_descriptors(i, "ddsrv_"); }
// ============================================================================
// Initial Point Computed Fields - Group 2 (Discrete Set Types)
// ============================================================================

// Helper: return middle element index (0-based, next-lower for even n)
static int mid_index(int n) { return (n - 1) / 2; }

// Helper: return middle element of a partitioned flat list
template <typename T>
static json set_initial_from_elements(const json& instance, const char* ip_field,
                                       const char* epv_key = "elements_per_variable",
                                       const char* elem_key = "elements") {
    bool user_set = instance.contains(ip_field) && !instance.at(ip_field).is_null();
    if (user_set) return instance.at(ip_field);
    auto sizes = get_apportionment(instance, epv_key, elem_key);
    const auto& elements = instance.at(elem_key);
    json result = json::array();
    size_t offset = 0;
    for (int n : sizes) {
        result.push_back(elements[offset + mid_index(n)].get<T>());
        offset += n;
    }
    return result;
}

// Helper: get histogram bin density (counts or density ordinates)
static void get_histogram_density(const json& instance,
                                   std::vector<double>& density_vals, bool& is_counts) {
    density_vals.clear();
    is_counts = false;
    if (!instance.contains("density") || instance.at("density").is_null()) return;
    const json& density = instance.at("density");
    if (density.contains("counts") && !density.at("counts").is_null()) {
        density_vals = density.at("counts").get<std::vector<double>>();
        is_counts = true;
    } else if (density.contains("ordinates") && !density.at("ordinates").is_null()) {
        density_vals = density.at("ordinates").get<std::vector<double>>();
    }
}

// Helper: probability-weighted mean of histogram bin
static double histogram_bin_mean(const json& abscissas, size_t offset, int n_pairs,
                                  const std::vector<double>& density_vals, bool is_counts) {
    int n_bins = n_pairs - 1;
    if (n_bins < 1) return abscissas[offset].get<double>();
    double sum_mass = 0.0, sum_weighted = 0.0;
    for (int i = 0; i < n_bins; ++i) {
        double lwr = abscissas[offset + i].get<double>();
        double upr = abscissas[offset + i + 1].get<double>();
        double mass;
        if (density_vals.empty())
            mass = 1.0;
        else if (is_counts)
            mass = density_vals[offset + i];
        else
            mass = density_vals[offset + i] * (upr - lwr);
        sum_mass += mass;
        sum_weighted += mass * (lwr + upr);
    }
    if (sum_mass <= 0.0)
        return (abscissas[offset].get<double>() + abscissas[offset + n_pairs - 1].get<double>()) / 2.0;
    return sum_weighted / (2.0 * sum_mass);
}

// --- Continuous aleatory uncertain ---

json normal_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    if (user_set) return instance.at("initial_point");
    const auto& means = instance.at("means");
    const auto& std_devs = instance.at("std_deviations");
    bool has_lb = cf_has_field(instance, "lower_bounds");
    bool has_ub = cf_has_field(instance, "upper_bounds");
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        double mean = means[j].get<double>(), stdev = std_devs[j].get<double>();
        double val;
        if (!has_lb && !has_ub) {
            val = mean;
        } else if (has_lb && !has_ub) {
            double lb = instance.at("lower_bounds")[j].get<double>();
            val = (mean <= lb) ? lb + 0.5 * stdev : mean;
        } else if (!has_lb && has_ub) {
            double ub = instance.at("upper_bounds")[j].get<double>();
            val = (mean >= ub) ? ub - 0.5 * stdev : mean;
        } else {
            double lb = instance.at("lower_bounds")[j].get<double>();
            double ub = instance.at("upper_bounds")[j].get<double>();
            double nudge = 0.5 * std::min(stdev, ub - lb);
            double lower = lb + nudge, upper = ub - nudge;
            val = mean < lower ? lower : (mean > upper ? upper : mean);
        }
        result.push_back(val);
    }
    return result;
}

json lognormal_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    if (user_set) return instance.at("initial_point");
    bool has_lb = cf_has_field(instance, "lower_bounds");
    bool has_ub = cf_has_field(instance, "upper_bounds");
    constexpr double pos_inf = std::numeric_limits<double>::infinity();
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        double mean, stdev;
        lognormal_get_moments(instance, j, mean, stdev);
        double lb = has_lb ? instance.at("lower_bounds")[j].get<double>() : 0.0;
        double ub = has_ub ? instance.at("upper_bounds")[j].get<double>() : pos_inf;
        double nudge = std::isfinite(ub) ? 0.5 * std::min(stdev, ub - lb) : 0.5 * stdev;
        double lower = lb + nudge;
        double upper = std::isfinite(ub) ? ub - nudge : pos_inf;
        double val = mean < lower ? lower : (std::isfinite(upper) && mean > upper ? upper : mean);
        result.push_back(val);
    }
    return result;
}

json uniform_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    const auto& lower = instance.at("lower_bounds");
    const auto& upper = instance.at("upper_bounds");
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        double lb = lower[j].get<double>(), ub = upper[j].get<double>();
        if (user_set) {
            double v = instance.at("initial_point")[j].get<double>();
            result.push_back(std::max(lb, std::min(ub, v)));
        } else {
            result.push_back((lb + ub) / 2.0);
        }
    }
    return result;
}

json loguniform_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    const auto& lower = instance.at("lower_bounds");
    const auto& upper = instance.at("upper_bounds");
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        double lb = lower[j].get<double>(), ub = upper[j].get<double>();
        if (user_set) {
            double v = instance.at("initial_point")[j].get<double>();
            result.push_back(std::max(lb, std::min(ub, v)));
        } else {
            double val = (lb != ub) ? (ub - lb) / (std::log(ub) - std::log(lb)) : lb;
            result.push_back(val);
        }
    }
    return result;
}

json triangular_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    const auto& lower = instance.at("lower_bounds");
    const auto& upper = instance.at("upper_bounds");
    const auto& modes = instance.at("modes");
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        double lb = lower[j].get<double>(), ub = upper[j].get<double>();
        if (user_set) {
            double v = instance.at("initial_point")[j].get<double>();
            result.push_back(std::max(lb, std::min(ub, v)));
        } else {
            result.push_back((lb + modes[j].get<double>() + ub) / 3.0);
        }
    }
    return result;
}

json exponential_uncertain_initial_point(const json& instance) {
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    if (user_set) return instance.at("initial_point");
    return instance.at("betas");
}

json beta_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    const auto& lower = instance.at("lower_bounds");
    const auto& upper = instance.at("upper_bounds");
    const auto& alphas = instance.at("alphas");
    const auto& betas = instance.at("betas");
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        double lb = lower[j].get<double>(), ub = upper[j].get<double>();
        if (user_set) {
            double v = instance.at("initial_point")[j].get<double>();
            result.push_back(std::max(lb, std::min(ub, v)));
        } else {
            double a = alphas[j].get<double>(), b = betas[j].get<double>();
            result.push_back(lb + (ub - lb) * a / (a + b));
        }
    }
    return result;
}

json gamma_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    if (user_set) return instance.at("initial_point");
    const auto& alphas = instance.at("alphas");
    const auto& betas = instance.at("betas");
    json result = json::array();
    for (int j = 0; j < count; ++j)
        result.push_back(alphas[j].get<double>() * betas[j].get<double>());
    return result;
}

json gumbel_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    if (user_set) return instance.at("initial_point");
    const auto& alphas = instance.at("alphas");
    const auto& betas = instance.at("betas");
    constexpr double euler = 0.5772156649015329;
    json result = json::array();
    for (int j = 0; j < count; ++j)
        result.push_back(betas[j].get<double>() + euler / alphas[j].get<double>());
    return result;
}

json frechet_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    if (user_set) return instance.at("initial_point");
    const auto& alphas = instance.at("alphas");
    const auto& betas = instance.at("betas");
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        double alpha = alphas[j].get<double>(), beta = betas[j].get<double>();
        result.push_back(alpha > 1.0 ? beta * std::tgamma(1.0 - 1.0 / alpha) : beta);
    }
    return result;
}

json weibull_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    if (user_set) return instance.at("initial_point");
    const auto& alphas = instance.at("alphas");
    const auto& betas = instance.at("betas");
    json result = json::array();
    for (int j = 0; j < count; ++j)
        result.push_back(betas[j].get<double>() * std::tgamma(1.0 + 1.0 / alphas[j].get<double>()));
    return result;
}

// --- Discrete aleatory uncertain ---

json poisson_uncertain_initial_point(const json& instance) {
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    if (user_set) return instance.at("initial_point");
    const auto& lambdas = instance.at("lambdas");
    json result = json::array();
    for (const auto& lam : lambdas)
        result.push_back(static_cast<int>(lam.get<double>()));
    return result;
}

json binomial_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    const auto& num_trials = instance.at("num_trials");
    const auto& probs = instance.at("probability_per_trial");
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        int n = num_trials[j].get<int>();
        if (user_set) {
            int v = instance.at("initial_point")[j].get<int>();
            result.push_back(std::max(0, std::min(n, v)));
        } else {
            result.push_back(static_cast<int>(n * probs[j].get<double>()));
        }
    }
    return result;
}

json negative_binomial_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    const auto& num_trials = instance.at("num_trials");
    const auto& probs = instance.at("probability_per_trial");
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        int r = num_trials[j].get<int>();
        double p = probs[j].get<double>();
        if (user_set) {
            int v = instance.at("initial_point")[j].get<int>();
            result.push_back(std::max(r, v));
        } else {
            result.push_back(static_cast<int>(r * (1.0 - p) / p));
        }
    }
    return result;
}

json geometric_uncertain_initial_point(const json& instance) {
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    if (user_set) return instance.at("initial_point");
    const auto& probs = instance.at("probability_per_trial");
    json result = json::array();
    for (const auto& p_elem : probs) {
        double p = p_elem.get<double>();
        result.push_back(static_cast<int>((1.0 - p) / p));
    }
    return result;
}

json hypergeometric_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    const auto& num_drawn = instance.at("num_drawn");
    const auto& selected_pop = instance.at("selected_population");
    const auto& total_pop = instance.at("total_population");
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        int drawn = num_drawn[j].get<int>();
        int selected = selected_pop[j].get<int>();
        int total = total_pop[j].get<int>();
        int ub = std::min(drawn, selected);
        if (user_set) {
            int v = instance.at("initial_point")[j].get<int>();
            result.push_back(std::max(0, std::min(ub, v)));
        } else {
            result.push_back(static_cast<int>(static_cast<double>(drawn) * selected / total));
        }
    }
    return result;
}

// --- Histogram uncertain ---

json histogram_bin_uncertain_initial_point(const json& instance) {
    auto sizes = get_apportionment(instance, "pairs_per_variable", "abscissas");
    const auto& abscissas = instance.at("abscissas");
    std::vector<double> density_vals;
    bool is_counts;
    get_histogram_density(instance, density_vals, is_counts);
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    json result = json::array();
    size_t offset = 0;
    for (int j = 0; j < static_cast<int>(sizes.size()); ++j) {
        int n_pairs = sizes[j];
        double lb = abscissas[offset].get<double>();
        double ub = abscissas[offset + n_pairs - 1].get<double>();
        if (user_set) {
            double v = instance.at("initial_point")[j].get<double>();
            result.push_back(std::max(lb, std::min(ub, v)));
        } else {
            if (!density_vals.empty() && n_pairs >= 2)
                result.push_back(histogram_bin_mean(abscissas, offset, n_pairs, density_vals, is_counts));
            else
                result.push_back((lb + ub) / 2.0);
        }
        offset += n_pairs;
    }
    return result;
}

// Helper: histogram point initial for numeric types (int or real)
// Returns the abscissa closest to the weighted mean (or the middle element if equal counts)
template <typename T>
static json histogram_point_initial(const json& instance, const char* ip_field) {
    auto sizes = get_apportionment(instance, "pairs_per_variable", "abscissas");
    const auto& abscissas = instance.at("abscissas");
    const auto& counts = instance.at("counts");
    bool user_set = instance.contains(ip_field) && !instance.at(ip_field).is_null();
    if (user_set) return instance.at(ip_field);
    json result = json::array();
    size_t offset = 0;
    for (int n_p : sizes) {
        if (n_p == 1) {
            result.push_back(abscissas[offset].get<T>());
        } else {
            double total = 0.0, weighted = 0.0;
            for (int k = 0; k < n_p; ++k) {
                double c = counts[offset + k].get<double>();
                total += c;
                weighted += abscissas[offset + k].get<double>() * c;
            }
            double mean_val = total > 0.0 ? weighted / total : abscissas[offset].get<double>();
            // Find abscissa closest to mean
            T best = abscissas[offset].get<T>();
            double best_dist = std::abs(abscissas[offset].get<double>() - mean_val);
            for (int k = 1; k < n_p; ++k) {
                double dist = std::abs(abscissas[offset + k].get<double>() - mean_val);
                if (dist < best_dist) {
                    best_dist = dist;
                    best = abscissas[offset + k].get<T>();
                }
            }
            result.push_back(best);
        }
        offset += n_p;
    }
    return result;
}

json histogram_point_int_uncertain_initial_point(const json& i) {
    return histogram_point_initial<int>(i, "initial_point");
}
json histogram_point_real_uncertain_initial_point(const json& i) {
    return histogram_point_initial<double>(i, "initial_point");
}
json histogram_point_str_uncertain_initial_point(const json& instance) {
    // String type: use middle element by weighted mean index
    auto sizes = get_apportionment(instance, "pairs_per_variable", "abscissas");
    const auto& abscissas = instance.at("abscissas");
    const auto& counts = instance.at("counts");
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    if (user_set) return instance.at("initial_point");
    json result = json::array();
    size_t offset = 0;
    for (int n_p : sizes) {
        if (n_p == 1) {
            result.push_back(abscissas[offset].get<std::string>());
        } else {
            double total = 0.0, weighted_idx = 0.0;
            for (int k = 0; k < n_p; ++k) {
                double c = counts[offset + k].get<double>();
                total += c;
                weighted_idx += k * c;
            }
            int idx = total > 0.0 ? static_cast<int>(std::round(weighted_idx / total)) : 0;
            idx = std::min(idx, n_p - 1);
            result.push_back(abscissas[offset + idx].get<std::string>());
        }
        offset += n_p;
    }
    return result;
}

// --- Interval uncertain ---

json continuous_interval_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    // Call the inferred-bounds functions directly rather than reading their
    // results from the instance (see make_real_initial_point).
    const json glb = continuous_interval_inferred_lower_bounds(instance);
    const json gub = continuous_interval_inferred_upper_bounds(instance);
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        double lb = glb[j].get<double>(), ub = gub[j].get<double>();
        if (user_set) {
            double v = instance.at("initial_point")[j].get<double>();
            result.push_back(std::max(lb, std::min(ub, v)));
        } else {
            result.push_back((lb + ub) / 2.0);
        }
    }
    return result;
}

json discrete_interval_uncertain_initial_point(const json& instance) {
    int count = instance.at("count").get<int>();
    bool user_set = instance.contains("initial_point") && !instance.at("initial_point").is_null();
    const json glb = discrete_interval_inferred_lower_bounds(instance);
    const json gub = discrete_interval_inferred_upper_bounds(instance);
    json result = json::array();
    for (int j = 0; j < count; ++j) {
        int lb = glb[j].get<int>(), ub = gub[j].get<int>();
        if (user_set) {
            int v = instance.at("initial_point")[j].get<int>();
            result.push_back(std::max(lb, std::min(ub, v)));
        } else {
            result.push_back((lb + ub) / 2);
        }
    }
    return result;
}

// --- Discrete uncertain set ---

json discrete_uncertain_set_int_initial_point(const json& i) {
    return set_initial_from_elements<int>(i, "initial_point");
}
json discrete_uncertain_set_str_initial_point(const json& i) {
    return set_initial_from_elements<std::string>(i, "initial_point");
}
json discrete_uncertain_set_real_initial_point(const json& i) {
    return set_initial_from_elements<double>(i, "initial_point");
}

// --- Discrete design/state set ---

json discrete_design_set_int_initial_point(const json& i) {
    return set_initial_from_elements<int>(i, "initial_point");
}
json discrete_design_set_str_initial_point(const json& i) {
    return set_initial_from_elements<std::string>(i, "initial_point");
}
json discrete_design_set_real_initial_point(const json& i) {
    return set_initial_from_elements<double>(i, "initial_point");
}
json discrete_state_set_int_initial_state(const json& i) {
    return set_initial_from_elements<int>(i, "initial_state");
}
json discrete_state_set_str_initial_state(const json& i) {
    return set_initial_from_elements<std::string>(i, "initial_state");
}
json discrete_state_set_real_initial_state(const json& i) {
    return set_initial_from_elements<double>(i, "initial_state");
}

// --- Descriptor functions (unchanged) ---

json normal_uncertain_descriptors(const json& i) { return make_descriptors(i, "nuv_"); }
json lognormal_uncertain_descriptors(const json& i) { return make_descriptors(i, "lnuv_"); }
json uniform_uncertain_descriptors(const json& i) { return make_descriptors(i, "uuv_"); }
json loguniform_uncertain_descriptors(const json& i) { return make_descriptors(i, "luuv_"); }
json triangular_uncertain_descriptors(const json& i) { return make_descriptors(i, "tuv_"); }
json exponential_uncertain_descriptors(const json& i) { return make_descriptors(i, "euv_"); }
json beta_uncertain_descriptors(const json& i) { return make_descriptors(i, "beuv_"); }
json gamma_uncertain_descriptors(const json& i) { return make_descriptors(i, "gauv_"); }
json gumbel_uncertain_descriptors(const json& i) { return make_descriptors(i, "guuv_"); }
json frechet_uncertain_descriptors(const json& i) { return make_descriptors(i, "fuv_"); }
json weibull_uncertain_descriptors(const json& i) { return make_descriptors(i, "wuv_"); }
json histogram_bin_uncertain_descriptors(const json& i) { return make_descriptors(i, "hbuv_"); }
json poisson_uncertain_descriptors(const json& i) { return make_descriptors(i, "puv_"); }
json binomial_uncertain_descriptors(const json& i) { return make_descriptors(i, "biuv_"); }
json negative_binomial_uncertain_descriptors(const json& i) { return make_descriptors(i, "nbuv_"); }
json geometric_uncertain_descriptors(const json& i) { return make_descriptors(i, "geuv_"); }
json hypergeometric_uncertain_descriptors(const json& i) { return make_descriptors(i, "hguv_"); }
json histogram_point_integer_descriptors(const json& i) { return make_descriptors(i, "hpiuv_"); }
json histogram_point_string_descriptors(const json& i) { return make_descriptors(i, "hpsuv_"); }
json histogram_point_real_descriptors(const json& i) { return make_descriptors(i, "hpruv_"); }
json continuous_interval_uncertain_descriptors(const json& i) { return make_descriptors(i, "ciuv_"); }
json discrete_interval_uncertain_descriptors(const json& i) { return make_descriptors(i, "diuv_"); }
json discrete_uncertain_set_integer_descriptors(const json& i) { return make_descriptors(i, "dusiv_"); }
json discrete_uncertain_set_string_descriptors(const json& i) { return make_descriptors(i, "dussv_"); }
json discrete_uncertain_set_real_descriptors(const json& i) { return make_descriptors(i, "dusrv_"); }
json continuous_state_descriptors(const json& i) { return make_descriptors(i, "csv_"); }
json discrete_state_range_descriptors(const json& i) { return make_descriptors(i, "dsriv_"); }
json discrete_state_set_integer_descriptors(const json& i) { return make_descriptors(i, "dssiv_"); }
json discrete_state_set_string_descriptors(const json& i) { return make_descriptors(i, "dsssv_"); }
json discrete_state_set_real_descriptors(const json& i) { return make_descriptors(i, "dssrv_"); }

// ============================================================================
// Response Computed Fields
// ============================================================================

/// Build numbered label strings: prefix + (start+1), prefix + (start+2), ...
static std::vector<std::string> cf_build_labels(const std::string& prefix,
                                                 size_t start, size_t count) {
    std::vector<std::string> labels;
    labels.reserve(count);
    for (size_t i = 0; i < count; ++i)
        labels.push_back(prefix + std::to_string(start + i + 1));
    return labels;
}

json responses_descriptors(const json& instance) {
    // If user provided descriptors, return them unchanged.
    if (instance.contains("descriptors") && !instance.at("descriptors").is_null()) {
        const auto& d = instance.at("descriptors");
        if (d.is_array() && !d.empty())
            return d;
    }

    // Navigate response_type union to generate labels.
    if (!instance.contains("response_type") || instance.at("response_type").is_null())
        return json::array();
    const json& rt = instance.at("response_type");

    json labels = json::array();

    // CalibrationTerms: response_type.calibration_terms
    if (rt.contains("calibration_terms") && !rt.at("calibration_terms").is_null()) {
        const json& ct = rt.at("calibration_terms");
        size_t num_cal = (ct.contains("count") && !ct.at("count").is_null())
                         ? ct.at("count").get<size_t>() : 0;
        size_t num_ineq = 0, num_eq = 0;
        if (ct.contains("nonlinear_inequality_constraints") &&
            !ct.at("nonlinear_inequality_constraints").is_null()) {
            const json& ic = ct.at("nonlinear_inequality_constraints");
            if (ic.contains("count") && !ic.at("count").is_null())
                num_ineq = ic.at("count").get<size_t>();
        }
        if (ct.contains("nonlinear_equality_constraints") &&
            !ct.at("nonlinear_equality_constraints").is_null()) {
            const json& ec = ct.at("nonlinear_equality_constraints");
            if (ec.contains("count") && !ec.at("count").is_null())
                num_eq = ec.at("count").get<size_t>();
        }
        for (auto& s : cf_build_labels("least_sq_term_", 0, num_cal))  labels.push_back(s);
        for (auto& s : cf_build_labels("nln_ineq_con_",  0, num_ineq)) labels.push_back(s);
        for (auto& s : cf_build_labels("nln_eq_con_",    0, num_eq))   labels.push_back(s);
        return labels;
    }

    // ObjectiveFunctions: response_type.objective_functions
    if (rt.contains("objective_functions") && !rt.at("objective_functions").is_null()) {
        const json& of = rt.at("objective_functions");
        size_t num_obj = (of.contains("count") && !of.at("count").is_null())
                         ? of.at("count").get<size_t>() : 0;
        size_t num_ineq = 0, num_eq = 0;
        if (of.contains("nonlinear_inequality_constraints") &&
            !of.at("nonlinear_inequality_constraints").is_null()) {
            const json& ic = of.at("nonlinear_inequality_constraints");
            if (ic.contains("count") && !ic.at("count").is_null())
                num_ineq = ic.at("count").get<size_t>();
        }
        if (of.contains("nonlinear_equality_constraints") &&
            !of.at("nonlinear_equality_constraints").is_null()) {
            const json& ec = of.at("nonlinear_equality_constraints");
            if (ec.contains("count") && !ec.at("count").is_null())
                num_eq = ec.at("count").get<size_t>();
        }
        for (auto& s : cf_build_labels("obj_fn_",       0, num_obj))  labels.push_back(s);
        for (auto& s : cf_build_labels("nln_ineq_con_", 0, num_ineq)) labels.push_back(s);
        for (auto& s : cf_build_labels("nln_eq_con_",   0, num_eq))   labels.push_back(s);
        return labels;
    }

    // ResponseFunctions: response_type.response_functions
    if (rt.contains("response_functions") && !rt.at("response_functions").is_null()) {
        const json& rf = rt.at("response_functions");
        size_t num_resp = (rf.contains("count") && !rf.at("count").is_null())
                          ? rf.at("count").get<size_t>() : 0;
        for (auto& s : cf_build_labels("response_fn_", 0, num_resp)) labels.push_back(s);
        return labels;
    }

    return json::array();
}

json nln_inequality_lower_bounds(const json& instance) {
    if (cf_has_field(instance, "lower_bounds"))
        return instance.at("lower_bounds");
    size_t count = 0;
    if (instance.contains("count") && !instance.at("count").is_null())
        count = static_cast<size_t>(instance.at("count").get<int>());
    constexpr double neg_inf = -std::numeric_limits<double>::infinity();
    json result = json::array();
    for (size_t i = 0; i < count; ++i)
        result.push_back(neg_inf);
    return result;
}

json nln_inequality_upper_bounds(const json& instance) {
    if (cf_has_field(instance, "upper_bounds"))
        return instance.at("upper_bounds");
    size_t count = 0;
    if (instance.contains("count") && !instance.at("count").is_null())
        count = static_cast<size_t>(instance.at("count").get<int>());
    json result = json::array();
    for (size_t i = 0; i < count; ++i)
        result.push_back(0.0);
    return result;
}

json nln_equality_targets(const json& instance) {
    if (cf_has_field(instance, "targets"))
        return instance.at("targets");
    size_t count = 0;
    if (instance.contains("count") && !instance.at("count").is_null())
        count = static_cast<size_t>(instance.at("count").get<int>());
    json result = json::array();
    for (size_t i = 0; i < count; ++i)
        result.push_back(0.0);
    return result;
}

}  // namespace dakota::computed_fields
