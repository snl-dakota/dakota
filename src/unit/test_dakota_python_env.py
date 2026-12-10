#  _______________________________________________________________________
#
#  Dakota: Explore and predict with confidence.
#  Copyright 2014-2025
#  National Technology & Engineering Solutions of Sandia, LLC (NTESS).
#  This software is distributed under the GNU Lesser General Public License.
#  For more information, see the README file in the top Dakota directory.
#  _______________________________________________________________________


# Tests of top-level Dakota Python interface
import json
import os
#import numpy as np # DTS: looks like numpy is already imported if Dakota
# is built with Numpy because get_variables_values_np(daklib) works fine
# when this import is commented out


# NOTE: users would see:
#   import dakota.environment as dakenv
print("importing")
import dakota.environment as dakenv
import dakota.version as dakver

# DTS: changed input variable dictionary name from kwargs to params
# because it is a dict that contains the contents of the Dakota
# parameters file and not an arbitrary list of keyword arguments.
def text_book(params):

    num_fns = params['functions']
    x = params['cv']
    ASV = params['asv']

    retval = {}

    if (ASV[0] & 1): # **** f:
        fn = 0.0
        for val in x:
            fn += pow(val - 1.0, 4)
        retval['fns'] = [fn]

    # The gradient format causes Dakota to complain that the matrix must have 1 row ...
    # I think it does. ? 
    if (ASV[0] & 2): # **** df/dx:
        g = []
        for val in x:
            g.append(4.0 * pow(val - 1.0, 3))
        retval['fnGrads'] = [g]

    if (ASV[0] & 4): # **** d^2f/dx^2:
        raise("Hessians not currently supported for this driver.")

    return retval


def text_book_fn_only(params):

    retval = {}

    all_vals = text_book(params)
    retval['fns'] = all_vals['fns']

    return retval

# Probably don't want / need this...
def test_cmd():
    print("\n+++ Constructing CommandLine...\n")
    dakcmd = dakenv.CommandLine("test_dakota_python_env.in")
    print("\n+++ Running CommandLine...\n")
    dakcmd.execute()
    print("\n+++ Done CommandLine.\n")

# This should be a better path
def test_lib():
    text_book_input = """
        environment,
          results_output
            hdf5
            results_output_file = 'test.dakota'
        method,
          output silent
          max_function_evaluations 500
          ncsu_direct
            min_boxsize_limit 1.e-20
            volume_boxsize_limit 1.e-20
        model
          single
            interface_pointer = 'I2'
        variables,
          continuous_design = 3
            initial_point  -2.3    2.3   0.23
            upper_bounds   10.0   10.0   10.0
            lower_bounds  -10.0  -10.0  -10.0
            descriptors     'x1'  'x2'   'x3'

        interface,
          id_interface = 'I1'
          python
            analysis_driver = 'interface_id_1'

        interface,
          id_interface = 'I2'
          python
            analysis_driver = 'interface_id_2'

        interface,
          id_interface = 'I3'
          direct
            analysis_driver = 'text_book'

        responses,
          num_objective_functions = 1
          no_gradients
          no_hessians
"""

    print("\n+++ Constructing dakota.environment.study...\n")
    
    #### Need to test this use case too - RWH ####
    # DTS: This works fine.
    #daklib = dakenv.study(callback=text_book, input_string = text_book_input)

    # Try a collection of callbacks
    multiple_callbacks = {"interface_id_1": text_book,
                          "interface_id_2": text_book_fn_only}

    daklib = dakenv.study(callbacks=multiple_callbacks,
                               input_string=text_book_input)

    print("\n+++ Running dakota.environment.study...\n")
    daklib.execute()

    # Close the HDF5 results file explicitly so it can be read in this Python
    # session.  Without this, the file stays open until the LibraryEnvironment
    # object is garbage-collected, and CPython does not guarantee *when* that
    # happens — even an explicit `del daklib` may not be enough.
    # close() calls OutputManager::close_results_db(), which is idempotent.
    daklib.close()

    print("\n+++ Final Functions:\n")
    print("\tUsing free fn: " + str(dakenv.get_response_fn_val(daklib)))
    resp_res = daklib.response_results()
    print("\tUsing wrapped objs: " + str(resp_res.function_value(0)))
    assert(resp_res.function_value(0) < 1.e-20)

    vars_res = daklib.variables_results()
    print("\tNumber active continuous variables: " + str(vars_res.num_active_cv()))
    assert(vars_res.num_active_cv() == 3)

    # --- Requires numpy
    # DTS: numpy variable read working -- commenting out for those who are not
    # building Dakota with Numpy
    #dak_vars = dakenv.get_variable_values_np(daklib)
    #print(dak_vars)

    # --- Default: uses python arrays # DTS: this is a list
    dak_vars2 = dakenv.get_variable_values(daklib)
    #print("Python object dak_vars2 is a " + str(type(dak_vars2)) + ".")
    #print(dak_vars2)

    target = 1.0;
    max_tol = 1.e-4;
    assert(abs((dak_vars2[0] - target)/target) < max_tol)
    assert(abs((dak_vars2[1] - target)/target) < max_tol)
    assert(abs((dak_vars2[2] - target)/target) < max_tol)

    print("\n+++ Done LibEnv.\n")

    # Conditionally test values written to the h5 file if h5py is available.
    # The study uses 'results_output hdf5' above, and daklib.close() was called
    # after execute() to flush and close the file before we read it here.
    test_dakota_has_hdf5_and_h5py = True
    try:
        import h5py
        print("Module h5py imported.\n")
    except ImportError:
        print("Module h5py not found. Skipping check of hdf5 file values.\n")
        test_dakota_has_hdf5_and_h5py = False

    test_dakota_has_hdf5_and_h5py &= os.path.exists("test.dakota.h5")

    if test_dakota_has_hdf5_and_h5py:
        with h5py.File("test.dakota.h5", "r") as h:
            hresps = h["/methods/NO_METHOD_ID/results/execution:1/best_objective_functions"]
            hvars  = h["/methods/NO_METHOD_ID/results/execution:1/best_parameters/continuous"]
            assert(hresps[0] < 1.e-20)
            assert(abs((hvars[0] - target)/target) < max_tol)
            assert(abs((hvars[1] - target)/target) < max_tol)
            assert(abs((hvars[2] - target)/target) < max_tol)

    print("\n+++ Done HDF5 check.\n")


