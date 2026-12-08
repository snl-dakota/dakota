/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#include "dakota_data_types.hpp"
#include "DakotaInterfaceEnums.hpp"
#include "dakota_data_util.hpp"
#include "interface_utils.hpp"   // BuildTraits<Interface>
#include "BuildContext.hpp"
#include "DakotaInterface.hpp"
#include "DakotaResponse.hpp"
#include "DakotaVariables.hpp"
#include "IRStore.hpp"
#include "ProblemDescDB.hpp"
#include "ParallelLibrary.hpp"


//#define DEBUG

namespace Dakota {

namespace {

template <class T>
T get_or_default(const IRStore& store, const String& key, T default_value)
{
  return store.contains(key) ? store.get<T>(key) : std::move(default_value);
}

} // namespace

// Initialization of static interface ID counters
size_t Interface::noSpecIdNum = 0;

// Legacy fallback cache (no-context path): maps DB-rep pointer to id -> Interface.
// Used when Interface::get_interface() is called without a registered BuildContext.
static std::unordered_map<const ProblemDescDB*,
  std::unordered_map<std::string, std::shared_ptr<Interface>>> legacyInterfaceCache;

std::shared_ptr<Interface>
Interface::get_interface(ProblemDescDB& problem_db, ParallelLibrary& parallel_lib)
{
  // BuildContext-based path: if a context is registered for this study, use it.
  // This is the new DI path; all SYSTEM_INTERFACE specs go through build_system_interface.
  BuildContext* ctx = BuildContext::find(problem_db);
  if (ctx) {
    return ctx->get<Interface>(problem_db.ir_active(IRBlockType::Interface));
  }

  // No context registered (e.g. code paths that bypass Environment::construct).
  // Keep today's behaviour exactly: per-DB legacy cache keyed by interface id.
  ProblemDescDB* const study_ptr = problem_db.get_rep().get();
  auto& cache = legacyInterfaceCache[study_ptr];
  std::string id(problem_db.interface_id());
  auto pos = cache.find(id);
  if (pos == cache.end()) {
    pos = cache.try_emplace(
            id, InterfaceUtils::get_interface(problem_db, parallel_lib)).first;
  }
  return pos->second;
}

const std::unordered_map<std::string, std::shared_ptr<Interface>>&
Interface::interface_cache(ProblemDescDB& problem_db)
{
  // BuildContext-based path
  BuildContext* ctx = BuildContext::find(problem_db);
  if (ctx)
    return ctx->registry<Interface>().id_cache_map();

  // No context: return legacy cache for this study
  const ProblemDescDB* const study_ptr = problem_db.get_rep().get();
  try {
    return legacyInterfaceCache.at(study_ptr);
  } catch (std::out_of_range) {
    Cerr << "Interface::interface_cache() called with nonexistent study!\n";
    throw;
  }
}

void Interface::remove_cached_interface(const ProblemDescDB& problem_db) {
  const ProblemDescDB* const study_ptr = problem_db.get_rep().get();
  legacyInterfaceCache.erase(study_ptr);
  // Note: context-managed interfaces are cleaned up when BuildContext is destroyed
  // (BuildContext::dtor unregisters from BuildContext::s_registry).
}

void Interface::clean_up_all_interfaces() {
  // Clean up legacy-cached interfaces
  for (auto& [_, cache] : legacyInterfaceCache)
    for (auto& [__, iface] : cache)
      if (iface) iface->file_cleanup();
  // Clean up context-managed interfaces
  BuildContext::file_cleanup_all();
}


/** Base class constructor to initialize class data for all
    inherited interfaces.  InterfaceUtils::get_interface(...)
    instantiates derived classs */

Interface::Interface(const ProblemDescDB& problem_db):
  interfaceType(problem_db.get<unsigned short>("interface.type")),
  interfaceId(problem_db.get<const String>("interface.id")),
  analysisComponents(
    problem_db.get<const String2DArray>("interface.application.analysis_components")),
  coreMappings(true), outputLevel(problem_db.get<short>("method.output")),
  currEvalId(0), fineGrainEvalCounters(outputLevel > NORMAL_OUTPUT),
  evalIdCntr(0), newEvalIdCntr(0), evalIdRefPt(0), newEvalIdRefPt(0),
  multiProcEvalFlag(false), ieDedSchedFlag(false),
  // See base constructor in DakotaIterator.cpp for full discussion of output
  // verbosity.  Interfaces support the full granularity in verbosity.
  appendIfaceId(true)
{
#ifdef DEBUG
  outputLevel = DEBUG_OUTPUT;
#endif // DEBUG
  if(interfaceId.empty())
      interfaceId = user_auto_id();
}


Interface::Interface(const IRStore& interface_store):
  interfaceType(get_or_default<unsigned short>(
    interface_store, "type", DEFAULT_INTERFACE)),
  interfaceId(get_or_default<String>(interface_store, "id", "")),
  analysisComponents(get_or_default<String2DArray>(
    interface_store, "application.analysis_components", {})),
  coreMappings(true), outputLevel(NORMAL_OUTPUT),
  currEvalId(0), fineGrainEvalCounters(outputLevel > NORMAL_OUTPUT),
  evalIdCntr(0), newEvalIdCntr(0), evalIdRefPt(0), newEvalIdRefPt(0),
  multiProcEvalFlag(false), ieDedSchedFlag(false),
  appendIfaceId(true)
{
#ifdef DEBUG
  outputLevel = DEBUG_OUTPUT;
#endif // DEBUG
  if (interfaceId.empty())
    interfaceId = user_auto_id();
}


Interface::Interface(size_t num_fns, short output_level):
  interfaceId(no_spec_id()), coreMappings(true),
  outputLevel(output_level), currEvalId(0),
  fineGrainEvalCounters(outputLevel > NORMAL_OUTPUT), evalIdCntr(0),
  newEvalIdCntr(0), evalIdRefPt(0), newEvalIdRefPt(0), multiProcEvalFlag(false),
  ieDedSchedFlag(false), appendIfaceId(true)
{
#ifdef DEBUG
  outputLevel = DEBUG_OUTPUT;
#endif // DEBUG
}


/** Copy constructor */
Interface::Interface(const Interface& interface_in)
{ /* empty ctor */ }


Interface Interface::operator=(const Interface& interface_in)
{
  return *this; // calls copy constructor since returned by value
}


Interface::~Interface()
{ /* empty dtor */ }


short Interface::output_level() const
{ return outputLevel; }


void Interface::output_level(short level)
{
#ifndef DEBUG
  outputLevel = level;
#endif // DEBUG
  // Counters are sized on first use.  Follow the level (in DI, a later owner
  // may lower a level an earlier sub-method raised), but keep counters that
  // were requested explicitly.
  fineGrainEvalCounters = explicitEvalCounters || outputLevel > NORMAL_OUTPUT;
}


void Interface::fine_grained_evaluation_counters(size_t num_fns)
{
  explicitEvalCounters = true;
  if (!fineGrainEvalCounters) {
    init_evaluation_counters(num_fns);
    fineGrainEvalCounters = true;
  }
}


void Interface::init_evaluation_counters(size_t num_fns)
{
  //if (fnLabels.empty()) {
  //  fnLabels.resize(num_fns);
  //  build_labels(fnLabels, "response_fn_"); // generic resp fn labels
  //}
  if (fnValCounter.size() != num_fns) {
    fnValCounter.assign(num_fns, 0);     fnGradCounter.assign(num_fns, 0);
    fnHessCounter.assign(num_fns, 0);    newFnValCounter.assign(num_fns, 0);
    newFnGradCounter.assign(num_fns, 0); newFnHessCounter.assign(num_fns, 0);
    fnValRefPt.assign(num_fns, 0);       fnGradRefPt.assign(num_fns, 0);
    fnHessRefPt.assign(num_fns, 0);      newFnValRefPt.assign(num_fns, 0);
    newFnGradRefPt.assign(num_fns, 0);   newFnHessRefPt.assign(num_fns, 0);
  }
}


void Interface::set_evaluation_reference()
{
  evalIdRefPt    = evalIdCntr;
  newEvalIdRefPt = newEvalIdCntr;

  if (fineGrainEvalCounters) {
    size_t i, num_fns = fnValCounter.size();
    for (i=0; i<num_fns; i++) {
      fnValRefPt[i]     =     fnValCounter[i];
      newFnValRefPt[i]  =  newFnValCounter[i];
      fnGradRefPt[i]    =    fnGradCounter[i];
      newFnGradRefPt[i] = newFnGradCounter[i];
      fnHessRefPt[i]    =    fnHessCounter[i];
      newFnHessRefPt[i] = newFnHessCounter[i];
    }
  }
}


void Interface::
print_evaluation_summary(std::ostream& s, bool minimal_header,
			 bool relative_count) const
{
  // standard evaluation summary
  if (minimal_header) {
    if (interfaceId.empty() || interfaceId == "NO_ID")
      s << "  Interface evaluations";
    else
      s << "  " << interfaceId << " evaluations";
  }
  else {
    s << "<<<<< Function evaluation summary";
    if (!(interfaceId.empty() || interfaceId == "NO_ID"))
      s << " (" << interfaceId << ')';
  }
  int     fn_evals = (relative_count) ? evalIdCntr - evalIdRefPt
                                      : evalIdCntr;
  int new_fn_evals = (relative_count) ? newEvalIdCntr - newEvalIdRefPt
                                      : newEvalIdCntr;
  s << ": " << fn_evals << " total (" << new_fn_evals << " new, "
    << fn_evals - new_fn_evals << " duplicate)\n";

  // detailed evaluation summary
  if (fineGrainEvalCounters) {
    size_t i, num_fns = std::min(fnValCounter.size(), fnLabels.size());
    for (i=0; i<num_fns; i++) {
      int t_v = (relative_count) ?     fnValCounter[i] -     fnValRefPt[i]
                                 :     fnValCounter[i];
      int n_v = (relative_count) ?  newFnValCounter[i] -  newFnValRefPt[i]
                                 :  newFnValCounter[i];
      int t_g = (relative_count) ?    fnGradCounter[i] -    fnGradRefPt[i]
                                 :    fnGradCounter[i];
      int n_g = (relative_count) ? newFnGradCounter[i] - newFnGradRefPt[i]
                                 : newFnGradCounter[i];
      int t_h = (relative_count) ?    fnHessCounter[i] -    fnHessRefPt[i]
                                 :    fnHessCounter[i];
      int n_h = (relative_count) ? newFnHessCounter[i] - newFnHessRefPt[i]
                                 : newFnHessCounter[i];
      s << std::setw(15) << fnLabels[i] << ": "
        << t_v << " val ("  << n_v << " n, " << t_v - n_v << " d), "
        << t_g << " grad (" << n_g << " n, " << t_g - n_g << " d), "
        << t_h << " Hess (" << n_h << " n, " << t_h - n_h << " d)\n";
    }
  }
}


/// default implementation just sets the list of eval ID tags;
/// derived classes containing additional models or interfaces should
/// override (currently no use cases)
void Interface::
eval_tag_prefix(const String& eval_id_str, bool append_iface_id)
{
  evalTagPrefix = eval_id_str;
  appendIfaceId = append_iface_id;
}


void Interface::map(std::shared_ptr<Variables> vars, const ActiveSet& set,
		    Response& response, bool asynch_flag)
{
  InterfaceUtils::no_derived_method_error();
}


String Interface::final_eval_id_tag(int iface_eval_id)
{
  if (appendIfaceId)
    return evalTagPrefix + "." + std::to_string(iface_eval_id);
  return evalTagPrefix;
}

const IntResponseMap& Interface::synchronize()
{
  return InterfaceUtils::no_derived_method_error<IntResponseMap>();
}


const IntResponseMap& Interface::synchronize_nowait()
{
  return InterfaceUtils::no_derived_method_error<IntResponseMap>();
}


void Interface::cache_unmatched_response(int raw_id)
{
  IntRespMIter rr_it = rawResponseMap.find(raw_id);
  if (rr_it != rawResponseMap.end()) {
    cachedResponseMap.insert(*rr_it);
    rawResponseMap.erase(rr_it);
  }
}


void Interface::cache_unmatched_responses()
{
  cachedResponseMap.insert(rawResponseMap.begin(), rawResponseMap.end());
  rawResponseMap.clear();
}


void Interface::serve_evaluations()
{
  Cerr << "Error: No derived serve_evaluations() method.\n"
       << "nNo default serve_evaluations defined at Interface"
       << " base class." << std::endl;
  abort_handler(-1);
}


void Interface::stop_evaluation_servers()
{
  Cerr << "Error: No derived stop_evaluation_servers() method.\n"
       << "No default stop_evaluation_servers defined at "
       << "Interface base class." << std::endl;
  abort_handler(-1);
}


void Interface::init_communicators(const IntArray& message_lengths,
				   int max_eval_concurrency)
{
  // ApproximationInterfaces: do nothing
}


void Interface::set_communicators(const IntArray& message_lengths,
				  int max_eval_concurrency)
{
  // ApproximationInterfaces: do nothing
}


void Interface::init_serial()
{
  // ApproximationInterfaces: do nothing
}


int Interface::asynch_local_evaluation_concurrency() const
{
  return 0; // default (redefined only for ApplicationInterfaces)
}


void Interface::serialize_threshold(size_t thresh)
{
  // default: no-op
}


short Interface::interface_synchronization() const
{
  return SYNCHRONOUS_INTERFACE; // default (ApproximationInterfaces)
}


IntIntPair Interface::estimate_partition_bounds(int max_eval_concurrency) const
{
  Cout << "[Interface] estimate_partition_bounds default max_eval_concurrency="
       << max_eval_concurrency << '\n';
  return IntIntPair(1, max_eval_concurrency);
}


int Interface::minimum_points(bool constraint_flag) const
{
  return 0; // default (currently redefined only for ApproximationInterfaces)
}


int Interface::recommended_points(bool constraint_flag) const
{
  return 0; // default (currently redefined only for ApproximationInterfaces)
}


void Interface::active_model_key(const Pecos::ActiveKey& key)
{
  // default implementation is no-op
}


void Interface::clear_model_keys()
{
  // default implementation is no-op
}


void Interface::
approximation_function_indices(const SizetSet& approx_fn_indices)
{
  // default implementation is no-op
}


void Interface::
update_approximation(std::shared_ptr<Variables>, const IntResponsePair& response_pr)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::
update_approximation(const RealMatrix& samples, const IntResponseMap& resp_map)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::
update_approximation(const VariablesArray& vars_array,
		     const IntResponseMap& resp_map)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::
append_approximation(std::shared_ptr<Variables>, const IntResponsePair& response_pr)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::
append_approximation(const RealMatrix& samples, const IntResponseMap& resp_map)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::
append_approximation(const VariablesArray& vars_array,
		     const IntResponseMap& resp_map)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::
append_approximation(const IntVariablesMap& vars_map,
		     const IntResponseMap&  resp_map)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::
build_approximation(const RealVector&  c_l_bnds, const RealVector&  c_u_bnds,
		    const IntVector&  di_l_bnds, const IntVector&  di_u_bnds,
		    const RealVector& dr_l_bnds, const RealVector& dr_u_bnds)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::export_approximation()
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::rebuild_approximation(const BitArray& rebuild_fns)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::replace_approximation(const IntResponsePair& response_pr)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::replace_approximation(const IntResponseMap& resp_map)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::track_evaluation_ids(bool track)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::pop_approximation(bool save_data)
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::push_approximation()
{
  InterfaceUtils::no_derived_method_error();
}


bool Interface::push_available()
{
  return InterfaceUtils::no_derived_method_error<bool>();
}


void Interface::finalize_approximation()
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::clear_inactive()
{
  //  default: no inactive data to clear
}


void Interface::combine_approximation()
{
  InterfaceUtils::no_derived_method_error();
}


void Interface::combined_to_active(bool clear_combined)
{
  InterfaceUtils::no_derived_method_error();
}


bool Interface::advancement_available()
{
  return true; // only a few cases throttle advancements
}


bool Interface::formulation_updated() const
{
  return InterfaceUtils::no_derived_method_error<bool>();
}


void Interface::formulation_updated(bool update)
{
  InterfaceUtils::no_derived_method_error();
}


Real2DArray Interface::
cv_diagnostics(const StringArray& metric_types, unsigned num_folds)
{
  return InterfaceUtils::no_derived_method_error<Real2DArray>();
}


RealArray Interface::challenge_diagnostics(const String& metric_type,
					    const RealMatrix& challenge_pts)
{
  return InterfaceUtils::no_derived_method_error<RealArray>();
}


void Interface::clear_current_active_data()
{
  // ApplicationInterfaces: do nothing
}


void Interface::clear_active_data()
{
  // ApplicationInterfaces: do nothing
}


SharedApproxData& Interface::shared_approximation()
{
  Cerr << "Error: No derived " << __func__ << " method.\n"
       << "No default at Interface" << " base class." << std::endl;
  abort_handler(-1);

  throw INTERFACE_ERROR;
}


std::vector<Approximation>& Interface::approximations()
{
  InterfaceUtils::no_derived_method_error();
  //return InterfaceUtils::no_derived_method_error<std::vector<Approximation>>();
  throw INTERFACE_ERROR;
}


const Pecos::SurrogateData& Interface::approximation_data(size_t fn_index)
{
  Cerr << "Error: No derived " << __func__ << " method.\n"
       << "No default at Interface" << " base class." << std::endl;
  abort_handler(-1);

  throw INTERFACE_ERROR;
}


const RealVectorArray& Interface::approximation_coefficients(bool normalized)
{
  return InterfaceUtils::no_derived_method_error<RealVectorArray>();
}


void Interface::
approximation_coefficients(const RealVectorArray& approx_coeffs,
			   bool normalized)
{
  InterfaceUtils::no_derived_method_error();
}


const RealVector& Interface::approximation_variances(const Variables& vars)
{
  return InterfaceUtils::no_derived_method_error<RealVector>();
}


const StringArray& Interface::analysis_drivers() const
{
  return InterfaceUtils::no_derived_method_error<StringArray>();
}


const String2DArray& Interface::analysis_components() const
{
  return analysisComponents;
}


void Interface::discrepancy_emulation_mode(short mode)
{
  // no-op
}


bool Interface::evaluation_cache() const
{
  return false; // default
}


bool Interface::asv_control() const
{
  return true; // default
}


bool Interface::restart_file() const
{
  return false; // default
}


void Interface::file_cleanup() const
{
  // no-op
}

/** Rationale: The parser allows multiple user-specified interfaces with
    empty (unspecified) ID. However, only a single Interface with empty
    ID can be constructed (if it's the only one present, or the "last
    one parsed"). Therefore decided to prefer NO_ID over NO_ID_<num>
    for consistency with interface NO_ID convention. Additionally, NO_ID
    is preferred over NO_INTERFACE_ID (contrast with Iterator and Model)
    to preserve backward compatibility
 */
String Interface::user_auto_id()
{
  // // increment and then use the current ID value
  // return String("NO_ID_") + std::to_string(++userAutoIdNum);
  return String("NO_ID");
}

/** Rationale: For now NOSPEC_ID_ is chosen due to historical
    id="NO_SPECIFICATION" used for internally-constructed
    Iterators. Longer-term, consider auto-generating an ID that
    includes the context from which the method is constructed, e.g.,
    the parent method or model's ID, together with its name. */
String Interface::no_spec_id()
{
  // increment and then use the current ID value
  return String("NOSPEC_INTERFACE_ID_") + std::to_string(++noSpecIdNum);
}
} // namespace Dakota
