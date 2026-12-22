// bindings.cpp
// pybind11 bindings for Dakota validation functions

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include "pybind11_json/pybind11_json.hpp"
#include <dakota/validation.hpp>
#include <dakota/variable_validators.hpp>
#include <dakota/computed_fields.hpp>

namespace py = pybind11;
using namespace dakota::validation;
using namespace dakota::computed_fields;

PYBIND11_MODULE(dakota_validation_cpp, m) {
    m.doc() = R"pbdoc(
        Dakota validation functions implemented in C++
        
        All validators follow a standard signature:
            validate(instance, fields, literals, context) -> mutations
        
        Where:
            instance: The full model as a dict
            fields: List of field names (from validationFields)
            literals: List of literal values (from validationLiterals)
            context: Validation context string (from validationContext)
            mutations: Dict of fields to update (empty if no changes)
        
        ValidationError is raised (as ValueError in Python) on failure.
    )pbdoc";
    
    // Register ValidationError as a Python exception derived from ValueError.
    // The ValidationError class has out-of-line constructor/destructor in 
    // libdakota_validation, which anchors the typeinfo there. This ensures
    // exception catching works correctly across shared library boundaries.
    static py::exception<ValidationError> exc(m, "ValidationError", PyExc_ValueError);

    // ========================================================================
    // Core validators with standard signature
    // ========================================================================
    
    m.def("compare_length", &compare_length,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that a list field has length equal to a target field's value.
            
            Fields: [list_field, target_field]
            Literals: []
        )pbdoc"
    );
    
    m.def("compare_list_lengths", &compare_list_lengths,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that two list fields have equal length.
            
            Fields: [list_a, list_b]
            Literals: []
        )pbdoc"
    );
    
    m.def("compare_length_one", &compare_length_one,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate list length is 1 (auto-expand) or equals target.
            
            Fields: [list_field, target_field]
            Literals: []
        )pbdoc"
    );
    
    // ========================================================================
    // List element validators
    // ========================================================================
    
    m.def("check_nonnegative_list", &check_nonnegative_list,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that all elements in a list are >= 0.
            
            Fields: [list_field]
            Literals: []
            
            Used by: method_usharray, method_szarray, model_usharray
        )pbdoc"
    );
    
    m.def("check_positive_list", &check_positive_list,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that all elements in a list are > 0.
            
            Fields: [list_field]
            Literals: []
            
            Used by: model_id_index_set
        )pbdoc"
    );
    
    m.def("check_probability_list", &check_probability_list,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that all elements in a list are in [0, 1].
            
            Fields: [list_field]
            Literals: []
            
            Used by: method_resplevels01
        )pbdoc"
    );
    
    m.def("check_real_lower_bound", &check_real_lower_bound,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that all elements in a real list are above a bound.
            
            Fields: [list_field]
            Literals: [lower_bound, inclusive (optional, default false)]
            
            When inclusive is false (default): checks element > lower_bound.
            When inclusive is true: checks element >= lower_bound.
            
            Used by: var_RealLb
        )pbdoc"
    );
    
    m.def("check_real_upper_bound", &check_real_upper_bound,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that all elements in a real list are below a bound.
            
            Fields: [list_field]
            Literals: [upper_bound, inclusive (optional, default false)]
            
            When inclusive is false (default): checks element < upper_bound.
            When inclusive is true: checks element <= upper_bound.
            
            Used by: var_RealUb
        )pbdoc"
    );
    
    m.def("check_int_lower_bound", &check_int_lower_bound,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that all elements in an integer list are > a bound.
            
            Fields: [list_field]
            Literals: [lower_bound]
            
            Used by: var_IntLb
        )pbdoc"
    );
    
    // ========================================================================
    // Cross-field validators
    // ========================================================================
    
    m.def("check_sum_equals_length", &check_sum_equals_length,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that the sum of a list equals another list's length.
            
            Fields: [num_list_field, levels_list_field]
            Literals: []
            
            Used by: method_num_resplevs
        )pbdoc"
    );
    
    m.def("trust_region_validate", &trust_region_validate,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate trust_region parameters.
            
            Fields: [initial_size_field, minimum_size_field, contract_threshold_field,
                     expand_threshold_field, contraction_factor_field, expansion_factor_field]
            Literals: []
            
            Checks:
            - Each initial_size in (0, 1]
            - Each initial_size >= minimum_size
            - minimum_size in [0, 1]
            - 0 < contract_threshold <= expand_threshold <= 1
            - contraction_factor in (0, 1]
            - expansion_factor >= 1
        )pbdoc"
    );
 
    m.def("check_interface_block", &check_interface_block,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate interface block parameters.
            
            Fields: []
            Literals: []
            
            Checks:
            - Batch concurrency is not used with multiple analysis drivers.
            - Batch concurrency is not used with input/output filters.
            - Batch size is not 1.
            - failure_capture modes are valid in batch mode
            - Either analysis_drivers or algebraic_mappings block is present
            - If asynchronous concurrency is used, both evaluation_concurrency and analysis_concurrency are not 1
            - 'link_files' is not used on Windows platforms
        )pbdoc"
    );

    m.def("check_analysis_drivers", &check_analysis_drivers,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate analysis_drivers parameters.

            Fields: []
            Literals: []

            Checks:
            - drivers contains at least one entry
            - if analysis_components is present, its length is evenly divisible
              by the number of drivers
        )pbdoc"
    );
    
    // ========================================================================
    // Response Block Validators
    // ========================================================================
    
    m.def("check_fd_gradient_step_size", &check_fd_gradient_step_size,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that vendor numerical gradients use single fd_step_size.
            
            Fields: [] (navigates gradient_type structure)
            Literals: []
        )pbdoc"
    );
    
    m.def("check_mixed_gradients", &check_mixed_gradients,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate mixed gradient ID lists cover all functions exactly once.
            
            Fields: [] (navigates gradient_type.mixed_gradients structure)
            Literals: []
        )pbdoc"
    );
    
    m.def("check_mixed_hessians", &check_mixed_hessians,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate mixed Hessian ID lists cover all functions exactly once.
            
            Fields: [] (navigates hessian_type.mixed_hessians structure)
            Literals: []
        )pbdoc"
    );
    
    m.def("check_response_descriptors_length", &check_response_descriptors_length,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that descriptors length is 0 or equals total number of functions.
            
            Fields: [] (navigates nested response_type structure)
            Literals: []
        )pbdoc"
    );
    
    m.def("check_descriptors_valid", &check_descriptors_valid,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that descriptors follow naming rules.
            
            Rules: no whitespace, not empty, cannot be a number.
            
            fields[0] = field name (defaults to "descriptors")
            literals[0] = check_uniqueness (boolean, defaults to false)
        )pbdoc"
    );
    
    m.def("check_permitted_values", &check_permitted_values,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Generic validator: every element of a string list must be in a permitted set.
            
            fields[0] = field name (e.g., "scale_types", "flags")
            literals = permitted values (e.g., ["value", "auto", "log", "none"])
        )pbdoc"
    );
    
    m.def("check_scales_required", &check_scales_required,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Generic validator: if any scale_types are 'value', scales must be provided.
            
            fields[0] = scale_types field name
            fields[1] = scales field name
        )pbdoc"
    );
    
    m.def("check_constraint_bounds_ordering", &check_constraint_bounds_ordering,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that lower_bounds are element-wise <= upper_bounds.
            
            Applied to NonlinearInequalityConstraints.
            
            Fields: [] (uses: lower_bounds, upper_bounds)
            Literals: []
        )pbdoc"
    );
    
    // Variable validators
    m.def("check_variable_descriptors_length", &check_variable_descriptors_length,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that descriptors length is 0 or equals count.
            
            Fields: [] (uses: descriptors, count)
            Literals: []
        )pbdoc"
    );
    
    m.def("check_variable_bounds_ordering", &check_variable_bounds_ordering,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that lower_bounds <= upper_bounds element-wise.

            Fields: [] (uses: lower_bounds, upper_bounds)
            Literals: []
        )pbdoc"
    );

    m.def("check_lognormal_uncertain_bounds_ordering", &check_lognormal_uncertain_bounds_ordering,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate bounds ordering for lognormal_uncertain using effective bounds.
            Effective lower = user lower_bounds if provided, else 0 (lognormal natural lower).

            Fields: [] (uses: lower_bounds, upper_bounds)
            Literals: []
        )pbdoc"
    );

    m.def("check_linear_inequality_bounds_ordering", &check_linear_inequality_bounds_ordering,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate linear inequality bounds ordering.
            
            Fields: [] (uses: linear_inequality_lower_bounds, linear_inequality_upper_bounds)
            Literals: []
        )pbdoc"
    );
    
    m.def("check_all_variable_descriptors_unique", &check_all_variable_descriptors_unique,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Check that all variable descriptors are unique across all variable types.
            
            Applied to VariablesConfig.
            
            Fields: []
            Literals: []
        )pbdoc"
    );
    
    m.def("check_adjacency_matrix", &check_adjacency_matrix,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate adjacency_matrix length and contents for categorical set variables.
            
            Fields: [adjacency_matrix_path, flags_path, elements_per_variable_path,
                     elements_path, count_path]
              - flags_path may be "" to indicate all variables are categorical
            Literals: []
        )pbdoc"
    );
    
    m.def("check_set_elements_ordering", &check_set_elements_ordering,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that elements are strictly increasing within each variable's subset.
            
            Fields: [elements_per_variable, elements, count]
            Literals: []
        )pbdoc"
    );
    
    m.def("default_set_probabilities", &default_set_probabilities,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Default or normalize set_probabilities for discrete uncertain set variables.
            
            Fields: [set_probabilities, elements_per_variable, elements, count]
            Literals: []
        )pbdoc"
    );
    
    // ========================================================================
    // Registry for dispatch by name
    // ========================================================================
    
    py::class_<ValidatorRegistry>(m, "ValidatorRegistry",
        R"pbdoc(
            Registry for looking up and executing validators by name.
            
            Used by the DSL reader to dispatch validation based on JSON schema's
            x-model-validations entries.
        )pbdoc")
        .def_static("instance", &ValidatorRegistry::instance,
            py::return_value_policy::reference,
            "Get the singleton registry instance")
        .def("has_validator", &ValidatorRegistry::has_validator,
            py::arg("name"),
            "Check if a validator is registered")
        .def("validate", &ValidatorRegistry::validate,
            py::arg("instance"),
            py::arg("rule_name"),
            py::arg("fields"),
            py::arg("literals"),
            py::arg("context"),
            R"pbdoc(
                Execute a validator by name.
                
                Args:
                    instance: The model instance as a dict
                    rule_name: The validator name (validationRuleName)
                    fields: Field names (validationFields)
                    literals: Literal values (validationLiterals)
                    context: Validation context (validationContext)
                    
                Returns:
                    Dict of mutations to apply
            )pbdoc")
        .def("validate_all", &ValidatorRegistry::validate_all,
            py::arg("instance"),
            py::arg("validations"),
            R"pbdoc(
                Execute all validations from a schema's x-model-validations array.
                
                Args:
                    instance: The model instance as a dict
                    validations: The x-model-validations array from JSON schema
                    
                Returns:
                    The mutated instance dict
            )pbdoc");
    
    // Convenience function for direct registry access
    m.def("validate", 
        [](const json& instance, const std::string& rule_name,
           const std::vector<std::string>& fields, const json& literals,
           const std::string& context) {
            return ValidatorRegistry::instance().validate(
                instance, rule_name, fields, literals, context);
        },
        py::arg("instance"),
        py::arg("rule_name"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Execute a validator by name using the global registry.
            
            Convenience function equivalent to:
                ValidatorRegistry.instance().validate(...)
        )pbdoc"
    );
    
    m.def("validate_all",
        [](json instance, const json& validations) {
            return ValidatorRegistry::instance().validate_all(
                std::move(instance), validations);
        },
        py::arg("instance"),
        py::arg("validations"),
        R"pbdoc(
            Execute all validations from a schema's x-model-validations array.
            
            Convenience function equivalent to:
                ValidatorRegistry.instance().validate_all(...)
        )pbdoc"
    );
    
    m.def("uncertain_correlation_matrix_size", &uncertain_correlation_matrix_size,
        py::arg("instance"), py::arg("fields"), py::arg("literals"), py::arg("context"),
        "Validate uncertain_correlation_matrix length equals n^2 for continuous aleatory uncertain variables");

    m.def("check_initial_point_in_bounds", &check_initial_point_in_bounds,
        py::arg("instance"),
        py::arg("fields"),
        py::arg("literals"),
        py::arg("context"),
        R"pbdoc(
            Validate that every user-provided initial_point/initial_state element
            lies within effective bounds from the ComputedFieldRegistry.

            fields[0]   = ip_field name ("initial_point" or "initial_state")
            literals[0] = lower bounds function name (string; null/"" skips lower check)
            literals[1] = lower bounds args (dict or null for no-args function)
            literals[2] = upper bounds function name (string; null/"" skips upper check)
            literals[3] = upper bounds args (dict or null for no-args function)

            For an unbounded side (±inf, INT32_MIN/MAX) the check passes trivially.
            Boundary values (equal to a bound) are valid.
        )pbdoc"
    );


    // ========================================================================
    // Computed Field Registry
    // ========================================================================

    py::class_<ComputedFieldRegistry>(m, "ComputedFieldRegistry",
        R"pbdoc(
            Registry for computed field functions (both no-args and args variants).

            Used by the DSL reader to compute derived fields based on JSON schema's
            x-computed-fields entries.  When a schema entry carries "args", pass
            them to compute(); otherwise call compute() without args.
        )pbdoc")
        .def_static("instance", &ComputedFieldRegistry::instance,
            py::return_value_policy::reference,
            "Get the singleton registry instance")
        .def("has_function", &ComputedFieldRegistry::has_function,
            py::arg("name"),
            "Check if a function is registered (either variant)")
        .def("compute",
            [](const ComputedFieldRegistry& self, const json& instance,
               const std::string& function_name, py::object args_py) {
                if (args_py.is_none())
                    return self.compute(instance, function_name);
                json args = args_py.cast<json>();
                return self.compute(instance, function_name, args);
            },
            py::arg("instance"),
            py::arg("function_name"),
            py::arg("args") = py::none(),
            R"pbdoc(
                Compute a field by function name.

                Args:
                    instance: The model instance as a dict
                    function_name: The function name (from x-computed-field)
                    args: Optional dict of args for generic functions

                Returns:
                    The computed field value
            )pbdoc");

    // Convenience function for computed field registry
    m.def("compute",
        [](const json& instance, const std::string& function_name, py::object args_py) {
            if (args_py.is_none())
                return ComputedFieldRegistry::instance().compute(instance, function_name);
            json args = args_py.cast<json>();
            return ComputedFieldRegistry::instance().compute(instance, function_name, args);
        },
        py::arg("instance"),
        py::arg("function_name"),
        py::arg("args") = py::none(),
        R"pbdoc(
            Compute a field by function name using the global registry.

            Convenience function equivalent to:
                ComputedFieldRegistry.instance().compute(...)
        )pbdoc"
    );
    
    // Version info
    m.attr("__version__") = "0.3.0";
}
