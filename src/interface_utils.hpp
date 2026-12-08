/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */

#pragma once
#include "dakota_global_defs.hpp"
#include "BuildContext.hpp"       // BuildContext, BuildTraits (primary template)
#include "IRBlockRef.hpp"
#include "DakotaInterfaceEnums.hpp"  // DEFAULT_INTERFACE, FORK_INTERFACE, etc.
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include "util/generic_factory.hpp"

namespace Dakota {
    class Interface;
    class ProblemDescDB;
    class ParallelLibrary;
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
    /// Dispatch table plus an id-keyed cache populated after each successful
    /// build (via BuildTraits<Interface>::post_build).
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

      /// Record a successfully built interface in the id-keyed cache.
      /// Called by BuildTraits<Interface>::post_build after each build.
      void cache_by_id(std::shared_ptr<Interface> iface);

      /// Call file_cleanup() on every cached interface.
      void file_cleanup();

      /// Return the id-keyed cache (for Interface::interface_cache() compat).
      const std::unordered_map<std::string, std::shared_ptr<Interface>>&
      id_cache_map() const noexcept { return m_id_cache; }

     private:
      Util::GenericFactory<unsigned short, registry_fun,
                          InterfaceRegistryErrorPolicy>
          m_factory;

      /// Cache keyed by interface-id string (for interface_cache() compat).
      std::unordered_map<std::string, std::shared_ptr<Interface>> m_id_cache;
    };

    // -------------------------------------------------------------------------
    // BuildTraits<Interface>  specialization
    // -------------------------------------------------------------------------

    /// BuildTraits specialization for the Interface hierarchy.
    /// Registered in interface_utils.hpp so any TU that includes it and
    /// BuildContext.hpp can call ctx.get<Interface>(ref) and
    /// ctx.registry<Interface>().
    template <>
    struct BuildTraits<Interface> {
      static constexpr IRBlockType block_type = IRBlockType::Interface;
      using Registry = InterfaceRegistry;

      /// Dispatch the right builder from the interface store's "type" key.
      static std::shared_ptr<Interface>
      build(Registry& reg, BuildContext& ctx, IRBlockRef ref)
      {
        const IRStore& s = ctx.store(ref);
        unsigned short itype =
          s.contains("type") ? s.get<unsigned short>("type")
                             : static_cast<unsigned short>(DEFAULT_INTERFACE);
        return reg.dispatch(itype, ctx, ref);
      }

      /// Add the freshly built interface to the id-keyed cache.
      static void post_build(Registry& reg, std::shared_ptr<Interface> iface)
      { reg.cache_by_id(std::move(iface)); }
    };

} // namespace Dakota
