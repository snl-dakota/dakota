#  _______________________________________________________________________
#
#  Dakota: Explore and predict with confidence.
#  Copyright 2014-2025
#  National Technology & Engineering Solutions of Sandia, LLC (NTESS).
#  This software is distributed under the GNU Lesser General Public License.
#  For more information, see the README file in the top Dakota directory.
#  _______________________________________________________________________

# CMakeLists.txt for Dakota src

# --- Initialize variables for Makefile export

# No variable for #defines as no need to separately treat Dakota and TPLs

# All source/build tree include directories (including ExternalProject)
set(DAKOTA_INCDIRS)
# All external TPL include directories
set(EXT_TPL_INCDIRS)

# All source/build build tree library directories
set(DAKOTA_LIBDIRS)
# All external TPL library directories
set(EXT_TPL_LIBDIRS)

# Dakota core libraries 
set(DAKOTA_LIBS) 
# Libraries from CMake-built packages from Dakota or its parent 
set(DAKOTA_PKG_LIBS) 
# Libraries from packages built with ExternalProject_add within Dakota
set(DAKOTA_EXTPROJ_LIBS) 
# External third-party libraries installed on the system
set(EXT_TPL_LIBS)

list(APPEND DAKOTA_INCDIRS 
  ${Dakota_BINARY_DIR}/generated/src
  # Consider removing these two paths and moving to generated...
  ${Dakota_BINARY_DIR}
  ${Dakota_BINARY_DIR}/src
  ${Dakota_SOURCE_DIR}/src ${Dakota_SOURCE_DIR}/packages
  )



add_definitions("-DHAVE_CONFIG_H")
add_definitions("-DDISABLE_DAKOTA_CONFIG_H")

# Input specification maintenance options
if (ENABLE_SPEC_MAINT OR ENABLE_DAKOTA_DOCS)
  # Build Java utilities needed for XML (dakota.xml) to NIDR 
  # (dakota.input.nspec) translation and/or reference manual generation.
  add_subdirectory(java_utils)
endif()

# We don't want to export Teuchos libs unless we're building in our
# tree.  However, when building under Trilinos, targets like pecos_src
# and dakota_src need to see these libraries in the exports list at
# this point as Trilinos hasn't exported them yet.
if (BUILD_IN_TRILINOS OR DAKOTA_BUILDING_TEUCHOS)
  list(APPEND DAKOTA_INCDIRS ${Teuchos_INCLUDE_DIRS})
  list(APPEND DAKOTA_LIBDIRS ${Teuchos_LIBRARY_DIRS})
  #list(APPEND EXPORT_TARGETS ${Teuchos_LIBRARIES})
  list(APPEND DAKOTA_PKG_LIBS ${Teuchos_LIBRARIES})
  # As of 20141219, Teuchos optionally depends on Kokkos, which may be
  # on if building in Trilinos; try to detect all Teuchos deps.
  if (Teuchos_FULL_ENABLED_DEP_PACKAGES)
    foreach(dep_pkg ${Teuchos_FULL_ENABLED_DEP_PACKAGES})
      # Add the libraries of all non-Teuchos packages
      if(NOT ${dep_pkg} MATCHES "^Teuchos")
	if (${dep_pkg}_LIBRARIES)
	  list(APPEND EXPORT_TARGETS ${${dep_pkg}_LIBRARIES})
	  list(APPEND DAKOTA_PKG_LIBS ${${dep_pkg}_LIBRARIES})
	  message(STATUS 
	    "Adding Teuchos dependency ${dep_pkg}_LIBRARIES to Dakota libraries")
	endif()
      endif()
    endforeach()
  else()
    # conservative fall-through for currently known Teuchos deps
    if(KokkosCore_LIBRARIES)
      list(APPEND EXPORT_TARGETS ${KokkosCore_LIBRARIES})
      list(APPEND DAKOTA_PKG_LIBS ${KokkosCore_LIBRARIES})
      message(STATUS 
	"Adding Teuchos dependency KokkosCore_LIBRARIES to Dakota libraries")
    endif()
    if(KokkosTPL_LIBRARIES)
      list(APPEND EXPORT_TARGETS ${KokkosTPL_LIBRARIES})
      list(APPEND DAKOTA_PKG_LIBS ${KokkosTPL_LIBRARIES})
      message(STATUS
	"Adding Teuchos dependency KokkosTPL_LIBRARIES to Dakota libraries")
    endif()
  endif()
else()
  list(APPEND EXT_TPL_INCDIRS ${Teuchos_INCLUDE_DIRS})
  list(APPEND EXT_TPL_LIBDIRS ${Teuchos_LIBRARY_DIRS})
  list(APPEND EXT_TPL_LIBS ${Teuchos_LIBRARIES})
endif()

#------------------
# Generat DakotaBuildInfo.src if needed

set(DAKOTA_BUILDINFO_PATH)
if(NOT DAKOTA_VERSION_FOUND)
  file( WRITE ${Dakota_BINARY_DIR}/generated/src/DakotaBuildInfo.cpp
    "// -- AUTO GENERATED FILE; DO NOT EDIT --
    #include \"DakotaBuildInfo.hpp\"
    std::string Dakota::DakotaBuildInfo::releaseNum=\"${Dakota_VERSION_SRC}\";
    std::string Dakota::DakotaBuildInfo::revision=\"${Dakota_GIT_REV}\";
    std::string Dakota::DakotaBuildInfo::releaseDate=\"${Dakota_RELEASE_DATE}\";
    " )

  set(DAKOTA_BUILDINFO_PATH "${Dakota_BINARY_DIR}/generated/src/")

  if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/DakotaBuildInfo.cpp)
    message(STATUS
      "Found a generated file: ${CMAKE_CURRENT_SOURCE_DIR}/DakotaBuildInfo.cpp in the source tree; please remove!")
  endif() # incorrect location DakotaBuildInfo.cpp
endif()

# -----------------

# -----------------
# Boost Adjustments

# BMA TODO: Consider removing these, if possible

if(${CMAKE_CXX_COMPILER_ID} MATCHES "XL" OR
   ${CMAKE_CXX_COMPILER_ID} MATCHES "VisualAge")
  add_definitions("-DBOOST_MPL_CFG_ASSERT_USE_RELATION_NAMES")
endif()

option(BOOST_DISABLE_ASSERTS "Toggle BoostAssert, default is AssertDisabled" ON)
if (BOOST_DISABLE_ASSERTS)
  add_definitions("-DBOOST_DISABLE_ASSERTS")
endif (BOOST_DISABLE_ASSERTS)

# -----------------


include(CheckIncludeFile)

check_include_file(unistd.h HAVE_UNISTD_H)
if(HAVE_UNISTD_H)
  add_definitions("-DHAVE_UNISTD_H")
endif(HAVE_UNISTD_H)

check_function_exists(system HAVE_SYSTEM)
if(HAVE_SYSTEM)
  add_definitions("-DHAVE_SYSTEM")
endif(HAVE_SYSTEM)

check_function_exists(fork HAVE_FORK)
if(HAVE_FORK)
  set(HAVE_WORKING_FORK ${HAVE_FORK})
  add_definitions("-DHAVE_WORKING_FORK")
endif(HAVE_FORK)

check_function_exists(vfork HAVE_VFORK)
if(HAVE_VFORK)
  set(HAVE_WORKING_VFORK ${HAVE_VFORK})
  add_definitions("-DHAVE_WORKING_VFORK")
endif(HAVE_VFORK)

# Override source code defaults for fork vs. vfork.  Currently, vfork
# is the default on all platforms. To override and use fork, set  
# DAKOTA_PREFER_FORK to true. DAKOTA_PREFER_VFORK does nothing and
# is reserved for future functionality.
set(DAKOTA_PREFER_FORK OFF)
set(DAKOTA_PREFER_VFORK OFF)
if(DAKOTA_PREFER_FORK)
  if(DAKOTA_PREFER_VFORK)
    message(FATAL_ERROR
      "Cannot specify both DAKOTA_PREFER_FORK and DAKOTA_PREFER_VFORK")
  endif()
  if (NOT HAVE_FORK)
    message(FATAL_ERROR
      "Explicit request for DAKOTA_PREFER_FORK, but fork not found")
  endif()
  message("Dakota configured to prefer fork over vfork")
  add_definitions("-DDAKOTA_PREFER_FORK")
elseif(DAKOTA_PREFER_VFORK)
  if (NOT HAVE_VFORK)
    message(FATAL_ERROR
      "Explicit request for DAKOTA_PREFER_VFORK, but vfork not found")
  endif()
  message("Dakota configured to prefer vfork over fork")
  add_definitions("-DDAKOTA_PREFER_VFORK")
endif()


check_function_exists(wait HAVE_SYS_WAIT_H)
if(HAVE_SYS_WAIT_H)
  add_definitions("-DHAVE_SYS_WAIT_H")
endif(HAVE_SYS_WAIT_H)

check_include_file(pdb.h HAVE_PDB_H)
if(HAVE_PDB_H)
  add_definitions("-DHAVE_PDB_H")
endif(HAVE_PDB_H)

option(DAKOTA_USAGE_TRACKING
  "Toggle DAKOTA usage tracking, default is disabled." OFF
  )
set(TRACKING_LOCATION_AND_PROXY "" CACHE STRING 
  "<url1%url2@proxy2%url3@proxy3> for usage tracking"
  )
if(DAKOTA_USAGE_TRACKING)
  find_package(CURL)
  if(CURL_FOUND)
    message(STATUS "Dakota usage tracking enabled with URL/proxies = <${TRACKING_LOCATION_AND_PROXY}>")
    add_definitions("-DDAKOTA_USAGE_TRACKING=\"${TRACKING_LOCATION_AND_PROXY}\"")
    list(APPEND EXT_TPL_LIBS ${CURL_LIBRARIES})
  else()
    message(WARNING "Tracking requested, but curl not found; disabling.")
    set(DAKOTA_USAGE_TRACKING OFF CACHE BOOL 
      "Toggle Dakota usage tracking, default is disabled." FORCE)
  endif(CURL_FOUND)
endif(DAKOTA_USAGE_TRACKING)

