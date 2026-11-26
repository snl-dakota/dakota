#!/usr/bin/perl
#
#  A Perl script to diff the baseline dakota results file with a newly
#  generated dakota results file.  The script searches for specific
#  strings within the results file so that the diff can be done on the
#  correct values. For example the keyword Objective is found, then
#  the value associated with the Objective Function is differenced.
#  Uses the compare function to compare numerical values within a
#  specified epsilon.
#
#########################################################################

# Usage
if (scalar(@ARGV) != 3) {
  die "Usage: dakota_diff.perl dakota_input_filename (dakota_study.in) " .
      "dakota_base_file (dakota_study.[p]base) dakota_test_output " .
      "(dakota_study.tst)";
}

# Input processing
$testin    = @ARGV[0]; # dakota input filename, e.g. dakota_dace.in
$base_file = @ARGV[1]; # baseline file name, e.g. dakota_dace.[p]base
$tst_file  = @ARGV[2]; # reduced test results file name, e.g. dakota_dace.tst

# Output setup: exit code for worst test result status (see dakota_test.perl)
my $exitcode = 0;

# Definitions
# numerical field in exponential notation
$expo = "-?\\d\\.\\d+e(?:\\+|-)\\d+"; 
# invalid numerical field
$nanre = "-?(?:[Nn][Aa][Nn]|1\\.#IND|1\\.#QNAN(?:0+e\\+000))";
$infre = "-?(?:1\\.#)?[Ii][Nn][Ff]";
$naninf = "(?:$nanre|$infre)";
#$zero_e = "0\\.0+e\\+0+"; # zero field: exponential
#$zero_f = "0+\\.?0*";     # zero field: floating point
#$zero = "(?:zero_e|zero_f)";

# numerical field printed as exponential (may contain NaN/Inf)
# (?: --> group without capture)
$e = "(?:$expo|$naninf)";
# numerical field in integer notation
$i = "-?\\d+";                     
# string variable field
$s = "[a-zA-Z0-9_-]+";

# Numerical DIFF tolerances
# Tolerance below which absolute numerical diff will be used
# Also used as PCE coefficient and Sobol index absolute ignore tolerance
$SMALL       = 1.e-8;
# Tolerance below which a correlation coefficient is treated as noise.
# Correlations are bounded to [-1, 1], so anything this small is numerically
# zero.  Used to match NaN-vs-noise and noise-vs-noise in correlation matrices.
$CORR_NOISE  = 1.e-4;
# trap division by zero for cases where small values are allowed
$ZERO        = 0.;
# Allow up to a quarter of the total abs() interval in abs diff
$ABS_EPSILON = 5.e-9; 
# Relative tolerance for other values
# get tolerance from environment, if it exists.
if (exists $ENV{'DAKDIFF_REL_EPSILON'}) {
    $REL_EPSILON = $ENV{'DAKDIFF_REL_EPSILON'};
} else {
    $REL_EPSILON = 1.e-4 ;# allow up to 0.01% numerical differences
}

# -----------------
# Process TEST file
# -----------------
open (my $DAKOTA_TEST, $tst_file)  || die "Error: Cannot open file $tst_file" ;
# determine which subtest numbers are present in the .tst file and
# compute indices for the start of each subtest
# TODO: consider a hash from subtest numbers to output
my @tst_subtest_numbers;  # subtest numbers found in .tst file  
my @tst_subtest_indices;  # line indices for start of each subtest in .tst file  
my @tst_output;           # test output for this test file
extract_test_output($DAKOTA_TEST, \@tst_subtest_numbers, \@tst_subtest_indices,
		    \@tst_output);
close ($DAKOTA_TEST);

# -----------------
# Process BASE file
# -----------------
open (my $DAKOTA_BASE, $base_file) || die "Error: Cannot open file $base_file" ;
my @base_subtest_numbers;  # subtest numbers found in base file  
my @base_subtest_indices;  # line indices for start of each subtest in baseline  
my @base_output;           # test output baseline excerpt for this test file
extract_test_output($DAKOTA_BASE, \@base_subtest_numbers,
		    \@base_subtest_indices, \@base_output);
close ($DAKOTA_BASE);


# ----------------------
# Iterate over tst tests
# ----------------------
foreach my $tst_subtest_index (0 .. $#tst_subtest_numbers) {

  my $test_num = $tst_subtest_numbers[$tst_subtest_index];
  # print the test header (dakota_*.in) if the 0-th test was run
  # TODO: would be helpful to always output for users running a single manual test
  if ($test_num == 0) {
    print "$testin\n";
  }

  # Find the index of the sub-test in the baseline data
  # TODO: consider using hash instead of linear lookup
  my $base_index = 0;
  ++$base_index until $base_subtest_numbers[$base_index] == $test_num or
                      $base_index > $#base_subtest_numbers;
  if ($base_index > $#base_subtest_numbers) {
    print "Test number " . $test_num . " missing from baseline\n";
    # SPLIT: BMA: Shouldn't this be an error?
  }
  else {
    # extract .base data for this test num
    my $base_start = $base_subtest_indices[$base_index]; 
    my $base_end   = $base_subtest_indices[$base_index + 1] - 1; 
    my @base_excerpt = @base_output[$base_start .. $base_end];

    # extract .tst data for this test num
    my $tst_start = $tst_subtest_indices[$tst_subtest_index]; 
    my $tst_end   = $tst_subtest_indices[$tst_subtest_index + 1] - 1; 
    my @tst_excerpt = @tst_output[$tst_start .. $tst_end];

    # Consider comparing total length and reporting, then reporting details
    #if ( ($base_end - $base_start) != ($tst_end - $tst_start)) {
    #  print "DIFF Test " . $test_num . " (output length mismatch)";
    #}

    # compare base to test
    compare_output($test_num, \@base_excerpt, \@tst_excerpt);
  }

}

