/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#ifndef DAKOTA_ENVIRONMENT_H
#define DAKOTA_ENVIRONMENT_H

#include "dakota_data_types.hpp"
#include "MPIManager.hpp"
#include "ProgramOptions.hpp"
#include "OutputManager.hpp"
#include "ParallelLibrary.hpp"
#include "ProblemDescDB.hpp"
#include "DakotaIterator.hpp"
#include "StudyRuntime.hpp"
#include "UsageTracker.hpp"
#include <memory>

/// The primary namespace for DAKOTA

/** The Dakota namespace encapsulates the core classes of the DAKOTA
    framework and prevents name clashes with third-party libraries
    from methods and packages.  The C++ source files defining these
    core classes reside in Dakota/src as *.[ch]pp. */

namespace Dakota {

class BuildContext; // forward declaration; full type only needed in .cpp

/// Base class for the environment class hierarchy.

/** The Environment class is the base class for the class hierarchy
    providing the top level control in DAKOTA.  The environment is
    responsible for creating and managing iterators and models.  For
    memory efficiency and enhanced polymorphism, the environment
    hierarchy employs the "letter/envelope idiom" (see Coplien
    "Advanced C++", p. 133), for which the base class (Environment)
    serves as the envelope and one of the derived classes (selected in
    Environment::get_environment()) serves as the letter. */

class Environment
{
public:

  //
  //- Heading: Constructors, destructor, assignment operator
  //

  /// default constructor: empty envelope
  Environment();
  /// envelope constructor for ExecutableEnvironment letter
  Environment(int argc, char* argv[]);
  // envelope constructor for LibraryEnvironment letter
  Environment(ProgramOptions prog_opts);
  // envelope constructor for LibraryEnvironment letter
  Environment(MPI_Comm dakota_mpi_comm,
	      ProgramOptions prog_opts = ProgramOptions());
  /// envelope constructor for letter type identifed by String
  Environment(const String& env_type);
  /// copy constructor
  Environment(const Environment& env);

  /// destructor
  virtual ~Environment();

  /// assignment operator
  Environment operator=(const Environment& env);

  //
  //- Heading: Virtual functions
  //

  /// the run function for the environment: invoke the iterator(s) on
  /// the model(s).  Called from main.cpp.
  virtual void execute();

  //
  //- Heading: Member functions
  //

  /// Print status of check and return true if in a "check" mode, including
  /// version and help.  Return false if proceeding to a run mode.
  bool check() const;

  /// return mpiManager
  MPIManager& mpi_manager();
  /// return programOptions
  ProgramOptions& program_options();
  /// return outputManager
  OutputManager& output_manager();

  /// return parallelLib
  ParallelLibrary& parallel_library();
  /// return probDescDB
  ProblemDescDB& problem_description_db();

  /// return the final environment solution (variables)
  const Variables& variables_results() const;
  /// return the final environment solution (response)
  const Response&  response_results() const;

  /// allow environment clients to set Dakota exit behavior (throw vs. exit)
  void exit_mode(const String& mode = "exit");

protected:

  //
  //- Heading: Constructors
  //

  /// constructor initializes the base class part of default-constructed letters
  Environment(BaseConstructor);
  /// constructor initializes the base class part of executable letter classes
  Environment(BaseConstructor, int argc, char* argv[]);
  /// constructor initializes the base class part of library letter classes
  Environment(BaseConstructor, ProgramOptions prog_opts,
	      MPI_Comm dakota_mpi_comm = MPI_COMM_WORLD);

  //
  //- Heading: Member functions
  //

  // Acquire the input, whether from stdin or template processing and
  // perform any early input file-based redirects.
  void preprocess_inputs();

  /// parse inputs, callbacks, and optionally check and broadcast
  void parse(bool check_bcast_database = true,
	     DbCallbackFunctionPtr callback = NULL, void* callback_data = NULL);