option(DAKOTA_MATLAB "Toggle Matlab interface, default is disabled" OFF)
if(DAKOTA_MATLAB)
  include(FindMatlab)

  if(MATLAB_FOUND)
    message(STATUS "Using MATLAB headers in: ${MATLAB_INCLUDE_DIR}")
    message(STATUS "Using MATLAB libraries in: ${MATLAB_LIBRARIES}")
    list(APPEND EXT_TPL_INCDIRS ${MATLAB_INCLUDE_DIR})
    add_definitions("-DDAKOTA_MATLAB")
    list(APPEND EXT_TPL_LIBS ${MATLAB_LIBRARIES})
  else() # MATLAB NOT FOUND
    message(SEND_ERROR "MATLAB requested, but not found in ${MATLAB_ROOT}; consider setting MATLAB_DIR")
  endif(MATLAB_FOUND)
endif(DAKOTA_MATLAB)

# TODO: consider rework of Scilab options more like original patch,
# separating whether to build from whether we have?
# SCILAB provides its own BLAS/LAPACK.  Should probably use those instead.
option(DAKOTA_SCILAB "Toggle Scilab interface, default is disabled" OFF)
if(DAKOTA_SCILAB)
  find_package(Scilab)
  if (SCILAB_ROOT)

    # Scilab compilation options
    add_definitions("-DDAKOTA_SCILAB")
    list(APPEND EXT_TPL_INCDIRS ${SCILAB_INCLUDES_PATH})
      
    # Scilab linking options 
    # TODO: Don't appear to get used anywhere!
    set(SCI_LINK_FLAGS "${SCI_LINK_FLAGS} -Wl,-rpath,${SCILAB_ROOT}/lib/scilab")
    set(SCI_LINK_FLAGS "${SCI_LINK_FLAGS} -Wl,-rpath-link,${SCILAB_ROOT}/lib/scilab")
    set(SCI_LINK_FLAGS "${SCI_LINK_FLAGS} -Wl,-rpath,${SCILAB_ROOT}/lib/thirdparty")
    set(SCI_LINK_FLAGS "${SCI_LINK_FLAGS} -Wl,-rpath-link,${SCILAB_ROOT}/lib/thirdparty")
      
    if (EXISTS ${SCILAB_ROOT}/thirdparty/java/lib/amd64)
      set(SCI_ARCH "amd64")
    else()
      set(SCI_ARCH "i386")
    endif()
      
    set(SCI_LINK_FLAGS
      "${SCI_LINK_FLAGS} -Wl,-rpath,${SCILAB_ROOT}/thirdparty/java/lib/${SCI_ARCH}")
    set(SCI_LINK_FLAGS 
      "${SCI_LINK_FLAGS} -Wl,-rpath-link,${SCILAB_ROOT}/thirdparty/java/lib/${SCI_ARCH}")
    set(SCI_LINK_FLAGS 
      "${SCI_LINK_FLAGS} -Wl,-rpath,${SCILAB_ROOT}/thirdparty/java/lib/${SCI_ARCH}/server")
    set(SCI_LINK_FLAGS 
      "${SCI_LINK_FLAGS} -Wl,-rpath-link,${SCILAB_ROOT}/thirdparty/java/lib/${SCI_ARCH}/")

    list(APPEND EXT_TPL_LIBS ${SCILAB_LIBRARY})

  else() # SCILAB_ROOT
    message(SEND_ERROR 
      "Scilab requested, but not found; consider setting SCILAB_USER_PATH")
  endif() # SCILAB_ROOT
endif() #DAKOTA_SCILAB

if(DAKOTA_PYTHON_DIRECT_INTERFACE)
  message(STATUS "Dakota Python direct interface using:\n"
    "     Include dirs: ${Python_INCLUDE_DIRS}\n"
    "     Libraries:    ${Python_LIBRARIES}"
    )

  # TODO: Use imported targets for include/lib if we can figure them out
  # TODO: Use target_definitions
  # If not, use  Python_LIBRARY_DIRS

  # Pybind11
  list(APPEND EXT_TPL_INCDIRS ${pybind11_INCLUDE_DIR})
  add_definitions("-DDAKOTA_PYBIND11")

  if (DAKOTA_PYTHON_DIRECT_INTERFACE_NUMPY)
    message(STATUS "Dakota Python direct interface using NumPy:\n"
      "     Include dirs: ${Python_NumPy_INCLUDE_DIRS}")
    list(APPEND EXT_TPL_INCDIRS ${Python_NumPy_INCLUDE_DIRS})
    add_definitions("-DDAKOTA_PYTHON_NUMPY")
  endif()

endif()


if(DAKOTA_MODELCENTER)
  add_definitions("-DDAKOTA_MODELCENTER")
  # TODO: generalize the location of this library, possibly install
  # it.  Using TPL as these paths will be needed for include/link if a
  # client is using an installed Dakota.
  list(APPEND EXT_TPL_INCDIRS
    "${Dakota_SOURCE_DIR}/examples/linked_interfaces/ModelCenter/include")
  list(APPEND EXT_TPL_LIBDIRS 
    "${Dakota_SOURCE_DIR}/examples/linked_interfaces/ModelCenter/lib/i686-cygwin-cygwinNT")
  list(APPEND EXT_TPL_LIBS PHXCppApi)
endif(DAKOTA_MODELCENTER)

if(DAKOTA_HAVE_MPI)
  add_definitions("-DDAKOTA_HAVE_MPI")
  list(APPEND EXT_TPL_INCDIRS ${MPI_CXX_INCLUDE_PATH} ${MPI_CXX_INCLUDE_DIRS})
  list(APPEND EXT_TPL_LIBS ${MPI_CXX_LIBRARIES})
endif(DAKOTA_HAVE_MPI)

if(DAKOTA_HAVE_HDF5)
  add_definitions("-DDAKOTA_HAVE_HDF5")
  list(APPEND EXT_TPL_INCDIRS ${HDF5_INCLUDE_DIRS})
  list(APPEND EXT_TPL_LIBDIRS ${HDF5_LIBRARY_DIRS})
  list(APPEND EXT_TPL_LIBS ${HDF5_HL_LIBRARIES} ${HDF5_LIBRARIES} ${HDF5_CXX_LIBRARIES})
endif(DAKOTA_HAVE_HDF5)


# Couple with "external" packages based on user preference

function(CheckPackage package)
  if(HAVE_${package})
    add_definitions("-DHAVE_${package}")
    string(TOLOWER ${package} package_lower)
    set(DAKOTA_PKG_LIBS ${DAKOTA_PKG_LIBS} ${package_lower} PARENT_SCOPE)
    list(APPEND EXPORT_TARGETS ${package_lower})
  endif()
endfunction(CheckPackage)


if(HAVE_PECOS)
  add_definitions("-DHAVE_${package}")
  list(APPEND DAKOTA_INCDIRS ${Pecos_BINARY_DIR} ${Pecos_SOURCE_DIR}/util/src
    ${Pecos_SOURCE_DIR}/src ${VPISparseGrid_SOURCE_DIR}/src)
  list(APPEND DAKOTA_PKG_LIBS ${Pecos_LINK_LIBRARIES})
  list(APPEND EXPORT_TARGETS ${Pecos_LINK_LIBRARIES})
else()
  message(FATAL_ERROR
    "DAKOTA cannot currently be configured without PECOS: ${Pecos_SOURCE_DIR}")
endif()


## DAKOTA library sources.  Depend on generated_ir_types.hpp to force generation
set(Dakota_src ${DAKOTA_BUILDINFO_PATH}DakotaBuildInfo.cpp 
  ${Dakota_BINARY_DIR}/generated/src/ir/generated_ir_types.hpp)

## UTIL sources.
set(util_src ParallelLibrary.cpp IteratorExecutor.cpp StudyRuntime.cpp Study.cpp StudyServices.cpp MPIPackBuffer.cpp
    dakota_data_util.cpp dakota_data_io.cpp dakota_global_defs.cpp 
    dakota_linear_algebra.cpp dakota_preproc_util.cpp
    dakota_stat_util.cpp dakota_tabular_io.cpp
    CommandLineHandler.cpp DakotaGraphics.cpp SensAnalysisGlobal.cpp 
    WorkdirHelper.cpp ResultsManager.cpp ResultsDBAny.cpp
    MPIManager.cpp ProgramOptions.cpp OutputManager.cpp
    ExperimentData.cpp UsageTracker.cpp ExperimentDataUtils.cpp
    ReducedBasis.cpp spectral_diffusion.cpp nested_sampling.cpp
    predator_prey.cpp bayes_calibration_utils.cpp EvaluationStore.cpp
    DakotaTPLDataTransfer.cpp RestartVersion.cpp tolerance_intervals.cpp
    ParametersFileWriter.cpp ApreproParametersFileWriter.cpp StandardParametersFileWriter.cpp
    JSONParametersFileWriter.cpp ResultsFileReader.cpp StandardResultsFileReader.cpp
    JSONResultsFileReader.cpp JSONResultsParser.cpp model_utils.cpp iterator_utils.cpp
    interface_utils.cpp delete_study_components.cpp UserModes.cpp
    BuildContext.cpp interface_builders.cpp
    )

if(DAKOTA_HAVE_HDF5)
  list(APPEND util_src HDF5_IO.cpp ResultsDBHDF5.cpp )
endif()

if(DAKOTA_PYTHON_DIRECT_INTERFACE)
  list(APPEND util_src python_utils.cpp )
endif()

if(DAKOTA_USAGE_TRACKING)
  list(APPEND util_src TrackerHTTP.cpp)
endif(DAKOTA_USAGE_TRACKING)

## EVALDATA sources.
set(evaldata_src DakotaVariables.cpp MixedVariables.cpp RelaxedVariables.cpp
    SharedVariablesData.cpp DakotaActiveSet.cpp DakotaResponse.cpp
    SimulationResponse.cpp ExperimentResponse.cpp SharedResponseData.cpp
    ParamResponsePair.cpp)

## DB sources.
set(db_src ProblemDescDB.cpp
  ProblemDescDBUtils.cpp
  ProblemDescDBDump.cpp)

