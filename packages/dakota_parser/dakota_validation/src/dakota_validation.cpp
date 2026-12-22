// dakota_validation.cpp
// Implementation of core validation functions and registry

#define _USE_MATH_DEFINES // required for MSVS
#include <dakota/validation.hpp>
#include <dakota/variable_validators.hpp>
#include <dakota/computed_fields.hpp>
#include <math.h>
#include <cctype>
#include <string>
#include <unordered_set>
#include <regex>
#include <limits>

namespace dakota::validation {

// ============================================================================
// ValidationError Implementation
// ============================================================================
// Out-of-line to anchor typeinfo in this translation unit, ensuring
// exception catching works across shared library boundaries.

ValidationError::ValidationError(const std::string& msg) 
    : std::runtime_error(msg) {}

ValidationError::~ValidationError() = default;

// ============================================================================
// Forward declarations
// ============================================================================

json compare_length(const json&, const std::vector<std::string>&, const json&, const std::string&);
json compare_list_lengths(const json&, const std::vector<std::string>&, const json&, const std::string&);
json compare_length_one(const json&, const std::vector<std::string>&, const json&, const std::string&);

// ============================================================================
// ValidatorRegistry Implementation
// ============================================================================

ValidatorRegistry::ValidatorRegistry() {
    // Register built-in validators
    register_validator("compare_len", compare_length);
    register_validator("compare_list_len", compare_list_lengths);
    register_validator("compare_len1", compare_length_one);

    // List element validators
    register_validator("check_nonnegative_list", check_nonnegative_list);
    register_validator("check_positive_list", check_positive_list);
    register_validator("check_probability_list", check_probability_list);
    register_validator("check_real_lower_bound", check_real_lower_bound);
    register_validator("check_real_upper_bound", check_real_upper_bound);
    register_validator("check_int_lower_bound", check_int_lower_bound);
    
    // Cross-field validators
    register_validator("check_sum_equals_length", check_sum_equals_length);
    register_validator("trust_region_validate", trust_region_validate);
    register_validator("check_interface_block", check_interface_block);
    register_validator("check_analysis_drivers", check_analysis_drivers);
    
    // Response block validators
    register_validator("check_fd_gradient_step_size", check_fd_gradient_step_size);
    register_validator("check_mixed_gradients", check_mixed_gradients);
    register_validator("check_mixed_hessians", check_mixed_hessians);
    register_validator("check_response_descriptors_length", check_response_descriptors_length);
    register_validator("check_descriptors_valid", check_descriptors_valid);
    register_validator("check_permitted_values", check_permitted_values);
    register_validator("check_scales_required", check_scales_required);
    register_validator("check_constraint_bounds_ordering", check_constraint_bounds_ordering);
    
    // Variable validators
    register_validator("check_variable_descriptors_length", check_variable_descriptors_length);    register_validator("check_variable_bounds_ordering", check_variable_bounds_ordering);
    register_validator("check_lognormal_uncertain_bounds_ordering", check_lognormal_uncertain_bounds_ordering);
    register_validator("check_linear_inequality_bounds_ordering", check_linear_inequality_bounds_ordering);
    register_validator("check_all_variable_descriptors_unique", check_all_variable_descriptors_unique);
    register_validator("check_adjacency_matrix", check_adjacency_matrix);
    register_validator("check_set_elements_ordering", check_set_elements_ordering);
    register_validator("default_set_probabilities", default_set_probabilities);
    register_validator("uncertain_correlation_matrix_size", uncertain_correlation_matrix_size);

    // Initial-point bounds check (generic, parameterized via literals)
    register_validator("check_initial_point_in_bounds", check_initial_point_in_bounds);

    // Continuous aleatory uncertain
    // Discrete aleatory uncertain
    // Epistemic uncertain - interval types
    // Histogram uncertain
    // Discrete set types (design, state, uncertain) - all use default_initial_from_set
}

ValidatorRegistry& ValidatorRegistry::instance() {
    static ValidatorRegistry registry;
    return registry;
}

void ValidatorRegistry::register_validator(const std::string& name, ValidatorFn fn) {
    validators_[name] = std::move(fn);
}

bool ValidatorRegistry::has_validator(const std::string& name) const {
    return validators_.find(name) != validators_.end();
}

ValidatorFn ValidatorRegistry::get_validator(const std::string& name) const {
    auto it = validators_.find(name);
    if (it == validators_.end()) {
        throw std::runtime_error("Unknown validator: " + name);
    }
    return it->second;
}

json ValidatorRegistry::validate(
    const json& instance,
    const std::string& rule_name,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) const {
    auto validator = get_validator(rule_name);
    return validator(instance, fields, literals, context);
}

json ValidatorRegistry::validate_all(json instance, const json& validations) const {
    for (const auto& rule_spec : validations) {
        std::string rule_name = rule_spec.at("validationRuleName").get<std::string>();
        auto fields = rule_spec.at("validationFields").get<std::vector<std::string>>();
        const auto& literals = rule_spec.at("validationLiterals");
        std::string context = rule_spec.at("validationContext").get<std::string>();
        
        json mutations = validate(instance, rule_name, fields, literals, context);
        instance.merge_patch(mutations);
    }
    return instance;
}

// ============================================================================
// Helper Functions
// ============================================================================

namespace {
    /// Split a dotted path into components
    std::vector<std::string> split_path(const std::string& path) {
        std::vector<std::string> components;
        std::string::size_type start = 0;
        std::string::size_type end;
        
        while ((end = path.find('.', start)) != std::string::npos) {
            if (end > start) {
                components.push_back(path.substr(start, end - start));
            }
            start = end + 1;
        }
        if (start < path.size()) {
            components.push_back(path.substr(start));
        }
        return components;
    }
    
    /// Resolve a dotted path in a JSON object.
    /// Returns nullptr if path doesn't exist or any component is null.
    const json* resolve_path(const json& instance, const std::string& path) {
        auto components = split_path(path);
        const json* current = &instance;
        
        for (const auto& component : components) {
            if (!current->is_object() || !current->contains(component)) {
                return nullptr;
            }
            current = &(current->at(component));
            if (current->is_null()) {
                return nullptr;
            }
        }
        return current;
    }
    
    /// Check if a path exists and is not null
    bool path_exists(const json& instance, const std::string& path) {
        return resolve_path(instance, path) != nullptr;
    }
    
    /// Check if field is missing or null
    bool field_missing_or_null(const json& instance, const std::string& field) {
        if (!instance.contains(field)) return true;
        return instance.at(field).is_null();
    }
    
