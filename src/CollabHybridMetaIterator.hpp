/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#ifndef COLLAB_HYBRID_META_ITERATOR_H
#define COLLAB_HYBRID_META_ITERATOR_H

#include "MetaIterator.hpp"


namespace Dakota {


/// Meta-iterator for hybrid iteration using multiple collaborating
/// optimization and nonlinear least squares methods.

/** This meta-iterator has two approaches to hybrid iteration: (1)
    agent-based using the ABO framework; (2) nonagent-based using the
    HOPSPACK framework. */

class CollabHybridMetaIterator: public MetaIterator
{
public:

  //
  //- Heading: Constructors and destructor
  //

  /// standard constructor
  CollabHybridMetaIterator(ProblemDescDB& problem_db, ParallelLibrary& parallel_lib);
  /// alternate constructor
  CollabHybridMetaIterator(ProblemDescDB& problem_db, ParallelLibrary& parallel_lib,  std::shared_ptr<Model> model);
  /// DI constructor using method IR plus injected sub-iterators
  CollabHybridMetaIterator(const IRStore& method_store,
                           std::vector<std::shared_ptr<Iterator>> sub_iterators,
                           std::shared_ptr<StudyServices> services);
  /// DI constructor for the name form: sub-iterators built from method_name_list in the IR
  CollabHybridMetaIterator(const IRStore& method_store,
                           std::vector<std::shared_ptr<Model>> models,
                           std::shared_ptr<StudyServices> services);
  /// destructor
  ~CollabHybridMetaIterator() override;

protected:

  //
  //- Heading: Member functions
  //

  /// Performs the collaborative hybrid iteration
  void core_run() override;

  void derived_init_communicators(ParLevLIter pl_iter) override;
  void derived_set_communicators(ParLevLIter pl_iter) override;
  void derived_free_communicators(ParLevLIter pl_iter) override;

  IntIntPair estimate_partition_bounds() override;

  /// return the final solution from the collaborative iteration (variables)
  std::shared_ptr<Variables> variables_results() override;
  std::shared_ptr<const Variables> variables_results() const override;
  /// return the final solution from the collaborative iteration (response)
  const Response&  response_results() const override;

private:

  //
  //- Heading: Data members
  //

  String hybridCollabType; ///< abo or hops

  /// the list of method pointer or method name identifiers
  StringArray methodStrings;
  /// the list of model pointer identifiers for method identification by name
  StringArray modelStrings;

  /// use of lightweight Iterator construction by name
  bool lightwtMethodCtor;
  /// use of constructor that enforces use of a single passed Model
  bool singlePassedModel;

  /// the set of iterators, one for each entry in methodStrings
  std::vector<std::shared_ptr<Iterator>> selectedIterators;
  /// the set of models, one for each iterator
  std::vector<std::shared_ptr<Model>> selectedModels;

  // In this hybrid, the best results are not just the final results of the
  // final iterator (they must be captured independently of the iterators)

  std::shared_ptr<Variables> bestVariables; ///< best variables found in collaborative iteration
  Response  bestResponse;  ///< best response  found in collaborative iteration
};

inline std::shared_ptr<Variables> CollabHybridMetaIterator::variables_results()
{ return bestVariables; }

inline std::shared_ptr<const Variables> CollabHybridMetaIterator::variables_results() const
{ return bestVariables; }



inline const Response& CollabHybridMetaIterator::response_results() const
{ return bestResponse; }

} // namespace Dakota

#endif