## Model sources.
set(model_src DakotaModel.cpp SimulationModel.cpp NestedModel.cpp
  RecastModel.cpp DataTransformModel.cpp ProbabilityTransformModel.cpp
  ScalingModel.cpp ScalingOptions.cpp WeightingModel.cpp SurrogateModel.cpp
  DataFitSurrModel.cpp EnsembleSurrModel.cpp RandomFieldModel.cpp
  SubspaceModel.cpp ActiveSubspaceModel.cpp AdaptedBasisModel.cpp
  AdapterModel.cpp MinimizerAdapterModel.cpp DiscrepancyCorrection.cpp)

## Constraint sources.
set(constraint_src DakotaConstraints.cpp MixedVarConstraints.cpp
    RelaxedVarConstraints.cpp)

## Interface sources.
set(interface_src DakotaInterface.cpp ApproximationInterface.cpp ApproximationFieldInterface.cpp
  DakotaApproximation.cpp DakotaFieldApproximation.cpp
    TaylorApproximation.cpp TANA3Approximation.cpp QMEApproximation.cpp
    GaussProcApproximation.cpp VPSApproximation.cpp 
    PecosApproximation.cpp SharedApproxData.cpp
    SharedPecosApproxData.cpp
    ApplicationInterface.cpp ProcessApplicInterface.cpp
    ProcessHandleApplicInterface.cpp SysCallApplicInterface.cpp
    CommandShell.cpp DirectApplicInterface.cpp TestDriverInterface.cpp
    PluginInterface.cpp)
if(HAVE_SYS_WAIT_H AND HAVE_UNISTD_H)
  list(APPEND interface_src ForkApplicInterface.cpp)
elseif(WIN32)
  list(APPEND interface_src SpawnApplicInterface.cpp)
endif()
## Always build the plugin interfaces  
set(interface_src ${interface_src} PluginSerialDirectApplicInterface.cpp
  PluginParallelDirectApplicInterface.cpp)

CheckPackage(SURFPACK)
if(HAVE_SURFPACK)
  list(APPEND interface_src SurfpackApproximation.cpp SharedSurfpackApproxData.cpp)
  list(APPEND DAKOTA_INCDIRS ${Surfpack_BINARY_DIR} 
    ${Surfpack_SOURCE_DIR}/src)
  list(APPEND DAKOTA_PKG_LIBS surfpack surfpack_fortran)
endif(HAVE_SURFPACK)

if(DAKOTA_MODULE_SURROGATES)
  add_definitions("-DHAVE_DAKOTA_SURROGATES")
  list(APPEND interface_src DakotaSurrogates.cpp DakotaSurrogatesPoly.cpp)
  if(HAVE_ROL)
    list(APPEND interface_src DakotaSurrogatesGP.cpp)
  endif(HAVE_ROL)
  if(DAKOTA_PYTHON_SURROGATES)
    add_definitions("-DHAVE_DAKOTA_PYTHON_SURROGATES")
    list(APPEND interface_src DakotaSurrogatesPython.cpp)
  endif()
  # TODO: Change so libraries in this dir depend on Eigen3::Eigen target
  list(APPEND DAKOTA_INCDIRS 
    ${Dakota_SOURCE_DIR}/src/util
    ${Dakota_SOURCE_DIR}/src/surrogates
    ${DAKOTA_EIGEN3_INCLUDE_DIR}
    )
  add_definitions("-DHAVE_EIGEN -DEIGEN_MPL2_ONLY")
endif(DAKOTA_MODULE_SURROGATES)

if(DAKOTA_MATLAB)
  list(APPEND interface_src MatlabInterface.cpp)
endif()

if(DAKOTA_PYTHON_DIRECT_INTERFACE)
  list(APPEND interface_src Pybind11Interface.cpp)
endif()

if(DAKOTA_SCILAB)
  list(APPEND interface_src ScilabInterface.cpp)
endif()

## Environment sources.
set(env_src DakotaEnvironment.cpp ExecutableEnvironment.cpp
    LibraryEnvironment.cpp LibraryRuntimeSupport.cpp)

## Iterator sources.
set(iterator_src DakotaIterator.cpp DakotaAnalyzer.cpp DakotaPStudyDACE.cpp
    ParamStudy.cpp DakotaVerification.cpp RichExtrapVerification.cpp 
    DakotaNonD.cpp
    NonDReliability.cpp NonDLocalReliability.cpp NonDGlobalReliability.cpp
    NonDInterval.cpp NonDLHSInterval.cpp NonDLHSEvidence.cpp 
    NonDLHSSingleInterval.cpp
    NonDLocalInterval.cpp NonDLocalEvidence.cpp NonDLocalSingleInterval.cpp
    NonDGlobalInterval.cpp NonDGlobalEvidence.cpp NonDGlobalSingleInterval.cpp
    NonDIntegration.cpp NonDCubature.cpp NonDQuadrature.cpp NonDSparseGrid.cpp
    NonDExpansion.cpp NonDPolynomialChaos.cpp NonDStochCollocation.cpp
    NonDMultilevelPolynomialChaos.cpp NonDMultilevelStochCollocation.cpp
    NonDSurrogateExpansion.cpp NonDCalibration.cpp NonDBayesCalibration.cpp
    NonDWASABIBayesCalibration.cpp NonDSampling.cpp NonDLHSSampling.cpp
    NonDImportPoints.cpp
    NonDEnsembleSampling.cpp NonDMultilevelSampling.cpp
    NonDMultilevControlVarSampling.cpp NonDNumericAllocSampling.cpp
    NonDMultifidelitySampling.cpp NonDACVSampling.cpp
    NonDGenACVSampling.cpp NonDMultilevBLUESampling.cpp
    NonDAdaptImpSampling.cpp NonDGPImpSampling.cpp
    NonDPOFDarts.cpp NonDRKDDarts.cpp
    DakotaMinimizer.cpp DakotaOptimizer.cpp
    DakotaTraitsBase.cpp DakotaLeastSq.cpp NonlinearCGOptimizer.cpp 
    SurrBasedMinimizer.cpp SurrBasedLocalMinimizer.cpp SurrBasedLevelData.cpp
    HierarchSurrBasedLocalMinimizer.cpp DataFitSurrBasedLocalMinimizer.cpp
    SurrBasedGlobalMinimizer.cpp EffGlobalMinimizer.cpp OptDartsOptimizer.cpp
    MetaIterator.cpp ConcurrentMetaIterator.cpp SeqHybridMetaIterator.cpp
    Rank1Lattice.cpp DigitalNet.cpp low_discrepancy_data.cpp LHSDriverAdapter.cpp
    LDDriver.cpp LDDriverAdapter.cpp DakotaResponseContainer.cpp
)
set(Dakota_src_fortran lawson_hanson1.f)
if(DAKOTA_F90)
  add_definitions("-DDAKOTA_F90")
  list(APPEND Dakota_src_fortran lawson_hanson2.f90)
  set_source_files_properties(lawson_hanson2.f90
    PROPERTIES Fortran_FORMAT FIXED)
endif(DAKOTA_F90)

if(HAVE_ACRO)
  add_definitions("-DHAVE_ACRO")
  #add_definitions("-DDAKOTA_COLINY")
  add_definitions("-DDAKOTA_UTILIB")

  list(APPEND DAKOTA_INCDIRS ${Acro_BINARY_DIR}/packages
    ${Acro_BINARY_DIR}/packages/utilib
    ${Acro_SOURCE_DIR}/packages/interfaces/src
    ${Acro_SOURCE_DIR}/packages/scolib/src
    ${Acro_SOURCE_DIR}/packages/utilib/src
    ${Acro_SOURCE_DIR}/packages/colin/src
    ${Acro_SOURCE_DIR}/packages/pebbl/src/bb
    ${Acro_SOURCE_DIR}/packages/pebbl/src/comm
    ${Acro_SOURCE_DIR}/packages/pebbl/src/misc
    ${Acro_SOURCE_DIR}/packages/pebbl/src/pbb
    ${Acro_SOURCE_DIR}/packages/pebbl/src/sched
    ${Acro_SOURCE_DIR}/tpl/tinyxml
    )

  list(APPEND interface_src COLINApplication.cpp)
  list(APPEND iterator_src COLINOptimizer.cpp 
  	      		   PEBBLMinimizer.cpp PEBBLBranching.cpp)

  foreach(acro_dep utilib colin interfaces scolib 3po pebbl tinyxml)
    string(TOUPPER "${acro_dep}" ACRODEP)
    if (HAVE_${ACRODEP})
      list(APPEND DAKOTA_PKG_LIBS ${acro_dep})
      list(APPEND EXPORT_TARGETS ${acro_dep})
    endif()
  endforeach()
endif(HAVE_ACRO)

# ANN does approximate k-nearest neighbor search
if(HAVE_APPROXNN)
  add_definitions("-DHAVE_APPROXNN")
  list(APPEND DAKOTA_INCDIRS ${Dakota_SOURCE_DIR}/packages/external/approxnn/include)
  set(DAKOTA_PKG_LIBS ${DAKOTA_PKG_LIBS} approxnn)
  list(APPEND EXPORT_TARGETS approxnn)
endif()

if(HAVE_ADAPTIVE_SAMPLING)
  add_definitions("-DHAVE_ADAPTIVE_SAMPLING")
  list(APPEND iterator_src NonDAdaptiveSampling.cpp)
  if(HAVE_MORSE_SMALE)
    add_definitions("-DHAVE_MORSE_SMALE")
    list(APPEND iterator_src MorseSmaleComplex.cpp)
    # Dionysus provides persistence diagram and bottleneck distance
    # The MS_Complex class requires this unconditionally
    add_definitions("-DHAVE_DIONYSUS")
    # TODO: Using build tree as these don't currently get installed
    list(APPEND DAKOTA_INCDIRS 
      ${Dakota_BINARY_DIR}/packages/dionysus_ext-prefix/src/dionysus_ext/include)
  endif()
endif()

CheckPackage(QUESO)
if(HAVE_QUESO)
  list(APPEND DAKOTA_INCDIRS
    ${Dakota_BINARY_DIR}/packages/external/queso/include/)
  list(APPEND iterator_src QUESOImpl.cpp NonDQUESOBayesCalibration.cpp)
  if(HAVE_QUESO_GPMSA)
    add_definitions("-DHAVE_QUESO_GPMSA")
    list(APPEND iterator_src NonDGPMSABayesCalibration.cpp)
  endif()