    /// Check if a string looks like a floating-point number.
    /// Used to validate that descriptors aren't numeric (which would be ambiguous in Dakota input).
    /// This matches Dakota's isfloat() behavior.
    bool looks_like_number(const std::string& s) {
        if (s.empty()) return false;
        
        // Regex to detect if a string looks like a number
        // Matches: optional sign, digits with optional decimal, optional exponent (e/E/d/D), or nan/inf
        // This matches Dakota's isfloat() regex pattern
        static const std::regex float_regex(
            R"([+-]?[0-9]*\.?[0-9]+\.?[0-9]*[eEdD]?[+-]?[0-9]*|[Nn][Aa][Nn]|[+-]?[Ii][Nn][Ff](?:[Ii][Nn][Ii][Tt][Yy])?)",
            std::regex::ECMAScript
        );
        
        return std::regex_match(s, float_regex);
    }
}

// ============================================================================
// Existing Validator Implementations
// ============================================================================

json compare_length(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // fields[0] = list_field (may be dotted path), fields[1] = target_field (may be dotted path)
    const std::string& list_field = fields[0];
    const std::string& target_field = fields[1];
    
    // Resolve list field path
    const json* list_ptr = resolve_path(instance, list_field);
    
    // Skip validation if list field is null/missing
    if (list_ptr == nullptr) {
        return json::object();
    }
    
    const json& list_value = *list_ptr;
    
    if (!list_value.is_array()) {
        throw ValidationError("field '" + list_field + "' is not an array");
    }
    
    // Resolve target field path
    const json* target_ptr = resolve_path(instance, target_field);
    if (target_ptr == nullptr) {
        throw ValidationError("target field '" + target_field + "' not found");
    }
    
    int required_length = target_ptr->get<int>();
    auto actual_length = static_cast<int>(list_value.size());
    
    if (actual_length != required_length) {
        throw ValidationError("(" + std::to_string(actual_length) + " != " + 
                              std::to_string(required_length) + ")");
    }
    
    return json::object();  // No mutations
}

json compare_list_lengths(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // fields[0] = list_a (may be dotted path), fields[1] = list_b (may be dotted path)
    const std::string& field_a = fields[0];
    const std::string& field_b = fields[1];
    
    const json* ptr_a = resolve_path(instance, field_a);
    if (ptr_a == nullptr) {
        return json::object();
    }
    
    const json* ptr_b = resolve_path(instance, field_b);
    if (ptr_b == nullptr) {
        return json::object();
    }
    
    if (!ptr_a->is_array()) {
        throw ValidationError("field '" + field_a + "' is not an array");
    }
    if (!ptr_b->is_array()) {
        throw ValidationError("field '" + field_b + "' is not an array");
    }
    
    auto len_a = static_cast<int>(ptr_a->size());
    auto len_b = static_cast<int>(ptr_b->size());
    
    if (len_a != len_b) {
        throw ValidationError(
            "length of " + field_a + " (" + std::to_string(len_a) +
            ") does not equal length of " + field_b +
            " (" + std::to_string(len_b) + ")"
        );
    }
    
    return json::object();
}

json compare_length_one(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // fields[0] = list_field (may be dotted path), fields[1] = target_field (may be dotted path)
    const std::string& list_field = fields[0];
    const std::string& target_field = fields[1];
    
    // Resolve list field path
    const json* list_ptr = resolve_path(instance, list_field);
    
    // Skip validation if list field is null/missing
    if (list_ptr == nullptr) {
        return json::object();
    }
    
    const json& list_value = *list_ptr;
    
    if (!list_value.is_array()) {
        throw ValidationError("field '" + list_field + "' is not an array");
    }
    
    // Resolve target field path
    const json* target_ptr = resolve_path(instance, target_field);
    if (target_ptr == nullptr) {
        throw ValidationError("target field '" + target_field + "' not found");
    }
    
    int required_length = target_ptr->get<int>();
    auto actual_length = static_cast<int>(list_value.size());

    // Check only: a single value applies to all entries and is left as written
    // (Dakota's consumers broadcast length-1 lists).  Expanding it here would
    // store a value that depends on the target count, which goes stale when
    // the count is edited.
    if (actual_length == 1) {
        return json::object();
    }

    if (actual_length != required_length) {
        throw ValidationError("(" + std::to_string(actual_length) + " != " +
                              std::to_string(required_length) + ")");
    }

    return json::object();
}

// ============================================================================
// List Element Validators
// ============================================================================

json check_nonnegative_list(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    const std::string& list_field = fields[0];
    
    const json* list_ptr = resolve_path(instance, list_field);
    if (list_ptr == nullptr) {
        return json::object();
    }
    
    const json& list_value = *list_ptr;
    if (!list_value.is_array()) {
        throw ValidationError("field '" + list_field + "' is not an array");
    }
    
    for (size_t i = 0; i < list_value.size(); ++i) {
        const auto& elem = list_value[i];
        bool is_negative = false;
        
        if (elem.is_number_integer()) {
            is_negative = elem.get<int64_t>() < 0;
        } else if (elem.is_number_float()) {
            is_negative = elem.get<double>() < 0.0;
        }
        
        if (is_negative) {
            throw ValidationError("element " + std::to_string(i) + " is negative");
        }
    }
    
    return json::object();
}

json check_positive_list(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    const std::string& list_field = fields[0];
    
    const json* list_ptr = resolve_path(instance, list_field);
    if (list_ptr == nullptr) {
        return json::object();
    }
    
    const json& list_value = *list_ptr;
    if (!list_value.is_array()) {
        throw ValidationError("field '" + list_field + "' is not an array");
    }
    
    for (size_t i = 0; i < list_value.size(); ++i) {
        const auto& elem = list_value[i];
        bool is_not_positive = false;
        
        if (elem.is_number_integer()) {
            is_not_positive = elem.get<int64_t>() <= 0;
        } else if (elem.is_number_float()) {
            is_not_positive = elem.get<double>() <= 0.0;
        }
        
        if (is_not_positive) {
            throw ValidationError("element " + std::to_string(i) + " is not positive");
        }
    }
    
    return json::object();
}

json check_probability_list(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    const std::string& list_field = fields[0];
    
    const json* list_ptr = resolve_path(instance, list_field);
    if (list_ptr == nullptr) {
        return json::object();
    }
    
    const json& list_value = *list_ptr;
    if (!list_value.is_array()) {
        throw ValidationError("field '" + list_field + "' is not an array");
    }
    
    for (size_t i = 0; i < list_value.size(); ++i) {
        double val = list_value[i].get<double>();
        
        if (val < 0.0 || val > 1.0) {
            throw ValidationError("element " + std::to_string(i) + " (" + 
                                  std::to_string(val) + ") is not in [0, 1]");
        }
    }
    
    return json::object();
}

json check_real_lower_bound(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    const std::string& list_field = fields[0];
    double lower_bound = literals[0].get<double>();
    bool inclusive = (literals.size() > 1) ? literals[1].get<bool>() : false;
    
    const json* list_ptr = resolve_path(instance, list_field);
    if (list_ptr == nullptr) {
        return json::object();
    }
    
    const json& list_value = *list_ptr;
    if (!list_value.is_array()) {
        throw ValidationError("field '" + list_field + "' is not an array");
    }
    
    for (size_t i = 0; i < list_value.size(); ++i) {
        double val = list_value[i].get<double>();
        
        bool violation = inclusive ? (val < lower_bound) : (val <= lower_bound);
        if (violation) {
            std::string op = inclusive ? ">=" : ">";
            throw ValidationError("element " + std::to_string(i) + " (" + 
                                  std::to_string(val) + ") is not " + op + " " + 
                                  std::to_string(lower_bound));
        }
    }
    
    return json::object();
}

json check_real_upper_bound(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    const std::string& list_field = fields[0];
    double upper_bound = literals[0].get<double>();
    bool inclusive = (literals.size() > 1) ? literals[1].get<bool>() : false;
    
    const json* list_ptr = resolve_path(instance, list_field);
    if (list_ptr == nullptr) {
        return json::object();
    }
    
    const json& list_value = *list_ptr;
    if (!list_value.is_array()) {
        throw ValidationError("field '" + list_field + "' is not an array");
    }
    
    for (size_t i = 0; i < list_value.size(); ++i) {
        double val = list_value[i].get<double>();
        
        bool violation = inclusive ? (val > upper_bound) : (val >= upper_bound);
        if (violation) {
            std::string op = inclusive ? "<=" : "<";
            throw ValidationError("element " + std::to_string(i) + " (" + 
                                  std::to_string(val) + ") is not " + op + " " + 
                                  std::to_string(upper_bound));
        }
    }
    
    return json::object();
}

json check_int_lower_bound(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    const std::string& list_field = fields[0];
    int64_t lower_bound = literals[0].get<int64_t>();
    
    const json* list_ptr = resolve_path(instance, list_field);
    if (list_ptr == nullptr) {
        return json::object();
    }
    
    const json& list_value = *list_ptr;
    if (!list_value.is_array()) {
        throw ValidationError("field '" + list_field + "' is not an array");
    }
    
    for (size_t i = 0; i < list_value.size(); ++i) {
        int64_t val = list_value[i].get<int64_t>();
        
        if (val <= lower_bound) {
            throw ValidationError("element " + std::to_string(i) + " (" + 
                                  std::to_string(val) + ") is not > " + 
                                  std::to_string(lower_bound));
        }
    }
    
    return json::object();
}

// ============================================================================
// Cross-Field Validators
// ============================================================================

json check_sum_equals_length(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // fields[0] = num_list_field (list of integers to sum)
    // fields[1] = levels_list_field (list whose length should equal the sum)
    const std::string& num_list_field = fields[0];
    const std::string& levels_list_field = fields[1];
    
    const json* num_ptr = resolve_path(instance, num_list_field);
    const json* levels_ptr = resolve_path(instance, levels_list_field);
    
    // Skip if either field is missing
    if (num_ptr == nullptr || levels_ptr == nullptr) {
        return json::object();
    }
    
    const json& num_list = *num_ptr;
    const json& levels_list = *levels_ptr;
    
    if (!num_list.is_array()) {
        throw ValidationError("field '" + num_list_field + "' is not an array");
    }
    if (!levels_list.is_array()) {
        throw ValidationError("field '" + levels_list_field + "' is not an array");
    }
    
    // Sum the num_list.  When num_list has exactly 1 element and the instance
    // carries a "count" field, broadcast: treat the single entry as applying to
    // all `count` variables (compare_len1 no longer expands the array itself).
    int64_t sum = 0;
    if (num_list.size() == 1 &&
        instance.contains("count") && instance["count"].is_number_integer()) {
        int64_t count = instance["count"].get<int64_t>();
        sum = count * num_list[0].get<int64_t>();
    } else {
        for (const auto& elem : num_list) {
            sum += elem.get<int64_t>();
        }
    }

    auto levels_length = static_cast<int64_t>(levels_list.size());

    if (sum != levels_length) {
        throw ValidationError("sum of " + num_list_field + " (" + std::to_string(sum) +
                              ") does not equal length of " + levels_list_field +
                              " (" + std::to_string(levels_length) + ")");
    }

    return json::object();
}

json trust_region_validate(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // fields[0] = initial_size_field (list)
    // fields[1] = minimum_size_field (scalar)
    // fields[2] = contract_threshold_field (scalar)
    // fields[3] = expand_threshold_field (scalar)
    // fields[4] = contraction_factor_field (scalar)
    // fields[5] = expansion_factor_field (scalar)
    
    const std::string& initial_size_field = fields[0];
    const std::string& minimum_size_field = fields[1];
    const std::string& contract_threshold_field = fields[2];
    const std::string& expand_threshold_field = fields[3];
    const std::string& contraction_factor_field = fields[4];
    const std::string& expansion_factor_field = fields[5];
    
    // Get minimum_size (scalar, schema default 1e-06 when absent)
    double minimum_size = 1e-06;
    if (instance.contains(minimum_size_field) && !instance.at(minimum_size_field).is_null()) {
        minimum_size = instance.at(minimum_size_field).get<double>();
        
        // Check minimum_size in [0, 1]
        if (minimum_size < 0.0 || minimum_size > 1.0) {
            throw ValidationError(minimum_size_field + " (" + std::to_string(minimum_size) + 
                                  ") must be in [0, 1]");
        }
    }
    
    // Validate initial_size list
    if (instance.contains(initial_size_field) && !instance.at(initial_size_field).is_null()) {
        const auto& initial_sizes = instance.at(initial_size_field);
        
        if (!initial_sizes.is_array()) {
            throw ValidationError(initial_size_field + " is not an array");
        }
        
        for (size_t i = 0; i < initial_sizes.size(); ++i) {
            double val = initial_sizes[i].get<double>();
            
            // Check in (0, 1]
            if (val <= 0.0 || val > 1.0) {
                throw ValidationError(initial_size_field + "[" + std::to_string(i) + "] (" + 
                                      std::to_string(val) + ") must be in (0, 1]");
            }
            
            // Check >= minimum_size
            if (val < minimum_size) {
                throw ValidationError(initial_size_field + "[" + std::to_string(i) + "] (" + 
                                      std::to_string(val) + ") must be >= " + 
                                      minimum_size_field + " (" + std::to_string(minimum_size) + ")");
            }
        }
    }
    
    // Get contract_threshold and expand_threshold (schema defaults 0.25 and 0.75 when absent)
    double contract_threshold = 0.25;
    double expand_threshold = 0.75;
    
    if (instance.contains(contract_threshold_field) && !instance.at(contract_threshold_field).is_null()) {
        contract_threshold = instance.at(contract_threshold_field).get<double>();
    }
    if (instance.contains(expand_threshold_field) && !instance.at(expand_threshold_field).is_null()) {
        expand_threshold = instance.at(expand_threshold_field).get<double>();
    }
    
    // Check 0 < contract_threshold <= expand_threshold <= 1
    if (contract_threshold <= 0.0) {
        throw ValidationError(contract_threshold_field + " (" + 
                              std::to_string(contract_threshold) + ") must be > 0");
    }
    if (contract_threshold > expand_threshold) {
        throw ValidationError(contract_threshold_field + " (" + std::to_string(contract_threshold) + 
                              ") must be <= " + expand_threshold_field + " (" + 
                              std::to_string(expand_threshold) + ")");
    }
    if (expand_threshold > 1.0) {
        throw ValidationError(expand_threshold_field + " (" + 
                              std::to_string(expand_threshold) + ") must be <= 1");
    }
    
    // Validate contraction_factor in (0, 1]
    if (instance.contains(contraction_factor_field) && !instance.at(contraction_factor_field).is_null()) {
        double contraction_factor = instance.at(contraction_factor_field).get<double>();
        
        if (contraction_factor <= 0.0 || contraction_factor > 1.0) {
            throw ValidationError(contraction_factor_field + " (" + 
                                  std::to_string(contraction_factor) + ") must be in (0, 1]");
        }
    }
    
    // Validate expansion_factor >= 1
    if (instance.contains(expansion_factor_field) && !instance.at(expansion_factor_field).is_null()) {
        double expansion_factor = instance.at(expansion_factor_field).get<double>();
        
        if (expansion_factor < 1.0) {
            throw ValidationError(expansion_factor_field + " (" + 
                                  std::to_string(expansion_factor) + ") must be >= 1");
        }
    }
    
    return json::object();
}

json check_interface_block(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    json result = json::object();

    bool analysis_drivers = path_exists(instance, "analysis_drivers");
    const json* drivers_ptr = resolve_path(instance, "analysis_drivers.drivers");
    int num_analsyis_drivers = (drivers_ptr && drivers_ptr->is_array()) ? drivers_ptr->size() : 0;


    bool input_filter = path_exists(instance, "analysis_drivers.input_filter");
    bool output_filter = path_exists(instance, "analysis_drivers.output_filter");

    if(path_exists(instance, "concurrency.batch")) {
        if(num_analsyis_drivers > 1) {
            throw ValidationError("Batch concurrency is not supported with multiple analysis drivers.");
        }
        if(input_filter) {
            throw ValidationError("Batch concurrency is not supported with input filters.");
        }
        if(output_filter) {
            throw ValidationError("Batch concurrency is not supported with output filters.");
        }

        // if(path_exists(instance, "concurrency.batch.size")) {
        //     int batch_size = instance["concurrency"]["batch"]["size"].get<int>();
        //     if(batch_size == 1) {
        //         throw ValidationError("Batch size of 1 is not allowed; increase size or disable 'batch' concurrency.");
        //     }
        // }

        // failure_capture is a Union - only one mode active at a time.
        // In batch mode, only 'abort', 'recover', and 'retry' are permitted.
        // Absent (defaults not expanded) means the default, 'abort'.
        const json* fc = resolve_path(instance, "failure_capture");
        if (fc != nullptr) {
            json fc_copy(*fc);
            fc_copy.erase("abort");
            fc_copy.erase("recover");
            fc_copy.erase("retry");
            if (!fc_copy.empty()) {
                auto disallowed = fc_copy.items().begin();
                throw ValidationError("failure_capture mode '" + disallowed.key() + "' disallowed in 'batch' mode");
            }
        }
    }
    bool algebraic_mappings = path_exists(instance, "algebraic_mappings");

    if(!(analysis_drivers || algebraic_mappings)) {
        throw ValidationError("Either 'analysis_drivers' or 'algebraic_mappings' block must be present.");
    }
    
    // const json* const asynch = resolve_path(instance, "concurrency.asynchronous");
    // if(asynch != nullptr) {
	//     bool has_ec = path_exists(*asynch, "evaluation_concurrency");
    //     bool has_ac = path_exists(*asynch, "analysis_concurrency");
    //     int ec = (has_ec) ? (*asynch)["evaluation_concurrency"].get<int>() : 0;
    //     int ac = (has_ac) ? (*asynch)["analysis_concurrency"].get<int>() : 0;
    //     if(ec == 1 && ac == 1) {
    //         throw ValidationError("Asynchronous concurrency with both 'evaluation_concurrency' and 'analysis_concurrency' set to 1 is not allowed.");
    //     }
    // }

    #ifdef _WIN32
    if(path_exists(instance, "analysis_drivers.interface_type.fork.work_directory.link_files") ||
         path_exists(instance, "analysis_drivers.interface_type.system.work_directory.link_files")
    ) {
        throw ValidationError("'link_files' is not supported on Windows platforms.");
    }
    #endif

    return result;
}

json check_analysis_drivers(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    json result = json::object();

    const json* drivers = resolve_path(instance, "drivers");
    if (!drivers || !drivers->is_array() || drivers->empty()) {
        throw ValidationError("analysis_drivers.drivers must contain at least one driver");
    }

    const json* analysis_components = resolve_path(instance, "analysis_components");
    if (!analysis_components) {
        return result;
    }
    if (!analysis_components->is_array()) {
        throw ValidationError("analysis_components must be an array when provided");
    }
    if (analysis_components->size() % drivers->size() != 0) {
        throw ValidationError(
            "number of analysis_components must be evenly divisible by number of analysis_drivers"
        );
    }

    return result;
}

// ============================================================================
// Response Block Validators
// Based on make_response_defaults() from NIDRProblemDescDB.cpp
// ============================================================================

namespace {
    /// Build numbered labels with a prefix.
    /// NIDRProblemDescDB had a special case for obj_fcns, but here we always
    // include the numeric suffix for consistency.
    std::vector<std::string> build_labels(const std::string& prefix, size_t start, size_t count) {
        std::vector<std::string> labels;
        labels.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            labels.push_back(prefix + std::to_string(start + i + 1));
        }
        return labels;
    }
    
