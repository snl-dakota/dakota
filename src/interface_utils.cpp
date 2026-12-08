/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#include "interface_utils.hpp"
#include "BuildContext.hpp"
#include "DakotaInterface.hpp"
#include "ParallelLibrary.hpp"
#include "ProblemDescDB.hpp"
#include "DakotaVariables.hpp"
#include "DakotaResponse.hpp"
#include "interface_builders.hpp"

#include "SysCallApplicInterface.hpp"
#include "ApplicationInterface.hpp"

#if defined(HAVE_SYS_WAIT_H) && defined(HAVE_UNISTD_H)
#include "ForkApplicInterface.hpp"
#elif defined(_WIN32) // or _MSC_VER (native MSVS compilers)
#include "SpawnApplicInterface.hpp"
#endif // HAVE_SYS_WAIT_H, HAVE_UNISTD_H

// Direct interfaces
#ifdef DAKOTA_GRID
#include "GridApplicInterface.hpp"
#endif // DAKOTA_GRID
#ifdef DAKOTA_MATLAB
#include "MatlabInterface.hpp"
#endif // DAKOTA_MATLAB
#ifdef DAKOTA_PYBIND11
#include "Pybind11Interface.hpp"
#endif // DAKOTA_PYBIND11
#ifdef DAKOTA_SCILAB
#include "ScilabInterface.hpp"
#endif // DAKOTA_SCILAB
#include "TestDriverInterface.hpp"
#include "PluginInterface.hpp"

#include "ApproximationInterface.hpp"


namespace Dakota {
    namespace InterfaceUtils {

        void bind_to_model(Interface& iface, const Variables& vars,
                           const Response& response)
        {
          // ApplicationInterface.hpp is included above; this is the only cast site.
          if (auto* app = dynamic_cast<ApplicationInterface*>(&iface))
            app->bind_algebraic_mappings(vars, response);
        }

        // Derived class factory (legacy path: no BuildContext, used when
        // Interface::get_interface() finds no registered BuildContext).
        std::shared_ptr<Interface> get_interface(ProblemDescDB& problem_db, ParallelLibrary& parallel_lib)
        {
          const unsigned short interface_type = problem_db.get<unsigned short>("interface.type");

          // In the case where a derived interface type has been selected for managing
          // analysis_drivers, then this determines the instantiation and any
          // algebraic mappings are recorded (and later bound) by ApplicationInterface.
          if (interface_type == SYSTEM_INTERFACE)
            return std::make_shared<SysCallApplicInterface>(problem_db, parallel_lib);
          else if (interface_type == FORK_INTERFACE) {
#if defined(HAVE_SYS_WAIT_H) && defined(HAVE_UNISTD_H) // includes CYGWIN/MINGW
            return std::make_shared<ForkApplicInterface>(problem_db, parallel_lib);
#elif defined(_WIN32) // or _MSC_VER (native MSVS compilers)
            return std::make_shared<SpawnApplicInterface>(problem_db, parallel_lib);
#else
            Cerr << "Fork interface requested, but not enabled in this Dakota "
                 << "executable." << std::endl;
            return std::shared_ptr<Interface>();
#endif
          }

          else if (interface_type == TEST_INTERFACE)
            return std::make_shared<TestDriverInterface>(problem_db, parallel_lib);
          // Note: in the case of a plug-in direct interface, this object gets replaced
          // using Interface::assign_rep().  Error checking in DirectApplicInterface::
          // derived_map_ac() should catch if this replacement fails to occur properly.

          else if (interface_type == PLUGIN_INTERFACE)
            return std::make_shared<PluginInterface>(problem_db, parallel_lib);

#ifdef DAKOTA_GRID
          else if (interface_type == GRID_INTERFACE)
            return std::make_shared<GridApplicInterface>(problem_db, parallel_lib);
#endif

          else if (interface_type == MATLAB_INTERFACE) {
#ifdef DAKOTA_MATLAB
            return std::make_shared<MatlabInterface>(problem_db, parallel_lib);
#else
            Cerr << "Direct Matlab interface requested, but not enabled in this "
                 << "Dakota executable." << std::endl;
            return std::shared_ptr<Interface>();
#endif
          }

          else if (interface_type == PYTHON_INTERFACE) {
#ifdef DAKOTA_PYBIND11
            return std::make_shared<Pybind11Interface>(problem_db, parallel_lib);
#else
            Cerr << "Python interface requested, but not enabled in this "
                 << "Dakota executable." << std::endl;
            return std::shared_ptr<Interface>();
#endif
          }

          else if (interface_type == SCILAB_INTERFACE) {
#ifdef DAKOTA_SCILAB
            return std::make_shared<ScilabInterface>(problem_db, parallel_lib);
#else
            Cerr << "Direct Scilab interface requested, but not enabled in this "
                 << "Dakota executable." << std::endl;
            return std::shared_ptr<Interface>();
#endif
          }

          // Should not be needed since ApproximationInterface is plugged-in from
          // DataFitSurrModel using Interface::assign_rep().
          //else if (interface_type == APPROX_INTERFACE)
          //  return std::make_shared<ApproximationInterface>(problem_db, num_acv, num_fns);

          // If the interface type is empty (e.g., from default interface materialization
          // in ProblemDescDB::check_input()), then ApplicationInterface used.
          // AMPL-only interfaces (algebraic_mappings with no driver) also land
          // here; they are expected, so no warning.
          else if (interface_type == DEFAULT_INTERFACE) {
            if (problem_db.get<const String>("interface.algebraic_mappings").empty())
              Cerr << "Warning: empty interface type in Interface::get_interface()."
                   << std::endl;
            return std::make_shared<ApplicationInterface>(problem_db, parallel_lib);
          }

          else {
            Cerr << "Invalid interface: " << interface_enum_to_string(interface_type)
                 << std::endl;
          }

          return std::shared_ptr<Interface>();
        }
    }