endif(HAVE_QUESO)

CheckPackage(C3)
if(HAVE_C3)
  set(iterator_src ${iterator_src} NonDC3FunctionTrain.cpp NonDMultilevelFunctionTrain.cpp)
  list(APPEND interface_src C3Approximation.cpp SharedC3ApproxData.cpp C3FnTrainData.cpp)
  # BMA: disabled these includes as we aren't including c3.h
  ##list(APPEND DAKOTA_INCDIRS
  ##  ${C3_SOURCE_DIR}/include
  ##  ${C3_SOURCE_DIR}/src/lib_stringmanip
  ##  ${C3_SOURCE_DIR}/src/lib_array
  ##  ${C3_SOURCE_DIR}/src/lib_linalg
  ##  ${C3_SOURCE_DIR}/src/lib_quadrature
  ##  ${C3_SOURCE_DIR}/src/lib_optimization
  ##  ${C3_SOURCE_DIR}/src/lib_funcs
  ##  ${C3_SOURCE_DIR}/src/lib_clinalg
  ##  ${C3_SOURCE_DIR}/src/lib_probability
  ##  ${C3_SOURCE_DIR}/src/lib_superlearn
  ##  ${C3_SOURCE_DIR}/src/lib_interface
  ##  )
  list(APPEND DAKOTA_PKG_LIBS c3)
endif()

CheckPackage(CONMIN)
if(HAVE_CONMIN)
  list(APPEND DAKOTA_LIBDIRS ${CONMIN_LIB_DIRS})
  set(iterator_src ${iterator_src} CONMINOptimizer.cpp)
endif(HAVE_CONMIN)

CheckPackage(DDACE)
if(HAVE_DDACE)
  list(APPEND DAKOTA_INCDIRS ${ddace_BINARY_DIR} ${ddace_SOURCE_DIR}/include)
  set(iterator_src ${iterator_src} DDACEDesignCompExp.cpp)
endif(HAVE_DDACE)

CheckPackage(DOT)
if(HAVE_DOT)
  set(iterator_src ${iterator_src} DOTOptimizer.cpp)
endif(HAVE_DOT)

CheckPackage(DREAM)
if(HAVE_DREAM)
  list(APPEND DAKOTA_INCDIRS ${Dream_SOURCE_DIR})
  set(iterator_src ${iterator_src} NonDDREAMBayesCalibration.cpp)
endif(HAVE_DREAM)

CheckPackage(FSUDACE)
if(HAVE_FSUDACE)
  list(APPEND DAKOTA_INCDIRS ${FSUDace_BINARY_DIR} ${FSUDace_SOURCE_DIR})
  set(iterator_src ${iterator_src} FSUDesignCompExp.cpp)
endif(HAVE_FSUDACE)

if(HAVE_HOPSPACK)
  #add_definitions("-DHAVE_HOPSPACK") # WJB: use convention?
  add_definitions("-DDAKOTA_HOPS")
  list(APPEND DAKOTA_INCDIRS ${HOPSPACK_BINARY_DIR}/src/src-shared
    ${HOPSPACK_SOURCE_DIR}/src/src-shared
    ${HOPSPACK_SOURCE_DIR}/src/src-citizens
    ${HOPSPACK_SOURCE_DIR}/src/src-evaluator
    ${HOPSPACK_SOURCE_DIR}/src/src-executor
    ${HOPSPACK_SOURCE_DIR}/src/src-framework
    ${HOPSPACK_SOURCE_DIR}/src/src-main
    )
  list(APPEND iterator_src APPSOptimizer.cpp APPSEvalMgr.cpp)
  #link_directories(${Dakota_BINARY_DIR}/packages/hopspack)
  list(APPEND DAKOTA_PKG_LIBS hopspack)
  list(APPEND EXPORT_TARGETS hopspack)
endif(HAVE_HOPSPACK)

if(HAVE_JEGA)
  add_definitions("-DHAVE_JEGA")
  list(APPEND DAKOTA_INCDIRS ${JEGA_BINARY_DIR} ${JEGA_BINARY_DIR}/eddy
    ${JEGA_SOURCE_DIR}/eddy ${JEGA_SOURCE_DIR}/include)
  list(APPEND iterator_src JEGAOptimizer.cpp)
  list(APPEND DAKOTA_PKG_LIBS jega jega_fe moga soga eutils utilities)
  list(APPEND EXPORT_TARGETS jega jega_fe moga soga eutils utilities)
endif(HAVE_JEGA)

if(HAVE_NCSUOPT)
  add_definitions("-DHAVE_NCSU")
  set(iterator_src ${iterator_src} NCSUOptimizer.cpp)
  list(APPEND DAKOTA_PKG_LIBS ncsuopt)
  list(APPEND EXPORT_TARGETS ncsuopt)
endif(HAVE_NCSUOPT)

CheckPackage(NLPQL)
if(HAVE_NLPQL)
  set(iterator_src ${iterator_src} NLPQLPOptimizer.cpp)
endif(HAVE_NLPQL)

if(HAVE_NL2SOL)
  add_definitions("-DHAVE_NL2SOL")
  set(iterator_src ${iterator_src} NL2SOLLeastSq.cpp)
  #link_directories(${Dakota_BINARY_DIR}/packages/NL2SOL)
  list(APPEND DAKOTA_PKG_LIBS cport)
  list(APPEND EXPORT_TARGETS cport)
endif(HAVE_NL2SOL)

if(HAVE_NOMAD)
  add_definitions("-DHAVE_NOMAD")
  list(APPEND DAKOTA_INCDIRS 
    ${NOMAD_BINARY_DIR}/src ${NOMAD_SOURCE_DIR}/src)
  set(iterator_src ${iterator_src} NomadOptimizer.cpp)
  list(APPEND DAKOTA_PKG_LIBS nomad)
  list(APPEND EXPORT_TARGETS nomad)
endif(HAVE_NOMAD)

if(HAVE_NOWPAC)
  add_definitions("-DHAVE_NOWPAC")
  if(NOT DAKOTA_NOWPAC_ROOT_DIR)
    set(DAKOTA_NOWPAC_ROOT_DIR   "${Dakota_SOURCE_DIR}/packages/external/snowpac")
  endif(NOT DAKOTA_NOWPAC_ROOT_DIR)
  if( NOT DAKOTA_NOWPAC_NLOPT_ROOT)
    set(DAKOTA_NOWPAC_NLOPT_ROOT "${Dakota_BINARY_DIR}/packages/external/snowpac/nowpac/external/nlopt")
  endif(NOT DAKOTA_NOWPAC_NLOPT_ROOT)
  message(STATUS "NOWPAC ROOT DIR ${DAKOTA_NOWPAC_ROOT_DIR}")
  message(STATUS "NOWPAC NLOPT DIR ${DAKOTA_NOWPAC_NLOPT_ROOT}")
  list(APPEND DAKOTA_INCDIRS ${DAKOTA_NOWPAC_ROOT_DIR}/include
    ${DAKOTA_NOWPAC_NLOPT_ROOT}/include ${DAKOTA_EIGEN3_INCLUDE_DIR})
  link_directories(${DAKOTA_NOWPAC_ROOT_DIR}/lib
    ${DAKOTA_NOWPAC_NLOPT_ROOT}/lib)
  # ${DAKOTA_NOWPAC_ROOT_DIR}/include ${DAKOTA_NOWPAC_NLOPT_ROOT}/include
 
  set(iterator_src ${iterator_src} NOWPACOptimizer.cpp)
  list(APPEND DAKOTA_PKG_LIBS nowpac nlopt)
  #list(APPEND EXPORT_TARGETS nowpac nlopt)
  # package requires C++ flags "-std=c++11"
endif(HAVE_NOWPAC)

CheckPackage(NPSOL)
if(HAVE_NPSOL)
  list(APPEND iterator_src SOLBase.cpp NPSOLOptimizer.cpp NLSSOLLeastSq.cpp)

  if(NOT APPLE)
    list(APPEND Dakota_src_fortran sol_optn_wrapper.f)
  else()
    # ToDo: Debug unusual Mac build error when sol_optn_wrapper.f is appended
    #       to the Dakota_src_fortran list rather than the iterator_src list
    list(APPEND iterator_src sol_optn_wrapper.f)
  endif()
endif(HAVE_NPSOL)

if(HAVE_OPTPP)
  list(APPEND DAKOTA_INCDIRS 
    ${optpp_BINARY_DIR}/include ${optpp_SOURCE_DIR}/include)

  add_definitions("-DHAVE_OPTPP")
  # WJB:  OPT++ macro naming "convention" differs from DAKOTA.  Even worse,
  #       Behavior is conditional outside of the Opt++ package due to do inline,
  #       VIRTUAL function definitions which can be enable/disabled "globally".
  # Therefore, define as many build macros as necessary to get a desirable exec.
  add_definitions("-DDAKOTA_OPTPP")

  set(iterator_src ${iterator_src} SNLLBase.cpp SNLLOptimizer.cpp SNLLLeastSq.cpp)
  list(APPEND DAKOTA_PKG_LIBS optpp)
  list(APPEND EXPORT_TARGETS optpp)
endif(HAVE_OPTPP)

if(HAVE_MUQ)
  ##  #SET( CMAKE_PREFIX_PATH ${CMAKE_PREFIX_PATH} ${Dakota_SOURCE_DIR}/packages/external/muq2/CMake)
  ##  include(${Dakota_SOURCE_DIR}/packages/external/muq2/CMake/MUQ_PRIVATE/MUQ_PRIVATEConfig.cmake)
  ##  list(APPEND DAKOTA_INCDIRS ${Dakota_SOURCE_DIR}/packages/external/muq2/include)
  ##  list(APPEND DAKOTA_INCDIRS ${MUQ_INCLUDE_DIRS})
  ##  #link_directories($(MUQ_LIBRARY_DIR))
  ##  list(APPEND DAKOTA_PKG_LIBS ${MUQ_LIBRARIES})
  ##  list(APPEND DAKOTA_LIBDIRS ${MUQ_LIBRARY_DIR})
  ##  #add_subdirectory(surrogates/models/src)
  ##  #add_subdirectory(surrogates/models/unit)

  # BMA TODO: Would prefer find_package / config mode as RWH demoed above
  # lib/ dir isn't sufficiently general, though MUQ hard-codes it
  # BMA TODO: Make sure the exports and install rules work properly
  add_definitions("-DHAVE_MUQ")
  set(iterator_src ${iterator_src} NonDMUQBayesCalibration.cpp)
  list(APPEND DAKOTA_INCDIRS ${Dakota_SOURCE_DIR}/packages/external/muq2)
  list(APPEND DAKOTA_PKG_LIBS muqUtilities muqModeling muqSamplingAlgorithms)
