/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#ifndef APPLICATION_INTERFACE_H
#define APPLICATION_INTERFACE_H

#include "ParallelLibrary.hpp"
#include "DakotaInterface.hpp"
#include "PRPMultiIndex.hpp"
#include "DakotaMethodEnums.hpp"
#include "DakotaInterfaceEnums.hpp"
#include <memory>

// always declare ASL rather than have a conditionally included class member
struct ASL;

namespace Dakota {

#define FALL_THROUGH 0
#define BLOCK 1

class ParamResponsePair;
class ActiveSet;
class OutputManager;
class ParallelLibrary;
class RunOptions;
class StudyServices;



/// Derived class within the interface class hierarchy for supporting
/// interfaces to simulation codes.

/** ApplicationInterface provides an interface class for performing
    parameter to response mappings using simulation code(s).  It
    provides common functionality for a number of derived classes and
    contains the majority of all of the scheduling algorithms in
    DAKOTA.  The derived classes provide the specifics for managing
    code invocations using system calls, forks, direct procedure
    calls, or distributed resource facilities. */

class ApplicationInterface: public Interface
{
public:

  //
  //- Heading: Constructors and destructor
  //

  /// Legacy ProblemDescDB constructor (see component_builder_contract.md); remove in DP-1433.
  DAKOTA_LEGACY_DB_CTOR ApplicationInterface(const ProblemDescDB& problem_db, ParallelLibrary& parallel_lib); ///< constructor
  ~ApplicationInterface() override;                               ///< destructor

  /// Bind AMPL algebraic mappings to the given model variables/response.
  /// No-op if algebraicMappings is false.  First call parses the .nl/.col/.row
  /// files and records binding; subsequent calls verify the binding matches.
  void bind_algebraic_mappings(const Variables& vars, const Response& response);

protected:

  /// constructor for DI assembly from interface-local config
  ApplicationInterface(const IRStore& interface_store,
                       std::shared_ptr<StudyServices> services);


  //
  //- Heading: Member functions
  //

  //
  //- Heading: Virtual function redefinitions
  //

  void init_communicators(const IntArray& message_lengths,
			  int max_eval_concurrency) override;
  void set_communicators(const IntArray& message_lengths,
			 int max_eval_concurrency) override;
  //void free_communicators();

  void init_serial() override;

  /// return asynchLocalEvalConcurrency
  int asynch_local_evaluation_concurrency() const override;
  /// set serializeThreshold
  void serialize_threshold(size_t thresh) override;
  /// return whether interface supports synchronous or asynchronous jobs
  short interface_synchronization() const override;
  /// estimate processor bounds for one interface evaluation level
  IntIntPair estimate_partition_bounds(int max_eval_concurrency) const override;

  ParallelLibrary* parallel_library_ptr() const override;
  OutputManager* output_manager_ptr() const override;
  RunOptions* run_options_ptr() const override;
  StudyServices* study_services_ptr() const override;
  std::shared_ptr<StudyServices> study_services() const;

  /// return evalCacheFlag
  bool evaluation_cache() const override;
  /// return evalCacheFlag
  bool restart_file() const override;
  /// return asvControlFlag
  bool asv_control() const override;

  /// form and return the final evaluation ID tag, appending iface ID if needed
  String final_eval_id_tag(int fn_eval_id) override;

  // Placeholders for external layer of filtering (common I/O operations
  // such as d.v. linking and response time history smoothing)
  //void filter(const Variables& vars);
  //void filter(Response& response, const ActiveSet& set);

  //
  //- Heading: Member functions (evaluations)
  //

  /// Provides a "mapping" of variables to responses using a simulation.
  /// Protected due to Interface letter-envelope idiom.
  void map(std::shared_ptr<Variables>, const ActiveSet& set, Response& response,
	   bool asynch_flag = false) override;

  /// manages a simulation failure using abort/retry/recover/continuation
  void manage_failure(const Variables& vars, const ActiveSet& set,
		      Response& response, int failed_eval_id);

