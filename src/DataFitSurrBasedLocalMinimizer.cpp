/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#include "dakota_system_defs.hpp"
#include "dakota_data_io.hpp"
#include "DataFitSurrBasedLocalMinimizer.hpp"
#include "ProblemDescDB.hpp"
#include "ParallelLibrary.hpp"
#include "ParamResponsePair.hpp"
#include "PRPMultiIndex.hpp"
#include "DakotaGraphics.hpp"
#include "RecastModel.hpp"
#include "DiscrepancyCorrection.hpp"
#include "IRStore.hpp"
#include "SharedApproxData.hpp"

//#define DEBUG


namespace Dakota {

extern PRPCache data_pairs; // global container


DataFitSurrBasedLocalMinimizer::
DataFitSurrBasedLocalMinimizer(ProblemDescDB& problem_db, ParallelLibrary& parallel_lib, std::shared_ptr<Model> model):
  SurrBasedLocalMinimizer(problem_db, parallel_lib, model,
    std::shared_ptr<TraitsBase>(new DataFitSurrBasedLocalTraits())),
  multiLayerBypassFlag(false),
  useDerivsFlag(probDescDB.get<bool>("model.surrogate.derivative_usage"))
{
  // If (and only if) the user has requested a surrogate bypass, test sub-models
  // to verify that there there is an additional approx layer to bypass.  The
  // surrogate bypass allows for rigorous evaluation of responseCenterTruth
  // and responseStarTruth (which would otherwise involve an approximation).
  if ( probDescDB.get<bool>("method.sbl.truth_surrogate_bypass") == true ) {
    Model& truth_model = *model->truth_model();
    if (ModelUtils::is_surrogate_model(truth_model))
      multiLayerBypassFlag = true;
    ModelList& ml = truth_model.subordinate_models();
    for (auto& m : ml)
	if (ModelUtils::is_surrogate_model(*m))
	multiLayerBypassFlag = true;
  }

  // Initialize method/interface dependent settings
  initialize_trust_region_data(probDescDB.get<const String>("model.surrogate.type"),
			       model->correction_order());
}


DataFitSurrBasedLocalMinimizer::
DataFitSurrBasedLocalMinimizer(const IRStore& method_store,
                               std::shared_ptr<Model> model,
                               std::shared_ptr<StudyServices> services,
                               std::shared_ptr<Iterator> method):
  SurrBasedLocalMinimizer(std::move(services), method_store, model,
    std::shared_ptr<TraitsBase>(new DataFitSurrBasedLocalTraits())),
  multiLayerBypassFlag(false), useDerivsFlag(false)
{
  // derivative usage is a surrogate model specification; recover it from the
  // build data order of the global approximation constructed by the model
  const String& approx_type = model->surrogate_type();
  if (strbegins(approx_type, "global_"))
    useDerivsFlag = (model->shared_approximation().build_data_order() & 2);

  // See DB constructor for discussion of the surrogate bypass
  if ( method_store.get<bool>("sbl.truth_surrogate_bypass") == true ) {
    Model& truth_model = *model->truth_model();
    if (ModelUtils::is_surrogate_model(truth_model))
      multiLayerBypassFlag = true;
    ModelList& ml = truth_model.subordinate_models();
    for (auto& m : ml)
	if (ModelUtils::is_surrogate_model(*m))
	multiLayerBypassFlag = true;
  }

  // Initialize method/interface dependent settings
  initialize_trust_region_data(approx_type, model->correction_order(),
                               &method_store, std::move(method));
}


DataFitSurrBasedLocalMinimizer::
DataFitSurrBasedLocalMinimizer(std::shared_ptr<Model> model, short merit_fn, short accept_logic,
			       short constr_relax, Real tr_factor,
			       size_t max_iter, size_t max_eval, Real conv_tol,
			       unsigned short soft_conv_limit, bool use_derivs):
  SurrBasedLocalMinimizer(model, merit_fn, accept_logic, constr_relax,
    RealVector(1), max_iter, max_eval, conv_tol, soft_conv_limit,
    std::shared_ptr<TraitsBase>(new DataFitSurrBasedLocalTraits())),
  multiLayerBypassFlag(false), useDerivsFlag(use_derivs)
{
  methodName = DATA_FIT_SURROGATE_BASED_LOCAL;
  origTrustRegionFactor[0] = tr_factor; // only sized to 1 above
  initialize_trust_region_data(model->surrogate_type(), model->correction_order());
}


void DataFitSurrBasedLocalMinimizer::
initialize_trust_region_data(const String& approx_type, short corr_order,
			     const IRStore* method_store,
                             std::shared_ptr<Iterator> method)
{
  // check iteratedModel for model form hierarchy and/or discretization levels
  if (iteratedModel->surrogate_type() == "ensemble") {
    Cerr << "Error: DataFitSurrBasedLocalMinimizer requires a local, multipoint"
	 << ", or global surrogate model specification." << std::endl;
    abort_handler(METHOD_ERROR);
  }

  // approximation types:
  globalApproxFlag = (strbegins(approx_type, "global_"));
  localApproxFlag  = (strbegins(approx_type, "local_"));
  twoPtApproxFlag  = multiPtApproxFlag = false;
  if (strbegins(approx_type, "multipoint_")) {
    if (strends(approx_type, "_tana")) twoPtApproxFlag = true;
    else                             multiPtApproxFlag = true;
  }

  Model& truth_model  = *iteratedModel->truth_model();
  Model& approx_model = *iteratedModel->surrogate_model();

  // derivative orders:
  approxSetRequest = truthSetRequest = 1;
  if (corr_order >= 1 || ( globalApproxFlag && useDerivsFlag ) ||
      localApproxFlag || twoPtApproxFlag || multiPtApproxFlag ||
      meritFnType == LAGRANGIAN_MERIT ||
      approxSubProbObj == LAGRANGIAN_OBJECTIVE ) {
    truthSetRequest |= 2;
    if (truth_model.gradient_type() == "none" ) {
      Cerr << "\nError: a gradient calculation method must be specified for "
	   << "the truth model.\n" << std::endl;
      abort_handler(METHOD_ERROR);
    }
  }
  if (corr_order == 2 ||
      ( localApproxFlag && truth_model.hessian_type() != "none" ) ) {
    truthSetRequest |= 4;
    if (truth_model.hessian_type() == "none" ) {
      Cerr << "\nError: a Hessian calculation method must be specified for the "
	   << "truth model.\n" << std::endl;
      abort_handler(METHOD_ERROR);
    }
  }
  if (corr_order >= 1 || approxSubProbCon == LINEARIZED_CONSTRAINTS) {
    approxSetRequest |= 2;
    if (approx_model.gradient_type() == "none" ) {
      Cerr << "\nError: a gradient calculation method must be specified for "
	   << "the surrogate model.\n" << std::endl;
      abort_handler(METHOD_ERROR);
    }
  }
  if (corr_order == 2) {
    approxSetRequest |= 4;
    if (approx_model.hessian_type() == "none" ) {
      Cerr << "\nError: a Hessian calculation method must be specified for the "
	   << "surrogate model.\n" << std::endl;
      abort_handler(METHOD_ERROR);
    }
  }

  // Instantiate the Model and Minimizer for the approximate sub-problem
  initialize_sub_model();
  if (method_store) initialize_sub_minimizer(*method_store, std::move(method));
  else              initialize_sub_minimizer();
  // Initialize any Lagrange multiplier arrays
  initialize_multipliers();

  // size the trust region bounds to allow individual updates
  trustRegionData.initialize_bounds(numContinuousVars);
  // Initialize variable/response objects (approx/truth and center/star)
  trustRegionData.initialize_data(*iteratedModel->current_variables(),
				  approx_model.current_response(),
				  truth_model.current_response(), false);
  // responseCenterTruth is an IntResponsePair: init the eval_id
  trustRegionData.response_center_id(truth_model.evaluation_id(),
				     CORR_TRUTH_RESPONSE);
  // initialize ActiveSets
  trustRegionData.active_set_center(truthSetRequest,   TRUTH_RESPONSE, false);
  trustRegionData.active_set_center(approxSetRequest, APPROX_RESPONSE, false);
  trustRegionData.active_set_star(1,  TRUTH_RESPONSE, false);
  trustRegionData.active_set_star(1, APPROX_RESPONSE, false);

  minTrustRegionFactor =
    (approx_type == "global_kriging") ? 1.e-3 : minTrustRegionFactor;

  // Set the minimum trust region size.  For kriging, the minimum trust region
  // must be set to O(10^-2 10^-3).  Otherwise, the correlation matrix becomes
  // ill-conditioned and the maximum likelihood operations crash with floating
  // point errors.
  size_t num_factors = origTrustRegionFactor.length();
  Real    tr_factor  = (num_factors) ? origTrustRegionFactor[0] : 0.5;
  if (num_factors > 1) {
    Cerr << "\nWarning: ignoring trailing trust_region initial_size content "
	 << "for DataFitSurrBasedLocalMinimizer.\n" << std::endl;
    origTrustRegionFactor.sizeUninitialized(1);
  }
  else if (!num_factors)
    origTrustRegionFactor.sizeUninitialized(1);
  origTrustRegionFactor[0]
    = (tr_factor < minTrustRegionFactor) ? minTrustRegionFactor : tr_factor;
}


void DataFitSurrBasedLocalMinimizer::pre_run()
{
  SurrBasedLocalMinimizer::pre_run();

  // reset softConvCount, convergence-related status bits, filter
  trustRegionData.reset();
  // initialize TR center from current Model state (sets newCenterFlag)
  trustRegionData.vars_center(*iteratedModel->current_variables());
  // initialize TR factor
  trustRegionData.trust_region_factor(origTrustRegionFactor[0]);

  // Extract subIterator/subModel(s) from the SurrogateModel
  std::shared_ptr<Iterator> dace_iterator = iteratedModel->subordinate_iterator();

  // Update DACE settings for global approximations.  Check that dace_iterator
  // is defined (a dace_iterator specification is not required when the data
  // samples are read in from a file rather than obtained from sampling).
  //daceCenterEvalFlag = false;
  if (globalApproxFlag && dace_iterator) {
    // With correction approaches, the responses specification must provide
    // support for evaluating derivative info.  However, this data is usually
    // not needed for every DACE evaluation in the global surrogate build
    // (exception: "use_derivatives" spec for surrogate builds using derivative
    // data).  Therefore, SBLM overrides the normal DACE behavior of evaluating
    // the full data set at every point in the experimental design.
    short asv_val = (useDerivsFlag) ? 3 : 1;
    dace_iterator->active_set_request_values(asv_val);

    // Extract info on the sampling method type
    //unsigned short sampling_type = dace_iterator.sampling_scheme();
    //if (sampling_type == SUBMETHOD_BOX_BEHNKEN ||
    //    sampling_type == SUBMETHOD_CENTRAL_COMPOSITE)
    //  daceCenterEvalFlag = true;
  }
}


void DataFitSurrBasedLocalMinimizer::post_run(std::ostream& s)
{
  // restore original/global bounds
  //ModelUtils::continuous_variables(approxSubProbModel, initialPoint);
  //if (recastSubProb) ModelUtils::continuous_variables(iteratedModel, initialPoint);
  ModelUtils::continuous_lower_bounds(*approxSubProbModel, globalLowerBnds);
  ModelUtils::continuous_upper_bounds(*approxSubProbModel, globalUpperBnds);
  if (recastSubProb) { // propagate to DFSModel
    ModelUtils::continuous_lower_bounds(*iteratedModel, globalLowerBnds);
    ModelUtils::continuous_upper_bounds(*iteratedModel, globalUpperBnds);
  }
  if (trConstraintRelax > NO_RELAX) {
    ModelUtils::nonlinear_ineq_constraint_lower_bounds(*approxSubProbModel,
      origNonlinIneqLowerBnds);
    ModelUtils::nonlinear_ineq_constraint_upper_bounds(*approxSubProbModel,
      origNonlinIneqUpperBnds);
    ModelUtils::nonlinear_eq_constraint_targets(*approxSubProbModel, origNonlinEqTargets);
  }

  bestVariablesArray.front()->active_variables(*trustRegionData.vars_center());
  bestResponseArray.front().function_values(
    trustRegionData.response_center(CORR_TRUTH_RESPONSE).function_values());

  SurrBasedLocalMinimizer::post_run(s);
}


void DataFitSurrBasedLocalMinimizer::build()
{
  bool embed_correction;
  // ---------------------------------
  // Local / two-point approximations: rebuild if new center, else no-op
  // ---------------------------------
  if (localApproxFlag || twoPtApproxFlag) {
    if (trustRegionData.status(NEW_CENTER))
      embed_correction = build_centered();
    else { // rejected iterate: reuse previous approx within reduced TR bounds
      Cout << "\n>>>>> Reusing previous approximation.\n";
      return;
    }
  }
  // --------------------------
  // Multipoint approximations:
  // --------------------------
  // If point rejected (a gradient-enhanced data set is not forthcoming),
  // append as new truth data for updating multipoint approximations that
  // accumulate more than 2 pts (QMEA, MPEA).
  // > Not an anchor point --> use append_approx rather than update_approx
  // > logic in *Approximation::clear_current_data() must manage mixed data sets
  else if (multiPtApproxFlag) {
    if (trustRegionData.status(NEW_CENTER))
      embed_correction = build_centered();
    else // rejected iterate: append truth data and rebuild
      iteratedModel->append_approximation(trustRegionData.vars_star(),
	trustRegionData.response_star_pair(CORR_TRUTH_RESPONSE), true);
  }
  // ----------------------
  // Global approximations: always rebuild (new center or new TR bounds)
  // ----------------------
  // > if rejected iterate, rebuild with new DACE samples in reduced TR bounds
  else if (globalApproxFlag)
    embed_correction = build_global();

  // Update graphics for iteration 0 (initial guess).
  if (globalIterCount == 0)
    parallelLib.output_manager().add_tabular_data(*trustRegionData.vars_center(),
      iteratedModel->truth_model()->interface_id(),
      trustRegionData.response_center(CORR_TRUTH_RESPONSE));

  if (!trustRegionData.converged())
    compute_center_correction(embed_correction);
}


bool DataFitSurrBasedLocalMinimizer::build_global()
{
  // global with old or new center

  // Retrieve responseCenterTruth if possible, evaluate it if not
  find_center_truth();

  // Assess hard convergence prior to global surrogate construction
  if (trustRegionData.status(NEW_CENTER))
    hard_convergence_check(trustRegionData, globalLowerBnds, globalUpperBnds);

  bool embed_correction = false;

  // Perform the sampling and the surface fitting
  if (!trustRegionData.converged()) {

    // propagate build bounds to DFSModel
    ModelUtils::continuous_lower_bounds(*iteratedModel, trustRegionData.tr_lower_bounds());
    ModelUtils::continuous_upper_bounds(*iteratedModel, trustRegionData.tr_upper_bounds());

    // embed_correction is true if surrogate supports anchor constraints
    embed_correction = iteratedModel->build_approximation(
      trustRegionData.vars_center(),
      trustRegionData.response_center_pair(CORR_TRUTH_RESPONSE));
    // TO DO: problem with CCD/BB duplication!

    /*
    if ( !multiLayerBypassFlag && !daceCenterPtFlag )
      // Can augment the global approximation with new center point data
      iteratedModel.update_approximation(vars_center, resp_center_truth, true);
    */
  }

  return embed_correction;
}


bool DataFitSurrBasedLocalMinimizer::build_centered()
{
  // local/multipt/hierarchical with new center

  // propagate build bounds to DFSModel (e.g., for finite difference bounds)
  ModelUtils::continuous_lower_bounds(*iteratedModel, trustRegionData.tr_lower_bounds());
  ModelUtils::continuous_upper_bounds(*iteratedModel, trustRegionData.tr_upper_bounds());

  // Evaluate the truth model at the center of the trust region.
  // Local needs values/grads & may need Hessians depending on order of
  // series, multipoint needs values/grads, hierarchical needs values &
  // may need grads/Hessians depending on order of correction.
  iteratedModel->build_approximation();

  // Retrieve responseCenterTruth if possible, evaluate it if not
  find_center_truth();

  // Assess hard convergence following build/retrieve
  hard_convergence_check(trustRegionData, globalLowerBnds, globalUpperBnds);

  // embedded correction:
  return ( localApproxFlag || ( (twoPtApproxFlag || multiPtApproxFlag)
				&& !(approxSetRequest & 4)) );
}


void DataFitSurrBasedLocalMinimizer::
compute_center_correction(bool embed_correction)
{
  // **************************************
  // Evaluate/retrieve responseCenterApprox
  // **************************************
  find_center_approx();

  // ******************************************
  // Compute additive/multiplicative correction
  // ******************************************
  if (iteratedModel->correction_type() && !embed_correction) {
    // -->> local and up to 1st-order multipt do not need correction
    // -->> hierarchical needs compute_correction if new center
    // -->> global needs compute_correction if new center or new bounds
    DiscrepancyCorrection& delta = iteratedModel->discrepancy_correction();

    /* DFSBLM::trustRegionData does not store UNCORR_APPROX_RESPONSE!
    Response resp_center_approx(
      trustRegionData.response_center(UNCORR_APPROX_RESPONSE).copy());
    delta.compute(trustRegionData.vars_center(),
		  trustRegionData.response_center(CORR_TRUTH_RESPONSE),
		  resp_center_approx);
    delta.apply(trustRegionData.vars_center(), resp_center_approx);
    trustRegionData.response_center(resp_center_approx, CORR_APPROX_RESPONSE);
    */

    // correct response in place using shallow copy
    Response resp_center_approx(
      trustRegionData.response_center(CORR_APPROX_RESPONSE));
    delta.compute(*trustRegionData.vars_center(),
		  trustRegionData.response_center(CORR_TRUTH_RESPONSE),
		  resp_center_approx);
    delta.apply(trustRegionData.vars_center(), resp_center_approx);
  }
}


void DataFitSurrBasedLocalMinimizer::minimize()
{
  // If hard convergence not achieved in truth values, perform approximate
  // optimization followed by additional (soft) convergence checks.

  update_approx_sub_problem(trustRegionData);

  // *******************************************************
  // Run iterator on approximation (with correction applied)
  // *******************************************************
  iteratedModel->component_parallel_mode(SURROGATE_MODEL_MODE);
  SurrBasedLocalMinimizer::minimize();

  // ****************************************
  // Retrieve varsStar and responseStarApprox
  // ****************************************
  trustRegionData.vars_star(*approxSubProbMinimizer->variables_results());
  if (recastSubProb) { // Can't back out eval from recast data, can't assume
    // last iteratedModel eval was the final solution, and can't use a DB
    // search for data fits.  Therefore, reevaluate corrected approximation.
    Cout << "\n>>>>> Evaluating approximate optimum outside of subproblem "
	 << "recasting.\n";
    ModelUtils::active_variables(*iteratedModel, *trustRegionData.vars_star());
    // leave iteratedModel in AUTO_CORRECTED_SURROGATE mode
    iteratedModel->evaluate(trustRegionData.active_set_star(APPROX_RESPONSE));
    trustRegionData.response_star(iteratedModel->current_response(),
				  CORR_APPROX_RESPONSE);
  }
  else // Note: fn values only
    trustRegionData.response_star(approxSubProbMinimizer->response_results(),
				  CORR_APPROX_RESPONSE);
}


void DataFitSurrBasedLocalMinimizer::verify()
{
  // ****************************
  // Evaluate responseStarTruth
  // ****************************
  Cout << "\n>>>>> Evaluating approximate solution with actual model.\n";
  // since we're bypassing iteratedModel, iteratedModel.serve()
  // must be in the correct server mode.
  iteratedModel->component_parallel_mode(TRUTH_MODEL_MODE);
  Model& truth_model = *iteratedModel->truth_model();
  ModelUtils::active_variables(truth_model, *trustRegionData.vars_star());
  // In all cases (including gradient mode), we only need the truth fn
  // values to validate the predicted optimum.  For gradient mode, we will
  // compute the gradients below if the predicted optimum is accepted.
  if (multiLayerBypassFlag) {
    short mode = truth_model.surrogate_response_mode();
    truth_model.surrogate_response_mode(BYPASS_SURROGATE);
    truth_model.evaluate(trustRegionData.active_set_star(TRUTH_RESPONSE));
    truth_model.surrogate_response_mode(mode); // restore
  }
  else
    truth_model.evaluate(trustRegionData.active_set_star(TRUTH_RESPONSE));

  trustRegionData.response_star_pair(truth_model.evaluation_id(),
				     truth_model.current_response(),
				     CORR_TRUTH_RESPONSE);

  // compute the trust region ratio, update soft convergence counters, and
  // transfer data from star to center (if accepted step)
  compute_trust_region_ratio(trustRegionData, globalApproxFlag);

  // record the iteration results, even if no change in center iterate
  ModelUtils::active_variables(*iteratedModel, *trustRegionData.vars_center());
  OutputManager& output_mgr = parallelLib.output_manager();
  output_mgr.add_tabular_data(*trustRegionData.vars_center(),
    truth_model.interface_id(),
    trustRegionData.response_center(CORR_TRUTH_RESPONSE));

  // test if max SBLM iterations exceeded
  if (globalIterCount >= maxIterations)
    trustRegionData.set_status_bits(MAX_ITER_CONVERGED);
  // test if trustRegionFactor is less than its minimum value
  if (trustRegionData.trust_region_factor() < minTrustRegionFactor)
    trustRegionData.set_status_bits(MIN_TR_CONVERGED);
  // If the soft convergence criterion is satisfied for a user-specified
  // number of iterations (softConvLimit), then SBLM is deemed converged.
  // Note: this assessment is independent of step acceptance, and "soft
  // convergence" can occur even when a very small improving step is made.
  if (trustRegionData.soft_convergence_count() >= softConvLimit)
    trustRegionData.set_status_bits(SOFT_CONVERGED);
}


void DataFitSurrBasedLocalMinimizer::find_center_truth()
{
  // Single layer:
  // -->> local/multipt/hierarchical: retrieve center truth from build_approx.
  // -->> global CCD/BB: if no TR truncation, retrieve center truth from
  //      all_responses.  If truncated, perform new eval and add to fit.
  // -->> global with other DACE: perform new eval and add to fit.
  // Multiple layer: eval center truth with surrogate bypass.
  // -->> local/multipt/hierarchical: don't replace truth response w/i surrogate
  // -->> global CCD/BB: don't replace data in fit (apples/oranges).
  // -->> global with other DACE: don't add to fit (apples/oranges).

  bool found = false;
  if (globalApproxFlag) { // this fn precedes build_approximation()

    // resp fn vals for center truth updated from star truth in verify() -->
    // compute_trust_region_ratio()
    if (trustRegionData.status(NEW_CENTER))
      found = ( globalIterCount  > 0 &&
	        truthSetRequest == 1 ); // star->center sufficient
    else
      found = ( globalIterCount  > 0 );  // reuse previous center data

    /*
    // This test no longer valid since this fn precedes build_approximation():
    if (!multiLayerBypassFlag && daceCenterPtFlag) {
      // single layer untruncated CCD/BB DOE: retrieve from all_responses
      const Iterator& dace_iterator = iteratedModel.subordinate_iterator();
      const RealVectorArray& all_vars      = dace_iterator.all_variables();
      const IntResponseMap&  all_responses = dace_iterator.all_responses();
      size_t i, j, num_samples = all_vars.length();
      IntRespMCIter r_it = all_responses.begin();
      for (i=0; i<num_samples; ++i, ++r_it) { // center should be first one
        if (all_vars[i].continuous_variables() ==
            trustRegionData.c_vars_center()) {
	  const ShortArray& asv = r_it->active_set_request_vector();
	  bool incomplete = false;
	  for (j=0; j<numFunctions; j++)
	    if ( !(asv[j] & 1) || ( truth_grads           && !(asv[j] & 2) )
	                       || ( (truthSetRequest & 4) && !(asv[j] & 4) ) )
	      incomplete = true;
	  if (!incomplete) {
	    trustRegionData.response_center_pair(*r_it, CORR_TRUTH_RESPONSE);
	    found = true;
	  }
	  break; // out of for loop
        }
      }
    }
    */
  }
  else { // local/multipoint: this fn follows build_approximation()
    if (!multiLayerBypassFlag) { // single layer: retrieve from build_approx.
      Model& truth_model = *iteratedModel->truth_model();
      trustRegionData.response_center_pair(truth_model.evaluation_id(),
	truth_model.current_response(), CORR_TRUTH_RESPONSE);
      found = true;
    }
  }

  if (!found) {
    Cout << "\n>>>>> Evaluating actual model at trust region center.\n";
    // since we're bypassing iteratedModel, iteratedModel.serve()
    // must be in the correct server mode.
    iteratedModel->component_parallel_mode(TRUTH_MODEL_MODE);
    Model& truth_model = *iteratedModel->truth_model();
    ModelUtils::active_variables(truth_model, *trustRegionData.vars_center());
    if (multiLayerBypassFlag) {
      short mode = truth_model.surrogate_response_mode();
      truth_model.surrogate_response_mode(BYPASS_SURROGATE);
      truth_model.evaluate(trustRegionData.active_set_center(TRUTH_RESPONSE));
      truth_model.surrogate_response_mode(mode); // restore
    }
    else
      truth_model.evaluate(trustRegionData.active_set_center(TRUTH_RESPONSE));
    trustRegionData.response_center_pair(truth_model.evaluation_id(),
					 truth_model.current_response(),
					 CORR_TRUTH_RESPONSE);
  }
}


void DataFitSurrBasedLocalMinimizer::find_center_approx()
{
  // -->> local/multipoint needs new responseCenterApprox if a new center.
  //      Just copy responseCenterTruth for the local case or for up to
  //      1st-order multipoint case.
  // -->> hierarchical needs new responseCenterApprox if a new center
  //      since responseStarApprox has an old correction applied and,
  //      for gradient mode, lacks gradients.  In non-gradient mode, the
  //      low fidelity uncorrected function values will be returned by
  //      the duplicate detection.
  //  *** Alternate: provide a reverse apply_correction routine and reuse
  //      low fidelity fn values from responseStarApprox.
  //      In gradient mode, the low fidelity gradients require a new
  //      evaluation (and the low fidelity function values are currently
  //      re-evaluated in this case).
  //  *** May both be duplicate if a gradient-based opt was used on LFM.
  //      Query for the values & gradients separately (DOT/CONMIN) or
  //      revise the data_pairs DB search.
  // -->> global needs new responseCenterApprox every time since
  //      responseStarApprox is wrong for new center or new bounds.
  //      Arguments for hierarchical (old correction, no grads) also apply
  bool found = false;
  if (localApproxFlag) {
    trustRegionData.response_center(
      trustRegionData.response_center(CORR_TRUTH_RESPONSE),
      CORR_APPROX_RESPONSE);
    found = true;
  }
  else if ( (twoPtApproxFlag || multiPtApproxFlag) && !(approxSetRequest & 4) ){
    // Note: current multipoint approximation (TANA) exactly reproduces value
    // and gradient at current expansion point and value at previous expansion
    // point.  It will also normally reproduce the gradient at the previous
    // expansion point, unless numerical safeguarding of p exponents is used.
    trustRegionData.response_center(
      trustRegionData.response_center(CORR_TRUTH_RESPONSE),
      CORR_APPROX_RESPONSE);
    found = true;
  }
  //else if (hierarchApproxFlag && globalIterCount)
  //  found = find_approx_response(iteratedModel.current_variables(),
  //    trustRegionData.response_center(CORR_APPROX_RESPONSE));

  if (found)
    Cout << "\n>>>>> Previous approximate response retrieved at trust "
	 << "region center.\n"; // << responseCenterApprox;
  else { // responseCenterApprox not available
    Cout <<"\n>>>>> Evaluating approximation at trust region center.\n";
    iteratedModel->surrogate_response_mode(UNCORRECTED_SURROGATE);
    iteratedModel->evaluate(trustRegionData.active_set_center(APPROX_RESPONSE));
    trustRegionData.response_center(iteratedModel->current_response(),
				    CORR_APPROX_RESPONSE);
  }
}

} // namespace Dakota
