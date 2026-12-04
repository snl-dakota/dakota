/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

/// @file build_context.cpp
/// Unit tests for BuildContext and the ProblemDescDB IR accessor methods
/// introduced in DP-1421 (see docs/dev/design/di_construction/builder_contract.md
/// §2–§6, §10).
///
/// Each gtest covers one numbered topic from the design document §10 "Unit tests".

#include "BuildContext.hpp"
#include "IRBlockRef.hpp"
#include "ProblemDescDB.hpp"
#include "StudyServices.hpp"
#include "SysCallApplicInterface.hpp"
#include "interface_utils.hpp"
#include "dakota_global_defs.hpp"

#ifndef _WIN32
#  include "ForkApplicInterface.hpp"
#else
#  include "SpawnApplicInterface.hpp"
#endif

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cstdlib>   // setenv / unsetenv
#include <memory>
#include <stdexcept>
#include <string>

using json = nlohmann::json;

namespace Dakota {
namespace {

// ---------------------------------------------------------------------------
// Helpers: JSON builders for interface blocks
// ---------------------------------------------------------------------------

/// System interface block JSON.
json sys_block(const std::string& id)
{
  json j = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"system", json::object()}}}
    }}
  };
  if (!id.empty()) j["id_interface"] = id;
  return j;
}

/// Fork interface block JSON.
json fork_block(const std::string& id)
{
  json j = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"fork", json::object()}}}
    }}
  };
  if (!id.empty()) j["id_interface"] = id;
  return j;
}

/// MATLAB interface block JSON (always disabled in this build; used for
/// the "not enabled" test).
json matlab_block(const std::string& id)
{
  json j = {
    {"analysis_drivers", {
      {"drivers", {"text_book"}},
      {"interface_type", {{"matlab", json::object()}}}
    }}
  };
  if (!id.empty()) j["id_interface"] = id;
  return j;
}

// ---------------------------------------------------------------------------
// Helper: build a minimal study JSON
//
// Includes method (sampling "M1" → model "MODEL1") and model (single,
// interface_pointer = iface_ptr).  Empty variables and responses arrays
// provide stubs for set_db_list_nodes' cascade.  The caller supplies the
// interface array and may override which interface the model points to.
// ---------------------------------------------------------------------------

// Takes a vector rather than a json so that a one-element list stays a
// list: with nlohmann::json, `{x}` for a single json x is a copy of x, not
// an array.
json make_study(const std::vector<json>& interfaces,
                const std::string& iface_ptr = "",
                const std::string& method_output = "")
{
  // Default: model points to the id of the first interface block.
  std::string ptr = iface_ptr;
  if (ptr.empty() && !interfaces.empty())
    ptr = interfaces[0].value("id_interface", std::string{});

  json sampling = {
    {"id_method",      "M1"},
    {"model_pointer",  "MODEL1"},
    {"samples",        1},
    {"seed",           1234}
  };
  if (!method_output.empty())
    sampling["output"] = {{method_output, json::object()}};  // e.g. {"verbose": {}}

  return {
    {"method", json::array({ {{"sampling", sampling}} })},
    {"model", {{{"single", {
      {"id_model",          "MODEL1"},
      {"interface_pointer", ptr}
    }}}}},
    {"variables", { json::object() }},
    {"interface", json(interfaces)},
    {"responses",  { json::object() }}
  };
}

// ---------------------------------------------------------------------------
// Fixture: initialises WorkdirHelper (via the default StudyServices ctor)
// and provides a ParallelLibrary + OutputManager for BuildContext.
// ---------------------------------------------------------------------------

struct Fixture {
  Fixture() : services(std::make_shared<StudyServices>()) {}

  std::shared_ptr<StudyServices> services;
  ParallelLibrary&  parallel_lib() const { return *services->parallel_library_ptr(); }
  OutputManager&    output_mgr()   const { return *services->output_manager_ptr();   }
};

