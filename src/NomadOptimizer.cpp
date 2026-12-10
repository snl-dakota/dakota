/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

//- Class:       NomadOptimizer
//- Description: Implementation of the NOMADOptimizer class, including
//		    derived subclasses used by the NOMAD Library.
//- Owner:       Patty Hough
//- Checked by:
//- Version: $Id$

#include <ProblemDescDB.hpp>

#include <algorithm>
#include <sstream>

#include <nomad.hpp>
#include "NomadOptimizer.hpp"
#include "model_utils.hpp"

using namespace std;

namespace Dakota {

// Main Class: NomadOptimizer

NomadOptimizer::NomadOptimizer(ProblemDescDB& problem_db, ParallelLibrary& parallel_lib, std::shared_ptr<Model> model):
  Optimizer(problem_db, parallel_lib, model, std::shared_ptr<TraitsBase>(new NomadTraits()))
{
  // Initial and minimum poll (step) sizes; 0.0 = unspecified (NOMAD default)
  initPollSize = probDescDB.get<const Real>("method.mesh_adaptive_search.initial_delta");
  minPollSize = probDescDB.get<const Real>("method.mesh_adaptive_search.variable_tolerance");

  // Set Rnd Seed
  randomSeed = probDescDB.get<int>("method.random_seed");

  // Set Max # of BB Evaluations
  //maxBlackBoxEvals = probDescDB.get<size_t>("method.max_function_evaluations");

  // STATS_FILE -- File Output
  outputFormat =
    probDescDB.get<const String>("method.mesh_adaptive_search.display_format");

  // DISPLAY_ALL_EVAL -- If set, shows all evaluation points during
  // Outputs, instead of just improvements
  displayAll =
    probDescDB.get<bool>("method.mesh_adaptive_search.display_all_evaluations");

  // Maximum number of iterations.
  //maxIterations = probDescDB.get<size_t>("method.max_iterations");

  // VNS = Variable Neighbor Search, it is used to escape local minima
  // if VNS >0.0, the NOMAD Parameter must be set with a Real number.
  vns =
    probDescDB.get<const Real>("method.mesh_adaptive_search.variable_neighborhood_search");

  // Number of dimensions up to which should be perturbed (according
  // to adjacency matrices) to determine categorical neighbors.
  numHops = probDescDB.get<int>("method.mesh_adaptive_search.neighbor_order");

  // Set the History File, which will contain all the evaluations history
  historyFile =
    probDescDB.get<const String>("method.mesh_adaptive_search.history_file");

  // Identify which integer set variables are categorical.
  discreteSetIntCat =
    probDescDB.get<const BitArray>("variables.discrete_design_set_int.categorical");

  // Identify which real set variables are categorical.
  discreteSetRealCat =
    probDescDB.get<const BitArray>("variables.discrete_design_set_real.categorical");

  // Adjacency matrices for integer categorical variables.
  discreteSetIntAdj =
    probDescDB.get<RealMatrixArray>("variables.discrete_design_set_int.adjacency_matrix");

  // Adjacency matrices for real categorical variables.
  discreteSetRealAdj =
    probDescDB.get<RealMatrixArray>("variables.discrete_design_set_real.adjacency_matrix");

  // Adjacency matrices for string variables.
  discreteSetStrAdj =
    probDescDB.get<RealMatrixArray>("variables.discrete_design_set_str.adjacency_matrix");

  // Definition for how to use surrogate model.
  useSurrogate = probDescDB.get<const String>("method.mesh_adaptive_search.use_surrogate");
}

NomadOptimizer::NomadOptimizer(const IRStore& method_store, std::shared_ptr<Model> model,
               std::shared_ptr<StudyServices> services):
  Optimizer(std::move(services), method_store, model, std::shared_ptr<TraitsBase>(new NomadTraits()))
{
  const auto& vars_store_ptr = model->current_variables()->variables_store_ptr();
  if (!vars_store_ptr) {
    Cerr << "Error: Model in NomadOptimizer constructor does not have a "
         << "valid Variables IRStore." << std::endl;
    abort_handler(-1);
  }

  // Initial and minimum poll (step) sizes; 0.0 = unspecified (NOMAD default)
  initPollSize = method_store.get<Real>("mesh_adaptive_search.initial_delta");
  minPollSize = method_store.get<Real>("mesh_adaptive_search.variable_tolerance");

  // Set Rnd Seed
  randomSeed = method_store.get<int>("random_seed");

  // Set Max # of BB Evaluations
  //maxBlackBoxEvals = method_store.get<size_t>("max_function_evaluations");

  // STATS_FILE -- File Output
  outputFormat =
    method_store.get<String>("mesh_adaptive_search.display_format");

  // DISPLAY_ALL_EVAL -- If set, shows all evaluation points during
  // Outputs, instead of just improvements
  displayAll =
    method_store.get<bool>("mesh_adaptive_search.display_all_evaluations");

  // Maximum number of iterations.
  //maxIterations = method_store.get<size_t>("max_iterations");

  // VNS = Variable Neighbor Search, it is used to escape local minima
  // if VNS >0.0, the NOMAD Parameter must be set with a Real number.
  vns =
    method_store.get<Real>("mesh_adaptive_search.variable_neighborhood_search");

  // Number of dimensions up to which should be perturbed (according
  // to adjacency matrices) to determine categorical neighbors.
  numHops = method_store.get<int>("mesh_adaptive_search.neighbor_order");

  // Set the History File, which will contain all the evaluations history
  historyFile =
    method_store.get<String>("mesh_adaptive_search.history_file");

  // ----------------------------------------------------------
  // ------- These queries require the Variables IRStore ------
  // ----------------------------------------------------------
  // Identify which integer set variables are categorical.
  discreteSetIntCat =
    vars_store_ptr->get<BitArray>("discrete_design_set_int.categorical");

  // Identify which real set variables are categorical.
  discreteSetRealCat =
    vars_store_ptr->get<BitArray>("discrete_design_set_real.categorical");

  // Adjacency matrices for integer categorical variables.
  discreteSetIntAdj =
    vars_store_ptr->get<RealMatrixArray>("discrete_design_set_int.adjacency_matrix");

  // Adjacency matrices for real categorical variables.
  discreteSetRealAdj =
    vars_store_ptr->get<RealMatrixArray>("discrete_design_set_real.adjacency_matrix");

  // Adjacency matrices for string variables.
  discreteSetStrAdj =
    vars_store_ptr->get<RealMatrixArray>("discrete_design_set_str.adjacency_matrix");

  // Definition for how to use surrogate model.
  useSurrogate = method_store.get<String>("mesh_adaptive_search.use_surrogate");
}

NomadOptimizer::NomadOptimizer(std::shared_ptr<Model> model):
  Optimizer(MESH_ADAPTIVE_SEARCH, model, std::shared_ptr<TraitsBase>(new NomadTraits()))
{
}

// Driver, this class runs the Mads algorithm.  This is the stuff that
// normally went into the main of the sample programs

void NomadOptimizer::core_run()
{
  // NOMAD output goes to std::cout's buffer through a separate ostream so it
  // has its own format flags.  NOMAD::Double::display() sets std::ios::fixed
  // without clearing std::ios::scientific; if the shared stream is left in
  // scientific mode by Dakota, fixed|scientific selects hexfloat output.
  std::ostream nomad_os(std::cout.rdbuf());

  try {
    run_mads(nomad_os);
  }
  catch (const NOMAD::Exception& e) {
    nomad_os.flush();
    Cerr << "\nError: NOMAD (mesh_adaptive_search) threw an exception:\n  "
	 << e.what() << std::endl;
    abort_handler(METHOD_ERROR);
  }
}

void NomadOptimizer::run_mads(std::ostream& nomad_os)
{
  // Validate step size controls (0.0 means unspecified -> NOMAD default)
  if (initPollSize < 0.0 || minPollSize < 0.0) {
    Cerr << "\nError: mesh_adaptive_search initial_delta and "
	 << "variable_tolerance must be positive." << std::endl;
    abort_handler(METHOD_ERROR);
  }
  if (initPollSize > 0.0 && minPollSize > 0.0 && minPollSize > initPollSize) {
    Cerr << "\nError: mesh_adaptive_search variable_tolerance ("
	 << minPollSize << ") must not exceed initial_delta (" << initPollSize
	 << ")." << std::endl;
    abort_handler(METHOD_ERROR);
  }

  // Set up Output (NOMAD::Display)
  NOMAD::Display out (nomad_os);
  out.precision (NOMAD::DISPLAY_PRECISION_STD);

  // This is only used when using NOMAD with MPI
  NOMAD::begin ( 0 , NULL );

  // Create parameters
  NOMAD::Parameters p (out);

  // Verify that user has requested surrogate model construction
  // when use_surrogate is defined.
  if (!ModelUtils::is_datafit_surrogate_model(*iteratedModel) &&
    ((useSurrogate.compare("inform_search") == 0) || (useSurrogate.compare("optimize") == 0))) {
  Cerr << "Error: Specified use_surrogate without requesting surrogate model "
    << "construction." << std::endl;
    abort_handler(-1);
  }

  // Overwriting dummy default needed for error catching
  if (useSurrogate.compare("none") == 0){
    useSurrogate = "optimize";
  }

  // If model is a surrogate, build it. Subsequently, tell NOMAD to make
  // use of it if use_surrogate is set to inform_search
  if (ModelUtils::is_datafit_surrogate_model(*iteratedModel)) {
    iteratedModel->build_approximation();

    if (useSurrogate.compare("inform_search") == 0){
    p.set_HAS_SGTE(true);
    }
  }

  // Map dakota output levels to NOMAD's four different levels
  // of display. Default is set to normal NOMAD output level
  // (see NORMAL_DISPLAY setting in NOMAD manual)
  switch (outputLevel)
  {
      case SILENT_OUTPUT: p.set_DISPLAY_DEGREE ( 0 ); break;
      case QUIET_OUTPUT: p.set_DISPLAY_DEGREE ( 1 ); break;
      case NORMAL_OUTPUT: p.set_DISPLAY_DEGREE ( 2  ); break;
      case DEBUG_OUTPUT: p.set_DISPLAY_DEGREE ( 3  ); break;
      case VERBOSE_OUTPUT: p.set_DISPLAY_DEGREE ( 3  ); break;
      default: p.set_DISPLAY_DEGREE ( 1  );
  }

  // Load Input Parameters
  numTotalVars = numContinuousVars + numDiscreteIntVars
               + numDiscreteRealVars + numDiscreteStringVars;
  p.set_DIMENSION(this->numTotalVars);
  this->load_parameters(*iteratedModel, p);

  // Set up response types
  vector<NOMAD::bb_output_type>
    bb_responses(1+numNomadNonlinearIneqConstraints+numNonlinearEqConstraints);
  bb_responses[0] = NOMAD::OBJ;
  for(int i=0; i<this->numNomadNonlinearIneqConstraints;i++)
    bb_responses[i+1] = NOMAD::PB;
  for(int i=0; i<this->numNonlinearEqConstraints;i++)
    bb_responses[i+1+this->numNomadNonlinearIneqConstraints] = NOMAD::EB;

  // Set output and inputs.
  p.set_BB_OUTPUT_TYPE (bb_responses);
  p.set_X0 (this->initialPoint);
  p.set_LOWER_BOUND(this->lowerBound);
  p.set_UPPER_BOUND(this->upperBound);

  // Set Max # of BB Evaluations
  p.set_MAX_BB_EVAL(maxFunctionEvals);//(maxBlackBoxEvals);

  // DISPLAY_STATS -- Standard Output
  // STATS_FILE -- File Output
  // These two format the information displayed using keywords to indicate
  // how the information is displayed in their respective output media.
  // Keywords:
  // BBE		BB Evaluation
  // BBO		BB Output
  // EVAL		Evaluations
  // MESH_INDEX	Mesh Index
  // MESH_SIZE	Mesh Size Parameter
  // OBJ		Objective Function Value
  // POLL_SIZE	Poll Size pParameter
  // SGTE		# of Surrogate Evals
  // SIM_BBE		Simulated BB evaluations (when using cache)
  // SOL		Solution, format is iSOLj, i and j are optional strings
  // STAT_AVG	AVG statistic, defined in BB_OUTPUT_TYPE
  // STAT_SUM	SUM statistic, defined in BB_OUTPUT_TYPE
  // TIME		Wall clock time
  // VARi 		Value of Variable i (0-based)

  p.set_DISPLAY_STATS(outputFormat);
  p.set_DISPLAY_ALL_EVAL(displayAll);

  // Set method control parameters.
  // initial_delta and variable_tolerance are step lengths, which correspond
  // to NOMAD's poll size (Delta), not its mesh size (delta).  When not
  // specified, leave NOMAD's defaults in place (initial poll size of 10% of
  // each variable's range when bounded; no minimum poll size).
  // Note: function_precision is intentionally NOT mapped to NOMAD's EPSILON;
  // EPSILON is the global tolerance NOMAD uses for all floating point
  // comparisons, not an estimate of function noise.
  if (initPollSize > 0.0)
    p.set_INITIAL_POLL_SIZE(NOMAD::Double(initPollSize));
  if (minPollSize > 0.0)
    p.set_MIN_POLL_SIZE(NOMAD::Double(minPollSize));
  p.set_MAX_ITERATIONS(maxIterations);
  p.set_SEED(randomSeed);

  // VNS = Variable Neighbor Search, it is used to escape local minima
  // if VNS >0.0, the NOMAD Parameter must be set with a Real number.
  if(vns>0.0) {
    if (vns > 1.0) {
      Cerr << "\nWarning: variable_neighborhood_search outside acceptable "
	   << "range of (0,1].\nUsing default value of 0.75.\n\n";
      vns = 0.75;
    }
    p.set_VNS_SEARCH(vns);
  }

  // Set the History File, which will contain all the evaluations history
  p.set_HISTORY_FILE( historyFile );

  // Allow as many simultaneous evaluations as NOMAD wishes and let Dakota schedule
  if (iteratedModel->asynch_flag())
    p.set_BB_MAX_BLOCK_SIZE(INT_MAX);

  // Check the parameters -- Required by NOMAD for execution
  p.check();

  // Create Evaluator object and communicate constraint mapping and surrogate usage.
  NomadOptimizer::Evaluator ev (p, *iteratedModel);

//PDH: May be able to get rid of setting the constraint map once we
//have something in place that everyone can access.

  ev.set_constraint_map(numNomadNonlinearIneqConstraints, numNonlinearEqConstraints, constraintMapIndices, constraintMapMultipliers, constraintMapOffsets);
  ev.set_surrogate_usage(useSurrogate);

  // Construct Extended Poll object to form categorical neighbors.
  NomadOptimizer::Extended_Poll ep (p,categoricalAdjacency,numHops);

  // Create Algorithm ( NOMAD::Mads mads ( params, &evaluator ) )
  NOMAD::Mads mads (p,&ev,&ep,NULL,NULL);
  // Use Dakota's recast model for multi-objective for now.  Enable
  // NOMAD's native support for multi-objective later.
  NOMAD::Mads::set_flag_check_bimads(false);

  // Run!
  mads.run();

  // Retrieve best iterate and convert from NOMAD to DAKOTA
  // vector.

  const NOMAD::Eval_Point * bestX;
  bestX = mads.get_best_feasible();
  if (!bestX) {
    Cout << "WARNING: No feasible solution was found. "
	 << "Best point shown is best infeasible point.\n" << std::endl;
    bestX = mads.get_best_infeasible();
  }

//PDH: Set final solution.
//     Includes mappings of discrete variables.
//     Similar to APPSPACK but need to look into NOMAD's Point more.
//     Think the code from here to the end of the method
//     can be greatly simplified with data adapters built
//     on top of data tranfers.
//     Would like to just do something like
//     setBestVariables(...)
//     setBestResponses(...)

  RealVector contVars(numContinuousVars);
  IntVector  discIntVars(numDiscreteIntVars);
  RealVector discRealVars(numDiscreteRealVars);

  const BitArray& int_set_bits = ModelUtils::discrete_int_sets(*iteratedModel);
  const IntSetArray& set_int_vars = ModelUtils::discrete_set_int_values(*iteratedModel);
  const RealSetArray& set_real_vars = ModelUtils::discrete_set_real_values(*iteratedModel);
  const StringSetArray& set_string_vars = ModelUtils::discrete_set_string_values(*iteratedModel);

  size_t j, dsi_cntr;

  for(j=0; j<numContinuousVars; j++)
    contVars[j] = (*bestX)[j].value();
  bestVariablesArray.front()->continuous_variables(contVars);

  for(j=0, dsi_cntr=0; j<numDiscreteIntVars; j++)
  {
    // This active discrete int var is a set type
    // Map from index back to value.
    if (int_set_bits[j]) {
      discIntVars[j] =
	set_index_to_value((*bestX)[j+numContinuousVars].value(), set_int_vars[dsi_cntr]);
      ++dsi_cntr;
    }
    // This active discrete int var is a range type
    else
      discIntVars[j] = (*bestX)[j+numContinuousVars].value();
  }

  // For real sets and strings, map from index back to value.
  bestVariablesArray.front()->discrete_int_variables(discIntVars);
  for (j=0; j<numDiscreteRealVars; j++)
    discRealVars[j] =
      set_index_to_value((*bestX)[j+numContinuousVars+numDiscreteIntVars].value(), set_real_vars[j]);
  bestVariablesArray.front()->discrete_real_variables(discRealVars);

  for (j=0; j<numDiscreteStringVars; j++)
    bestVariablesArray.front()->discrete_string_variable(set_index_to_value((*bestX)[j+numContinuousVars+numDiscreteIntVars+numDiscreteRealVars].value(), set_string_vars[j]), j);

//PDH: Similar to APPSPACK but need to look into NOMAD's Point more.
//     Has to respect Dakota's ordering of inequality and equality constraints.
//     Has to map format of constraints.
//     Then populate bestResponseArray.

  // Retrieve the best responses and convert from NOMAD to
  // DAKOTA vector.h
  RealVector best_fns(bestResponseArray.front().num_functions());
  const NOMAD::Point & bestFs = bestX->get_bb_outputs();
  if (!localObjectiveRecast) {
    // else local_objective_recast_retrieve() is used in Optimizer::post_run()
    if(iteratedModel) {
      const BoolDeque& max_sense = iteratedModel->primary_response_fn_sense();
      // Map objective appropriately based on minimizing or maximizing.
      best_fns[0] = (!max_sense.empty() && max_sense[0]) ?
        -bestFs[0].value() : bestFs[0].value();
    } else {
      best_fns[0] = bestFs[0].value();
    }
  }

  // Map linear and nonlinear constraints according to constraint map.
  if (numNonlinearIneqConstraints > 0) {
    for (int i=0; i<numNomadNonlinearIneqConstraints; i++) {
	best_fns[constraintMapIndices[i]+numUserPrimaryFns] =
	  (bestFs[i+1].value() - constraintMapOffsets[i]) /
	  constraintMapMultipliers[i];
    }
  }
  if (numNonlinearEqConstraints > 0) {
    for (int i=0; i<numNonlinearEqConstraints; i++)
	best_fns[constraintMapIndices[i+numNomadNonlinearIneqConstraints] +
		 numUserPrimaryFns] =
	  (bestFs[i+numNomadNonlinearIneqConstraints+1].value() -
	   constraintMapOffsets[i+numNomadNonlinearIneqConstraints]) /
	  constraintMapMultipliers[i+numNomadNonlinearIneqConstraints];
  }
  bestResponseArray.front().function_values(best_fns);

  // Stop NOMAD output.  Required.
  NOMAD::Slave::stop_slaves ( out );
  NOMAD::end();
}

// Sub Class: EvaluatorCreator, this class creates an Evaluator
// using a Dakota Model

// Sub Class: Evaluator, this class bridges NOMAD-style inputs with
// DAKOTA style communication w/Black Box program.

NomadOptimizer::Evaluator::Evaluator(const NOMAD::Parameters &p, Model& model)
                         : NOMAD::Evaluator (p),_model(model)
{
  // Here we should take the parameters and get the problem information
  // Like # of variables and types, # and types of constrs
  /*
    p.get_bb_nb_outputs(); // Get # of BB Outputs
    p.get_bb_input_type(); // Returns a vector<NOMAD::bb_input_type>
    p.get_bb_output_type(); // same, but with output_type
    p.get_index_obj(); // get indices of obj fn, it's a list
  */
  // We can also access the parameters through _p
  vector<NOMAD::bb_input_type> input_types;
  input_types = _p.get_bb_input_type();

  n_cont = 0;
  n_disc_int = 0;
  n_disc_real = 0;

  for(int i=0;i<input_types.size();i++)
  {
    if(input_types[i]==NOMAD::CONTINUOUS)
    {
      n_cont++;
    }
    else
    {
      n_disc_int++;
    }
  }
}

NomadOptimizer::Evaluator::~Evaluator(void){};

bool NomadOptimizer::Evaluator::eval_x ( std::list<NOMAD::Eval_Point *>& x,
					 const NOMAD::Double& h_max,
					 std::list<bool>& count_eval ) const
{
  for (auto xi : x) {
    set_variables(*xi);
    bool allow_asynch = true;
    eval_model(allow_asynch, *xi); // calls evaluate() or evaluate_nowait()
    // collect and store if blocking
    if (!_model.asynch_flag())
      get_responses(_model.current_response().function_values(), *xi);
  }

  // block, collect, and store asynch responses
  if (_model.asynch_flag()) {
    const IntResponseMap& resp_map = _model.synchronize();
    if (x.size() != resp_map.size() || x.size() != count_eval.size()) {
      Cerr << "\nError: Incompatible container sizes in NOMAD batch eval_x()\n";
      abort_handler(METHOD_ERROR);
    }
    IntRespMCIter evalid_resp = resp_map.begin();
    auto xi = x.begin();
    auto cnt_eval = count_eval.begin();
    for ( ; xi != x.end(); ++evalid_resp, ++xi, ++cnt_eval) {
      get_responses(evalid_resp->second.function_values(), **xi);
      *cnt_eval = true;
    }
  }

  return true;
}


bool NomadOptimizer::Evaluator::eval_x ( NOMAD::Eval_Point &x,
					 const NOMAD::Double &h_max,
					 bool &count_eval) const
{
  set_variables(x);
  // Compute the Response using Dakota Interface
  // if single point eval is called, always want to block
  bool allow_asynch = false;
  eval_model(allow_asynch, x);
  get_responses(_model.current_response().function_values(), x);
  count_eval = true;

  return true;
}


void NomadOptimizer::Evaluator::set_variables(const NOMAD::Eval_Point &x) const
{
  //PDH: Set current iterate values for evaluation.
  //     Similar to APPSPACK but need to look into NOMAD Point more.
  //     Think this code can be greatly simplified with data adapters
  //     built on top of data transfers.  Would like to just do
  //     something like
  //     setEvalVariables(...)

  int n_cont_vars = ModelUtils::cv(_model);
  int n_disc_int_vars = ModelUtils::div(_model);
  int n_disc_real_vars = ModelUtils::drv(_model);
  int n_disc_string_vars = ModelUtils::dsv(_model);

  // Prepare Vectors for Dakota model.
  RealVector contVars(n_cont_vars);
  IntVector  discIntVars(n_disc_int_vars);
  RealVector discRealVars(n_disc_real_vars);

  const BitArray& int_set_bits = ModelUtils::discrete_int_sets(_model);
  const IntSetArray&  set_int_vars = ModelUtils::discrete_set_int_values(_model);
  const RealSetArray& set_real_vars = ModelUtils::discrete_set_real_values(_model);
  const StringSetArray& set_string_vars = ModelUtils::discrete_set_string_values(_model);

  size_t i, dsi_cntr;

  // Parameters contain Problem Information (variable: _p)

  // Here we are going to fetch the input information in x in a format that can be read by DAKOTA
  // Transform values in x into something DAKOTA can read...

  // In the NOMAD parameters model:
  // 1. Continuous Variables = NOMAD::CONTINUOUS
  // 2. Discrete Integer Variables = NOMAD::INTEGER and NOMAD::BINARY
  // 3. Discrete Real Variables = NOMAD::CATEGORICAL (??)

  // x.get_n() = # of BB Inputs
  // x.get_m() = # of BB Outputs
  for(i=0; i<n_cont_vars; i++)
  {
    ModelUtils::continuous_variable(_model, x[i].value(), i);
  }

  for(i=0, dsi_cntr=0; i<n_disc_int_vars; i++)
  {
    // This active discrete int var is a set type
    // Map from index to value.
    if (int_set_bits[i]) {
      int dakota_value = set_index_to_value(x[i+n_cont_vars].value(),
					    set_int_vars[dsi_cntr]);
      ModelUtils::discrete_int_variable(_model, dakota_value, i);
      ++dsi_cntr;
    }
    // This active discrete int var is a range type
    else  {
      ModelUtils::discrete_int_variable(_model, x[i+n_cont_vars].value(), i);
    }
  }

  // For real set and strings, map from index to value.
  for (i=0; i<n_disc_real_vars; i++) {
    Real dakota_value = set_index_to_value(x[i+n_cont_vars+n_disc_int_vars].value(), set_real_vars[i]);
    ModelUtils::discrete_real_variable(_model, dakota_value, i);
  }

  for (i=0; i<n_disc_string_vars; i++) {
    ModelUtils::discrete_string_variable(_model, set_index_to_value(x[i+n_cont_vars+n_disc_int_vars+n_disc_real_vars].value(), set_string_vars[i]), i);
  }

}


void NomadOptimizer::Evaluator::eval_model(bool allow_asynch, const NOMAD::Eval_Point& x) const
{
  // Compute the Response using Dakota Interface
  if (ModelUtils::is_datafit_surrogate_model(_model) &&
      (x.get_eval_type() != NOMAD::SGTE) &&
      (useSgte.compare("inform_search") == 0)) {
    short orig_resp_mode = _model.surrogate_response_mode();
    _model.surrogate_response_mode(BYPASS_SURROGATE);
    // hierarchical surrogates can be asynchronous
    if (allow_asynch && _model.asynch_flag())
      _model.evaluate_nowait();
    else
      _model.evaluate();
    _model.surrogate_response_mode(orig_resp_mode);
  }
  else {
    if (allow_asynch && _model.asynch_flag())
      _model.evaluate_nowait();
    else
      _model.evaluate();
  }
}


void NomadOptimizer::Evaluator::get_responses(const RealVector& ftn_vals,
					      NOMAD::Eval_Point &x) const
{
  //PDH: NOMAD response values set one at a time.
  //     Has to respect ordering of inequality and equality constraints.
  //     Has to map format of constraints.

  // Map objective according to minimizing or maximizing.
  const BoolDeque& sense = _model.primary_response_fn_sense();
  bool max_flag = (!sense.empty() && sense[0]);
  Real obj_fcn = (max_flag) ? -ftn_vals[0] : ftn_vals[0];
  x.set_bb_output  ( 0 , NOMAD::Double(obj_fcn) );

  // Map constraints according to constraint map.
  int numTotalConstr = numNomadNonlinearIneqConstr+numNomadNonlinearEqConstr;
  for(int i=1;i<=numTotalConstr;i++)
  {
    Real constr_value = constrMapOffsets[i-1] +
      constrMapMultipliers[i-1]*ftn_vals[constrMapIndices[i-1]+1];
    x.set_bb_output  ( i , NOMAD::Double(constr_value)  );
  }

}


// Called by NOMAD to provide a list of categorical neighbors.
void NomadOptimizer::Extended_Poll::
construct_extended_points(const NOMAD::Eval_Point &nomad_point)
{
  NOMAD::Point current_point = nomad_point;
  NOMAD::Signature *nomad_signature = nomad_point.get_signature();

  // Call this recursive function for multi-dimensional neighbors.
  construct_multihop_neighbors(current_point, *nomad_signature,
			       adjacency_matrix.begin(), -1, nHops);
}

// Recursive helper function to determine multi-dimensional neighbors.
void NomadOptimizer::Extended_Poll::
construct_multihop_neighbors(NOMAD::Point &base_point,
NOMAD::Signature point_signature, RealMatrixArray::iterator
rma_iter, size_t last_cat_index, int num_hops)
{
  size_t i, j, k;

  RealMatrixArray::iterator pass_through_iter(rma_iter), tmp_iter;
  const std::vector<NOMAD::bb_input_type>& input_types = point_signature.get_input_types();

  // Iterate through point from last categorical variable.
  for (i=last_cat_index+1, tmp_iter=rma_iter; i<point_signature.get_n(); i++)
  {
    if (input_types[i] == NOMAD::CATEGORICAL)
    {
      NOMAD::Point neighbor = base_point;
      j = (size_t) base_point[i].value();
      pass_through_iter++;
      for (k=0; k<(*tmp_iter).numCols(); k++)
      {
	if ((*tmp_iter)[j][k]>0 && j!=k)
	{
	  neighbor[i] = k;
	  add_extended_poll_point(neighbor, point_signature);
	  if (num_hops > 1)
	  {
	    construct_multihop_neighbors(neighbor, point_signature, pass_through_iter, i, num_hops-1);
	  }
	}
      }
      tmp_iter++;
    }
  }
}

void NomadOptimizer::load_parameters(Model &model, NOMAD::Parameters &p)
{
//PDH: This initializes everything for NOMAD.
//     Similar to APPSPACK but need to look into NOMAD Point more.
//     Don't want any references to iteratedModel.
//     Need to handle discrete variable mapping.
//     Need to respect equality, inequality constraint ordering.
//     Need to handle constraint mapping.

  //     numTotalVars = numContinuousVars +
  //                    numDiscreteIntVars + numDiscreteRealVars;

  // Define Input Types and Bounds

  NOMAD::Point _initial_point (numTotalVars);
  NOMAD::Point _upper_bound (numTotalVars);
  NOMAD::Point _lower_bound (numTotalVars);

  const RealVector& initial_point_cont = ModelUtils::continuous_variables(model);
  const RealVector& lower_bound_cont = ModelUtils::continuous_lower_bounds(model);
  const RealVector& upper_bound_cont = ModelUtils::continuous_upper_bounds(model);

  const IntVector& initial_point_int = ModelUtils::discrete_int_variables(model);
  const IntVector& lower_bound_int = ModelUtils::discrete_int_lower_bounds(model);
  const IntVector& upper_bound_int = ModelUtils::discrete_int_upper_bounds(model);

  const RealVector& initial_point_real = ModelUtils::discrete_real_variables(model);
  const RealVector& lower_bound_real = ModelUtils::discrete_real_lower_bounds(model);
  const RealVector& upper_bound_real = ModelUtils::discrete_real_upper_bounds(model);

  const StringMultiArrayConstView initial_point_string =
    ModelUtils::discrete_string_variables(model);

  const BitArray& int_set_bits = ModelUtils::discrete_int_sets(*iteratedModel);
  const IntSetArray& initial_point_set_int =
    ModelUtils::discrete_set_int_values(*iteratedModel);
  const RealSetArray& initial_point_set_real =
    ModelUtils::discrete_set_real_values(*iteratedModel);
  const StringSetArray& initial_point_set_string =
    ModelUtils::discrete_set_string_values(*iteratedModel);

  RealMatrix tmp_categorical_adjacency;

  size_t i, j, k, index, dsi_cntr;

  for(i=0;i<numContinuousVars;i++)
  {
    _initial_point[i] = initial_point_cont[i];
    if (lower_bound_cont[i] > -bigRealBoundSize)
      _lower_bound[i] = lower_bound_cont[i];
    else {
      Cerr << "\nError: NomadOptimizer::load_parameters\n"
	   << "mesh_adaptive_search requires lower bounds "
	   << "for all continuous variables" << std::endl;
      abort_handler(-1);
    }
    if (upper_bound_cont[i] < bigRealBoundSize)
      _upper_bound[i] = upper_bound_cont[i];
    else {
      Cerr << "\nError: NomadOptimizer::load_parameters\n"
	   << "mesh_adaptive_search requires upper bounds "
	   << "for all continuous variables" << std::endl;
      abort_handler(-1);
    }
    p.set_BB_INPUT_TYPE(i,NOMAD::CONTINUOUS);
  }
  for(i=0, dsi_cntr=0; i<numDiscreteIntVars; i++)
  {
    if (int_set_bits[i]) {
      index = set_value_to_index(initial_point_int[i],
				 initial_point_set_int[dsi_cntr]);
      if (index == _NPOS) {
	Cerr << "\nError: failure in discrete integer set lookup within "
	     << "NomadOptimizer::load_parameters(Model &model)" << std::endl;
	abort_handler(-1);
      }
      else {
	_initial_point[i+numContinuousVars] = (int)index;
      }
      if (!discreteSetIntCat.empty() && discreteSetIntCat[dsi_cntr] == 1)
      {
	p.set_BB_INPUT_TYPE(i+numContinuousVars,NOMAD::CATEGORICAL);
	if (!discreteSetIntAdj.empty())
	  categoricalAdjacency.push_back(discreteSetIntAdj[dsi_cntr]);
	else
	{
	  tmp_categorical_adjacency.reshape(initial_point_set_int[dsi_cntr].size(),
					    initial_point_set_int[dsi_cntr].size());
	  for (j=0; j<initial_point_set_int[dsi_cntr].size(); j++)
	  {
	    for (k=0; k<initial_point_set_int[dsi_cntr].size(); k++)
	    {
	      if (k==j-1 || k==j || k==j+1)
		tmp_categorical_adjacency[j][k] = 1;
	      else
		tmp_categorical_adjacency[j][k] = 0;
	    }
	  }
	  categoricalAdjacency.push_back(tmp_categorical_adjacency);
	}
      }
      else
      {
	p.set_BB_INPUT_TYPE(i+numContinuousVars,NOMAD::INTEGER);
	_lower_bound[i+numContinuousVars] = 0;
	_upper_bound[i+numContinuousVars] =
	  initial_point_set_int[dsi_cntr].size() - 1;
      }
      ++dsi_cntr;
    }
    else
    {
      _initial_point[i+numContinuousVars] = initial_point_int[i];
      if (lower_bound_int[i] > -bigIntBoundSize)
	_lower_bound[i+numContinuousVars] = lower_bound_int[i];
      else
      {
	Cerr << "\nError: NomadOptimizer::load_parameters\n"
	     << "mesh_adaptive_search requires lower bounds "
	     << "for all discrete range variables" << std::endl;
	abort_handler(-1);
      }
      if (upper_bound_int[i] < bigIntBoundSize)
	_upper_bound[i+numContinuousVars] = upper_bound_int[i];
      else
      {
	Cerr << "\nError: NomadOptimizer::load_parameters\n"
	     << "mesh_adaptive_search requires upper bounds "
	     << "for all discrete range variables" << std::endl;
	abort_handler(-1);
      }
      p.set_BB_INPUT_TYPE(i+numContinuousVars,NOMAD::INTEGER);
    }
  }
  for (i=0; i<numDiscreteRealVars; i++) {
    index = set_value_to_index(initial_point_real[i],
			       initial_point_set_real[i]);
    if (index == _NPOS) {
      Cerr << "\nError: failure in discrete real set lookup within "
	   << "NomadOptimizer::load_parameters(Model &model)" << std::endl;
      abort_handler(-1);
    }
    else {
      _initial_point[i+numContinuousVars+numDiscreteIntVars] = (int)index;
    }
    if (!discreteSetRealCat.empty() && discreteSetRealCat[i] == 1)
    {
      p.set_BB_INPUT_TYPE(i+numContinuousVars+numDiscreteIntVars,
			  NOMAD::CATEGORICAL);
      if (!discreteSetRealAdj.empty())
	categoricalAdjacency.push_back(discreteSetRealAdj[i]);
      else
      {
	tmp_categorical_adjacency.reshape(initial_point_set_real[i].size(),
					  initial_point_set_real[i].size());
	for (j=0; j<initial_point_set_real[i].size(); j++)
	{
	  for (k=0; k<initial_point_set_real[i].size(); k++)
	  {
	    if (k==j-1 || k==j || k==j+1)
	      tmp_categorical_adjacency[j][k] = 1;
	    else
	      tmp_categorical_adjacency[j][k] = 0;
	  }
	}
	categoricalAdjacency.push_back(tmp_categorical_adjacency);
      }
    }
    else
    {
      p.set_BB_INPUT_TYPE(i+numContinuousVars+numDiscreteIntVars,
			  NOMAD::INTEGER);
      _lower_bound[i+numContinuousVars+numDiscreteIntVars] = 0;
      _upper_bound[i+numContinuousVars+numDiscreteIntVars] =
	initial_point_set_real[i].size() - 1;
    }
  }
  for (i=0; i<numDiscreteStringVars; i++) {
    index = set_value_to_index(initial_point_string[i],
			       initial_point_set_string[i]);
    if (index == _NPOS) {
      Cerr << "\nError: failure in discrete string set lookup within "
	   << "NomadOptimizer::load_parameters(Model &model)" << std::endl;
      abort_handler(-1);
    }
    else {
      _initial_point[i+numContinuousVars+numDiscreteIntVars+numDiscreteRealVars] =
	(int)index;
    }
    p.set_BB_INPUT_TYPE(i+numContinuousVars+numDiscreteIntVars+
			numDiscreteRealVars,NOMAD::CATEGORICAL);
    if (!discreteSetStrAdj.empty())
      categoricalAdjacency.push_back(discreteSetStrAdj[i]);
    else
    {
      tmp_categorical_adjacency.reshape(initial_point_set_string[i].size(),
					initial_point_set_string[i].size());
      for (j=0; j<initial_point_set_string[i].size(); j++)
      {
	for (k=0; k<initial_point_set_string[i].size(); k++)
	{
	  if (k==j-1 || k==j || k==j+1)
	    tmp_categorical_adjacency[j][k] = 1;
	  else
	    tmp_categorical_adjacency[j][k] = 0;
	}
      }
      categoricalAdjacency.push_back(tmp_categorical_adjacency);
    }
  }

  initialPoint = _initial_point;
  lowerBound = _lower_bound;
  upperBound = _upper_bound;

  // Define Output Types
  // responses.
  //		objective_functions
  //		nonlinear_inequality_constraints
  //		nonlinear_equality_constraints

  const RealVector& nln_eq_targets
    = ModelUtils::nonlinear_eq_constraint_targets(*iteratedModel);

  numNomadNonlinearIneqConstraints = numNonlinearIneqConstraintsFound;

  configure_equality_constraints(CONSTRAINT_TYPE::NONLINEAR, numNonlinearIneqConstraints);
}

NomadOptimizer::~NomadOptimizer() {};

}