  /// executes a blocking schedule for asynchronous evaluations in the
  /// beforeSynchCorePRPQueue and returns all jobs
  const IntResponseMap& synchronize() override;

  /// executes a nonblocking schedule for asynchronous evaluations in the
  /// beforeSynchCorePRPQueue and returns a partial set of completed jobs
  const IntResponseMap& synchronize_nowait() override;

  /// run on evaluation servers to serve the iterator dedicated scheduler
  void serve_evaluations() override;

  /// used by the iterator dedicated scheduler to terminate evaluation servers
  void stop_evaluation_servers() override;

  /// checks on multiprocessor analysis configuration
  bool check_multiprocessor_analysis(bool warn);
  /// checks on asynchronous configuration (for direct interfaces)
  bool check_asynchronous(bool warn, int max_eval_concurrency);
  /// checks on asynchronous settings for multiprocessor partitions
  bool check_multiprocessor_asynchronous(bool warn, int max_eval_concurrency);

  /// helper function for checking conditions for asynchronous local
  /// evaluations (results cached in asynchLocalEvalFlag)
  bool check_asynch_local_evaluations() const;
  /// helper function for checking conditions for asynchronous local
  /// analyses (results cached in asynchLocalAnalysisFlag)
  bool check_asynch_local_analyses() const;

  /// form and return the final batch ID tag
  String final_batch_id_tag();

  //
  //- Heading: Virtual functions (evaluations)
  //

  /// Called by map() and other functions to execute the simulation
  /// in synchronous mode.  The portion of performing an evaluation
  /// that is specific to a derived class.
  virtual void derived_map(const Variables& vars, const ActiveSet& set,
			   Response& response, int fn_eval_id);

  /// Called by map() and other functions to execute the simulation
  /// in asynchronous mode.  The portion of performing an
  /// asynchronous evaluation that is specific to a derived class.
  virtual void derived_map_asynch(const ParamResponsePair& pair);

  /// For asynchronous function evaluations, this method is used to
  /// detect completion of jobs and process their results.  It
  /// provides the processing code that is specific to derived
  /// classes.  This version waits for at least one completion.
  virtual void wait_local_evaluations(PRPQueue& prp_queue);

  /// For asynchronous function evaluations, this method is used to
  /// detect completion of jobs and process their results.  It
  /// provides the processing code that is specific to derived
  /// classes.  This version is nonblocking and will return without
  /// any completions if none are immediately available.
  virtual void test_local_evaluations(PRPQueue& prp_queue);

  // clears any bookkeeping in derived classes
  //virtual void clear_bookkeeping();

  /// perform construct-time error checks on the parallel configuration
  virtual void init_communicators_checks(int max_eval_concurrency);
  /// perform run-time error checks on the parallel configuration
  virtual void set_communicators_checks(int max_eval_concurrency);

  //
  //- Heading: Member functions (analyses)
  //

  // Scheduling routines for message passing parallelism of analyses
  // within function evaluations (employed by derived classes):

  /// blocking dynamic schedule of all analyses within a function
  /// evaluation using message passing
  void dedicated_dynamic_scheduler_analyses();
  // manage asynchronous analysis jobs on local proc. (not currently
  // elevated to ApplicationInterface since only ForkApplicInterface
  // currently supports this)
  //void asynchronous_local_analyses(PRPQueue& prp_queue);
  // manage synchronous analysis jobs on local proc. (not currently
  // elevated to ApplicationInterface since only ForkApplicInterface
  // currently uses this)
  //void synchronous_local_analyses(PRPQueue& prp_queue);

  // Server routines for message passing parallelism of analyses
  // within function evaluations (employed by derived classes):

  /// serve the dedicated analysis scheduler and manage one synchronous
  /// analysis job at a time
  void serve_analyses_synch();
  // serve the dedicated analysis scheduler and manage multiple asynchronous
  // analysis jobs (not currently elevated to ApplicationInterface since
  // only ForkApplicInterface currently supports this)
  //void serve_analyses_asynch();

