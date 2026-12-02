/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

/** \file batch_readers.cpp
 *  Unit tests for StandardResultsFileReader and JSONResultsFileReader
 *  batch overloads with failure handling.
 */

#include "StandardResultsFileReader.hpp"
#include "JSONResultsFileReader.hpp"
#include "PRPMultiIndex.hpp"
#include "ParamResponsePair.hpp"
#include "DakotaActiveSet.hpp"
#include "DakotaResponse.hpp"
#include "DakotaVariables.hpp"
#include "DakotaVariablesEnums.hpp"
#include "SharedVariablesData.hpp"

#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace Dakota;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

/// Build a minimal Variables with one continuous variable (value = 0).
static std::shared_ptr<Variables> make_variables()
{
    SizetArray vc_totals(NUM_VC_TOTALS, 0);
    vc_totals[0] = 1; // one continuous design variable
    ShortShortPair view(MIXED_ALL, EMPTY_VIEW);
    SharedVariablesData svd(view, vc_totals);
    return Variables::temp_create(svd);
}

/// Build a Response with num_fns scalar function values, ASV all 1.
static Response make_response(size_t num_fns = 1)
{
    ActiveSet as(num_fns, 1);
    SharedResponseData srd(as);
    return Response(srd);
}

/// Build a PRPQueue of num_evals entries.
/// eval_ids are 1 .. num_evals.  All share the same Variables/Response shape.
static PRPQueue make_queue(int num_evals, size_t num_fns = 1)
{
    PRPQueue q;
    auto vars = make_variables();
    for (int i = 1; i <= num_evals; ++i) {
        Response resp = make_response(num_fns);
        ParamResponsePair prp(vars, "", resp, i);
        q.insert(prp);
    }
    return q;
}

/// Write text to a temp file and return its path as std::string.
static std::string write_temp_file(const std::string& content, const std::string& suffix = ".txt")
{
    static int counter = 0;
    ++counter;
    std::filesystem::path tmp =
        std::filesystem::temp_directory_path() /
        ("dakota_batch_test_" + std::to_string(counter) + suffix);
    std::ofstream f(tmp, std::ios::binary);
    f << content;
    f.close();
    return tmp.string();
}

// ---------------------------------------------------------------------------
// StandardResultsFileReader tests
// ---------------------------------------------------------------------------

// 3 evals: eval 2 reports "fail" in the middle.  Evals 1 and 3 should be
// in completion_set; eval 2 should be in failed_eval_ids.
TEST(batch_readers_text, fail_in_middle)
{
    // Unlabeled, one function value per eval.
    // '#' lines separate evals.
    std::string content =
        "1.5\n"
        "# eval 2\n"
        "fail\n"
        "# eval 3\n"
        "3.5\n";
    std::string path = write_temp_file(content);

    PRPQueue q = make_queue(3);
    IntSet completion_set, failed_eval_ids;

    StandardResultsFileReader reader(/*labeled=*/false);
    reader.read_results_file(q, path, /*batch_id=*/1, completion_set, failed_eval_ids);

    EXPECT_EQ(completion_set.size(), 2u);
    EXPECT_TRUE(completion_set.count(1));
    EXPECT_TRUE(completion_set.count(3));
    EXPECT_FALSE(completion_set.count(2));

    EXPECT_EQ(failed_eval_ids.size(), 1u);
    EXPECT_TRUE(failed_eval_ids.count(2));

    // Verify function values were actually read for successful evals.
    PRPQueueIter it1 = lookup_by_eval_id(q, 1);
    ASSERT_NE(it1, q.end());
    EXPECT_DOUBLE_EQ(it1->response().function_value(0), 1.5);

    PRPQueueIter it3 = lookup_by_eval_id(q, 3);
    ASSERT_NE(it3, q.end());
    EXPECT_DOUBLE_EQ(it3->response().function_value(0), 3.5);

    std::filesystem::remove(path);
}


// All evals fail: completion_set empty, failed_eval_ids has all ids.
TEST(batch_readers_text, all_fail)
{
    std::string content =
        "fail\n"
        "# eval 2\n"
        "fail\n";
    std::string path = write_temp_file(content);

    PRPQueue q = make_queue(2);
    IntSet completion_set, failed_eval_ids;

    StandardResultsFileReader reader(false);
    reader.read_results_file(q, path, 1, completion_set, failed_eval_ids);

    EXPECT_TRUE(completion_set.empty());
    EXPECT_EQ(failed_eval_ids.size(), 2u);
    EXPECT_TRUE(failed_eval_ids.count(1));
    EXPECT_TRUE(failed_eval_ids.count(2));

    std::filesystem::remove(path);
}


