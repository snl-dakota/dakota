// test_json_required_fields.cpp
// C++ unit tests for JSON required-field enforcement in the validation path.
//
// Covers:
//   Suite 1  - JsonRequiredFieldsWholeFile  (api_mode=false, all required fields enforced)
//   Suite 2  - JsonRequiredFieldsPerBlock   (api_mode=true, pointer fields relaxed)
//   Suite 3  - JsonRequiredFieldsRegression (existing JSON test files still pass)
//   Suite 4  - JsonPointerGroupUnion        (pointer-group and pointer-union API-mode relaxation)
//   Suite 5  - JsonStructure                (item types, union consts, one alternative)
//   Suite 6  - JsonSchema                   (flags, union values, bounds, required fields)
//   Suite 7  - IntegerValues                (whole-number floats in integer fields, both inputs)
//   Suite 9  - ComputedFieldsAfterValidation (malformed array inputs give errors, not SIGABRT)
//   Suite 10 - UniqueVariableDescriptors    (duplicate descriptors rejected; user-user and user-generated)
//   Suite 12 - ComputeFieldsOption          (compute_fields=false omits computed fields; validation intact)

#include <gtest/gtest.h>
#include <dakota_input_reader.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <string>
#include <vector>

using json = nlohmann::json;

// ============================================================================
// Helpers
// ============================================================================

namespace {

// Returns true if any error string contains the given substring.
bool any_error_contains(const std::vector<std::string>& errors,
                        const std::string& substr)
{
    for (const auto& e : errors) {
        if (e.find(substr) != std::string::npos) return true;
    }
    return false;
}

// Verbatim content of dakota_uq_textbook_lhs_json.json embedded as a raw
// string literal.  This is a known-good whole-file document; whole-file tests
// mutate copies of it.  Embedding avoids any filesystem path dependency.
// MAINTAINER: keep in sync with source/test/dakota_uq_textbook_lhs_json.json
constexpr const char* k_lhs_json = R"json(
{
  "environment": {
    "graphics": true
  },
  "interface": [
    {
      "analysis_drivers": {
        "drivers": [
          "text_book"
        ],
        "interface_type": {
          "system": {}
        }
      },
      "concurrency": {
        "asynchronous": {
          "evaluation_concurrency": 5
        }
      }
    }
  ],
  "method": [
    {
      "sampling": {
        "distribution": {
          "complementary": true
        },
        "response_levels": {
          "values": [
            360000000000.0,
            400000000000.0,
            440000000000.0,
            60000.0,
            65000.0,
            70000.0,
            350000.0,
            400000.0,
            450000.0
          ]
        },
        "samples": 100,
        "seed": 1
      }
    }
  ],
  "responses": [
    {
      "gradient_type": {
        "no_gradients": true
      },
      "hessian_type": {
        "no_hessians": true
      },
      "response_type": {
        "response_functions": {
          "count": 3
        }
      }
    }
  ],
  "variables": [
    {
      "histogram_bin_uncertain": {
        "abscissas": [
          5.0, 8.0, 10.0, 0.1, 0.2, 0.3, 0.4
        ],
        "count": 2,
        "density": {
          "counts": [
            17.0, 21.0, 0.0, 12.0, 24.0, 12.0, 0.0
          ]
        },
        "descriptors": [ "TF1h", "TF2h" ],
        "pairs_per_variable": [ 3, 4 ]
      },
      "histogram_point_uncertain": {
        "real": {
          "abscissas": [ 3.0, 4.0 ],
          "count": 1,
          "counts": [ 1.0, 1.0 ],
          "descriptors": [ "TF3h" ],
          "pairs_per_variable": [ 2 ]
        }
      },
      "normal_uncertain": {
        "count": 2,
        "descriptors": [ "TF1n", "TF2n" ],
        "means": [ 248.89, 593.33 ],
        "std_deviations": [ 12.4, 29.7 ]
      },
      "uniform_uncertain": {
        "count": 2,
        "descriptors": [ "TF1u", "TF2u" ],
        "lower_bounds": [ 199.3, 474.63 ],
        "upper_bounds": [ 298.5, 712.0 ]
      },
      "weibull_uncertain": {
        "alphas": [ 12.0, 30.0 ],
        "betas":  [ 250.0, 590.0 ],
        "count": 2,
        "descriptors": [ "TF1w", "TF2w" ]
      }
    }
  ]
}
)json";

json base_doc() { return json::parse(k_lhs_json); }

} // anonymous namespace

// ============================================================================
// Suite 1: JsonRequiredFieldsWholeFile
// api_mode=false — all required fields (including pointers) are enforced.
// ============================================================================

// 1.1  Removing a required non-pointer field must produce an error that
//      mentions "Missing required" and the field name.
TEST(JsonRequiredFieldsWholeFile, MissingRequiredNonPointerField)
{
    auto doc = base_doc();
    // Remove the required 'drivers' field from AnalysisDrivers
    doc["interface"][0]["analysis_drivers"].erase("drivers");

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    EXPECT_FALSE(ok);
    EXPECT_TRUE(any_error_contains(errors, "Missing required"))
        << "Expected 'Missing required' in errors";
    EXPECT_TRUE(any_error_contains(errors, "drivers"))
        << "Expected field name 'drivers' in errors";
}