// ===========================================================================
// TEST 1 (§10): ProblemDescDB IR accessors
//   • ir_block by id returns the right index
//   • empty id with a single block returns 0
//   • unknown id throws BuildError whose what() contains the block type name and id
//   • ir_pointer follows "interface_pointer" from a model block
//   • ir_store(ref) returns the store whose "id" matches
// ===========================================================================

TEST(BuildContextTests, ProblemDescDBAccessors)
{
  // (a) ir_block by id returns the right index
  {
    ProblemDescDB db(1, 0);
    db.enable_json_input({{"interface", {sys_block("I1"), sys_block("I2")}}});

    const IRBlockRef ref1 = db.ir_block(IRBlockType::Interface, "I1");
    EXPECT_EQ(ref1.type,  IRBlockType::Interface);
    EXPECT_EQ(ref1.index, size_t{0});

    const IRBlockRef ref2 = db.ir_block(IRBlockType::Interface, "I2");
    EXPECT_EQ(ref2.type,  IRBlockType::Interface);
    EXPECT_EQ(ref2.index, size_t{1});
  }

  // (b) empty id with a single block (no id on the block) returns 0
  {
    ProblemDescDB db(1, 0);
    // sys_block("") omits id_interface so the block has no id
    db.enable_json_input({{"interface", json::array({sys_block("")})}});

    const IRBlockRef ref = db.ir_block(IRBlockType::Interface, "");
    EXPECT_EQ(ref.type,  IRBlockType::Interface);
    EXPECT_EQ(ref.index, size_t{0});
  }

  // (c) unknown id throws BuildError whose what() contains the block type
  //     name ("interface") and the requested id ("NOEXIST")
  {
    ProblemDescDB db(1, 0);
    db.enable_json_input({{"interface", json::array({sys_block("I1")})}});

    bool threw = false;
    try {
      db.ir_block(IRBlockType::Interface, "NOEXIST");
    } catch (const BuildError& e) {
      threw = true;
      const std::string msg(e.what());
      EXPECT_NE(msg.find("interface"), std::string::npos)
        << "BuildError should name the block type; got: " << msg;
      EXPECT_NE(msg.find("NOEXIST"), std::string::npos)
        << "BuildError should name the requested id; got: " << msg;
    }
    EXPECT_TRUE(threw) << "ir_block with unknown id should throw BuildError";
  }

  // (d) ir_store(ref) returns the store whose "id" matches
  {
    ProblemDescDB db(1, 0);
    db.enable_json_input({{"interface", {sys_block("I1"), sys_block("I2")}}});

    const IRBlockRef ref2 = db.ir_block(IRBlockType::Interface, "I2");
    const IRStore& store  = db.ir_store(ref2);
    ASSERT_TRUE(store.contains("id"));
    EXPECT_EQ(store.get<String>("id"), String("I2"));
  }

  // (e) ir_pointer follows "interface_pointer" from a model block
  {
    ProblemDescDB db(1, 0);
    db.enable_json_input({
      {"model", {{{"single", {
        {"id_model",          "MODEL1"},
        {"interface_pointer", "I1"}
      }}}}},
      {"interface",  {sys_block("I1"), sys_block("I2")}},
      {"variables",  {json::object()}},
      {"responses",  {json::object()}}
    });

    const IRBlockRef model_ref = db.ir_block(IRBlockType::Model, "MODEL1");
    const IRBlockRef iface_ref =
      db.ir_pointer(model_ref, "interface_pointer", IRBlockType::Interface);

    EXPECT_EQ(iface_ref.type,  IRBlockType::Interface);
    EXPECT_EQ(iface_ref.index, size_t{0});   // "I1" is at index 0
  }
}

// ===========================================================================
// TEST 2 (§10): Sharing by id
//   • ctx.get_interface(ref) twice → same pointer
//   • two different refs → different objects
// System interfaces are used so the builder path is exercised.
// ===========================================================================

