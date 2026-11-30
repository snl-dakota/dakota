/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#pragma once

#include <memory>
#include "PRPMultiIndex.hpp"

namespace Dakota {

class Response;

class ResultsFileReader {
    public:
	/// Get a pointer to an appropriate derived class of ResultsfileReader
        static std::unique_ptr<ResultsFileReader> get_reader(unsigned short results_file_format, bool labeled);

	/// Virtual destructor: readers are owned and deleted via base-class pointers
        virtual ~ResultsFileReader() = default;

	/// Read results for a single evaluation
        virtual void read_results_file(Response& response, const std::filesystem::path &results_path, const int id) const = 0;
	/// Read results for a batch of evaluations.
	/// Successful eval ids are inserted into completion_set.
	/// Evals whose results report failure (FunctionEvalFailure) have their
	/// ids inserted into failed_eval_ids and are NOT inserted into
	/// completion_set.  Format/parse errors (FileReadException) still throw.
        virtual void read_results_file(PRPQueue& prp_queue, const std::string &results_path,
                                       const int batch_id, IntSet& completion_set,
                                       IntSet& failed_eval_ids) const = 0;

    protected:
	/// Hidden constructor; the static get_reader function should be used.
        ResultsFileReader(bool labeled);

        /// Expect labeled (dakota format) results file
        bool labeledFlag;
};


}