    /// Get array length from a JSON field, handling null/missing.
    size_t get_array_length(const json& instance, const std::string& field) {
        if (!instance.contains(field) || instance.at(field).is_null()) {
            return 0;
        }
        const auto& arr = instance.at(field);
        if (!arr.is_array()) {
            return 0;
        }
        return arr.size();
    }
    
    /// Check if a field exists and is not null.
    bool field_exists(const json& instance, const std::string& field) {
        return instance.contains(field) && !instance.at(field).is_null();
    }
    
    /// Get value with default for missing/null fields.
    template<typename T>
    T get_or_default(const json& instance, const std::string& field, T default_val) {
        if (!instance.contains(field) || instance.at(field).is_null()) {
            return default_val;
        }
        return instance.at(field).get<T>();
    }
    
    /// Compute total number of functions from nested ResponsesConfig structure.
    size_t compute_num_functions_nested(const json& instance) {
        const json* response_type = resolve_path(instance, "response_type");
        if (response_type == nullptr) {
            return 0;
        }
        
        // CalibrationTerms case
        const json* calibration_terms = resolve_path(*response_type, "calibration_terms");
        if (calibration_terms != nullptr) {
            size_t num_cal = get_or_default<size_t>(*calibration_terms, "count", 0);
            const json* ineq = resolve_path(*calibration_terms, "nonlinear_inequality_constraints");
            const json* eq = resolve_path(*calibration_terms, "nonlinear_equality_constraints");
            size_t num_ineq = ineq ? get_or_default<size_t>(*ineq, "count", 0) : 0;
            size_t num_eq = eq ? get_or_default<size_t>(*eq, "count", 0) : 0;
            return num_cal + num_ineq + num_eq;
        }
        
        // ObjectiveFunctions case
        const json* objective_functions = resolve_path(*response_type, "objective_functions");
        if (objective_functions != nullptr) {
            size_t num_obj = get_or_default<size_t>(*objective_functions, "count", 0);
            const json* ineq = resolve_path(*objective_functions, "nonlinear_inequality_constraints");
            const json* eq = resolve_path(*objective_functions, "nonlinear_equality_constraints");
            size_t num_ineq = ineq ? get_or_default<size_t>(*ineq, "count", 0) : 0;
            size_t num_eq = eq ? get_or_default<size_t>(*eq, "count", 0) : 0;
            return num_obj + num_ineq + num_eq;
        }
        
        // ResponseFunctions case
        const json* response_functions = resolve_path(*response_type, "response_functions");
        if (response_functions != nullptr) {
            return get_or_default<size_t>(*response_functions, "count", 0);
        }
        
        return 0;
    }
    
