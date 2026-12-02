/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#include <stdexcept>
#include "dakota_data_io.hpp"
#include "DakotaIterator.hpp"
#include "DakotaApproximation.hpp"
#include "DakotaTraitsBase.hpp"
#include "ParallelLibrary.hpp"
#include "ProblemDescDB.hpp"
#include "IRStore.hpp"
#include "LibraryRuntimeSupport.hpp"
#include "StudyRuntime.hpp"
#include "StudyServices.hpp"
#include "ParallelLibrary.hpp"
#include "DakotaGraphics.hpp"
#include "ResultsManager.hpp"
#include "EvaluationStore.hpp"
#include "iterator_utils.hpp"


#include <boost/bimap.hpp>
#include <boost/assign.hpp>

static const char rcsId[]="@(#) $Id: DakotaIterator.cpp 7029 2010-10-22 00:17:02Z mseldre $";

namespace Dakota {

// defined in dakota_global_defs.cpp
extern ProblemDescDB   dummy_db;
extern ParallelLibrary dummy_lib;

// Initialization of static method ID counters
size_t Iterator::noSpecIdNum = 0;

std::map<const ProblemDescDB*, std::list<std::shared_ptr<Iterator>>> Iterator::iteratorCache{};
std::list<std::shared_ptr<Iterator>> Iterator::iteratorByNameCache{};

/** This constructor builds the base class data for all inherited
    iterators, including meta-iterators.  get_iterator() instantiates
    a derived class and the derived class selects this base class
    constructor in its initialization list (to avoid the recursion of
    the base class constructor calling get_iterator() again).  Since
    the letter IS the representation, its representation pointer is
    set to NULL */
Iterator::Iterator(ProblemDescDB& problem_db,
		   ParallelLibrary& parallel_lib, std::shared_ptr<TraitsBase> traits):
  probDescDB(problem_db), parallelLib(parallel_lib),
  runOptions(const_cast<RunOptions&>(parallelLib.user_modes())),
  methodPCIter(parallelLib.parallel_configuration_iterator()),
  myModelLayers(0), methodName(problem_db.get<unsigned short>("method.algorithm")),
  convergenceTol(problem_db.get<const Real>("method.convergence_tolerance")),
  maxIterations(problem_db.get<size_t>("method.max_iterations")),
  maxFunctionEvals(problem_db.get<size_t>("method.max_function_evaluations")),
  subIteratorFlag(false),
  numFinalSolutions(problem_db.get<size_t>("method.final_solutions")),
  // Output verbosity is observed within Iterator (algorithm verbosity),
  // Model (synchronize/estimate_derivatives verbosity), Interface
  // (map/synch verbosity, file operations verbosity), and Approximation
  // (global data fit coefficient reporting) as follows:
  //               iterator     model  iface: map, file ops      approx
  //   "silent" :   silent      silent     silent     quiet      quiet
  //   "quiet"  :    quiet      quiet       quiet     quiet      quiet
  //   "normal" :   normal      normal     normal     quiet      quiet
  //   "verbose":   verbose     normal     verbose    verbose    verbose
  //   "debug"  :    debug      normal      debug     verbose    verbose
  // where "silent," "quiet", "verbose" and "debug" must be user specified and
  // "normal" is the default for no user specification.  Note that iterators
  // and interfaces have the most granularity in verbosity.
  outputLevel(problem_db.get<short>("method.output")), summaryOutputFlag(true),
  topLevel(false), resultsDB(parallelLib.output_manager().results_manager()),
  evaluationsDB(parallelLib.output_manager().evaluation_store()),
  evaluationsDBState(EvaluationsDBState::UNINITIALIZED),
  methodId(problem_db.get<const String>("method.id")), execNum(0),
  methodTraits(traits), exportSurrogate(problem_db.get<bool>("method.export_surrogate")),
  surrExportPrefix(problem_db.get<const String>("method.model_export_prefix")),
  surrExportFormat(problem_db.get<unsigned short>("method.model_export_format")),
  // default construct a Model so instantiation of MetaIterators won't fail when
  // eval_prefix_id, which requires a model instance, is called from
  // Iterator::init_communicators.
  iteratedModel(std::make_shared<Model>())
{
  if (methodId.empty())
    methodId = user_auto_id();

  if (outputLevel >= VERBOSE_OUTPUT)
    Cout << "methodName = " << method_enum_to_string(methodName) << '\n';
}


Iterator::Iterator(std::shared_ptr<StudyServices> services,
                   const IRStore& method_store,
		   std::shared_ptr<TraitsBase> traits):
  sharedStudyServices(detail::require_services("Iterator", std::move(services))),
  probDescDB(dummy_db), parallelLib(*sharedStudyServices->parallel_library_ptr()),
  runOptions(*sharedStudyServices->run_options_ptr()),
  methodPCIter(parallelLib.parallel_configuration_iterator()),
  myModelLayers(0), methodName(method_store.get<unsigned short>("algorithm")),
  convergenceTol(method_store.get<Real>("convergence_tolerance")),
  maxIterations(method_store.get<size_t>("max_iterations")),
  maxFunctionEvals(method_store.get<size_t>("max_function_evaluations")),
  subIteratorFlag(false),
  numFinalSolutions(method_store.get<size_t>("final_solutions")),
  outputLevel(method_store.get<short>("output")), summaryOutputFlag(true),
  topLevel(false), resultsDB(sharedStudyServices->output_manager_ptr()->results_manager()),
  evaluationsDB(sharedStudyServices->output_manager_ptr()->evaluation_store()),
  evaluationsDBState(EvaluationsDBState::UNINITIALIZED),
  methodId(method_store.get<String>("id")), execNum(0),
  methodTraits(traits),
  exportSurrogate(method_store.get<bool>("export_surrogate")),
  surrExportPrefix(method_store.get<String>("model_export_prefix")),
  surrExportFormat(method_store.get<unsigned short>("model_export_format")),
  iteratedModel(std::make_shared<Model>())
{
  if (methodId.empty())
    methodId = user_auto_id();

  if (outputLevel >= VERBOSE_OUTPUT)
    Cout << "methodName = " << method_enum_to_string(methodName) << '\n';
}


/** This alternate constructor builds base class data for inherited iterators.
    It is used for on-the-fly instantiations for which DB queries cannot be
    used, and is not used for construction of meta-iterators. */
Iterator::
Iterator(unsigned short method_name, std::shared_ptr<Model> model,
	 std::shared_ptr<TraitsBase> traits):
  sharedStudyServices(model->study_services()),
  probDescDB(dummy_db), parallelLib(model->parallel_library()),
  runOptions(*model->run_options_ptr()),
  methodPCIter(parallelLib.parallel_configuration_iterator()),
  myModelLayers(0), iteratedModel(model), methodName(method_name),
  convergenceTol(0.0001), maxIterations(100), maxFunctionEvals(1000),
  maxEvalConcurrency(1), subIteratorFlag(false), numFinalSolutions(1),
  outputLevel(model->output_level()), summaryOutputFlag(false), topLevel(false),
  resultsDB(parallelLib.output_manager().results_manager()), evaluationsDB(parallelLib.output_manager().evaluation_store()),
  evaluationsDBState(EvaluationsDBState::UNINITIALIZED), methodId(no_spec_id()),
  execNum(0), methodTraits(traits)
{
  //update_from_model(iteratedModel); // variable/response counts & checks
}


/** This alternate constructor builds base class data for inherited
    iterators.  It is used for on-the-fly instantiations for which DB
    queries cannot be used, and is not used for construction of
    meta-iterators.  It has no incoming model, so only sets up a
    minimal set of defaults. However, its use is preferable to the
    default constructor, which should remain as minimal as possible. */
Iterator::Iterator(unsigned short method_name,
		   std::shared_ptr<TraitsBase> traits):
  probDescDB(dummy_db), parallelLib(dummy_lib),
  runOptions(const_cast<RunOptions&>(dummy_lib.user_modes())),
  myModelLayers(0), methodName(method_name),
  convergenceTol(0.0001), maxIterations(100), maxFunctionEvals(1000),
  maxEvalConcurrency(1), subIteratorFlag(false), numFinalSolutions(1),
  outputLevel(NORMAL_OUTPUT), summaryOutputFlag(false), topLevel(false),
  resultsDB(parallelLib.output_manager().results_manager()), evaluationsDB(parallelLib.output_manager().evaluation_store()),
  evaluationsDBState(EvaluationsDBState::UNINITIALIZED),
  methodId(no_spec_id()), execNum(0), methodTraits(traits)
{
}


/** This alternate constructor builds base class data for inherited iterators.
    It is used for on-the-fly instantiations for which DB queries cannot be
    used, and is not used for construction of meta-iterators. */
Iterator::
Iterator(std::shared_ptr<Model> model, size_t max_iter, size_t max_eval,
	 Real conv_tol, std::shared_ptr<TraitsBase> traits):
  sharedStudyServices(model->study_services()),
  probDescDB(dummy_db), parallelLib(model->parallel_library()),
  runOptions(*model->run_options_ptr()),
  methodPCIter(parallelLib.parallel_configuration_iterator()),
  myModelLayers(0), iteratedModel(model), //methodName(method_name),
  convergenceTol(conv_tol), maxIterations(max_iter), maxFunctionEvals(max_eval),
  maxEvalConcurrency(1), subIteratorFlag(false), numFinalSolutions(1),
  outputLevel(model->output_level()), summaryOutputFlag(false), topLevel(false),
  resultsDB(parallelLib.output_manager().results_manager()), evaluationsDB(parallelLib.output_manager().evaluation_store()),
  evaluationsDBState(EvaluationsDBState::UNINITIALIZED), methodId(no_spec_id()),
  execNum(0), methodTraits(traits)
{
  //update_from_model(iteratedModel); // variable/response counts & checks
}


/** The default constructor is used in Vector<Iterator> instantiations
    and for initialization of Iterator objects contained in
    meta-Iterators and Model recursions.  iteratorRep is NULL in this
    case. */
Iterator::Iterator(std::shared_ptr<TraitsBase> traits):
  probDescDB(dummy_db), parallelLib(dummy_lib),
  runOptions(const_cast<RunOptions&>(dummy_lib.user_modes())),
  resultsDB(parallelLib.output_manager().results_manager()), evaluationsDB(parallelLib.output_manager().evaluation_store()),
  evaluationsDBState(EvaluationsDBState::UNINITIALIZED),
  myModelLayers(0), methodName(DEFAULT_METHOD),
  execNum(0), methodTraits(traits)
{ /*NO OP*/}


// BMA: Disabled unused ctor when deploying shared_ptr for iteratorRep
/** This constructor assigns a representation pointer into this
    envelope, transferring ownership.  It behaves the same as a
    default construction followed by assign_rep(). */
//Iterator::Iterator(std::shared_ptr<Iterator> iterator_rep,
//		   std::shared_ptr<TraitsBase> traits):
//  // same as default ctor above
//  probDescDB(dummy_db), parallelLib(dummy_lib),
//  resultsDB(parallelLib.output_manager().results_manager()), evaluationsDB(parallelLib.output_manager().evaluation_store()),
//  myModelLayers(0), methodName(DEFAULT_METHOD),
//  iteratorRep(iterator_rep), methodTraits(traits)
//{ /* empty ctor */ }


bool Iterator::resize()
{
  // Update activeSet:
  activeSet = iteratedModel->current_response().active_set();
  return false; // No need to re-initialize communicators base on what
                // was done here.
}


void Iterator::declare_sources() {
  evaluationsDB.declare_source(method_id(),
                               "iterator",
                               iterated_model()->model_id(),
                               iterated_model()->model_type());
}


Iterator::~Iterator()
{ /* empty dtor */ }


/// bimaps to convert from enums <--> strings
typedef boost::bimap<unsigned short, std::string> UShortStrBimap;

/// bimap between method enums and strings; only used in this
/// compilation unit
static UShortStrBimap method_map =
  boost::assign::list_of<UShortStrBimap::relation>
  (HYBRID,                          "hybrid")
  (PARETO_SET,                      "pareto_set")
  (MULTI_START,                     "multi_start")
  (CENTERED_PARAMETER_STUDY,        "centered_parameter_study")
  (LIST_PARAMETER_STUDY,            "list_parameter_study")
  (MULTIDIM_PARAMETER_STUDY,        "multidim_parameter_study")
  (VECTOR_PARAMETER_STUDY,          "vector_parameter_study")
  (RICHARDSON_EXTRAP,               "richardson_extrap")
  (LOCAL_RELIABILITY,               "local_reliability")
  (LOCAL_INTERVAL_EST,              "local_interval_est")
  (LOCAL_EVIDENCE,                  "local_evidence")
  (GLOBAL_RELIABILITY,              "global_reliability")
  (GLOBAL_INTERVAL_EST,             "global_interval_est")
  (GLOBAL_EVIDENCE,                 "global_evidence")
  (SURROGATE_BASED_UQ,              "surrogate_based_uq")
  (POLYNOMIAL_CHAOS,                "polynomial_chaos")
  (MULTIFIDELITY_POLYNOMIAL_CHAOS,  "multifidelity_polynomial_chaos")
  (MULTILEVEL_POLYNOMIAL_CHAOS,     "multilevel_polynomial_chaos")
  (STOCH_COLLOCATION,               "stoch_collocation")
  (MULTIFIDELITY_STOCH_COLLOCATION, "multifidelity_stoch_collocation")
  (C3_FUNCTION_TRAIN,               "c3_function_train")
  (MULTIFIDELITY_FUNCTION_TRAIN,    "multifidelity_function_train")
  (MULTILEVEL_FUNCTION_TRAIN,       "multilevel_function_train")
  (BAYES_CALIBRATION,               "bayes_calibration")
  (CUBATURE_INTEGRATION,            "cubature")
  (QUADRATURE_INTEGRATION,          "quadrature")
  (SPARSE_GRID_INTEGRATION,         "sparse_grid")
  (GPAIS,                           "gpais")
  (POF_DARTS,                       "pof_darts")
  (RKD_DARTS,                       "rkd_darts")
  (IMPORT_POINTS,                   "import_points")
  (IMPORTANCE_SAMPLING,             "importance_sampling")
  (ADAPTIVE_SAMPLING,               "adaptive_sampling")
  (RANDOM_SAMPLING,                 "random_sampling")
  (MULTILEVEL_SAMPLING,             "multilevel_sampling")
  (MULTIFIDELITY_SAMPLING,          "multifidelity_sampling")
  (MULTILEVEL_MULTIFIDELITY_SAMPLING, "multilevel_multifidelity_sampling")
  (APPROX_CONTROL_VARIATE,          "approx_control_variate")
  (GEN_APPROX_CONTROL_VARIATE,      "gen_approx_control_variate")
  (MULTILEVEL_BLUE,                 "multilevel_blue")
  (LIST_SAMPLING,                   "list_sampling")
  (SURROGATE_BASED_LOCAL,           "surrogate_based_local")
  (DATA_FIT_SURROGATE_BASED_LOCAL,  "data_fit_surrogate_based_local")
  (HIERARCH_SURROGATE_BASED_LOCAL,  "hierarch_surrogate_based_local")
  (SURROGATE_BASED_GLOBAL,          "surrogate_based_global")
  (EFFICIENT_GLOBAL,                "efficient_global")
  (NONLINEAR_CG,                    "nonlinear_cg")
  (GENIE_DIRECT,                    "genie_direct")
  (GENIE_OPT_DARTS,                 "genie_opt_darts")
  (OPTPP_G_NEWTON,                  "optpp_g_newton")
  (OPTPP_Q_NEWTON,                  "optpp_q_newton")
  (OPTPP_FD_NEWTON,                 "optpp_fd_newton")
  (OPTPP_NEWTON,                    "optpp_newton")
  (OPTPP_CG,                        "optpp_cg")
  (OPTPP_PDS,                       "optpp_pds")
  (ASYNCH_PATTERN_SEARCH,           "asynch_pattern_search")
  (COLINY_BETA,                     "coliny_beta")
  (COLINY_COBYLA,                   "coliny_cobyla")
  (COLINY_DIRECT,                   "coliny_direct")
  (COLINY_EA,                       "coliny_ea")
  (COLINY_PATTERN_SEARCH,           "coliny_pattern_search")
  (COLINY_SOLIS_WETS,               "coliny_solis_wets")
  (BRANCH_AND_BOUND,                "branch_and_bound")
  (MOGA,                            "moga")
  (SOGA,                            "soga")
  (MESH_ADAPTIVE_SEARCH,            "mesh_adaptive_search")
  (MIT_NOWPAC,                      "nowpac")
  (MIT_SNOWPAC,                     "snowpac")
  (NPSOL_SQP,                       "npsol_sqp")
  (NLSSOL_SQP,                      "nlssol_sqp")
  (NLPQL_SQP,                       "nlpql_sqp")
  (NL2SOL,                          "nl2sol")
  //(REDUCED_SQP,                   "reduced_sqp")
  (DOT_BFGS,                        "dot_bfgs")
  (DOT_FRCG,                        "dot_frcg")
  (DOT_MMFD,                        "dot_mmfd")
  (DOT_SLP,                         "dot_slp")
  (DOT_SQP,                         "dot_sqp")
  (CONMIN_FRCG,                     "conmin_frcg")
  (CONMIN_MFD,                      "conmin_mfd")
  (DACE,                            "dace")
  (FSU_CVT,                         "fsu_cvt")
  (FSU_HALTON,                      "fsu_halton")
  (FSU_HAMMERSLEY,                  "fsu_hammersley")
  (PSUADE_MOAT,                     "psuade_moat")
  (NCSU_DIRECT,                     "ncsu_direct")
  (ROL,                             "rol")
  (DEMO_TPL,                        "demo_tpl")
  (EXTERNAL_PYTHON,                 "external_python")
  ;


/// bimap between sub-method enums and strings; only used in this
/// compilation unit (using bimap for consistency, though at time of
/// addition, only uni-directional mapping is supported)
static UShortStrBimap submethod_map =
  boost::assign::list_of<UShortStrBimap::relation>
  (HYBRID,                             "hybrid")
  (SUBMETHOD_COLLABORATIVE,            "collaborative")
  (SUBMETHOD_EMBEDDED,                 "embedded")
  (SUBMETHOD_SEQUENTIAL,               "sequential")
  (SUBMETHOD_LHS,                      "lhs")
  (SUBMETHOD_LOW_DISCREPANCY_SAMPLING, "low_discrepancy")
  (SUBMETHOD_RANDOM,                   "random")
  (SUBMETHOD_BOX_BEHNKEN,              "box_behnken")
  (SUBMETHOD_CENTRAL_COMPOSITE,        "central_composite")
  (SUBMETHOD_GRID,                     "grid")
  (SUBMETHOD_OA_LHS,                   "oa_lhs")
  (SUBMETHOD_OAS,                      "oas")
  (SUBMETHOD_ACV_IS,                   "acv_is")
  (SUBMETHOD_ACV_MF,                   "acv_mf")
  (SUBMETHOD_ACV_RD,                   "acv_rd")
  (SUBMETHOD_DREAM,                    "dream")
  (SUBMETHOD_WASABI,                   "wasabi")
  (SUBMETHOD_GPMSA,                    "gpmsa")
  (SUBMETHOD_MUQ,                      "muq")
  (SUBMETHOD_QUESO,                    "queso")
  (SUBMETHOD_OPTPP,                    "nip")
  (SUBMETHOD_NPSOL,                    "sqp")
  (SUBMETHOD_NPSOL_OPTPP,              "sqp_nip")
  (SUBMETHOD_DIRECT,                   "direct")
  (SUBMETHOD_EA,                       "ea")
  (SUBMETHOD_EGO,                      "ego")
  (SUBMETHOD_SBGO,                     "sbgo")
  (SUBMETHOD_CONVERGE_ORDER,           "converge_order")
  (SUBMETHOD_CONVERGE_QOI,             "converge_qoi")
  (SUBMETHOD_ESTIMATE_ORDER,           "estimate_order")
  ;


String Iterator::method_enum_to_string(unsigned short method_enum)
{
  UShortStrBimap::left_const_iterator lc_iter
    = method_map.left.find(method_enum);
  if (lc_iter == method_map.left.end()) {
    Cerr << "\nError: Invalid method_enum_to_string conversion: "
	 << method_enum << " not available." << std::endl;
    abort_handler(METHOD_ERROR);
  }
  return lc_iter->second;
}


unsigned short Iterator::method_string_to_enum(const String& method_str)
{
  UShortStrBimap::right_const_iterator rc_iter
    = method_map.right.find(method_str);
  if (rc_iter == method_map.right.end()) {
    Cerr << "\nError: Invalid method_string_to_enum conversion: "
	 << method_str << " not available." << std::endl;
    abort_handler(METHOD_ERROR);
  }
  return rc_iter->second;
}


String Iterator::submethod_enum_to_string(unsigned short submethod_enum)
{
  UShortStrBimap::left_const_iterator lc_iter
    = submethod_map.left.find(submethod_enum);
  if (lc_iter == submethod_map.left.end()) {
    Cerr << "\nError: Invalid submethod_enum_to_string conversion: "
	 << submethod_enum << " not available." << std::endl;
    abort_handler(METHOD_ERROR);
  }
  return lc_iter->second;
}

std::shared_ptr<Iterator> Iterator::get_iterator(ProblemDescDB& problem_db, ParallelLibrary& parallel_lib) {
  ProblemDescDB* const study_ptr = problem_db.get_rep().get();
  auto& study_cache = Iterator::iteratorCache[study_ptr];
  auto id_method = problem_db.method_id();
  if(id_method.empty())
    id_method = "NO_METHOD_ID";
  auto i_it
    = std::find_if(study_cache.begin(), study_cache.end(),
                  [&id_method](std::shared_ptr<Iterator> iter) {return iter->method_id() == id_method;});
  if (i_it == study_cache.end()) {
    study_cache.push_back(IteratorUtils::get_iterator(problem_db, parallel_lib));
    i_it = --study_cache.end();
  }
  return *i_it;
}

std::shared_ptr<Iterator> Iterator::get_iterator(ProblemDescDB& problem_db, ParallelLibrary& parallel_lib, std::shared_ptr<Model> model) {
  const ProblemDescDB* const study_ptr = problem_db.get_rep().get();
  auto& study_cache = Iterator::iteratorCache[study_ptr];
  auto id_method = problem_db.method_id();
  if(id_method.empty())
    id_method = "NO_METHOD_ID";
  auto i_it
    = std::find_if(study_cache.begin(), study_cache.end(),
                    [&id_method](std::shared_ptr<Iterator> iter) {return iter->method_id() == id_method;});

  // if Iterator does not already exist, then create it
  if (i_it == study_cache.end()) {
    study_cache.push_back(IteratorUtils::get_iterator(problem_db, parallel_lib, model));
    i_it = --study_cache.end();
  }
  // idMethod already exists, but check for same model.  If !same, instantiate
  // new rather than update (i_it->iterated_model(model)) all shared instances.
  else if (model != (*i_it)->iterated_model()) {
    study_cache.push_back(IteratorUtils::get_iterator(problem_db, parallel_lib, model));
    i_it = --study_cache.end();
  }
  return *i_it;
}


std::shared_ptr<Iterator> Iterator::get_iterator(
  const String& method_name, std::shared_ptr<Model> model) {

  auto i_it
    = std::find_if(Iterator::iteratorByNameCache.begin(), Iterator::iteratorByNameCache.end(),
                  [&method_name](std::shared_ptr<Iterator> iter) {return iter->method_string() == method_name;});
  // if Iterator does not already exist, then create it
  if (i_it == Iterator::iteratorByNameCache.end()) {
    Iterator::iteratorByNameCache.push_back(IteratorUtils::get_iterator(method_name, model));
    i_it = --Iterator::iteratorByNameCache.end();
  }
  // method_name already exists, but check for same model. If !same, instantiate
  // new rather than update (i_it->iterated_model(model)) all shared instances.
  else if (model != (*i_it)->iterated_model()) {
    Iterator::iteratorByNameCache.push_back(IteratorUtils::get_iterator(method_name, model));
    i_it = --Iterator::iteratorByNameCache.end();
  }
  return *i_it;
}


std::list<std::shared_ptr<Iterator>>& Iterator::iterator_cache(ProblemDescDB& problem_db) {
  const ProblemDescDB* const study_ptr = problem_db.get_rep().get();
  try {
    return Iterator::iteratorCache.at(study_ptr);
  } catch(std::out_of_range) {
    Cerr << "Iterator::iterator_cache() called with nonexistent study!\n";
    throw;
  }
}


void Iterator::remove_cached_iterator(const ProblemDescDB& problem_db) {
  const ProblemDescDB* const study_ptr = problem_db.get_rep().get();
  Iterator::iteratorCache.erase(study_ptr);
}


void Iterator::update_from_model(const Model& model)
{
  //bool err_flag = false;

  maxEvalConcurrency = model.derivative_concurrency(); // baseline

  // default activeSet is all specified response data is active
  activeSet = model.current_response().active_set(); // copy

  // bestResponseArray initialized in "user space" prior to any recasts
  Response best_resp = model.current_response().copy();
  // Set bestResponse ASV to vector of 1's since only fnValues are used.
  // NOTE: bestResponse initialization above may allocate space for gradients
  // or Hessians (which wastes space in current usage).
  ShortArray asv(best_resp.num_functions(), 1);
  best_resp.active_set_request_vector(asv);
  bestResponseArray.push_back(best_resp);

  //if (err_flag)
  //  abort_handler(METHOD_ERROR);
}


void Iterator::run(ParLevLIter pl_iter)
{
  set_communicators(pl_iter);
  run(); // invoke overloaded version
}


/** Iterator supports a construct/initialize-run/pre-run/core-run/post-run/
    finalize-run/destruct progression. This member (non-virtual) function
    sequences these run phases. */
void Iterator::run()
{
  ++execNum;

  if(evaluationsDBState == EvaluationsDBState::UNINITIALIZED) {
    evaluationsDBState
= evaluationsDB.iterator_allocate(method_id(), top_level());
    if(evaluationsDBState == EvaluationsDBState::ACTIVE)
      declare_sources();
  }

  String method_string = method_enum_to_string(methodName);
  initialize_run();
  if (summaryOutputFlag)
    Cout << "\n>>>>> Running "  << method_string <<" iterator.\n";
  if (runOptions.preRun) {
    if (summaryOutputFlag && outputLevel > NORMAL_OUTPUT)
Cout << "\n>>>>> " << method_string <<": pre-run phase.\n";
    pre_run();
    pre_output(); // for now, the helper manages whether output is needed
  }
  if (runOptions.run) {
    //core_input();
    if (summaryOutputFlag && outputLevel > NORMAL_OUTPUT)
Cout << "\n>>>>> " << method_string <<": core run phase.\n";
    core_run();
    //core_output();
  }
  if (runOptions.postRun) {
    post_input();
    if (summaryOutputFlag && outputLevel > NORMAL_OUTPUT)
Cout << "\n>>>>> " << method_string <<": post-run phase.\n";
    post_run(Cout); // stream could be passed through run() API if needed
  }
  if (summaryOutputFlag)
    Cout << "\n<<<<< Iterator " << method_string <<" completed.\n";
  finalize_run();
  resultsDB.flush();
}


/** Perform initialization phases of run sequence, like allocating
    memory and setting instance pointers.  Commonly used in
    sub-iterator executions.  This is a virtual function; when
    re-implementing, a derived class must call its nearest parent's
    initialize_run(), typically _before_ performing its own
    implementation steps. */
void Iterator::initialize_run()
{
   // no op
}


/** pre-run phase, which a derived iterator may optionally
    reimplement; when not present, pre-run is likely integrated into
    the derived run function.  This is a virtual function; when
    re-implementing, a derived class must call its nearest parent's
    pre_run(), if implemented, typically _before_ performing its own
    implementation steps. */
void Iterator::pre_run()
{
  // no op
}


/** Virtual run function for the iterator class hierarchy.  All
    derived classes need to redefine it. */
void Iterator::core_run()
{
  Cerr << "Error: Letter lacking redefinition of virtual core_run() function."
  << "\nNo default iteration defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
}


/** Post-run phase, which a derived iterator may optionally
    reimplement; when not present, post-run is likely integrated into
    run.  This is a virtual function; when re-implementing, a derived
    class must call its nearest parent's post_run(), typically _after_
    performing its own implementation steps. */
void Iterator::post_run(std::ostream& s)
{
  // no op
}


/** Optional: perform finalization phases of run sequence, like
    deallocating memory and resetting instance pointers.  Commonly
    used in sub-iterator executions.  This is a virtual function; when
    re-implementing, a derived class must call its nearest parent's
    finalize_run(), typically _after_ performing its own
    implementation steps. */
void Iterator::finalize_run()
{
  // no op
}


void Iterator::resize_communicators(ParLevLIter pl_iter, bool reinit_comms)
{
  bool multiproc = (pl_iter->server_communicator_size() > 1);
  if (reinit_comms) {
    // Free communicators before we rebuild:
    short mapping_code;
    if (multiproc) {
      mapping_code = FREE_COMMS;
      parallelLib.bcast(mapping_code, *pl_iter);
      parallelLib.bcast(maxEvalConcurrency, *pl_iter);
    }
    free_communicators(pl_iter);

    // Re-initialize communicators:
    if (multiproc) {
      mapping_code = INIT_COMMS;
      parallelLib.bcast(mapping_code, *pl_iter);
    }
    init_communicators(pl_iter);
    if (multiproc) iteratedModel->stop_init_communicators(pl_iter);
  }

  // update message lengths for send/receive of parallel jobs (normally
  // performed once in Model::init_communicators() just after construct time)
  iteratedModel->estimate_message_lengths();
  if (multiproc) {
    short mapping_code = ESTIMATE_MESSAGE_LENGTHS;
    parallelLib.bcast(mapping_code, *pl_iter);
  }
}


void Iterator::init_communicators(ParLevLIter pl_iter)
{
  // Don't need to include maxEvalConcurrency since this is constant for
  // a particular Iterator/Model pair: Models can be reused in different
  // contexts, but non-meta-iterators should only have a single Model,
  // providing derivative concurrency, and a single derived max-concurrency.
  //SizetIntPair key(pl_index, maxEvalConcurrency);
  size_t pl_index = parallelLib.parallel_level_index(pl_iter);
  std::map<size_t, ParConfigLIter>::iterator map_iter
    = methodPCIterMap.find(pl_index);
  if (map_iter == methodPCIterMap.end()) { // this config does not exist
    parallelLib.increment_parallel_configuration(pl_iter);
    methodPCIterMap[pl_index] = methodPCIter
= parallelLib.parallel_configuration_iterator();
    derived_init_communicators(pl_iter);
  }
  else {
    methodPCIter = map_iter->second;
    // don't need to invoke derived_init_communicators() since each unique
    // init only needs to be recursed once (see also Model::init_comms)
  }

  // Ordering: must perform method recourse after construction, and would
  // prefer to perform recourse before initialization of comms (so that
  // previous initialization does not need to be freed and then replaced).
  // But for NestedModel's subIterator, it would be complicated to insert
  // recourse after ctor and before init_comms (see management of circular
  // dependency in NestedModel::drived_init_communicators()), so we instead
  // perform recourse after derived_init_comms above has completed its
  // recursion (requiring free and re-init for method recourse).  But we do
  // keep this all within the scope of the init_comms recursion so that we
  // wrap up all initialization here, prior to set_comms downstream.
  check_sub_iterator_conflict(); // Note: can pull pl_iter from methodPCIter

  // After partitioning is complete, output tags for concurrent
  // iterators are established.  Initialize the eval id prefix for
  // this Iterator and its underlying Model.  This may get appended
  // to by any runtime updates as eval ids change.
  eval_tag_prefix(parallelLib.output_manager().build_output_tag());
}


bool Iterator::top_level()
{
  return topLevel;
}


void Iterator::top_level(bool flag)
{
  topLevel = flag;
}


void Iterator::derived_init_communicators(ParLevLIter pl_iter)
{
  if (iteratedModel) // default: init comms for iteratedModel
    iteratedModel->init_communicators(pl_iter, maxEvalConcurrency); // recurse
}


void Iterator::set_communicators(ParLevLIter pl_iter)
{

  // set the comms within Iterator: methodPCIter, miPLIndex, & derived.
  // > miPLIndex is the index within ParallelConfiguration::miPLIters
  // > pl_index (key within methodPCIterMap) is the index within
  //   ParallelLibrary::parallelLevels (is configuration independent)
  size_t pl_index = parallelLib.parallel_level_index(pl_iter);
  std::map<size_t, ParConfigLIter>::iterator map_iter
    = methodPCIterMap.find(pl_index);
  if (map_iter == methodPCIterMap.end()) { // this config does not exist
    Cerr << "Error: failure in parallel configuration lookup in Iterator::"
          << "set_communicators() for pl_index = " << pl_index << std::endl;
    abort_handler(METHOD_ERROR);
  }
  else
    methodPCIter = map_iter->second;

  // This corresponds to pl_iter, prior to sub-iterator partitioning, and
  // is therefore not that useful (misleading in MetaIterators).
  //miPLIndex = methodPCIter->mi_parallel_level_index(pl_iter);

  // Unlike init_comms, set_comms DOES need to be recursed each time to
  // activate the correct comms at each level of the recursion.
  derived_set_communicators(pl_iter);
}


void Iterator::derived_set_communicators(ParLevLIter pl_iter)
{
  if (iteratedModel) // default: set comms within iteratedModel
    iteratedModel->set_communicators(pl_iter, maxEvalConcurrency);  // recurse
}


void Iterator::free_communicators(ParLevLIter pl_iter)
{
  // Note: deallocations do not utilize reference counting -> the _first_
  // call to free a particular configuration deallocates it and all
  // subsequent calls are ignored (to prevent multiple deallocations).
  size_t pl_index = parallelLib.parallel_level_index(pl_iter);
  std::map<size_t, ParConfigLIter>::iterator map_iter
    = methodPCIterMap.find(pl_index);
  if (map_iter != methodPCIterMap.end()) { // this config still exists
    methodPCIter = map_iter->second;
    // Like derived_init, derived_free can be protected inside found block
    derived_free_communicators(pl_iter);
    methodPCIterMap.erase(pl_index);
  }
}


void Iterator::derived_free_communicators(ParLevLIter pl_iter)
{
  if (iteratedModel) // default: free comms on iteratedModel
    iteratedModel->free_communicators(pl_iter, maxEvalConcurrency); // recurse
}


void Iterator::reset()
{
  // no op
}


void Iterator::initialize_iterator(int job_index)
{
  Cerr << "Error: letter class does not redefine initialize_iterator virtual "
  << "fn.\nNo default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
}


void Iterator::pack_parameters_buffer(MPIPackBuffer& send_buffer, int job_index)
{
  Cerr << "Error: letter class does not redefine pack_parameters_buffer "
  << "virtual fn.\nNo default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
}


void Iterator::
unpack_parameters_buffer(MPIUnpackBuffer& recv_buffer, int job_index)
{
  Cerr << "Error: letter class does not redefine unpack_parameters_buffer "
  << "virtual fn.\nNo default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
}


void Iterator::
unpack_parameters_initialize(MPIUnpackBuffer& recv_buffer, int job_index)
{
  Cerr << "Error: letter class does not redefine unpack_parameters_initialize"
  << " virtual fn.\nNo default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
}


void Iterator::pack_results_buffer(MPIPackBuffer& send_buffer, int job_index)
{
  Cerr << "Error: letter class does not redefine pack_results_buffer virtual "
  << "fn.\nNo default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
}


void Iterator::
unpack_results_buffer(MPIUnpackBuffer& recv_buffer, int job_index)
{
  Cerr << "Error: letter class does not redefine unpack_results_buffer "
  << "virtual fn.\nNo default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
}


void Iterator::update_local_results(int job_index)
{
  Cerr << "Error: letter class does not redefine update_local_results "
  << "virtual  fn.\nNo default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
}


std::shared_ptr<Variables> Iterator::variables_results()
{
  return bestVariablesArray.front(); // default implementation if no override
}


std::shared_ptr<const Variables> Iterator::variables_results() const
{
  return bestVariablesArray.front(); // default implementation if no override
}

const VariablesArray& Iterator::variables_array_results()
{
  return bestVariablesArray; // default implementation if no override
}


const Response& Iterator::response_results() const
{
  return bestResponseArray.front(); // default implementation if no override
}


const ResponseArray& Iterator::response_array_results()
{
  return bestResponseArray; // default implementation if no override
}


void Iterator::response_results_active_set(const ActiveSet& set)
{
  bestResponseArray.front().active_set(set);
}


const RealSymMatrix& Iterator::response_error_estimates() const
{

  Cerr << "Error: letter class does not redefine response_error_estimates "
	 << "virtual fn.\nNo default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
  throw METHOD_ERROR; // never reached; prevents MSVS from squawking about lack of function return
}


void Iterator::initial_point(const Variables& pt)
{
  initial_point(pt.continuous_variables());
}


void Iterator::initial_point(const RealVector& pt)
{

  Cerr << "Error: letter class does not redefine initial_point() virtual fn."
	 << "\n       No default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
}


void Iterator::initial_points(const VariablesArray& pts)
{
  Cerr << "Error: letter class does not redefine initial_points() virtual fn."
	 << "\n       No default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
}


const VariablesArray& Iterator::initial_points() const
{
  Cerr << "Error: letter class does not redefine initial_points "
            "virtual fn.\nNo default defined at base class." << std::endl;
  abort_handler(METHOD_ERROR);
  throw METHOD_ERROR; // never reached; prevents MSVS from squawking about lack of function return
}


void Iterator::
update_callback_data(const RealVector& cv_initial,
		     const RealVector& cv_lower_bnds,
		     const RealVector& cv_upper_bnds,
		     const RealMatrix& lin_ineq_coeffs,
		     const RealVector& lin_ineq_lb,
		     const RealVector& lin_ineq_ub,
		     const RealMatrix& lin_eq_coeffs,
		     const RealVector& lin_eq_tgt,
		     const RealVector& nln_ineq_lb,
		     const RealVector& nln_ineq_ub,
		     const RealVector& nln_eq_tgt)
{
  Cerr << "Error: letter class does not redefine update_callback_data() "
	 << "virtual fn.\n       No default defined at base class."<< std::endl;
  abort_handler(METHOD_ERROR);
}


const RealMatrix& Iterator::callback_linear_ineq_coefficients() const
{
  Cerr << "Error: letter class does not redefine callback_linear_ineq_"
	 << "coefficients() virtual fn.\n       No default defined at base "
	 << "class." << std::endl;
  abort_handler(METHOD_ERROR);
  throw METHOD_ERROR; // never reached; silences warnings/errors on some compilers about lack of return
}


const RealVector& Iterator::callback_linear_ineq_lower_bounds() const
{
  Cerr << "Error: letter class does not redefine callback_linear_ineq_"
	 << "lower_bounds() virtual fn.\n       No default defined at base "
	 << "class." << std::endl;
  abort_handler(METHOD_ERROR);
  throw METHOD_ERROR; // never reached; silences warnings/errors on some compilers about lack of return
}


const RealVector& Iterator::callback_linear_ineq_upper_bounds() const
{

  Cerr << "Error: letter class does not redefine callback_linear_ineq_"
	 << "upper_bounds() virtual fn.\n       No default defined at base "
	 << "class." << std::endl;
  abort_handler(METHOD_ERROR);
  throw METHOD_ERROR;
}


bool Iterator::accepts_multiple_points() const
{
  return false;
}


bool Iterator::returns_multiple_points() const
{
  return false;
}


/** For Gauss-Newton Hessian requests, activate the 2 bit and mask the 4 bit. */
void Iterator::
gnewton_set_recast(const Variables& recast_vars, const ActiveSet& recast_set,
		   ActiveSet& sub_model_set)
{
  // AUGMENT standard mappings in RecastModel::set_mapping()
  const ShortArray& sub_model_asv = sub_model_set.request_vector();
  size_t i, num_sm_fns = sub_model_asv.size();
  for (i=0; i<num_sm_fns; ++i)
    if (sub_model_asv[i] & 4) { // add 2 bit and remove 4 bit
      short sm_asv_val = ( (sub_model_asv[i] | 2) & 3);
      sub_model_set.request_value(sm_asv_val, i);
    }
}


/** This is a helper function that provides modularity on incoming Model. */
void Iterator::initialize_model_graphics(Model& model, int iterator_server_id)
{
  OutputManager& mgr = parallelLib.output_manager();
  bool auto_log = false;

  // For graphics, limit (currently) to server id 1, for both ded scheduler
  // (parent partition rank 1) and peer partitions (parent partition rank 0)
  if (mgr.graph2DFlag && iterator_server_id == 1) // initialize the 2D plots
    { model.create_2d_plots();           auto_log = true; }

  // initialize the tabular data file on all iterator schedulers
  if (mgr.tabularDataFlag)
    { model.create_tabular_datastream(); auto_log = true; }

  if (auto_log) // turn out automatic graphics logging
    model.auto_graphics(true);
}


/** This is a convenience function for encapsulating graphics
    initialization operations. It is overridden by derived classes
    that specialize the graphics display. */
void Iterator::initialize_graphics(int iterator_server_id)
{
  initialize_model_graphics(*iteratedModel, iterator_server_id);
}


/** This virtual function provides additional iterator-specific final results
    outputs beyond the function evaluation summary printed in finalize_run(). */
void Iterator::print_results(std::ostream& s, short results_state)
{
  // no op
}


size_t Iterator::num_samples() const
{
  return 0;
}


void Iterator::
sampling_reset(size_t min_samples, bool all_data_flag, bool stats_flag)
{
  Cerr << "Error: letter class does not redefine sampling_reset() virtual "
         << "fn.\nThis iterator does not support sampling." << std::endl;
  abort_handler(METHOD_ERROR);
}


void Iterator::sampling_reference(size_t samples_ref)
{
  // no op
}


void Iterator::sampling_increment()
{
  Cerr << "Error: letter class does not redefine sampling_increment() "
	 << "virtual fn.\nThis iterator does not support incremental sampling."
	 << std::endl;
  abort_handler(METHOD_ERROR);
}


void Iterator::random_seed(int seed)
{
  // no op
}


unsigned short Iterator::sampling_scheme() const
{
  Cerr << "Error: letter class does not redefine sampling_scheme() virtual "
         << "fn.\nThis iterator does not support sampling." << std::endl;
  abort_handler(METHOD_ERROR);
  throw METHOD_ERROR; // never reached; prevents MSVS from squawking about lack of function return
}


std::shared_ptr<Model> Iterator::algorithm_space_model()
{
  Cerr << "Error: letter class does not redefine algorithm_space_model() "
         << "virtual fn.\nThis iterator does not support a single model "
	 << "instance." << std::endl;
  abort_handler(METHOD_ERROR);
  throw METHOD_ERROR; // never reached; prevents MSVS from squawking about lack of function return
}


/** This is used to avoid clashes in state between non-object-oriented (i.e.,
    F77, C) iterator executions, when such iterators could potentially be
    executing simultaneously (e.g., nested execution).  It is not an issue
    (and a used method is not reported) in cases where a helper execution is
    completed before a lower level one could be initiated; an example of this
    is DIRECT for maximization of expected improvement: the EIF maximization
    is completed before a new point evaluation (which could include nested
    iteration) is performed. */
void Iterator::check_sub_iterator_conflict()
{
  // no op
}


unsigned short Iterator::uses_method() const
{
  return SUBMETHOD_NONE; // no enabling iterator for this iterator
}


void Iterator::method_recourse(unsigned short method_name)
{
  Cerr << "Error: no method recourse defined for detected method conflict.\n"
	 << "       Please revise method selections." << std::endl;
  abort_handler(METHOD_ERROR);
}


const VariablesArray& Iterator::all_variables()
{
  Cerr << "Error: letter class does not redefine all_variables() virtual fn."
         << "\n       This iterator does not support variables histories."
	 << std::endl;
  abort_handler(METHOD_ERROR);
  throw METHOD_ERROR; // never reached; prevents MSVS from squawking about lack of function return
}


const RealMatrix& Iterator::all_samples()
{
  Cerr << "Error: letter class does not redefine all_samples() virtual fn."
         << "\n       This iterator does not support sample histories."
	 << std::endl;
  abort_handler(METHOD_ERROR);
  throw METHOD_ERROR; // never reached; prevents MSVS from squawking about lack of function return
}


const IntResponseMap& Iterator::all_responses() const
{
  Cerr << "Error: letter class does not redefine all_responses() virtual fn."
         << "\n       This iterator does not support response histories."
	 << std::endl;
  abort_handler(METHOD_ERROR);
  throw METHOD_ERROR; // never reached; prevents MSVS from squawking about lack of function return
}


bool Iterator::compact_mode() const
{ return false; }


IntIntPair Iterator::estimate_partition_bounds()
{
  return iteratedModel->estimate_partition_bounds(maxEvalConcurrency);
}


void Iterator::sub_iterator_flag(bool si_flag)
{
  // Implementation in .cpp to keep the enum mapping out of the header
  // If outputLevel were to change after call to this function, would
  // need to recheck/set status of summaryOyutputFlag
  subIteratorFlag = si_flag;
  // enable summary output for verbose sub-iterators
  summaryOutputFlag = (subIteratorFlag && outputLevel > NORMAL_OUTPUT);
}


void Iterator::
nested_variable_mappings(const SizetArray& c_index1,
			 const SizetArray& di_index1,
			 const SizetArray& ds_index1,
			 const SizetArray& dr_index1,
			 const ShortArray& c_target2,
			 const ShortArray& di_target2,
			 const ShortArray& ds_target2,
			 const ShortArray& dr_target2)
{
  iteratedModel->nested_variable_mappings(c_index1,  di_index1,  ds_index1,
					   dr_index1, c_target2, di_target2,
					   ds_target2, dr_target2);
}

void Iterator::
nested_response_mappings(const RealMatrix& primary_coeffs,
			 const RealMatrix& secondary_coeffs)
{
  // no op
}

StrStrSizet Iterator::run_identifier() const
{
  return(boost::make_tuple(method_enum_to_string(methodName),
			   method_id(), execNum));
}


//void Iterator::pre_output(const String& filename)
void Iterator::pre_output()
{
  // distinguish between defaulted pre-run and user-specified
  if (!runOptions.requestedUserModes)
    return;

  const String& filename = runOptions.preRunOutput;
  if (filename.empty()) {
    if (outputLevel > QUIET_OUTPUT)
      Cout << "\nPre-run phase complete: no output requested.\n" << std::endl;
    return;
  }

  Cerr << "Error: letter class does not redefine pre_output() virtual fn."
    << "\n        This iterator does not support pre-run output."
    << std::endl;
}


void Iterator::post_input()
{
    // distinguish between defaulted post-run and user-specified
    if (!runOptions.requestedUserModes)
      return;

    const String& filename = runOptions.postRunInput;
    if (outputLevel > QUIET_OUTPUT) {
      if (filename.empty())
	      Cout << "\nPost-run phase initialized: no input requested.\n"
	        << std::endl;
      else {
	      // this should be unreachable due to command-line parsing
	      Cerr << "\nError: method " << method_enum_to_string(methodName)
	      << " does not support post-run file input." << std::endl;
	      abort_handler(METHOD_ERROR);
      }
    }
}

/** This prepend may need to become a virtual function if the tagging
    should propagate to other subModels or helper Iterators an
    Iterator may contain. */
void Iterator::eval_tag_prefix(const String& eval_id_str)
{
  iteratedModel->eval_tag_prefix(eval_id_str);
}

/** Rationale: The parser allows multiple user-specified methods with
    empty (unspecified) ID. However, only a single Iterator with empty
    ID can be constructed (if it's the only one present, or the "last
    one parsed"). Therefore decided to prefer NO_METHOD_ID over NO_METHOD_ID_<num>
    for (partial) consistency with interface NO_ID convention. The addition of
    _METHOD_ is it distinguish methods, models and interfaces in the HDF5 output. */
String Iterator::user_auto_id()
{
  // // increment and then use the current ID value
  // return String("NO_ID_") + std::to_string(++userAutoIdNum);
  return String("NO_METHOD_ID");
}

/** Rationale: For now NOSPEC_METHOD_ID_ is chosen due to historical
    id="NO_SPECIFICATION" used for internally-constructed
    Iterators. Longer-term, consider auto-generating an ID that
    includes the context from which the method is constructed, e.g.,
    the parent method or model's ID, together with its name. */
String Iterator::no_spec_id()
{
  // increment and then use the current ID value
  return String("NOSPEC_METHOD_ID_") + std::to_string(++noSpecIdNum);
}


/** Protected function to only be called on letters */
void Iterator::export_final_surrogates(Model& data_fit_surr_model)
{
  if (!exportSurrogate)
    return;

  // BMA: Seems might be better encapsulated in a DataFitSurrModel
  // Also, dynamic cast the contained model and bail if wrong?

  const auto& resp_labels = ModelUtils::response_labels(data_fit_surr_model);
  auto& approxs = data_fit_surr_model.approximations();
  if (resp_labels.size() != approxs.size()) {
    Cerr << "\nError: Method cannot export_model(s) due to improperly sized "
	 << "response\n       descriptors. Found " << approxs.size()
	 << " surrogates and " << resp_labels.size() << " descriptors."
	 << std::endl;
    abort_handler(METHOD_ERROR);
  }

  auto rlabel_it = resp_labels.begin();
  auto approx_it = approxs.begin();
  for ( ; approx_it != approxs.end(); ++rlabel_it, ++approx_it) {
    const Variables& vars = *data_fit_surr_model.current_variables();
    approx_it->export_model(vars, *rlabel_it, surrExportPrefix, surrExportFormat);
  }
}

ParallelLibrary* Iterator::parallel_library_ptr() const
{
  return (&parallelLib == &dummy_lib) ? nullptr : &parallelLib;
}


OutputManager* Iterator::output_manager_ptr() const
{
  if (sharedStudyServices)
    return sharedStudyServices->output_manager_ptr();

  ParallelLibrary* parallel_lib = parallel_library_ptr();
  return parallel_lib ? &parallel_lib->output_manager() : nullptr;
}


RunOptions* Iterator::run_options_ptr() const
{
  return &runOptions;
}


StudyServices* Iterator::study_services_ptr() const
{
  return sharedStudyServices.get();
}


std::shared_ptr<StudyServices> Iterator::study_services() const
{
  return sharedStudyServices;
}


StudyRuntime Iterator::study_runtime() const
{
  return StudyRuntime(parallelLib, output_manager_ptr());
}


void Iterator::assign_requested_view(Model& model, const ViewRequest& request)
{
  // Guard 1: only the DI path has a variables store.
  const Variables& vars = *model.current_variables();
  const std::shared_ptr<IRStore>& vs = vars.variables_store_ptr();
  if (!vs) return; // legacy-built model — do nothing

  // Guard 2: no algorithm configured yet (e.g. meta-iterators before their
  // sub-iterator is set); methodName == 0 means DEFAULT_METHOD.
  if (!methodName) return;

  // Guard 3: explicit user-supplied active= view takes precedence.
  short user_view = vs->get<short>("view");
  if (user_view != DEFAULT_VIEW) {
    model.mark_active_view_assigned();
    return;
  }

  // Resolve the spec.
  short spec = DEFAULT_VIEW; // sentinel meaning "no change"

  // responseRule: objectives or non-Bayes calibration terms → DESIGN.
  if (request.responseRule) {
    short fn_type = model.primary_fn_type();
    if (fn_type == OBJECTIVE_FNS ||
        (fn_type == CALIB_TERMS && methodName != BAYES_CALIBRATION)) {
      spec = DESIGN_VIEW;
    }
  }

  if (spec == DEFAULT_VIEW) {
    // No response override; interpret the spec directly.
    switch (request.spec) {
    case ViewRequest::KEEP:
      return; // leave the model's view alone

    case ViewRequest::ALL:
      spec = ALL_VIEW; break;
    case ViewRequest::DESIGN:
      spec = DESIGN_VIEW; break;
    case ViewRequest::UNCERTAIN:
      spec = UNCERTAIN_VIEW; break;
    case ViewRequest::ALEATORY_UNCERTAIN:
      spec = ALEATORY_UNCERTAIN_VIEW; break;
    case ViewRequest::EPISTEMIC_UNCERTAIN:
      spec = EPISTEMIC_UNCERTAIN_VIEW; break;
    case ViewRequest::STATE:
      spec = STATE_VIEW; break;

    case ViewRequest::UNCERTAIN_BY_COUNTS: {
      // Pick view from uncertain variable counts; keep current view if none.
      const SharedVariablesData& svd = vars.shared_data();
      size_t num_cauv = 0, num_dauiv = 0, num_dausv = 0, num_daurv = 0;
      size_t num_ceuv = 0, num_deuiv = 0, num_deusv = 0, num_deurv = 0;
      svd.aleatory_uncertain_counts(num_cauv, num_dauiv, num_dausv, num_daurv);
      svd.epistemic_uncertain_counts(num_ceuv, num_deuiv, num_deusv, num_deurv);
      size_t num_auv = num_cauv + num_dauiv + num_dausv + num_daurv;
      size_t num_euv = num_ceuv + num_deuiv + num_deusv + num_deurv;
      if      (num_auv && num_euv) spec = UNCERTAIN_VIEW;
      else if (num_euv)            spec = EPISTEMIC_UNCERTAIN_VIEW;
      else if (num_auv)            spec = ALEATORY_UNCERTAIN_VIEW;
      else return; // no uncertain vars: keep current view (DI divergence; see DI_CLEANUP_TODO.md)
      break;
    }
    }
  }

  // Determine whether the current domain is relaxed.
  short cur_view = vars.view().first;
  bool relaxed = (cur_view == RELAXED_ALL ||
                  (cur_view >= RELAXED_DESIGN && cur_view <= RELAXED_STATE));

  // Build a human-readable label for conflict error messages.
  String label = method_id();
  if (label.empty()) label = method_enum_to_string(methodName);

  model.assign_inferred_view(Variables::method_map(spec, relaxed), label);
}

} // namespace Dakota