  //
  //- Heading: Virtual functions (analyses)
  //

  /// Execute a particular analysis (identified by analysis_id) synchronously
  /// on the local processor.  Used for the derived class specifics within
  /// ApplicationInterface::serve_analyses_synch().
  virtual int synchronous_local_analysis(int analysis_id);

  //
  //- Heading: Data
  //

  /// optional owned runtime state for default-constructed library services
  /// shared runtime services for DI/library-mode construction
  std::shared_ptr<StudyServices> sharedStudyServices;

  /// reference to the ParallelLibrary object used to manage MPI partitions for
  /// the concurrent evaluations and concurrent analyses parallelism levels
  ParallelLibrary& parallelLib;

  /// run-phase options inherited from the resolved study services
  RunOptions& runOptions;

  /// flag indicating usage of batch evaluation facilities, where a set of
  /// jobs is launched and scheduled as a unit rather than individually
  bool batchEval;

  /// flag indicating usage of asynchronous evaluation
  bool asynchFlag;

  /// maintain a count of the batches
  int batchIdCntr;

  /// flag for suppressing output on server processors
  bool suppressOutput;

  int evalCommSize;   ///< size of evalComm
  int evalCommRank;   ///< processor rank within evalComm
  int evalServerId;   ///< evaluation server identifier

  bool eaDedSchedFlag;///< flag for dedicated scheduler partitioning at ea level
  int analysisCommSize; ///< size of analysisComm
  int analysisCommRank; ///< processor rank within analysisComm
  int analysisServerId; ///< analysis server identifier
  int numAnalysisServers;     ///< current number of analysis servers

  /// flag for multiprocessor analysis partitions
  bool multiProcAnalysisFlag;

  /// flag for asynchronous local parallelism of evaluations
  bool asynchLocalEvalFlag;
  /// flag for asynchronous local parallelism of analyses
  bool asynchLocalAnalysisFlag;

  /// limits the number of concurrent evaluations in asynchronous local
  /// scheduling and specifies hybrid concurrency when message passing
  int asynchLocalEvalConcurrency;
  /// limits the number of concurrent analyses in asynchronous local
  /// scheduling and specifies hybrid concurrency when message passing
  int asynchLocalAnalysisConcurrency;
  // NOTE: make private when analysis schedulers are elevated

  /// user specification for asynchronous local evaluation concurrency
  int asynchLocalEvalConcSpec;
  /// user specification for asynchronous local analysis concurrency
  int asynchLocalAnalysisConcSpec;

  /// limit value for asynch local concurrency level which triggers switch to
  /// synchronous scheduling, despite an asynch interface specification.
  /// Normally this value is 1 in order to avoid unnecessary scheduling
  /// overhead, but it can be overridden (to 0) in the case of model ensembles
  /// to prevent one serialized model from blocking others.
  size_t serializeThreshold;

  /// the number of analysis drivers used for each function evaluation
  /// (from the analysis_drivers interface specification)
  int numAnalysisDrivers;

  /// the set of completed fn_eval_id's populated by wait_local_evaluations()
  /// and test_local_evaluations()
  IntSet completionSet;

  /// base message for managing failed evals; will be followed with
  /// more details in screen output
  String failureMessage;

  /// failure capture action: abort, retry, recover, or continuation
  const String& failure_action() const { return failAction; }
  /// limit on the number of retries for the retry failure action
  int failure_retry_limit() const { return failRetryLimit; }
  /// function values used for the recover failure action
  const RealVector& failure_recovery_values() const
  { return failRecoveryFnVals; }

  /// flag for the presence of algebraic_mappings (AMPL .nl file)
  bool algebraicMappings;
  /// filename of the AMPL .nl stub (without .nl extension may be present)
  String algebraicMappingsFile;