    /// Check mixed gradient/hessian IDs and update coverage array.
    /// Returns number of errors found.
    int check_mixed_ids(const json& id_array, int num_functions,
                       std::vector<int>& coverage, const std::string& what,
                       std::string& error_msg) {
        int errors = 0;
        for (const auto& id : id_array) {
            int idx = id.get<int>();
            if (idx < 1 || idx > num_functions) {
                if (!error_msg.empty()) error_msg += "; ";
                error_msg += what + " values must be between 1 and " + std::to_string(num_functions);
                errors++;
            } else {
                coverage[idx - 1]++;
            }
        }
        return errors;
    }
    
    /// Check that all functions are covered exactly once.
    void check_coverage(size_t num_functions, const std::vector<int>& coverage, 
                       const std::string& what) {
        for (size_t i = 0; i < num_functions; ++i) {
            if (coverage[i] == 0) {
                throw ValidationError("Function " + std::to_string(i + 1) + 
                                     " missing from mixed " + what + " lists");
            }
            if (coverage[i] > 1) {
                throw ValidationError("Function " + std::to_string(i + 1) + 
                                     " replicated in mixed " + what + " lists");
            }
        }
    }
}  // anonymous namespace

json check_fd_gradient_step_size(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Check that vendor numerical gradients only use single fd_step_size
    // Structure: gradient_type.numerical_gradients.method_source / fd_step_size
    //        or: gradient_type.mixed_gradients.method_source / fd_step_size
    
    const json* gradient_type = resolve_path(instance, "gradient_type");
    if (gradient_type == nullptr) {
        return json::object();
    }
    
    // Check NumericalGradients case
    const json* numerical_gradients = resolve_path(*gradient_type, "numerical_gradients");
    if (numerical_gradients != nullptr) {
        const json* method_source = resolve_path(*numerical_gradients, "method_source");
        if (method_source != nullptr && method_source->contains("vendor")) {
            size_t step_size_len = get_array_length(*numerical_gradients, "fd_step_size");
            if (step_size_len > 1) {
                throw ValidationError(
                    "vendor numerical gradients only support a single fd_step_size"
                );
            }
        }
    }
    
    // Check MixedGradients case
    const json* mixed_gradients = resolve_path(*gradient_type, "mixed_gradients");
    if (mixed_gradients != nullptr) {
        const json* method_source = resolve_path(*mixed_gradients, "method_source");
        if (method_source != nullptr && method_source->contains("vendor")) {
            size_t step_size_len = get_array_length(*mixed_gradients, "fd_step_size");
            if (step_size_len > 1) {
                throw ValidationError(
                    "vendor numerical gradients only support a single fd_step_size"
                );
            }
        }
    }
    
    return json::object();
}

