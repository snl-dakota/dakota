#include "DakotaVariables.hpp"
#include "DakotaResponse.hpp"
#ifdef DAKOTA_HOPS
#include "APPSOptimizer.hpp"
#endif
#ifdef HAVE_ACRO
#include "COLINOptimizer.hpp"
#include "PEBBLMinimizer.hpp"
#endif
#ifdef HAVE_CONMIN
#include "CONMINOptimizer.hpp"
#endif
#ifdef HAVE_DOT
#include "DOTOptimizer.hpp"
#endif
#ifdef HAVE_JEGA
#include "JEGAOptimizer.hpp"
#endif
#ifdef HAVE_NCSU
#include "NCSUOptimizer.hpp"
#endif
#ifdef HAVE_NOMAD
#include "NomadOptimizer.hpp"
#endif
#ifdef HAVE_NPSOL
#include "NPSOLOptimizer.hpp"
#endif
#ifdef HAVE_NLPQL
#include "NLPQLPOptimizer.hpp"
#endif
#ifdef HAVE_NL2SOL
#include "NL2SOLLeastSq.hpp"
#endif
#ifdef HAVE_NCSU
#include "EffGlobalMinimizer.hpp"
#endif
#ifdef HAVE_ROL
#include "DakotaROLOptimizer.hpp"
#endif
#include "ParamStudy.hpp"
#include "NonDGlobalSingleInterval.hpp"
#include "NonDLHSSingleInterval.hpp"
#include "NonDLocalSingleInterval.hpp"
#include "RichExtrapVerification.hpp"
#include "NonlinearCGOptimizer.hpp"
#ifdef HAVE_NOWPAC
#include "NOWPACOptimizer.hpp"
#endif
#include "OptDartsOptimizer.hpp"
#ifdef HAVE_OPTPP
#include "SNLLLeastSq.hpp"
#include "SNLLOptimizer.hpp"
#endif
#ifdef HAVE_NPSOL
#include "NLSSOLLeastSq.hpp"
#endif
#ifdef HAVE_DDACE
#include "DDACEDesignCompExp.hpp"
#endif
#ifdef HAVE_FSUDACE
#include "FSUDesignCompExp.hpp"
#endif
#ifdef HAVE_PSUADE
#include "PSUADEDesignCompExp.hpp"
#endif
// ExtPythonMethod include not needed for di_construction tests.
// See NOTE near end of file for explanation.
#include "ConcurrentMetaIterator.hpp"
#include "DataFitSurrModel.hpp"
#include "EnsembleSurrModel.hpp"
#ifndef _WIN32
#include "ForkApplicInterface.hpp"
#else
#include "SpawnApplicInterface.hpp"
#endif
#include "dakota_input_reader.hpp"
#include "dakota_parser.hpp"
#include "dakota_default_expander.hpp"
#include "InstructionMaterializer.hpp"
#include "LibraryRuntimeSupport.hpp"
#include "MPIManager.hpp"
#include "NestedModel.hpp"
#include "NonDLHSSampling.hpp"
#include "OutputManager.hpp"
#include "ParallelLibrary.hpp"
#include "ProgramOptions.hpp"
#include "EnsembleSurrModel.hpp"
#include "SimulationModel.hpp"
#include "Study.hpp"
#include "StudyServices.hpp"
#include "RunOptions.hpp"
#include "WorkdirHelper.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

using json = nlohmann::json;

namespace Dakota {
namespace {

struct ExplicitRuntime {
  ExplicitRuntime():
    mpiManager(),
    programOptions(mpiManager.world_rank()),
    outputManager(std::make_shared<OutputManager>(
      programOptions, mpiManager.world_rank(), mpiManager.mpirun_flag())),
    runOptions(std::make_shared<RunOptions>(programOptions.user_modes())),
    parallelLibrary(std::make_shared<ParallelLibrary>(
      mpiManager, programOptions, *outputManager)),
    services(std::make_shared<StudyServices>(
      parallelLibrary, outputManager, runOptions))
  {
    WorkdirHelper::initialize();
    outputManager->push_output_tag("", programOptions, false, false);
  }

  ~ExplicitRuntime()
  {
    outputManager->pop_output_tag();
  }

  MPIManager mpiManager;
  ProgramOptions programOptions;
  std::shared_ptr<OutputManager> outputManager;
  std::shared_ptr<RunOptions> runOptions;
  std::shared_ptr<ParallelLibrary> parallelLibrary;
  std::shared_ptr<StudyServices> services;
};

std::shared_ptr<Interface> make_test_interface(
  const IRStore& interface_store, std::shared_ptr<StudyServices> services)
{
#ifndef _WIN32
  return std::make_shared<ForkApplicInterface>(interface_store, std::move(services));
#else
  return std::make_shared<SpawnApplicInterface>(interface_store, std::move(services));
#endif
}

// Helper: validate a JSON block through the appropriate per-block validator
// (which adds computed fields such as _computed_descriptors) before
// materializing it.  Real callers (Study.cpp, the Python path) always
// validate first; this helper brings unit-test materializations in line.
static IRStore materialize_validated(InstructionMaterializer& materializer,
                                     const json& j,
                                     irgen::BlockType bt)
{
  switch (bt) {
    case irgen::BlockType::Environment:
      return materializer.materialize_block(
        dakota::validate_environment_block_json_to_json(j), bt);
    case irgen::BlockType::Method:
      return materializer.materialize_block(
        dakota::validate_method_block_json_to_json(j), bt);
    case irgen::BlockType::Model:
      return materializer.materialize_block(
        dakota::validate_model_block_json_to_json(j), bt);
    case irgen::BlockType::Variables:
      return materializer.materialize_block(
        dakota::validate_variables_block_json_to_json(j), bt);
    case irgen::BlockType::Interface:
      return materializer.materialize_block(
        dakota::validate_interface_block_json_to_json(j), bt);
    case irgen::BlockType::Responses:
      return materializer.materialize_block(
        dakota::validate_responses_block_json_to_json(j), bt);
    default:
      return materializer.materialize_block(j, bt);
  }
}

void materialize_pilot_blocks(InstructionMaterializer& materializer,
                              IRStore& method_store,
                              IRStore& variables_store,
                              IRStore& responses_store,
                              IRStore& interface_store,
                              IRStore& model_store)
{
  const json method_json = {
    {"sampling", {
      {"sample_type", {{"lhs", true}}},
      {"samples", 10},
      {"seed", 1234}
    }}
  };

  const json variables_json = {
    {"active", {{"all", true}}},
    {"uniform_uncertain", {
      {"count", 2},
      {"descriptors", {"x1", "x2"}},
      {"lower_bounds", {0.0, 0.0}},
      {"upper_bounds", {1.0, 1.0}}
    }}
  };

  const json responses_json = {
    {"response_type", {{"response_functions", {{"count", 1}}}}},
    {"descriptors", {"f"}},
    {"gradient_type", {{"no_gradients", true}}},
    {"hessian_type", {{"no_hessians", true}}}
  };

  const json interface_json = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"fork", json::object()}}}
    }}
  };

  const json model_json = {{"single", json::object()}};

  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  variables_store = materialize_validated(materializer, variables_json, irgen::BlockType::Variables);
  responses_store = materialize_validated(materializer, responses_json, irgen::BlockType::Responses);
  interface_store = materialize_validated(materializer, interface_json, irgen::BlockType::Interface);
  model_store = materialize_validated(materializer, model_json, irgen::BlockType::Model);
}

IRStore make_nested_model_store(const IRStore& base_model_store)
{
  IRStore nested_model_store = base_model_store;
  nested_model_store.set_value("type", String("nested"));
  return nested_model_store;
}

IRStore make_ensemble_surrogate_model_store(InstructionMaterializer& materializer)
{
  const json model_json = {
    {"ensemble_surrogate", {
      {"ensemble", {
        {"truth_model_pointer", {
          {"pointer", "truth_model"},
          {"approximation_models", {"approximation_model"}}
        }}
      }}
    }}
  };

  return materializer.materialize_block(
    dakota::validate_model_block_json_to_json(model_json),
    irgen::BlockType::Model);
}

IRStore make_concurrent_multistart_store(InstructionMaterializer& materializer)
{
  const json method_json = {
    {"multi_start", {
      {"sub_method", {{"method_name", {{"method_name", "sampling"}}}}},
      {"starting_points", {0.1, 0.2, 0.3, 0.4}}
    }}
  };

  return materialize_validated(materializer, method_json, irgen::BlockType::Method);
}

