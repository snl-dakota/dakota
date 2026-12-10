/*  _______________________________________________________________________

    Dakota: Explore and predict with confidence.
    Copyright 2014-2025
    National Technology & Engineering Solutions of Sandia, LLC (NTESS).
    This software is distributed under the GNU Lesser General Public License.
    For more information, see the README file in the top Dakota directory.
    _______________________________________________________________________ */


/** \file
    Python module exposing Dakota version and build information
 */


#include "DakotaBuildInfo.hpp"
#include "OutputManager.hpp"
#include "dakota_data_types.hpp"

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

namespace py = pybind11;

namespace Dakota {
namespace python {

void print_version(const String& query) {
  OutputManager out_mgr;
  out_mgr.output_version(query);
}

} // namespace python
} // namespace Dakota


PYBIND11_MODULE(version, m) {

  m.def("version",
        &Dakota::DakotaBuildInfo::get_release_num,
        "Return Dakota version as string");

  m.def("revision",
        &Dakota::DakotaBuildInfo::get_rev_number,
        "Return Dakota repository revision number as string");

  m.def("build_info",
        py::overload_cast<std::string>(&Dakota::DakotaBuildInfo::get_build_config),
        "Return build information related to `query' as a string",
        py::arg("query") = "CXX");

  m.def("print_version",
        py::overload_cast<const Dakota::String&>(&Dakota::python::print_version),
        "Print Dakota version and optional build config to console",
        py::arg("query") = "");

}