json check_mixed_gradients(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Validate mixed gradient ID lists cover all functions exactly once
    // Structure: gradient_type.mixed_gradients.id_analytic_gradients / id_numerical_gradients
    
    const json* gradient_type = resolve_path(instance, "gradient_type");
    if (gradient_type == nullptr) {
        return json::object();
    }
    
    // Check if this is MixedGradients
    const json* mixed_gradients = resolve_path(*gradient_type, "mixed_gradients");
    if (mixed_gradients == nullptr) {
        return json::object();  // Not mixed gradients
    }
    
    // Calculate total number of functions using nested structure
    size_t nf = compute_num_functions_nested(instance);
    
    if (nf == 0) {
        return json::object();
    }
    
    std::vector<int> coverage(nf, 0);
    std::string error_msg;
    int errors = 0;
    
    // Check analytic gradients
    if (field_exists(*mixed_gradients, "id_analytic_gradients")) {
        errors += check_mixed_ids(
            mixed_gradients->at("id_analytic_gradients"),
            static_cast<int>(nf), coverage, 
            "id_analytic_gradients", error_msg
        );
    }
    
    // Check numerical gradients
    if (field_exists(*mixed_gradients, "id_numerical_gradients")) {
        errors += check_mixed_ids(
            mixed_gradients->at("id_numerical_gradients"),
            static_cast<int>(nf), coverage,
            "id_numerical_gradients", error_msg
        );
    }
    
    if (errors > 0) {
        throw ValidationError(error_msg);
    }
    
    // Validate coverage
    check_coverage(nf, coverage, "gradient");
    
    return json::object();
}

json check_mixed_hessians(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Validate mixed Hessian ID lists cover all functions exactly once
    // Structure: hessian_type.mixed_hessians.id_analytic_hessians (list)
    //           hessian_type.mixed_hessians.id_numerical_hessians.values (list)
    //           hessian_type.mixed_hessians.id_quasi_hessians.values (list)
    
    const json* hessian_type = resolve_path(instance, "hessian_type");
    if (hessian_type == nullptr) {
        return json::object();
    }
    
    // Check if this is MixedHessians
    const json* mixed_hessians = resolve_path(*hessian_type, "mixed_hessians");
    if (mixed_hessians == nullptr) {
        return json::object();  // Not mixed Hessians
    }
    
    // Calculate total number of functions using nested structure
    size_t nf = compute_num_functions_nested(instance);
    
    if (nf == 0) {
        return json::object();
    }
    
    std::vector<int> coverage(nf, 0);
    std::string error_msg;
    int errors = 0;
    
    // Check analytic Hessians (direct list)
    if (field_exists(*mixed_hessians, "id_analytic_hessians")) {
        errors += check_mixed_ids(
            mixed_hessians->at("id_analytic_hessians"),
            static_cast<int>(nf), coverage,
            "id_analytic_hessians", error_msg
        );
    }
    
    // Check numerical Hessians (has `values` attribute)
    const json* numerical_hessians = resolve_path(*mixed_hessians, "id_numerical_hessians");
    if (numerical_hessians != nullptr && field_exists(*numerical_hessians, "values")) {
        errors += check_mixed_ids(
            numerical_hessians->at("values"),
            static_cast<int>(nf), coverage,
            "id_numerical_hessians", error_msg
        );
    }
    
    // Check quasi Hessians (has `values` attribute)
    const json* quasi_hessians = resolve_path(*mixed_hessians, "id_quasi_hessians");
    if (quasi_hessians != nullptr && field_exists(*quasi_hessians, "values")) {
        errors += check_mixed_ids(
            quasi_hessians->at("values"),
            static_cast<int>(nf), coverage,
            "id_quasi_hessians", error_msg
        );
    }
    
    if (errors > 0) {
        throw ValidationError(error_msg);
    }
    
    // Validate coverage
    check_coverage(nf, coverage, "Hessian");
    
    return json::object();
}

json check_response_descriptors_length(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Validate that descriptors length is 0 or equals total number of functions
    
    size_t descriptors_len = get_array_length(instance, "descriptors");
    if (descriptors_len == 0) {
        return json::object();  // Defaults are provided by the _computed_descriptors computed field
    }
    
    // Calculate total number of functions
    size_t nf = compute_num_functions_nested(instance);
    
    if (descriptors_len != nf) {
        throw ValidationError(
            "Number of response descriptors (" + std::to_string(descriptors_len) + 
            ") must equal total number of responses (" + std::to_string(nf) + ")"
        );
    }
    
    return json::object();
}