exit $exitcode;

# --------
# End main
# --------


# Extract test output from the passed file handle and tabulate
# sub-test numbers and start/end line indices for each. This is only
# really needed for the sub-test indices anymore, so could just gulp
# in whole file.
#
# IN:  file handle to read from
# OUT: reference to array of subtest numbers found
# OUT: reference to array of subtest delineation indices
# OUT: reference to array of test output, one entry per line
sub extract_test_output {
  
  my ($file_handle, $ref_subtest_numbers, $ref_subtest_indices, $ref_output) = @_;
  my $line_index = 0;

  while (my $line = <$file_handle>) {
    # Log the test number and line index each time we encounter a new test
    if ( ($subtest_num) = $line =~ /^Test Number (\d+)/ ) {
      push @{$ref_subtest_numbers}, $subtest_num;
      push @{$ref_subtest_indices}, $line_index;
    }

    push @{$ref_output}, $line;
    $line_index++;
  }
  # put the last line in indices so we always have start/end pairs
  push @{$ref_subtest_indices}, $line_index;

}


# Compare baseline to test for passed test number, print PASS, DIFF,
# FAIL and set exitcode
sub compare_output {

  my $test_num = $_[0];
  my @base_excerpt = @{$_[1]};
  my @tst_excerpt  = @{$_[2]};

  my @base_diffs = ();
  my @test_diffs = ();
  my $test_diff = 0;
  my $test_fail = 0;

  while (scalar(@tst_excerpt) > 0 ) {
    
    # --------------------------------------
    # Test for immediate FAILure or mismatch
    # --------------------------------------

    my $base = shift @base_excerpt;
    my $test = shift @tst_excerpt;

    if ( ( ($t_test_num) = $test =~ /^Test Number (\d+)/ ) &&
	 ( ($b_test_num) = $base =~ /^Test Number (\d+)/ ) ) {

      # verify consistent test_num in base and test
      if ($b_test_num != $t_test_num) {
	print "Error: mismatch in Test Number between baseline and test\n";
	exit(-1);
      }

      # TODO: could test that the code and message are the same
      (my $test_code, $msg) = $test =~ /failed with exit code (\d+)([\(\) \w]*)$/;
      (my $base_code) = $base =~ /failed with exit code (\d+)$/;
      my $test_failed_expected     = ($test =~ /^Test Number \d+ failed as expected$/);
      my $test_succeeded_unexpectedly = ($test =~ /^Test Number \d+ succeeded unexpectedly$/);
      my $base_failed_expected     = ($base =~ /^Test Number \d+ failed as expected$/);
      if ($test =~ /^Test Number \d+ skipped/) {
	# No further parsing of test or base if skipped, but returning
	# 0 as not an error
        print "SKIP test $test_num\n";
	$exitcode = 0;
	return;
      }
      elsif ($test_succeeded_unexpectedly) {
        # WillFail=true subtest exited 0: always a FAIL
        $test_fail = 1;
        print "FAIL test $test_num (expected failure, but succeeded)\n";
        $exitcode = 105 if $exitcode < 105;
        return;
      }
      elsif ($test_failed_expected) {
        # WillFail=true subtest exited nonzero (expected)
        if ($base_failed_expected) {
          print "PASS test $test_num (failed as expected)\n";
        }
        else {
          $test_fail = 1;
          print "FAIL test $test_num (expected failure, but baseline expects success)\n";
          $exitcode = 105 if $exitcode < 105;
        }
        return;
      }
      elsif ($base_failed_expected) {
        # baseline recorded an expected failure but the test did not
        $test_fail = 1;
        print "FAIL test $test_num (baseline expects failure)\n";
        $exitcode = 96 if $exitcode < 96;
        return;
      }
      elsif ($test_code) {
	$test_fail = 1;
	# determine if test failure is consistent in baseline
	if ($base_code) {
	  print "FAIL test $test_num (consistent with baseline)\n";
	  $exitcode = 90 if $exitcode < 90;
	}
	else {
	  if (100 <= $test_code && $test_code <= 104) {
	    print "FAIL test $test_num$msg\n";
	    $exitcode = $test_code if $exitcode < $test_code;
	  }
	  else {
	    print "FAIL test $test_num (*** new ***)\n";
	    $exitcode = 105 if $exitcode < 105;
	  }
	}
      }
      elsif ($base_code) {
	$test_fail = 1;
	print "FAIL test $test_num (ran, but baseline indicates failure)\n";
	$exitcode = 96 if $exitcode < 96;
      }
      elsif (scalar(@tst_excerpt) == 0) {
	# test ran, but  there's no output
	$test_fail = 1;
	print "FAIL test $test_num (no test output)\n";
	$exitcode = 105 if $exitcode < 105;
      }

    }
    
    ####################
    # Vector extractions
    ####################

    # These extractions read until end of data table, so result in
    # advancing to next input line when detecting the end.  We
    # therefore have to loop all of them first, before going on to
    # non-vector extractions; otherwise we'll go back to top of while
    # loop and miss a line.

    # This makes the assumption that all of these always occur
    # together in the output; if not true, output will be missed

    # single quotes must be escaped here:
    my $best_equals_re = '^<<<<< Best [ \w\(\)]+=$';
    my $conf_int_re = '^Confidence Intervals';
    my $surr_re = '^Surrogate quality metrics';
    my $pce_re = 'of Polynomial Chaos Expansion for';
    my $uq_re = '^(Standardized Regression Coefficients and Coefficients of Determination \(R\^2\):|\s+(Response Level|Resp Level Set)\s+Probability Level(\s+Reliability Index\s+General Rel Index)?|\s+Response Level\s+Belief (Prob Level|Gen Rel Lev)\s+Plaus (Prob Level|Gen Rel Lev)|\s+(Probability|General Rel) Level\s+Belief Resp Level\s+Plaus Resp Level|\s+Bin Lower\s+Bin Upper\s+Density Value|[ \w]+Correlation Matrix[ \w]+input[ \w]+output\w*:|\w+ Sobol\' indices:|(Moment statistics|Variance for mean estimator:|Sample moment statistics|Double-sided tolerance interval equivalent normal statistics|95% confidence intervals) for each (response function|posterior variable):|\s+Coverage Level\s+.+)$';
    my $opt_des_re = '^Optimal design:$';

    while ( ($base =~ /${best_equals_re}/) && ($test =~ /${best_equals_re}/) ||
            ($base =~ /${conf_int_re}/) && ($test =~ /${conf_int_re}/) ||
            ($base =~ /${surr_re}/) && ($test =~ /${surr_re}/) ||
            ($base =~ /${pce_re}/)  && ($test =~ /${pce_re}/)  ||
            ($base =~ /${uq_re}/)   && ($test =~ /${uq_re}/) ||
            ($base =~ /${opt_des_re}/)   && ($test =~ /${opt_des_re}/)) {

      # General
      while ( ($base =~ /${best_equals_re}/) && ($test =~ /${best_equals_re}/) ||
	      ($base =~ /${opt_des_re}/) && ($test =~ /${opt_des_re}/) ) {
        if ($base != $test) {
          print "Error: mismatch in data header between baseline and test\n";
          exit(-1);
        }
        $b_hdr = $base; # save header in case of diffs
        $t_hdr = $test; # save header in case of diffs
        $first_diff = 0;
        $base = shift @base_excerpt; # grab next line
        $test = shift @tst_excerpt; # grab next line
        while ( ( ($t_val) = $test =~ /^\s+($e|$i|$s)/ ) &&
                ( ($b_val) = $base =~ /^\s+($e|$i|$s)/ ) ) {
          if (diff($t_val, $b_val)) {
            $test_diff = 1;
            if ($first_diff == 0) {
              $first_diff = 1;
              push @base_diffs, $b_hdr;
              push @test_diffs, $t_hdr;
            }
            push @base_diffs, $base;
            push @test_diffs, $test;
          }
          $base = shift @base_excerpt; # grab next line
          $test = shift @tst_excerpt; # grab next line
        }

        # if there's extra data in either file, mark this a DIFF
        if ( ( ($t_val) = $test =~ /^\s+($e|$i|$s)/ ) ||
             ( ($b_val) = $base =~ /^\s+($e|$i|$s)/ ) ) {
          $test_diff = 1;
          if ($first_diff == 0) {
            push @base_diffs, $b_hdr;
            push @test_diffs, $t_hdr;
          }
          while ( ($t_val) = $test =~ /^\s+($e|$i|$s)/ ) {
            push @test_diffs, $test;
            $test = shift @tst_excerpt; # grab next line
          }
          while ( ($b_val) = $base =~ /^\s+($e|$i|$s)/ ) {
            push @base_diffs, $base;
            $base = shift @base_excerpt; # grab next line
          }
        }

      }

      while ( ($base =~ /${conf_int_re}/) && ($test =~ /${conf_int_re}/) ) {
        if ($base != $test) {
          print "Error: mismatch in data header between baseline and test\n";
          exit(-1);
        }
        $b_hdr = $base; # save header in case of diffs
        $t_hdr = $test; # save header in case of diffs
        $first_diff = 0;
        $base = shift @base_excerpt; # grab next line
        $test = shift @tst_excerpt; # grab next line

	#my $ci_vals_re = '^\s*${s}:\s*\[\s*($e|$naninf),\s*($e|$naninf)\s*\]';
        while ( ( ($t_lb, $t_ub) = $test =~ /^\s*${s}:\s*\[\s*($e|$naninf),\s*($e|$naninf)\s*\]/ ) &&
                ( ($b_lb, $b_ub) = $base =~ /^\s*${s}:\s*\[\s*($e|$naninf),\s*($e|$naninf)\s*\]/ ) ) {
          if ( diff($t_lb, $b_lb) || diff($t_ub, $b_ub) ) {
            $test_diff = 1;
            if ($first_diff == 0) {
              $first_diff = 1;
              push @base_diffs, $b_hdr;
              push @test_diffs, $t_hdr;
            }
            push @base_diffs, $base;
            push @test_diffs, $test;
          }
          $base = shift @base_excerpt; # grab next line
          $test = shift @tst_excerpt; # grab next line
        }

        # if there's extra data in either file, mark this a DIFF
        if ( ( ($t_lb, $t_ub) = $test =~ /^\s*${s}:\s*\[\s*($e|$naninf),\s*($e|$naninf)\s*\]/ ) ||
             ( ($b_lb, $b_ub) = $base =~ /^\s*${s}:\s*\[\s*($e|$naninf),\s*($e|$naninf)\s*\]/ ) ) {
          $test_diff = 1;
          if ($first_diff == 0) {
            push @base_diffs, $b_hdr;
            push @test_diffs, $t_hdr;
          }
          while ( ($t_lb, $t_ub) = $test =~ /^\s*${s}:\s*\[\s*($e|$naninf),\s*($e|$naninf)\s*\]/ ) {
            push @test_diffs, $test;
            $test = shift @tst_excerpt; # grab next line
          }
          while ( ($b_lb, $b_ub) = $base =~ /^\s*${s}:\s*\[\s*($e|$naninf),\s*($e|$naninf)\s*\]/ ) {
            push @base_diffs, $base;
            $base = shift @base_excerpt; # grab next line
          }
        }

      }

      while ( ($base =~ /${surr_re}/) && ($test =~ /${surr_re}/) ) {
        if ($base != $test) {
          print "Error: mismatch in data header between baseline and test\n";
          exit(-1);
        }
        $b_hdr = $base; # save header in case of diffs
        $t_hdr = $test; # save header in case of diffs
        $first_diff = 0;
        $base = shift @base_excerpt; # grab next line
        $test = shift @tst_excerpt; # grab next line
        while ( ( ($t_val) = $test =~ /^\s*${s}\s*($e|$naninf)/ ) &&
                ( ($b_val) = $base =~ /^\s*${s}\s*($e|$naninf)/ ) ) {
          if (diff($t_val, $b_val)) {
            $test_diff = 1;
            if ($first_diff == 0) {
              $first_diff = 1;
              push @base_diffs, $b_hdr;
              push @test_diffs, $t_hdr;
            }
            push @base_diffs, $base;
            push @test_diffs, $test;
          }
          $base = shift @base_excerpt; # grab next line
          $test = shift @tst_excerpt; # grab next line
        }

        # if there's extra data in either file, mark this a DIFF
        if ( ( ($t_val) = $test =~ /^\s*${s}\s*($e|$naninf)/ ) ||
             ( ($b_val) = $base =~ /^\s*${s}\s*($e|$naninf)/ ) ) {
          $test_diff = 1;
          if ($first_diff == 0) {
            push @base_diffs, $b_hdr;
            push @test_diffs, $t_hdr;
          }
          while ( ($t_val) = $test =~ /^\s*${s}\s*($e|$naninf)/ ) {
            push @test_diffs, $test;
            $test = shift @tst_excerpt; # grab next line
          }
          while ( ($b_val) = $base =~ /^\s*${s}\s*($e|$naninf)/ ) {
            push @base_diffs, $base;
            $base = shift @base_excerpt; # grab next line
          }
        }

      }

      # SBO
      #if ( ($base =~ /^SBO Final Design Variables$/) &&
      #     ($test =~ /^SBO Final Design Variables$/) ) {
      #	 $b_hdr = $base; # save header in case of diffs
      #	 $t_hdr = $test; # save header in case of diffs
      #  $first_diff = 0;
      #  $base = shift @base_excerpt; # grab next line
      #  $test = shift @tst_excerpt; # grab next line
      #  while ( ( ($t_val) = $test =~ /^\s+\w+\s+=\s+($e)$/ ) &&
      #          ( ($b_val) = $base =~ /^\s+\w+\s+=\s+($e)$/ ) ) {
      #    if (diff($t_val, $b_val)) {
      #      $test_diff = 1;
      #	     if ($first_diff == 0) {
      #        $first_diff = 1;
      #        push @base_diffs, $b_hdr;
      #        push @test_diffs, $t_hdr;
      #	     }
      #      push @base_diffs, $base;
      #      push @test_diffs, $test;
      #    }
      #    $base = shift @base_excerpt; # grab next line
      #    $test = shift @tst_excerpt; # grab next line
      #  }
      #}

      # PCE
      if ( ($base =~ /${pce_re}/) && ($test =~ /${pce_re}/) ) {
        $b_hdr = $base; # save header in case of diffs
        $t_hdr = $test; # save header in case of diffs
        $first_diff = 0;
        $base = shift @base_excerpt; # grab next line
        $test = shift @tst_excerpt; # grab next line
        while ( ( ($t_val) = $test =~ /^\s+($e)/ ) &&
                ( ($b_val) = $base =~ /^\s+($e)/ ) ) {
          # Small PCE coefficients appearing in baseline or test, but
          # not the other, cause skew. Ignore will advance one or both
          # baselines if needed, then we return to the while test.
          if (!ignore_small_value($t_val, $b_val, \$test, \$base, 
                                  \@tst_excerpt, \@base_excerpt)) 
          {
            if (diff($t_val, $b_val)) {
              $test_diff = 1;
              if ($first_diff == 0) {
                $first_diff = 1;
                push @base_diffs, $b_hdr;
                push @test_diffs, $t_hdr;
              }
              push @base_diffs, $base;
              push @test_diffs, $test;
            }
            $base = shift @base_excerpt; # grab next line
            $test = shift @tst_excerpt; # grab next line
          }
        }

        # if there's extra data of sufficiently large magnitude in
        # either file, mark this a DIFF
        if ( ( ($t_val) = $test =~ /^\s+($e)/ ) ||
             ( ($b_val) = $base =~ /^\s+($e)/ ) ) {
          # extra test contents
          while ( ($t_val) = $test =~ /^\s+($e)/ ) {
            if (!ignore_small_value_single($t_val, \$test, \@tst_excerpt)) {
              $test_diff = 1;
              if ($first_diff == 0) {
                $first_diff = 1;
                push @base_diffs, $b_hdr;
                push @test_diffs, $t_hdr;
              }
              push @test_diffs, $test;
              $test = shift @tst_excerpt; # grab next line
            }
          }  
          # extra base contents
          while ( ($b_val) = $base =~ /^\s+($e)/ ) {
            if (!ignore_small_value_single($b_val, \$base, \@base_excerpt)) {
              $test_diff = 1;
              if ($first_diff == 0) {
                $first_diff = 1;
                push @base_diffs, $b_hdr;
                push @test_diffs, $t_hdr;
              }
              push @base_diffs, $base;
              $base = shift @base_excerpt; # grab next line
            }
          }  
        }

      }

      # UQ mappings and indices
      while ( ($base =~ /${uq_re}/o) && ($test =~ /${uq_re}/o) ) {
        $b_hdr1 = $base;         # save headers in case of diffs
        $b_hdr2 = shift @base_excerpt; # save headers in case of diffs
        $t_hdr1 = $test;         # save headers in case of diffs
        $t_hdr2 = shift @tst_excerpt; # save headers in case of diffs
        $first_diff = 0;
        $base = shift @base_excerpt; # grab next line
        $test = shift @tst_excerpt; # grab next line
        while ( ( (@t_val) = $test =~ /\s+($e)/go ) &&
                ( (@b_val) = $base =~ /\s+($e)/go ) ) {
          $row_diff = 0;
          if ($#t_val != $#b_val) {
            # Mismatch in # entries in a row: mark as DIFF, continue
            $test_diff = 1;
            $row_diff = 1
          }
          else {
            # For single Sobol indices, we ignore small values;
            # ultimately could do if ALL entries in a row are small...
            # unfortnately t_val is matching spaces as separate entries...
            # so using < 2 here instead of == 1
            if ($#t_val < 2 && ($t_hdr1 =~ /Sobol/) && 
                ignore_small_value($t_val[0], $b_val[0], \$test, \$base, 
                                   \@tst_excerpt, \@base_excerpt)) {
              # ignore small single Sobol index and go to while test
              next;
            }
            else {
              for ($count=0; $count<=$#t_val; $count++) {
                if ($t_hdr1 =~ /Correlation Matrix/) {
                  if (diff_correlation($t_val[$count], $b_val[$count])) {
                    $test_diff = 1;
                    $row_diff = 1;
                  }
                }
                elsif (diff($t_val[$count], $b_val[$count])) {
                  $test_diff = 1;
                  $row_diff = 1;
                }
              }
            }
          }
          if ($row_diff == 1) {
            if ($first_diff == 0) {
              $first_diff = 1;
              push @base_diffs, $b_hdr1;
              push @base_diffs, $b_hdr2;
              push @test_diffs, $t_hdr1;
              push @test_diffs, $t_hdr2;
            }
            push @base_diffs, $base;
            push @test_diffs, $test;
          }
          $base = shift @base_excerpt; # grab next line
          $test = shift @tst_excerpt; # grab next line
        }

        # if there's extra data in either file, mark this a DIFF
        if ( ( (@t_val) = $test =~ /\s+($e)/go ) ||
             ( (@b_val) = $base =~ /\s+($e)/go ) ) {
          # extra test contents
          while ( (@t_val) = $test =~ /\s+($e)/go ) {
            if ( $#t_val < 2 && ($t_hdr1 =~ /Sobol/) && 
                 ignore_small_value_single($t_val[0], \$test, \@tst_excerpt) ) {
              # ignore small single Sobol index
              ; 
            }
            else {
              $test_diff = 1;
              if ($first_diff == 0) {
                push @base_diffs, $b_hdr1;
                push @base_diffs, $b_hdr2;
                push @test_diffs, $t_hdr1;
                push @test_diffs, $t_hdr2;
              }
              push @test_diffs, $test;
              $test = shift @tst_excerpt; # grab next line
            }
          }
          # extra base contents
          while ( (@b_val) = $base =~ /\s+($e)/go ) {
            if ( $#b_val < 2 && ($b_hdr1 =~ /Sobol/) && 
                 ignore_small_value_single($b_val[0], \$base, \@base_excerpt) ) {
              # ignore small Sobol index
              ; 
            }
            else {
              $test_diff = 1;
              if ($first_diff == 0) {
                push @base_diffs, $b_hdr1;
                push @base_diffs, $b_hdr2;
                push @test_diffs, $t_hdr1;
                push @test_diffs, $t_hdr2;
              }
              push @base_diffs, $base;
              $base = shift @base_excerpt; # grab next line
            }
          }
        }

      }

    } # end overall while loop vector extract


    ###############################################################
    # These tests must follow the vector extractions since the file
    # pointer has been advanced at the end of the vector extraction
    ###############################################################

    my $best_single_id_re = '^<<<<< Best evaluation ID(:| \(partial match\):) (\d+)$';
    my $best_general_id_re = '^<<<<< Best (evaluation ID[: s]|parameters\/responses)';

    # General
    if ( ( ($t_tev, $t_nev, $t_dev) = $test =~
	   /^<<<<< Function evaluation summary[ \w\(\)]*: (\d+) total \((\d+) new, (\d+) duplicate\)$/ ) &&
	 ( ($b_tev, $b_nev, $b_dev) = $base =~
	   /^<<<<< Function evaluation summary[ \w\(\)]*: (\d+) total \((\d+) new, (\d+) duplicate\)$/ ) ) {
      if ( diff($t_tev, $b_tev) || diff($t_nev, $b_nev) ||
	   diff($t_dev, $b_dev) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }
    elsif ( ( ($T_tev, $t_nev, $t_dev) = $test =~

	   /^Wilks Statistics for One-Sided ($e)% Confidence Level, Order = (\d+) for response_fn_(\d+).+$/ ) &&
	 ( ($b_tev, $b_nev, $b_dev) = $base =~
	   /^Wilks Statistics for One-Sided ($e)% Confidence Level, Order = (\d+) for response_fn_(\d+).+$/ ) ) {
      if ( diff($t_tev, $b_tev) || diff($t_nev, $b_nev) ||
	   diff($t_dev, $b_dev) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }
    elsif ( ( ($t_vt, $t_vn, $t_vd, $t_gt, $t_gn, $t_gd, $t_ht, $t_hn, $t_hd)
	      = $test =~ /^\s*\w+: (\d+) val \((\d+) n, (\d+) d\), (\d+) grad \((\d+) n, (\d+) d\), (\d+) Hess \((\d+) n, (\d+) d\)$/ ) &&
	    ( ($b_vt, $b_vn, $b_vd, $b_gt, $b_gn, $b_gd, $b_ht, $b_hn, $b_hd)
	      = $base =~ /^\s*\w+: (\d+) val \((\d+) n, (\d+) d\), (\d+) grad \((\d+) n, (\d+) d\), (\d+) Hess \((\d+) n, (\d+) d\)$/ ) ) {
      if ( diff($t_vt, $b_vt) || diff($t_vn, $b_vn) || diff($t_vd, $b_vd) ||
	   diff($t_gt, $b_gt) || diff($t_gn, $b_gn) || diff($t_gd, $b_gd) ||
	   diff($t_ht, $b_ht) || diff($t_hn, $b_hn) || diff($t_hd, $b_hd) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }
    elsif ( ( ($t_bd) = $test =~
	      /${best_single_id_re}/ ) &&
	    ( ($b_bd) = $base =~
	      /${best_single_id_re}/ ) ) {
      # Preserve historical numerical diff of single eval ID
      if ( diff($t_bd, $b_bd) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }
    elsif ( ($base =~ /${best_general_id_re}/ &&
	     $test =~ /${best_general_id_re}/) &&
	    $base ne $test ) {
      $test_diff = 1;
      push @base_diffs, $base;
      push @test_diffs, $test;
    }
    elsif ( ($base =~ /^<<<<< Best data/ && $test =~ /${best_general_id_re}/) ) {
      # detect old baseline containing Best data and raise a DIFF
      $test_diff = 1;
      push @base_diffs, $base;
      push @test_diffs, $test;
    }

    # MV
    elsif ( ( ($t_val) = $test =~
	      /^\s*(?:Approximate Mean Response|Approximate Standard Deviation of Response|Importance Factor for \w+|Information gained from prior to posterior|Mutual information|Model evidence \([\w\s]+\))\s+=\s+($e)$/ ) &&
	    ( ($b_val) = $base =~
	      /^\s*(?:Approximate Mean Response|Approximate Standard Deviation of Response|Importance Factor for \w+|Information gained from prior to posterior|Mutual information|Model evidence \([\w\s]+\))\s+=\s+($e)$/ ) ) {
      if ( diff($t_val, $b_val) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }

    # LHS/MC/MLMC/CVMC
    elsif ( ( ($t_mu, $t_sig, $t_cov) = $test =~
	      /^\w+:\s+Mean =\s+($e)\s+Std. Dev. =\s+($e)\s+Coeff. of Variation =\s+($e)$/ ) &&
	    ( ($b_mu, $b_sig, $b_cov) = $base =~
	      /^\w+:\s+Mean =\s+($e)\s+Std. Dev. =\s+($e)\s+Coeff. of Variation =\s+($e)$/ ) ) {
      if ( diff($t_mu, $b_mu) || diff($t_sig, $b_sig) || diff($t_cov, $b_cov) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }
    elsif ( ( ($t_mu_lb, $t_mu_ub, $t_sig_lb, $t_sig_ub)
	      = $test =~ /^\w+:\s+Mean = \(\s+($e),\s+($e)\s+\), Std Dev = \(\s+($e),\s+($e)\s+\)$/ ) &&
	    ( ($b_mu_lb, $b_mu_ub, $b_sig_lb, $b_sig_ub)
	      = $base =~ /^\w+:\s+Mean = \(\s+($e),\s+($e)\s+\), Std Dev = \(\s+($e),\s+($e)\s+\)$/ ) ) {
      if ( diff($t_mu_lb, $b_mu_lb) || diff($t_mu_ub, $b_mu_ub) || diff($t_sig_lb, $b_sig_lb) || diff($t_sig_ub, $b_sig_ub) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }
    elsif ( ( ($t_min, $t_max) = $test =~
	      /^\w+:\s+Min =\s+($e)\s+Max =\s+($e)$/ ) &&
	    ( ($b_min, $b_max) = $base =~
	      /^\w+:\s+Min =\s+($e)\s+Max =\s+($e)$/ ) ) {
      if ( diff($t_min, $b_min) || diff($t_max, $b_max) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }
    elsif ( ( ($t_eq) = $test =~
	      /^<<<<< (Equivalent number of|Online number of equivalent|Projected number of equivalent|Incurred cost in equivalent) high fidelity evaluations:\s+($e)\s+$/ ) &&
	    ( ($b_eq) = $base =~
	      /^<<<<< (Equivalent number of|Online number of equivalent|Projected number of equivalent|Incurred cost in equivalent) high fidelity evaluations:\s+($e)\s+$/ ) ) {
      if ( diff($t_eq, $b_eq) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }
    elsif ( ( ($t_ev) = $test =~
	      /^\s+(?:Initial|Final|Projected|Online|Equivalent)\s+(?:MC|MLMC|MLCVMC|MFMC|ACV|ML BLUE).*?\(.*?\):\s+($e)$/ ) &&
	    ( ($b_ev) = $base =~
	      /^\s+(?:Initial|Final|Projected|Online|Equivalent)\s+(?:MC|MLMC|MLCVMC|MFMC|ACV|ML BLUE).*?\(.*?\):\s+($e)$/ ) ) {
      if ( diff_nonzero($t_ev, $b_ev) ) { # tends to be small: replace diff with diff_nonzero
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }
    # Sampling-based VBD
    #elsif ( ( ($t_si, $t_ti)
    #		= $test =~ /^\s+\w+:\s+Si =\s+($e)\s+Ti =\s+($e)$/ ) &&
    #	      ( ($b_si, $b_ti)
    #		= $base =~ /^\s+\w+:\s+Si =\s+($e)\s+Ti =\s+($e)$/ ) ) {
    #  if ( diff($t_si, $b_si) || diff($t_ti, $b_ti) ) {
    #    $test_diff = 1;
    #    push @base_diffs, $base;
    #    push @test_diffs, $test;
    #  }
    #}
    # SBO
    #elsif ( ( ($t_iter) = $test =~ /^SBO Iterations =\s+(\d+)$/ ) &&
    #        ( ($b_iter) = $base =~ /^SBO Iterations =\s+(\d+)$/ ) ) {
    #  if ( diff($t_iter, $b_iter) ) {
    #    $test_diff = 1;
    #    push @base_diffs, $base;
    #    push @test_diffs, $test;
    #  }
    #}
    elsif ( ( ($t_tev, $t_nev, $t_dev) = $test =~
	      /^  \w+ evaluations: (\d+) total \((\d+) new, (\d+) duplicate\)$/ ) &&
	    ( ($b_tev, $b_nev, $b_dev) = $base =~
	      /^  \w+ evaluations: (\d+) total \((\d+) new, (\d+) duplicate\)$/ ) ) {
      if ( diff($t_tev, $b_tev) || diff($t_nev, $b_nev) ||
	   diff($t_dev, $b_dev) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }
    elsif ( ( ($t_val) = $test =~
	      /^  (?:Objective Function\s+\d*|Ineq Constraint\s+\d+|Eq Constraint\s+\d+)\s+=\s+($e)$/ ) &&
	    ( ($b_val) = $base =~
	      /^  (?:Objective Function\s+\d*|Ineq Constraint\s+\d+|Eq Constraint\s+\d+)\s+=\s+($e)$/ ) ){
      if ( diff($t_val, $b_val) ) {
	$test_diff = 1;
	push @base_diffs, $base;
	push @test_diffs, $test;
      }
    }

    elsif ($ENV{'DAKDIFF_ALL_NUMERIC'}) {
      # Paired studies also compare numerical fields in newly reduced result
      # sections, using the existing tolerances. Match complete tokens so
      # digits in response/variable labels remain labels.
      my $number = qr/[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?|$naninf/;
      my @t_values = grep { /^(?:$number)$/ } split /\s+/, $test;
      my @b_values = grep { /^(?:$number)$/ } split /\s+/, $base;
      my $different = scalar(@t_values) != scalar(@b_values);
      if (!$different) {
        for my $index (0 .. $#t_values) {
          $different = 1 if diff($t_values[$index], $b_values[$index]);
        }
      }
      if ($different) {
        $test_diff = 1;
        push @base_diffs, $base;
        push @test_diffs, $test;
      }
    }

  }   # end while test content

  # if we didn't already fail, and there's unexpected additional data
  # in the base file, mark this a DIFF
  if ($test_fail == 0) {
    while ( scalar(@base_excerpt) > 0 ) { 
      $test_diff = 1;
      $base = shift @base_excerpt; # grab next line
      push @base_diffs, $base;
    }
  }

  # generate the test summary
  if ($test_diff == 0 && $test_fail == 0) {
    print "PASS test $test_num\n";
  }
  elsif ($test_diff == 1) {
    print "DIFF test $test_num\n";
    $exitcode = 80 if $exitcode < 80;
    foreach (@base_diffs) {
      print "base< $_";
    }
    print "---\n";
    foreach (@test_diffs) {
      print "test> $_";
    }
  }

}  # end compare_output


# Help avoid skew by ignoring numerical values below $ABS_EPSILON,
# advancing the baseline, test, or both.  Takes test, base, and
# corresponding excerpts by reference and updates them if needed.
# Returns true=1 if a value had to be skipped, else 0.
sub ignore_small_value {

  my ($t_val, $b_val, $ref_test, $ref_base, 
      $ref_tst_excerpt, $ref_base_excerpt) = @_;

  my $t_ignore = ignore_small_value_single($t_val, $ref_test, $ref_tst_excerpt);
  my $b_ignore = ignore_small_value_single($b_val, $ref_base, $ref_base_excerpt);
  if ($t_ignore || $b_ignore) {
    return 1;
  }
  return 0;
}


sub ignore_small_value_single {

  my ($val, $ref_line, $ref_excerpt) = @_;

  # Technically should probably test NaN/Inf first as strings, then do
  # this tolerance test.  Also could diff them if BOTH small.

  # For now, just make sure it's a numerical value, and not NaN/Inf
  if ( ($val =~ /$expo/) && abs($val) < $SMALL) {
      ${$ref_line} = shift @{$ref_excerpt}; # grab next line
    return 1;
  }
  return 0;
}


# subroutine diff_correlation compares two correlation coefficient values.
# Since correlations are bounded to [-1, 1], values at or near zero are
# unambiguously noise.  When both values are "noise" (NaN, Inf, or
# magnitude < $CORR_NOISE), they are treated as matching regardless of
# their specific values.  For non-noise values the standard diff() is used.
# Returns 1 if diff, 0 otherwise.
sub diff_correlation {
  # $_[0] = test value
  # $_[1] = baseline value

  my $t_is_noise = _is_corr_noise($_[0]);
  my $b_is_noise = _is_corr_noise($_[1]);

  # Both noise (NaN/Inf/tiny) -- not a meaningful diff
  if ($t_is_noise && $b_is_noise) {
    return 0;
  }
  # One noise, one not -- genuine diff
  if ($t_is_noise || $b_is_noise) {
    return 1;
  }
  # Both non-noise -- fall through to standard diff
  return diff($_[0], $_[1]);
}


# Helper: returns 1 if a correlation value is "noise" (NaN, Inf, or
# magnitude below $CORR_NOISE), 0 otherwise.
sub _is_corr_noise {
  my ($val) = @_;
  if ($val =~ /$naninf/) {
    return 1;
  }
  # Must be a number at this point (not a string label)
  if ($val =~ /$expo/ && abs($val) < $CORR_NOISE) {
    return 1;
  }
  return 0;
}


sub diff_naninf {
  # $_[0] = test value
  # $_[1] = baseline value

  if ($_[0] =~ /$infre/ && $_[1] =~ /$infre/) { # both inf?
    $first0 = substr($_[0],0,1); # Get 1st chars to compare sign
    $first1 = substr($_[1],0,1);
    return not (($first0 eq "-" && $first1 eq "-") || # true when negative
		($first0 ne "-" && $first1 ne "-"))  # true when non-negative  
  }
  else {
    return not ($_[0] =~ /$nanre/ && $_[1] =~ /$nanre/) # does not distinguish +/- nan
  } 

  return 0;
}


sub diff_relative {
  # $_[0] = test value
  # $_[1] = baseline value

  if ($_[0] =~ /$naninf/ || $_[1] =~ /$naninf/) { # nan or inf
    return diff_naninf($_[0],$_[1]);
  }

  # Note: division by zero avoided in diff and diff_nonzero below
  $differ = abs($_[0]/$_[1] - 1.0); # relative difference
  if ($differ > $REL_EPSILON) {
    return 1;
  }

  return 0;
}


sub diff_absolute {
  # $_[0] = test value
  # $_[1] = baseline value

  if ($_[0] =~ /$naninf/ || $_[1] =~ /$naninf/) { # nan or inf
    return diff_naninf($_[0],$_[1]);
  }

  $differ = abs($_[0] - $_[1]);     # absolute difference
  if ($differ > $ABS_EPSILON) {
    return 1;
  }

  return 0;
}


# subroutine diff assesses whether two numbers differ by more than an epsilon
# returns 1 if diff, 0 otherwise
sub diff {
  # $_[0] = test value
  # $_[1] = baseline value

  #print "Diffing $_[0] and $_[1]\n";
  
  # nan or inf, which is represented differently on posix and windows
  # systems
  if ($_[0] =~ /$naninf/ || $_[1] =~ /$naninf/) { # nan or inf
    return diff_naninf($_[0],$_[1]);
  }
  # strings   
  if ( $_[0] =~ /^$s$/ || $_[1] =~ /^$s$/ ) {
    if ( $_[0] ne $_[1] ) {
      return 1;
    }
    else {
      return 0;
    }
  }

  if ( (abs($_[0]) < $SMALL) || (abs($_[1]) < $SMALL) ) {
    return diff_absolute($_[0],$_[1]);
  }
  else {
    return diff_relative($_[0],$_[1]);
  }

  return 0;
}


# subroutine diff assesses whether two numbers differ by more than an epsilon
# returns 1 if diff, 0 otherwise
sub diff_nonzero {
  # $_[0] = test value
  # $_[1] = baseline value

  #print "Diffing $_[0] and $_[1]\n";
  
  # nan or inf, which is represented differently on posix and windows
  # systems
  if ($_[0] =~ /$naninf/ || $_[1] =~ /$naninf/) { # nan or inf
    return diff_naninf($_[0],$_[1]);
  }
  # strings   
  if ( $_[0] =~ /^$s$/ || $_[1] =~ /^$s$/ ) {
    if ( $_[0] ne $_[1] ) {
      return 1;
    }
    else {
      return 0;
    }
  }

  if ( abs($_[1]) > $ZERO ) {
    return diff_relative($_[0],$_[1]);
  }
  else {
    return diff_absolute($_[0],$_[1]);
  }

  return 0;
}