// 1.2  A required pointer field must also error in whole-file mode.
//      ActiveSubspaceConfig requires truth_model_pointer.
TEST(JsonRequiredFieldsWholeFile, MissingRequiredPointerFieldErrors)
{
    auto doc = base_doc();
    // Replace the model block with active_subspace that omits truth_model_pointer
    doc["model"] = json::array({
        {{"active_subspace", {{"initial_samples", 100}}}}
    });

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    EXPECT_FALSE(ok);
    EXPECT_TRUE(any_error_contains(errors, "truth_model_pointer"))
        << "Expected 'truth_model_pointer' in errors; errors: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// 1.3  A minimal document with all required fields present must pass.
TEST(JsonRequiredFieldsWholeFile, AllRequiredFieldsPresent)
{
    auto doc = base_doc();
    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    EXPECT_TRUE(ok)
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// ============================================================================
// Suite 2: JsonRequiredFieldsPerBlock
// api_mode=true (per-block entry points) — pointer fields relaxed,
// non-pointer required fields still enforced.
// ============================================================================

// 2.1  Omitting a required pointer field in a per-block call must succeed.
//      ActiveSubspaceConfig requires truth_model_pointer (a block pointer).
TEST(JsonRequiredFieldsPerBlock, MissingRequiredPointerOkInApiMode)
{
    json input = {
        {"active_subspace", {
            {"initial_samples", 100}
        }}
    };
    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_model_block_json_to_json(input, output, errors);

    EXPECT_TRUE(ok)
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 2.2  Omitting a required non-pointer field in a per-block call must error.
//      BetaUncertain requires count, alphas, betas, lower_bounds, upper_bounds.
TEST(JsonRequiredFieldsPerBlock, MissingRequiredNonPointerErrorsInApiMode)
{
    json input = {
        {"beta_uncertain", {
            {"count", 2},
            // "alphas" intentionally omitted
            {"betas",        {1.0, 1.0}},
            {"lower_bounds", {0.0, 0.0}},
            {"upper_bounds", {1.0, 1.0}}
        }}
    };
    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_variables_block_json_to_json(input, output, errors);

    EXPECT_FALSE(ok);
    EXPECT_TRUE(any_error_contains(errors, "alphas"))
        << "Expected 'alphas' in errors; errors: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// 2.3  When both a required pointer and a required non-pointer are absent,
//      all pointer-related fields are relaxed in API mode.
//      SurrogateBasedLocalConfig requires model_pointer (block_pointer) and
//      sub_method (pointer_union); both are relaxed, so the block validates ok.
TEST(JsonRequiredFieldsPerBlock, MixedPointerAndNonPointerOnlyNonPointerErrors)
{
    json input = {
        {"surrogate_based_local", json::object()}
    };
    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_method_block_json_to_json(input, output, errors);

    // Both model_pointer (block_pointer) and sub_method (pointer_union) are
    // required fields of SurrogateBasedLocalConfig; both are relaxed in
    // API mode, so there should be no errors.
    EXPECT_TRUE(ok)
        << "All required fields are pointer-type and should be relaxed; "
        << "errors: " << (errors.empty() ? "(none)" : errors[0]);
    EXPECT_FALSE(any_error_contains(errors, "model_pointer"))
        << "model_pointer (block_pointer) should be skipped in API mode";
    EXPECT_FALSE(any_error_contains(errors, "sub_method"))
        << "sub_method (pointer_union) should be skipped in API mode";
}

// 2.4  A fully specified per-block payload must succeed.
TEST(JsonRequiredFieldsPerBlock, PerBlockAllRequiredPresent)
{
    json input = {
        {"analysis_drivers", {
            {"drivers", {"text_book"}},
            {"interface_type", {{"direct", json::object()}}}
        }}
    };
    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_interface_block_json_to_json(input, output, errors);

    EXPECT_TRUE(ok)
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// ============================================================================
// Suite 3: JsonRequiredFieldsRegression
// Existing JSON test files must still pass validation after this change.
// ============================================================================

TEST(JsonRequiredFieldsRegression, ExistingJsonTestFiles)
{
    // Embed the three regression documents inline so no filesystem path is
    // needed.  Content matches source/test/dakota_uq_textbook_*.json and
    // source/test/dakota_var_views_opt_discrete_json.json verbatim.

    // Already covered by Suite 1 tests; repeated here to confirm pass.
    const char* sop_lhs_json = R"json(
{"environment":{"top_method_pointer":"PSTUDY"},"interface":[{"analysis_drivers":{"drivers":["text_book"],"interface_type":{"direct":{}}},"deactivate":{"evaluation_cache":true,"restart_file":true},"id_interface":"ALEAT_I"}],"method":[{"sampling":{"id_method":"PSTUDY","model_pointer":"PS_M","samples":10,"seed":12347}},{"sampling":{"distribution":{"complementary":true},"id_method":"ALEATORY","model_pointer":"ALEAT_M","response_levels":{"compute":{"statistic":{"reliabilities":true}},"num_response_levels":[0,1,1],"values":[10000.0,10000.0]},"samples":50,"seed":12347}}],"model":[{"nested":{"id_model":"PS_M","responses_pointer":"PS_R","sub_method_pointer":{"pointer":"ALEATORY","primary_response_mapping":[1.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0],"primary_variable_mapping":["X1","X3"],"secondary_response_mapping":[0.0,0.0,0.0,0.0,1.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,1.0],"secondary_variable_mapping":["mean","mean"]},"variables_pointer":"PS_V"}},{"single":{"id_model":"ALEAT_M","interface_pointer":"ALEAT_I","responses_pointer":"ALEAT_R","variables_pointer":"ALEAT_V"}}],"responses":[{"descriptors":["mean_f1","ccdf_beta_f2","ccdf_beta_f3"],"gradient_type":{"no_gradients":true},"hessian_type":{"no_hessians":true},"id_responses":"PS_R","response_type":{"objective_functions":{"count":1,"nonlinear_inequality_constraints":{"count":2}}}},{"gradient_type":{"no_gradients":true},"hessian_type":{"no_hessians":true},"id_responses":"ALEAT_R","response_type":{"response_functions":{"count":3}}}],"variables":[{"active":{"all":true},"histogram_point_uncertain":{"real":{"abscissas":[50.0,60.0,70.0,80.0,90.0,30.0,40.0,50.0,60.0,70.0],"count":2,"counts":[10.0,20.0,30.0,20.0,10.0,10.0,20.0,30.0,20.0,10.0],"descriptors":["X1_mean","X3_mean"]}},"id_variables":"PS_V"},{"id_variables":"ALEAT_V","normal_uncertain":{"count":4,"descriptors":["X1","X2","X3","X4"],"means":[40.0,30.0,20.0,10.0],"std_deviations":[8.0,6.0,4.0,2.0]}}]}
)json";

    const char* discrete_json = R"json(
{"interface":[{"analysis_drivers":{"drivers":["text_book"],"interface_type":{"direct":{}}}}],"method":[{"soga":{"max_function_evaluations":5000,"seed":34785}}],"responses":[{"gradient_type":{"no_gradients":true},"hessian_type":{"no_hessians":true},"response_type":{"objective_functions":{"count":1,"nonlinear_inequality_constraints":{"count":2}}}}],"variables":[{"active":{"all":true},"binomial_uncertain":{"count":1,"descriptors":["x4"],"num_trials":[10],"probability_per_trial":[0.3]},"discrete_design_range":{"count":1,"descriptors":["x1"],"initial_point":[3],"lower_bounds":[0],"upper_bounds":[6]},"discrete_design_set":{"integer":{"count":1,"descriptors":["x2"],"elements":[2,4,6,8,10],"initial_point":[6]},"real":{"count":1,"descriptors":["x3"],"elements":[1.0,3.0,5.0,7.0,9.0],"initial_point":[5.0]}},"discrete_interval_uncertain":{"count":1,"descriptors":["x5"],"interval_probabilities":[0.5,0.5],"lower_bounds":[0,3],"num_intervals":[2],"upper_bounds":[3,6]},"discrete_state_range":{"count":1,"descriptors":["x8"],"initial_state":[3],"lower_bounds":[0],"upper_bounds":[6]},"discrete_state_set":{"integer":{"count":1,"descriptors":["x9"],"elements":[2,4,6,8,10],"initial_state":[6]},"real":{"count":1,"descriptors":["x10"],"elements":[1.0,3.0,5.0,7.0,9.0],"initial_state":[5.0]}},"discrete_uncertain_set":{"integer":{"count":1,"descriptors":["x6"],"elements":[2,4,6,8,10],"set_probabilities":[0.2,0.2,0.2,0.2,0.2]},"real":{"count":1,"descriptors":["x7"],"elements":[1.0,3.0,5.0,7.0,9.0],"set_probabilities":[0.2,0.2,0.2,0.2,0.2]}}}]}
)json";

    const std::vector<std::pair<const char*, const char*>> cases = {
        {"lhs",      k_lhs_json   },
        {"sop_lhs",  sop_lhs_json },
        {"discrete", discrete_json},
    };

    for (const auto& [name, raw] : cases) {
        json doc = json::parse(raw);
        json output;
        std::vector<std::string> errors;
        bool ok = dakota::validate_json_input_to_json(doc, output, errors);
        EXPECT_TRUE(ok)
            << name << " failed: "
            << (errors.empty() ? "(no detail)" : errors[0]);
    }
}

// ============================================================================
// Suite 4: JsonPointerGroupUnion
// Pointer-group and pointer-union relaxation in API mode (api_mode=true).
// ============================================================================

// 4.1  Pointer-group field (sub_method_pointer on NestedConfig) omitted in
//      API mode must succeed.  sub_method_pointer is annotated pointer_group
//      in the JSON schema, so the per-block entry point skips it.
TEST(JsonPointerGroupUnion, PointerGroupSkippedInApiMode)
{
    // nested model without sub_method_pointer
    json input = {
        {"nested", {
            {"id_model",           "my_model"},
            {"variables_pointer",  "my_vars"},
            {"responses_pointer",  "my_resp"}
        }}
    };
    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_model_block_json_to_json(input, output, errors);

    EXPECT_TRUE(ok)
        << "pointer_group sub_method_pointer should be relaxed in API mode; "
        << "errors: " << (errors.empty() ? "(none)" : errors[0]);
    EXPECT_FALSE(any_error_contains(errors, "sub_method_pointer"))
        << "sub_method_pointer should not appear in errors";
}

// 4.2  Pointer-group field (sub_method_pointer on NestedConfig) omitted in
//      whole-file mode must produce an error.
TEST(JsonPointerGroupUnion, PointerGroupEnforcedInWholeFileMode)
{
    auto doc = base_doc();
    // Insert a nested model block without sub_method_pointer
    doc["model"] = json::array({
        {{"nested", {
            {"variables_pointer", "PS_V"},
            {"responses_pointer", "PS_R"}
        }}}
    });

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    EXPECT_FALSE(ok);
    EXPECT_TRUE(any_error_contains(errors, "sub_method_pointer"))
        << "Expected 'sub_method_pointer' in whole-file mode errors; errors: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// 4.3  Pointer-union field (sub_method on EmbeddedConfig) omitted in API
//      mode must succeed.  sub_method on SurrogateBasedLocalConfig is
//      annotated pointer_union in the JSON schema, so the per-block entry
//      point skips it.  surrogate_based_local is used because it is a direct
//      top-level method selector (unlike 'embedded', which is nested under
//      the 'hybrid' selector).
TEST(JsonPointerGroupUnion, PointerUnionSkippedInApiMode)
{
    // surrogate_based_local method without sub_method (or model_pointer)
    json input = {
        {"surrogate_based_local", json::object()}
    };
    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_method_block_json_to_json(input, output, errors);

    EXPECT_TRUE(ok)
        << "pointer_union sub_method should be relaxed in API mode; "
        << "errors: " << (errors.empty() ? "(none)" : errors[0]);
    EXPECT_FALSE(any_error_contains(errors, "sub_method"))
        << "sub_method should not appear in errors in API mode";
}

// 4.4  Pointer-union field (sub_method on SurrogateBasedLocalConfig) omitted
//      in whole-file mode must produce an error.
TEST(JsonPointerGroupUnion, PointerUnionEnforcedInWholeFileMode)
{
    auto doc = base_doc();
    // Insert a surrogate_based_local method block without sub_method.
    // In whole-file mode all required fields are enforced, so sub_method
    // (pointer_union) must be present.  model_pointer, also required, is
    // given so that the missing sub_method is the only error.
    doc["method"] = json::array({
        {{"surrogate_based_local", {{"model_pointer", "M"}}}}
    });

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    EXPECT_FALSE(ok);
    EXPECT_TRUE(any_error_contains(errors, "sub_method"))
        << "Expected 'sub_method' in whole-file mode errors; errors: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// ============================================================================
// Suite 5: JsonStructure
// Schema structure that the validator enforces: array element types, const
// values of union members, and one alternative per union / method entry.
// ============================================================================

// 5.1  Array elements must have the schema's item type.
TEST(JsonStructure, ArrayItemTypeChecked)
{
    auto doc = base_doc();
    doc["interface"][0]["analysis_drivers"]["drivers"] = json::array({42});

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    EXPECT_FALSE(ok);
    EXPECT_TRUE(any_error_contains(errors, "'drivers' must contain only string values"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 5.2  Integer arrays accept whole-number floats (coerced to integers).
TEST(JsonStructure, IntegerArrayAcceptsWholeNumberFloats)
{
    auto doc = base_doc();
    doc["variables"][0]["histogram_bin_uncertain"]["pairs_per_variable"] =
        json::array({3.0, 4.0});

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    EXPECT_TRUE(ok) << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 5.3  A boolean union member must have its const value.
TEST(JsonStructure, UnionMemberConstChecked)
{
    auto doc = base_doc();
    doc["responses"][0]["gradient_type"]["no_gradients"] = false;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    EXPECT_FALSE(ok);
    EXPECT_TRUE(any_error_contains(errors, "'no_gradients'"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 5.4  Two alternatives of one union may not be combined.
TEST(JsonStructure, UnionAlternativesExclusive)
{
    auto doc = base_doc();
    doc["responses"][0]["gradient_type"]["analytic_gradients"] = true;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    EXPECT_FALSE(ok);
    EXPECT_TRUE(any_error_contains(errors, "are alternatives"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 5.5  A method entry names exactly one method, whole-file and per-block.
TEST(JsonStructure, MethodEntryNamesOneType)
{
    auto doc = base_doc();
    doc["method"][0]["optpp_q_newton"] = json::object();

    json output;
    std::vector<std::string> errors;
    EXPECT_FALSE(dakota::validate_json_input_to_json(doc, output, errors));
    EXPECT_TRUE(any_error_contains(errors, "multiple types provided"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);

    errors.clear();
    EXPECT_FALSE(dakota::validate_method_block_json_to_json(doc["method"][0], output, errors));
    EXPECT_TRUE(any_error_contains(errors, "multiple types provided"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 5.6  Non-finite strings in a union member's float array are accepted and
//      coerced, as the parser's own JSON output writes them.
TEST(JsonStructure, UnionMemberNonFiniteFloatsAccepted)
{
    auto doc = base_doc();
    doc["interface"][0]["failure_capture"] = {{"recover", json::array({"nan", "inf"})}};

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    ASSERT_TRUE(ok) << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
    const auto& recover = output["interface"][0]["failure_capture"]["recover"];
    ASSERT_EQ(recover.size(), 2u);
    EXPECT_TRUE(recover[0].is_number_float() && std::isnan(recover[0].get<double>()));
    EXPECT_TRUE(recover[1].is_number_float() && std::isinf(recover[1].get<double>()));
}

// ============================================================================
// Suite 6: JsonSchema
// JSON input is checked against the schema before default expansion: flags
// are true, a union value names one alternative, numeric bounds hold for
// union members too, and required fields are reported with their JSON path.
// ============================================================================

namespace {

// Free-form input with a Gaussian process surrogate; NUGGET is replaced.
const std::string k_gp_input = R"(
environment
method
  pof_darts
    model_pointer = 'SURR'
    build_samples = 100
    seed = 8493
    response_levels = -0.9 -0.8 -0.5
model
  id_model = 'SURR'
  global_surrogate
    truth_model_pointer = 'TRUTH'
    reuse_samples all
    gaussian_process
      surfpack
        nugget = NUGGET
model
  single
    id_model = 'TRUTH'
variables
  active all
  uniform_uncertain = 2
    lower_bounds = -2.0 -2.0
    upper_bounds = 2.0 2.0
interface
  direct
    analysis_driver = 'smooth_herbie'
responses
  objective_functions = 1
  no_gradients
  no_hessians
)";

std::string gp_input(const std::string& nugget) {
    std::string input = k_gp_input;
    input.replace(input.find("NUGGET"), 6, nugget);
    return input;
}

json gp_model_block(double nugget) {
    return {{"global_surrogate", {
        {"type", {{"gaussian_process", {
            {"gp_implementation", {{"surfpack", {{"nugget", {{"nugget", nugget}}}}}}}}}}},
        {"build_data", {{"truth_model_pointer", "TRUTH"}}}}}};
}

} // namespace

// 6.1  A flag is true; {} is rejected, whole-file and per-block.
TEST(JsonSchema, FlagRejectsEmptyObject)
{
    auto doc = base_doc();
    doc["responses"][0]["gradient_type"]["no_gradients"] = json::object();

    json output;
    std::vector<std::string> errors;
    EXPECT_FALSE(dakota::validate_json_input_to_json(doc, output, errors));
    EXPECT_TRUE(any_error_contains(errors, "Field 'no_gradients'"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);

    errors.clear();
    EXPECT_FALSE(dakota::validate_responses_block_json_to_json(doc["responses"][0], output, errors));
    EXPECT_TRUE(any_error_contains(errors, "Field 'no_gradients'"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 6.2  A union value must name an alternative.
TEST(JsonSchema, UnionValueNamesAlternative)
{
    auto doc = base_doc();
    doc["responses"][0]["gradient_type"] = json::object();

    json output;
    std::vector<std::string> errors;
    EXPECT_FALSE(dakota::validate_json_input_to_json(doc, output, errors));
    EXPECT_TRUE(any_error_contains(errors, "responses[0].gradient_type: specify one of"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 6.3  A method entry must name a method.
TEST(JsonSchema, MethodEntryNotEmpty)
{
    auto doc = base_doc();
    doc["method"][0] = json::object();

    json output;
    std::vector<std::string> errors;
    EXPECT_FALSE(dakota::validate_json_input_to_json(doc, output, errors));
    EXPECT_TRUE(any_error_contains(errors, "method[0]: no type provided"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 6.4  Required fields are checked before default expansion and reported
//      with the block index.
TEST(JsonSchema, MissingRequiredReportedWithPath)
{
    auto doc = base_doc();
    doc["interface"][0]["analysis_drivers"].erase("drivers");

    json output;
    std::vector<std::string> errors;
    EXPECT_FALSE(dakota::validate_json_input_to_json(doc, output, errors));
    EXPECT_TRUE(any_error_contains(
        errors, "interface[0].analysis_drivers: Missing required field(s): 'drivers'"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 6.5  The bound of a union member (nugget > 0) holds for JSON input.
TEST(JsonSchema, UnionMemberBoundCheckedJson)
{
    json output;
    std::vector<std::string> errors;
    EXPECT_TRUE(dakota::validate_model_block_json_to_json(gp_model_block(0.5), output, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);

    errors.clear();
    EXPECT_FALSE(dakota::validate_model_block_json_to_json(gp_model_block(-1.0), output, errors));
    EXPECT_TRUE(any_error_contains(errors, "'nugget' value -1.000000 violates constraint: must be > 0"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 6.6  The same bound holds for free-form input.
TEST(JsonSchema, UnionMemberBoundCheckedFreeform)
{
    json output;
    std::vector<std::string> errors;
    EXPECT_TRUE(dakota::read_freeform_input_string_to_json(gp_input("0.5"), output, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);

    errors.clear();
    EXPECT_FALSE(dakota::read_freeform_input_string_to_json(gp_input("-1.0"), output, errors));
    EXPECT_TRUE(any_error_contains(errors, "'nugget' value -1.000000 violates constraint: must be > 0"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// 6.7  A union that also allows the keyword without an alternative
//      (cross_validation) accepts {} there, and still rejects unknown keys.
TEST(JsonSchema, OpenUnionAcceptsEmptyObject)
{
    auto model = gp_model_block(0.5);
    model["global_surrogate"]["metrics"] = {
        {"metrics", json::array({"root_mean_squared"})},
        {"cross_validation", json::object()}};

    json output;
    std::vector<std::string> errors;
    EXPECT_TRUE(dakota::validate_model_block_json_to_json(model, output, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);

    model["global_surrogate"]["metrics"]["cross_validation"] = {{"bogus", 1}};
    errors.clear();
    EXPECT_FALSE(dakota::validate_model_block_json_to_json(model, output, errors));
    EXPECT_TRUE(any_error_contains(errors, "unexpected property 'bogus'"))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
}

// ============================================================================
// Suite 7: IntegerValues
// An integer field takes a number exactly when it is a whole number in the
// int64 range, in JSON and free-form input alike; it is stored as an integer.
// ============================================================================

namespace {

json polynomial_model_block(const json& basis_order) {
    return {{"global_surrogate", {
        {"type", {{"polynomial", {{"order", {{"basis_order", basis_order}}}}}}},
        {"build_data", {{"truth_model_pointer", "TRUTH"}}}}}};
}

std::string gp_input_with_build_samples(const std::string& value) {
    std::string input = gp_input("0.5");
    const std::string from = "build_samples = 100";
    input.replace(input.find(from), from.size(), "build_samples = " + value);
    return input;
}

} // namespace

// 7.1  JSON: a whole-number float is accepted and stored as an integer.
TEST(IntegerValues, JsonWholeNumberFloatAccepted)
{
    json expected;
    std::vector<std::string> errors;
    ASSERT_TRUE(dakota::validate_json_input_to_json(base_doc(), expected, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);

    for (const json& samples : {json(100.0), json(1e2)}) {
        auto doc = base_doc();
        doc["method"][0]["sampling"]["samples"] = samples;
        json output;
        errors.clear();
        ASSERT_TRUE(dakota::validate_json_input_to_json(doc, output, errors))
            << samples.dump() << ": " << (errors.empty() ? "(none)" : errors[0]);
        EXPECT_TRUE(output["method"][0]["sampling"]["samples"].is_number_integer());
        EXPECT_EQ(output, expected) << samples.dump();
    }

    json integer_member, float_member;
    errors.clear();
    ASSERT_TRUE(dakota::validate_model_block_json_to_json(polynomial_model_block(2),
                                                          integer_member, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
    ASSERT_TRUE(dakota::validate_model_block_json_to_json(polynomial_model_block(2.0),
                                                          float_member, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
    EXPECT_EQ(float_member, integer_member);
}

// 7.2  JSON: a number that is not a whole number in the int64 range is
//      rejected.
TEST(IntegerValues, JsonNonIntegerRejected)
{
    for (const json& samples : {json(100.5), json(1e19), json("inf"), json("nan")}) {
        auto doc = base_doc();
        doc["method"][0]["sampling"]["samples"] = samples;
        json output;
        std::vector<std::string> errors;
        EXPECT_FALSE(dakota::validate_json_input_to_json(doc, output, errors)) << samples.dump();
        EXPECT_TRUE(any_error_contains(errors, "'samples'"))
            << samples.dump() << ": " << (errors.empty() ? "(none)" : errors[0]);
    }
}

// 7.3  Free-form: a whole number written as a real keeps its value; any
//      other real is rejected rather than truncated.
TEST(IntegerValues, FreeformRealForIntegerField)
{
    json expected;
    std::vector<std::string> errors;
    ASSERT_TRUE(dakota::read_freeform_input_string_to_json(gp_input_with_build_samples("100"),
                                                           expected, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);

    for (const std::string value : {"100.0", "1e2", "1.E2"}) {
        json output;
        errors.clear();
        EXPECT_TRUE(dakota::read_freeform_input_string_to_json(
            gp_input_with_build_samples(value), output, errors))
            << value << ": " << (errors.empty() ? "(none)" : errors[0]);
        EXPECT_EQ(output, expected) << value;
    }
    for (const std::string value : {"100.5", "2.999", "-0.5", "1e20"}) {
        json output;
        errors.clear();
        EXPECT_FALSE(dakota::read_freeform_input_string_to_json(
            gp_input_with_build_samples(value), output, errors))
            << value << " was accepted as " << output["method"][0]["pof_darts"]["build_samples"];
        EXPECT_TRUE(any_error_contains(errors, "build_samples"))
            << value << ": " << (errors.empty() ? "(none)" : errors[0]);
    }
}

// 7.4  JSON: integer array elements follow the same rule; whole-number
//      floats become integers, others (including values beyond int64) are
//      rejected.
TEST(IntegerValues, JsonIntegerArrayElements)
{
    json expected;
    std::vector<std::string> errors;
    ASSERT_TRUE(dakota::validate_json_input_to_json(base_doc(), expected, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);

    auto doc = base_doc();
    doc["variables"][0]["histogram_bin_uncertain"]["pairs_per_variable"] = json::array({3.0, 4});
    json output;
    errors.clear();
    ASSERT_TRUE(dakota::validate_json_input_to_json(doc, output, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
    EXPECT_TRUE(output["variables"][0]["histogram_bin_uncertain"]["pairs_per_variable"][0]
                    .is_number_integer());
    EXPECT_EQ(output, expected);

    for (const json& bad : {json(3.5), json(1e20), json(9223372036854775808.0)}) {
        doc = base_doc();
        doc["variables"][0]["histogram_bin_uncertain"]["pairs_per_variable"] =
            json::array({3, bad});
        errors.clear();
        EXPECT_FALSE(dakota::validate_json_input_to_json(doc, output, errors)) << bad.dump();
        EXPECT_TRUE(any_error_contains(errors, "'pairs_per_variable' must contain only integer values"))
            << bad.dump() << ": " << (errors.empty() ? "(none)" : errors[0]);
    }
}

// 7.5  Free-form: integer lists follow the same rule.
TEST(IntegerValues, FreeformRealInIntegerList)
{
    const std::string input = R"(
environment
method
  sampling
    samples = 10
variables
  discrete_design_set
    integer = 2
      elements_per_variable = PER_VARIABLE
      elements = 1 2 3 4
interface
  analysis_drivers = 'text_book'
    direct
responses
  response_functions = 1
  no_gradients
  no_hessians
)";
    auto with = [&](const std::string& value) {
        std::string text = input;
        text.replace(text.find("PER_VARIABLE"), 12, value);
        return text;
    };

    json expected, output;
    std::vector<std::string> errors;
    ASSERT_TRUE(dakota::read_freeform_input_string_to_json(with("2 2"), expected, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
    errors.clear();
    EXPECT_TRUE(dakota::read_freeform_input_string_to_json(with("2.0 2"), output, errors))
        << "Errors: " << (errors.empty() ? "(none)" : errors[0]);
    EXPECT_EQ(output, expected);

    for (const std::string value : {"1.5 2.5", "2*1.5"}) {
        errors.clear();
        EXPECT_FALSE(dakota::read_freeform_input_string_to_json(with(value), output, errors))
            << value;
        EXPECT_TRUE(any_error_contains(errors, "'elements_per_variable' must contain only integer values"))
            << value << ": " << (errors.empty() ? "(none)" : errors[0]);
    }
}

// ============================================================================
// Suite 8: SolutionModeOptionalSubKeyword
// Regression for a bug where an optional sub-keyword inside a union variant
// that uses a $ref config type was serialised as boolean true instead of {}
// when no sub-keywords were written.  Specifically, offline_projection and
// online_projection in MlmfSolutionModeIOMixin (used by
// approximate_control_variate and multilevel_blue) have type
// OfflineProjectionImportConfig / OnlineProjectionImportConfig — objects with
// an optional import_model_covariances_file child.  When no child was written,
// ast_to_json incorrectly produced true (because offline_projection is in
// boolean_fields globally, from MlmfSolutionModeMixin's OfflineProjection
// variant).  The fix checks the parent definition's context in addition to the
// direct context_def when deciding whether a child is boolean.
// ============================================================================

namespace {

// Shared blocks for Suite 8: a standard variables/interface/responses skeleton.
constexpr const char* k_suite8_tail = R"(
variables
  uniform_uncertain = 2
    lower_bounds = 0.0 0.0
    upper_bounds = 1.0 1.0
interface
  analysis_drivers = 'text_book'
    direct
responses
  response_functions = 1
  no_gradients
  no_hessians
)";

} // anonymous namespace

// 8.1  ACV: offline_projection without import_model_covariances_file.
//      Before the fix this produced "Field 'offline_projection' does not match
//      schema type/const requirements (in ApproximateControlVariateConfig__solution_mode)".
TEST(SolutionModeOptionalSubKeyword, AcvOfflineProjectionWithoutImportFile)
{
    const std::string input = std::string(R"(
environment
method
  approximate_control_variate
    acv_independent_sampling
    solution_mode
      offline_projection
)") + k_suite8_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_TRUE(ok)
        << "offline_projection without import_model_covariances_file should validate; "
        << "first error: " << (errors.empty() ? "(none)" : errors[0]);

    // offline_projection must serialise as an empty object {}, not as boolean true.
    if (ok) {
        const auto& sm =
            output.at("method").at(0).at("approximate_control_variate").at("solution_mode");
        ASSERT_TRUE(sm.contains("offline_projection"))
            << "solution_mode should contain offline_projection";
        EXPECT_TRUE(sm.at("offline_projection").is_object())
            << "offline_projection should be {} in ACV context, not boolean true";
    }
}

// 8.2  ACV: offline_projection with import_model_covariances_file (worked before
//      the fix too; kept as a non-regression check).
TEST(SolutionModeOptionalSubKeyword, AcvOfflineProjectionWithImportFile)
{
    const std::string input = std::string(R"(
environment
method
  approximate_control_variate
    acv_independent_sampling
    solution_mode
      offline_projection
        import_model_covariances_file = 'covar.dat'
)") + k_suite8_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_TRUE(ok)
        << "offline_projection with import_model_covariances_file should validate; "
        << "first error: " << (errors.empty() ? "(none)" : errors[0]);

    if (ok) {
        const auto& sm =
            output.at("method").at(0).at("approximate_control_variate").at("solution_mode");
        ASSERT_TRUE(sm.contains("offline_projection"));
        EXPECT_TRUE(sm.at("offline_projection").is_object());
        EXPECT_TRUE(sm.at("offline_projection").contains("import_model_covariances_file"));
    }
}

// 8.3  ACV: online_projection without import_model_covariances_file (symmetric
//      counterpart of 8.1 for the online variant).
TEST(SolutionModeOptionalSubKeyword, AcvOnlineProjectionWithoutImportFile)
{
    const std::string input = std::string(R"(
environment
method
  approximate_control_variate
    acv_independent_sampling
    solution_mode
      online_projection
)") + k_suite8_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_TRUE(ok)
        << "online_projection without import_model_covariances_file should validate; "
        << "first error: " << (errors.empty() ? "(none)" : errors[0]);

    if (ok) {
        const auto& sm =
            output.at("method").at(0).at("approximate_control_variate").at("solution_mode");
        ASSERT_TRUE(sm.contains("online_projection"));
        EXPECT_TRUE(sm.at("online_projection").is_object())
            << "online_projection should be {} in ACV context, not boolean true";
    }
}

// ============================================================================
// Suite 9: ComputedFieldsAfterValidation
//
// Regression: computed fields must run AFTER x-model-validations rules, not
// before.  When computed fields ran first, x-computed-field functions indexed
// arrays (lower_bounds[j], std_deviations[j], …) before the compare_len /
// compare_list_lengths rules had a chance to reject mismatched lengths.  This
// caused SIGABRT (libstdc++ out_of_range assertion) instead of a ValidationError.
//
// Each test below provides malformed input where an array is shorter than the
// declared count.  With the fix the validator returns ok=false and an error
// that mentions the length mismatch; without the fix the process aborts.
// ============================================================================

namespace {

// Minimal method / interface / responses tail shared by Suite 9.
constexpr const char* k_suite9_tail = R"(
interface
  analysis_drivers = 'x'
    fork
responses
  response_functions = 1
  no_gradients
  no_hessians
)";

} // namespace (suite 9 helpers)

// 9.1  continuous_design: count=3 but initial_point has only 2 elements.
//      Before the fix: SIGABRT inside _computed_initial_point function.
//      After  the fix: ValidationError mentioning the length mismatch.
TEST(ComputedFieldsAfterValidation, ContinuousDesignInitialPointTooShort)
{
    const std::string input = std::string(R"(
method
  sampling
    samples = 5
variables
  continuous_design = 3
    initial_point = 1.0 2.0
)") + k_suite9_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_FALSE(ok)
        << "count=3 with 2 initial_point values should fail validation";
    EXPECT_FALSE(errors.empty())
        << "Expected at least one validation error";
    // compare_len emits "(2 != 3)" style messages; also accept "length" keyword.
    bool found_len = any_error_contains(errors, "!=") ||
                     any_error_contains(errors, "length") ||
                     any_error_contains(errors, "compare");
    EXPECT_TRUE(found_len)
        << "Expected a length-mismatch error; first error: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// 9.2  normal_uncertain: count=2 but std_deviations has only 1 element.
//      Before the fix: SIGABRT inside normal_uncertain_inferred_lower/upper_bounds.
TEST(ComputedFieldsAfterValidation, NormalUncertainStdDeviationsTooShort)
{
    const std::string input = std::string(R"(
method
  sampling
    samples = 5
variables
  normal_uncertain = 2
    means = 1.0 2.0
    std_deviations = 1.0
)") + k_suite9_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_FALSE(ok)
        << "count=2 with 1 std_deviations value should fail validation";
    EXPECT_FALSE(errors.empty())
        << "Expected at least one validation error";
    bool found_len = any_error_contains(errors, "!=") ||
                     any_error_contains(errors, "length") ||
                     any_error_contains(errors, "compare");
    EXPECT_TRUE(found_len)
        << "Expected a length-mismatch error; first error: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// 9.3  continuous_interval_uncertain: 1 variable, num_intervals=2 but
//      lower_bounds has only 1 element (upper_bounds has 2).
//      Before the fix: SIGABRT inside continuous_interval_inferred_lower_bounds.
TEST(ComputedFieldsAfterValidation, ContinuousIntervalUncertainBoundsTooShort)
{
    const std::string input = std::string(R"(
method
  sampling
    samples = 5
variables
  continuous_interval_uncertain = 1
    num_intervals = 2
    interval_probabilities = 0.5 0.5
    lower_bounds = 1.0
    upper_bounds = 4.0 8.0
)") + k_suite9_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_FALSE(ok)
        << "num_intervals=2 with 1 lower_bounds value should fail validation";
    EXPECT_FALSE(errors.empty())
        << "Expected at least one validation error";
    bool found_len = any_error_contains(errors, "!=") ||
                     any_error_contains(errors, "length") ||
                     any_error_contains(errors, "compare");
    EXPECT_TRUE(found_len)
        << "Expected a length-mismatch error; first error: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// 9.4  uniform_uncertain: count=2 but upper_bounds has only 1 element.
//      Before the fix: SIGABRT inside _computed_lower_bounds / _computed_upper_bounds.
TEST(ComputedFieldsAfterValidation, UniformUncertainUpperBoundsTooShort)
{
    const std::string input = std::string(R"(
method
  sampling
    samples = 5
variables
  uniform_uncertain = 2
    lower_bounds = 0.0 0.0
    upper_bounds = 1.0
)") + k_suite9_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_FALSE(ok)
        << "count=2 with 1 upper_bounds value should fail validation";
    EXPECT_FALSE(errors.empty())
        << "Expected at least one validation error";
    bool found_len = any_error_contains(errors, "!=") ||
                     any_error_contains(errors, "length") ||
                     any_error_contains(errors, "compare");
    EXPECT_TRUE(found_len)
        << "Expected a length-mismatch error; first error: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// ============================================================================
// Suite 10: UniqueVariableDescriptors
//
// Regression for check_all_variable_descriptors_unique.  Before the fix the
// check read _computed_descriptors from the instance JSON, but those keys are
// absent when the parent VariablesConfig is validated (children have not yet
// been visited), so the check accepted every input.
//
// The fix: call each child type's descriptor function directly on the
// user-only child JSON, so effective descriptors (user-supplied or generated)
// are available without requiring the computed_* keys to be present.
// ============================================================================

namespace {

// Freeform tail shared by all Suite 10 cases.
constexpr const char* k_s10_tail = R"(
interface
  analysis_drivers = 'x'
    fork
responses
  response_functions = 1
  no_gradients
  no_hessians
)";

} // namespace (suite 10 helpers)

// 10.1 user-vs-user: both normal_uncertain and uniform_uncertain supply the
//      same descriptor 'x'.  Must be rejected.
TEST(UniqueVariableDescriptors, UserVsUserDuplicateRejected)
{
    const std::string input = std::string(R"(
method
  sampling
    samples = 5
variables
  normal_uncertain = 1
    means = 0.0
    std_deviations = 1.0
    descriptors = 'x'
  uniform_uncertain = 1
    lower_bounds = 0.0
    upper_bounds = 1.0
    descriptors = 'x'
)") + k_s10_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_FALSE(ok)
        << "Duplicate descriptor 'x' across normal_uncertain and uniform_uncertain should fail";
    EXPECT_FALSE(errors.empty())
        << "Expected at least one validation error";
    bool found = any_error_contains(errors, "Duplicate") ||
                 any_error_contains(errors, "duplicate") ||
                 any_error_contains(errors, "unique");
    EXPECT_TRUE(found)
        << "Expected a uniqueness error; first error: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// 10.2 user-vs-generated: normal_uncertain count=2 (no user descriptors →
//      generated names nuv_1, nuv_2) plus uniform_uncertain with explicit
//      descriptor 'nuv_1'.  Must be rejected.
TEST(UniqueVariableDescriptors, UserVsGeneratedDuplicateRejected)
{
    const std::string input = std::string(R"(
method
  sampling
    samples = 5
variables
  normal_uncertain = 2
    means = 0.0 1.0
    std_deviations = 1.0 1.0
  uniform_uncertain = 1
    lower_bounds = 0.0
    upper_bounds = 1.0
    descriptors = 'nuv_1'
)") + k_s10_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_FALSE(ok)
        << "Generated descriptor 'nuv_1' conflicts with uniform_uncertain user descriptor; should fail";
    EXPECT_FALSE(errors.empty())
        << "Expected at least one validation error";
    bool found = any_error_contains(errors, "Duplicate") ||
                 any_error_contains(errors, "duplicate") ||
                 any_error_contains(errors, "unique");
    EXPECT_TRUE(found)
        << "Expected a uniqueness error; first error: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// 10.3 distinct user descriptors: different names → accepted.
TEST(UniqueVariableDescriptors, DistinctUserDescriptorsAccepted)
{
    const std::string input = std::string(R"(
method
  sampling
    samples = 5
variables
  normal_uncertain = 1
    means = 0.0
    std_deviations = 1.0
    descriptors = 'x'
  uniform_uncertain = 1
    lower_bounds = 0.0
    upper_bounds = 1.0
    descriptors = 'y'
)") + k_s10_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_TRUE(ok)
        << "Distinct descriptors 'x' and 'y' should pass; errors: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// 10.4 no descriptors at all (all generated) → no conflict → accepted.
TEST(UniqueVariableDescriptors, AllGeneratedDescriptorsAccepted)
{
    const std::string input = std::string(R"(
method
  sampling
    samples = 5
variables
  normal_uncertain = 2
    means = 0.0 1.0
    std_deviations = 1.0 1.0
  uniform_uncertain = 2
    lower_bounds = 0.0 0.0
    upper_bounds = 1.0 1.0
)") + k_s10_tail;

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);

    EXPECT_TRUE(ok)
        << "All-generated descriptors (nuv_1..2 / uuv_1..2) should not conflict; errors: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// ============================================================================
// Suite 11 — step-7 regression: initial_point_user_provided rejected as unknown
// ============================================================================

// 11.1  Passing initial_point_user_provided in JSON input (whole-file path) is
//       rejected because additionalProperties: false excludes the removed field.
TEST(InitialPointUserProvidedRemoval, RejectedInWholeFileJsonInput)
{
    // Build a minimal whole-document JSON that includes the removed field.
    json doc = {
        {"method", {{
            {"sampling", {{"samples", 5}}}
        }}},
        {"variables", {{
            {"uniform_uncertain", {
                {"count", 1},
                {"lower_bounds", {0.0}},
                {"upper_bounds", {1.0}},
                {"initial_point_user_provided", false}
            }}
        }}},
        {"interface", {{
            {"analysis_drivers", {"text_book"}},
            {"interface_type", {{"fork", true}}}
        }}},
        {"responses", {{
            {"response_type", {{"response_functions", {{"count", 1}}}}},
            {"gradient_type", {{"no_gradients", true}}},
            {"hessian_type", {{"no_hessians", true}}}
        }}}
    };

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_json_input_to_json(doc, output, errors);

    EXPECT_FALSE(ok) << "initial_point_user_provided should be rejected as unknown";
    EXPECT_TRUE(any_error_contains(errors, "initial_point_user_provided"))
        << "Error message should mention the unknown field; errors: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// 11.2  Passing initial_point_user_provided in API-mode (per-block entry)
//       is also rejected as an unexpected property.
TEST(InitialPointUserProvidedRemoval, RejectedInApiModeVariablesBlock)
{
    json input = {
        {"uniform_uncertain", {
            {"count", 1},
            {"lower_bounds", {0.0}},
            {"upper_bounds", {1.0}},
            {"initial_point_user_provided", false}
        }}
    };

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::validate_variables_block_json_to_json(input, output, errors);

    EXPECT_FALSE(ok) << "initial_point_user_provided should be rejected in api_mode too";
    EXPECT_TRUE(any_error_contains(errors, "initial_point_user_provided"))
        << "Error message should mention the unknown field; errors: "
        << (errors.empty() ? "(none)" : errors[0]);
}

// ============================================================================
// Suite 12: ComputeFieldsOption
//
// Tests for the compute_fields=false option that suppresses x-computed-fields
// from the validated JSON output, producing output suitable as JSON input.
// ============================================================================

namespace {

// A freeform input with continuous_design and normal_uncertain so the output
// should contain _computed_initial_point, _computed_descriptors, etc.
constexpr const char* k_s12_input = R"(
method
  sampling
    samples = 5
variables
  continuous_design = 2
    lower_bounds = 0.0 0.0
    upper_bounds = 1.0 1.0
    descriptors = 'x1' 'x2'
  normal_uncertain = 1
    means = 0.5
    std_deviations = 0.1
interface
  analysis_drivers = 'x'
    fork
responses
  response_functions = 1
  no_gradients
  no_hessians
)";

} // namespace (suite 12 helpers)

// 12.1  With compute_fields=true (default), computed fields ARE present.
TEST(ComputeFieldsOption, DefaultProducesComputedFields)
{
    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(
        k_s12_input, output, errors, false, /*compute_fields=*/true);

    ASSERT_TRUE(ok) << "Valid input should succeed; errors: "
                    << (errors.empty() ? "(none)" : errors[0]);

    // variables[0].continuous_design should have _computed_initial_point
    const auto& vars = output.at("variables");
    ASSERT_TRUE(vars.is_array() && !vars.empty());
    const auto& cd = vars[0].at("continuous_design");
    EXPECT_TRUE(cd.contains("_computed_initial_point"))
        << "_computed_initial_point should be present with compute_fields=true";
    EXPECT_TRUE(cd.contains("_computed_descriptors"))
        << "_computed_descriptors should be present with compute_fields=true";
}

// 12.2  With compute_fields=false, computed fields are ABSENT.
TEST(ComputeFieldsOption, NoComputedAbsentWhenFlagFalse)
{
    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(
        k_s12_input, output, errors, false, /*compute_fields=*/false);

    ASSERT_TRUE(ok) << "Valid input should succeed even with compute_fields=false; errors: "
                    << (errors.empty() ? "(none)" : errors[0]);

    // Variables block should lack all x-computed-fields keys.
    const auto& vars = output.at("variables");
    ASSERT_TRUE(vars.is_array() && !vars.empty());

    // Check continuous_design: no _computed_initial_point, no _computed_descriptors
    const auto& cd = vars[0].at("continuous_design");
    EXPECT_FALSE(cd.contains("_computed_initial_point"))
        << "_computed_initial_point should be absent with compute_fields=false";
    EXPECT_FALSE(cd.contains("_computed_descriptors"))
        << "_computed_descriptors should be absent with compute_fields=false";

    // Check normal_uncertain: no _computed_initial_point, no _computed_descriptors,
    // no _computed_inferred_lower_bounds, no _computed_inferred_upper_bounds
    const auto& nu = vars[0].at("normal_uncertain");
    EXPECT_FALSE(nu.contains("_computed_initial_point"))
        << "_computed_initial_point should be absent with compute_fields=false";
    EXPECT_FALSE(nu.contains("_computed_descriptors"))
        << "_computed_descriptors should be absent with compute_fields=false";
    EXPECT_FALSE(nu.contains("_computed_inferred_lower_bounds"))
        << "_computed_inferred_lower_bounds should be absent with compute_fields=false";
    EXPECT_FALSE(nu.contains("_computed_inferred_upper_bounds"))
        << "_computed_inferred_upper_bounds should be absent with compute_fields=false";
}

// 12.3  Outputs with compute_fields=false and compute_fields=true differ only
//       in the computed fields; user-supplied fields are identical.
TEST(ComputeFieldsOption, UserFieldsIdenticalWithAndWithoutComputed)
{
    json out_full, out_stripped;
    std::vector<std::string> e1, e2;
    bool ok1 = dakota::read_freeform_input_string_to_json(
        k_s12_input, out_full, e1, false, true);
    bool ok2 = dakota::read_freeform_input_string_to_json(
        k_s12_input, out_stripped, e2, false, false);

    ASSERT_TRUE(ok1) << "Full parse failed";
    ASSERT_TRUE(ok2) << "Stripped parse failed";

    // Strip all _computed_* keys from out_full and compare.
    std::function<void(json&)> strip_computed = [&](json& j) {
        if (j.is_object()) {
            std::vector<std::string> to_erase;
            for (auto& [k, v] : j.items()) {
                if (k.rfind("_computed_", 0) == 0) {
                    to_erase.push_back(k);
                }
            }
            for (const auto& k : to_erase) j.erase(k);
            for (auto& [k, v] : j.items()) strip_computed(v);
        } else if (j.is_array()) {
            for (auto& elem : j) strip_computed(elem);
        }
    };
    strip_computed(out_full);
    EXPECT_EQ(out_full, out_stripped)
        << "After removing _computed_* keys from full output, "
           "results should match compute_fields=false output";
}

// 12.4  Invalid input is STILL rejected even with compute_fields=false.
TEST(ComputeFieldsOption, InvalidInputRejectedWithComputedFalse)
{
    // Missing required 'means' for normal_uncertain
    const std::string bad_input = R"(
method
  sampling
    samples = 5
variables
  normal_uncertain = 1
    std_deviations = 0.1
interface
  analysis_drivers = 'x'
    fork
responses
  response_functions = 1
  no_gradients
  no_hessians
)";

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(
        bad_input, output, errors, false, /*compute_fields=*/false);

    EXPECT_FALSE(ok) << "Missing required field should be rejected regardless of compute_fields";
    EXPECT_FALSE(errors.empty()) << "Should produce at least one error";
}

// ============================================================================
// Suite 13 - CompareLengthOne: check-only semantics (no expansion)
// ============================================================================

// Minimal valid freeform skeleton with continuous_design.
namespace {
const std::string k_s13_preamble = R"(
method
  sampling
    samples = 5
interface
  analysis_drivers = 'text_book'
    fork
responses
  objective_functions = 3
  no_gradients
  no_hessians
)";
} // namespace

// 13.1 Length-1 scales accepted and left as written (check-only, no expansion).
TEST(CompareLengthOne, Len1AcceptedNotExpanded)
{
    const std::string input = R"(
method
  sampling
    samples = 5
variables
  continuous_design = 3
    scales = 2.0
    scale_types = 'value'
interface
  analysis_drivers = 'text_book'
    fork
responses
  objective_functions = 3
  no_gradients
  no_hessians
)";

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);
    ASSERT_TRUE(ok) << "Valid input with length-1 scales should succeed; error: "
                    << (errors.empty() ? "(none)" : errors[0]);

    // compare_len1 is check-only: a length-1 list is accepted and left as written.
    // Dakota's consumers broadcast length-1 lists themselves.
    const auto& cd = output.at("variables")[0].at("continuous_design");
    ASSERT_TRUE(cd.contains("scales")) << "scales should be present";
    ASSERT_TRUE(cd.contains("scale_types")) << "scale_types should be present";
    EXPECT_EQ(cd["scales"].size(), 1u) << "scales length-1 must NOT be expanded";
    EXPECT_EQ(cd["scale_types"].size(), 1u) << "scale_types length-1 must NOT be expanded";
}

// 13.2 Exact-length list accepted.
TEST(CompareLengthOne, ExactLengthAccepted)
{
    const std::string input = R"(
method
  sampling
    samples = 5
variables
  continuous_design = 3
    scales = 1.0 2.0 3.0
interface
  analysis_drivers = 'text_book'
    fork
responses
  objective_functions = 3
  no_gradients
  no_hessians
)";

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);
    EXPECT_TRUE(ok) << "Exact-length scales should be accepted; error: "
                    << (errors.empty() ? "(none)" : errors[0]);
}

// 13.3 Wrong-length list (2 values, count=3) is rejected.
TEST(CompareLengthOne, WrongLengthRejected)
{
    const std::string input = R"(
method
  sampling
    samples = 5
variables
  continuous_design = 3
    scales = 1.0 2.0
interface
  analysis_drivers = 'text_book'
    fork
responses
  objective_functions = 3
  no_gradients
  no_hessians
)";

    json output;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json(input, output, errors);
    EXPECT_FALSE(ok) << "2 scales for count=3 should be rejected";
    EXPECT_FALSE(errors.empty()) << "Should report at least one error";
}

// 13.4 DiscreteDesignSetInteger: epv=[k] with count=2 is left as written (length 1)
//      in the IR; broadcast_epv in the DSL reader handles the actual grouping so
//      computed_initial_point matches the full epv=[k,k] case.
TEST(CompareLengthOne, DiscreteSetEpvLen1NotExpanded)
{
    // Both inputs describe 2 variables each with 2 elements {1,2} and {3,4}.
    const std::string input_len1 = R"(
method
  sampling
    samples = 5
variables
  discrete_design_set
    integer = 2
      elements_per_variable = 2
      elements = 1 2 3 4
interface
  analysis_drivers = 'text_book'
    fork
responses
  response_functions = 1
  no_gradients
  no_hessians
)";

    const std::string input_full = R"(
method
  sampling
    samples = 5
variables
  discrete_design_set
    integer = 2
      elements_per_variable = 2 2
      elements = 1 2 3 4
interface
  analysis_drivers = 'text_book'
    fork
responses
  response_functions = 1
  no_gradients
  no_hessians
)";

    json out_len1, out_full;
    std::vector<std::string> e1, e2;
    bool ok1 = dakota::read_freeform_input_string_to_json(input_len1, out_len1, e1);
    bool ok2 = dakota::read_freeform_input_string_to_json(input_full, out_full, e2);
    ASSERT_TRUE(ok1) << "length-1 epv parse failed: " << (e1.empty() ? "(none)" : e1[0]);
    ASSERT_TRUE(ok2) << "full epv parse failed: " << (e2.empty() ? "(none)" : e2[0]);

    // compare_len1 is check-only: elements_per_variable=[2] is NOT expanded in the IR.
    const auto& dds_len1 = out_len1["variables"][0]["discrete_design_set"]["integer"];
    EXPECT_EQ(dds_len1["elements_per_variable"].size(), 1u)
        << "elements_per_variable length-1 must NOT be expanded by compare_len1";

    // Computed initial_point should be identical for both: broadcast_epv handles
    // the actual grouping from the length-1 epv in the DSL reader.
    EXPECT_EQ(dds_len1["_computed_initial_point"],
              out_full["variables"][0]["discrete_design_set"]["integer"]["_computed_initial_point"])
        << "computed initial_point should be the same for len-1 and full epv";
}

// ============================================================================
// Suite 14 - AsWrittenOutput: --no-defaults skips grammar-default expansion
//
// Covers:
//   14.1 Defaulted scalar (convergence_tolerance) absent from --as-written output
//   14.2 Default union branch (interface.failure_capture, method distribution) absent
//   14.3 User-written values equal to their default are KEPT (not incorrectly stripped)
//   14.4 Computed fields absent when --no-computed is also active (--as-written)
//   14.5 --no-defaults alone keeps computed fields
//   14.6 JSON input mode: round-trip idempotence (as-written output fed back is identical)
//   14.7 trust_region cross-field validation works without default expansion (nowpac)
//   14.8 trust_region invalid value rejected even without default expansion
// ============================================================================

namespace {

constexpr const char* k_s14_input = R"(
environment
  graphics
method
  local_reliability
    output verbose
    probability_levels = 0.1 0.5 0.9
variables
  lognormal_uncertain = 2
    parameters
      option_1
        means = 1.0 2.0
        std_deviations = 0.5 0.5
    descriptors = 'TF1' 'TF2'
interface
  direct
    analysis_driver = 'log_ratio'
responses
  response_functions = 1
  analytic_gradients
  analytic_hessians
)";

} // namespace (suite 14 helpers)

// 14.1 Default scalar (e.g. convergence_tolerance) is absent from --as-written output.
TEST(AsWrittenOutput, DefaultedScalarAbsent)
{
    json out;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json_as_written(
        k_s14_input, out, errors);
    ASSERT_TRUE(ok) << (errors.empty() ? "(none)" : errors[0]);

    // Grammar defaults like convergence_tolerance, max_iterations must be absent
    const auto& method = out["method"][0]["local_reliability"];
    EXPECT_FALSE(method.contains("convergence_tolerance"))
        << "convergence_tolerance is a grammar default and must be absent with --no-defaults";
    EXPECT_FALSE(method.contains("max_iterations"))
        << "max_iterations is a grammar default and must be absent with --no-defaults";
    EXPECT_FALSE(method.contains("final_solutions"))
        << "final_solutions is a grammar default and must be absent with --no-defaults";
}

// 14.2 Default union branches (failure_capture, distribution) are absent.
TEST(AsWrittenOutput, DefaultUnionBranchAbsent)
{
    json out;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json_as_written(
        k_s14_input, out, errors);
    ASSERT_TRUE(ok) << (errors.empty() ? "(none)" : errors[0]);

    // failure_capture is a default union branch on interface
    EXPECT_FALSE(out["interface"][0].contains("failure_capture"))
        << "failure_capture is a default union branch and must be absent with --no-defaults";

    // distribution is a default union branch on method
    const auto& method = out["method"][0]["local_reliability"];
    EXPECT_FALSE(method.contains("distribution"))
        << "distribution is a default union branch and must be absent with --no-defaults";
    EXPECT_FALSE(method.contains("final_moments"))
        << "final_moments is a default union branch and must be absent with --no-defaults";

    // environment.output_precision is a grammar default
    EXPECT_FALSE(out["environment"].contains("output_precision"))
        << "output_precision is a grammar default and must be absent with --no-defaults";
}

// 14.3 User-written values equal to their default are KEPT (must not be stripped).
TEST(AsWrittenOutput, UserValuesEqualToDefaultKept)
{
    // The user explicitly writes output verbose -- same as the default for local_reliability.
    json out;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json_as_written(
        k_s14_input, out, errors);
    ASSERT_TRUE(ok) << (errors.empty() ? "(none)" : errors[0]);

    // output.verbose was user-written so must be present even though it may equal the default
    EXPECT_TRUE(out["method"][0]["local_reliability"].contains("output"))
        << "user-written output must be present even if it equals the grammar default";
    // environment.graphics was user-written
    EXPECT_TRUE(out["environment"].contains("graphics"))
        << "user-written graphics must be present";
}

// 14.4 --as-written (combined flag): computed fields also absent.
TEST(AsWrittenOutput, AsWrittenOmitsComputedAndDefaults)
{
    json out;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json_as_written(
        k_s14_input, out, errors);
    ASSERT_TRUE(ok) << (errors.empty() ? "(none)" : errors[0]);

    // With both flags, no _computed_ fields should appear
    for (auto& block : {"method", "variables", "responses"}) {
        if (out.contains(block)) {
            for (const auto& instance : out[block]) {
                for (auto it = instance.begin(); it != instance.end(); ++it) {
                    // Recurse shallowly to check direct children
                    if (it.value().is_object()) {
                        for (auto jt = it.value().begin(); jt != it.value().end(); ++jt) {
                            EXPECT_FALSE(jt.key().size() >= 10 &&
                                         jt.key().substr(0, 10) == "_computed_")
                                << "Computed field '" << jt.key()
                                << "' must be absent with --as-written";
                        }
                    }
                }
            }
        }
    }
    // Grammar defaults also gone
    EXPECT_FALSE(out["method"][0]["local_reliability"].contains("max_iterations"));
    EXPECT_FALSE(out["interface"][0].contains("failure_capture"));
}

// 14.5 --no-defaults alone keeps computed fields.
TEST(AsWrittenOutput, NoDefaultsKeepsComputed)
{
    json out;
    std::vector<std::string> errors;
    // compute_fields=true: skip defaults but keep computed fields
    bool ok = dakota::read_freeform_input_string_to_json_as_written(
        k_s14_input, out, errors,
        /*debug=*/false, /*compute_fields=*/true);
    ASSERT_TRUE(ok) << (errors.empty() ? "(none)" : errors[0]);

    // Grammar defaults gone
    EXPECT_FALSE(out["method"][0]["local_reliability"].contains("max_iterations"));
    // But computed fields present (lognormal_uncertain has _computed_ fields)
    bool found_computed = false;
    if (out.contains("variables")) {
        for (const auto& vars : out["variables"]) {
            for (auto it = vars.begin(); it != vars.end(); ++it) {
                if (it.value().is_object()) {
                    for (auto jt = it.value().begin(); jt != it.value().end(); ++jt) {
                        if (jt.key().size() >= 10 && jt.key().substr(0, 10) == "_computed_")
                            found_computed = true;
                    }
                }
            }
        }
    }
    EXPECT_TRUE(found_computed)
        << "--no-defaults should keep computed fields; none found in variables";
}

// 14.6 JSON input mode: as-written output fed back is identical (idempotence).
TEST(AsWrittenOutput, JsonInputIdempotent)
{
    // First pass: DSL → as-written JSON
    json out1;
    std::vector<std::string> e1;
    bool ok1 = dakota::read_freeform_input_string_to_json_as_written(
        k_s14_input, out1, e1);
    ASSERT_TRUE(ok1) << (e1.empty() ? "(none)" : e1[0]);

    std::string json_str = out1.dump(2);

    // Second pass: JSON → as-written JSON
    json out2;
    std::vector<std::string> e2;
    bool ok2 = dakota::read_json_input_string_to_json_as_written(json_str, out2, e2);
    ASSERT_TRUE(ok2) << (e2.empty() ? "(none)" : e2[0]);

    EXPECT_EQ(out1, out2)
        << "as-written output must be idempotent: feeding it back gives the same JSON";
}

// 14.7 trust_region cross-field validation passes without default expansion (nowpac).
//
// User writes an empty trust_region block; with --as-written the DefaultExpander
// does NOT fill in contract_threshold/expand_threshold.  The validator must use
// schema defaults (0.25 / 0.75) rather than the previously-wrong hard-coded zeros,
// so a bare trust_region block must pass validation.
TEST(AsWrittenOutput, TrustRegionValidatesWithSchemaDefaults)
{
    constexpr const char* input = R"(
method
  nowpac
    trust_region
variables
  continuous_design = 2
interface
  direct
    analysis_driver = 'rosen_bb'
responses
  objective_functions = 1
  no_gradients
  no_hessians
)";
    json out;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json_as_written(input, out, errors);
    EXPECT_TRUE(ok) << "trust_region with no sub-fields must pass with --as-written (schema defaults)";
    if (!errors.empty()) {
        for (const auto& e : errors) ADD_FAILURE() << e;
    }
    // trust_region is present (user wrote it) but its sub-fields are absent (not expanded)
    ASSERT_TRUE(out.contains("method"));
    ASSERT_FALSE(out["method"].empty());
    const auto& method_obj = out["method"][0];
    ASSERT_TRUE(method_obj.contains("nowpac"));
    const auto& nowpac = method_obj["nowpac"];
    ASSERT_TRUE(nowpac.contains("trust_region"));
    const auto& tr = nowpac["trust_region"];
    EXPECT_FALSE(tr.contains("contract_threshold"))
        << "contract_threshold must be absent (not expanded by default expander)";
    EXPECT_FALSE(tr.contains("expand_threshold"))
        << "expand_threshold must be absent (not expanded by default expander)";
}

// 14.8 trust_region invalid values are rejected even without default expansion.
//
// contract_threshold (0.9) > expand_threshold (0.5) is always invalid; the
// validator must still fire in --as-written mode.
TEST(AsWrittenOutput, TrustRegionInvalidValuesRejected)
{
    constexpr const char* input = R"(
method
  nowpac
    trust_region
      contract_threshold = 0.9
      expand_threshold = 0.5
variables
  continuous_design = 2
interface
  direct
    analysis_driver = 'rosen_bb'
responses
  objective_functions = 1
  no_gradients
  no_hessians
)";
    json out;
    std::vector<std::string> errors;
    bool ok = dakota::read_freeform_input_string_to_json_as_written(input, out, errors);
    EXPECT_FALSE(ok) << "contract_threshold > expand_threshold must be rejected";
    bool found_contract_error = false;
    for (const auto& e : errors) {
        if (e.find("contract_threshold") != std::string::npos ||
            e.find("expand_threshold") != std::string::npos) {
            found_contract_error = true;
        }
    }
    EXPECT_TRUE(found_contract_error)
        << "Expected error mentioning contract_threshold or expand_threshold";
}