def test_lib_json_object():
    json_input_path = "test_dakota_python_env.json"

    with open(json_input_path, "r") as fp:
        study_json = json.load(fp)

    print("\n+++ Constructing dakota.environment.study from JSON object...\n")
    daklib = dakenv.study(callback=text_book, input_json=study_json)

    print("\n+++ Running dakota.environment.study from JSON object...\n")
    daklib.execute()

    resp_res = daklib.response_results()
    assert(resp_res.function_value(0) >= 0.0)

    print("\n+++ Done JSON LibEnv.\n")


def test_lib_restart():
    """Test the read_restart parameter of the study constructor.

    1. Run a small sampling study that writes a restart file.
    2. Re-run with read_restart pointing at that file; the evaluator
       raises an error so any *new* evaluation would fail.  If all
       evaluations come from the restart file the study succeeds.
    """
    import tempfile, shutil

    workdir = tempfile.mkdtemp(prefix='dak_restart_')
    rst_file = os.path.join(workdir, 'dakota.rst')

    sampling_input = """
        method,
          sampling
            sample_type lhs
            samples = 5
            seed = 42
        variables,
          uniform_uncertain = 2
            lower_bounds  -2.0  -2.0
            upper_bounds   2.0   2.0
            descriptors   'x1'  'x2'
        interface,
          python
            analysis_driver = 'tb'
        responses,
          response_functions = 1
          no_gradients
          no_hessians
"""

    call_count = [0]

    def tb(params):
        call_count[0] += 1
        x = params['cv']
        fn = sum((v - 1.0)**4 for v in x)
        return {'fns': [fn]}

    print("\n+++ Restart test: initial run (should evaluate 5 points)...\n")
    env1 = dakenv.study(callback=tb, input_string=sampling_input)
    env1.execute()
    assert(call_count[0] == 5), f"Expected 5 evaluations, got {call_count[0]}"

    # The restart file is written to cwd; move it to our workdir
    if os.path.exists('dakota.rst'):
        shutil.move('dakota.rst', rst_file)

    def tb_fail(params):
        raise RuntimeError('Should not be called -- all evals from restart')

    print("\n+++ Restart test: restart run (no new evaluations expected)...\n")
    env2 = dakenv.study(callback=tb_fail, input_string=sampling_input,
                        read_restart=rst_file)
    env2.execute()

    # Clean up
    shutil.rmtree(workdir, ignore_errors=True)
    print("\n+++ Restart test passed.\n")

if __name__ == "__main__":

    print("\n+++ Dakota version:\n")
    dakver.print_version()

    # TODO: these encapsulate the objects so timing info is printed
    # with each test case; better manage destructors.
    test_cmd()
    test_lib()
    test_lib_json_object()
    test_lib_restart()