    // ---------------------------------------------------------------------------
    // InterfaceRegistryErrorPolicy
    // ---------------------------------------------------------------------------

    std::shared_ptr<Interface>
    InterfaceRegistryErrorPolicy::on_unknown_key(unsigned short key,
                                                  BuildContext& ctx,
                                                  IRBlockRef ref) const
    {
      // interface_enum_to_string aborts for unregistered keys, so format
      // the key as a string directly here.
      throw ctx.error(ref,
        "unknown interface type " + std::to_string(key));
      return {};  // unreachable; silences compiler warnings
    }


    // ---------------------------------------------------------------------------
    // InterfaceRegistry cache and cleanup helpers
    // ---------------------------------------------------------------------------

    void InterfaceRegistry::cache_by_id(std::shared_ptr<Interface> iface)
    {
      if (iface)
        m_id_cache[iface->interface_id()] = std::move(iface);
    }

    void InterfaceRegistry::file_cleanup()
    {
      for (auto& [_, iface] : m_id_cache)
        if (iface) iface->file_cleanup();
    }

    // ---------------------------------------------------------------------------
    // InterfaceRegistry constructor — register all entries
    // ---------------------------------------------------------------------------

    InterfaceRegistry::InterfaceRegistry()
    {
      // SYSTEM_INTERFACE: pilot builder (§10 of component_builder_contract.md)
      m_factory.register_key(SYSTEM_INTERFACE, &build_system_interface);

      // All other keys: legacy entries that call the ProblemDescDB constructor.
      // Each entry calls ctx.note_legacy(ref) (via legacy_db_ctor<T>) and then
      // constructs via the ProblemDescDB constructor under a ScopedCursor that
      // positions the DB on ref and restores the saved cursor on scope exit.

      m_factory.register_key(FORK_INTERFACE,
        [](BuildContext& ctx, IRBlockRef ref) -> std::shared_ptr<Interface> {
#if defined(HAVE_SYS_WAIT_H) && defined(HAVE_UNISTD_H)
          return legacy_db_ctor<ForkApplicInterface>(ctx, ref);
#elif defined(_WIN32)
          return legacy_db_ctor<SpawnApplicInterface>(ctx, ref);
#else
          throw ctx.error(ref,
            "Fork interface requested, but not enabled in this Dakota executable.");
          return {};
#endif
        });

      m_factory.register_key(TEST_INTERFACE,
        [](BuildContext& ctx, IRBlockRef ref) -> std::shared_ptr<Interface> {
          return legacy_db_ctor<TestDriverInterface>(ctx, ref);
        });

      m_factory.register_key(PLUGIN_INTERFACE,
        [](BuildContext& ctx, IRBlockRef ref) -> std::shared_ptr<Interface> {
          return legacy_db_ctor<PluginInterface>(ctx, ref);
        });

#ifdef DAKOTA_GRID
      m_factory.register_key(GRID_INTERFACE,
        [](BuildContext& ctx, IRBlockRef ref) -> std::shared_ptr<Interface> {
          return legacy_db_ctor<GridApplicInterface>(ctx, ref);
        });
#endif

      m_factory.register_key(MATLAB_INTERFACE,
        [](BuildContext& ctx, IRBlockRef ref) -> std::shared_ptr<Interface> {
#ifdef DAKOTA_MATLAB
          return legacy_db_ctor<MatlabInterface>(ctx, ref);
#else
          throw ctx.error(ref,
            "Direct Matlab interface requested, but not enabled in this Dakota executable.");
          return {};
#endif
        });

      m_factory.register_key(PYTHON_INTERFACE,
        [](BuildContext& ctx, IRBlockRef ref) -> std::shared_ptr<Interface> {
#ifdef DAKOTA_PYBIND11
          return legacy_db_ctor<Pybind11Interface>(ctx, ref);
#else
          throw ctx.error(ref,
            "Python interface requested, but not enabled in this Dakota executable.");
          return {};
#endif
        });

      m_factory.register_key(SCILAB_INTERFACE,
        [](BuildContext& ctx, IRBlockRef ref) -> std::shared_ptr<Interface> {
#ifdef DAKOTA_SCILAB
          return legacy_db_ctor<ScilabInterface>(ctx, ref);
#else
          throw ctx.error(ref,
            "Direct Scilab interface requested, but not enabled in this Dakota executable.");
          return {};
#endif
        });

      // DEFAULT_INTERFACE: warning issued by InterfaceUtils::get_interface (kept
      // as a Cerr warning, not an error), then falls back to ApplicationInterface.
      m_factory.register_key(DEFAULT_INTERFACE,
        [](BuildContext& ctx, IRBlockRef ref) -> std::shared_ptr<Interface> {
          // AMPL-only interfaces (algebraic_mappings with no driver) are an
          // expected use of the default type: don't warn for them.
          const IRStore& store = ctx.store(ref);
          const bool ampl_only = store.contains("algebraic_mappings") &&
            !store.get<String>("algebraic_mappings").empty();
          if (!ampl_only)
            Cerr << "Warning: empty interface type in Interface::get_interface()."
                 << std::endl;
          return legacy_db_ctor<ApplicationInterface>(ctx, ref);
        });
    }


    // ---------------------------------------------------------------------------
    // InterfaceRegistry::dispatch
    // ---------------------------------------------------------------------------

    void InterfaceRegistry::replace_entry(unsigned short interface_type,
                                          std::function<registry_fun> entry)
    {
      m_factory.replace_key(interface_type, std::move(entry));
    }


    std::shared_ptr<Interface> InterfaceRegistry::dispatch(
        unsigned short interface_type, BuildContext& ctx, IRBlockRef ref)
    {
      return m_factory.create(interface_type, ctx, ref);
    }

} // namespace Dakota
