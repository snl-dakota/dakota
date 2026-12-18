#include "dakota_parser.hpp"

#include "ast_to_json.hpp"
#include "dakota_default_expander.hpp"
#include "dakota_input_reader.hpp"
#include "dakota_json_input.hpp"
#include "json_to_ast.hpp"
#include "dakota_semantic_analyzer.hpp"
#include "dakota_validation_metadata.hpp"
#include "dakota_validator.hpp"

#include <filesystem>
#include <iostream>
#include <string>
#include <variant>

namespace {

std::string format_value(const dakota::Value& val)
{
    return std::visit([](auto&& arg) -> std::string {
        using T = std::decay_t<decltype(arg)>;
        if constexpr (std::is_same_v<T, std::string>) {
            return "'" + arg + "'";
        } else if constexpr (std::is_same_v<T, int64_t>) {
            return std::to_string(arg);
        } else if constexpr (std::is_same_v<T, double>) {
            return dakota::dsl_float_repr(arg);
        } else if constexpr (std::is_same_v<T, bool>) {
            return arg ? "true" : "false";
        }
        return "";
    }, val);
}

void print_keyword_dakota(const dakota::KeywordNode& kw, int indent = 0)
{
    std::string ind(indent * 2, ' ');

    std::cout << ind << kw.effective_name();

    bool all_bool_true = kw.has_param_values();
    for (const auto& v : kw.param_values) {
        if (!std::holds_alternative<bool>(v) || !std::get<bool>(v)) {
            all_bool_true = false;
            break;
        }
    }
    if (kw.has_param_values() && !all_bool_true) {
        std::cout << " = ";
        for (size_t i = 0; i < kw.param_values.size(); ++i) {
            if (i > 0) {
                std::cout << " ";
            }

            bool is_quoted = false;
            if (i < kw.original_value_strings.size()) {
                const auto& orig_str = kw.original_value_strings[i];
                if (orig_str.size() >= 2 &&
                    ((orig_str.front() == '\'' && orig_str.back() == '\'') ||
                     (orig_str.front() == '"'  && orig_str.back() == '"'))) {
                    std::string inner = orig_str.substr(1, orig_str.size() - 2);
                    std::cout << '\'' << inner << '\'';
                    is_quoted = true;
                }
            }
            if (!is_quoted) {
                std::cout << format_value(kw.param_values[i]);
            }
        }
    }

    std::cout << "\n";

    if (kw.has_children()) {
        for (const auto& [child_name, child_list] : kw.children) {
            for (const auto& child : child_list) {
                print_keyword_dakota(*child, indent + 1);
            }
        }
    }
}

void print_document_dakota(const dakota::Document& doc)
{
    bool first_block = true;

    for (const auto& block : doc.blocks) {
        if (!first_block) {
            std::cout << "\n";
        }
        first_block = false;

        std::cout << block.name << "\n";

        for (const auto& [kw_name, kw_list] : block.keywords) {
            (void)kw_name;
            for (const auto& kw : kw_list) {
                print_keyword_dakota(*kw, 1);
            }
        }
    }
}

void print_usage(const char* prog)
{
    std::cout << "Usage: " << prog << " [options] <input_file>\n\n";
    std::cout << "Input mode (auto-detected from .json extension by default):\n";
    std::cout << "  --json-input         Force JSON input mode (e.g. file lacks .json extension)\n";
    std::cout << "  --dsl-input          Force DSL input mode (overrides .json extension)\n";
    std::cout << "  --schema <path>      Deprecated; ignored\n";
    std::cout << "\nDSL-mode options:\n";
#ifdef DAKOTA_PARSER_TRACE
    std::cout << "  --trace              Enable grammar tracing\n";
#else
    std::cout << "  --trace              Enable grammar tracing"
                 " (not built in; -DDAKOTA_PARSER_TRACE=ON)\n";
#endif
    std::cout << "  --analyze            Analyze grammar for issues\n";
    std::cout << "  --json               Output in JSON format (always on for JSON input)\n";
    std::cout << "\nCommon options (both modes):\n";
    std::cout << "  --no-validate        Skip constraint/cross-field validation\n";
    std::cout << "  --no-semantic        Skip semantic analysis\n";
    std::cout << "  --no-computed        Validate but do not add computed fields; output is suitable as JSON input\n";
    std::cout << "  --no-defaults        Omit grammar defaults (fields inserted by the default expander,\n";
    std::cout << "                       including default union branches) from the output. Validation\n";
    std::cout << "                       still runs on the fully expanded document; only the output is\n";
    std::cout << "                       trimmed. Feeding the result back re-inserts the same defaults.\n";
    std::cout << "  --as-written         Combined --no-computed + --no-defaults. Output contains only\n";
    std::cout << "                       what the user wrote, with no grammar defaults and no computed\n";
    std::cout << "                       fields. Suitable for use as JSON input; round-trips exactly.\n";
    std::cout << "  --debug              Enable debug output\n";
    std::cout << "  -h, --help           Show this help message\n";
    std::cout << "\nExamples:\n";
    std::cout << "  " << prog << " study.in --json           # DSL input -> JSON output\n";
    std::cout << "  " << prog << " study.in --json --as-written  # as-written round-trip output\n";
    std::cout << "  " << prog << " study.json                # JSON input (auto-detected)\n";
    std::cout << "  " << prog << " study.txt --json-input    # JSON input (forced)\n";
    std::cout << "\n";
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    bool enable_trace    = false;
    bool do_analyze      = false;
    bool do_validate     = true;
    bool do_semantic     = true;
    bool output_json     = false;
    bool force_json_in   = false;
    bool force_dsl_in    = false;
    bool do_compute      = true;
    bool skip_defaults   = false;  // --no-defaults / --as-written
    std::string filename;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--trace") {
            enable_trace = true;
        } else if (arg == "--analyze") {
            do_analyze = true;
        } else if (arg == "--no-validate") {
            do_validate = false;
        } else if (arg == "--no-semantic") {
            do_semantic = false;
        } else if (arg == "--no-computed") {
            do_compute = false;
        } else if (arg == "--no-defaults") {
            skip_defaults = true;
        } else if (arg == "--as-written") {
            do_compute = false;
            skip_defaults = true;
        } else if (arg == "--json") {
            output_json = true;
        } else if (arg == "--json-input") {
            force_json_in = true;
        } else if (arg == "--dsl-input") {
            force_dsl_in = true;
        } else if (arg == "--schema") {
            if (i + 1 >= argc) {
                std::cerr << "Error: --schema requires a path argument\n";
                return 1;
            }
            ++i;
        } else if (arg == "--debug") {
            dakota::g_enable_debug = true;
        } else if (arg == "-h" || arg == "--help") {
            print_usage(argv[0]);
            return 0;
        } else if (arg[0] == '-') {
            std::cerr << "Unknown option: " << arg << "\n";
            print_usage(argv[0]);
            return 1;
        } else {
            filename = arg;
        }
    }

    if (filename.empty()) {
        std::cerr << "Error: No input file specified\n\n";
        print_usage(argv[0]);
        return 1;
    }

    if (!std::filesystem::exists(filename)) {
        std::cerr << "Error: File not found: " << filename << "\n";
        return 1;
    }

    if (force_json_in && force_dsl_in) {
        std::cerr << "Error: --json-input and --dsl-input are mutually exclusive\n";
        return 1;
    }

    bool json_input_mode;
    if (force_json_in) {
        json_input_mode = true;
    } else if (force_dsl_in) {
        json_input_mode = false;
    } else {
        const auto dot = filename.rfind('.');
        const std::string ext = (dot != std::string::npos) ? filename.substr(dot) : "";
        json_input_mode = (ext == ".json");
    }

    dakota::Document doc;
    if (json_input_mode) {
        // JSON input is converted to the AST and then follows the DSL path
        // below; its output is always JSON.
        if (dakota::g_enable_debug) {
            std::cout << "Input mode: JSON\n";
            std::cout << "File:       " << filename << "\n";
        }

        dakota::json input;
        std::vector<std::string> errors;
        if (!dakota::load_json_file(filename, input, errors) ||
            dakota::validation_metadata::check_json_structure(input, errors) > 0 ||
            !dakota::json_to_ast(input, doc, errors)) {
            for (const auto& e : errors) {
                std::cerr << "Error: " << e << "\n";
            }
            return 1;
        }
        if (dakota::g_enable_debug) {
            std::cout << "\u2713 JSON conversion successful\n";
        }
        output_json = true;
    } else {
        if (do_analyze) {
            std::cout << "\n=== Grammar Analysis ===\n";
            const size_t issues = dakota::analyze_all_grammars();
            std::cout << "\nTotal issues: " << issues << "\n\n";
            if (issues > 0) {
                return 1;
            }
        }

        if (dakota::g_enable_debug) {
            std::cout << "Input mode: DSL\n";
            std::cout << "Parsing: " << filename << "\n";
        }

        if (!dakota::parse_dakota_file(filename, doc, enable_trace)) {
            return 1;
        }

        if (dakota::g_enable_debug) {
            std::cout << "\u2713 Parse successful\n";
        }
    }

    if (do_validate) {
        if (dakota::g_enable_debug) {
            std::cout << "\nValidating constraints...\n";
        }
        if (!dakota::validate_document(doc)) {
            std::cerr << "\u2717 Validation failed\n";
            return 1;
        }
        if (dakota::g_enable_debug) {
            std::cout << "\u2713 Validation successful\n";
        }
    }

    if (do_semantic) {
        if (dakota::g_enable_debug) {
            std::cout << "\nPerforming semantic analysis...\n";
        }
        if (!dakota::analyze_semantics(doc)) {
            std::cerr << "\u2717 Semantic analysis failed\n";
            return 1;
        }
        if (dakota::g_enable_debug) {
            std::cout << "\u2713 Semantic analysis successful\n";
        }
    }

    if (dakota::g_enable_debug) {
        std::cout << "\nExpanding defaults...\n";
    }
    if (!dakota::expand_defaults(doc)) {
        std::cerr << "\u2717 Default expansion failed\n";
        return 1;
    }
    if (dakota::g_enable_debug) {
        std::cout << "\u2713 Default expansion successful\n";
    }

    // When --no-defaults (or --as-written) is active, build the user-only key
    // structure BEFORE validation so we can filter the validated output later.
    // (The filter uses J_user purely as a key reference; actual values come from
    //  the validated J_full.)
    dakota::json json_user;
    if (output_json && skip_defaults) {
        json_user = dakota::ast_to_json(doc, /*skip_defaults=*/true);
    }

    dakota::json json_output;
    if (output_json) {
        if (dakota::g_enable_debug) {
            std::cout << "\nConverting AST to JSON...\n";
        }
        json_output = dakota::ast_to_json(doc);
        if (dakota::g_enable_debug) {
            std::cout << "\u2713 Conversion successful\n";
        }
    }

    if (output_json) {
        dakota::validation_metadata::g_validation_debug = dakota::g_enable_debug;
        std::vector<std::string> val_errors;
        const int n_errors =
            dakota::validation_metadata::validate_json_document(json_output, val_errors,
                                                                 false, do_compute);
        if (n_errors > 0) {
            for (const auto& e : val_errors) {
                std::cerr << "Error: " << e << "\n";
            }
            return 1;
        }
    }

    if (dakota::g_enable_debug) {
        std::cout << "\n=== Summary ===\n";
        std::cout << "Blocks parsed: " << doc.blocks.size() << "\n";
        for (const auto& block : doc.blocks) {
            std::cout << "  - " << block.name << " (" << block.keywords.size()
                      << " keywords)\n";
        }
        std::cout << "\n\u2713 All checks passed!\n\n";
    }

    // Apply grammar-default filter after validation (preserves validation
    // normalizations on user-written values while dropping grammar defaults).
    if (output_json && skip_defaults) {
        json_output = dakota::filter_defaults(json_output, json_user);
    }

    if (output_json) {
        std::cout << dakota::json_to_string(json_output, 2) << "\n";
    } else {
        print_document_dakota(doc);
    }

    return 0;
}
