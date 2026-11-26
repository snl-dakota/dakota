/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#include "StandardResultsFileReader.hpp"

namespace Dakota {

StandardResultsFileReader::StandardResultsFileReader(bool labeled) : ResultsFileReader(labeled) {}

void StandardResultsFileReader::read_results_file(Response& response, const std::filesystem::path &results_path, const int id) const {
  std::ifstream recovery_stream(results_path);
    if (!recovery_stream) {
        Cerr << "\nError: cannot open results file " << results_path
	    << " for evaluation " << std::to_string(id) << std::endl;
        abort_handler(INTERFACE_ERROR); // will clean up files unless file_save was specified
    }
    try {
        response.read(recovery_stream, labeledFlag);
    }
    catch(const FileReadException& fr_except) {
        throw FileReadException("Error(s) encountered reading results file " + 
            results_path.string() + " for Evaluation " + 
            std::to_string(id) + ":\n" + fr_except.what()); 
    }
}

void StandardResultsFileReader::read_results_file(PRPQueue& prp_queue, const std::string &results_path,
        const int batch_id, IntSet &completion_set, IntSet& failed_eval_ids) const {
  std::ifstream results_file(results_path);
    if (!results_file) {
        Cerr << "\nError: cannot open results file " << results_path <<
            " for batch " << std::to_string(batch_id) << std::endl;
            abort_handler(INTERFACE_ERROR); // will clean up files unless file_save was specified
    }
    Response response;
    for(auto & pair : prp_queue) {
        std::stringstream eval_ss;
        // Accumulate lines for one eval, stopping at a '#' separator or EOF.
        // A '#' at the start of a line is the eval separator; leading '#' lines
        // before any data are skipped.  We process a line even when eofbit is
        // set so that a final line without a trailing newline is not dropped
        // (bug fix: previously the eof check preceded line processing).
        while(true) {
            String eval_buffer;
            std::getline(results_file, eval_buffer);
            bool at_eof = results_file.eof();
            if(!eval_buffer.empty() && eval_buffer[0] == '#') {
                if(eval_ss.str().empty()) {
                    if(at_eof) break; else continue;
                } else {
                    break; // end of this eval's section
                }
            } else {
                // Append non-separator line (even when at_eof — it has content)
                eval_ss << eval_buffer << "\n";
            }
            if(at_eof)
                break;
        }
        response = pair.response();
        // the read operation errors out for improperly formatted data
        try {
            response.read(eval_ss, labeledFlag);
        }
        catch(const FunctionEvalFailure &) {
            // Record this eval as failed; keep reading remaining evals.
            failed_eval_ids.insert(pair.eval_id());
            continue;
        }
        catch(const FileReadException& fr_except) {
            throw FileReadException("Error(s) encountered reading batch results file " +
                    results_path + " for Evaluation " + std::to_string(pair.eval_id())
                    + ":\n" + fr_except.what());
        }
        completion_set.insert(pair.eval_id());
    }
  results_file.close();
}

}