TEST(BuildContextTests, SharingByIdReturnsSameObject)
{
  Fixture fix;

  ProblemDescDB db(1, 0);
  db.enable_json_input(make_study({sys_block("SYS1"), sys_block("SYS2")}));
  db.set_db_list_nodes("M1");

  BuildContext ctx(db, fix.parallel_lib(), fix.output_mgr());

  const IRBlockRef ref1 = db.ir_block(IRBlockType::Interface, "SYS1");
  const IRBlockRef ref2 = db.ir_block(IRBlockType::Interface, "SYS2");

  auto a = ctx.get_interface(ref1);
  auto b = ctx.get_interface(ref1);  // second call, same ref
  ASSERT_TRUE(a) << "get_interface should return non-null";
  ASSERT_TRUE(b) << "get_interface should return non-null on second call";
  EXPECT_EQ(a.get(), b.get())
    << "Same ref called twice must return the same cached object";

  auto c = ctx.get_interface(ref2);
  ASSERT_TRUE(c) << "get_interface for a second ref should return non-null";
  EXPECT_NE(a.get(), c.get())
    << "Different refs must return different objects";
}

// ===========================================================================
// TEST 3 (§10): System interface built via IRStore ctor (strict mode on)
//   • DAKOTA_DI_STRICT=1
//   • get_interface on a system interface succeeds (no legacy path taken)
//   • result is a SysCallApplicInterface
//   • interface_id() matches the JSON id
//
//   • output level comes from the active method (TRANSITION, design §7)
// ===========================================================================

TEST(BuildContextTests, SystemInterfaceBuiltViaIRStoreCtorInStrictMode)
{
  Fixture fix;

  ProblemDescDB db(1, 0);
  db.enable_json_input(make_study({sys_block("SYS1")}, "", "verbose"));
  db.set_db_list_nodes("M1");

  // BuildContext reads DAKOTA_DI_STRICT in its constructor.
  setenv("DAKOTA_DI_STRICT", "1", 1);
  BuildContext ctx(db, fix.parallel_lib(), fix.output_mgr());
  unsetenv("DAKOTA_DI_STRICT");   // env unset; ctx.strictMode is already set

  EXPECT_TRUE(ctx.strict()) << "BuildContext should be in strict mode";

  const IRBlockRef ref = db.ir_block(IRBlockType::Interface, "SYS1");
  std::shared_ptr<Interface> iface;
  ASSERT_NO_THROW(iface = ctx.get_interface(ref))
    << "System interface should build without error even in strict mode";

  ASSERT_TRUE(iface) << "get_interface should return a non-null object";
  EXPECT_TRUE(std::dynamic_pointer_cast<SysCallApplicInterface>(iface))
    << "Result should be a SysCallApplicInterface (IRStore-ctor path)";
  EXPECT_EQ(iface->interface_id(), String("SYS1"))
    << "interface_id() should match the JSON id";
#ifndef DEBUG  // Interface forces DEBUG_OUTPUT in DEBUG builds
  EXPECT_EQ(iface->output_level(), VERBOSE_OUTPUT)
    << "output level should come from the active method's 'output'";
#endif
}

// ===========================================================================
// TEST 4 (§10): Strict mode on legacy fork
//   • DAKOTA_DI_STRICT=1
//   • get_interface on a fork interface throws BuildError
//   • message contains "strict mode" and the interface id
// ===========================================================================

TEST(BuildContextTests, StrictModeLegacyForkThrowsBuildError)
{
  Fixture fix;

  ProblemDescDB db(1, 0);
  // Model → FORK1; set_db_list_nodes will position interface cursor at index 0
  db.enable_json_input(make_study({fork_block("FORK1")}));
  db.set_db_list_nodes("M1");

  setenv("DAKOTA_DI_STRICT", "1", 1);
  BuildContext ctx(db, fix.parallel_lib(), fix.output_mgr());
  unsetenv("DAKOTA_DI_STRICT");

  const IRBlockRef ref = db.ir_block(IRBlockType::Interface, "FORK1");

  bool threw = false;
  try {
    ctx.get_interface(ref);
  } catch (const BuildError& e) {
    threw = true;
    const std::string msg(e.what());
    EXPECT_NE(msg.find("strict mode"), std::string::npos)
      << "BuildError should mention 'strict mode'; got: " << msg;
    EXPECT_NE(msg.find("FORK1"), std::string::npos)
      << "BuildError should mention the interface id 'FORK1'; got: " << msg;
  }
  EXPECT_TRUE(threw) << "get_interface on fork in strict mode should throw BuildError";
}