  // AMPL function/variable mapping data (populated by setup_ampl):

  /// set of variable tags from AMPL stub.col
  StringArray algebraicVarTags;
  /// set of function tags from AMPL stub.row
  StringArray algebraicFnTags;
  /// function type: > 0 = objective, < 0 = constraint
  IntArray algebraicFnTypes;
  /// set of weights for computing Hessian matrices for algebraic constraints
  RealArray algebraicConstraintWeights;
  /// pointer to an AMPL solver library (ASL) object
  ASL* asl;

  // AMPL binding data (populated by bind_algebraic_mappings):

  /// whether bind_algebraic_mappings has been called
  bool amplBound;
  /// whether the AMPL file was parsed with Hessian support
  bool amplHessians;
  /// continuous-variable labels recorded at first bind
  StringArray boundACVLabels;
  /// continuous-variable ids recorded at first bind
  SizetArray boundACVIds;
  /// function labels recorded at first bind
  StringArray boundFnLabels;

  // AMPL index arrays (populated by init_algebraic_mappings):

  /// set of indices mapping AMPL algebraic variables to Dakota all cv's
  SizetArray algebraicACVIndices;
  /// set of ids mapping AMPL algebraic variables to Dakota all cv's
  SizetArray algebraicACVIds;
  /// set of indices mapping AMPL algebraic functions to Dakota response fns
  SizetArray algebraicFnIndices;
  /// number of algebraic responses (objectives+constraints)
  int numAlgebraicResponses;

private:

  //
  //- Heading: Member functions (evaluations)
  //

  /// Parse the AMPL .nl/.col/.row files; called by bind_algebraic_mappings.
  void setup_ampl(bool hessians_needed);

  /// Define algebraicACVIndices, algebraicACVIds, and algebraicFnIndices
  void init_algebraic_mappings(const Variables& vars, const Response& response);

  /// define the evaluation requirements for algebraic_mappings()
  /// (algebraic_set) and the core Application/Approximation mapping (core_set)
  /// from the total Interface evaluation requirements (total_set)
  void asv_mapping(const ActiveSet& total_set, ActiveSet& algebraic_set,
		   ActiveSet& core_set);

  /// map an algebraic ASV back to original total ordering for asynch recovery
  void asv_mapping(const ActiveSet& algebraic_set, ActiveSet& total_set);

  /// evaluate the algebraic_response using the AMPL solver library
  void algebraic_mappings(const Variables& vars, const ActiveSet& algebraic_set,
			  Response& algebraic_response);

  /// combine the response from algebraic_mappings() with the response
  /// from derived_map() to create the total response.
  /// Note: response_mapping is additive by design — algebraic contributions
  /// are added (+=) on top of core contributions.
  void response_mapping(const Response& algebraic_response,
			const Response& core_response,
			Response& total_response);

  /// Used by algebraic mappings to determine the correct AMPL function type
  int algebraic_function_type(String functionTag);

  /// checks data_pairs and beforeSynchCorePRPQueue to see if the current
  /// evaluation request has already been performed or queued
  bool duplication_detect(std::shared_ptr<Variables> vars, Response& response,
			  bool asynch_flag);

  // Scheduling routines employed by synchronize():

  /// blocking dynamic schedule of all evaluations in beforeSynchCorePRPQueue
  /// using message passing on a dedicated scheduler partition; executes on
  /// iteratorComm dedicated scheduler
  void dedicated_dynamic_scheduler_evaluations();
  /// blocking static schedule of all evaluations in beforeSynchCorePRPQueue
  /// using message passing on a peer partition; executes on iteratorComm rank 0
  void peer_static_schedule_evaluations();
  /// blocking dynamic schedule of all evaluations in beforeSynchCorePRPQueue
  /// using message passing on a peer partition; executes on iteratorComm rank 0
  void peer_dynamic_schedule_evaluations();
  /// perform all jobs in prp_queue using asynchronous approaches on
  /// the local processor
  void asynchronous_local_evaluations(PRPQueue& prp_queue);
  /// perform all jobs in prp_queue using synchronous approaches on
  /// the local processor
  void synchronous_local_evaluations(PRPQueue& prp_queue);