  /// Instantiate topLevelIterator
  void construct();
  /// Deallocate parallel partitioning for topLevelIterator
  void destruct();

  // logic for triggering set_db_model_nodes() within construct()
  bool assign_model_pointer() const;

  //
  //- Heading: Data
  //

  // Note: pushing these down into derived class allows initializer list usage.
  // Alternative is to separate construction from initialization.

  MPIManager      mpiManager;     ///< the MPI manager instance
  ProgramOptions  programOptions; ///< the command line options manager
  OutputManager   outputManager;  ///< (tagged) output stream manager

  ParallelLibrary parallelLib; ///< the parallel library instance
  ProblemDescDB   probDescDB;  ///< the parser database instance
  StudyRuntime    studyRuntime; ///< shared execution runtime

  std::shared_ptr<Iterator> topLevelIterator;  ///< the top level (meta-)iterator

  /// tool for Dakota usage tracking (this is a thin wrapper class)
  UsageTracker usageTracker;

  /// Per-study DI build context (§3 of component_builder_contract.md); created
  /// before topLevelIterator in construct().  Declared last in this struct so
  /// it is destroyed FIRST when the Environment is destroyed — before
  /// topLevelIterator.  Cached objects survive because they hold
  /// shared_ptr<StudyServices>; after the context is gone, abort-time
  /// file_cleanup_all() no longer reaches them.
  std::unique_ptr<BuildContext> buildContext;

private:

  //
  //- Heading: Member functions
  //

  /// Used by the envelope to instantiate the correct letter class.
  std::shared_ptr<Environment> get_environment(const String& env_type);

  //
  //- Heading: Data
  //

  /// pointer to the letter (initialized only for the envelope)
  std::shared_ptr<Environment> environmentRep;
};


inline MPIManager& Environment::mpi_manager()
{ return (environmentRep) ? environmentRep->mpiManager : mpiManager; }


inline ProgramOptions& Environment::program_options()
{ return (environmentRep) ? environmentRep->programOptions : programOptions; }


inline OutputManager& Environment::output_manager()
{ return (environmentRep) ? environmentRep->outputManager : outputManager; }


inline ParallelLibrary& Environment::parallel_library()
{ return (environmentRep) ? environmentRep->parallelLib : parallelLib; }


inline ProblemDescDB& Environment::problem_description_db()
{ return (environmentRep) ? environmentRep->probDescDB : probDescDB; }


inline const Variables& Environment::variables_results() const
{
  return (environmentRep) ?
    *environmentRep->topLevelIterator->variables_results() :
    *topLevelIterator->variables_results();
}


inline const Response& Environment::response_results() const
{
  return (environmentRep) ?
    environmentRep->topLevelIterator->response_results() :
    topLevelIterator->response_results();
}


inline bool Environment::assign_model_pointer() const
{
  // meta-iterators may need to activate a default model spec
  if (probDescDB.get<unsigned short>("method.algorithm") & PARALLEL_BIT)

    /* MetaIterators now handle default Model spec within their ctors/init_comms
    return
      ( ( // ConcurrentMI:
         !probDescDB.get<const String>("method.sub_method_name").empty() &&
          probDescDB.get<const String>("method.sub_model_pointer").empty() )
     || ( // SeqHybridMI, CollabHybridMI:
	 !probDescDB.get<const StringArray>("method.hybrid.method_names").empty() &&
	  probDescDB.get<const StringArray>("method.hybrid.model_pointers").empty() )
     || ( // EmbedHybridMI:
	 !probDescDB.get<const String>("method.hybrid.global_method_name").empty() &&
	  probDescDB.get<const String>("method.hybrid.global_model_pointer").empty() )
     || (!probDescDB.get<const String>("method.hybrid.local_method_name").empty() &&
	  probDescDB.get<const String>("method.hybrid.local_model_pointer").empty()) );
    */

    return false;
  else // standard iterator requires setting of DB model nodes
    return true;
}

} // namespace Dakota

#endif
