// dakota_parser.cpp - Parser with custom error messages
// Updated to use PEGTL's template variable error message approach

#include "dakota_parser.hpp"
#include "dakota_input_reader.hpp"
#include "dakota_json_input.hpp"
#include "dakota_grammar_common.hpp"
#include "dakota_outer_grammar.hpp"
#include "dakota_outer_actions.hpp"
#include "dakota_error_messages.hpp"
#include "dakota_validator.hpp"
#include "dakota_semantic_analyzer.hpp"
#include "dakota_default_expander.hpp"
#include "ast_to_json.hpp"
#include "json_to_ast.hpp"
#include "dakota_validation_metadata.hpp"
#include <tao/pegtl.hpp>
#ifndef _MSC_VER
#include <tao/pegtl/contrib/analyze.hpp>
#endif
#ifdef DAKOTA_PARSER_TRACE
#include <tao/pegtl/contrib/trace.hpp>
#endif
#include <iostream>
#include <fstream>
#include <filesystem>
#include <iomanip>

// Include constraint metadata for all blocks
#include "method/dakota_constraints_method.hpp"
#include "variables/dakota_constraints_variables.hpp"
#include "interface/dakota_constraints_interface.hpp"
#include "responses/dakota_constraints_responses.hpp"
#include "environment/dakota_constraints_environment.hpp"
#include "model/dakota_constraints_model.hpp"

// Include semantic metadata for all blocks
#include "method/dakota_semantic_method.hpp"
#include "variables/dakota_semantic_variables.hpp"
#include "interface/dakota_semantic_interface.hpp"
#include "responses/dakota_semantic_responses.hpp"
#include "environment/dakota_semantic_environment.hpp"
#include "model/dakota_semantic_model.hpp"

namespace dakota {

// Global debug flag definition
bool g_enable_debug = false;

// =============================================================================
// Custom Error Control
// =============================================================================

// Control class that uses our custom error messages
template<typename Rule>
struct error_control : tao::pegtl::normal<Rule>
{
    static const std::string error_message;
    