  // Scheduling routines employed by synchronize_nowait():

  /// execute a nonblocking dynamic schedule in a dedicated scheduler partition
  void dedicated_dynamic_scheduler_evaluations_nowait();
  /// execute a nonblocking static schedule in a peer partition
  void peer_static_schedule_evaluations_nowait();
  /// execute a nonblocking dynamic schedule in a peer partition
  void peer_dynamic_schedule_evaluations_nowait();
  /// launch new jobs in prp_queue asynchronously (if capacity is
  /// available), perform nonblocking query of all running jobs, and
  /// process any completed jobs (handles both local dedicated-scheduler
  /// and local peer-scheduling cases)
  void asynchronous_local_evaluations_nowait(PRPQueue& prp_queue);

  // Utility routines for message passing schedulers

  /// convenience function for broadcasting an evaluation over an evalComm
  void broadcast_evaluation(const ParamResponsePair& pair);

  /// helper function for sending sendBuffers[buff_index] to server
  void send_evaluation(PRPQueueIter& prp_it, size_t buff_index, int server_id,
		       bool peer_flag);
  /// helper function for processing recvBuffers[buff_index] within scheduler
  void receive_evaluation(PRPQueueIter& prp_it, size_t buff_index,
			  int server_id, bool peer_flag);

  /// launch an asynchronous local evaluation from a queue iterator
  void launch_asynch_local(PRPQueueIter& prp_it);
  /// launch an asynchronous local evaluation from a receive buffer
  void launch_asynch_local(MPIUnpackBuffer& recv_buffer, int fn_eval_id);

  /// process a completed asynchronous local evaluation
  void process_asynch_local(int fn_eval_id);
  /// process a completed synchronous local evaluation
  void process_synch_local(PRPQueueIter& prp_it);

  /// helper function for creating an initial active local queue by launching
  /// asynch local jobs from local_prp_queue, as limited by server capacity
  void assign_asynch_local_queue(PRPQueue& local_prp_queue,
				 PRPQueueIter& local_prp_iter);
  /// helper function for updating an active local queue by backfilling
  /// asynch local jobs from local_prp_queue, as limited by server capacity
  void assign_asynch_local_queue_nowait(PRPQueue& local_prp_queue,
					PRPQueueIter& local_prp_iter);

  /// helper function for testing active asynch local jobs and then backfilling
  size_t test_local_backfill(PRPQueue& assign_queue, PRPQueueIter& assign_iter);
  /// helper function for testing receive requests and then backfilling jobs
  size_t test_receives_backfill(PRPQueueIter& assign_iter, bool peer_flag);

  // Server routines employed by serve_evaluations():

  /// serve the evaluation message passing schedulers and perform
  /// one synchronous evaluation at a time
  void serve_evaluations_synch();
  /// serve the evaluation message passing schedulers and perform
  /// one synchronous evaluation at a time as part of the 1st peer
  void serve_evaluations_synch_peer();
  /// serve the evaluation message passing schedulers and manage
  /// multiple asynchronous evaluations
  void serve_evaluations_asynch();
  /// serve the evaluation message passing schedulers and perform
  /// multiple asynchronous evaluations as part of the 1st peer
  void serve_evaluations_asynch_peer();

  // Routines employed by init/set_communicators():

  /// convenience function for updating the local evaluation partition data
  /// following ParallelLibrary::init_evaluation_communicators().
  void set_evaluation_communicators(const IntArray& message_lengths);
  /// convenience function for updating the local analysis partition data
  /// following ParallelLibrary::init_analysis_communicators().
  void set_analysis_communicators();

  /// set concurrent evaluation configuration for serial operations
  void init_serial_evaluations();
  /// set concurrent analysis configuration for serial operations
  /// (e.g., for local executions on a dedicated scheduler)
  void init_serial_analyses();