// Last eval line has no trailing newline.  Both evals should be read.
TEST(batch_readers_text, trailing_line_no_newline)
{
    // Write bytes directly so there is definitely no trailing newline.
    std::string content = "1.5\n# eval 2\n3.5"; // no trailing newline
    std::string path = write_temp_file(content);

    PRPQueue q = make_queue(2);
    IntSet completion_set, failed_eval_ids;

    StandardResultsFileReader reader(false);
    reader.read_results_file(q, path, 1, completion_set, failed_eval_ids);

    EXPECT_EQ(completion_set.size(), 2u);
    EXPECT_TRUE(completion_set.count(1));
    EXPECT_TRUE(completion_set.count(2));
    EXPECT_TRUE(failed_eval_ids.empty());

    PRPQueueIter it2 = lookup_by_eval_id(q, 2);
    ASSERT_NE(it2, q.end());
    EXPECT_DOUBLE_EQ(it2->response().function_value(0), 3.5);

    std::filesystem::remove(path);
}


// Case-insensitive "Fail" string should also be detected as failure.
TEST(batch_readers_text, fail_case_insensitive)
{
    std::string content = "Fail\n# eval 2\n2.0\n";
    std::string path = write_temp_file(content);

    PRPQueue q = make_queue(2);
    IntSet completion_set, failed_eval_ids;

    StandardResultsFileReader reader(false);
    reader.read_results_file(q, path, 1, completion_set, failed_eval_ids);

    EXPECT_EQ(completion_set.size(), 1u);
    EXPECT_TRUE(completion_set.count(2));
    EXPECT_EQ(failed_eval_ids.size(), 1u);
    EXPECT_TRUE(failed_eval_ids.count(1));

    std::filesystem::remove(path);
}


// ---------------------------------------------------------------------------
// JSONResultsFileReader tests
// ---------------------------------------------------------------------------

// 3 evals: eval 2 has "fail": true.  Evals 1 and 3 complete normally.
TEST(batch_readers_json, fail_in_middle)
{
    std::string content =
        "[\n"
        "  {\"functions\": {\"f1\": 1.5}},\n"
        "  {\"fail\": true},\n"
        "  {\"functions\": {\"f1\": 3.5}}\n"
        "]\n";
    std::string path = write_temp_file(content, ".json");

    // SharedResponseData(ActiveSet(1,1)) generates default label "f1",
    // which matches {"functions": {"f1": ...}} in the JSON file.
    PRPQueue q = make_queue(3);

    IntSet completion_set, failed_eval_ids;
    JSONResultsFileReader reader(/*labeled=*/false);
    reader.read_results_file(q, path, 1, completion_set, failed_eval_ids);

    EXPECT_EQ(completion_set.size(), 2u);
    EXPECT_TRUE(completion_set.count(1));
    EXPECT_TRUE(completion_set.count(3));
    EXPECT_EQ(failed_eval_ids.size(), 1u);
    EXPECT_TRUE(failed_eval_ids.count(2));

    PRPQueueIter it1 = lookup_by_eval_id(q, 1);
    ASSERT_NE(it1, q.end());
    EXPECT_DOUBLE_EQ(it1->response().function_value(0), 1.5);

    PRPQueueIter it3 = lookup_by_eval_id(q, 3);
    ASSERT_NE(it3, q.end());
    EXPECT_DOUBLE_EQ(it3->response().function_value(0), 3.5);

    std::filesystem::remove(path);
}


// All evals fail in JSON format.
TEST(batch_readers_json, all_fail)
{
    std::string content =
        "[\n"
        "  {\"fail\": true},\n"
        "  {\"fail\": true}\n"
        "]\n";
    std::string path = write_temp_file(content, ".json");

    PRPQueue q = make_queue(2);
    IntSet completion_set, failed_eval_ids;

    JSONResultsFileReader reader(false);
    reader.read_results_file(q, path, 1, completion_set, failed_eval_ids);

    EXPECT_TRUE(completion_set.empty());
    EXPECT_EQ(failed_eval_ids.size(), 2u);
    EXPECT_TRUE(failed_eval_ids.count(1));
    EXPECT_TRUE(failed_eval_ids.count(2));

    std::filesystem::remove(path);
}


int main(int argc, char **argv)
{
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