json check_descriptors_valid(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Validate that descriptors follow naming rules:
    // - Not zero-length
    // - No whitespace
    // - Cannot be a number (would be ambiguous in Dakota input)
    //
    // fields[0] = field name (defaults to "descriptors" if not provided)
    // literals[0] = check_uniqueness (boolean, defaults to false)
    
    std::string field_name = "descriptors";
    if (!fields.empty() && !fields[0].empty()) {
        field_name = fields[0];
    }
    
    bool check_uniqueness = false;
    if (!literals.empty() && literals[0].is_boolean()) {
        check_uniqueness = literals[0].get<bool>();
    }
    
    const json* descriptors_ptr = resolve_path(instance, field_name);
    if (descriptors_ptr == nullptr) {
        return json::object();
    }
    
    const json& descriptors = *descriptors_ptr;
    if (!descriptors.is_array() || descriptors.empty()) {
        return json::object();
    }
    
    // Regex to detect if a string looks like a number
    // Matches: optional sign, digits with optional decimal, optional exponent (e/E/d/D), or nan/inf
    // This matches Dakota's isfloat() regex pattern
    static const std::regex float_regex(
        R"([+-]?[0-9]*\.?[0-9]+\.?[0-9]*[eEdD]?[+-]?[0-9]*|[Nn][Aa][Nn]|[+-]?[Ii][Nn][Ff](?:[Ii][Nn][Ii][Tt][Yy])?)",
        std::regex::ECMAScript
    );
    
    std::unordered_set<std::string> seen;
    
    for (size_t i = 0; i < descriptors.size(); ++i) {
        const std::string& desc = descriptors[i].get<std::string>();
        
        // Check for uniqueness if requested
        if (check_uniqueness) {
            if (seen.count(desc) > 0) {
                throw ValidationError(
                    "Duplicate descriptor '" + desc + "' at index " + std::to_string(i)
                );
            }
            seen.insert(desc);
        }
        
        // Check for empty string
        if (desc.empty()) {
            throw ValidationError(
                "Descriptor at index " + std::to_string(i) + " cannot be empty"
            );
        }
        
        // Check for whitespace
        for (char c : desc) {
            if (std::isspace(static_cast<unsigned char>(c))) {
                throw ValidationError(
                    "Descriptor '" + desc + "' contains whitespace"
                );
            }
        }
        
        // Check if it looks like a number
        if (std::regex_match(desc, float_regex)) {
            throw ValidationError(
                "Descriptor '" + desc + "' cannot be a number"
            );
        }
    }
    
    return json::object();
}

json check_permitted_values(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Generic validator: every element of a string list must be in a permitted set.
    // fields[0] = field name (e.g., "scale_types", "flags")
    // literals = permitted values (e.g., ["value", "auto", "log", "none"])
    // Comparison is case-insensitive: input values are lowercased before checking.
    
    if (fields.empty()) {
        return json::object();
    }
    
    const std::string& field_name = fields[0];
    const json* values_ptr = resolve_path(instance, field_name);
    if (values_ptr == nullptr) {
        return json::object();
    }
    
    const json& values = *values_ptr;
    if (!values.is_array()) {
        return json::object();
    }
    
    // Build set of permitted values from literals (assumed already lowercase)
    std::unordered_set<std::string> permitted;
    for (const auto& lit : literals) {
        if (lit.is_string()) {
            permitted.insert(lit.get<std::string>());
        }
    }
    
    // Build error message showing valid options
    std::string valid_options;
    for (size_t i = 0; i < literals.size(); ++i) {
        if (i > 0) valid_options += ", ";
        valid_options += "'" + literals[i].get<std::string>() + "'";
    }
    
    for (size_t i = 0; i < values.size(); ++i) {
        std::string val = values[i].get<std::string>();
        // Lowercase for comparison
        for (auto& c : val) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (permitted.count(val) == 0) {
            throw ValidationError(
                field_name + "[" + std::to_string(i) + "] = '" +
                values[i].get<std::string>() + 
                "' is invalid; must be one of: " + valid_options
            );
        }
    }
    
    return json::object();
}

json check_scales_required(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Generic validator: if any scale_types are 'value', scales must be provided.
    // fields[0] = scale_types field name
    // fields[1] = scales field name
    
    if (fields.size() < 2) {
        return json::object();
    }
    
    const std::string& scale_types_field = fields[0];
    const std::string& scales_field = fields[1];
    
    const json* scale_types_ptr = resolve_path(instance, scale_types_field);
    if (scale_types_ptr == nullptr) {
        return json::object();
    }
    
    const json& scale_types = *scale_types_ptr;
    if (!scale_types.is_array()) {
        return json::object();
    }
    
    bool has_value_type = false;
    for (const auto& st : scale_types) {
        if (st.is_string() && st.get<std::string>() == "value") {
            has_value_type = true;
            break;
        }
    }
    
    if (!has_value_type) {
        return json::object();
    }
    
    // Check that scales is provided
    const json* scales_ptr = resolve_path(instance, scales_field);
    if (scales_ptr == nullptr || !scales_ptr->is_array() || scales_ptr->empty()) {
        throw ValidationError(
            "When " + scale_types_field + " includes 'value', " + scales_field + " must be provided"
        );
    }
    
    return json::object();
}

json check_constraint_bounds_ordering(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Verify that lower_bounds are element-wise <= upper_bounds.
    // Uses effective bounds by calling the computed functions directly so that
    // absent user bounds are treated as their defaults (-inf / 0.0) rather than
    // skipped.  This catches e.g. user lower_bound = 0.5 with no upper_bound
    // (effective upper = 0.0, which would be violated).

    static const nlohmann::json lb_args = {{"field", "lower_bounds"}, {"default", "-inf"}};
    static const nlohmann::json ub_args = {{"field", "upper_bounds"}, {"default", 0.0}};
    const json lower = dakota::computed_fields::constant_real_bound(instance, lb_args);
    const json upper = dakota::computed_fields::constant_real_bound(instance, ub_args);

    if (!lower.is_array() || !upper.is_array()) {
        return json::object();
    }

    size_t n = std::min(lower.size(), upper.size());

    for (size_t i = 0; i < n; ++i) {
        double lb = lower[i].get<double>();
        double ub = upper[i].get<double>();

        // Allow equal bounds (equality constraint behavior)
        // but lower must not exceed upper
        if (lb > ub) {
            throw ValidationError(
                "lower_bounds[" + std::to_string(i) + "] = " + std::to_string(lb) +
                " exceeds upper_bounds[" + std::to_string(i) + "] = " + std::to_string(ub)
            );
        }
    }

    return json::object();
}

// ============================================================================
// Variable validators
// ============================================================================

json check_variable_descriptors_length(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Validate that descriptors length is 0 or equals count
    
    size_t descriptors_len = get_array_length(instance, "descriptors");
    if (descriptors_len == 0) {
        return json::object();  // Will be set to defaults
    }
    
    size_t count = get_or_default<size_t>(instance, "count", 0);
    
    if (descriptors_len != count) {
        throw ValidationError(
            "Number of descriptors (" + std::to_string(descriptors_len) + 
            ") must equal count (" + std::to_string(count) + ")"
        );
    }
    
    return json::object();
}