void materialize_default_opt_blocks(InstructionMaterializer& materializer,
                                    IRStore& variables_store,
                                    IRStore& responses_store,
                                    IRStore& interface_store,
                                    IRStore& model_store, bool mixed_variables = true)
{

   json domain_obj = mixed_variables ? json{{"mixed", true}} : json{{"relaxed", true}};
   
   const json variables_json = {
     {"domain", domain_obj},
     {"continuous_design", {
       {"count", 2},
       {"descriptors", {"x1", "x2"}},
       {"initial_point", {0.9, 1.1}},
       {"lower_bounds", {0.5, 0.5}},
       {"upper_bounds", {5.8, 2.9}}
     }}
   };

  std::cout << "Variables_json: " << variables_json << std::endl;
  const json responses_json = {
    {"response_type", {{"objective_functions", {{"count", 1}}}}},
    {"descriptors", {"f"}},
    {"gradient_type", {{"analytic_gradients", true}}},
    {"hessian_type", {{"no_hessians", true}}}
  };

  const json interface_json = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"fork", json::object()}}}
    }}
  };

  const json model_json = {{"single", json::object()}};

  variables_store = materialize_validated(materializer, variables_json, irgen::BlockType::Variables);
  responses_store = materialize_validated(materializer, responses_json, irgen::BlockType::Responses);
  interface_store = materialize_validated(materializer, interface_json, irgen::BlockType::Interface);
  model_store = materialize_validated(materializer, model_json, irgen::BlockType::Model);
}

void materialize_default_lsq_blocks(InstructionMaterializer& materializer,
                                    IRStore& variables_store,
                                    IRStore& responses_store,
                                    IRStore& interface_store,
                                    IRStore& model_store)
{
  const json variables_json = {
    {"continuous_design", {
      {"count", 2},
      {"descriptors", {"x1", "x2"}},
      {"initial_point", {0.9, 1.1}},
      {"lower_bounds", {0.5, 0.5}},
      {"upper_bounds", {5.8, 2.9}}
    }}
  };

  const json responses_json = {
    {"response_type", {{"calibration_terms", {{"count", 1}}}}},
    {"descriptors", {"r1"}},
    {"gradient_type", {{"analytic_gradients", true}}},
    {"hessian_type", {{"no_hessians", true}}}
  };

  const json interface_json = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"fork", json::object()}}}
    }}
  };

  const json model_json = {{"single", json::object()}};

  variables_store = materialize_validated(materializer, variables_json, irgen::BlockType::Variables);
  responses_store = materialize_validated(materializer, responses_json, irgen::BlockType::Responses);
  interface_store = materialize_validated(materializer, interface_json, irgen::BlockType::Interface);
  model_store = materialize_validated(materializer, model_json, irgen::BlockType::Model);
}

void materialize_default_interval_blocks(InstructionMaterializer& materializer,
                                         IRStore& variables_store,
                                         IRStore& responses_store,
                                         IRStore& interface_store,
                                         IRStore& model_store)
{
  const json variables_json = {
    {"continuous_interval_uncertain", {
      {"count", 2},
      {"descriptors", {"x1", "x2"}},
      {"lower_bounds", {0.0, 0.0}},
      {"upper_bounds", {1.0, 1.0}},
      {"interval_probabilities", {1.0, 1.0}}
    }}
  };

  const json responses_json = {
    {"response_type", {{"response_functions", {{"count", 1}}}}},
    {"descriptors", {"f"}},
    {"gradient_type", {{"no_gradients", true}}},
    {"hessian_type", {{"no_hessians", true}}}
  };

  const json interface_json = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"fork", json::object()}}}
    }}
  };

  const json model_json = {{"single", json::object()}};

  variables_store = materialize_validated(materializer, variables_json, irgen::BlockType::Variables);
  responses_store = materialize_validated(materializer, responses_json, irgen::BlockType::Responses);
  interface_store = materialize_validated(materializer, interface_json, irgen::BlockType::Interface);
  model_store = materialize_validated(materializer, model_json, irgen::BlockType::Model);
}

void materialize_default_local_interval_blocks(InstructionMaterializer& materializer,
                                               IRStore& variables_store,
                                               IRStore& responses_store,
                                               IRStore& interface_store,
                                               IRStore& model_store)
{
  const json variables_json = {
    {"continuous_interval_uncertain", {
      {"count", 2},
      {"descriptors", {"x1", "x2"}},
      {"lower_bounds", {0.0, 0.0}},
      {"upper_bounds", {1.0, 1.0}},
      {"interval_probabilities", {1.0, 1.0}}
    }}
  };

  const json responses_json = {
    {"response_type", {{"response_functions", {{"count", 1}}}}},
    {"descriptors", {"f"}},
    {"gradient_type", {{"analytic_gradients", true}}},
    {"hessian_type", {{"no_hessians", true}}}
  };

  const json interface_json = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"fork", json::object()}}}
    }}
  };

  const json model_json = {{"single", json::object()}};

  variables_store = materialize_validated(materializer, variables_json, irgen::BlockType::Variables);
  responses_store = materialize_validated(materializer, responses_json, irgen::BlockType::Responses);
  interface_store = materialize_validated(materializer, interface_json, irgen::BlockType::Interface);
  model_store = materialize_validated(materializer, model_json, irgen::BlockType::Model);
}

void materialize_default_verification_blocks(InstructionMaterializer& materializer,
                                             IRStore& variables_store,
                                             IRStore& responses_store,
                                             IRStore& interface_store,
                                             IRStore& model_store)
{
  const json variables_json = {
    {"continuous_state", {
      {"count", 2},
      {"descriptors", {"h1", "h2"}},
      {"initial_state", {0.25, 0.125}}
    }}
  };

  const json responses_json = {
    {"response_type", {{"response_functions", {{"count", 1}}}}},
    {"descriptors", {"f"}},
    {"gradient_type", {{"no_gradients", true}}},
    {"hessian_type", {{"no_hessians", true}}}
  };

  const json interface_json = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"fork", json::object()}}}
    }}
  };

  const json model_json = {{"single", json::object()}};

  variables_store = materialize_validated(materializer, variables_json, irgen::BlockType::Variables);
  responses_store = materialize_validated(materializer, responses_json, irgen::BlockType::Responses);
  interface_store = materialize_validated(materializer, interface_json, irgen::BlockType::Interface);
  model_store = materialize_validated(materializer, model_json, irgen::BlockType::Model);
}

TEST(di_construction_tests, can_construct_pilot_components_from_irstores_with_default_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  auto services = std::make_shared<StudyServices>();
  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  std::shared_ptr<Interface> interface = make_test_interface(
    interface_store, services);
  auto model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, services);
  NonDLHSSampling sampling(method_store, model, services);

  EXPECT_EQ(variables->tv(), 2);
  EXPECT_EQ(response.num_functions(), 1);
  EXPECT_EQ(model->current_response().num_functions(), 1);
  EXPECT_EQ(sampling.sampling_scheme(), SUBMETHOD_LHS);
}

TEST(di_construction_tests, parser_validates_unwrapped_method_json_for_materialization)
{
  const json method_fragment = {
    {"sampling", {
      {"sample_type", {{"lhs", true}}},
      {"samples", 10},
      {"seed", 1234}
    }}
  };

  const json validated_method =
    dakota::validate_method_block_json_to_json(method_fragment);

  ASSERT_TRUE(validated_method.is_object());
  ASSERT_TRUE(validated_method.contains("sampling"));

  InstructionMaterializer materializer;
  const IRStore method_store =
    materializer.materialize_block(validated_method, irgen::BlockType::Method);

  EXPECT_EQ(method_store.get<int>("samples"), 10);
  EXPECT_EQ(method_store.get<int>("random_seed"), 1234);
}

TEST(di_construction_tests, parser_validates_unwrapped_variables_json_for_materialization)
{
  const json variables_fragment = {
    {"active", {{"all", true}}},
    {"uniform_uncertain", {
      {"count", 2},
      {"descriptors", {"x1", "x2"}},
      {"lower_bounds", {0.0, 0.0}},
      {"upper_bounds", {1.0, 1.0}}
    }}
  };

  const json validated_variables =
    dakota::validate_variables_block_json_to_json(variables_fragment);

  ASSERT_TRUE(validated_variables.is_object());
  ASSERT_TRUE(validated_variables.contains("uniform_uncertain"));

  InstructionMaterializer materializer;
  const IRStore variables_store =
    materializer.materialize_block(validated_variables, irgen::BlockType::Variables);
  auto variables = Variables::temp_create(variables_store);

  EXPECT_EQ(variables->tv(), 2);
}