// ===========================================================================
// TEST 5 (§10): Mixing builder and legacy in one context (strict off)
//   • get_interface for SYS1  → SysCallApplicInterface (non-null, builder path)
//   • get_interface for FORK1 → Fork/SpawnApplicInterface (non-null, legacy path)
//
// Study layout: interface[0]=SYS1 (system), interface[1]=FORK1 (fork).
// Model points to FORK1 so the interface cursor lands at index 1 after
// set_db_list_nodes; the debug assertion in legacy_db_ctor requires this.
// ===========================================================================

TEST(BuildContextTests, MixingBuilderAndLegacyInOneContext)
{
  Fixture fix;

  ProblemDescDB db(1, 0);
  db.enable_json_input(
    make_study({sys_block("SYS1"), fork_block("FORK1")},
               /*iface_ptr=*/"FORK1"));   // model → FORK1 (index 1)
  db.set_db_list_nodes("M1");             // interface cursor → index 1

  BuildContext ctx(db, fix.parallel_lib(), fix.output_mgr());

  const IRBlockRef sys_ref  = db.ir_block(IRBlockType::Interface, "SYS1");
  const IRBlockRef fork_ref = db.ir_block(IRBlockType::Interface, "FORK1");

  // Builder path (system): no cursor check, no note_legacy call
  std::shared_ptr<Interface> sys_iface;
  ASSERT_NO_THROW(sys_iface = ctx.get_interface(sys_ref));
  ASSERT_TRUE(sys_iface) << "System interface should be non-null";
  EXPECT_TRUE(std::dynamic_pointer_cast<SysCallApplicInterface>(sys_iface))
    << "System result should be SysCallApplicInterface";

  // Legacy path (fork): cursor at index 1 satisfies debug assertion
  std::shared_ptr<Interface> fork_iface;
  ASSERT_NO_THROW(fork_iface = ctx.get_interface(fork_ref));
  ASSERT_TRUE(fork_iface) << "Fork interface should be non-null";
#ifndef _WIN32
  EXPECT_TRUE(std::dynamic_pointer_cast<ForkApplicInterface>(fork_iface))
    << "Fork result should be ForkApplicInterface";
#else
  EXPECT_TRUE(std::dynamic_pointer_cast<SpawnApplicInterface>(fork_iface))
    << "Fork result should be SpawnApplicInterface";
#endif
}

// ===========================================================================
// TEST 6 (§10): Recursive builds through BuildContext, and cycle detection
//
// Interfaces have no interface dependencies of their own, so these tests
// install a test-only builder for FORK_INTERFACE through the registry's test
// hook (InterfaceRegistry::replace_entry). The test builder requests another
// interface through ctx.get_interface(), as a real builder requests its
// dependencies.
// ===========================================================================

TEST(BuildContextTests, RecursiveBuildThroughContextUsesCache)
{
  Fixture fix;

  ProblemDescDB db(1, 0);
  db.enable_json_input(make_study({fork_block("OUTER"), sys_block("INNER")}));
  db.set_db_list_nodes("M1");

  BuildContext ctx(db, fix.parallel_lib(), fix.output_mgr());
  const IRBlockRef outer_ref = db.ir_block(IRBlockType::Interface, "OUTER");
  const IRBlockRef inner_ref = db.ir_block(IRBlockType::Interface, "INNER");

  // Build INNER first so the recursive request must hit the cache.
  auto inner = ctx.get_interface(inner_ref);
  ASSERT_TRUE(inner);

  std::shared_ptr<Interface> seen_by_builder;
  ctx.interface_registry().replace_entry(FORK_INTERFACE,
    [&](BuildContext& c, IRBlockRef) -> std::shared_ptr<Interface> {
      seen_by_builder = c.get_interface(inner_ref);   // recursive build
      return std::make_shared<SysCallApplicInterface>(
        c.store(outer_ref), c.services());
    });

  auto outer = ctx.get_interface(outer_ref);
  ASSERT_TRUE(outer);
  EXPECT_EQ(seen_by_builder.get(), inner.get())
    << "A dependency requested through the context should be the cached object";
  EXPECT_EQ(ctx.get_interface(outer_ref).get(), outer.get())
    << "The recursively built object should itself be cached";
}