  // Routines employed by manage_failure():

  /// convenience function for the continuation approach in
  /// manage_failure() for finding the nearest successful "source"
  /// evaluation to the failed "target"
  const ParamResponsePair& get_source_pair(const Variables& target_vars);
  /// performs a 0th order continuation method to step from a
  /// successful "source" evaluation to the failed "target".
  /// Invoked by manage_failure() for failAction == "continuation".
  void continuation(const Variables& target_vars, const ActiveSet& set,
		    Response& response, const ParamResponsePair& source_pair,
		    int failed_eval_id);

  /// common input filtering operations, e.g. mesh movement
  void common_input_filtering(const Variables& vars);

  /// common output filtering operations, e.g. data filtering
  void common_output_filtering(Response& response);

  //
  //- Heading: Data
  //

  // Placeholders for external layer of filtering (common I/O operations
  // such as d.v. linking and response time history smoothing)
  //IOFilter commonInputFilter; // build a new class derived from IOFilter?
  //IOFilter commonOutputFilter;

  int worldSize;        ///< size of MPI_COMM_WORLD
  int worldRank;        ///< processor rank within MPI_COMM_WORLD

  int iteratorCommSize; ///< size of iteratorComm
  int iteratorCommRank; ///< processor rank within iteratorComm

  /// flag for message passing at ie scheduling level
  bool ieMessagePass;
  /// current number of evaluation servers
  int numEvalServers;
  /// user specification for number of evaluation servers
  int numEvalServersSpec;
  /// user specification for processors per analysis servers
  int procsPerEvalSpec;

  /// flag for message passing at ea scheduling level
  bool eaMessagePass;
  /// user spec for number of analysis servers
  int numAnalysisServersSpec;
  /// user specification for processors per analysis servers
  int procsPerAnalysisSpec;

  /// length of a MPIPackBuffer containing a Variables object;
  /// computed in Model::init_communicators()
  int lenVarsMessage;
  /// length of a MPIPackBuffer containing a Variables object and an
  /// ActiveSet object; computed in Model::init_communicators()
  int lenVarsActSetMessage;
  /// length of a MPIPackBuffer containing a Response object;
  /// computed in Model::init_communicators()
  int lenResponseMessage;
  /// length of a MPIPackBuffer containing a ParamResponsePair object;
  /// computed in Model::init_communicators()
  int lenPRPairMessage;

  /// user specification of evaluation scheduling algorithm:
  /// DEDICATED_DYNAMIC_SCHEDULER and
  /// {DEFAULT,PEER_DYNAMIC,PEER_STATIC}_SCHEDULING.  Used for manual
  /// overrides of auto-configure logic in ParallelLibrary::resolve_inputs().
  short evalScheduling;
  /// user specification of analysis scheduling algorithm:
  /// DEDICATED_DYNAMIC_SCHEDULER and
  /// {DEFAULT,PEER}_SCHEDULING.  Used for manual overrides of
  /// the auto-configure logic in ParallelLibrary::resolve_inputs().
  short analysisScheduling;

  /// whether the asynchronous local evaluations are to be performed
  /// with a static schedule (default false)
  bool asynchLocalEvalStatic;

  /// array with one bit per logical "server" indicating whether a job is
  /// currently running on the server (used for asynch local static schedules)
  BitArray localServerAssigned;

  /// used by synchronize_nowait to manage header output frequency (since this
  /// function may be called many times prior to any completions)
  bool headerFlag;

  /// used to manage a user request to deactivate the active set vector
  /// control.
  ///   true  = modify the ASV each evaluation as appropriate (default);
  ///   false = ASV values are static so that the user need not check them
  ///           on each evaluation.
  bool asvControlFlag;