TEST(di_construction_tests, study_factories_construct_components_from_json_fragments)
{
  const json method_json = {
    {"sample_type", {{"lhs", true}}},
    {"samples", 10},
    {"seed", 1234}
  };

  const json variables_json = {
    {"active", {{"all", true}}},
    {"uniform_uncertain", {
      {"count", 2},
      {"descriptors", {"x1", "x2"}},
      {"lower_bounds", {0.0, 0.0}},
      {"upper_bounds", {1.0, 1.0}}
    }}
  };

  const json responses_json = {
    {"response_type", {{"response_functions", {{"count", 1}}}}},
    {"descriptors", {"f"}},
    {"gradient_type", {{"no_gradients", true}}},
    {"hessian_type", {{"no_hessians", true}}}
  };

  const json interface_json = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"fork", json::object()}}}
    }}
  };

  Study study;

  auto variables = study.variables(variables_json);
  Response response = study.responses(responses_json, *variables);
  auto interface = study.interface(interface_json);
  auto model = study.model().single(json::object(), variables, interface, response);
  auto sampling = study.method().sampling(method_json, model);

  EXPECT_EQ(variables->tv(), 2);
  EXPECT_EQ(response.num_functions(), 1);
  EXPECT_EQ(model->current_response().num_functions(), 1);
  EXPECT_EQ(sampling->sampling_scheme(), SUBMETHOD_LHS);
}

TEST(di_construction_tests, study_factory_constructs_data_fit_surrogates)
{
  const json variables_json = {
    {"continuous_design", {
      {"count", 2}, {"descriptors", {"x1", "x2"}},
      {"initial_point", {0.0, 0.0}},
      {"lower_bounds", {-1.0, -1.0}},
      {"upper_bounds", {1.0, 1.0}}
    }}
  };
  const json responses_json = {
    {"response_type", {{"response_functions", {{"count", 1}}}}},
    {"descriptors", {"f"}},
    {"gradient_type", {{"analytic_gradients", true}}},
    {"hessian_type", {{"analytic_hessians", true}}}
  };
  const json interface_json = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"fork", json::object()}}}
    }}
  };

  Study study;
  auto variables = study.variables(variables_json);
  const Response response = study.responses(responses_json, *variables);
  auto interface = study.interface(interface_json);
  auto truth = study.model().single(
    json::object(), variables, interface, response);

  auto local = study.model().local_surrogate(
    {{"taylor_series", true}, {"truth_model_pointer", "DI"}},
    truth, variables, response);
  auto multipoint = study.model().multipoint_surrogate(
    {{"type", {{"tana", true}}},
     {"truth_model_pointer", "DI"}},
    truth, variables, response);
  auto global = study.model().global_surrogate(
    {{"type", {{"polynomial", {
       {"order", {{"quadratic", true}}}
     }}}},
     {"build_data", {{"truth_model_pointer", "DI"}}}},
    variables, response, truth);

  auto dace = study.method().sampling(
    {{"sample_type", {{"lhs", true}}}, {"samples", 4}, {"seed", 17}},
    truth);
  auto dace_global = study.model().global_surrogate(
    {{"type", {{"polynomial", {
       {"order", {{"linear", true}}}
     }}}},
     {"build_data", {{"dace_method_pointer", {{"pointer", "DI"}}}}}},
    variables, response, nullptr, dace);

  EXPECT_EQ(local->surrogate_type(), "local_taylor");
  EXPECT_EQ(multipoint->surrogate_type(), "multipoint_tana");
  EXPECT_EQ(global->surrogate_type(), "global_polynomial");
  EXPECT_EQ(dace_global->truth_model(), truth);

  EXPECT_THROW(
    study.model().local_surrogate(
      {{"taylor_series", true}, {"truth_model_pointer", "DI"}},
      nullptr, variables, response),
    std::invalid_argument);
  EXPECT_THROW(
    study.model().global_surrogate(
      {{"type", {{"polynomial", {
         {"order", {{"linear", true}}}
       }}}},
       {"build_data", {{"dace_method_pointer", {{"pointer", "DI"}}}}}},
      variables, response, truth, dace),
    std::invalid_argument);

  // TODO(recast-function-train-di): replace this rejection with successful
  // truth-model and DACE execution coverage after the RecastModel refactor.
  EXPECT_THROW(
    study.model().global_surrogate(
      {{"type", {{"function_train", json::object()}}},
       {"build_data", {{"truth_model_pointer", "DI"}}}},
      variables, response, truth),
    std::runtime_error);

  Study other_study;
  EXPECT_THROW(
    other_study.model().local_surrogate(
      {{"taylor_series", true}, {"truth_model_pointer", "DI"}},
      truth, variables, response),
    std::runtime_error);
}

TEST(di_construction_tests, study_irstore_factories_accept_materialized_configuration)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);
  Study study;
  auto variables = study.variables(variables_store);
  const Response response = study.responses(responses_store, *variables);
  EXPECT_EQ(variables->tv(), Variables::temp_create(variables_store)->tv());
  EXPECT_EQ(response.num_functions(),
            Response(responses_store, *variables).num_functions());

  // Direct C++ JSON callers still receive input validation: an unknown
  // property (initial_point_user_provided was removed in step 7) is rejected
  // as an unexpected property because additionalProperties is false.
  const json invalid_variables = {{"uniform_uncertain", {
    {"count", 2}, {"lower_bounds", {0.0, 0.0}},
    {"upper_bounds", {1.0, 1.0}}, {"initial_point_user_provided", false}
  }}};
  EXPECT_THROW(study.variables(invalid_variables), std::runtime_error);
}

TEST(di_construction_tests, default_study_constructs_coherent_services)
{
  Study study;

  ASSERT_TRUE(study.services());
  ASSERT_TRUE(study.parallel_library());
  ASSERT_TRUE(study.output_manager());
  ASSERT_TRUE(study.run_options());
  EXPECT_EQ(study.services()->parallel_library_ptr(),
            study.parallel_library().get());
  EXPECT_EQ(study.services()->output_manager_ptr(),
            study.output_manager().get());
  EXPECT_EQ(study.services()->run_options_ptr(),
            study.run_options().get());
}

TEST(di_construction_tests, study_config_output_precision_reaches_output_manager)
{
  const int saved_precision = Dakota::write_precision;

  StudyConfig config;
  config.output.precision = 12;
  Study study(config);

  EXPECT_EQ(study.output_manager()->write_precision(), 12);
  Dakota::write_precision = saved_precision;
}

TEST(di_construction_tests, study_config_run_defaults_to_all_phases)
{
  Study study;
  const RunOptions& run_options = *study.run_options();

  EXPECT_TRUE(run_options.preRun);
  EXPECT_TRUE(run_options.run);
  EXPECT_TRUE(run_options.postRun);
  EXPECT_FALSE(run_options.requestedUserModes);
}

TEST(di_construction_tests, study_config_run_preserves_explicit_phase_selection)
{
  StudyConfig config;
  config.run.run = true;
  config.run.preRunOutput = "pre.out";
  Study study(config);
  const RunOptions& run_options = *study.run_options();

  EXPECT_FALSE(run_options.preRun);
  EXPECT_TRUE(run_options.run);
  EXPECT_FALSE(run_options.postRun);
  EXPECT_TRUE(run_options.requestedUserModes);
  EXPECT_EQ(run_options.preRunOutput, "pre.out");
}

TEST(di_construction_tests, study_factory_constructs_process_interface)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  Study study;
  auto interface = study.interface(interface_store);

  ASSERT_TRUE(interface);
#ifndef _WIN32
  EXPECT_TRUE(std::dynamic_pointer_cast<ForkApplicInterface>(interface));
#else
  EXPECT_TRUE(std::dynamic_pointer_cast<SpawnApplicInterface>(interface));
#endif
  EXPECT_EQ(interface->parallel_library_ptr(), study.parallel_library().get());
  EXPECT_EQ(interface->output_manager_ptr(), study.output_manager().get());
}

TEST(di_construction_tests, study_factories_construct_components_with_shared_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  Study study;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = study.interface(interface_store);
  auto model = study.model().single(model_store, variables, interface, response);
  auto sampling = study.method().sampling(method_store, model);

  ASSERT_TRUE(model);
  ASSERT_TRUE(sampling);
  EXPECT_EQ(model->parallel_library_ptr(), study.parallel_library().get());
  EXPECT_EQ(model->output_manager_ptr(), study.output_manager().get());
  EXPECT_EQ(model->run_options_ptr(), study.run_options().get());
  EXPECT_EQ(sampling->parallel_library_ptr(), study.parallel_library().get());
  EXPECT_EQ(sampling->output_manager_ptr(), study.output_manager().get());
  EXPECT_EQ(sampling->run_options_ptr(), study.run_options().get());
}