endif()

if(HAVE_ROL)
  message("\n\n=========[ Have ROL ]========\n\n")

  add_definitions("-DHAVE_ROL")

  # Add ROL interface supporting classes directly to dakota_src from rol_interface subdirectory
  # These sources are compiled into dakota_src.so (no separate library to avoid circular dependencies)
  set(iterator_src ${iterator_src}
      rol_interface/src/DakotaROLObjective.cpp
      rol_interface/src/DakotaROLConstraint.cpp
      rol_interface/src/DakotaROLVector.cpp
      rol_interface/src/DakotaROLOptimizer.cpp)

  # Add rol_interface include directory to Dakota's include paths
  list(APPEND DAKOTA_INCDIRS ${Dakota_SOURCE_DIR}/src/rol_interface/include)

endif(HAVE_ROL)

if(HAVE_DEMO_TPL)
  set(DAKOTA_DEMOTPL_ROOT_DIR "${Dakota_SOURCE_DIR}/packages/external/demo_tpl")
  list(APPEND DAKOTA_INCDIRS 
    ${DAKOTA_DEMOTPL_ROOT_DIR}/dakota_src
    ${DAKOTA_DEMOTPL_ROOT_DIR}/src)
  set(iterator_src ${iterator_src} ${Dakota_SOURCE_DIR}/packages/external/demo_tpl/dakota_src/DemoOptimizer.cpp)
  list(APPEND DAKOTA_PKG_LIBS demo_tpl)
  list(APPEND EXPORT_TARGETS demo_tpl)
  add_definitions("-DHAVE_DEMO_TPL")
endif(HAVE_DEMO_TPL)

if(HAVE_EXT_PYTHON_METHOD)
  set(iterator_src ${iterator_src} ${Dakota_SOURCE_DIR}/src/DakotaExtPythonMethod.cpp)
  add_definitions("-DHAVE_EXT_PYTHON_METHOD")

  # pybind11_INCLUDE_DIRS (plural) is set by pybind11NewTools.cmake only when
  # Python3_INCLUDE_DIRS is already defined at add_subdirectory(pybind11) time.
  # On some toolchains (e.g. Anaconda Python on RHEL) the plural variable is
  # empty, so use pybind11_INCLUDE_DIR (singular, always set by the vendored
  # pybind11 CMakeLists.txt) plus an explicit Python include fallback.
  if(NOT Python3_INCLUDE_DIRS)
    set(Python3_INCLUDE_DIRS "${_Python3_INCLUDE_DIR}")
  endif()
  list(APPEND DAKOTA_INCDIRS ${pybind11_INCLUDE_DIR} ${Python3_INCLUDE_DIRS})

  pybind11_add_module(ext_method python/ext_method/DakotaExtMethodPython.cpp)
  add_dependencies(ext_method dakota_ir_generated_tables dakota_python_package)
  target_include_directories(ext_method PRIVATE
            ${DAKOTA_IR_GENERATED_DIR}
            ${Dakota_SOURCE_DIR}/src/generated_ir_tables
            ${DAKOTA_INCDIRS}
            ${EXT_TPL_INCDIRS}
            ${JSON_INCLUDE_DIR}
            ${JSON_SINGLE_INCDIR}
            )  
  
    target_link_libraries(ext_method PRIVATE dakota_src
    ${Dakota_LIBRARIES} ${Dakota_TPL_LIBRARIES}
    )

  set(_dakota_python_ext_method_dir
    "${DAKOTA_PYTHON_PATH}/dakota/ext_method")
  set_target_properties(ext_method PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${_dakota_python_ext_method_dir}"
    RUNTIME_OUTPUT_DIRECTORY "${_dakota_python_ext_method_dir}"
    ARCHIVE_OUTPUT_DIRECTORY "${_dakota_python_ext_method_dir}")
  foreach(_dakota_cfg ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER "${_dakota_cfg}" _dakota_cfg_upper)
    set_target_properties(ext_method PROPERTIES
      "LIBRARY_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_ext_method_dir}"
      "RUNTIME_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_ext_method_dir}"
      "ARCHIVE_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_ext_method_dir}")
  endforeach()

  if (APPLE)
    set_target_properties(ext_method PROPERTIES
      LINK_FLAGS "-undefined dynamic_lookup"
      INSTALL_RPATH "@loader_path;@loader_path/../../../../../lib;@loader_path/../../../../../lib64;@loader_path/../../../../../bin")
  elseif (UNIX)
    set_target_properties(ext_method PROPERTIES INSTALL_RPATH
      "\$ORIGIN;\$ORIGIN/../../../../../lib;\$ORIGIN/../../../../../lib64;\$ORIGIN/../../../../../bin")
  endif()

  install(TARGETS ext_method EXPORT ${ExportTarget}
    DESTINATION share/dakota/Python/dakota/ext_method/)
  install(FILES ${Dakota_SOURCE_DIR}/python/dakota/ext_method/__init__.py
    DESTINATION share/dakota/Python/dakota/ext_method)

endif(HAVE_EXT_PYTHON_METHOD)

CheckPackage(PSUADE)
if(HAVE_PSUADE)
  list(APPEND interface_src PSUADEDesignCompExp.cpp)
  list(APPEND DAKOTA_INCDIRS ${PSUADE_SOURCE_DIR})
endif(HAVE_PSUADE)

if(HAVE_X_GRAPHICS)
  add_definitions("-DHAVE_X_GRAPHICS")
  list(APPEND util_src graphics/Graph2D.cpp graphics/Graphics.cpp graphics/menu.c)
  list(APPEND DAKOTA_INCDIRS ${Dakota_SOURCE_DIR}/src/graphics ${DakotaSciPlot_SOURCE_DIR}
    ${DAKOTA_X_INCLUDE_DIR})
  list(APPEND DAKOTA_LIBDIRS ${DakotaSciPlot_BINARY_DIR})
  list(APPEND DAKOTA_PKG_LIBS dakota_sciplot)
  list(APPEND EXPORT_TARGETS dakota_sciplot)
  list(APPEND EXT_TPL_LIBS ${DAKOTA_X_LIBRARIES})
  # Install headers.
  install(
    FILES graphics/Graph2D.hpp graphics/Graphics.hpp graphics/menu.h
    DESTINATION include
    )
endif(HAVE_X_GRAPHICS)

## AGGREGATED source code spec for full-up libdakota.
set(Dakota_src ${Dakota_src} ${util_src} ${evaldata_src} ${db_src}
    ${model_src} ${constraint_src} ${interface_src} ${env_src}
    ${iterator_src})

set(dakota_ir_src
  InstructionMaterializer.cpp
  InstructionMaterializerHandlersComplexVariables.cpp
  InstructionMaterializerHandlersContinuous.cpp
  InstructionMaterializerHandlersDiscrete.cpp
  InstructionMaterializerHandlersHistogram.cpp
  InstructionMaterializerHandlersPrimitive.cpp
  InstructionMaterializerUtils.cpp
  ${dakota_ir_generated_files}
  )

# Experiment with moving AMPL here; if cross-platform link errors, revert
if(HAVE_AMPL)
  add_definitions("-DHAVE_AMPL")

  #include_directories(${Ampl_SOURCE_DIR}/ampl)
  list(APPEND DAKOTA_INCDIRS ${Dakota_BINARY_DIR}/packages/external/ampl)

  #link_directories(${Dakota_BINARY_DIR}/packages/ampl)
  list(APPEND DAKOTA_PKG_LIBS amplsolver)
  list(APPEND EXPORT_TARGETS amplsolver)
endif(HAVE_AMPL)

#if(DAKOTA_RESULTS_DB)
#  set(HAVE_YAML-CPP ON CACHE BOOL 
#      "Results DB requires yaml-cpp" FORCE)
#  CheckPackage(YAML-CPP)
#  list(APPEND EXT_TPL_INCDIRS ${YAML_CPP_SOURCE_DIR}/include)
#endif()

# Instead of trying to link GSL and CBLAS last, conditionally link a
# system CBLAS instead of gslcblas
#
# GSL libraries have to be managed at end of link due to conflicts
# with gslcblas
if(DAKOTA_HAVE_GSL)
  list(APPEND EXT_TPL_INCDIRS "${GSL_INCLUDE_DIRS}")
  if(DAKOTA_CBLAS_LIBS) 
    list(APPEND EXT_TPL_LIBS ${GSL_LIBRARY} ${DAKOTA_CBLAS_LIBS})
  else()
    list(APPEND EXT_TPL_LIBS ${GSL_LIBRARIES})
  endif()
endif(DAKOTA_HAVE_GSL)

list(APPEND EXT_TPL_LIBS ${LAPACK_LIBS} ${BLAS_LIBS})
# BMA: Should probably use only ATLAS when enabling C3...
if(HAVE_C3 AND c3_atlas_lib)
  message(WARNING "Dakota/C3: Duplicate include of ATLAS and BLAS/LAPACK")
  list(INSERT EXT_TPL_LIBS 0 "${c3_atlas_lib}")
endif()

# Now that packages and TPLs are processed, set include/link directories
include_directories(${DAKOTA_INCDIRS} ${EXT_TPL_INCDIRS})
link_directories(${DAKOTA_LIBDIRS} ${EXT_TPL_LIBDIRS})

set(generatedFile ${CMAKE_CURRENT_BINARY_DIR}/dakota_cmake_cache.h) 
set_property(SOURCE ${generatedFile} PROPERTY GENERATED ON)

# Generate Header file consisting of the parsed CmakeCache for xSDK compliance
add_custom_command(
  OUTPUT ${generatedFile}
  COMMAND $<TARGET_FILE:parse_cmake_cache> ${CMAKE_BINARY_DIR}/CMakeCache.txt
  DEPENDS ${CMAKE_BINARY_DIR}/CMakeCache.txt
  VERBATIM)

