/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#pragma once
#include "dakota_global_defs.hpp"
#include "IRBlockRef.hpp"
#include <memory>
#include <optional>
#include <string>
#include "util/generic_factory.hpp"

namespace Dakota {
    class Interface;
    class ProblemDescDB;
    class ParallelLibrary;
    class BuildContext;   // forward declaration — complete type in BuildContext.hpp
    class Variables;
    class Response;

    namespace InterfaceUtils {
        /// Used by the envelope to instantiate the correct letter class (legacy path).
        std::shared_ptr<Interface>
        get_interface(ProblemDescDB& problem_db, ParallelLibrary& parallel_lib);

        /// Bind AMPL algebraic mappings on iface (if it is an ApplicationInterface)
        /// to the given model variables and response.  This is the ONLY place that
        /// casts Interface to ApplicationInterface.  Models must NOT include
        /// ApplicationInterface.hpp directly.
        void bind_to_model(Interface& iface, const Variables& vars,
                           const Response& response);

        template<typename T>
          // Use these when we update to c++17
          //inline std::optional<T>
          inline T
          no_derived_method_error() {
            Cerr << "Error: No derived " << __func__ << " method.\n"
                 << "No default at Interface base class." << std::endl;
            abort_handler(-1);
            return T();
            //return std::nullopt;
          }

        inline void no_derived_method_error() {
          Cerr << "Error: No derived " << __func__ << " method.\n"
               << "No default at Interface base class." << std::endl;
          abort_handler(-1);
        }
    }

    /// Error policy for InterfaceRegistry: throws BuildError on unknown key (§5).
    struct InterfaceRegistryErrorPolicy
    {
      /// Called by GenericFactory when no entry is registered for `key`.
      /// Throws BuildError("Invalid interface: <name>").
      std::shared_ptr<Interface> on_unknown_key(unsigned short key,
                                                BuildContext& ctx,
                                                IRBlockRef ref) const;
    };

    /// Registry of interface builders and legacy entries.
    /// Function type: std::shared_ptr<Interface>(BuildContext&, IRBlockRef).
    /// The cache lives in BuildContext; this class is a pure dispatch table.
    class InterfaceRegistry {
    public:
      /// Function type for all registry entries (builders and legacy wrappers).
      using registry_fun = std::shared_ptr<Interface>(BuildContext&, IRBlockRef);

      InterfaceRegistry();

      /// Dispatch to the registered entry for the given interface type.
      /// Does NOT cache — the caller (BuildContext) is responsible for caching.
      std::shared_ptr<Interface> dispatch(unsigned short interface_type,
                                          BuildContext& ctx, IRBlockRef ref);

      /// Replace (or add) the entry for an interface type. Test hook: lets
      /// unit tests install builders that exercise recursive builds and
      /// cycle detection. Production entries are registered in the ctor.
      void replace_entry(unsigned short interface_type,
                         std::function<registry_fun> entry);

     private:
      Util::GenericFactory<unsigned short, registry_fun,
                          InterfaceRegistryErrorPolicy>
          m_factory;
    };
}
