include(DakotaUnitTest)

dakota_add_unit_test(NAME dakota_di_construction
  SOURCES di_construction.cpp
  LINK_DAKOTA_LIBS
  LINK_LIBS )
# Forked-driver tests look for the text_book test driver here.
set_property(TEST dakota_di_construction APPEND PROPERTY
  ENVIRONMENT "DAKOTA_TEXT_BOOK=$<TARGET_FILE:text_book>")

# --- DI demo programs (src/di_*_demo.cpp)
# Build and run each demo so API drift (e.g. JSON fragment shapes) is caught by
# CTest. The demos have their own main(), so they do not use
# dakota_add_unit_test (which links gtest_main); link setup mirrors that helper.
# Each demo runs in its own directory (demos write params/results/output
# files) with the test-driver directory on PATH for forked drivers. src/unit is
# only configured with DAKOTA_ENABLE_TESTS, which also adds test/ (where the
# driver targets are defined).
#
#   dakota_add_di_demo(<name> [DRIVER <test-driver-target>]
#                      [LAUNCHER <cmd>...])
function(dakota_add_di_demo name)
  cmake_parse_arguments(DEMO "" "DRIVER" "LAUNCHER" ${ARGN})
  set(target dakota_di_${name}_demo)

  add_executable(${target} ${Dakota_SOURCE_DIR}/src/di_${name}_demo.cpp)
  target_link_libraries(${target} PRIVATE
    ${Dakota_LIBRARIES} ${Dakota_TPL_LIBRARIES})
  if(TARGET dakota_parser_lib)
    target_link_libraries(${target} PUBLIC dakota_parser_lib)
  endif()
  if(TARGET dakota_ir AND NOT APPLE)
    target_link_libraries(${target} PUBLIC dakota_ir)
  endif()
  if(DAKOTA_PYBIND11 AND
     (DAKOTA_PYTHON_DIRECT_INTERFACE OR DAKOTA_PYTHON_SURROGATES OR
      HAVE_EXT_PYTHON_METHOD))
    target_link_libraries(${target} PRIVATE pybind11::embed)
  endif()
  DakotaApplyMPISettings(${target})

  set(run_dir "${CMAKE_CURRENT_BINARY_DIR}/${name}_demo")
  file(MAKE_DIRECTORY "${run_dir}")
  add_test(NAME ${target}
    COMMAND ${DEMO_LAUNCHER} $<TARGET_FILE:${target}>
    WORKING_DIRECTORY "${run_dir}")
  set_property(TEST ${target} PROPERTY LABELS Unit)
  if(DEMO_DRIVER)
    # Prepend at test time with the platform's path separator, rather than
    # capturing PATH when CMake configures.
    set_property(TEST ${target} PROPERTY ENVIRONMENT_MODIFICATION
      "PATH=path_list_prepend:$<TARGET_FILE_DIR:${DEMO_DRIVER}>")
  endif()
endfunction()

dakota_add_di_demo(construction DRIVER text_book)
dakota_add_di_demo(nested_model DRIVER text_book)

if(HAVE_DOT)
  dakota_add_di_demo(concurrent_meta_iterator DRIVER quasi_sine_fcn)
endif()

# The MPI demo writes its own driver script and needs MPI_Init via a launcher.
# It runs on DAKOTA_DI_MPI_DEMO_NUMPROCS ranks (default 2, so a communicator
# with more than one rank is exercised), capped at MPIEXEC_MAX_NUMPROCS.
if(DAKOTA_HAVE_MPI AND MPIEXEC_EXECUTABLE)
  set(DAKOTA_DI_MPI_DEMO_NUMPROCS 2 CACHE STRING
    "Number of MPI ranks for the dakota_di_mpi_communicator_demo test")
  set(mpi_demo_numprocs ${DAKOTA_DI_MPI_DEMO_NUMPROCS})
  if(MPIEXEC_MAX_NUMPROCS AND mpi_demo_numprocs GREATER MPIEXEC_MAX_NUMPROCS)
    set(mpi_demo_numprocs ${MPIEXEC_MAX_NUMPROCS})
  endif()
  dakota_add_di_demo(mpi_communicator
    LAUNCHER ${MPIEXEC_EXECUTABLE} ${MPIEXEC_NUMPROC_FLAG} ${mpi_demo_numprocs}
             ${MPIEXEC_PREFLAGS})
  set_property(TEST dakota_di_mpi_communicator_demo PROPERTY
    PROCESSORS ${mpi_demo_numprocs})
endif()