list(APPEND Dakota_src ${generatedFile})

# --- Create the core Dakota libraries and set properties

add_library(dakota_src_fortran ${Dakota_src_fortran})
# the intel fortran compiler can  not handle all the -I stuff
# that is coming from the C++ files, but it does not need any of it
# so clear out the includes for this target
set_target_properties(dakota_src_fortran PROPERTIES INCLUDE_DIRECTORIES "")
list(APPEND EXPORT_TARGETS dakota_src_fortran)


add_library(dakota_ir STATIC ${dakota_ir_src})
add_dependencies(dakota_ir dakota_ir_generated_tables)
set_target_properties(dakota_ir PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(dakota_ir
  PUBLIC
    $<BUILD_INTERFACE:${Dakota_SOURCE_DIR}/src>
    $<BUILD_INTERFACE:${DAKOTA_IR_GENERATED_DIR}>
    $<BUILD_INTERFACE:${Dakota_SOURCE_DIR}/src/generated_ir_tables>
    $<BUILD_INTERFACE:${JSON_INCLUDE_DIR}>
    "$<BUILD_INTERFACE:${Teuchos_INCLUDE_DIRS}>"
    "$<BUILD_INTERFACE:${Boost_INCLUDE_DIR}>"
    "$<BUILD_INTERFACE:${Boost_INCLUDE_DIRS}>"
    $<BUILD_INTERFACE:${EXT_TPL_INCDIRS}>
  )
if((CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0) OR DAKOTA_LINK_STDCPPFS)
  target_link_libraries(dakota_ir PUBLIC stdc++fs)
endif()
target_link_libraries(dakota_ir PUBLIC ${Teuchos_LIBRARIES})
target_link_libraries(dakota_ir PUBLIC Boost::serialization)
DakotaApplyMPISettings(dakota_ir)

add_library(dakota_src ${Dakota_src})
target_include_directories(dakota_src
  PUBLIC
    # Dakota core headers now include JSON/IR/parser-generated headers directly.
    # Keep these build-tree includes on dakota_src itself so compilation does not
    # depend on transitive link behavior from auxiliary targets.
    $<BUILD_INTERFACE:${JSON_INCLUDE_DIR}>
    $<BUILD_INTERFACE:${JSON_SINGLE_INCDIR}>
    $<BUILD_INTERFACE:${DAKOTA_IR_GENERATED_DIR}>
    $<BUILD_INTERFACE:${Dakota_SOURCE_DIR}/src/generated_ir_tables>
    $<BUILD_INTERFACE:${Dakota_SOURCE_DIR}/packages/dakota_parser/dakota_parser/include>
    $<BUILD_INTERFACE:${Dakota_BINARY_DIR}/packages/dakota_parser/dakota_parser/generated>
    $<BUILD_INTERFACE:${Dakota_BINARY_DIR}/packages/dakota_parser/dakota_parser/generated/environment>
    $<BUILD_INTERFACE:${Dakota_BINARY_DIR}/packages/dakota_parser/dakota_parser/generated/method>
    $<BUILD_INTERFACE:${Dakota_BINARY_DIR}/packages/dakota_parser/dakota_parser/generated/model>
    $<BUILD_INTERFACE:${Dakota_BINARY_DIR}/packages/dakota_parser/dakota_parser/generated/variables>
    $<BUILD_INTERFACE:${Dakota_BINARY_DIR}/packages/dakota_parser/dakota_parser/generated/interface>
    $<BUILD_INTERFACE:${Dakota_BINARY_DIR}/packages/dakota_parser/dakota_parser/generated/responses>
    ${Teuchos_INCLUDE_DIRS}
)
add_dependencies(dakota_src dakota_ir_generated_tables)
if(TARGET dakota_generated_sources)
  add_dependencies(dakota_src dakota_generated_sources)
endif()
# Pybind11 and Python headers are needed when DakotaExtPythonMethod.cpp or
# Pybind11Interface.cpp is compiled into dakota_src (e.g. py::dict in
# ModelExecutor::value).  The directory-level include_directories() call above
# should propagate them, but on some toolchains (Anaconda Python / RHEL) the
# paths end up missing from the target's compile line.  Adding them directly
# to the target guarantees they are always present.  PRIVATE is sufficient
# because no public header of dakota_src exposes pybind11 types.
if(HAVE_EXT_PYTHON_METHOD OR DAKOTA_PYTHON_DIRECT_INTERFACE)
  if(NOT Python3_INCLUDE_DIRS)
    set(Python3_INCLUDE_DIRS "${_Python3_INCLUDE_DIR}")
  endif()
  target_include_directories(dakota_src PRIVATE
    ${pybind11_INCLUDE_DIR}
    ${Python3_INCLUDE_DIRS}
  )
endif()
# handle special case for gcc filesystem support
if((CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0) OR DAKOTA_LINK_STDCPPFS)
  #message(STATUS "GCC version is less than 9.0, adding -lstdc++fs")
  target_link_libraries(dakota_src stdc++fs)
endif()
# When using Boost imported targets, we only link libraries using them,
# then rely on transitive library linking from CMake
target_link_libraries(dakota_src dakota_src_fortran ${DAKOTA_BOOST_TARGETS})
# Dakota should always depend on util (consider removing option in DakotaOptions.cmamke
target_link_libraries(dakota_src dakota_util)
# Keep parser/IR as implementation-only link dependencies of libdakota_src.
# Using the raw LINK_LIBRARIES property avoids making these part of dakota_src's
# exported interface, which would otherwise require exporting/installing them
# through DakotaTargets as public requirements.
set_property(TARGET dakota_src APPEND PROPERTY LINK_LIBRARIES dakota_parser_lib)
set_property(TARGET dakota_src APPEND PROPERTY LINK_LIBRARIES dakota_ir)
list(APPEND EXPORT_TARGETS dakota_util)
list(APPEND DAKOTA_LIBS dakota_util dakota_ir)
if(DAKOTA_MODULE_SURROGATES)
  target_link_libraries(dakota_src dakota_surrogates)
  #list(APPEND DAKOTA_PKG_LIBS dakota_surrogates)
  list(APPEND EXPORT_TARGETS dakota_surrogates)
  list(APPEND DAKOTA_LIBS dakota_surrogates)
endif()


DakotaApplyMPISettings(dakota_src)
if(DAKOTA_DISABLE_FPE_TRAPS)
  target_compile_definitions(dakota_src PUBLIC DAKOTA_DISABLE_FPE_TRAPS)
endif()
if(HAVE_AMPL)
  # Enforce AMPL config header creation prior to compiling dakota sources
  add_dependencies(dakota_src amplsolver)
endif()

if( HAVE_ROL )
  list(APPEND DAKOTA_INCDIRS ${ROL_INCLUDE_DIRS})
  # Add Teuchos core source directory for ROL compatibility layer
  list(APPEND DAKOTA_INCDIRS ${CMAKE_SOURCE_DIR}/packages/external/trilinos/packages/teuchos/core/src)
  # Add Teuchos generated config headers directory
  list(APPEND DAKOTA_INCDIRS ${CMAKE_BINARY_DIR}/packages/external/trilinos/packages/teuchos/core/src)
  # Add TeuchosNumerics source directory for ROL linear algebra compatibility
  list(APPEND DAKOTA_INCDIRS ${CMAKE_SOURCE_DIR}/packages/external/trilinos/packages/teuchos/numerics/src)
  # Add TeuchosParameterList source directory for ROL parameterlist compatibility
  list(APPEND DAKOTA_INCDIRS ${CMAKE_SOURCE_DIR}/packages/external/trilinos/packages/teuchos/parameterlist/src)
  # Add Teuchos generated config headers for parameterlist
  list(APPEND DAKOTA_INCDIRS ${CMAKE_BINARY_DIR}/packages/external/trilinos/packages/teuchos/parameterlist/src)
  add_definitions("-DHAVE_ROL")
  # ROL interface sources are now included directly in dakota_src (no separate library)
  # The source files are added to iterator_src in the HAVE_ROL block above (around line 800)
  # The include directory is added to DAKOTA_INCDIRS in that same block
  # Previously built as separate library but now integrated to avoid circular dependencies
  # Tests are built through src/unit/dakota_rol/ (standard Dakota unit test framework)

  # Link ROL libraries directly to dakota_src
  target_link_libraries(dakota_src ${ROL_LIBRARIES})
endif()

# Enforce library ordering
list (APPEND DAKOTA_LIBS dakota_src dakota_src_fortran)


# Build a list of Dakota link libraries, encouraging order for QUESO, GSL
set(DAKOTA_ALL_LIBS ${DAKOTA_LIBS})
list(APPEND DAKOTA_ALL_LIBS ${DAKOTA_PKG_LIBS})
list(APPEND DAKOTA_ALL_LIBS ${DAKOTA_EXTPROJ_LIBS})
# We do not put Boost targets in EXT_TPL_LIBS
list(APPEND DAKOTA_ALL_LIBS ${EXT_TPL_LIBS})

# dakota_src uses symbols from all vendored package, external-project, and
# external TPL libraries. Linking them here embeds DT_NEEDED entries in
# libdakota_src.so so the dynamic linker loads them whenever libdakota_src.so
# is loaded — including from Python extension modules via dlopen, which doesn't
# pre-load these libraries the way the dakota executable does through
# DAKOTA_ALL_LIBS. EXT_TPL_LIBS covers GSL (needed by libqueso.so), LAPACK/BLAS
# (needed by libpecos_src.so/libnpsol.so), MPI, HDF5, etc.
# set_property is used (not target_link_libraries) because LINK_LIBRARIES is not
# exported, so items need not be in the DakotaTargets export set.
set_property(TARGET dakota_src APPEND PROPERTY LINK_LIBRARIES
  ${DAKOTA_PKG_LIBS} ${DAKOTA_EXTPROJ_LIBS} ${EXT_TPL_LIBS})

# --- Explicit dependencies for Dakota core libraries

if(HAVE_ACRO)
  target_link_libraries(dakota_src utilib colin interfaces scolib)
endif()

if(HAVE_NOWPAC)
  # NLOPT ExternalProject to be downloaded, built, and installed
  # before building Dakota sources
  if(NOT HAVE_EXTERNAL_NOWPAC)
    add_dependencies(dakota_src NLOPT)
  endif()
  # BMA: Why are we linking to something in a source dir?
  #target_link_libraries(dakota_src ${DAKOTA_NOWPAC_ROOT_DIR}/snowpac/lib/libnowpac.a)
  # This will only work for in-build NOWPACK for now:
  target_link_libraries(dakota_src ${NOWPAC_BINARY_DIR}/nowpac/lib/libnowpac.a)
  # Can't do following as not exported
  #target_link_libraries(dakota_src nowpac)
endif()

# EXTRA_TPL_LIBS doesn't suffice, due to symbols needed by ParallelLibrary
if (DAKOTA_MODELCENTER)
  target_link_libraries(dakota_src PHXCppApi)
endif()

# Force MUQ to build before Dakota source needing it:
if(HAVE_MUQ)
  add_dependencies(dakota_src muqModeling)
endif()

#--- Add Dakota executables, with custom commands and properties

add_executable(dakota main.cpp)
add_executable(dakota_restart_util restart_util.cpp)
add_executable(dakota_library_mode library_mode.cpp)
if (DAKOTA_HAVE_MPI)
  add_executable(dakota_library_split library_split.cpp)
  target_link_libraries(dakota_library_split ${DAKOTA_ALL_LIBS})
  target_link_libraries(dakota_library_split dakota_parser_lib)
  DakotaApplyMPISettings(dakota_library_split)
  install(TARGETS dakota_library_split DESTINATION bin)
endif()

#add_executable(test_sv test_stringvars.cpp)
#target_link_libraries(test_sv ${DAKOTA_ALL_LIBS})

if(DAKOTA_PYBIND11 AND
   (DAKOTA_PYTHON_DIRECT_INTERFACE OR DAKOTA_PYTHON_SURROGATES OR
    HAVE_EXT_PYTHON_METHOD))
  target_link_libraries(dakota pybind11::embed)
  target_link_libraries(dakota_restart_util pybind11::embed)
  target_link_libraries(dakota_library_mode pybind11::embed)
  if (DAKOTA_HAVE_MPI)
    target_link_libraries(dakota_library_split pybind11::embed)
  endif()
endif()

if(DAKOTA_DLL_API)
  if (DAKOTA_MODELCENTER)
    # setup link dirs before inclusion of dll_api library
    link_directories(
      "${Dakota_SOURCE_DIR}/examples/linked_interfaces/ModelCenter/lib/i686-cygwin-cygwinNT")
  endif()
  add_executable(dll_tester dll_tester.cpp)
  
  target_link_libraries(dll_tester dakota_dll_api)
  if(DAKOTA_PYBIND11 AND
     (DAKOTA_PYTHON_DIRECT_INTERFACE OR DAKOTA_PYTHON_SURROGATES OR
      HAVE_EXT_PYTHON_METHOD))
    target_link_libraries(dll_tester pybind11::embed)
  endif()
  if (DAKOTA_MODELCENTER)
    # likely not needed due to CMake dependency management of dakota_dll_api library
    target_link_libraries(dll_tester PHXCppApi)
  endif()
endif()

  
if(DAKOTA_SCILAB)
  set_target_properties(dakota PROPERTIES LINK_FLAGS "${SCI_LINK_FLAGS}")
  set_target_properties(dakota_restart_util PROPERTIES LINK_FLAGS "${SCI_LINK_FLAGS}")
  set_target_properties(dakota_library_mode PROPERTIES LINK_FLAGS "${SCI_LINK_FLAGS}")
endif()


target_link_libraries(dakota ${DAKOTA_ALL_LIBS})
target_link_libraries(dakota dakota_parser_lib)
DakotaApplyMPISettings(dakota)
target_link_libraries(dakota_restart_util ${DAKOTA_ALL_LIBS})
target_link_libraries(dakota_restart_util dakota_parser_lib)
DakotaApplyMPISettings(dakota_restart_util)
target_link_libraries(dakota_library_mode ${DAKOTA_ALL_LIBS})
target_link_libraries(dakota_library_mode dakota_parser_lib)
DakotaApplyMPISettings(dakota_library_mode)
if(DAKOTA_DLL_API)
  target_link_libraries(dll_tester ${DAKOTA_ALL_LIBS})
  target_link_libraries(dll_tester dakota_parser_lib)
  DakotaApplyMPISettings(dll_tester)
endif()


#include(InstallRequiredSystemLibraries)
#include(GetPrerequisites)
#list_prerequisites(${CMAKE_CURRENT_BINARY_DIR}/dakota)

install(TARGETS dakota_src_fortran EXPORT ${ExportTarget} DESTINATION lib)
install(TARGETS dakota_src EXPORT ${ExportTarget} DESTINATION lib)
install(TARGETS dakota dakota_restart_util EXPORT DESTINATION bin)
install(TARGETS dakota_library_mode DESTINATION bin)
#if(DAKOTA_MODULE_SURROGATES)
#  install(TARGETS dakota_surrogates EXPORT ${ExportTarget} DESTINATION lib)
#endif(DAKOTA_MODULE_SURROGATES)
file(GLOB Dakota_hdr *.hpp *.h)
install(FILES ${Dakota_hdr}
  DESTINATION include)
# We don't install NIDR_keywds0.hpp as is not needed by clients
install(FILES dakota.xsd dakota.xml 
  DESTINATION bin)

if (DAKOTA_DLL_API)
  add_library(dakota_dll_api dakota_dll_api.cpp)
  target_link_libraries(dakota_dll_api ${DAKOTA_ALL_LIBS})
  target_link_libraries(dakota_dll_api dakota_parser_lib)
  install(TARGETS dakota_dll_api DESTINATION lib)
  DakotaApplyMPISettings(dakota_dll_api)
endif()


# --- Define variables used for export Makefiles
# TODO: use these variables/names in the Trilinos block below

get_directory_property(Dakota_DEFS COMPILE_DEFINITIONS) 
set(Dakota_DEFINES ${Dakota_DEFS} CACHE INTERNAL 
  "Dakota preprocessor defines") 

# Includes from the source and build tree (will be installed)
set(Dakota_INCLUDE_DIRS ${DAKOTA_INCDIRS} CACHE INTERNAL 
  "Dakota source and build include directories") 
# External includes
set(Dakota_TPL_INCLUDE_DIRS ${EXT_TPL_INCDIRS} CACHE INTERNAL 
  "Dakota external TPL include directories") 

# Paths to libraries in the build tree (will be installed)
# Generate a list of build tree lib dirs; this will duplicate motif,
# teuchos, queso, potentially
##foreach(dpl ${DAKOTA_LIBS} ${DAKOTA_PKG_LIBS})
##  get_target_property(dpl_loc ${dpl} LOCATION)
##  get_filename_component(dpl_path ${dpl_loc} PATH)
##  list(APPEND DAKOTA_LIBDIRS ${dpl_path})
##endforeach()

set(Dakota_LIBRARY_DIRS ${DAKOTA_LIBDIRS} CACHE INTERNAL 
  "Dakota build-time library directories") 
# External libraries
set(Dakota_TPL_LIBRARY_DIRS ${EXT_TPL_LIBDIRS} CACHE INTERNAL 
  "Dakota external TPL library directories") 

# Any library that will be installed with Dakota, including Queso
set(Dakota_LIBRARIES ${DAKOTA_LIBS} ${DAKOTA_PKG_LIBS} ${DAKOTA_EXTPROJ_LIBS} 
  CACHE INTERNAL "Dakota libraries") 

# Libraries that will be on the system
# We add Boost libraries by path/name here for Makefile.export purposes
set(Dakota_TPL_LIBRARIES ${EXT_TPL_LIBS} ${Boost_LIBRARIES}
  CACHE INTERNAL "Dakota TPL libraries") 
 
message(STATUS "Dakota_LIBRARIES: ${Dakota_LIBRARIES}")
message(STATUS "Dakota_TPL_LIBRARIES: ${Dakota_TPL_LIBRARIES}")


# dakota.version Python module
if(DAKOTA_PYTHON_STUDY OR DAKOTA_PYTHON_WRAPPER)
  pybind11_add_module(version python/version/DakotaVersionPython.cpp)
  add_dependencies(version dakota_python_package)
  target_link_libraries(version PRIVATE dakota_src)
  target_link_libraries(version PRIVATE ${DAKOTA_PKG_LIBS} ${DAKOTA_EXTPROJ_LIBS})
  target_link_libraries(version PRIVATE ${Dakota_TPL_LIBRARIES})

  set(_dakota_python_version_dir
    "${DAKOTA_PYTHON_PATH}/dakota/version")
  set_target_properties(version PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${_dakota_python_version_dir}"
    RUNTIME_OUTPUT_DIRECTORY "${_dakota_python_version_dir}"
    ARCHIVE_OUTPUT_DIRECTORY "${_dakota_python_version_dir}")
  foreach(_dakota_cfg ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER "${_dakota_cfg}" _dakota_cfg_upper)
    set_target_properties(version PROPERTIES
      "LIBRARY_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_version_dir}"
      "RUNTIME_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_version_dir}"
      "ARCHIVE_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_version_dir}")
  endforeach()

  if(APPLE)
    set_target_properties(version PROPERTIES
      LINK_FLAGS "-undefined dynamic_lookup"
      INSTALL_RPATH "@loader_path;@loader_path/../../../../../lib;@loader_path/../../../../../lib64;@loader_path/../../../../../bin")
  elseif(UNIX)
    set_target_properties(version PROPERTIES INSTALL_RPATH
      "\$ORIGIN;\$ORIGIN/../../../../../lib;\$ORIGIN/../../../../../lib64;\$ORIGIN/../../../../../bin")
  endif()
  install(TARGETS version EXPORT ${ExportTarget}
    DESTINATION share/dakota/Python/dakota/version/)
  install(FILES ${Dakota_SOURCE_DIR}/python/dakota/version/__init__.py
    DESTINATION share/dakota/Python/dakota/version)
endif()

# Top-level dakota.environment Python module
if(DAKOTA_PYTHON_WRAPPER)
  # NOTE: Library name "environment" is really generic due to overly
  # simple Python packaging scheme we're using; revisit.
  # TODO: Need to always compile libs PIC when using Python
  # TODO: Consider -undefined dynamic_lookup link flag on Mac
  pybind11_add_module(environment python/environment/DakotaEnvironmentPython.cpp)
  add_dependencies(environment dakota_python_package)
  # TODO: transitive includes when merging from devel
#  target_include_directories(surrogates PRIVATE ${Teuchos_INCLUDE_DIRS})
  target_include_directories(environment PRIVATE
    ${PYBIND11_JSON_ROOT_DIR}/include)
  target_link_libraries(environment PRIVATE dakota_src)
  target_link_libraries(environment PRIVATE dakota_parser_lib)
  target_link_libraries(environment PRIVATE ${DAKOTA_PKG_LIBS} ${DAKOTA_EXTPROJ_LIBS})
  target_link_libraries(environment PRIVATE ${Dakota_TPL_LIBRARIES})

  set(_dakota_python_environment_dir
    "${DAKOTA_PYTHON_PATH}/dakota/environment")
  set_target_properties(environment PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${_dakota_python_environment_dir}"
    RUNTIME_OUTPUT_DIRECTORY "${_dakota_python_environment_dir}"
    ARCHIVE_OUTPUT_DIRECTORY "${_dakota_python_environment_dir}")
  foreach(_dakota_cfg ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER "${_dakota_cfg}" _dakota_cfg_upper)
    set_target_properties(environment PROPERTIES
      "LIBRARY_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_environment_dir}"
      "RUNTIME_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_environment_dir}"
      "ARCHIVE_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_environment_dir}")
  endforeach()

  # The generated link.txt has too long a single argument to RPATH
  if(DAKOTA_SPLIT_ENVIRONMENT_LINK_TXT)
    add_custom_command(TARGET environment PRE_LINK
      COMMAND ${CMAKE_COMMAND}
      ARGS -P ${Dakota_SOURCE_DIR}/cmake/DakotaSplitEnvironmentLinkTxt.cmake
    )
  endif()

  if (APPLE)
    set_target_properties(environment PROPERTIES
      LINK_FLAGS "-undefined dynamic_lookup"
      INSTALL_RPATH "@loader_path;@loader_path/../../../../../lib;@loader_path/../../../../../lib64;@loader_path/../../../../../bin")
  elseif (UNIX)
    set_target_properties(environment PROPERTIES INSTALL_RPATH
      "\$ORIGIN;\$ORIGIN/../../../../../lib;\$ORIGIN/../../../../../lib64;\$ORIGIN/../../../../../bin")
  endif()
  install(TARGETS environment EXPORT ${ExportTarget}
    DESTINATION share/dakota/Python/dakota/environment/)
  install(FILES __init__.py DESTINATION share/dakota/Python/dakota/environment)
endif()

# DI/library-mode dakota.study Python module
if(DAKOTA_PYTHON_STUDY)
  set(dakota_study_python_src
    python/study/DakotaStudyPython.cpp
    python/study/StudyPythonIRHelpers.cpp
    python/study/BindStudyConfig.cpp
    python/study/BindVariables.cpp
    python/study/BindResponse.cpp
    python/study/BindInterface.cpp
    python/study/BindModel.cpp
    python/study/BindIterator.cpp
    python/study/BindStudy.cpp)
  pybind11_add_module(_study ${dakota_study_python_src})
  add_dependencies(_study dakota_python_package)
  target_include_directories(_study PRIVATE
    ${PYBIND11_JSON_ROOT_DIR}/include)
  target_link_libraries(_study PRIVATE dakota_src)
  target_link_libraries(_study PRIVATE dakota_parser_lib)
  target_link_libraries(_study PRIVATE ${DAKOTA_PKG_LIBS} ${DAKOTA_EXTPROJ_LIBS})
  target_link_libraries(_study PRIVATE ${Dakota_TPL_LIBRARIES})

  set(_dakota_python_study_dir
    "${DAKOTA_PYTHON_PATH}/dakota/study")
  set_target_properties(_study PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${_dakota_python_study_dir}"
    RUNTIME_OUTPUT_DIRECTORY "${_dakota_python_study_dir}"
    ARCHIVE_OUTPUT_DIRECTORY "${_dakota_python_study_dir}")
  foreach(_dakota_cfg ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER "${_dakota_cfg}" _dakota_cfg_upper)
    set_target_properties(_study PROPERTIES
      "LIBRARY_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_study_dir}"
      "RUNTIME_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_study_dir}"
      "ARCHIVE_OUTPUT_DIRECTORY_${_dakota_cfg_upper}" "${_dakota_python_study_dir}")
  endforeach()

  if (APPLE)
    set_target_properties(_study PROPERTIES
      LINK_FLAGS "-undefined dynamic_lookup"
      INSTALL_RPATH "@loader_path;@loader_path/../../../../../lib;@loader_path/../../../../../lib64;@loader_path/../../../../../bin")
  elseif (UNIX)
    set_target_properties(_study PROPERTIES INSTALL_RPATH
      "\$ORIGIN;\$ORIGIN/../../../../../lib;\$ORIGIN/../../../../../lib64;\$ORIGIN/../../../../../bin")
  endif()
  install(TARGETS _study EXPORT ${ExportTarget}
    DESTINATION share/dakota/Python/dakota/study/)
  install(FILES ${Dakota_SOURCE_DIR}/python/dakota/study/__init__.py
    DESTINATION share/dakota/Python/dakota/study)
endif()


if (DAKOTA_API_JAVA)
  add_subdirectory(api/java)
endif()

if(DAKOTA_ENABLE_TESTS AND BUILD_TESTING)
  add_subdirectory(unit)
endif()


if(DAKOTA_PLUGIN_DEMOS)
  include(DakotaPluginDemos)
  add_definitions("-DDAKOTA_PLUGIN_DEMOS")
  # TODO: install build plugins when installing Dakota
endif()
install(FILES plugins/DakotaInterfaceAPI.hpp DESTINATION include)
install(DIRECTORY plugins DESTINATION share/dakota PATTERN "pybind11" EXCLUDE)


# --- Pass some data back to Trilinos

if (BUILD_IN_TRILINOS)

  # All include directories needed for Dakota
  # TODO: clients use Dakota_INCLUDE_DIRS and DAKOTA_TPL_INCLUDE_DIRS instead...
  get_directory_property(Dakota_INC_DIRS INCLUDE_DIRECTORIES)
  set(Dakota_INCLUDE_DIRS ${Dakota_INC_DIRS} CACHE INTERNAL 
    "Dakota include directories")

  # Link directories needed for queso, GSL
  set(Dakota_LINK_DIRS ${DAKOTA_LIBDIRS} ${EXT_TPL_LIBDIRS}
    CACHE INTERNAL "Dakota link directories")

  # Libraries built in Dakota CMake (can't include EXTPROJ libs here)
  set(Dakota_LIBS ${DAKOTA_LIBS} ${DAKOTA_PKG_LIBS})
  # Remove the Teuchos libraries
  list(REMOVE_ITEM Dakota_LIBS ${Teuchos_LIBRARIES})
  set(Dakota_LIBRARIES ${Dakota_LIBS} CACHE INTERNAL 
    "Dakota libraries")

  # Libraries built outside of Dakota CMake
  set(Dakota_EXTRA_LIBRARIES ${DAKOTA_EXTPROJ_LIBS} ${EXT_TPL_LIBS}
    CACHE INTERNAL "Dakota extra libraries")
  message(STATUS 
    "Export targets to <export-name> = ${ExportTarget}: ${EXPORT_TARGETS}"
    )
endif()


# Describes where CMake will look during FindPackage
# http://www.cmake.org/cmake/help/v2.8.9/cmake.html#command:find_package
if(WIN32 AND NOT CYGWIN)
  set(DEF_INSTALL_CMAKE_DIR cmake)
else()
  set(DEF_INSTALL_CMAKE_DIR lib/cmake/Dakota)
endif()
set(Dakota_INSTALL_CMAKE_DIR ${DEF_INSTALL_CMAKE_DIR} CACHE PATH
  "Installation directory for Dakota's CMake files")

# Generate export Makefile 
include(WriteExportMakefile) 
WriteExportMakefile() 
install(FILES ${Dakota_BINARY_DIR}/src/Makefile.export.Dakota.install 
  DESTINATION include RENAME Makefile.export.Dakota) 

# Unconditionally export targets to detect problems before Trilinos does
export(TARGETS ${EXPORT_TARGETS} FILE
  "${Dakota_BINARY_DIR}/DakotaTargets.cmake")

# Workaround until we fix Dakota's overall use of exports
if(ExportTarget STREQUAL DakotaTargets)
  message(STATUS 
    "Installing Dakota exported targets to ${Dakota_INSTALL_CMAKE_DIR}")
  install(EXPORT ${ExportTarget} DESTINATION ${Dakota_INSTALL_CMAKE_DIR})
endif()


# http://www.cmake.org/cmake/help/git-master/manual/cmake-packages.7.html#package-configuration-file
# http://www.cmake.org/cmake/help/git-master/module/CMakePackageConfigHelpers.html#module:CMakePackageConfigHelpers
include(CMakePackageConfigHelpers)
write_basic_package_version_file(
  "${Dakota_BINARY_DIR}/DakotaVersion.cmake"
  VERSION "${Dakota_VERSION_TRIPLE}"
  COMPATIBILITY AnyNewerVersion
  )

set(Dakota_INCLUDE_INSTALL_DIR include)
set(Dakota_LIB_INSTALL_DIR lib)

configure_package_config_file(
  ${Dakota_SOURCE_DIR}/cmake/DakotaConfig.cmake.in 
  ${Dakota_BINARY_DIR}/DakotaConfig.cmake
  INSTALL_DESTINATION ${Dakota_INSTALL_CMAKE_DIR}
  PATH_VARS Dakota_INCLUDE_INSTALL_DIR Dakota_LIB_INSTALL_DIR
)

install(
  FILES 
  "${Dakota_BINARY_DIR}/DakotaVersion.cmake" 
  "${Dakota_BINARY_DIR}/DakotaConfig.cmake" 
  DESTINATION "${Dakota_INSTALL_CMAKE_DIR}"
  )