json check_variable_bounds_ordering(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Verify that lower_bounds are element-wise less than upper_bounds
    // For variable types with user-provided bounds
    
    const json* lower_ptr = resolve_path(instance, "lower_bounds");
    const json* upper_ptr = resolve_path(instance, "upper_bounds");
    
    if (lower_ptr == nullptr || upper_ptr == nullptr) {
        return json::object();
    }
    
    const json& lower = *lower_ptr;
    const json& upper = *upper_ptr;
    
    if (!lower.is_array() || !upper.is_array()) {
        return json::object();
    }
    
    size_t n = std::min(lower.size(), upper.size());
    
    for (size_t i = 0; i < n; ++i) {
        double lb = lower[i].get<double>();
        double ub = upper[i].get<double>();
        
        if (lb > ub) {
            throw ValidationError(
                "lower_bounds[" + std::to_string(i) + "] = " + std::to_string(lb) +
                " exceeds upper_bounds[" + std::to_string(i) + "] = " + std::to_string(ub)
            );
        }
    }
    
    return json::object();
}

json check_linear_inequality_bounds_ordering(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Verify linear_inequality_lower_bounds <= linear_inequality_upper_bounds element-wise
    
    const json* lower_ptr = resolve_path(instance, "linear_inequality_lower_bounds");
    const json* upper_ptr = resolve_path(instance, "linear_inequality_upper_bounds");
    
    if (lower_ptr == nullptr || upper_ptr == nullptr) {
        return json::object();
    }
    
    const json& lower = *lower_ptr;
    const json& upper = *upper_ptr;
    
    if (!lower.is_array() || !upper.is_array()) {
        return json::object();
    }
    
    size_t n = std::min(lower.size(), upper.size());
    
    for (size_t i = 0; i < n; ++i) {
        double lb = lower[i].get<double>();
        double ub = upper[i].get<double>();
        
        if (lb > ub) {
            throw ValidationError(
                "linear_inequality_lower_bounds[" + std::to_string(i) + "] = " + std::to_string(lb) +
                " exceeds linear_inequality_upper_bounds[" + std::to_string(i) + "] = " + std::to_string(ub)
            );
        }
    }
    
    return json::object();
}

json check_all_variable_descriptors_unique(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // Check that all variable descriptors across all variable types are unique.
    // Runs on VariablesConfig (the parent block).
    //
    // This check runs on the parent BEFORE children's computed fields are
    // evaluated, so _computed_descriptors keys are not yet present in the
    // instance JSON.  Instead we call each child's descriptor function directly
    // on the user-only child JSON.  If a child is malformed (e.g. count
    // mismatched with descriptors), the descriptor functions may throw; we
    // catch and skip those children — the child's own validation will report
    // the real error.

    using namespace dakota::computed_fields;

    // Table: { navigation path into the VariablesConfig JSON, descriptor function }
    // Path is a 1- or 2-element vector of JSON object keys.
    // Functions are lambdas that call the generic make_descriptors with the
    // appropriate prefix arg.
    // This table must match src/dakota.json x-computed-fields entries under
    // VariablesConfig.  It is validated by the Python guard test
    // TestCheckAllVariableDescriptorsUniqueTableGuard in test_validation.py.
    struct VarEntry {
        std::vector<std::string> path;
        std::function<json(const json&)> fn;
    };
    // Helper: bind a prefix to make_descriptors
    auto mk = [](const char* prefix) {
        return [p = std::string(prefix)](const json& i) -> json {
            return make_descriptors(i, {{"prefix", p}});
        };
    };
    static const std::vector<VarEntry> var_table = {
        {{"continuous_design"},                           mk("cdv_")},
        {{"discrete_design_range"},                       mk("ddriv_")},
        {{"discrete_design_set", "integer"},              mk("ddsiv_")},
        {{"discrete_design_set", "string"},               mk("ddssv_")},
        {{"discrete_design_set", "real"},                 mk("ddsrv_")},
        {{"normal_uncertain"},                            mk("nuv_")},
        {{"lognormal_uncertain"},                         mk("lnuv_")},
        {{"uniform_uncertain"},                           mk("uuv_")},
        {{"loguniform_uncertain"},                        mk("luuv_")},
        {{"triangular_uncertain"},                        mk("tuv_")},
        {{"exponential_uncertain"},                       mk("euv_")},
        {{"beta_uncertain"},                              mk("beuv_")},
        {{"gamma_uncertain"},                             mk("gauv_")},
        {{"gumbel_uncertain"},                            mk("guuv_")},
        {{"frechet_uncertain"},                           mk("fuv_")},
        {{"weibull_uncertain"},                           mk("wuv_")},
        {{"histogram_bin_uncertain"},                     mk("hbuv_")},
        {{"poisson_uncertain"},                           mk("puv_")},
        {{"binomial_uncertain"},                          mk("biuv_")},
        {{"negative_binomial_uncertain"},                 mk("nbuv_")},
        {{"geometric_uncertain"},                         mk("geuv_")},
        {{"hypergeometric_uncertain"},                    mk("hguv_")},
        {{"histogram_point_uncertain", "integer"},        mk("hpiuv_")},
        {{"histogram_point_uncertain", "string"},         mk("hpsuv_")},
        {{"histogram_point_uncertain", "real"},           mk("hpruv_")},
        {{"continuous_interval_uncertain"},               mk("ciuv_")},
        {{"discrete_interval_uncertain"},                 mk("diuv_")},
        {{"discrete_uncertain_set", "integer"},           mk("dusiv_")},
        {{"discrete_uncertain_set", "string"},            mk("dussv_")},
        {{"discrete_uncertain_set", "real"},              mk("dusrv_")},
        {{"continuous_state"},                            mk("csv_")},
        {{"discrete_state_range"},                        mk("dsriv_")},
        {{"discrete_state_set", "integer"},               mk("dssiv_")},
        {{"discrete_state_set", "string"},                mk("dsssv_")},
        {{"discrete_state_set", "real"},                  mk("dssrv_")},
    };

    std::unordered_set<std::string> all_descriptors;

    for (const auto& entry : var_table) {
        // Navigate to the child JSON block.
        const json* child = &instance;
        for (const auto& key : entry.path) {
            if (!child->is_object() || !child->contains(key) || (*child)[key].is_null()) {
                child = nullptr;
                break;
            }
            child = &(*child)[key];
        }
        if (child == nullptr || child->is_null()) continue;

        // Call the descriptor function.  If the child block is malformed
        // (e.g. count is missing or non-integer), the function may throw.
        // Skip that child — its own validator will report the real error.
        json descriptors;
        try {
            descriptors = entry.fn(*child);
        } catch (...) {
            continue;
        }

        if (!descriptors.is_array()) continue;
        for (const auto& desc : descriptors) {
            if (!desc.is_string()) continue;
            const std::string& d = desc.get<std::string>();
            if (all_descriptors.count(d) > 0) {
                throw ValidationError(
                    "Duplicate variable descriptor '" + d + "' found across variable types"
                );
            }
            all_descriptors.insert(d);
        }
    }

    return json::object();
}