  /// used to manage a user request to deactivate the function evaluation
  /// cache (i.e., queries and insertions using the data_pairs cache).
  bool evalCacheFlag;
  /// flag indicating optional usage of tolerance-based duplication detection
  /// (less efficient, but helpful when experiencing restart cache misses)
  bool nearbyDuplicateDetect;
  /// tolerance value for tolerance-based duplication detection
  Real nearbyTolerance;

  /// used to manage a user request to deactivate the restart file (i.e.,
  /// insertions into write_restart).
  bool restartFileFlag;

  // Failure capture settings:

  /// mitigation action for captured simulation failures: abort,
  /// retry, recover, or continuation
  String failAction;
  /// limit on the number of retries for the retry failAction
  int failRetryLimit;
  /// the dummy function values used for the recover failAction
  RealVector failRecoveryFnVals;

  // Bookkeeping lists/sets/maps/queues:

  /// used to bookkeep asynchronous evaluations which duplicate data_pairs
  /// evaluations.  Map key is evalIdCntr, map value is corresponding response.
  IntResponseMap historyDuplicateMap;

  /// used to bookkeep evalIdCntr, beforeSynchCorePRPQueue iterator, and
  /// response of asynchronous evaluations which duplicate queued
  /// beforeSynchCorePRPQueue evaluations
  std::map<int, std::pair<PRPQueueHIter, Response> > beforeSynchDuplicateMap;

  /// used to bookkeep vars/set/response of nonduplicate asynchronous core
  /// evaluations.  This is the queue of jobs populated by asynchronous map()
  /// that is later scheduled in synchronize() or synchronize_nowait().
  PRPQueue beforeSynchCorePRPQueue;

  /// used to bookkeep vars/set/response of asynchronous algebraic evaluations.
  /// This is the queue of algebraic jobs populated by asynchronous map()
  /// that is later evaluated in synchronize() or synchronize_nowait().
  PRPQueue beforeSynchAlgPRPQueue;

  /// used by nonblocking asynchronous local schedulers to bookkeep
  /// active local jobs
  PRPQueue asynchLocalActivePRPQueue;
  /// used by nonblocking message passing schedulers to bookkeep which
  /// jobs are running remotely
  std::map<int, IntSizetPair> msgPassRunningMap;
  /// fnEvalId reference point for preserving modulo arithmetic-based
  /// job assignment in case of peer static nonblocking schedulers
  int nowaitEvalIdRef;