TEST(BuildContextTests, PointerCycleThrowsBuildError)
{
  Fixture fix;

  ProblemDescDB db(1, 0);
  db.enable_json_input(make_study({fork_block("LOOP")}));
  db.set_db_list_nodes("M1");

  BuildContext ctx(db, fix.parallel_lib(), fix.output_mgr());
  const IRBlockRef loop_ref = db.ir_block(IRBlockType::Interface, "LOOP");

  // A builder that depends on itself.
  ctx.interface_registry().replace_entry(FORK_INTERFACE,
    [&](BuildContext& c, IRBlockRef ref) -> std::shared_ptr<Interface> {
      return c.get_interface(ref);
    });

  bool threw = false;
  try {
    ctx.get_interface(loop_ref);
  } catch (const BuildError& e) {
    threw = true;
    const std::string msg(e.what());
    EXPECT_NE(msg.find("cycle"), std::string::npos) << msg;
    EXPECT_NE(msg.find("LOOP"), std::string::npos) << msg;
  }
  EXPECT_TRUE(threw) << "A self-dependent build should throw BuildError";

  // The failed build must not leave the ref marked in progress or cached.
  ctx.interface_registry().replace_entry(FORK_INTERFACE,
    [&](BuildContext& c, IRBlockRef ref) -> std::shared_ptr<Interface> {
      return std::make_shared<SysCallApplicInterface>(c.store(ref), c.services());
    });
  EXPECT_NO_THROW(ctx.get_interface(loop_ref));
}

// ===========================================================================
// TEST 7 (§10): Disabled interface type throws BuildError
//   • DAKOTA_MATLAB is OFF in this build (CMakeCache.txt: DAKOTA_MATLAB=OFF)
//   • get_interface on a matlab interface block throws BuildError
//   • message contains the original "not enabled in this Dakota executable"
//     wording and the interface id
// ===========================================================================

TEST(BuildContextTests, DisabledInterfaceTypeThrowsBuildError)
{
#ifdef DAKOTA_MATLAB
  GTEST_SKIP() << "DAKOTA_MATLAB is enabled in this build; "
                  "cannot test the 'not enabled' error path for MATLAB.";
#endif

  Fixture fix;

  // No need to call set_db_list_nodes: the MATLAB registry entry throws
  // before any method/model cursor is needed.
  ProblemDescDB db(1, 0);
  db.enable_json_input({{"interface", json::array({matlab_block("MAT1")})}});

  BuildContext ctx(db, fix.parallel_lib(), fix.output_mgr());

  const IRBlockRef ref = db.ir_block(IRBlockType::Interface, "MAT1");

  bool threw = false;
  try {
    ctx.get_interface(ref);
  } catch (const BuildError& e) {
    threw = true;
    const std::string msg(e.what());
    EXPECT_NE(msg.find("not enabled"), std::string::npos)
      << "BuildError should mention 'not enabled'; got: " << msg;
    EXPECT_NE(msg.find("MAT1"), std::string::npos)
      << "BuildError should name the interface id 'MAT1'; got: " << msg;
  }
  EXPECT_TRUE(threw)
    << "get_interface on a disabled (MATLAB) interface type should throw BuildError";
}

} // namespace
} // namespace Dakota

int main(int argc, char** argv)
{
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