TEST(di_construction_tests, can_construct_pilot_components_from_irstores_with_explicit_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  std::shared_ptr<Interface> interface = make_test_interface(
    interface_store, runtime.services);
  auto model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);
  NonDLHSSampling sampling(method_store, model, runtime.services);

  EXPECT_EQ(interface->parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(model->parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(model->output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(sampling.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(sampling.run_options_ptr(), runtime.runOptions.get());
}

TEST(di_construction_tests, throws_on_inconsistent_parent_child_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(
    interface_store, runtime_a.services);

  EXPECT_THROW(
    std::make_shared<SimulationModel>(
      model_store, variables, interface, response, runtime_b.services),
    std::runtime_error);
}

TEST(di_construction_tests, validate_services_accepts_matching_multiple_dependencies)
{
  ExplicitRuntime runtime;

  EXPECT_NO_THROW(detail::validate_services(
    "Owner", runtime.services,
    {detail::RuntimeDependency("dep_a", runtime.services.get()),
     detail::RuntimeDependency("dep_b", runtime.services.get())}));
}

TEST(di_construction_tests, validate_services_ignores_null_dependencies)
{
  ExplicitRuntime runtime;

  EXPECT_NO_THROW(detail::validate_services(
    "Owner", runtime.services,
    {detail::RuntimeDependency("dep", static_cast<const StudyServices*>(nullptr))}));
}

TEST(di_construction_tests, validate_services_throws_on_missing_owner_services)
{
  EXPECT_THROW(
    detail::validate_services("Owner", std::shared_ptr<StudyServices>()),
    std::runtime_error);
}

TEST(di_construction_tests, validate_services_throws_on_conflicting_multiple_dependencies)
{
  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  EXPECT_THROW(
    detail::validate_services(
      "Owner", runtime_a.services,
      {detail::RuntimeDependency("dep_a", runtime_a.services.get()),
       detail::RuntimeDependency("dep_b", runtime_b.services.get())}),
    std::runtime_error);
}

TEST(di_construction_tests, study_services_can_construct_owned_default_bundle)
{
  auto services = std::make_shared<StudyServices>();

  ASSERT_TRUE(services->parallel_library_ptr());
  ASSERT_TRUE(services->output_manager_ptr());
  ASSERT_TRUE(services->run_options_ptr());
}

TEST(di_construction_tests, can_construct_concurrent_meta_iterator_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore sampling_method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, sampling_method_store, variables_store,
                           responses_store, interface_store, model_store);
  IRStore concurrent_method_store = make_concurrent_multistart_store(materializer);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(
    interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);
  auto sub_iterator = std::make_shared<NonDLHSSampling>(
    sampling_method_store, simulation_model, runtime.services);

  ConcurrentMetaIterator concurrent_iterator(
    concurrent_method_store, sub_iterator, runtime.services);

  EXPECT_EQ(concurrent_iterator.parallel_library_ptr(),
            runtime.parallelLibrary.get());
  EXPECT_EQ(concurrent_iterator.iterated_model().get(), simulation_model.get());
}

#ifdef HAVE_DOT
struct DOTTestTraits {
  using OptimizerT = DOTOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"dot_bfgs", {
        {"max_iterations", 10},
        {"convergence_tolerance", 1.e-4},
        {"constraint_tolerance", 0.0}
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "DOT";
};
#endif

#ifdef DAKOTA_HOPS
struct APPSTestTraits {
  using OptimizerT = APPSOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"asynch_pattern_search", {
        {"variable_tolerance", 1.e-10},
        {"synchronization", {{"blocking", true}}}
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "APPS";
};
#endif

#ifdef HAVE_ACRO
struct COLINTestTraits {
  using OptimizerT = COLINOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"coliny_ea", {
        {"seed", 11011011},
        {"population_size", 100},
        {"fitness_type", {{"merit_function", true}}},
        {"mutation_type", {{"strategy", {{"offset_normal", json::object()}}}}},
        {"mutation_rate", 1.0},
        {"crossover_type", {{"two_point", true}}},
        {"crossover_rate", 0.0}
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "COLIN";
};

struct PebblTestTraits {
  using OptimizerT = PebbldMinimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"branch_and_bound", {
        {"sub_method", {{"method_pointer", "NLP"}}}
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "Pebbl";
};
#endif

#ifdef HAVE_CONMIN
struct CONMINTestTraits {
  using OptimizerT = CONMINOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"conmin_mfd", {
        {"max_iterations", 10},
        {"convergence_tolerance", 1.e-4}
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "CONMIN";
};
#endif

#ifdef HAVE_JEGA
struct JEGATestTraits {
  using OptimizerT = JEGAOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"moga", {
        {"seed", 1234},
        {"max_function_evaluations", 100}
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "JEGA";
};
#endif

#ifdef HAVE_NCSU
struct NCSUTestTraits {
  using OptimizerT = NCSUOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"ncsu_direct", json::object()}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "NCSU";
};
#endif

#ifdef HAVE_ROL
struct ROLTestTraits {
  using OptimizerT = ROLOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"rol", {
        {"gradient_tolerance",   1.0e-3},
        {"constraint_tolerance", 1.0e-3},
        {"variable_tolerance",   1.0e-3},
        {"max_iterations",       10    }
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "ROL";
};
#endif

#ifdef HAVE_NOMAD
struct NomadTestTraits {
  using OptimizerT = NomadOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"mesh_adaptive_search", json::object()}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "Nomad";
};
#endif

#ifdef HAVE_NPSOL
struct NPSOLTestTraits {
  using OptimizerT = NPSOLOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"npsol_sqp", {
        {"verify_level", -1},
        {"function_precision", 1.e-10},
        {"linesearch_tolerance", 0.9},
        {"max_iterations", 10},
        {"convergence_tolerance", 1.e-4}
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "NPSOL";
};
#endif

#ifdef HAVE_NLPQL
struct NLPQLPTestTraits {
  using OptimizerT = NLPQLPOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"nlpql_sqp", json::object()}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "NLPQL";
};
#endif

struct NonlinearCGTestTraits {
  using OptimizerT = NonlinearCGOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"nonlinear_cg", {
        {"max_iterations", 10},
        {"convergence_tolerance", 1.e-4}
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "NonlinearCG";
};

#ifdef HAVE_NOWPAC
struct NOWPACTestTraits {
  using OptimizerT = NOWPACOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = { {"nowpac", json::object()} };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "NOWPAC";
};

struct SNOWPACTestTraits {
  using OptimizerT = NOWPACOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = { {"snowpac", {{"seed", 1234}}} };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "SNOWPAC";
};
#endif

struct OptDartsTestTraits {
  using OptimizerT = OptDartsOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"genie_opt_darts", {
        {"seed", 1234}
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "OptDarts";
};

#ifdef HAVE_OPTPP
struct SNLLTestTraits {
  using OptimizerT = SNLLOptimizer;

  static IRStore make_method_store(InstructionMaterializer& materializer) {
    const json method_json = {
      {"optpp_q_newton", {
        {"max_iterations", 10},
        {"convergence_tolerance", 1.e-4}
      }}
    };

    return materialize_validated(materializer, method_json, irgen::BlockType::Method);
  }

  static constexpr const char* name = "SNLL";
};
#endif

template <class Traits>
class di_construction_tests_typed : public ::testing::Test {};

using OptimizerTraits =
        ::testing::Types<
#ifdef HAVE_DOT
                DOTTestTraits,
#endif
#ifdef DAKOTA_HOPS
                APPSTestTraits,
#endif
#ifdef HAVE_ACRO
                COLINTestTraits,
#endif
#ifdef HAVE_CONMIN
                CONMINTestTraits,
#endif
#ifdef HAVE_JEGA
                JEGATestTraits,
#endif
#ifdef HAVE_NCSU
                NCSUTestTraits,
#endif
#ifdef HAVE_ROL
                ROLTestTraits,
#endif
#ifdef HAVE_NOMAD
                NomadTestTraits,
#endif
#ifdef HAVE_NPSOL
                NPSOLTestTraits,
#endif
#ifdef HAVE_NLPQL
                NLPQLPTestTraits,
#endif
#ifdef HAVE_NOWPAC
                NOWPACTestTraits,
                SNOWPACTestTraits,
#endif
#ifdef HAVE_OPTPP
                SNLLTestTraits,
#endif
//                NonlinearCGTestTraits, // need to remove bounds from variables
                                         // or find a setting that supports them
                OptDartsTestTraits
              >;
TYPED_TEST_SUITE(di_construction_tests_typed, OptimizerTraits);

TYPED_TEST(di_construction_tests_typed, can_construct_optimizer_from_irstore)
{
  using Traits = TypeParam;
  using OptimizerT = typename Traits::OptimizerT;

  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  method_store = Traits::make_method_store(materializer);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);

  auto simulation_model = std::make_shared<SimulationModel>(
      model_store, variables, interface, response, runtime.services);

  OptimizerT optimizer(method_store, simulation_model, runtime.services);

  EXPECT_EQ(optimizer.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(optimizer.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(optimizer.iterated_model().get(), simulation_model.get());
}

#if defined(HAVE_ACRO) && defined(HAVE_OPTPP)
TEST(di_construction_tests, pebbl_minimizer_uses_injected_method)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  method_store = PebblTestTraits::make_method_store(materializer);
  const IRStore sub_store = SNLLTestTraits::make_method_store(materializer);
  const IRStore name_store = materialize_validated(materializer, 
    json{{"branch_and_bound",
          {{"sub_method", {{"method_name", {{"name", "optpp_q_newton"}}}}}}}},
    irgen::BlockType::Method);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store, false /*relaxed variables */);

  ExplicitRuntime runtime;
  ExplicitRuntime other_runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);
  auto other_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);
  auto method = std::make_shared<SNLLOptimizer>(
    sub_store, simulation_model, runtime.services);

  PebbldMinimizer minimizer(method_store, simulation_model, method,
                            runtime.services);
  EXPECT_EQ(minimizer.iterated_model().get(), simulation_model.get());

  // method_pointer without a model takes the method's model
  PebbldMinimizer defaulted(method_store, nullptr, method, runtime.services);
  EXPECT_EQ(defaulted.iterated_model().get(), simulation_model.get());

  // method_pointer requires a method on the same model and services
  EXPECT_THROW(PebbldMinimizer(method_store, simulation_model, nullptr,
                               runtime.services), std::runtime_error);
  EXPECT_THROW(PebbldMinimizer(method_store, simulation_model,
                               std::make_shared<SNLLOptimizer>(
                                 sub_store, other_model, runtime.services),
                               runtime.services), std::runtime_error);
  EXPECT_THROW(PebbldMinimizer(method_store, simulation_model, method,
                               other_runtime.services), std::runtime_error);

  // method_name builds the sub-problem minimizer and rejects an injected one
  EXPECT_NO_THROW(PebbldMinimizer(name_store, simulation_model, nullptr,
                                  runtime.services));
  EXPECT_THROW(PebbldMinimizer(name_store, simulation_model, method,
                               runtime.services), std::runtime_error);
  EXPECT_THROW(PebbldMinimizer(name_store, nullptr, nullptr,
                               runtime.services), std::runtime_error);
}
#endif

#ifdef HAVE_NPSOL
TEST(di_construction_tests, npsol_optimizer_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  method_store = NPSOLTestTraits::make_method_store(materializer);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime_a.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime_a.services);

  EXPECT_THROW(
    NPSOLOptimizer(method_store, simulation_model, runtime_b.services),
    std::runtime_error);
}
#endif

#ifdef HAVE_NOWPAC
TEST(di_construction_tests, nowpac_optimizer_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  method_store = NOWPACTestTraits::make_method_store(materializer);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime_a.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime_a.services);

  EXPECT_THROW(
    NOWPACOptimizer(method_store, simulation_model, runtime_b.services),
    std::runtime_error);
}
#endif

#ifdef HAVE_NL2SOL
TEST(di_construction_tests, can_construct_nl2sol_leastsq_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"nl2sol", {
      {"function_precision", 1.e-10},
      {"absolute_conv_tol", -1.0},
      {"x_conv_tol", -1.0},
      {"singular_conv_tol", -1.0},
      {"singular_radius", -1.0},
      {"false_conv_tol", -1.0},
      {"initial_trust_radius", -1.0},
      {"covariance", 0},
      {"max_iterations", 10},
      {"convergence_tolerance", 1.e-4}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_lsq_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  NL2SOLLeastSq solver(method_store, simulation_model, runtime.services);

  EXPECT_EQ(solver.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(solver.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(solver.iterated_model().get(), simulation_model.get());
}

TEST(di_construction_tests, nl2sol_leastsq_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"nl2sol", {
      {"function_precision", 1.e-10},
      {"absolute_conv_tol", -1.0},
      {"x_conv_tol", -1.0},
      {"singular_conv_tol", -1.0},
      {"singular_radius", -1.0},
      {"false_conv_tol", -1.0},
      {"initial_trust_radius", -1.0},
      {"covariance", 0},
      {"max_iterations", 10},
      {"convergence_tolerance", 1.e-4}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_lsq_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime_a.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime_a.services);

  EXPECT_THROW(
    NL2SOLLeastSq(method_store, simulation_model, runtime_b.services),
    std::runtime_error);
}
#endif

#if defined(HAVE_NPSOL) || defined(HAVE_OPTPP)
TEST(di_construction_tests, can_construct_nond_local_single_interval_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

#ifdef HAVE_NPSOL
  const json method_json = {
    {"local_interval_est", {
      {"optimization_solver", {{"sqp", true}}},
      {"convergence_tolerance", 1.e-4}
    }}
  };
#else
  const json method_json = {
    {"local_interval_est", {
      {"optimization_solver", {{"nip", true}}},
      {"convergence_tolerance", 1.e-4}
    }}
  };
#endif
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_local_interval_blocks(materializer, variables_store,
                                            responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  NonDLocalSingleInterval interval(runtime.services, method_store, simulation_model);

  EXPECT_EQ(interval.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(interval.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(interval.iterated_model().get(), simulation_model.get());
}

TEST(di_construction_tests, nond_local_single_interval_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

#ifdef HAVE_NPSOL
  const json method_json = {
    {"local_interval_est", {
      {"optimization_solver", {{"sqp", true}}},
      {"convergence_tolerance", 1.e-4}
    }}
  };
#else
  const json method_json = {
    {"local_interval_est", {
      {"optimization_solver", {{"nip", true}}},
      {"convergence_tolerance", 1.e-4}
    }}
  };
#endif
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_local_interval_blocks(materializer, variables_store,
                                            responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime_a.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime_a.services);

  EXPECT_THROW(
    NonDLocalSingleInterval(runtime_b.services, method_store, simulation_model),
    std::runtime_error);
}
#endif

TEST(di_construction_tests, can_construct_rich_extrap_verification_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"richardson_extrap", {
      {"mode", {{"estimate_order", true}}},
      {"refinement_rate", 2.0},
      {"convergence_tolerance", 1.e-4},
      {"max_iterations", 4}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_verification_blocks(materializer, variables_store,
                                          responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  RichExtrapVerification verification(method_store, simulation_model, runtime.services);

  EXPECT_EQ(verification.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(verification.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(verification.iterated_model().get(), simulation_model.get());
}

TEST(di_construction_tests, rich_extrap_verification_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"richardson_extrap", {
      {"mode", {{"estimate_order", true}}},
      {"refinement_rate", 2.0},
      {"convergence_tolerance", 1.e-4},
      {"max_iterations", 4}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_verification_blocks(materializer, variables_store,
                                          responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime_a.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime_a.services);

  EXPECT_THROW(
    RichExtrapVerification(method_store, simulation_model, runtime_b.services),
    std::runtime_error);
}

TEST(di_construction_tests, can_construct_nond_lhs_single_interval_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"global_interval_est", {
      {"solution_approach", {{"lhs", true}}},
      {"samples", 4},
      {"seed", 1234}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_interval_blocks(materializer, variables_store,
                                      responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  NonDLHSSingleInterval interval(runtime.services, method_store, simulation_model);

  EXPECT_EQ(interval.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(interval.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(interval.iterated_model().get(), simulation_model.get());
}

TEST(di_construction_tests, nond_lhs_single_interval_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"global_interval_est", {
      {"solution_approach", {{"lhs", true}}},
      {"samples", 4},
      {"seed", 1234}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_interval_blocks(materializer, variables_store,
                                      responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime_a.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime_a.services);

  EXPECT_THROW(
    NonDLHSSingleInterval(runtime_b.services, method_store, simulation_model),
    std::runtime_error);
}

TEST(di_construction_tests, can_construct_param_study_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"vector_parameter_study", {
      {"step_control", {{"final_point", {1.1, 1.3}}}},
      {"num_steps", 2}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  ParamStudy study(method_store, simulation_model, runtime.services);

  EXPECT_EQ(study.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(study.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(study.iterated_model().get(), simulation_model.get());
}

TEST(di_construction_tests, param_study_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"vector_parameter_study", {
      {"step_control", {{"final_point", {1.1, 1.3}}}},
      {"num_steps", 2}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime_a.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime_a.services);

  EXPECT_THROW(
    ParamStudy(method_store, simulation_model, runtime_b.services),
    std::runtime_error);
}

#ifdef HAVE_NCSU
TEST(di_construction_tests, can_construct_nond_global_single_interval_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"global_interval_est", {
      {"solution_approach", {{"ego", {{"gaussian_process", {{"dakota", true}}}}}}},
      {"samples", 3},
      {"seed", 1234},
      {"max_iterations", 5},
      {"convergence_tolerance", 1.e-4}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_interval_blocks(materializer, variables_store,
                                      responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  NonDGlobalSingleInterval interval(runtime.services, method_store, simulation_model);

  EXPECT_EQ(interval.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(interval.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(interval.iterated_model().get(), simulation_model.get());
}

TEST(di_construction_tests, nond_global_single_interval_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"global_interval_est", {
      {"solution_approach", {{"ego", {{"gaussian_process", {{"dakota", true}}}}}}},
      {"samples", 3},
      {"seed", 1234},
      {"max_iterations", 5},
      {"convergence_tolerance", 1.e-4}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_interval_blocks(materializer, variables_store,
                                      responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime_a.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime_a.services);

  EXPECT_THROW(
    NonDGlobalSingleInterval(runtime_b.services, method_store, simulation_model),
    std::runtime_error);
}

TEST(di_construction_tests, can_construct_effglobal_minimizer_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"efficient_global", {
      {"initial_samples", 3},
      {"seed", 1234},
      {"batch_size", {{"count", 1}, {"exploration", 0}}},
      {"convergence_tolerance", 1.e-4},
      {"x_conv_tol", 1.e-8},
      {"gaussian_process", {{"dakota", true}}}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  EffGlobalMinimizer minimizer(method_store, simulation_model, runtime.services);

  EXPECT_EQ(minimizer.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(minimizer.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(minimizer.iterated_model().get(), simulation_model.get());
}

TEST(di_construction_tests, effglobal_minimizer_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"efficient_global", {
      {"initial_samples", 3},
      {"seed", 1234},
      {"batch_size", {{"count", 1}, {"exploration", 0}}},
      {"convergence_tolerance", 1.e-4},
      {"x_conv_tol", 1.e-8},
      {"gaussian_process", {{"dakota", true}}}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime_a.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime_a.services);

  EXPECT_THROW(
    EffGlobalMinimizer(method_store, simulation_model, runtime_b.services),
    std::runtime_error);
}
#endif

TEST(di_construction_tests, can_construct_ensemble_surrogate_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto truth_interface = make_test_interface(interface_store, runtime.services);
  auto approximation_interface = make_test_interface(
    interface_store, runtime.services);
  auto truth_model = std::make_shared<SimulationModel>(
    model_store, variables, truth_interface, response, runtime.services);
  auto approximation_model = std::make_shared<SimulationModel>(
    model_store, variables, approximation_interface, response, runtime.services);

  EnsembleSurrModel ensemble_model(
    make_ensemble_surrogate_model_store(materializer), truth_model,
    {approximation_model}, variables, response, runtime.services);
  Model& ensemble_as_model = ensemble_model;

  EXPECT_EQ(ensemble_model.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(ensemble_as_model.truth_model().get(), truth_model.get());
  EXPECT_EQ(ensemble_as_model.surrogate_model(0).get(), approximation_model.get());
}

TEST(di_construction_tests, study_model_factory_constructs_ordered_ensemble_surrogate)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  Study study;
  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto approximation_interface = study.interface(interface_store);
  auto truth_interface = study.interface(interface_store);
  auto approximation_model = std::make_shared<SimulationModel>(
    model_store, variables, approximation_interface, response, study.services());
  auto truth_model = std::make_shared<SimulationModel>(
    model_store, variables, truth_interface, response, study.services());

  const json ensemble_json = {
    {"ensemble", {
      {"ordered_model_fidelities", {
        {"pointers", {"approximation_model", "truth_model"}}
      }}
    }}
  };
  auto ensemble_model = study.model().ensemble_surrogate(
    ensemble_json,
    std::vector<std::shared_ptr<Model>>{approximation_model, truth_model},
    variables, response);
  Model& ensemble_as_model = *ensemble_model;

  EXPECT_EQ(ensemble_as_model.truth_model().get(), truth_model.get());
  EXPECT_EQ(ensemble_as_model.surrogate_model(0).get(), approximation_model.get());
}

TEST(di_construction_tests,
     ensemble_surrogate_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto truth_interface = make_test_interface(interface_store, runtime_a.services);
  auto truth_model = std::make_shared<SimulationModel>(
    model_store, variables, truth_interface, response, runtime_a.services);

  EXPECT_THROW(
    EnsembleSurrModel(make_ensemble_surrogate_model_store(materializer),
                      truth_model, {}, variables, response, runtime_b.services),
    std::runtime_error);
}

TEST(di_construction_tests, can_construct_nested_model_from_irstore_without_optional_interface)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(
    interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);
  auto sub_iterator = std::make_shared<NonDLHSSampling>(
    method_store, simulation_model, runtime.services);

  NestedModel nested_model(
    make_nested_model_store(model_store), sub_iterator, nullptr,
    variables, response, runtime.services);
  Model& nested_as_model = nested_model;

  EXPECT_EQ(nested_model.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(nested_model.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(nested_as_model.subordinate_iterator().get(), sub_iterator.get());
  EXPECT_EQ(nested_as_model.subordinate_model().get(), simulation_model.get());
}

TEST(di_construction_tests, can_construct_nested_model_from_irstore_with_optional_interface)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto simulation_interface = make_test_interface(
    interface_store, runtime.services);
  auto optional_interface = make_test_interface(
    interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, simulation_interface, response, runtime.services);
  auto sub_iterator = std::make_shared<NonDLHSSampling>(
    method_store, simulation_model, runtime.services);

  NestedModel nested_model(
    make_nested_model_store(model_store), sub_iterator, optional_interface,
    variables, response, runtime.services);
  Model& nested_as_model = nested_model;

  EXPECT_EQ(nested_model.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(nested_as_model.subordinate_model().get(), simulation_model.get());
}

TEST(di_construction_tests, nested_model_throws_when_subiterator_has_no_model)
{
  InstructionMaterializer materializer;
  IRStore variables_store, responses_store, model_store;
  IRStore method_store, interface_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto sub_iterator = std::make_shared<Iterator>();

  EXPECT_THROW(
    NestedModel(make_nested_model_store(model_store), sub_iterator, nullptr,
                variables, response, std::make_shared<StudyServices>()),
    std::runtime_error);
}

TEST(di_construction_tests, nested_model_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, method_store, variables_store,
                           responses_store, interface_store, model_store);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto simulation_interface = make_test_interface(
    interface_store, runtime_a.services);
  auto optional_interface = make_test_interface(
    interface_store, runtime_b.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, simulation_interface, response, runtime_a.services);
  auto sub_iterator = std::make_shared<NonDLHSSampling>(
    method_store, simulation_model, runtime_a.services);

  EXPECT_THROW(
    NestedModel(make_nested_model_store(model_store), sub_iterator,
                optional_interface, variables, response, runtime_a.services),
    std::runtime_error);
}

TEST(di_construction_tests, can_construct_ensemble_surr_model_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore variables_store, responses_store, interface_store, model_store;
  materialize_default_opt_blocks(materializer, variables_store, responses_store,
                                 interface_store, model_store);
  IRStore surrogate_store = make_ensemble_surrogate_model_store(materializer);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto truth_interface = make_test_interface(interface_store, runtime.services);
  auto approx_interface = make_test_interface(interface_store, runtime.services);
  auto truth_model = std::make_shared<SimulationModel>(
    model_store, variables, truth_interface, response, runtime.services);
  auto approx_model = std::make_shared<SimulationModel>(
    model_store, variables, approx_interface, response, runtime.services);

  EnsembleSurrModel ensemble_model(
    surrogate_store, truth_model, {approx_model}, variables, response,
    runtime.services);
  Model& ensemble_as_model = ensemble_model;

  EXPECT_EQ(ensemble_model.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(ensemble_model.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(ensemble_as_model.truth_model().get(), truth_model.get());
  EXPECT_EQ(ensemble_as_model.surrogate_model(0).get(), approx_model.get());
}

TEST(di_construction_tests, ensemble_surr_model_throws_on_inconsistent_runtime_services)
{
  InstructionMaterializer materializer;
  IRStore variables_store, responses_store, interface_store, model_store;
  materialize_default_opt_blocks(materializer, variables_store, responses_store,
                                 interface_store, model_store);
  IRStore surrogate_store = make_ensemble_surrogate_model_store(materializer);

  ExplicitRuntime runtime_a;
  ExplicitRuntime runtime_b;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto truth_interface = make_test_interface(interface_store, runtime_a.services);
  auto approx_interface = make_test_interface(interface_store, runtime_b.services);
  auto truth_model = std::make_shared<SimulationModel>(
    model_store, variables, truth_interface, response, runtime_a.services);
  auto approx_model = std::make_shared<SimulationModel>(
    model_store, variables, approx_interface, response, runtime_b.services);

  EXPECT_THROW(
    EnsembleSurrModel(surrogate_store, truth_model, {approx_model}, variables,
                      response, runtime_a.services),
    std::runtime_error);
}

TEST(di_construction_tests, study_model_factory_surrogate_throws_for_unsupported_datafit_type)
{
  InstructionMaterializer materializer;
  IRStore variables_store, responses_store, interface_store, model_store;
  materialize_default_opt_blocks(materializer, variables_store, responses_store,
                                 interface_store, model_store);
  IRStore surrogate_store = make_ensemble_surrogate_model_store(materializer);
  surrogate_store.set_value("surrogate.type", String("global_gaussian"));

  Study study;
  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = study.interface(interface_store);
  auto truth_model = study.model().single(model_store, variables, interface, response);

  EXPECT_THROW(
    study.model().ensemble_surrogate(surrogate_store, truth_model, {}, variables, response),
    std::runtime_error);
}

TEST(di_construction_tests, json_api_path_does_not_require_pointer_fields)
{
  // surrogate_based_local has a required model_pointer — omit it.
  // The JSON/API validation path never enforces required-ness at the field
  // level, so this should succeed even without model_pointer.
  const json method_fragment = {
    {"surrogate_based_local", {
      {"sub_method", {{"method_name", "dot_bfgs"}}},
      {"max_iterations", 100}
      // no model_pointer — must be fine on the JSON/API path
    }}
  };

  json validated;
  std::vector<std::string> errors;
  const bool ok = dakota::validate_method_block_json_to_json(
    method_fragment, validated, errors);

  EXPECT_TRUE(ok) << "Errors: " << [&]{ std::string s; for (auto& e : errors) s += e + "\n"; return s; }();
  EXPECT_TRUE(validated.contains("surrogate_based_local"));
}

TEST(di_construction_tests, freeform_expand_defaults_api_mode_skips_pointer_required)
{
  // Parse a minimal surrogate_based_local block that omits model_pointer.
  // With api_mode=true, expand_defaults must not flag the missing pointer.
  const std::string input =
    "method\n"
    "  surrogate_based_local\n"
    "    approx_method_name = 'dot_bfgs'\n";

  dakota::Document doc;
  ASSERT_TRUE(dakota::parse_dakota_string(input, "<test>", doc, false));
  ASSERT_TRUE(dakota::validate_document(doc));
  ASSERT_TRUE(dakota::analyze_semantics(doc));

  // api_mode=true — missing model_pointer must not be an error
  const bool ok = dakota::expand_defaults(doc, /*api_mode=*/true);
  EXPECT_TRUE(ok);
}


// ============================================================================
// Active variable view inference tests (plan step 6, C++ unit tests)
// ============================================================================

/// Helper: build a minimal simulation model for view-inference tests.
/// variables_json should be the fragment child of {"continuous_design": ...}
/// or similar; it is wrapped as a variables block.
/// responses_json: the fragment child of the response_type selector.
static std::shared_ptr<SimulationModel> make_sim_model_for_view_test(
    const json& variables_json,
    const json& responses_json,
    std::shared_ptr<StudyServices> services)
{
  InstructionMaterializer materializer;
  // Run through the validator so that defaults (e.g. [-inf,inf] for
  // continuous_design bounds) are applied before materialisation.
  const json validated_vars_json =
    dakota::validate_variables_block_json_to_json(variables_json);
  const IRStore vars_store = materializer.materialize_block(
    validated_vars_json, irgen::BlockType::Variables);
  const IRStore resp_store = materialize_validated(materializer, 
    responses_json, irgen::BlockType::Responses);

  const json interface_json = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"fork", json::object()}}}
    }}
  };
  const IRStore iface_store = materialize_validated(materializer, 
    interface_json, irgen::BlockType::Interface);
  const IRStore model_store = materialize_validated(materializer,
    json{{"single", json::object()}}, irgen::BlockType::Model);

  auto variables = Variables::temp_create(vars_store);
  Response response(resp_store, *variables);
  auto iface = make_test_interface(iface_store, services);
  return std::make_shared<SimulationModel>(
    model_store, variables, iface, response, services);
}

/// LHS method store; method blocks must be wrapped in their algorithm keyword.
static IRStore make_lhs_store(int seed)
{
  InstructionMaterializer materializer;
  const json method_json = {
    {"sampling", {
      {"sample_type", {{"lhs", true}}},
      {"samples", 4},
      {"seed", seed}
    }}
  };
  return materialize_validated(materializer, method_json, irgen::BlockType::Method);
}

/// Vector parameter study store with the given final point.
static IRStore make_vector_pstudy_store(const std::vector<double>& final_point)
{
  InstructionMaterializer materializer;
  const json method_json = {
    {"vector_parameter_study", {
      {"step_control", {{"final_point", final_point}}},
      {"num_steps", 2}
    }}
  };
  return materialize_validated(materializer, method_json, irgen::BlockType::Method);
}

static const json kGenericResponses = {
  {"response_type", {{"response_functions", {{"count", 1}}}}},
  {"gradient_type", {{"no_gradients", true}}},
  {"hessian_type", {{"no_hessians", true}}}
};

static const json kDesignAndUniform = {
  {"continuous_design", {
    {"count", 2},
    {"initial_point", {0.5, 0.5}},
    {"lower_bounds", {0.0, 0.0}},
    {"upper_bounds", {1.0, 1.0}}
  }},
  {"uniform_uncertain", {
    {"count", 2},
    {"lower_bounds", {0.0, 0.0}},
    {"upper_bounds", {1.0, 1.0}}
  }}
};

// LHS on design + aleatory uncertain with generic responses
// → inferred view MIXED_ALEATORY_UNCERTAIN, cv == 3 (uncertain only)
TEST(di_construction_tests, lhs_infers_aleatory_view_with_design_and_uncertain_vars)
{
  ExplicitRuntime runtime;

  const json variables_json = {
    {"continuous_design", {{"count", 2}, {"descriptors", {"d1", "d2"}}}},
    {"uniform_uncertain", {
      {"count", 3},
      {"descriptors", {"u1", "u2", "u3"}},
      {"lower_bounds", {0.0, 0.0, 0.0}},
      {"upper_bounds", {1.0, 1.0, 1.0}}
    }}
  };
  auto model = make_sim_model_for_view_test(
    variables_json, kGenericResponses, runtime.services);

  NonDLHSSampling sampler(make_lhs_store(17), model, runtime.services);

  EXPECT_EQ(model->current_variables()->view().first, MIXED_ALEATORY_UNCERTAIN);
  EXPECT_EQ(model->current_variables()->cv(), 3u); // only the uniform uncertain
  EXPECT_TRUE(model->active_view_assigned());
}

// LHS on aleatory + epistemic → MIXED_UNCERTAIN
TEST(di_construction_tests, lhs_infers_uncertain_view_with_aleatory_and_epistemic_vars)
{
  ExplicitRuntime runtime;

  const json variables_json = {
    {"uniform_uncertain", {
      {"count", 2},
      {"lower_bounds", {0.0, 0.0}},
      {"upper_bounds", {1.0, 1.0}}
    }},
    {"continuous_interval_uncertain", {
      {"count", 1},
      {"num_intervals", {1}},
      {"interval_probabilities", {1.0}},
      {"lower_bounds", {-1.0}},
      {"upper_bounds", {1.0}}
    }}
  };
  auto model = make_sim_model_for_view_test(
    variables_json, kGenericResponses, runtime.services);

  NonDLHSSampling sampler(make_lhs_store(42), model, runtime.services);

  EXPECT_EQ(model->current_variables()->view().first, MIXED_UNCERTAIN);
}

// Optimizer (nonlinear_cg) with objective responses on design + uncertain vars
// → inferred view MIXED_DESIGN.  NonlinearCG rejects bound constraints, so the
// design variables are left unbounded.
TEST(di_construction_tests, optimizer_with_objectives_infers_design_view)
{
  ExplicitRuntime runtime;

  const json variables_json = {
    {"continuous_design", {{"count", 2}, {"initial_point", {0.5, 0.5}}}},
    {"uniform_uncertain", {
      {"count", 2},
      {"lower_bounds", {0.0, 0.0}},
      {"upper_bounds", {1.0, 1.0}}
    }}
  };
  const json responses_json = {
    {"response_type", {{"objective_functions", {{"count", 1}}}}},
    {"gradient_type", {{"analytic_gradients", true}}},
    {"hessian_type", {{"no_hessians", true}}}
  };

  auto model = make_sim_model_for_view_test(
    variables_json, responses_json, runtime.services);

  const json method_json = {
    {"nonlinear_cg", {
      {"max_iterations", 5},
      {"convergence_tolerance", 1.e-4}
    }}
  };
  InstructionMaterializer materializer;
  const IRStore method_store = materialize_validated(materializer, 
    method_json, irgen::BlockType::Method);
  NonlinearCGOptimizer optimizer(method_store, model, runtime.services);

  EXPECT_EQ(model->current_variables()->view().first, MIXED_DESIGN);
  EXPECT_EQ(model->current_variables()->cv(), 2u); // design vars only
}

// Vector parameter study → inferred view MIXED_ALL (all 4 variables active)
TEST(di_construction_tests, vector_param_study_infers_all_view)
{
  ExplicitRuntime runtime;
  auto model = make_sim_model_for_view_test(
    kDesignAndUniform, kGenericResponses, runtime.services);

  ParamStudy pstudy(make_vector_pstudy_store({0.1, 0.2, 0.3, 0.4}),
                    model, runtime.services);

  EXPECT_EQ(model->current_variables()->view().first, MIXED_ALL);
  EXPECT_EQ(model->current_variables()->cv(), 4u);
}

// Explicit active view beats inference: LHS with active=design keeps DESIGN
TEST(di_construction_tests, explicit_active_view_overrides_inference)
{
  ExplicitRuntime runtime;

  json variables_json = kDesignAndUniform;
  variables_json["active"] = {{"design", true}};
  auto model = make_sim_model_for_view_test(
    variables_json, kGenericResponses, runtime.services);

  NonDLHSSampling sampler(make_lhs_store(99), model, runtime.services);

  EXPECT_EQ(model->current_variables()->view().first, MIXED_DESIGN);
  EXPECT_TRUE(model->active_view_assigned());
}

// One model given to two samplers that infer the same view → OK.
TEST(di_construction_tests, two_samplers_on_same_model_share_inferred_view)
{
  ExplicitRuntime runtime;
  auto model = make_sim_model_for_view_test(
    kDesignAndUniform, kGenericResponses, runtime.services);

  NonDLHSSampling s1(make_lhs_store(7), model, runtime.services);
  EXPECT_NO_THROW(
    NonDLHSSampling s2(make_lhs_store(8), model, runtime.services));
  EXPECT_EQ(model->current_variables()->view().first, MIXED_ALEATORY_UNCERTAIN);
}

// LHS (ALEATORY) then a parameter study (ALL) on the same model → the second
// constructor throws, and the first assignment is left intact.
TEST(di_construction_tests, conflicting_inferred_views_on_same_model_throw)
{
  ExplicitRuntime runtime;
  auto model = make_sim_model_for_view_test(
    kDesignAndUniform, kGenericResponses, runtime.services);

  NonDLHSSampling sampler(make_lhs_store(7), model, runtime.services);
  ASSERT_EQ(model->current_variables()->view().first, MIXED_ALEATORY_UNCERTAIN);

  EXPECT_THROW(
    ParamStudy(make_vector_pstudy_store({0.1, 0.2}), model, runtime.services),
    std::runtime_error);
  EXPECT_EQ(model->current_variables()->view().first, MIXED_ALEATORY_UNCERTAIN);
}

// LHS on design-only variables: no uncertain vars → keeps current view (ALL),
// no abort.  This covers the study_factory_constructs_data_fit_surrogates
// DACE-on-design case (documented divergence from legacy).
TEST(di_construction_tests, lhs_on_design_only_keeps_all_view)
{
  ExplicitRuntime runtime;

  const json variables_json = {
    {"continuous_design", {
      {"count", 2}, {"descriptors", {"x1", "x2"}},
      {"initial_point", {0.0, 0.0}},
      {"lower_bounds", {-1.0, -1.0}},
      {"upper_bounds", {1.0, 1.0}}
    }}
  };
  auto model = make_sim_model_for_view_test(
    variables_json, kGenericResponses, runtime.services);

  EXPECT_NO_THROW(
    NonDLHSSampling sampler(make_lhs_store(11), model, runtime.services));
  EXPECT_EQ(model->current_variables()->view().first, MIXED_ALL);
}

#ifdef HAVE_OPTPP
TEST(di_construction_tests, can_construct_snll_leastsq_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"optpp_g_newton", {
      {"max_iterations", 5},
      {"convergence_tolerance", 1.e-4}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_lsq_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  SNLLLeastSq solver(runtime.services, method_store, simulation_model);

  EXPECT_EQ(solver.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(solver.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(solver.iterated_model().get(), simulation_model.get());
}
#endif

#ifdef HAVE_NPSOL
TEST(di_construction_tests, can_construct_nlssol_leastsq_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"nlssol_sqp", {
      {"max_iterations", 5},
      {"convergence_tolerance", 1.e-4}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_lsq_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  NLSSOLLeastSq solver(runtime.services, method_store, simulation_model);

  EXPECT_EQ(solver.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(solver.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(solver.iterated_model().get(), simulation_model.get());
}
#endif

#ifdef HAVE_DDACE
TEST(di_construction_tests, can_construct_ddace_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"dace", {
      {"sub_method", {{"lhs", true}}},
      {"samples", 25},
      {"seed", 5}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  DDACEDesignCompExp iterator(runtime.services, method_store, simulation_model);

  EXPECT_EQ(iterator.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(iterator.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(iterator.iterated_model().get(), simulation_model.get());
}
#endif

#ifdef HAVE_FSUDACE
TEST(di_construction_tests, can_construct_fsu_design_comp_exp_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"fsu_quasi_mc", {
      {"sequence", {{"halton", true}}},
      {"samples", 25}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  FSUDesignCompExp iterator(runtime.services, method_store, simulation_model);

  EXPECT_EQ(iterator.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(iterator.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(iterator.iterated_model().get(), simulation_model.get());
}
#endif

#ifdef HAVE_PSUADE
TEST(di_construction_tests, can_construct_psuade_moat_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore method_store, variables_store, responses_store, interface_store, model_store;

  const json method_json = {
    {"psuade_moat", {
      {"samples", 12},
      {"partitions", {3, 3}},
      {"seed", 500}
    }}
  };
  method_store = materialize_validated(materializer, method_json, irgen::BlockType::Method);
  materialize_default_opt_blocks(materializer, variables_store,
                                 responses_store, interface_store, model_store);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);

  PSUADEDesignCompExp iterator(runtime.services, method_store, simulation_model);

  EXPECT_EQ(iterator.parallel_library_ptr(), runtime.parallelLibrary.get());
  EXPECT_EQ(iterator.output_manager_ptr(), runtime.outputManager.get());
  EXPECT_EQ(iterator.iterated_model().get(), simulation_model.get());
}
#endif

// NOTE: ExtPythonMethod DI construction test is not added here.
// The constructor calls initialize_python() which immediately tries to import
// dakota.ext_method. Without setting PYTHONPATH in the di_construction test
// environment, this aborts. The parity test method_external_python covers
// the binding end-to-end when HAVE_EXT_PYTHON_METHOD is enabled.

TEST(di_construction_tests, can_construct_concurrent_pareto_set_from_irstore)
{
  InstructionMaterializer materializer;
  IRStore sampling_method_store, variables_store, responses_store, interface_store, model_store;
  materialize_pilot_blocks(materializer, sampling_method_store, variables_store,
                           responses_store, interface_store, model_store);

  const json pareto_method_json = {
    {"pareto_set", {
      {"sub_method", {{"method_pointer", "NLP"}}},
      {"weight_sets", {1.0, 0.0, 0.0, 1.0}}
    }}
  };
  IRStore pareto_method_store = materialize_validated(materializer, 
    pareto_method_json, irgen::BlockType::Method);

  ExplicitRuntime runtime;

  auto variables = Variables::temp_create(variables_store);
  Response response(responses_store, *variables);
  auto interface = make_test_interface(
    interface_store, runtime.services);
  auto simulation_model = std::make_shared<SimulationModel>(
    model_store, variables, interface, response, runtime.services);
  auto sub_iterator = std::make_shared<NonDLHSSampling>(
    sampling_method_store, simulation_model, runtime.services);

  ConcurrentMetaIterator pareto_iterator(
    pareto_method_store, sub_iterator, runtime.services);

  EXPECT_EQ(pareto_iterator.parallel_library_ptr(),
            runtime.parallelLibrary.get());
  EXPECT_EQ(pareto_iterator.iterated_model().get(), simulation_model.get());
}

// Test: a wrong-length vector in an IRStore triggers check_vars_vec_length.
//
// Strategy: materialize a valid continuous_design block, then overwrite the
// computed initial_point with a length-1 vector (count is 2).  Constructing
// Variables from that store must abort.  We use abort_mode = ABORT_THROWS so
// the in-process test catches the resulting std::system_error without forking.
TEST(di_construction_tests, vars_vec_length_mismatch_aborts) {
  InstructionMaterializer materializer;
  const json variables_json = {
    {"continuous_design", {
      {"count", 2},
      {"lower_bounds", {0.0, 0.0}},
      {"upper_bounds", {1.0, 1.0}},
      {"initial_point", {0.5, 0.5}}
    }}
  };
  IRStore variables_store = materialize_validated(
    materializer, variables_json, irgen::BlockType::Variables);

  // Overwrite the computed initial_point with a wrong-length vector (1 instead of 2).
  RealVector wrong(1);
  wrong[0] = 0.5;
  variables_store.set_value("continuous_design.initial_point",
                            static_cast<Dakota::RealVector>(wrong));

  Dakota::abort_mode = Dakota::ABORT_THROWS;
  EXPECT_THROW(Variables::temp_create(variables_store), std::runtime_error);
  Dakota::abort_mode = Dakota::ABORT_EXITS;
}

} // namespace
} // namespace Dakota

int main(int argc, char** argv)
{
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