  /// array of pack buffers for evaluation jobs queued to a server
  std::vector<MPIPackBuffer> sendBuffers;
  /// array of unpack buffers for evaluation jobs returned by a server
  std::vector<MPIUnpackBuffer> recvBuffers;
  /// array of requests for nonblocking evaluation receives
  std::vector<MPI_Request> recvRequests;
};


/** interface IR defaults of 0 servers are needed to distinguish an
    explicit user request for 1 server (serialization of a parallelism
    level) from no user request (use parallel auto-config).  This
    default causes problems when init_communicators() is not called
    for an interface object (e.g., static scheduling fails in
    DirectApplicInterface::derived_map() for NestedModel::optionalInterface).
    This is the reason for this function: to reset certain defaults for
    interface objects that are used serially. */
inline void ApplicationInterface::init_serial()
{ init_serial_evaluations(); init_serial_analyses(); }


inline void ApplicationInterface::init_serial_evaluations()
{
  numEvalServers = asynchLocalEvalConcurrency = 1;
  multiProcEvalFlag = false; // for *_communicators_checks()
}
// other evaluation defaults OK for serial operations


inline void ApplicationInterface::init_serial_analyses()
{
  numAnalysisServers = asynchLocalAnalysisConcurrency = 1;
  multiProcAnalysisFlag = false; // for *_communicators_checks()
}
// other analysis defaults OK for serial operations


inline int ApplicationInterface::asynch_local_evaluation_concurrency() const
{ return asynchLocalEvalConcurrency; }


inline void ApplicationInterface::serialize_threshold(size_t thresh)
{ serializeThreshold = thresh; }


inline bool ApplicationInterface::check_asynch_local_evaluations() const
{
  // Following initialize_comms --> set_{evaluation,analysis}_comms, local
  // concurrencies have been defaulted to 1 if message passing (hybrid
  // parallelism spec must be explicit)
  return ( ( batchEval || asynchFlag ) &&
	   ( asynchLocalEvalConcurrency > serializeThreshold ||
	     ( !ieMessagePass && asynchLocalEvalConcurrency == 0 ) ) );
}


inline bool ApplicationInterface::check_asynch_local_analyses() const
{
  // Following initialize_comms --> set_{evaluation,analysis}_comms, local
  // concurrencies have been defaulted to 1 if message passing (hybrid
  // parallelism spec must be explicit)
  return ( asynchFlag && numAnalysisDrivers > 1 &&
	   // *** TO DO: can batchEval be relevant here?
	   ( asynchLocalAnalysisConcurrency > serializeThreshold ||
	     ( !eaMessagePass && asynchLocalAnalysisConcurrency == 0 ) ) );
}


inline short ApplicationInterface::interface_synchronization() const
{
  // Following initialize_comms --> set_{evaluation,analysis}_comms, local
  // concurrencies are fully defined, including mods for hybrid parallel
  return ( check_asynch_local_evaluations() || check_asynch_local_analyses() ) ?
    ASYNCHRONOUS_INTERFACE : SYNCHRONOUS_INTERFACE;
}


inline bool ApplicationInterface::evaluation_cache() const
{ return evalCacheFlag; }


inline bool ApplicationInterface::asv_control() const
{ return asvControlFlag; }


inline bool ApplicationInterface::restart_file() const
{ return restartFileFlag; }


inline void ApplicationInterface::
derived_map(const Variables& vars, const ActiveSet& set, Response& response,
	    int fn_eval_id)
{
  Cerr << "\nError: no default definition of virtual derived_map() function "
       << "defined in ApplicationInterface\n." << std::endl;
  abort_handler(-1);
}


inline void ApplicationInterface::
derived_map_asynch(const ParamResponsePair& pair)
{
  Cerr << "\nError: no default definition of virtual derived_map_asynch() "
       << "function defined in ApplicationInterface\n." << std::endl;
  abort_handler(-1);
}


inline void ApplicationInterface::wait_local_evaluations(PRPQueue& prp_queue)
{
  Cerr << "\nError: no default definition of virtual wait_local_evaluations() "
       << "function defined in ApplicationInterface\n." << std::endl;
  abort_handler(-1);
}


inline void ApplicationInterface::test_local_evaluations(PRPQueue& prp_queue)
{
  Cerr << "\nError: no default definition of virtual test_local_evaluations() "
       << "function defined in ApplicationInterface\n." << std::endl;
  abort_handler(-1);
}


inline int ApplicationInterface::
synchronous_local_analysis(int analysis_id)
{
  Cerr << "\nError: no default definition of virtual synchronous_local_analysis"
       << "() function defined in ApplicationInterface\n." << std::endl;
  abort_handler(-1);
  return 0;
}


inline void ApplicationInterface::
broadcast_evaluation(const ParamResponsePair& pair)
{
  // match bcast_e()'s in serve_evaluations_{synch,asynch,peer}
  int fn_eval_id = pair.eval_id();
  parallelLib.bcast_e(fn_eval_id);
  MPIPackBuffer send_buffer(lenPRPairMessage);
  send_buffer << pair;

#ifdef MPI_DEBUG
  Cout << "broadcast_evaluation() for eval " << fn_eval_id
       << " with send_buffer size = " << send_buffer.size()
       << " and ActiveSet:\n" << pair.active_set() << std::endl;
#endif // MPI_DEBUG

  parallelLib.bcast_e(send_buffer);
}


//inline void ApplicationInterface::clear_bookkeeping()
//{ } // virtual function: default behavior does nothing

} // namespace Dakota

#endif