json check_adjacency_matrix(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // fields[0] = adjacency_matrix path
    // fields[1] = flags path ("" means all variables are categorical)
    // fields[2] = elements_per_variable path
    // fields[3] = elements path
    // fields[4] = count path
    
    if (fields.size() < 5) {
        return json::object();
    }
    
    const std::string& adj_path = fields[0];
    const std::string& flags_path = fields[1];
    const std::string& epv_path = fields[2];
    const std::string& elements_path = fields[3];
    const std::string& count_path = fields[4];
    
    // Get adjacency_matrix - skip if null
    const json* adj_ptr = resolve_path(instance, adj_path);
    if (adj_ptr == nullptr || !adj_ptr->is_array()) {
        return json::object();
    }
    const json& adj = *adj_ptr;
    
    // Validate all entries are 0 or 1
    for (size_t i = 0; i < adj.size(); ++i) {
        int64_t val = adj[i].get<int64_t>();
        if (val != 0 && val != 1) {
            throw ValidationError(
                adj_path + "[" + std::to_string(i) + "] = " + std::to_string(val) +
                " is invalid; adjacency matrix entries must be 0 or 1"
            );
        }
    }
    
    // Get count
    const json* count_ptr = resolve_path(instance, count_path);
    if (count_ptr == nullptr) {
        return json::object();
    }
    int64_t count = count_ptr->get<int64_t>();
    if (count <= 0) {
        return json::object();
    }
    
    // Determine categorical variable indices
    std::vector<int64_t> cat_indices;
    if (flags_path.empty()) {
        // All variables are categorical (string set types)
        for (int64_t i = 0; i < count; ++i) {
            cat_indices.push_back(i);
        }
    } else {
        const json* flags_ptr = resolve_path(instance, flags_path);
        if (flags_ptr == nullptr || !flags_ptr->is_array()) {
            return json::object();
        }
        const json& flags = *flags_ptr;
        for (size_t i = 0; i < flags.size(); ++i) {
            const std::string& wholeflag = flags[i].get<std::string>();
            const char flag = static_cast<char>(std::tolower(static_cast<char>(wholeflag[0])));
            if (flag == 'y' || flag == 't') {
                cat_indices.push_back(static_cast<int64_t>(i));
            }
        }
    }
    
    if (cat_indices.empty()) {
        // No categorical variables — adjacency_matrix should be empty or absent
        if (!adj.empty()) {
            throw ValidationError(
                "adjacency_matrix has " + std::to_string(adj.size()) +
                " elements but no variables are categorical"
            );
        }
        return json::object();
    }
    
    // Get elements and elements_per_variable
    const json* elements_ptr = resolve_path(instance, elements_path);
    if (elements_ptr == nullptr || !elements_ptr->is_array()) {
        return json::object();
    }
    auto elements_len = static_cast<int64_t>(elements_ptr->size());
    
    const json* epv_ptr = resolve_path(instance, epv_path);
    
    // Compute k for each categorical variable and expected total length
    int64_t expected = 0;
    for (int64_t idx : cat_indices) {
        int64_t k;
        if (epv_ptr != nullptr && epv_ptr->is_array() && !epv_ptr->empty()) {
            k = (*epv_ptr)[static_cast<size_t>(idx)].get<int64_t>();
        } else {
            // Uniform: each variable has elements_len / count elements
            k = elements_len / count;
        }
        expected += k * k;
    }
    
    auto actual = static_cast<int64_t>(adj.size());
    if (actual != expected) {
        throw ValidationError(
            "adjacency_matrix has " + std::to_string(actual) +
            " elements but expected " + std::to_string(expected) +
            " (sum of k*k for " + std::to_string(cat_indices.size()) +
            " categorical variable(s))"
        );
    }
    
    return json::object();
}


// ============================================================================
// Initial-point bounds check
// ============================================================================

json check_initial_point_in_bounds(
    const json& instance,
    const std::vector<std::string>& fields,
    const json& literals,
    const std::string& context
) {
    // fields[0] = ip_field name
    if (fields.empty()) return json::object();
    const std::string& ip_field = fields[0];

    // Skip if ip not provided
    if (field_missing_or_null(instance, ip_field)) return json::object();
    const json& ip = instance.at(ip_field);
    if (!ip.is_array() || ip.empty()) return json::object();

    // Retrieve effective bounds from the ComputedFieldRegistry
    using namespace dakota::computed_fields;
    auto& reg = ComputedFieldRegistry::instance();

    auto get_bounds = [&](size_t fn_idx, size_t args_idx) -> json {
        if (fn_idx >= literals.size()) return json::array();
        const auto& fn_lit = literals[fn_idx];
        if (fn_lit.is_null()) return json::array();
        if (fn_lit.is_string() && fn_lit.get<std::string>().empty()) return json::array();
        const std::string fn_name = fn_lit.get<std::string>();
        bool has_args = args_idx < literals.size() && !literals[args_idx].is_null();
        if (has_args)
            return reg.compute(instance, fn_name, literals[args_idx]);
        return reg.compute(instance, fn_name);
    };

    json lower = get_bounds(0, 1);
    json upper = get_bounds(2, 3);

    // Helpers to detect "unbounded" sentinel values
    auto is_lower_unbounded = [](const json& v) -> bool {
        if (v.is_number_integer()) {
            return v.get<int>() == std::numeric_limits<int>::min();
        }
        if (v.is_number_float()) {
            double d = v.get<double>();
            return std::isinf(d) && d < 0.0;
        }
        return true;  // non-numeric: skip
    };
    auto is_upper_unbounded = [](const json& v) -> bool {
        if (v.is_number_integer()) {
            return v.get<int>() == std::numeric_limits<int>::max();
        }
        if (v.is_number_float()) {
            double d = v.get<double>();
            return std::isinf(d) && d > 0.0;
        }
        return true;
    };

    // Convert JSON number to double for comparison
    auto to_double = [](const json& v) -> double {
        if (v.is_number_integer()) return static_cast<double>(v.get<int>());
        return v.get<double>();
    };

    // Descriptors for error messages
    const json* desc_ptr = resolve_path(instance, "descriptors");
    bool has_desc = desc_ptr != nullptr && desc_ptr->is_array();

    int n = static_cast<int>(ip.size());
    for (int j = 0; j < n; ++j) {
        const json& val_json = ip[j];

        std::string desc_str;
        if (has_desc && j < static_cast<int>(desc_ptr->size())) {
            desc_str = " (" + (*desc_ptr)[j].get<std::string>() + ")";
        }

        double v = to_double(val_json);

        // Check lower bound
        if (lower.is_array() && j < static_cast<int>(lower.size())) {
            const json& lb_json = lower[j];
            if (!is_lower_unbounded(lb_json)) {
                double lb = to_double(lb_json);
                if (v < lb) {
                    throw ValidationError(
                        "For " + context + ", " + ip_field + "[" +
                        std::to_string(j) + "]" + desc_str + " = " +
                        val_json.dump() + " is below lower bound " +
                        lb_json.dump());
                }
            }
        }

        // Check upper bound
        if (upper.is_array() && j < static_cast<int>(upper.size())) {
            const json& ub_json = upper[j];
            if (!is_upper_unbounded(ub_json)) {
                double ub = to_double(ub_json);
                if (v > ub) {
                    throw ValidationError(
                        "For " + context + ", " + ip_field + "[" +
                        std::to_string(j) + "]" + desc_str + " = " +
                        val_json.dump() + " exceeds upper bound " +
                        ub_json.dump());
                }
            }
        }
    }

    return json::object();
}

}  // namespace dakota::validation