    template<typename Input, typename... States>
    [[noreturn]] static void raise(const Input& in, States&&...)
    {
        throw tao::pegtl::parse_error(error_message, in);
    }
};

// Specialization for rules that have custom error messages
template<typename Rule>
const std::string error_control<Rule>::error_message = 
    errors::error_message<Rule> ? errors::error_message<Rule> 
                                : "parse error at this location";

// =============================================================================
// Clang-Style Error Printing
// =============================================================================

template <typename Input>
void print_parse_error(const std::string& filename, 
                      const tao::pegtl::parse_error& e,
                      const Input* input = nullptr)
{
    const auto& pos = e.positions().front();
    
    // Print: filename:line:column: error: message
    std::cerr << filename << ":" << pos.line << ":" << pos.column 
              << ": error: " << e.message() << "\n";
    
    // Show source line with caret if input is available
    if (input) {
        try {
            std::string line(input->line_at(pos));
            std::cerr << line << "\n";
            
            // Print caret pointer (column is 1-based)
            if (pos.column > 0) {
                std::cerr << std::string(pos.column - 1, ' ') << "^\n";
            }
        } catch (...) {
            // If we can't get the line, just skip the context
        }
    }
}

// =============================================================================
// Grammar Analysis
// =============================================================================

// Analyze outer grammar for cycles
size_t analyze_outer_grammar() {
#ifdef _MSC_VER
    return 0;
#else
    return tao::pegtl::analyze<outer::grammar>();
#endif
}

// Analyze all grammars (outer + all blocks)
size_t analyze_all_grammars() {
    std::cout << "Analyzing outer grammar...\n";
    size_t total_issues = analyze_outer_grammar();
    if (total_issues > 0) {
        std::cerr << "  Outer grammar has " << total_issues << " issues\n";
    } else {
        std::cout << "  Outer grammar: OK\n";
    }
    
    // Analyze each block grammar
    const char* block_names[] = {"environment", "interface", "method", "model", "responses", "variables"};
    size_t (*analyzers[])() = {
        outer::analyze_environment_grammar,
        outer::analyze_interface_grammar,
        outer::analyze_method_grammar,
        outer::analyze_model_grammar,
        outer::analyze_responses_grammar,
        outer::analyze_variables_grammar
    };
    
    for (size_t i = 0; i < 6; ++i) {
        std::cout << "Analyzing " << block_names[i] << " grammar...\n";
        size_t issues = analyzers[i]();
        if (issues > 0) {
            std::cerr << "  " << block_names[i] << " grammar has " << issues << " issues\n";
            total_issues += issues;
        } else {
            std::cout << "  " << block_names[i] << " grammar: OK\n";
        }
    }
    
    return total_issues;
}

// =============================================================================
// Main Parser Function
// =============================================================================

template <typename Input>
bool parse_dakota_input(Input& input, const std::string& source_name,
                        Document& doc, bool enable_trace = false) {
    outer::OuterState outer_state;
    outer_state.doc = &doc;
    outer_state.enable_trace = enable_trace;

    try {
        // See the note in generator_common.py: tracing instantiates the grammar a
        // second time, so it is built only when DAKOTA_PARSER_TRACE is on.
#ifdef DAKOTA_PARSER_TRACE
        if (enable_trace) {
            std::cout << "\n=== Tracing OUTER grammar ===\n";
            return tao::pegtl::standard_trace<outer::grammar, outer::action, error_control>(
                input, outer_state);
        } else
#else
        if (enable_trace) {
            std::cerr << "Warning: grammar tracing is not available in this build; "
                         "reconfigure with -DDAKOTA_PARSER_TRACE=ON\n";
        }
#endif
        {
            return tao::pegtl::parse<outer::grammar, outer::action, error_control>(
                input, outer_state);
        }
    } catch (const tao::pegtl::parse_error& e) {
        print_parse_error(source_name, e, &input);
        return false;
    } catch (const std::exception& e) {
        std::cerr << "\nError: " << e.what() << "\n\n";
        return false;
    }
}

// Parse Dakota file using staged approach with custom error messages
bool parse_dakota_file(const std::string& filename, Document& doc, bool enable_trace) {
    tao::pegtl::file_input input(filename);
    return parse_dakota_input(input, filename, doc, enable_trace);
}

bool parse_dakota_string(const std::string& input_text, const std::string& source_name,
                         Document& doc, bool enable_trace) {
    tao::pegtl::memory_input input(input_text, source_name);
    return parse_dakota_input(input, source_name, doc, enable_trace);
}

// =============================================================================
// Document Validation
// =============================================================================

// Validate Dakota document against constraints
bool validate_document(const Document& doc, std::vector<std::string>& messages) {
    std::vector<ValidationError> all_errors;
    
    // Validate each block with its corresponding constraints
    for (const auto& block : doc.blocks) {
        if (block.name == "method") {
            Validator<method_constraints> validator;
            validator.validate(block);
            const auto& errors = validator.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
        else if (block.name == "variables") {
            Validator<variables_constraints> validator;
            validator.validate(block);
            const auto& errors = validator.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
        else if (block.name == "interface") {
            Validator<interface_constraints> validator;
            validator.validate(block);
            const auto& errors = validator.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
        else if (block.name == "responses") {
            Validator<responses_constraints> validator;
            validator.validate(block);
            const auto& errors = validator.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
        else if (block.name == "environment") {
            Validator<environment_constraints> validator;
            validator.validate(block);
            const auto& errors = validator.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
        else if (block.name == "model") {
            Validator<model_constraints> validator;
            validator.validate(block);
            const auto& errors = validator.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
    }
    
    for (const auto& error : all_errors) {
        messages.push_back(error.to_string());
    }
    return all_errors.empty();
}

bool validate_document(const Document& doc) {
    std::vector<std::string> errors;
    if (!validate_document(doc, errors)) {
        std::cerr << "\n=== Validation Errors ===\n";
        for (const auto& error : errors) {
            std::cerr << "  " << error << "\n";
        }
        std::cerr << "\nTotal validation errors: " << errors.size() << "\n";
        return false;
    }
    return true;
}

// Perform semantic analysis on Dakota document (resolve aliases)
bool analyze_semantics(Document& doc, std::vector<std::string>& messages) {
    int total_resolved = 0;
    std::vector<SemanticError> all_errors;
    
    // Analyze each block with its corresponding semantic metadata
    for (auto& block : doc.blocks) {
        if (block.name == "method") {
            SemanticAnalyzer<method_semantic> analyzer;
            analyzer.analyze(block);
            total_resolved += analyzer.get_aliases_resolved();
            const auto& errors = analyzer.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
        else if (block.name == "variables") {
            SemanticAnalyzer<variables_semantic> analyzer;
            analyzer.analyze(block);
            total_resolved += analyzer.get_aliases_resolved();
            const auto& errors = analyzer.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
        else if (block.name == "interface") {
            SemanticAnalyzer<interface_semantic> analyzer;
            analyzer.analyze(block);
            total_resolved += analyzer.get_aliases_resolved();
            const auto& errors = analyzer.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
        else if (block.name == "responses") {
            SemanticAnalyzer<responses_semantic> analyzer;
            analyzer.analyze(block);
            total_resolved += analyzer.get_aliases_resolved();
            const auto& errors = analyzer.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
        else if (block.name == "environment") {
            SemanticAnalyzer<environment_semantic> analyzer;
            analyzer.analyze(block);
            total_resolved += analyzer.get_aliases_resolved();
            const auto& errors = analyzer.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
        else if (block.name == "model") {
            SemanticAnalyzer<model_semantic> analyzer;
            analyzer.analyze(block);
            total_resolved += analyzer.get_aliases_resolved();
            const auto& errors = analyzer.get_errors();
            all_errors.insert(all_errors.end(), errors.begin(), errors.end());
        }
    }
    
    if (!all_errors.empty()) {
        for (const auto& error : all_errors) {
            messages.push_back(error.to_string());
        }
        return false;
    }
    
    if (total_resolved > 0 && g_enable_debug) {
        std::cout << "Resolved " << total_resolved << " keyword aliases\n";
    }
    
    return true;
}

bool analyze_semantics(Document& doc) {
    std::vector<std::string> errors;
    if (!analyze_semantics(doc, errors)) {
        std::cerr << "\n=== Semantic Errors ===\n";
        for (const auto& error : errors) {
            std::cerr << "  " << error << "\n";
        }
        std::cerr << "\nTotal semantic errors: " << errors.size() << "\n";
        return false;
    }
    return true;
}

// =============================================================================
// Default Expansion / Required-Only Validation
// =============================================================================

// Expand defaults in Dakota document.
// api_mode=true relaxes required-ness checks for block-pointer fields.
bool expand_defaults(Document& doc, std::vector<std::string>& errors, bool api_mode) {
    return DefaultExpander::expand_document(doc, errors, api_mode);
}

bool expand_defaults(Document& doc, bool api_mode) {
    std::vector<std::string> errors;

    if (!expand_defaults(doc, errors, api_mode)) {
        std::cerr << "\n=== Default Expansion Errors ===\n";
        for (const auto& error : errors) {
            std::cerr << "  " << error << "\n";
        }
        std::cerr << "\nTotal expansion errors: " << errors.size() << "\n";
        return false;
    }

    return true;
}

// Validate required fields only (no default expansion); used by --no-defaults.
bool validate_required_only(Document& doc, std::vector<std::string>& errors, bool api_mode) {
    return DefaultExpander::validate_required_only_document(doc, errors, api_mode);
}

bool validate_required_only(Document& doc, bool api_mode) {
    std::vector<std::string> errors;

    if (!validate_required_only(doc, errors, api_mode)) {
        std::cerr << "\n=== Required Field Errors ===\n";
        for (const auto& error : errors) {
            std::cerr << "  " << error << "\n";
        }
        std::cerr << "\nTotal required field errors: " << errors.size() << "\n";
        return false;
    }

    return true;
}

namespace {

struct JsonBlockValidationSpec {
    const char* top_level_key;
    bool wraps_in_array;
};

dakota::InputFormat detect_input_format(const std::string& filename,
                                        dakota::InputFormat format) {
    if (format != dakota::InputFormat::Auto) {
        return format;
    }

    auto dot = filename.rfind('.');
    std::string ext = (dot != std::string::npos) ? filename.substr(dot) : "";
    return (ext == ".json") ? dakota::InputFormat::Json
                             : dakota::InputFormat::DakotaFreeform;
}

bool validate_json_document_in_place(json& doc,
                                     std::vector<std::string>& errors,
                                     bool debug,
                                     bool api_mode = false,
                                     bool compute_fields = true) {
    validation_metadata::g_validation_debug = debug;
    std::vector<std::string> val_errors;
    const int n_errors = validation_metadata::validate_json_document(doc, val_errors, api_mode, compute_fields);
    if (n_errors > 0) {
        errors.insert(errors.end(), val_errors.begin(), val_errors.end());
        return false;
    }
    return true;
}

bool parse_freeform_document_to_json(Document& doc, json& output,
                                     std::vector<std::string>& errors,
                                     const std::string& context,
                                     bool debug,
                                     bool compute_fields = true,
                                     bool skip_defaults = false) {
    if (!validate_document(doc)) {
        errors.push_back("Constraint validation failed for Dakota freeform input: " + context);
        return false;
    }
    if (!analyze_semantics(doc)) {
        errors.push_back("Semantic analysis failed for Dakota freeform input: " + context);
        return false;
    }
    if (skip_defaults) {
        // --no-defaults: validate required fields only; do not expand defaults
        if (!validate_required_only(doc, errors)) {
            return false;
        }
    } else {
        if (!expand_defaults(doc)) {
            errors.push_back("Default expansion failed for Dakota freeform input: " + context);
            return false;
        }
    }

    output = ast_to_json(doc);
    if (!validate_json_document_in_place(output, errors, debug, false, compute_fields)) {
        return false;
    }
    return true;
}

// JSON input joins the freeform pipeline at the AST: check it against the
// schema, convert it, then validate, resolve aliases and expand defaults as
// for freeform input.  On success `doc` holds the expanded JSON, not yet checked
// by validate_json_document.
bool expand_json_input(json& doc, std::vector<std::string>& errors, bool api_mode,
                       bool skip_defaults = false) {
    if (validation_metadata::check_json_structure(doc, errors, api_mode) > 0) {
        return false;
    }
    Document ast;
    if (!json_to_ast(doc, ast, errors) ||
        !validate_document(ast, errors) ||
        !analyze_semantics(ast, errors)) {
        return false;
    }
    if (skip_defaults) {
        if (!validate_required_only(ast, errors, api_mode)) {
            return false;
        }
    } else {
        if (!expand_defaults(ast, errors, api_mode)) {
            return false;
        }
    }
    doc = ast_to_json(ast);
    return true;
}

json throw_for_reader_errors(const std::string& context,
                             const std::vector<std::string>& errors) {
    std::string message = context;
    if (!errors.empty()) {
        message += ": " + errors.front();
        for (size_t i = 1; i < errors.size(); ++i) {
            message += "\n" + errors[i];
        }
    }
    throw std::runtime_error(message);
}

bool validate_json_block_input_to_json(const json& input,
                                       json& output,
                                       std::vector<std::string>& errors,
                                       const JsonBlockValidationSpec& spec,
                                       bool debug,
                                       bool api_mode = true) {
    if (!input.is_object()) {
        errors.push_back(
            std::string("Expected JSON object for block '") +
            spec.top_level_key + "'.");
        return false;
    }

    g_enable_debug = debug;
    validation_metadata::g_validation_debug = debug;

    json wrapped_input = json::object();
    if (spec.wraps_in_array) {
        wrapped_input[spec.top_level_key] = json::array({input});
    } else {
        wrapped_input[spec.top_level_key] = input;
    }

    if (!expand_json_input(wrapped_input, errors, api_mode)) {
        return false;
    }

    const auto& block_defs = validation_metadata::get_block_definitions();
    const auto block_it = block_defs.find(spec.top_level_key);
    if (block_it == block_defs.end()) {
        errors.push_back(
            std::string("Unknown top-level block '") + spec.top_level_key + "'.");
        return false;
    }

    auto wrapped_it = wrapped_input.find(spec.top_level_key);
    if (wrapped_it == wrapped_input.end()) {
        errors.push_back(
            std::string("Expanded JSON is missing expected top-level block '") +
            spec.top_level_key + "'.");
        return false;
    }

    const auto& block_def = block_it->second;
    auto validate_union_instance =
        [&](json& instance, const std::string& path) {
            if (!instance.is_object()) {
                errors.push_back(path + ": expected object block instance");
                return;
            }

            const auto& union_selector_map =
                validation_metadata::get_union_block_selector_map();
            const auto sel_map_it = union_selector_map.find(spec.top_level_key);
            if (sel_map_it == union_selector_map.end()) {
                errors.push_back(path + ": missing union selector metadata");
                return;
            }

            const auto& selector_children = sel_map_it->second;
            const std::string multiple =
                validation_metadata::union_selector_error(instance);
            if (!multiple.empty()) {
                errors.push_back(path + ": " + multiple);
                return;
            }
            for (auto& [prop_name, prop_val] : instance.items()) {
                const auto child_it = selector_children.find(prop_name);
                if (child_it == selector_children.end()) {
                    errors.push_back(path + ": unexpected property '" + prop_name + "'");
                    continue;
                }

                if (!prop_val.is_object()) {
                    errors.push_back(path + "." + prop_name + ": expected object");
                    continue;
                }

                validation_metadata::walk_and_validate(
                    prop_val, child_it->second, path + "." + prop_name, errors, api_mode);
            }
        };

    if (!block_def.is_union && !block_def.config_type.empty()) {
        if (block_def.is_array) {
            if (!wrapped_it->is_array()) {
                errors.push_back(
                    std::string("Top-level block '") + spec.top_level_key +
                    "' must be an array.");
                return false;
            }
            if (wrapped_it->size() != 1 || !(*wrapped_it)[0].is_object()) {
                errors.push_back(
                    std::string("Top-level block '") + spec.top_level_key +
                    "' must contain exactly one object entry.");
                return false;
            }
            validation_metadata::walk_and_validate(
                (*wrapped_it)[0], block_def.config_type, spec.top_level_key + std::string("[0]"), errors, api_mode);
            if (errors.empty()) {
                output = (*wrapped_it)[0];
            }
        } else {
            if (!wrapped_it->is_object()) {
                errors.push_back(
                    std::string("Top-level block '") + spec.top_level_key +
                    "' must be an object.");
                return false;
            }
            validation_metadata::walk_and_validate(
                *wrapped_it, block_def.config_type, spec.top_level_key, errors, api_mode);
            if (errors.empty()) {
                output = *wrapped_it;
            }
        }
    } else if (block_def.is_union) {
        if (block_def.is_array) {
            if (!wrapped_it->is_array()) {
                errors.push_back(
                    std::string("Top-level block '") + spec.top_level_key +
                    "' must be an array.");
                return false;
            }
            if (wrapped_it->size() != 1 || !(*wrapped_it)[0].is_object()) {
                errors.push_back(
                    std::string("Top-level block '") + spec.top_level_key +
                    "' must contain exactly one object entry.");
                return false;
            }
            validate_union_instance((*wrapped_it)[0], spec.top_level_key + std::string("[0]"));
            if (errors.empty()) {
                output = (*wrapped_it)[0];
            }
        } else {
            if (!wrapped_it->is_object()) {
                errors.push_back(
                    std::string("Top-level block '") + spec.top_level_key +
                    "' must be an object.");
                return false;
            }
            validate_union_instance(*wrapped_it, spec.top_level_key);
            if (errors.empty()) {
                output = *wrapped_it;
            }
        }
    }

    return errors.empty();
}

} // namespace

bool read_freeform_input_file_to_json(const std::string& filename,
                                      json& output,
                                      std::vector<std::string>& errors,
                                      bool debug)
{
    g_enable_debug = debug;

    Document doc;
    if (!parse_dakota_file(filename, doc, false)) {
        errors.push_back("Failed to parse Dakota freeform input: " + filename);
        return false;
    }
    return parse_freeform_document_to_json(doc, output, errors, filename, debug);
}

json read_freeform_input_file_to_json(const std::string& filename,
                                      bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!read_freeform_input_file_to_json(filename, output, errors, debug)) {
        return throw_for_reader_errors("Failed to read freeform input file '" + filename + "'",
                                       errors);
    }
    return output;
}

bool read_freeform_input_string_to_json(const std::string& input,
                                        json& output,
                                        std::vector<std::string>& errors,
                                        bool debug,
                                        bool compute_fields)
{
    g_enable_debug = debug;

    Document doc;
    if (!parse_dakota_string(input, "<dakota-input-string>", doc, false)) {
        errors.push_back("Failed to parse Dakota freeform input string.");
        return false;
    }
    return parse_freeform_document_to_json(doc, output, errors,
                                           "<dakota-input-string>", debug,
                                           compute_fields);
}

json read_freeform_input_string_to_json(const std::string& input,
                                        bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!read_freeform_input_string_to_json(input, output, errors, debug)) {
        return throw_for_reader_errors("Failed to read freeform input string", errors);
    }
    return output;
}

bool read_freeform_input_string_to_json_as_written(const std::string& input,
                                                   json& output,
                                                   std::vector<std::string>& errors,
                                                   bool debug,
                                                   bool compute_fields)
{
    g_enable_debug = debug;

    Document doc;
    if (!parse_dakota_string(input, "<dakota-input-string>", doc, false)) {
        errors.push_back("Failed to parse Dakota freeform input string.");
        return false;
    }
    return parse_freeform_document_to_json(doc, output, errors,
                                           "<dakota-input-string>", debug,
                                           compute_fields,
                                           /*skip_defaults=*/true);
}

bool validate_json_input_to_json(const json& input,
                                 json& output,
                                 std::vector<std::string>& errors,
                                 bool debug)
{
    g_enable_debug = debug;

    output = input;
    if (!expand_json_input(output, errors, false)) {
        return false;
    }
    return validate_json_document_in_place(output, errors, debug);
}

json validate_json_input_to_json(const json& input,
                                 bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!validate_json_input_to_json(input, output, errors, debug)) {
        return throw_for_reader_errors("Failed to validate JSON input", errors);
    }
    return output;
}

bool validate_environment_block_json_to_json(const json& input,
                                             json& output,
                                             std::vector<std::string>& errors,
                                             bool debug)
{
    return validate_json_block_input_to_json(
        input, output, errors, {"environment", false}, debug);
}

json validate_environment_block_json_to_json(const json& input,
                                             bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!validate_environment_block_json_to_json(input, output, errors, debug)) {
        return throw_for_reader_errors("Failed to validate environment block JSON input",
                                       errors);
    }
    return output;
}

bool validate_method_block_json_to_json(const json& input,
                                        json& output,
                                        std::vector<std::string>& errors,
                                        bool debug)
{
    return validate_json_block_input_to_json(
        input, output, errors, {"method", true}, debug);
}

json validate_method_block_json_to_json(const json& input,
                                        bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!validate_method_block_json_to_json(input, output, errors, debug)) {
        return throw_for_reader_errors("Failed to validate method block JSON input",
                                       errors);
    }
    return output;
}

bool validate_model_block_json_to_json(const json& input,
                                       json& output,
                                       std::vector<std::string>& errors,
                                       bool debug)
{
    return validate_json_block_input_to_json(
        input, output, errors, {"model", true}, debug);
}

json validate_model_block_json_to_json(const json& input,
                                       bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!validate_model_block_json_to_json(input, output, errors, debug)) {
        return throw_for_reader_errors("Failed to validate model block JSON input",
                                       errors);
    }
    return output;
}

bool validate_variables_block_json_to_json(const json& input,
                                           json& output,
                                           std::vector<std::string>& errors,
                                           bool debug)
{
    return validate_json_block_input_to_json(
        input, output, errors, {"variables", true}, debug);
}

json validate_variables_block_json_to_json(const json& input,
                                           bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!validate_variables_block_json_to_json(input, output, errors, debug)) {
        return throw_for_reader_errors("Failed to validate variables block JSON input",
                                       errors);
    }
    return output;
}

bool validate_interface_block_json_to_json(const json& input,
                                           json& output,
                                           std::vector<std::string>& errors,
                                           bool debug)
{
    return validate_json_block_input_to_json(
        input, output, errors, {"interface", true}, debug);
}

json validate_interface_block_json_to_json(const json& input,
                                           bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!validate_interface_block_json_to_json(input, output, errors, debug)) {
        return throw_for_reader_errors("Failed to validate interface block JSON input",
                                       errors);
    }
    return output;
}

bool validate_responses_block_json_to_json(const json& input,
                                           json& output,
                                           std::vector<std::string>& errors,
                                           bool debug)
{
    return validate_json_block_input_to_json(
        input, output, errors, {"responses", true}, debug);
}

json validate_responses_block_json_to_json(const json& input,
                                           bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!validate_responses_block_json_to_json(input, output, errors, debug)) {
        return throw_for_reader_errors("Failed to validate responses block JSON input",
                                       errors);
    }
    return output;
}

bool read_json_input_file_to_json(const std::string& filename,
                                  json& output,
                                  std::vector<std::string>& errors,
                                  bool debug)
{
    json doc;
    if (!load_json_file(filename, doc, errors)) {
        return false;
    }
    return validate_json_input_to_json(doc, output, errors, debug);
}

json read_json_input_file_to_json(const std::string& filename,
                                  bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!read_json_input_file_to_json(filename, output, errors, debug)) {
        return throw_for_reader_errors("Failed to read JSON input file '" + filename + "'",
                                       errors);
    }
    return output;
}

bool read_json_input_string_to_json(const std::string& input,
                                    json& output,
                                    std::vector<std::string>& errors,
                                    bool debug)
{
    json doc;
    try {
        doc = json::parse(sanitize_json_for_parse(input));
        restore_inf_sentinels(doc);
    } catch (const json::parse_error& e) {
        errors.push_back(std::string("JSON parse error: ") + e.what());
        return false;
    }
    return validate_json_input_to_json(doc, output, errors, debug);
}

json read_json_input_string_to_json(const std::string& input,
                                    bool debug)
{
    json output;
    std::vector<std::string> errors;
    if (!read_json_input_string_to_json(input, output, errors, debug)) {
        return throw_for_reader_errors("Failed to read JSON input string", errors);
    }
    return output;
}

bool read_json_input_string_to_json_as_written(const std::string& input,
                                               json& output,
                                               std::vector<std::string>& errors,
                                               bool debug)
{
    json doc;
    try {
        doc = json::parse(sanitize_json_for_parse(input));
        restore_inf_sentinels(doc);
    } catch (const json::parse_error& e) {
        errors.push_back(std::string("JSON parse error: ") + e.what());
        return false;
    }
    g_enable_debug = debug;
    output = doc;
    if (!expand_json_input(output, errors, false, /*skip_defaults=*/true)) {
        return false;
    }
    if (!validate_json_document_in_place(output, errors, debug, false, /*compute_fields=*/false)) {
        return false;
    }
    return true;
}

bool read_input_file_to_json(const std::string& filename,
                             json& output,
                             std::vector<std::string>& errors,
                             InputFormat format,
                             bool debug)
{
    const InputFormat resolved = detect_input_format(filename, format);
    if (resolved == InputFormat::Json) {
        return read_json_input_file_to_json(filename, output, errors, debug);
    }
    return read_freeform_input_file_to_json(filename, output, errors, debug);
}

json read_input_file_to_json(const std::string& filename,
                             InputFormat format,
                             bool debug)
{
    const InputFormat resolved = detect_input_format(filename, format);
    if (resolved == InputFormat::Json) {
        return read_json_input_file_to_json(filename, debug);
    }
    return read_freeform_input_file_to_json(filename, debug);
}

} // namespace dakota
