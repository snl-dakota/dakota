"""Tests for Dakota validation rules.

These tests verify the C++ backend (via pybind11) and the lazy-loading
behaviour of the dakota_validation_cpp extension.
"""

import unittest
from unittest import mock
import math
import importlib
import subprocess
import json
import re
import tempfile
from typing import ClassVar, List
from pydantic import BaseModel, Field, ValidationError

# Import validation components
import sys
import os

# Add the python directory to the path for testing
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'python'))

from dakota.spec.validation import (
    ValidationRule,
    VALIDATION_RULES_ATTR,
    collect_and_execute_validation_rules,
)
from dakota.spec.validation.rules import (
    CompareLength,
    CompareLengthOne,
    CheckNonnegativeList,
    CheckPositiveList,
    CheckProbabilityList,
    CheckRealLowerBound,
    CheckRealUpperBound,
    CheckIntLowerBound,
    CheckSumEqualsLength,
    TrustRegionValidate,
    CheckInterfaceBlock,
    CheckAnalysisDrivers,
    CheckFdGradientStepSize,
    CheckMixedGradients,
    CheckMixedHessians,
    CheckResponseDescriptorsLength,
    CheckDescriptorsValid,
    CheckPermittedValues,
    CheckScalesRequired,
    CheckConstraintBoundsOrdering,
    CheckVariableDescriptorsLength,
    CheckVariableBoundsOrdering,
    CheckLinearInequalityBoundsOrdering,
    CheckAllVariableDescriptorsUnique,
)
from dakota.spec.validation.computed_fields import cpp_computed_field
from dakota.spec.variables import (
    ContinuousDesign,
    DiscreteDesignRange,
    UniformUncertain,
    NormalUncertain,
    BinomialUncertain,
    HypergeometricUncertain,
    HistogramBinUncertain,
    ContinuousIntervalUncertain,
    DiscreteIntervalUncertain,
    ContinuousState,
    DiscreteStateRange,
    HistogramPointUncertainReal,
    DiscreteUncertainSetString,
)


# ============================================================================
# Test fixtures - Simple models for testing
# ============================================================================

class SimpleModel(BaseModel):
    """A simple model for testing CompareLength."""
    count: int
    values: List[float] | None = None
    
    model_config = {'extra': 'forbid'}


class DesignModel(BaseModel):
    """A model with bounds and initial point for testing."""
    count: int = Field(gt=0)
    lower_bounds: List[float] | None = None
    upper_bounds: List[float] | None = None
    initial_point: List[float] | None = None
    scale_types: List[str] | None = None
    
    model_config = {'extra': 'forbid'}


class ListModel(BaseModel):
    """A model for testing list element validators."""
    values: List[float] | None = None
    int_values: List[int] | None = None
    probabilities: List[float] | None = None
    
    model_config = {'extra': 'forbid'}


class ResponseLevelModel(BaseModel):
    """A model for testing sum-equals-length validation."""
    num_response_levels: List[int] | None = None
    response_levels: List[float] | None = None
    
    model_config = {'extra': 'forbid'}


class TrustRegionModel(BaseModel):
    """A model for testing trust region validation."""
    initial_size: List[float] | None = None
    minimum_size: float | None = None
    contract_threshold: float | None = None
    expand_threshold: float | None = None
    contraction_factor: float | None = None
    expansion_factor: float | None = None
    
    model_config = {'extra': 'forbid'}


# ============================================================================
# Response Block Test Fixtures
# ============================================================================

from typing import Union, Literal, Optional

class NonlinearInequalityConstraints(BaseModel):
    """Nested model for inequality constraints."""
    count: int = 0
    lower_bounds: Optional[List[float]] = None
    upper_bounds: Optional[List[float]] = None
    scale_types: Optional[List[str]] = None
    
    model_config = {'extra': 'forbid'}


class NonlinearEqualityConstraints(BaseModel):
    """Nested model for equality constraints."""
    count: int = 0
    targets: Optional[List[float]] = None
    scale_types: Optional[List[str]] = None
    
    model_config = {'extra': 'forbid'}


class CalibrationTermsConfig(BaseModel):
    """Nested model for calibration_terms config."""
    count: int = 0
    nonlinear_inequality_constraints: Optional[NonlinearInequalityConstraints] = None
    nonlinear_equality_constraints: Optional[NonlinearEqualityConstraints] = None
    
    model_config = {'extra': 'forbid'}


class ObjectiveFunctionsConfig(BaseModel):
    """Nested model for objective_functions config."""
    count: int = 0
    nonlinear_inequality_constraints: Optional[NonlinearInequalityConstraints] = None
    nonlinear_equality_constraints: Optional[NonlinearEqualityConstraints] = None
    primary_scale_types: Optional[List[str]] = None
    
    model_config = {'extra': 'forbid'}


class ResponseFunctionsConfig(BaseModel):
    """Nested model for response_functions config."""
    count: int = 0
    
    model_config = {'extra': 'forbid'}


class CalibrationTerms(BaseModel):
    """Wrapper for calibration terms."""
    calibration_terms: CalibrationTermsConfig
    
    model_config = {'extra': 'forbid'}


class ObjectiveFunctions(BaseModel):
    """Wrapper for objective functions."""
    objective_functions: ObjectiveFunctionsConfig
    
    model_config = {'extra': 'forbid'}


class ResponseFunctions(BaseModel):
    """Wrapper for response functions."""
    response_functions: ResponseFunctionsConfig
    
    model_config = {'extra': 'forbid'}


# Gradient/Hessian mixin models (matching __init__.py structure)

class MixedGradientsMethodSourceVendor(BaseModel):
    """Vendor method source marker."""
    vendor: Literal[True] = True

class MixedGradientsMethodSourceDakota(BaseModel):
    """Dakota method source marker."""
    dakota: dict = Field(default_factory=dict)

class MixedGradientsConfig(BaseModel):
    """Config for mixed gradients."""
    id_numerical_gradients: List[int] = Field(default_factory=list)
    id_analytic_gradients: List[int] = Field(default_factory=list)
    method_source: Union[MixedGradientsMethodSourceDakota, MixedGradientsMethodSourceVendor] = Field(
        default_factory=MixedGradientsMethodSourceDakota
    )
    fd_step_size: Optional[List[float]] = None
    
    model_config = {'extra': 'forbid'}

class MixedGradients(BaseModel):
    """Mixed gradients wrapper."""
    mixed_gradients: MixedGradientsConfig
    
    model_config = {'extra': 'forbid'}

class NumericalGradientsConfig(BaseModel):
    """Config for numerical gradients."""
    method_source: Union[MixedGradientsMethodSourceDakota, MixedGradientsMethodSourceVendor] = Field(
        default_factory=MixedGradientsMethodSourceDakota
    )
    fd_step_size: Optional[List[float]] = None
    
    model_config = {'extra': 'forbid'}

class NumericalGradients(BaseModel):
    """Numerical gradients wrapper."""
    numerical_gradients: NumericalGradientsConfig
    
    model_config = {'extra': 'forbid'}

class NoGradients(BaseModel):
    """No gradients marker."""
    no_gradients: Literal[True] = True

class AnalyticGradients(BaseModel):
    """Analytic gradients marker."""
    analytic_gradients: Literal[True] = True

class IdNumericalHessians(BaseModel):
    """ID list for numerical Hessians."""
    values: List[int] = Field(default_factory=list)
    fd_step_size: Optional[List[float]] = None

class IdQuasiHessians(BaseModel):
    """ID list for quasi Hessians."""
    values: List[int] = Field(default_factory=list)

class MixedHessiansConfig(BaseModel):
    """Config for mixed Hessians."""
    id_analytic_hessians: Optional[List[int]] = None
    id_numerical_hessians: Optional[IdNumericalHessians] = None
    id_quasi_hessians: Optional[IdQuasiHessians] = None
    
    model_config = {'extra': 'forbid'}

class MixedHessians(BaseModel):
    """Mixed Hessians wrapper."""
    mixed_hessians: MixedHessiansConfig
    
    model_config = {'extra': 'forbid'}

class NoHessians(BaseModel):
    """No Hessians marker."""
    no_hessians: Literal[True] = True


class ResponsesConfig(BaseModel):
    """Model mimicking the actual ResponsesConfig structure."""
    descriptors: Optional[List[str]] = None
    response_type: Union[CalibrationTerms, ObjectiveFunctions, ResponseFunctions]
    
    # gradient_type from ResponseGradientsMixin - Union of gradient models
    gradient_type: Union[NoGradients, AnalyticGradients, MixedGradients, NumericalGradients] = Field(
        default_factory=NoGradients
    )
    
    # hessian_type from ResponseHessiansMixin - Union of hessian models
    hessian_type: Union[NoHessians, MixedHessians] = Field(
        default_factory=NoHessians
    )
    
    model_config = {'extra': 'forbid'}


# ============================================================================
# CompareLength tests
# ============================================================================

class TestCompareLength(unittest.TestCase):
    """Tests for CompareLength validation rule."""
    
    def test_passes_when_length_matches(self):
        rule = CompareLength(context="test", list_field="values", target_field="count")
        instance = SimpleModel(count=3, values=[1.0, 2.0, 3.0])
        
        # Should not raise
        rule(instance)
    
    def test_skips_none_field(self):
        rule = CompareLength(context="test", list_field="values", target_field="count")
        instance = SimpleModel(count=3, values=None)
        
        # Should not raise
        rule(instance)
    
    def test_raises_on_length_mismatch(self):
        rule = CompareLength(context="test", list_field="values", target_field="count")
        instance = SimpleModel(count=3, values=[1.0, 2.0])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "2" in str(exc_info.exception)
        assert "3" in str(exc_info.exception)
    
    def test_schema_data(self):
        rule = CompareLength(context="my_context", list_field="my_list", target_field="my_count")
        schema = rule.get_schema_data()
        
        assert schema["validationRuleName"] == "compare_len"
        assert schema["validationFields"] == ["my_list", "my_count"]
        assert schema["validationContext"] == "my_context"


# ============================================================================
# CompareLengthOne tests
# ============================================================================

class TestCompareLengthOne(unittest.TestCase):
    """Tests for CompareLengthOne validation rule."""
    
    def test_passes_when_length_matches(self):
        rule = CompareLengthOne(context="test", list_field="scale_types", target_field="count")
        instance = DesignModel(count=3, scale_types=["auto", "log", "none"])
        
        rule(instance)
        assert instance.scale_types == ["auto", "log", "none"]
    
    def test_accepts_single_value_no_expansion(self):
        """Length-1 list is accepted and NOT expanded (check-only semantics)."""
        rule = CompareLengthOne(context="test", list_field="scale_types", target_field="count")
        instance = DesignModel(count=3, scale_types=["auto"])

        rule(instance)
        # Field stays as length-1; C++ consumers broadcast at runtime.
        assert instance.scale_types == ["auto"]

    def test_accepts_single_float_no_expansion(self):
        """Length-1 float list is accepted and NOT expanded."""
        rule = CompareLengthOne(context="test", list_field="lower_bounds", target_field="count")
        instance = DesignModel(count=4, lower_bounds=[0.0])

        rule(instance)
        assert instance.lower_bounds == [0.0]

    def test_mutation_after_len1_construction(self):
        """count can be changed after a length-1 field is stored."""
        from dakota.spec.variables import ContinuousDesign
        cd = ContinuousDesign(count=3, scale_types=["value"], scales=[2.0])
        # scale_types and scales stay length-1 (not expanded)
        assert cd.scale_types == ["value"]
        assert cd.scales == [2.0]
        # Raising count must succeed since the stored arrays are still length-1
        cd.count = 4
        assert cd.count == 4
        assert cd.scale_types == ["value"]
        assert cd.scales == [2.0]
    
    def test_raises_on_invalid_length(self):
        rule = CompareLengthOne(context="test", list_field="scale_types", target_field="count")
        instance = DesignModel(count=3, scale_types=["auto", "log"])
        
        with self.assertRaises(ValueError):
            rule(instance)
    
    def test_skips_none_field(self):
        rule = CompareLengthOne(context="test", list_field="scale_types", target_field="count")
        instance = DesignModel(count=3, scale_types=None)
        
        rule(instance)
        assert instance.scale_types is None


# ============================================================================
# Computed initial point tests
# ============================================================================

class TestComputedInitialPointReal(unittest.TestCase):
    """_computed_initial_point on ContinuousDesign."""

    def test_sets_midpoint_when_none(self):
        """Midpoint of finite bounds when user initial_point is None."""
        m = ContinuousDesign(
            count=3,
            lower_bounds=[0.0, -10.0, 5.0],
            upper_bounds=[10.0, 10.0, 15.0],
        )
        self.assertAlmostEqual(m._computed_initial_point[0], 5.0)
        self.assertAlmostEqual(m._computed_initial_point[1], 0.0)
        self.assertAlmostEqual(m._computed_initial_point[2], 10.0)

    def test_uses_finite_bound_when_one_infinite(self):
        """Uses finite bound when the other side is inf."""
        m = ContinuousDesign(
            count=2,
            lower_bounds=[float('-inf'), 5.0],
            upper_bounds=[10.0, float('inf')],
        )
        self.assertAlmostEqual(m._computed_initial_point[0], 10.0)
        self.assertAlmostEqual(m._computed_initial_point[1], 5.0)

    def test_uses_zero_when_both_infinite(self):
        """Falls back to 0.0 when both bounds are infinite."""
        m = ContinuousDesign(count=1)
        self.assertAlmostEqual(m._computed_initial_point[0], 0.0)

    def test_oob_below_lower_bound_raises(self):
        """User value below lower bound is now a validation error (not clamped)."""
        with self.assertRaises(ValidationError):
            ContinuousDesign(
                count=2,
                lower_bounds=[0.0, 5.0],
                upper_bounds=[10.0, 15.0],
                initial_point=[-5.0, 10.0],
            )

    def test_oob_above_upper_bound_raises(self):
        """User value above upper bound is now a validation error (not clamped)."""
        with self.assertRaises(ValidationError):
            ContinuousDesign(
                count=2,
                lower_bounds=[0.0, 5.0],
                upper_bounds=[10.0, 15.0],
                initial_point=[5.0, 20.0],
            )

    def test_no_change_when_within_bounds(self):
        """User value within bounds passes through unchanged."""
        m = ContinuousDesign(
            count=2,
            lower_bounds=[0.0, 0.0],
            upper_bounds=[10.0, 10.0],
            initial_point=[3.0, 7.0],
        )
        self.assertAlmostEqual(m._computed_initial_point[0], 3.0)
        self.assertAlmostEqual(m._computed_initial_point[1], 7.0)


# ============================================================================
# CheckInitialPointInBounds tests
# ============================================================================

class TestCheckInitialPointInBounds(unittest.TestCase):
    """Tests for the CheckInitialPointInBounds validation rule.

    The rule rejects user-provided initial_point / initial_state values that
    lie strictly outside the effective bounds.  Boundary values (== bound) and
    None initial_point are accepted.
    """

    # --- continuous_design ---

    def test_cd_in_bounds_accepted(self):
        """In-bounds initial_point: construction succeeds."""
        m = ContinuousDesign(
            count=2, lower_bounds=[0.0, 5.0], upper_bounds=[10.0, 15.0],
            initial_point=[3.0, 7.0],
        )
        self.assertAlmostEqual(m._computed_initial_point[0], 3.0)
        self.assertAlmostEqual(m._computed_initial_point[1], 7.0)

    def test_cd_on_lower_bound_accepted(self):
        """initial_point equal to lower bound is valid."""
        m = ContinuousDesign(
            count=1, lower_bounds=[0.0], upper_bounds=[10.0],
            initial_point=[0.0],
        )
        self.assertAlmostEqual(m._computed_initial_point[0], 0.0)

    def test_cd_on_upper_bound_accepted(self):
        """initial_point equal to upper bound is valid."""
        m = ContinuousDesign(
            count=1, lower_bounds=[0.0], upper_bounds=[10.0],
            initial_point=[10.0],
        )
        self.assertAlmostEqual(m._computed_initial_point[0], 10.0)

    def test_cd_below_lower_raises(self):
        """initial_point below lower bound raises ValidationError."""
        with self.assertRaises(ValidationError) as ctx:
            ContinuousDesign(
                count=2, lower_bounds=[0.0, 5.0], upper_bounds=[10.0, 15.0],
                initial_point=[-5.0, 7.0],
                descriptors=["x1", "x2"],
            )
        self.assertIn("x1", str(ctx.exception))
        self.assertIn("lower bound", str(ctx.exception))

    def test_cd_above_upper_raises(self):
        """initial_point above upper bound raises ValidationError."""
        with self.assertRaises(ValidationError) as ctx:
            ContinuousDesign(
                count=1, lower_bounds=[0.0], upper_bounds=[10.0],
                initial_point=[20.0],
            )
        self.assertIn("exceeds upper bound", str(ctx.exception))

    def test_cd_no_initial_point_no_error(self):
        """No initial_point: no bounds error (computed default applied)."""
        m = ContinuousDesign(
            count=2, lower_bounds=[0.0, 0.0], upper_bounds=[10.0, 10.0],
        )
        self.assertAlmostEqual(m._computed_initial_point[0], 5.0)

    def test_cd_no_bounds_no_error(self):
        """No bounds at all: no error even with initial_point provided."""
        m = ContinuousDesign(count=1, initial_point=[1e10])
        self.assertAlmostEqual(m._computed_initial_point[0], 1e10)

    # --- discrete_design_range (integer) ---

    def test_ddr_below_lower_raises(self):
        """integer initial_state below lower bound raises ValidationError."""
        with self.assertRaises(ValidationError) as ctx:
            DiscreteDesignRange(
                count=1, lower_bounds=[5], upper_bounds=[10],
                initial_point=[2],
            )
        self.assertIn("lower bound", str(ctx.exception))

    def test_ddr_above_upper_raises(self):
        """integer initial_state above upper bound raises ValidationError."""
        with self.assertRaises(ValidationError) as ctx:
            DiscreteDesignRange(
                count=1, lower_bounds=[5], upper_bounds=[10],
                initial_point=[15],
            )
        self.assertIn("exceeds upper bound", str(ctx.exception))

    def test_ddr_in_bounds_accepted(self):
        """In-bounds discrete initial_point: construction succeeds."""
        m = DiscreteDesignRange(count=1, lower_bounds=[0], upper_bounds=[10], initial_point=[5])
        self.assertEqual(m._computed_initial_point[0], 5)

    # --- uniform_uncertain ---

    def test_uu_below_lower_raises(self):
        """initial_point below uniform lower bound raises ValidationError."""
        with self.assertRaises(ValidationError):
            UniformUncertain(
                count=1, lower_bounds=[1.0], upper_bounds=[5.0],
                initial_point=[0.5],
            )

    def test_uu_above_upper_raises(self):
        """initial_point above uniform upper bound raises ValidationError."""
        with self.assertRaises(ValidationError):
            UniformUncertain(
                count=1, lower_bounds=[1.0], upper_bounds=[5.0],
                initial_point=[7.0],
            )

    def test_uu_in_bounds_accepted(self):
        """In-bounds uniform initial_point: construction succeeds."""
        m = UniformUncertain(count=1, lower_bounds=[1.0], upper_bounds=[5.0], initial_point=[3.0])
        self.assertAlmostEqual(m._computed_initial_point[0], 3.0)

    # --- normal_uncertain (effective bounds from lower/upper_bounds) ---

    def test_nu_below_user_lower_raises(self):
        """initial_point below user-specified lower bound for normal raises."""
        with self.assertRaises(ValidationError):
            NormalUncertain(
                count=1, means=[0.0], std_deviations=[1.0],
                lower_bounds=[-3.0], upper_bounds=[3.0],
                initial_point=[-5.0],
            )

    def test_nu_no_bounds_no_error(self):
        """Normal without bounds: any initial_point accepted (unbounded)."""
        m = NormalUncertain(count=1, means=[0.0], std_deviations=[1.0], initial_point=[100.0])
        self.assertAlmostEqual(m._computed_initial_point[0], 100.0)

    # --- binomial_uncertain (integer, 0..num_trials) ---

    def test_binomial_above_upper_raises(self):
        """Binomial initial_point > num_trials raises ValidationError."""
        with self.assertRaises(ValidationError):
            BinomialUncertain(
                count=1, probability_per_trial=[0.5], num_trials=[10],
                initial_point=[15],
            )

    def test_binomial_below_zero_raises(self):
        """Binomial initial_point < 0 raises ValidationError."""
        with self.assertRaises(ValidationError):
            BinomialUncertain(
                count=1, probability_per_trial=[0.5], num_trials=[10],
                initial_point=[-1],
            )

    def test_binomial_in_bounds_accepted(self):
        """Binomial in-bounds initial_point accepted."""
        m = BinomialUncertain(count=1, probability_per_trial=[0.5], num_trials=[10], initial_point=[5])
        self.assertEqual(m._computed_initial_point[0], 5)

    # --- hypergeometric_uncertain ---

    def test_hyper_above_upper_raises(self):
        """Hypergeometric initial_point > max_selected raises ValidationError."""
        with self.assertRaises(ValidationError):
            HypergeometricUncertain(
                count=1, total_population=[20], selected_population=[10],
                num_drawn=[5], initial_point=[12],
            )

    def test_hyper_in_bounds_accepted(self):
        """Hypergeometric in-bounds initial_point accepted."""
        m = HypergeometricUncertain(
            count=1, total_population=[20], selected_population=[10],
            num_drawn=[5], initial_point=[3],
        )
        self.assertEqual(m._computed_initial_point[0], 3)

    # --- continuous_interval_uncertain ---

    def test_ciu_below_inferred_lower_raises(self):
        """initial_point below the smallest interval lower bound raises."""
        with self.assertRaises(ValidationError):
            ContinuousIntervalUncertain(
                count=1, num_intervals=[1],
                interval_probabilities=[1.0],
                lower_bounds=[2.0], upper_bounds=[8.0],
                initial_point=[1.0],
            )

    def test_ciu_above_inferred_upper_raises(self):
        """initial_point above the largest interval upper bound raises."""
        with self.assertRaises(ValidationError):
            ContinuousIntervalUncertain(
                count=1, num_intervals=[1],
                interval_probabilities=[1.0],
                lower_bounds=[2.0], upper_bounds=[8.0],
                initial_point=[9.0],
            )

    def test_ciu_in_bounds_accepted(self):
        """In-bounds continuous interval initial_point accepted."""
        m = ContinuousIntervalUncertain(
            count=1, num_intervals=[1],
            interval_probabilities=[1.0],
            lower_bounds=[2.0], upper_bounds=[8.0],
            initial_point=[5.0],
        )
        self.assertAlmostEqual(m._computed_initial_point[0], 5.0)

    # --- discrete_interval_uncertain ---

    def test_diu_below_lower_raises(self):
        """Discrete interval initial_point below lower bound raises."""
        with self.assertRaises(ValidationError):
            DiscreteIntervalUncertain(
                count=1, num_intervals=[1],
                interval_probabilities=[1.0],
                lower_bounds=[3], upper_bounds=[9],
                initial_point=[2],
            )

    def test_diu_above_upper_raises(self):
        """Discrete interval initial_point above upper bound raises."""
        with self.assertRaises(ValidationError):
            DiscreteIntervalUncertain(
                count=1, num_intervals=[1],
                interval_probabilities=[1.0],
                lower_bounds=[3], upper_bounds=[9],
                initial_point=[11],
            )

    # --- continuous_state ---

    def test_cs_below_lower_raises(self):
        """continuous_state initial_state below lower bound raises."""
        with self.assertRaises(ValidationError):
            ContinuousState(
                count=1, lower_bounds=[0.0], upper_bounds=[1.0],
                initial_state=[-0.1],
            )

    def test_cs_above_upper_raises(self):
        """continuous_state initial_state above upper bound raises."""
        with self.assertRaises(ValidationError):
            ContinuousState(
                count=1, lower_bounds=[0.0], upper_bounds=[1.0],
                initial_state=[1.5],
            )

    def test_cs_in_bounds_accepted(self):
        """continuous_state in-bounds initial_state accepted."""
        m = ContinuousState(count=1, lower_bounds=[0.0], upper_bounds=[1.0], initial_state=[0.5])
        self.assertAlmostEqual(m._computed_initial_state[0], 0.5)

    # --- discrete_state_range ---

    def test_dsr_below_lower_raises(self):
        """discrete_state_range initial_state below lower bound raises."""
        with self.assertRaises(ValidationError):
            DiscreteStateRange(
                count=1, lower_bounds=[1], upper_bounds=[10],
                initial_state=[0],
            )

    def test_dsr_above_upper_raises(self):
        """discrete_state_range initial_state above upper bound raises."""
        with self.assertRaises(ValidationError):
            DiscreteStateRange(
                count=1, lower_bounds=[1], upper_bounds=[10],
                initial_state=[11],
            )

    # --- histogram_bin_uncertain ---

    def test_hbu_below_abscissa_raises(self):
        """HistogramBinUncertain initial_point below first abscissa raises."""
        with self.assertRaises(ValidationError):
            HistogramBinUncertain(
                count=1, pairs_per_variable=[2],
                abscissas=[1.0, 5.0],
                density={"ordinates": [0.25, 0.25]},
                initial_point=[0.5],
            )

    def test_hbu_above_abscissa_raises(self):
        """HistogramBinUncertain initial_point above last abscissa raises."""
        with self.assertRaises(ValidationError):
            HistogramBinUncertain(
                count=1, pairs_per_variable=[2],
                abscissas=[1.0, 5.0],
                density={"ordinates": [0.25, 0.25]},
                initial_point=[6.0],
            )

    def test_hbu_in_bounds_accepted(self):
        """HistogramBinUncertain in-bounds initial_point accepted."""
        m = HistogramBinUncertain(
            count=1, pairs_per_variable=[2],
            abscissas=[1.0, 5.0],
            density={"ordinates": [0.25, 0.25]},
            initial_point=[3.0],
        )
        self.assertAlmostEqual(m._computed_initial_point[0], 3.0)


# ============================================================================
# CheckNonnegativeList tests
# ============================================================================

class TestCheckNonnegativeList(unittest.TestCase):
    """Tests for CheckNonnegativeList validation rule."""
    
    def test_passes_all_positive(self):
        rule = CheckNonnegativeList(context="test", list_field="values")
        instance = ListModel(values=[1.0, 2.0, 3.0])
        
        rule(instance)  # Should not raise
    
    def test_passes_with_zero(self):
        rule = CheckNonnegativeList(context="test", list_field="values")
        instance = ListModel(values=[0.0, 1.0, 0.0])
        
        rule(instance)  # Should not raise
    
    def test_skips_none_field(self):
        rule = CheckNonnegativeList(context="test", list_field="values")
        instance = ListModel(values=None)
        
        rule(instance)  # Should not raise
    
    def test_raises_on_negative(self):
        rule = CheckNonnegativeList(context="test", list_field="values")
        instance = ListModel(values=[1.0, -2.0, 3.0])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)
        assert "negative" in str(exc_info.exception)
    
    def test_raises_on_first_negative(self):
        rule = CheckNonnegativeList(context="test", list_field="values")
        instance = ListModel(values=[-1.0, 2.0, 3.0])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 0" in str(exc_info.exception)
    
    def test_schema_data(self):
        rule = CheckNonnegativeList(context="my_context", list_field="my_list")
        schema = rule.get_schema_data()
        
        assert schema["validationRuleName"] == "check_nonnegative_list"
        assert schema["validationFields"] == ["my_list"]
        assert schema["validationLiterals"] == []


# ============================================================================
# CheckPositiveList tests
# ============================================================================

class TestCheckPositiveList(unittest.TestCase):
    """Tests for CheckPositiveList validation rule."""
    
    def test_passes_all_positive(self):
        rule = CheckPositiveList(context="test", list_field="int_values")
        instance = ListModel(int_values=[1, 2, 3])
        
        rule(instance)  # Should not raise
    
    def test_skips_none_field(self):
        rule = CheckPositiveList(context="test", list_field="int_values")
        instance = ListModel(int_values=None)
        
        rule(instance)  # Should not raise
    
    def test_raises_on_zero(self):
        rule = CheckPositiveList(context="test", list_field="int_values")
        instance = ListModel(int_values=[1, 0, 3])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)
        assert "not positive" in str(exc_info.exception)
    
    def test_raises_on_negative(self):
        rule = CheckPositiveList(context="test", list_field="int_values")
        instance = ListModel(int_values=[1, -2, 3])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)


# ============================================================================
# CheckProbabilityList tests
# ============================================================================

class TestCheckProbabilityList(unittest.TestCase):
    """Tests for CheckProbabilityList validation rule."""
    
    def test_passes_valid_probabilities(self):
        rule = CheckProbabilityList(context="test", list_field="probabilities")
        instance = ListModel(probabilities=[0.0, 0.5, 1.0])
        
        rule(instance)  # Should not raise
    
    def test_skips_none_field(self):
        rule = CheckProbabilityList(context="test", list_field="probabilities")
        instance = ListModel(probabilities=None)
        
        rule(instance)  # Should not raise
    
    def test_raises_on_negative(self):
        rule = CheckProbabilityList(context="test", list_field="probabilities")
        instance = ListModel(probabilities=[0.5, -0.1, 0.8])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)
        assert "not in [0, 1]" in str(exc_info.exception)
    
    def test_raises_on_greater_than_one(self):
        rule = CheckProbabilityList(context="test", list_field="probabilities")
        instance = ListModel(probabilities=[0.5, 1.1, 0.8])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)
        assert "not in [0, 1]" in str(exc_info.exception)


# ============================================================================
# CheckRealLowerBound tests
# ============================================================================

class TestCheckRealLowerBound(unittest.TestCase):
    """Tests for CheckRealLowerBound validation rule."""
    
    def test_passes_above_bound(self):
        rule = CheckRealLowerBound(context="test", list_field="values", lower_bound=0.0)
        instance = ListModel(values=[0.1, 1.0, 5.0])
        
        rule(instance)  # Should not raise
    
    def test_skips_none_field(self):
        rule = CheckRealLowerBound(context="test", list_field="values", lower_bound=0.0)
        instance = ListModel(values=None)
        
        rule(instance)  # Should not raise
    
    def test_raises_on_equal_to_bound(self):
        rule = CheckRealLowerBound(context="test", list_field="values", lower_bound=0.0)
        instance = ListModel(values=[1.0, 0.0, 2.0])  # 0.0 is not > 0.0
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)
        assert "not > 0" in str(exc_info.exception)
    
    def test_raises_on_below_bound(self):
        rule = CheckRealLowerBound(context="test", list_field="values", lower_bound=0.0)
        instance = ListModel(values=[1.0, -0.5, 2.0])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)
    
    def test_schema_data(self):
        rule = CheckRealLowerBound(context="test", list_field="values", lower_bound=0.0)
        schema = rule.get_schema_data()
        
        assert schema["validationRuleName"] == "check_real_lower_bound"
        assert schema["validationFields"] == ["values"]
        assert schema["validationLiterals"] == [0.0, False]

    def test_inclusive_passes_on_equal(self):
        rule = CheckRealLowerBound(context="test", list_field="values", lower_bound=0.0, inclusive=True)
        instance = ListModel(values=[0.0, 1.0, 5.0])
        
        rule(instance)  # Should not raise

    def test_inclusive_raises_on_below(self):
        rule = CheckRealLowerBound(context="test", list_field="values", lower_bound=0.0, inclusive=True)
        instance = ListModel(values=[1.0, -0.1, 2.0])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)
        assert "not >= 0" in str(exc_info.exception)

    def test_inclusive_schema_data(self):
        rule = CheckRealLowerBound(context="test", list_field="values", lower_bound=0.0, inclusive=True)
        schema = rule.get_schema_data()
        
        assert schema["validationLiterals"] == [0.0, True]


# ============================================================================
# CheckRealUpperBound tests
# ============================================================================

class TestCheckRealUpperBound(unittest.TestCase):
    """Tests for CheckRealUpperBound validation rule."""
    
    def test_passes_below_bound(self):
        rule = CheckRealUpperBound(context="test", list_field="values", upper_bound=1.0)
        instance = ListModel(values=[0.1, 0.5, 0.9])
        
        rule(instance)  # Should not raise
    
    def test_skips_none_field(self):
        rule = CheckRealUpperBound(context="test", list_field="values", upper_bound=1.0)
        instance = ListModel(values=None)
        
        rule(instance)  # Should not raise
    
    def test_raises_on_equal_to_bound(self):
        rule = CheckRealUpperBound(context="test", list_field="values", upper_bound=1.0)
        instance = ListModel(values=[0.5, 1.0, 0.8])  # 1.0 is not < 1.0
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)
        assert "not < 1" in str(exc_info.exception)
    
    def test_raises_on_above_bound(self):
        rule = CheckRealUpperBound(context="test", list_field="values", upper_bound=1.0)
        instance = ListModel(values=[0.5, 1.5, 0.8])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)

    def test_inclusive_passes_on_equal(self):
        rule = CheckRealUpperBound(context="test", list_field="values", upper_bound=1.0, inclusive=True)
        instance = ListModel(values=[0.5, 1.0, 0.8])
        
        rule(instance)  # Should not raise

    def test_inclusive_raises_on_above(self):
        rule = CheckRealUpperBound(context="test", list_field="values", upper_bound=1.0, inclusive=True)
        instance = ListModel(values=[0.5, 1.1, 0.8])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)
        assert "not <= 1" in str(exc_info.exception)


# ============================================================================
# CheckIntLowerBound tests
# ============================================================================

class TestCheckIntLowerBound(unittest.TestCase):
    """Tests for CheckIntLowerBound validation rule."""
    
    def test_passes_above_bound(self):
        rule = CheckIntLowerBound(context="test", list_field="int_values", lower_bound=0)
        instance = ListModel(int_values=[1, 2, 3])
        
        rule(instance)  # Should not raise
    
    def test_skips_none_field(self):
        rule = CheckIntLowerBound(context="test", list_field="int_values", lower_bound=0)
        instance = ListModel(int_values=None)
        
        rule(instance)  # Should not raise
    
    def test_raises_on_equal_to_bound(self):
        rule = CheckIntLowerBound(context="test", list_field="int_values", lower_bound=0)
        instance = ListModel(int_values=[1, 0, 3])  # 0 is not > 0
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)
        assert "not > 0" in str(exc_info.exception)
    
    def test_raises_on_below_bound(self):
        rule = CheckIntLowerBound(context="test", list_field="int_values", lower_bound=0)
        instance = ListModel(int_values=[1, -5, 3])
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "element 1" in str(exc_info.exception)


# ============================================================================
# CheckSumEqualsLength tests
# ============================================================================

class TestCheckSumEqualsLength(unittest.TestCase):
    """Tests for CheckSumEqualsLength validation rule."""
    
    def test_passes_when_sum_matches_length(self):
        rule = CheckSumEqualsLength(
            context="test",
            num_list_field="num_response_levels",
            levels_list_field="response_levels"
        )
        instance = ResponseLevelModel(
            num_response_levels=[2, 3],  # sum = 5
            response_levels=[0.1, 0.2, 0.3, 0.4, 0.5]  # length = 5
        )
        
        rule(instance)  # Should not raise
    
    def test_skips_none_num_list(self):
        rule = CheckSumEqualsLength(
            context="test",
            num_list_field="num_response_levels",
            levels_list_field="response_levels"
        )
        instance = ResponseLevelModel(
            num_response_levels=None,
            response_levels=[0.1, 0.2, 0.3]
        )
        
        rule(instance)  # Should not raise
    
    def test_skips_none_levels_list(self):
        rule = CheckSumEqualsLength(
            context="test",
            num_list_field="num_response_levels",
            levels_list_field="response_levels"
        )
        instance = ResponseLevelModel(
            num_response_levels=[2, 3],
            response_levels=None
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_on_mismatch(self):
        rule = CheckSumEqualsLength(
            context="test",
            num_list_field="num_response_levels",
            levels_list_field="response_levels"
        )
        instance = ResponseLevelModel(
            num_response_levels=[2, 3],  # sum = 5
            response_levels=[0.1, 0.2, 0.3]  # length = 3
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "5" in str(exc_info.exception)
        assert "3" in str(exc_info.exception)
    
    def test_schema_data(self):
        rule = CheckSumEqualsLength(
            context="test",
            num_list_field="num_response_levels",
            levels_list_field="response_levels"
        )
        schema = rule.get_schema_data()
        
        assert schema["validationRuleName"] == "check_sum_equals_length"
        assert schema["validationFields"] == ["num_response_levels", "response_levels"]


# ============================================================================
# TrustRegionValidate tests
# ============================================================================

class TestTrustRegionValidate(unittest.TestCase):
    """Tests for TrustRegionValidate validation rule."""
    
    def test_passes_valid_params(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            initial_size=[0.5, 0.6],
            minimum_size=0.1,
            contract_threshold=0.25,
            expand_threshold=0.75,
            contraction_factor=0.5,
            expansion_factor=2.0
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_minimal_params(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            contract_threshold=0.25,
            expand_threshold=0.75
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_initial_size_zero(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            initial_size=[0.5, 0.0],  # 0.0 not in (0, 1]
            contract_threshold=0.25,
            expand_threshold=0.75
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "initial_size[1]" in str(exc_info.exception)
        assert "(0, 1]" in str(exc_info.exception)
    
    def test_raises_initial_size_greater_than_one(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            initial_size=[0.5, 1.5],  # 1.5 not in (0, 1]
            contract_threshold=0.25,
            expand_threshold=0.75
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "initial_size[1]" in str(exc_info.exception)
    
    def test_raises_initial_size_less_than_minimum(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            initial_size=[0.5, 0.2],
            minimum_size=0.3,  # 0.2 < 0.3
            contract_threshold=0.25,
            expand_threshold=0.75
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "initial_size[1]" in str(exc_info.exception)
        assert "minimum_size" in str(exc_info.exception)
    
    def test_raises_minimum_size_negative(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            minimum_size=-0.1,
            contract_threshold=0.25,
            expand_threshold=0.75
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "minimum_size" in str(exc_info.exception)
        assert "[0, 1]" in str(exc_info.exception)
    
    def test_raises_contract_threshold_zero(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            contract_threshold=0.0,  # must be > 0
            expand_threshold=0.75
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "contract_threshold" in str(exc_info.exception)
        assert "> 0" in str(exc_info.exception)
    
    def test_raises_contract_greater_than_expand(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            contract_threshold=0.8,
            expand_threshold=0.5  # 0.8 > 0.5
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "contract_threshold" in str(exc_info.exception)
        assert "expand_threshold" in str(exc_info.exception)
    
    def test_raises_expand_threshold_greater_than_one(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            contract_threshold=0.25,
            expand_threshold=1.5  # must be <= 1
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "expand_threshold" in str(exc_info.exception)
        assert "<= 1" in str(exc_info.exception)
    
    def test_raises_contraction_factor_zero(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            contract_threshold=0.25,
            expand_threshold=0.75,
            contraction_factor=0.0  # must be in (0, 1]
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "contraction_factor" in str(exc_info.exception)
        assert "(0, 1]" in str(exc_info.exception)
    
    def test_raises_contraction_factor_greater_than_one(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            contract_threshold=0.25,
            expand_threshold=0.75,
            contraction_factor=1.5  # must be in (0, 1]
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "contraction_factor" in str(exc_info.exception)
    
    def test_raises_expansion_factor_less_than_one(self):
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            contract_threshold=0.25,
            expand_threshold=0.75,
            expansion_factor=0.5  # must be >= 1
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "expansion_factor" in str(exc_info.exception)
        assert ">= 1" in str(exc_info.exception)
    
    def test_contraction_factor_one_is_valid(self):
        """contraction_factor = 1.0 is valid (though Dakota warns about it)."""
        rule = TrustRegionValidate(context="test")
        instance = TrustRegionModel(
            contract_threshold=0.25,
            expand_threshold=0.75,
            contraction_factor=1.0
        )
        
        rule(instance)  # Should not raise
    
    def test_schema_data(self):
        rule = TrustRegionValidate(context="test")
        schema = rule.get_schema_data()
        
        assert schema["validationRuleName"] == "trust_region_validate"
        assert len(schema["validationFields"]) == 6


# ============================================================================
# Nested Mutation Tests
# ============================================================================

class InnerModel(BaseModel):
    """Inner model for testing nested mutations."""
    value: float | None = None
    values: List[float] | None = None
    count: int = 1
    
    model_config = {'extra': 'forbid'}


class DeepInnerModel(BaseModel):
    """Deeply nested model."""
    x: float | None = None
    
    model_config = {'extra': 'forbid'}


class MiddleModel(BaseModel):
    """Middle level model with further nesting."""
    inner: DeepInnerModel
    name: str = "default"
    
    model_config = {'extra': 'forbid'}


class OuterModel(BaseModel):
    """Outer model containing nested models for testing."""
    inner: InnerModel
    name: str = "outer"
    
    model_config = {'extra': 'forbid'}


class DeeplyNestedModel(BaseModel):
    """Model with deep nesting for testing multi-level paths."""
    middle: MiddleModel
    count: int = 1
    
    model_config = {'extra': 'forbid'}


class TestNestedMutations(unittest.TestCase):
    """Tests for nested field mutation support."""
    
    def test_simple_nested_mutation(self):
        """Test mutation to a single-level nested field."""
        from dakota.spec.validation.rules import _apply_mutations
        
        instance = OuterModel(
            inner=InnerModel(count=3)
        )
        
        # Apply mutation to nested field
        _apply_mutations(instance, {"inner.value": 42.0})
        
        assert instance.inner.value == 42.0
        assert instance.inner.count == 3  # Unchanged
        assert instance.name == "outer"  # Unchanged
    
    def test_nested_list_mutation(self):
        """Test mutation to a nested list field."""
        from dakota.spec.validation.rules import _apply_mutations
        
        instance = OuterModel(
            inner=InnerModel(count=3)
        )
        
        _apply_mutations(instance, {"inner.values": [1.0, 2.0, 3.0]})
        
        assert instance.inner.values == [1.0, 2.0, 3.0]
    
    def test_deep_nested_mutation(self):
        """Test mutation to a deeply nested field (multiple levels)."""
        from dakota.spec.validation.rules import _apply_mutations
        
        instance = DeeplyNestedModel(
            middle=MiddleModel(
                inner=DeepInnerModel(x=None)
            )
        )
        
        _apply_mutations(instance, {"middle.inner.x": 99.5})
        
        assert instance.middle.inner.x == 99.5
    
    def test_multiple_nested_mutations(self):
        """Test applying multiple nested mutations at once."""
        from dakota.spec.validation.rules import _apply_mutations
        
        instance = OuterModel(
            inner=InnerModel(count=2)
        )
        
        _apply_mutations(instance, {
            "inner.value": 10.0,
            "inner.values": [1.0, 2.0],
            "name": "modified"
        })
        
        assert instance.inner.value == 10.0
        assert instance.inner.values == [1.0, 2.0]
        assert instance.name == "modified"
    
    def test_direct_field_still_works(self):
        """Test that non-nested mutations still work correctly."""
        from dakota.spec.validation.rules import _apply_mutations
        
        instance = OuterModel(
            inner=InnerModel(count=1)
        )
        
        _apply_mutations(instance, {"name": "new_name"})
        
        assert instance.name == "new_name"
    
    def test_rejects_mutation_to_model_field(self):
        """Test that mutating an entire nested model is rejected."""
        from dakota.spec.validation.rules import _apply_mutations
        
        instance = OuterModel(
            inner=InnerModel(count=1)
        )
        
        # Attempting to replace the entire 'inner' model should fail
        with self.assertRaises(RuntimeError) as exc_info:
            _apply_mutations(instance, {"inner": {"value": 1.0, "count": 2}})
        
        assert "nested model type" in str(exc_info.exception)
        assert "InnerModel" in str(exc_info.exception)
    
    def test_rejects_invalid_intermediate_path(self):
        """Test that invalid intermediate path components are rejected."""
        from dakota.spec.validation.rules import _apply_mutations
        
        instance = OuterModel(
            inner=InnerModel(count=1)
        )
        
        # 'nonexistent' is not a field
        with self.assertRaises(RuntimeError) as exc_info:
            _apply_mutations(instance, {"nonexistent.value": 1.0})
        
        assert "not found" in str(exc_info.exception)
        assert "nonexistent" in str(exc_info.exception)
    
    def test_rejects_null_intermediate(self):
        """Test that null intermediate fields are handled."""
        from dakota.spec.validation.rules import _apply_mutations
        
        # Create a model where the nested field could be None
        class OptionalNestedModel(BaseModel):
            inner: InnerModel | None = None
            model_config = {'extra': 'forbid'}
        
        instance = OptionalNestedModel(inner=None)
        
        with self.assertRaises(RuntimeError) as exc_info:
            _apply_mutations(instance, {"inner.value": 1.0})
        
        assert "is None" in str(exc_info.exception)
    
    def test_rejects_non_model_intermediate(self):
        """Test that navigating through non-model fields is rejected."""
        from dakota.spec.validation.rules import _apply_mutations
        
        # 'name' is a string, not a model
        instance = OuterModel(
            inner=InnerModel(count=1)
        )
        
        with self.assertRaises(RuntimeError) as exc_info:
            _apply_mutations(instance, {"name.something": 1.0})
        
        assert "not a model instance" in str(exc_info.exception)
    
    def test_rejects_invalid_leaf_field(self):
        """Test that invalid leaf field names are rejected."""
        from dakota.spec.validation.rules import _apply_mutations
        
        instance = OuterModel(
            inner=InnerModel(count=1)
        )
        
        with self.assertRaises(RuntimeError) as exc_info:
            _apply_mutations(instance, {"inner.nonexistent": 1.0})
        
        assert "not found" in str(exc_info.exception)
        assert "nonexistent" in str(exc_info.exception)


# ============================================================================
# Integration tests
# ============================================================================

class TestIntegration(unittest.TestCase):
    """Integration tests using multiple rules together."""
    
    def test_full_design_variable_validation(self):
        """ContinuousDesign with explicit bounds: _computed_initial_point is midpoint."""
        instance = ContinuousDesign(
            count=3,
            scale_types=["auto"],
            lower_bounds=[-1e10, -1e10, -1e10],
            upper_bounds=[1e10, 1e10, 1e10],
        )

        # User fields untouched; computed fields carry effective values.
        assert instance.lower_bounds == [-1e10, -1e10, -1e10]
        assert instance.upper_bounds == [1e10, 1e10, 1e10]
        assert instance.scale_types == ["auto"]                    # stays length-1 (check-only)
        assert instance.initial_point is None                      # user field unchanged
        assert instance._computed_initial_point == [0.0, 0.0, 0.0] # midpoint of ±1e10


# ============================================================================
# CheckInterfaceBlock test fixtures
# ============================================================================

class FailureCaptureAbort(BaseModel):
    """Abort failure capture mode."""
    abort: bool = True
    
    model_config = {'extra': 'forbid'}


class FailureCaptureRecover(BaseModel):
    """Recover failure capture mode."""
    recover: bool = True
    
    model_config = {'extra': 'forbid'}


class FailureCaptureRetry(BaseModel):
    """Retry failure capture mode."""
    retry: bool = True
    
    model_config = {'extra': 'forbid'}


class FailureCaptureContinuation(BaseModel):
    """Continuation failure capture mode."""
    continuation: bool = True
    
    model_config = {'extra': 'forbid'}


FailureCaptureModel = FailureCaptureAbort | FailureCaptureRecover | FailureCaptureRetry | FailureCaptureContinuation


class BatchConcurrencyModel(BaseModel):
    """Batch concurrency settings."""
    size: int | None = None
    
    model_config = {'extra': 'forbid'}


class AsyncConcurrencyModel(BaseModel):
    """Asynchronous concurrency settings."""
    evaluation_concurrency: int | None = None
    analysis_concurrency: int | None = None
    
    model_config = {'extra': 'forbid'}


class ConcurrencyModel(BaseModel):
    """Concurrency configuration."""
    batch: BatchConcurrencyModel | None = None
    asynchronous: AsyncConcurrencyModel | None = None
    
    model_config = {'extra': 'forbid'}


class AnalysisDriversModel(BaseModel):
    """Analysis drivers configuration."""
    drivers: List[str]
    input_filter: str | None = None
    output_filter: str | None = None
    analysis_components: List[str] | None = None
    
    model_config = {'extra': 'forbid'}


class InterfaceModel(BaseModel):
    """Interface block model for testing."""
    analysis_drivers: AnalysisDriversModel | None = None
    algebraic_mappings: str | None = None
    concurrency: ConcurrencyModel | None = None
    failure_capture: FailureCaptureModel = Field(default_factory=FailureCaptureAbort)
    
    model_config = {'extra': 'forbid'}


# ============================================================================
# CheckInterfaceBlock tests
# ============================================================================

class TestCheckInterfaceBlock(unittest.TestCase):
    """Tests for CheckInterfaceBlock validation rule."""
    
    def test_passes_with_analysis_drivers(self):
        """Valid when analysis_drivers is present."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"])
        )
        rule(instance)  # Should not raise
    
    def test_passes_with_algebraic_mappings(self):
        """Valid when algebraic_mappings is present."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            algebraic_mappings="mappings.txt"
        )
        rule(instance)  # Should not raise
    
    def test_passes_with_both(self):
        """Valid when both analysis_drivers and algebraic_mappings present."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"]),
            algebraic_mappings="mappings.txt"
        )
        rule(instance)  # Should not raise
    
    def test_raises_when_neither_present(self):
        """Error when neither analysis_drivers nor algebraic_mappings."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel()
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "analysis_drivers" in str(exc_info.exception)
        assert "algebraic_mappings" in str(exc_info.exception)
    
    def test_batch_rejects_multiple_drivers(self):
        """Batch mode rejects multiple analysis drivers."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(drivers=["driver1.py", "driver2.py"]),
            concurrency=ConcurrencyModel(batch=BatchConcurrencyModel())
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "multiple analysis drivers" in str(exc_info.exception).lower()
    
    def test_batch_rejects_input_filter(self):
        """Batch mode rejects input filters."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(
                drivers=["simulator.py"],
                input_filter="preprocess.py"
            ),
            concurrency=ConcurrencyModel(batch=BatchConcurrencyModel())
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "input filter" in str(exc_info.exception).lower()
    
    def test_batch_rejects_output_filter(self):
        """Batch mode rejects output filters."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(
                drivers=["simulator.py"],
                output_filter="postprocess.py"
            ),
            concurrency=ConcurrencyModel(batch=BatchConcurrencyModel())
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "output filter" in str(exc_info.exception).lower()
    
    # def test_batch_rejects_size_one(self):
    #     """Batch mode rejects batch size of 1."""
    #     rule = CheckInterfaceBlock(context="interface")
    #     instance = InterfaceModel(
    #         analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"]),
    #         concurrency=ConcurrencyModel(batch=BatchConcurrencyModel(size=1))
    #     )
        
    #     with self.assertRaises(ValueError) as exc_info:
    #         rule(instance)
        
    #     assert "size" in str(exc_info.exception).lower()
    #     assert "1" in str(exc_info.exception)
    
    def test_batch_allows_larger_size(self):
        """Batch mode allows batch size > 1."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"]),
            concurrency=ConcurrencyModel(batch=BatchConcurrencyModel(size=10))
        )
        rule(instance)  # Should not raise
    
    def test_batch_rejects_disallowed_failure_capture(self):
        """Batch mode rejects failure capture modes other than abort/recover/retry."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"]),
            concurrency=ConcurrencyModel(batch=BatchConcurrencyModel()),
            failure_capture=FailureCaptureContinuation()
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "failure_capture" in str(exc_info.exception)
        assert "continuation" in str(exc_info.exception)
    
    def test_batch_allows_retry(self):
        """Batch mode allows retry failure capture (failed evals re-batched)."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"]),
            concurrency=ConcurrencyModel(batch=BatchConcurrencyModel()),
            failure_capture=FailureCaptureRetry()
        )
        rule(instance)  # Should not raise
    
    def test_batch_allows_abort(self):
        """Batch mode allows abort failure capture."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"]),
            concurrency=ConcurrencyModel(batch=BatchConcurrencyModel()),
            failure_capture=FailureCaptureAbort()
        )
        rule(instance)  # Should not raise
    
    def test_batch_allows_recover(self):
        """Batch mode allows recover failure capture."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"]),
            concurrency=ConcurrencyModel(batch=BatchConcurrencyModel()),
            failure_capture=FailureCaptureRecover()
        )
        rule(instance)  # Should not raise
    
    # def test_async_rejects_both_concurrency_one(self):
    #     """Async rejects both evaluation_concurrency and analysis_concurrency = 1."""
    #     rule = CheckInterfaceBlock(context="interface")
    #     instance = InterfaceModel(
    #         analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"]),
    #         concurrency=ConcurrencyModel(
    #             asynchronous=AsyncConcurrencyModel(
    #                 evaluation_concurrency=1,
    #                 analysis_concurrency=1
    #             )
    #         )
    #     )
        
    #     with self.assertRaises(ValueError) as exc_info:
    #         rule(instance)
        
    #     assert "evaluation_concurrency" in str(exc_info.exception)
    #     assert "analysis_concurrency" in str(exc_info.exception)
    
    def test_async_allows_higher_concurrency(self):
        """Async allows concurrency values > 1."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"]),
            concurrency=ConcurrencyModel(
                asynchronous=AsyncConcurrencyModel(
                    evaluation_concurrency=4,
                    analysis_concurrency=2
                )
            )
        )
        rule(instance)  # Should not raise
    
    def test_async_allows_one_concurrency_one(self):
        """Async allows one concurrency = 1 if the other is different."""
        rule = CheckInterfaceBlock(context="interface")
        instance = InterfaceModel(
            analysis_drivers=AnalysisDriversModel(drivers=["simulator.py"]),
            concurrency=ConcurrencyModel(
                asynchronous=AsyncConcurrencyModel(
                    evaluation_concurrency=1,
                    analysis_concurrency=4
                )
            )
        )
        rule(instance)  # Should not raise


class TestCheckAnalysisDrivers(unittest.TestCase):
    """Tests for CheckAnalysisDrivers validation rule."""

    def test_passes_with_one_driver(self):
        rule = CheckAnalysisDrivers(context="analysis_drivers")
        instance = AnalysisDriversModel(drivers=["simulator.py"])
        rule(instance)

    def test_rejects_empty_drivers(self):
        rule = CheckAnalysisDrivers(context="analysis_drivers")
        instance = AnalysisDriversModel(drivers=[])

        with self.assertRaises(ValueError) as exc_info:
            rule(instance)

        assert "at least one driver" in str(exc_info.exception).lower()

    def test_passes_with_even_analysis_components(self):
        rule = CheckAnalysisDrivers(context="analysis_drivers")
        instance = AnalysisDriversModel(
            drivers=["d1", "d2"],
            analysis_components=["c1", "c2", "c3", "c4"]
        )
        rule(instance)

    def test_rejects_uneven_analysis_components(self):
        rule = CheckAnalysisDrivers(context="analysis_drivers")
        instance = AnalysisDriversModel(
            drivers=["d1", "d2"],
            analysis_components=["c1", "c2", "c3"]
        )

        with self.assertRaises(ValueError) as exc_info:
            rule(instance)

        assert "evenly divisible" in str(exc_info.exception).lower()


# ============================================================================
# CheckResponseDescriptors tests
# ============================================================================

class TestComputedResponseDescriptors(unittest.TestCase):
    """Tests for _computed_descriptors computed field on ResponsesConfig."""

    def setUp(self):
        from dakota.spec.responses import (
            ResponsesConfig as _RC,
            ObjectiveFunctions as _OF,
            ObjectiveFunctionsConfig as _OFC,
            CalibrationTerms as _CT,
            CalibrationTermsConfig as _CTC,
            ResponseFunctions as _RF,
            ResponseFunctionsConfig as _RFC,
            ObjectiveFunctionsNonlinearInequalityConstraints as _OFNIC,
            ObjectiveFunctionsNonlinearEqualityConstraints as _OFNEC,
            CalibrationTermsNonlinearInequalityConstraints as _CTNIC,
        )
        from dakota.spec.shared.responses import NoGradients, NoHessians
        self._RC = _RC; self._OF = _OF; self._OFC = _OFC
        self._CT = _CT; self._CTC = _CTC
        self._RF = _RF; self._RFC = _RFC
        self._OFNIC = _OFNIC; self._OFNEC = _OFNEC; self._CTNIC = _CTNIC
        self._grad = NoGradients(); self._hess = NoHessians()

    def _rc(self, **kw):
        return self._RC(gradient_type=self._grad, hessian_type=self._hess, **kw)

    def test_user_descriptors_returned_unchanged(self):
        """When descriptors are provided, _computed_descriptors returns them."""
        r = self._rc(
            descriptors=["custom1", "custom2"],
            response_type=self._OF(objective_functions=self._OFC(count=2)),
        )
        assert r._computed_descriptors == ["custom1", "custom2"]

    def test_generates_single_objective_label(self):
        r = self._rc(response_type=self._OF(objective_functions=self._OFC(count=1)))
        assert r._computed_descriptors == ["obj_fn_1"]

    def test_generates_multiple_objective_labels(self):
        r = self._rc(response_type=self._OF(objective_functions=self._OFC(count=3)))
        assert r._computed_descriptors == ["obj_fn_1", "obj_fn_2", "obj_fn_3"]

    def test_generates_calibration_terms_labels(self):
        r = self._rc(
            response_type=self._CT(
                calibration_terms=self._CTC(
                    count=2,
                    nonlinear_inequality_constraints=self._CTNIC(count=1),
                )
            )
        )
        assert r._computed_descriptors == [
            "least_sq_term_1", "least_sq_term_2", "nln_ineq_con_1"
        ]

    def test_generates_response_function_labels(self):
        r = self._rc(response_type=self._RF(response_functions=self._RFC(count=2)))
        assert r._computed_descriptors == ["response_fn_1", "response_fn_2"]

    def test_generates_full_optimization_labels(self):
        r = self._rc(
            response_type=self._OF(
                objective_functions=self._OFC(
                    count=1,
                    nonlinear_inequality_constraints=self._OFNIC(count=2),
                    nonlinear_equality_constraints=self._OFNEC(count=1),
                )
            )
        )
        assert r._computed_descriptors == [
            "obj_fn_1", "nln_ineq_con_1", "nln_ineq_con_2", "nln_eq_con_1"
        ]


# ============================================================================
# CheckFdGradientStepSize tests
# ============================================================================

class TestCheckFdGradientStepSize(unittest.TestCase):
    """Tests for CheckFdGradientStepSize validation rule."""
    
    def test_passes_for_dakota_source(self):
        """Dakota source allows multiple step sizes."""
        rule = CheckFdGradientStepSize(context="responses")
        instance = ResponsesConfig(
            gradient_type=NumericalGradients(
                numerical_gradients=NumericalGradientsConfig(
                    method_source=MixedGradientsMethodSourceDakota(),
                    fd_step_size=[0.001, 0.002, 0.003]
                )
            ),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_for_vendor_single_step(self):
        """Vendor with single step size should pass."""
        rule = CheckFdGradientStepSize(context="responses")
        instance = ResponsesConfig(
            gradient_type=NumericalGradients(
                numerical_gradients=NumericalGradientsConfig(
                    method_source=MixedGradientsMethodSourceVendor(),
                    fd_step_size=[0.001]
                )
            ),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_for_vendor_multiple_steps(self):
        """Vendor gradients with multiple step sizes should raise."""
        rule = CheckFdGradientStepSize(context="responses")
        instance = ResponsesConfig(
            gradient_type=NumericalGradients(
                numerical_gradients=NumericalGradientsConfig(
                    method_source=MixedGradientsMethodSourceVendor(),
                    fd_step_size=[0.001, 0.002]
                )
            ),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "vendor" in str(exc_info.exception)


# ============================================================================
# CheckMixedGradients tests
# ============================================================================

class TestCheckMixedGradients(unittest.TestCase):
    """Tests for CheckMixedGradients validation rule."""
    
    def test_skips_when_not_mixed(self):
        """Should skip when gradient_type is not MixedGradients."""
        rule = CheckMixedGradients(context="responses")
        instance = ResponsesConfig(
            gradient_type=NumericalGradients(
                numerical_gradients=NumericalGradientsConfig()
            ),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_with_valid_coverage(self):
        """Valid coverage of all functions should pass."""
        rule = CheckMixedGradients(context="responses")
        instance = ResponsesConfig(
            gradient_type=MixedGradients(
                mixed_gradients=MixedGradientsConfig(
                    id_analytic_gradients=[1, 3],
                    id_numerical_gradients=[2]
                )
            ),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_on_out_of_range_id(self):
        """ID outside valid range should raise."""
        rule = CheckMixedGradients(context="responses")
        instance = ResponsesConfig(
            gradient_type=MixedGradients(
                mixed_gradients=MixedGradientsConfig(
                    id_analytic_gradients=[1, 4],  # 4 is out of range
                    id_numerical_gradients=[2]
                )
            ),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "1 and 3" in str(exc_info.exception)
    
    def test_raises_on_missing_function(self):
        """Missing function in coverage should raise."""
        rule = CheckMixedGradients(context="responses")
        instance = ResponsesConfig(
            gradient_type=MixedGradients(
                mixed_gradients=MixedGradientsConfig(
                    id_analytic_gradients=[1],
                    id_numerical_gradients=[2]
                    # Function 3 is missing
                )
            ),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "Function 3" in str(exc_info.exception)
        assert "missing" in str(exc_info.exception)
    
    def test_raises_on_duplicate_function(self):
        """Duplicate function in coverage should raise."""
        rule = CheckMixedGradients(context="responses")
        instance = ResponsesConfig(
            gradient_type=MixedGradients(
                mixed_gradients=MixedGradientsConfig(
                    id_analytic_gradients=[1, 2],
                    id_numerical_gradients=[2, 3]  # 2 is duplicated
                )
            ),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "Function 2" in str(exc_info.exception)
        assert "replicated" in str(exc_info.exception)


# ============================================================================
# CheckMixedHessians tests
# ============================================================================

class TestCheckMixedHessians(unittest.TestCase):
    """Tests for CheckMixedHessians validation rule."""
    
    def test_skips_when_not_mixed(self):
        """Should skip when hessian_type is not MixedHessians."""
        rule = CheckMixedHessians(context="responses")
        instance = ResponsesConfig(
            hessian_type=NoHessians(),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_with_valid_coverage(self):
        """Valid coverage across all three ID sets should pass."""
        rule = CheckMixedHessians(context="responses")
        instance = ResponsesConfig(
            hessian_type=MixedHessians(
                mixed_hessians=MixedHessiansConfig(
                    id_analytic_hessians=[1],
                    id_numerical_hessians=IdNumericalHessians(values=[2, 3]),
                    id_quasi_hessians=IdQuasiHessians(values=[4])
                )
            ),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=4)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_on_missing_function(self):
        """Missing function in coverage should raise."""
        rule = CheckMixedHessians(context="responses")
        instance = ResponsesConfig(
            hessian_type=MixedHessians(
                mixed_hessians=MixedHessiansConfig(
                    id_analytic_hessians=[1],
                    id_numerical_hessians=IdNumericalHessians(values=[2])
                    # Function 3 is missing
                )
            ),
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "Function 3" in str(exc_info.exception)
        assert "missing" in str(exc_info.exception)


# ============================================================================
# DefaultInequalityBounds tests
# ============================================================================

class TestComputedInequalityBounds(unittest.TestCase):
    """Tests for _computed_lower_bounds/_computed_upper_bounds computed fields."""

    def setUp(self):
        from dakota.spec.responses import (
            ObjectiveFunctionsNonlinearInequalityConstraints as _OFNIC,
            CalibrationTermsNonlinearInequalityConstraints as _CTNIC,
        )
        self._OFNIC = _OFNIC
        self._CTNIC = _CTNIC

    def test_default_lower_bound_is_neg_inf(self):
        c = self._OFNIC(count=3)
        assert c._computed_lower_bounds == [float("-inf")] * 3

    def test_default_upper_bound_is_zero(self):
        c = self._OFNIC(count=3)
        assert c._computed_upper_bounds == [0.0] * 3

    def test_user_lower_bounds_returned(self):
        c = self._OFNIC(count=2, lower_bounds=[-10.0, -20.0])
        assert c._computed_lower_bounds == [-10.0, -20.0]

    def test_user_upper_bounds_returned(self):
        c = self._OFNIC(count=2, upper_bounds=[5.0, 10.0])
        assert c._computed_upper_bounds == [5.0, 10.0]

    def test_calibration_terms_variant(self):
        c = self._CTNIC(count=2)
        assert c._computed_lower_bounds == [float("-inf")] * 2
        assert c._computed_upper_bounds == [0.0] * 2


# ============================================================================
# DefaultEqualityTargets tests
# ============================================================================

class TestComputedEqualityTargets(unittest.TestCase):
    """Tests for _computed_targets computed field on equality constraint models."""

    def setUp(self):
        from dakota.spec.responses import (
            ObjectiveFunctionsNonlinearEqualityConstraints as _OFNEC,
            CalibrationTermsNonlinearEqualityConstraints as _CTNEC,
        )
        self._OFNEC = _OFNEC
        self._CTNEC = _CTNEC

    def test_default_targets_are_zero(self):
        c = self._OFNEC(count=3)
        assert c._computed_targets == [0.0] * 3

    def test_user_targets_returned(self):
        c = self._OFNEC(count=2, targets=[1.0, 2.0])
        assert c._computed_targets == [1.0, 2.0]

    def test_calibration_terms_variant(self):
        c = self._CTNEC(count=2)
        assert c._computed_targets == [0.0] * 2


# ============================================================================
# CheckResponseDescriptorsLength tests
# ============================================================================

class TestCheckResponseDescriptorsLength(unittest.TestCase):
    """Tests for CheckResponseDescriptorsLength validation rule."""
    
    def test_skips_when_no_descriptors(self):
        """Should skip when descriptors are not provided."""
        rule = CheckResponseDescriptorsLength(context="responses")
        instance = ResponsesConfig(
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_when_length_matches(self):
        """Should pass when descriptors length matches function count."""
        rule = CheckResponseDescriptorsLength(context="responses")
        instance = ResponsesConfig(
            descriptors=["f1", "f2", "f3"],
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_with_constraints(self):
        """Should count objectives + constraints correctly."""
        rule = CheckResponseDescriptorsLength(context="responses")
        instance = ResponsesConfig(
            descriptors=["obj", "c1", "c2"],
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(
                    count=1,
                    nonlinear_inequality_constraints=NonlinearInequalityConstraints(count=2)
                )
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_when_length_mismatch(self):
        """Should raise when descriptors length doesn't match."""
        rule = CheckResponseDescriptorsLength(context="responses")
        instance = ResponsesConfig(
            descriptors=["f1", "f2"],  # Only 2, but we have 3
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "2" in str(exc_info.exception)
        assert "3" in str(exc_info.exception)


# ============================================================================
# CheckResponseDescriptorsValid tests
# ============================================================================

class TestCheckDescriptorsValid(unittest.TestCase):
    """Tests for CheckDescriptorsValid unified validation rule."""
    
    def test_skips_when_no_descriptors(self):
        """Should skip when descriptors are not provided."""
        rule = CheckDescriptorsValid(context="responses", check_uniqueness=True)
        instance = ResponsesConfig(
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_valid_descriptors(self):
        """Should pass with valid descriptors."""
        rule = CheckDescriptorsValid(context="responses", check_uniqueness=True)
        instance = ResponsesConfig(
            descriptors=["obj_fn_1", "constraint_A", "_private"],
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_special_characters(self):
        """Should pass with special characters like hyphens."""
        rule = CheckDescriptorsValid(context="responses", check_uniqueness=True)
        instance = ResponsesConfig(
            descriptors=["obj-fn-1", "constraint.A", "name#2"],
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_starts_with_digit_but_not_number(self):
        """Should pass when descriptor starts with digit but isn't a pure number."""
        rule = CheckDescriptorsValid(context="responses", check_uniqueness=True)
        instance = ResponsesConfig(
            descriptors=["2bad", "3rd_place", "4ever"],
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        rule(instance)  # Should not raise - these are not pure numbers
    
    def test_raises_on_duplicate_when_uniqueness_checked(self):
        """Should raise on duplicate descriptors when check_uniqueness=True."""
        rule = CheckDescriptorsValid(context="responses", check_uniqueness=True)
        instance = ResponsesConfig(
            descriptors=["f1", "f2", "f1"],  # f1 is duplicated
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "Duplicate" in str(exc_info.exception)
        assert "f1" in str(exc_info.exception)
    
    def test_allows_duplicate_when_uniqueness_not_checked(self):
        """Should allow duplicates when check_uniqueness=False."""
        rule = CheckDescriptorsValid(context="variables", check_uniqueness=False)
        instance = ContinuousDesignModel(
            count=3,
            descriptors=["x1", "x1", "x1"]  # All same - allowed without uniqueness check
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_on_pure_number(self):
        """Should raise when descriptor is a pure number."""
        rule = CheckDescriptorsValid(context="responses", check_uniqueness=True)
        instance = ResponsesConfig(
            descriptors=["f1", "123", "f3"],
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "123" in str(exc_info.exception)
        assert "number" in str(exc_info.exception)
    
    def test_raises_on_float_number(self):
        """Should raise when descriptor is a floating-point number."""
        rule = CheckDescriptorsValid(context="responses", check_uniqueness=True)
        instance = ResponsesConfig(
            descriptors=["f1", "3.14159", "f3"],
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "3.14159" in str(exc_info.exception)
        assert "number" in str(exc_info.exception)
    
    def test_raises_on_scientific_notation(self):
        """Should raise when descriptor is scientific notation."""
        rule = CheckDescriptorsValid(context="responses", check_uniqueness=True)
        instance = ResponsesConfig(
            descriptors=["f1", "1e10", "f3"],
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "1e10" in str(exc_info.exception)
        assert "number" in str(exc_info.exception)
    
    def test_raises_on_nan_inf(self):
        """Should raise when descriptor is nan or inf."""
        rule = CheckDescriptorsValid(context="responses", check_uniqueness=True)
        
        for num_str in ["nan", "NaN", "inf", "INF", "-inf", "+infinity"]:
            instance = ResponsesConfig(
                descriptors=["f1", num_str, "f3"],
                response_type=ObjectiveFunctions(
                    objective_functions=ObjectiveFunctionsConfig(count=3)
                )
            )
            
            with self.assertRaises(ValueError) as exc_info:
                rule(instance)
            
            assert "number" in str(exc_info.exception)
    
    def test_raises_on_whitespace(self):
        """Should raise when descriptor contains whitespace."""
        rule = CheckDescriptorsValid(context="responses", check_uniqueness=True)
        instance = ResponsesConfig(
            descriptors=["f1", "bad name", "f3"],
            response_type=ObjectiveFunctions(
                objective_functions=ObjectiveFunctionsConfig(count=3)
            )
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "whitespace" in str(exc_info.exception)


# ============================================================================
# CheckPermittedValues tests
# ============================================================================

class TestCheckPermittedValues(unittest.TestCase):
    """Tests for CheckPermittedValues generic validation rule."""
    
    def test_skips_when_not_provided(self):
        """Should skip when scale_types not provided."""
        rule = CheckPermittedValues(
            context="objective_functions",
            field_name="primary_scale_types",
            permitted_values=["value", "log", "none"]
        )
        instance = ObjectiveFunctionsConfig(count=3)
        
        rule(instance)  # Should not raise
    
    def test_passes_valid_types(self):
        """Should pass with valid scale types."""
        rule = CheckPermittedValues(
            context="objective_functions",
            field_name="primary_scale_types",
            permitted_values=["value", "log", "none"]
        )
        instance = ObjectiveFunctionsConfig(
            count=2,
            primary_scale_types=["value", "log"]
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_on_invalid(self):
        """Should raise on invalid scale type."""
        rule = CheckPermittedValues(
            context="objective_functions",
            field_name="primary_scale_types",
            permitted_values=["value", "log", "none"]
        )
        instance = ObjectiveFunctionsConfig(
            count=2,
            primary_scale_types=["value", "invalid"]
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "invalid" in str(exc_info.exception)
        assert "primary_scale_types[1]" in str(exc_info.exception)
    
    def test_constraint_scale_types(self):
        """Should validate constraint scale types."""
        rule = CheckPermittedValues(
            context="constraints",
            field_name="scale_types",
            permitted_values=["value", "auto", "log", "none"]
        )
        instance = NonlinearInequalityConstraints(
            count=4,
            scale_types=["value", "auto", "log", "none"]
        )
        
        rule(instance)  # Should not raise
    
    def test_constraint_scale_types_invalid(self):
        """Should reject invalid constraint scale type."""
        rule = CheckPermittedValues(
            context="constraints",
            field_name="scale_types",
            permitted_values=["value", "auto", "log", "none"]
        )
        instance = NonlinearInequalityConstraints(
            count=2,
            scale_types=["value", "bad"]
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "bad" in str(exc_info.exception)


# ============================================================================
# CheckScalesRequired tests
# ============================================================================

class TestCheckScalesRequired(unittest.TestCase):
    """Tests for CheckScalesRequired generic validation rule."""
    
    def test_skips_when_no_scale_types(self):
        """Should skip when scale_types not provided."""
        rule = CheckScalesRequired(
            context="continuous_design",
            scale_types_field="scale_types",
            scales_field="scales"
        )
        instance = ContinuousDesignModel(count=3)
        
        rule(instance)  # Should not raise
    
    def test_passes_when_no_value_type(self):
        """Should pass when scale_types doesn't include 'value'."""
        rule = CheckScalesRequired(
            context="continuous_design",
            scale_types_field="scale_types",
            scales_field="scales"
        )
        instance = ContinuousDesignModel(
            count=2,
            scale_types=["auto", "log"]
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_when_scales_provided(self):
        """Should pass when value type has scales."""
        rule = CheckScalesRequired(
            context="continuous_design",
            scale_types_field="scale_types",
            scales_field="scales"
        )
        instance = ContinuousDesignModel(
            count=2,
            scale_types=["value", "auto"],
            scales=[1.0, 2.0]
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_when_value_without_scales(self):
        """Should raise when 'value' type but no scales."""
        rule = CheckScalesRequired(
            context="continuous_design",
            scale_types_field="scale_types",
            scales_field="scales"
        )
        instance = ContinuousDesignModel(
            count=2,
            scale_types=["value", "auto"]
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "value" in str(exc_info.exception)
        assert "scales" in str(exc_info.exception)


# ============================================================================
# CheckConstraintBoundsOrdering tests
# ============================================================================

class TestCheckConstraintBoundsOrdering(unittest.TestCase):
    """Tests for CheckConstraintBoundsOrdering validation rule."""
    
    def test_skips_when_no_bounds(self):
        """Should skip when bounds not provided."""
        rule = CheckConstraintBoundsOrdering(context="constraints")
        instance = NonlinearInequalityConstraints(count=3)
        
        rule(instance)  # Should not raise
    
    def test_passes_valid_ordering(self):
        """Should pass when lower < upper."""
        rule = CheckConstraintBoundsOrdering(context="constraints")
        instance = NonlinearInequalityConstraints(
            count=3,
            lower_bounds=[-10.0, -5.0, 0.0],
            upper_bounds=[0.0, 5.0, 10.0]
        )
        
        rule(instance)  # Should not raise
    
    def test_passes_equal_bounds(self):
        """Should pass when lower == upper (equality constraint behavior)."""
        rule = CheckConstraintBoundsOrdering(context="constraints")
        instance = NonlinearInequalityConstraints(
            count=2,
            lower_bounds=[0.0, 5.0],
            upper_bounds=[0.0, 5.0]
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_when_lower_exceeds_upper(self):
        """Should raise when lower > upper."""
        rule = CheckConstraintBoundsOrdering(context="constraints")
        instance = NonlinearInequalityConstraints(
            count=3,
            lower_bounds=[-10.0, 10.0, 0.0],  # 10.0 > 5.0
            upper_bounds=[0.0, 5.0, 10.0]
        )

        with self.assertRaises(ValueError) as exc_info:
            rule(instance)

        assert "lower_bounds[1]" in str(exc_info.exception)
        assert "10" in str(exc_info.exception)
        assert "exceeds" in str(exc_info.exception)


# ============================================================================
# TestConstraintBoundsOrderingEffective tests
# ============================================================================

class TestConstraintBoundsOrderingEffective(unittest.TestCase):
    """Check that bounds-ordering validation uses effective (default) bounds.

    When only lower_bounds are provided, the effective upper bound defaults to
    0.0.  A positive lower bound must therefore be caught even though the user
    never specified upper_bounds.
    """

    def setUp(self):
        from dakota.spec.responses import (
            ObjectiveFunctionsNonlinearInequalityConstraints as _OFNIC,
        )
        self._OFNIC = _OFNIC

    def test_raises_when_user_lower_exceeds_default_upper(self):
        """lower_bounds=[1.0] with no upper_bounds → effective ub=0.0 → error at construction."""
        from pydantic import ValidationError
        with self.assertRaises((ValueError, ValidationError)) as exc_info:
            self._OFNIC(count=1, lower_bounds=[1.0])
        assert "lower_bounds[0]" in str(exc_info.exception)
        assert "exceeds" in str(exc_info.exception)

    def test_passes_when_user_lower_below_default_upper(self):
        """lower_bounds=[-5.0] with no upper_bounds → effective ub=0.0 → ok."""
        self._OFNIC(count=1, lower_bounds=[-5.0])  # must not raise

    def test_passes_absent_bounds_use_defaults(self):
        """No user bounds at all → lb=-inf, ub=0.0 → always valid."""
        self._OFNIC(count=3)  # must not raise


# ============================================================================
# Variable Validator Test Fixtures
# ============================================================================

class ContinuousDesignModel(BaseModel):
    """Model for testing continuous_design validators."""
    count: int = 3
    descriptors: Optional[List[str]] = None
    lower_bounds: Optional[List[float]] = None
    upper_bounds: Optional[List[float]] = None
    scale_types: Optional[List[str]] = None
    scales: Optional[List[float]] = None
    
    model_config = {'extra': 'forbid'}


# ============================================================================
# CheckVariableDescriptorsLength tests
# ============================================================================

class TestCheckVariableDescriptorsLength(unittest.TestCase):
    """Tests for CheckVariableDescriptorsLength validation rule."""
    
    def test_skips_when_no_descriptors(self):
        """Should skip when descriptors are not provided."""
        rule = CheckVariableDescriptorsLength(context="continuous_design")
        instance = ContinuousDesignModel(count=3)
        
        rule(instance)  # Should not raise
    
    def test_passes_when_length_matches(self):
        """Should pass when descriptors length matches count."""
        rule = CheckVariableDescriptorsLength(context="continuous_design")
        instance = ContinuousDesignModel(
            count=3,
            descriptors=["x1", "x2", "x3"]
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_when_length_mismatch(self):
        """Should raise when descriptors length doesn't match count."""
        rule = CheckVariableDescriptorsLength(context="continuous_design")
        instance = ContinuousDesignModel(
            count=3,
            descriptors=["x1", "x2"]  # Only 2, but count is 3
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "2" in str(exc_info.exception)
        assert "3" in str(exc_info.exception)


# ============================================================================
# CheckVariableBoundsOrdering tests
# ============================================================================

class TestCheckVariableBoundsOrdering(unittest.TestCase):
    """Tests for CheckVariableBoundsOrdering validation rule."""
    
    def test_skips_when_no_bounds(self):
        """Should skip when bounds not provided."""
        rule = CheckVariableBoundsOrdering(context="continuous_design")
        instance = ContinuousDesignModel(count=3)
        
        rule(instance)  # Should not raise
    
    def test_passes_valid_ordering(self):
        """Should pass when lower < upper."""
        rule = CheckVariableBoundsOrdering(context="continuous_design")
        instance = ContinuousDesignModel(
            count=3,
            lower_bounds=[-10.0, 0.0, 1.0],
            upper_bounds=[0.0, 5.0, 10.0]
        )
        
        rule(instance)  # Should not raise
    
    def test_raises_when_lower_exceeds_upper(self):
        """Should raise when lower > upper."""
        rule = CheckVariableBoundsOrdering(context="continuous_design")
        instance = ContinuousDesignModel(
            count=3,
            lower_bounds=[-10.0, 10.0, 1.0],  # 10.0 > 5.0
            upper_bounds=[0.0, 5.0, 10.0]
        )
        
        with self.assertRaises(ValueError) as exc_info:
            rule(instance)
        
        assert "lower_bounds[1]" in str(exc_info.exception)
        assert "exceeds" in str(exc_info.exception)


# ============================================================================
# Computed field tests
# ============================================================================

class TestComputedFields(unittest.TestCase):
    """Tests for computed fields: values accessed via model _computed_* properties."""

    def test_histogram_bin_uncertain_bounds(self):
        """HistogramBinUncertain lower/upper bounds are first/last abscissa per variable."""
        # count=1, 3 abscissas → 2 bins; lower = first abscissa, upper = last abscissa
        hbu = HistogramBinUncertain(
            count=1,
            abscissas=[1.0, 2.0, 4.0],
            density={"ordinates": [0.5, 1.0, 0.0]},
        )
        self.assertEqual(hbu._computed_lower_bounds, [1.0])
        self.assertEqual(hbu._computed_upper_bounds, [4.0])

    def test_histogram_point_real_uncertain_bounds(self):
        """HistogramPointUncertainReal lower/upper bounds are first/last abscissa."""
        hpr = HistogramPointUncertainReal(
            count=1,
            abscissas=[1.5, 2.5, 3.5],
            counts=[1.0, 2.0, 1.0],
        )
        self.assertEqual(hpr._computed_lower_bounds, [1.5])
        self.assertEqual(hpr._computed_upper_bounds, [3.5])

    def test_continuous_interval_uncertain_inferred_bounds(self):
        """ContinuousIntervalUncertain inferred bounds span all intervals."""
        ci = ContinuousIntervalUncertain(
            count=1,
            num_intervals=[2],
            interval_probabilities=[0.4, 0.6],
            lower_bounds=[1.0, 3.0],
            upper_bounds=[2.0, 4.0],
        )
        self.assertEqual(ci._computed_inferred_lower_bounds, [1.0])
        self.assertEqual(ci._computed_inferred_upper_bounds, [4.0])

    def test_cpp_computed_field_decl_schema_metadata(self):
        """cpp_computed_field_decl registers function name and type in x-computed-fields."""
        schema = ContinuousDesign.model_json_schema(mode="serialization")
        cf = schema.get("x-computed-fields", {})
        self.assertIn("_computed_lower_bounds", cf)
        # Collapsed into generic constant_real_bound with args
        self.assertEqual(cf["_computed_lower_bounds"]["function"],
                         "constant_real_bound")
        self.assertEqual(cf["_computed_lower_bounds"]["args"],
                         {"field": "lower_bounds", "default": "-inf"})
        self.assertEqual(cf["_computed_lower_bounds"]["type"], "array")
        self.assertEqual(cf["_computed_lower_bounds"]["items"], {"type": "number"})
        # Descriptors also collapsed with prefix arg
        self.assertIn("_computed_descriptors", cf)
        self.assertEqual(cf["_computed_descriptors"]["function"], "make_descriptors")
        self.assertEqual(cf["_computed_descriptors"]["args"], {"prefix": "cdv_"})


# ============================================================================
# Lazy loading tests
# ============================================================================

class TestLazyLoading(unittest.TestCase):
    """Tests verifying lazy-loading behaviour of dakota_validation_cpp.

    The C++ extension must NOT be required at import time:
      - ``import dakota.spec`` must work without the .so present.
      - ``DakotaStudy.model_json_schema()`` must work without the .so present.
    When the extension IS missing but model construction is attempted, a clear
    ImportError must be raised (not AttributeError, not a silent pass).
    """

    def test_import_spec_without_extension(self):
        """dakota.spec can be imported in a subprocess with the .so hidden."""
        script = "\n".join([
            "import sys",
            # Hide the C++ extension by blocking it in sys.modules before any import
            "sys.modules['dakota.spec.validation.dakota_validation_cpp'] = None",
            "import dakota.spec",
            "print('ok')",
        ])
        result = subprocess.run(
            [sys.executable, "-c", script],
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, msg=f"stderr: {result.stderr}")
        self.assertIn("ok", result.stdout)

    def test_json_schema_without_extension(self):
        """DakotaStudy.model_json_schema() works without the .so present."""
        script = "\n".join([
            "import sys",
            "sys.modules['dakota.spec.validation.dakota_validation_cpp'] = None",
            "from dakota.spec import DakotaStudy",
            "schema = DakotaStudy.model_json_schema()",
            "assert isinstance(schema, dict), 'schema is not a dict'",
            "print('ok')",
        ])
        result = subprocess.run(
            [sys.executable, "-c", script],
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, msg=f"stderr: {result.stderr}")
        self.assertIn("ok", result.stdout)

    def test_construction_raises_import_error_without_extension(self):
        """Constructing a validated model without the .so raises a clear ImportError."""
        script = "\n".join([
            "import sys",
            "sys.modules['dakota.spec.validation.dakota_validation_cpp'] = None",
            "from dakota.spec.variables import NormalUncertain",
            "try:",
            "    NormalUncertain(count=1, means=[0.0], std_deviations=[1.0])",
            "    print('NO_ERROR')",
            "except ImportError as e:",
            "    print('ImportError:', e)",
            "except Exception as e:",
            "    print('OtherError:', type(e).__name__, e)",
        ])
        result = subprocess.run(
            [sys.executable, "-c", script],
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, msg=f"stderr: {result.stderr}")
        self.assertNotIn("NO_ERROR", result.stdout)
        self.assertIn("ImportError", result.stdout)
        self.assertIn("dakota_validation_cpp", result.stdout)
        self.assertNotIn("OtherError", result.stdout)


class TestGeneratedModels(unittest.TestCase):
    def test_reject_internal_only_fields(self):
        install_python = os.path.normpath(
            os.path.join(os.path.dirname(__file__), "..", "..", "install", "lib", "python")
        )
        original_path = list(sys.path)
        dakota_modules = {
            name: module
            for name, module in sys.modules.items()
            if name == "dakota" or name.startswith("dakota.")
        }

        try:
            for name in list(dakota_modules):
                sys.modules.pop(name, None)
            sys.path.insert(0, install_python)
            generated_variables = importlib.import_module("dakota.spec.variables")
            NormalUncertain = generated_variables.NormalUncertain

            # initial_point_user_provided was removed in step 7; it is now
            # rejected as an extra (unknown) field by Pydantic.
            with self.assertRaisesRegex(ValueError, "Extra inputs are not permitted"):
                NormalUncertain(
                    count=1,
                    means=[1.0],
                    std_deviations=[0.5],
                    initial_point_user_provided=True,
                )

            with self.assertRaisesRegex(ValueError, "Extra inputs are not permitted"):
                NormalUncertain(
                    count=1,
                    means=[1.0],
                    std_deviations=[0.5],
                    inferred_lower_bounds=[0.0],
                )

            LognormalUncertain = generated_variables.LognormalUncertain

            with self.assertRaisesRegex(ValueError, "Extra inputs are not permitted"):
                LognormalUncertain(
                    count=1,
                    parameters={"option_1": {"means": [1.0], "std_deviations": [0.5]}},
                    inferred_upper_bounds=[2.0],
                )
        finally:
            sys.path[:] = original_path
            for name in list(sys.modules):
                if name == "dakota" or name.startswith("dakota."):
                    sys.modules.pop(name, None)
            sys.modules.update(dakota_modules)


# ============================================================================
# Tests for CheckAllVariableDescriptorsUnique
# ============================================================================

class TestCheckAllVariableDescriptorsUnique(unittest.TestCase):
    """Tests for the cross-variable-type descriptor uniqueness check.

    The check runs on VariablesConfig via the C++ backend and must detect
    duplicates even when some descriptors are generated (not user-supplied).
    """

    def _make_vars(self, **kwargs):
        """Validate a VariablesConfig dict; re-import to pick up overlay .so."""
        from dakota.spec.variables import VariablesConfig
        return VariablesConfig.model_validate(kwargs)

    def test_cpp_user_vs_user_duplicate_rejected(self):
        """Duplicate descriptor across two user-supplied sets is rejected."""
        with self.assertRaises(ValueError) as ctx:
            self._make_vars(
                normal_uncertain={"count": 1, "means": [0.0], "std_deviations": [1.0], "descriptors": ["x"]},
                uniform_uncertain={"count": 1, "lower_bounds": [0.0], "upper_bounds": [1.0], "descriptors": ["x"]},
            )
        self.assertIn("x", str(ctx.exception))

    def test_cpp_user_vs_generated_duplicate_rejected(self):
        """User descriptor that collides with a generated name is rejected.

        normal_uncertain count=2, no descriptors → generates nuv_1, nuv_2.
        uniform_uncertain with descriptor 'nuv_1' → conflict.
        """
        with self.assertRaises(ValueError) as ctx:
            self._make_vars(
                normal_uncertain={"count": 2, "means": [0.0, 1.0], "std_deviations": [1.0, 1.0]},
                uniform_uncertain={"count": 1, "lower_bounds": [0.0], "upper_bounds": [1.0], "descriptors": ["nuv_1"]},
            )
        self.assertIn("nuv_1", str(ctx.exception))

    def test_cpp_distinct_user_descriptors_accepted(self):
        """Distinct user-supplied descriptors are accepted."""
        vc = self._make_vars(
            normal_uncertain={"count": 1, "means": [0.0], "std_deviations": [1.0], "descriptors": ["x"]},
            uniform_uncertain={"count": 1, "lower_bounds": [0.0], "upper_bounds": [1.0], "descriptors": ["y"]},
        )
        self.assertIsNotNone(vc)

    def test_cpp_all_generated_descriptors_accepted(self):
        """When no descriptors are set all names are generated and unique."""
        vc = self._make_vars(
            normal_uncertain={"count": 2, "means": [0.0, 1.0], "std_deviations": [1.0, 1.0]},
            uniform_uncertain={"count": 2, "lower_bounds": [0.0, 0.0], "upper_bounds": [1.0, 1.0]},
        )
        self.assertIsNotNone(vc)



# ============================================================================
# Guard test: VAR_CHILD_PATHS and C++ var_table match src/dakota.json
# ============================================================================

class TestCheckAllVariableDescriptorsUniqueTableGuard(unittest.TestCase):
    """Verify the Python VAR_CHILD_PATHS list and the C++ var_table in
    check_all_variable_descriptors_unique both match the _computed_descriptors
    entries in src/dakota.json.

    If a new variable type gains _computed_descriptors in the schema, this test
    fails until the Python and C++ tables are updated to include it.
    """

    # Relative path from the test file to the Dakota source root.
    _SOURCE_ROOT = os.path.normpath(
        os.path.join(os.path.dirname(__file__), "..", "..", "..", "..", "src")
    )

    @classmethod
    def _load_schema_paths(cls):
        """Return sorted list of dotted paths from dakota.json that have
        _computed_descriptors under VariablesConfig children."""
        schema_path = os.path.join(cls._SOURCE_ROOT, "dakota.json")
        if not os.path.exists(schema_path):
            raise unittest.SkipTest(f"dakota.json not found at {schema_path}")

        import json as json_mod
        with open(schema_path) as f:
            schema = json_mod.load(f)

        defs = schema.get("$defs", {})
        vars_def = defs.get("VariablesConfig", {})
        props = vars_def.get("properties", {})

        result = []

        def get_ref_def(prop_def):
            if "$ref" in prop_def:
                return defs.get(prop_def["$ref"].split("/")[-1], {})
            if "anyOf" in prop_def:
                for opt in prop_def["anyOf"]:
                    if "$ref" in opt:
                        return defs.get(opt["$ref"].split("/")[-1], {})
            return {}

        for prop_name, prop_def in props.items():
            child_def = get_ref_def(prop_def)
            if not child_def:
                continue
            xcf = child_def.get("x-computed-fields", {})
            if "_computed_descriptors" in xcf:
                result.append(prop_name)
            else:
                # Check one level deeper (e.g. discrete_design_set.integer)
                for sub_name, sub_prop_def in child_def.get("properties", {}).items():
                    sub_def = get_ref_def(sub_prop_def)
                    if not sub_def:
                        continue
                    if "_computed_descriptors" in sub_def.get("x-computed-fields", {}):
                        result.append(prop_name + "." + sub_name)

        return sorted(result)

    @classmethod
    def _parse_cpp_paths(cls):
        """Parse the C++ source to extract child paths from var_table in
        check_all_variable_descriptors_unique."""
        cpp_path = os.path.normpath(
            os.path.join(
                os.path.dirname(__file__),
                "..", "src", "dakota_validation.cpp"
            )
        )
        if not os.path.exists(cpp_path):
            raise unittest.SkipTest(f"dakota_validation.cpp not found at {cpp_path}")

        import re
        with open(cpp_path) as f:
            src = f.read()

        # Extract the var_table block between "static const std::vector<VarEntry> var_table"
        # and the closing "};" of that block.
        m = re.search(
            r"static const std::vector<VarEntry> var_table\s*=\s*\{(.*?)\};",
            src, re.DOTALL
        )
        if not m:
            raise unittest.SkipTest("Could not locate var_table in dakota_validation.cpp")

        table_text = m.group(1)
        # Each entry looks like: {{"key1"}, fn} or {{"key1", "key2"}, fn}
        paths = []
        for entry_m in re.finditer(r'\{\{(".*?"(?:,\s*".*?")*)\}', table_text):
            keys_str = entry_m.group(1)
            keys = re.findall(r'"(.*?)"', keys_str)
            paths.append(".".join(keys))

        return sorted(paths)

    def test_python_var_child_paths_matches_schema(self):
        """VAR_CHILD_PATHS covers exactly the children with _computed_descriptors."""
        schema_paths = self._load_schema_paths()
        python_paths = sorted(CheckAllVariableDescriptorsUnique.VAR_CHILD_PATHS)
        self.assertEqual(
            python_paths, schema_paths,
            "VAR_CHILD_PATHS does not match _computed_descriptors entries in dakota.json.\n"
            f"  In python but not schema: {set(python_paths) - set(schema_paths)}\n"
            f"  In schema but not python: {set(schema_paths) - set(python_paths)}"
        )

    def test_cpp_var_table_matches_schema(self):
        """C++ var_table covers exactly the children with _computed_descriptors."""
        schema_paths = self._load_schema_paths()
        cpp_paths = self._parse_cpp_paths()
        self.assertEqual(
            cpp_paths, schema_paths,
            "C++ var_table does not match _computed_descriptors entries in dakota.json.\n"
            f"  In C++ but not schema: {set(cpp_paths) - set(schema_paths)}\n"
            f"  In schema but not C++: {set(schema_paths) - set(cpp_paths)}"
        )

    def test_cpp_var_table_matches_python_var_child_paths(self):
        """C++ var_table and Python VAR_CHILD_PATHS are identical."""
        python_paths = sorted(CheckAllVariableDescriptorsUnique.VAR_CHILD_PATHS)
        cpp_paths = self._parse_cpp_paths()
        self.assertEqual(
            cpp_paths, python_paths,
            "C++ var_table and Python VAR_CHILD_PATHS differ.\n"
            f"  In C++ only: {set(cpp_paths) - set(python_paths)}\n"
            f"  In Python only: {set(python_paths) - set(cpp_paths)}"
        )


# ============================================================================
# Tests for step 7: removal of initial_point_user_provided internal field, and
# the follow-up refactor replacing _computed_initial_point_user_provided with
# PRESENCE_TRUE materialization on the initial_point user field.
# Design §8 step 5 — assignment, revalidation, model_copy, rejection
# ============================================================================

class TestInitialPointUserProvidedRemoval(unittest.TestCase):
    """Verify that:
    - initial_point_user_provided is gone as a regular field (rejected as extra input)
    - _computed_initial_point_user_provided is gone as a computed field (replaced by
      PRESENCE_TRUE materialization on initial_point directly)
    - initial_point is present in model_dump only when user gave it (None excluded)
    - assignment (validate_assignment=True) no longer raises on reassigning means
    - revalidation via model_validate(model_dump(exclude_computed_fields=True)) is correct
    - model_copy(update={"means": ...}) gives fresh computed values via revalidation

    BEFORE this change, `nu.means = [20.0]` would fail with:
        ValueError: initial_point_user_provided is internal-only and cannot be provided by users
    because validate_assignment=True would re-run the before-validator which found the
    now-stale initial_point_user_provided field in the serialized form.
    """

    def _make_normal(self, **kwargs):
        from dakota.spec.variables import NormalUncertain
        return NormalUncertain(**kwargs)

    def _make_uniform(self, **kwargs):
        from dakota.spec.variables import UniformUncertain
        return UniformUncertain(**kwargs)

    def test_normal_initial_point_user_provided_field_gone(self):
        """initial_point_user_provided is not a field on NormalUncertain."""
        from dakota.spec.variables import NormalUncertain
        self.assertNotIn("initial_point_user_provided", NormalUncertain.model_fields)

    def test_normal_initial_point_user_provided_rejected_as_extra(self):
        """Passing initial_point_user_provided raises ValueError (extra input)."""
        from dakota.spec.variables import NormalUncertain
        with self.assertRaises(ValueError):
            NormalUncertain(count=1, means=[10.0], std_deviations=[1.0],
                            initial_point_user_provided=False)

    def test_normal_computed_initial_point_user_provided_gone(self):
        """_computed_initial_point_user_provided is no longer a computed field.

        The flag is now produced by PRESENCE_TRUE materialization on initial_point.
        """
        from dakota.spec.variables import NormalUncertain
        self.assertNotIn("_computed_initial_point_user_provided",
                         NormalUncertain.model_computed_fields)
        nu = NormalUncertain(count=1, means=[10.0], std_deviations=[1.0])
        self.assertFalse(hasattr(nu, "_computed_initial_point_user_provided"))

    def test_normal_initial_point_absent_from_dump_when_none(self):
        """When initial_point is not given, it is absent from model_dump (exclude_none).

        This guarantees the PRESENCE_TRUE materializer is never triggered for this
        type (the materializer only visits fields present in the JSON), so the IR flag
        stays at its default of false.
        """
        from dakota.spec.variables import NormalUncertain
        nu = NormalUncertain(count=1, means=[10.0], std_deviations=[1.0])
        dump = nu.model_dump(mode="json", exclude_none=True)
        self.assertNotIn("initial_point", dump)

    def test_normal_initial_point_present_in_dump_when_given(self):
        """When initial_point is given, it is present in model_dump (not excluded).

        This guarantees the PRESENCE_TRUE materializer is triggered and sets the flag.
        """
        from dakota.spec.variables import NormalUncertain
        nu = NormalUncertain(count=1, means=[10.0], std_deviations=[1.0],
                             initial_point=[9.0])
        dump = nu.model_dump(mode="json", exclude_none=True)
        self.assertIn("initial_point", dump)
        self.assertEqual(dump["initial_point"], [9.0])

    def test_assignment_does_not_raise(self):
        """After removing the internal field, `nu.means = [20.0]` must succeed.

        Before step 7, this raised:
            ValueError: initial_point_user_provided is internal-only and cannot be
            provided by users
        """
        nu = self._make_normal(count=1, means=[10.0], std_deviations=[1.0])
        # This was the assignment that triggered the bug:
        nu.means = [20.0]  # Must not raise
        self.assertEqual(nu.means, [20.0])

    def test_assignment_recomputes_derived_values_normal(self):
        """After nu.means = [20.0], computed fields must reflect the new mean."""
        nu = self._make_normal(count=1, means=[10.0], std_deviations=[1.0])
        nu.means = [20.0]
        # _computed_inferred_lower_bounds = mean - 3*sigma = 17.0
        self.assertAlmostEqual(nu._computed_inferred_lower_bounds[0], 17.0)
        # _computed_initial_point: no user IP → default = mean = 20.0
        self.assertAlmostEqual(nu._computed_initial_point[0], 20.0)
        # initial_point is None → absent from dump
        self.assertIsNone(nu.initial_point)

    def test_revalidation_gives_same_computed_values_normal(self):
        """model_validate(model_dump(exclude_computed_fields=True)) is idempotent."""
        from dakota.spec.variables import NormalUncertain
        nu = NormalUncertain(count=1, means=[10.0], std_deviations=[1.0])
        dump = nu.model_dump(exclude_computed_fields=True)
        nu2 = NormalUncertain.model_validate(dump)
        self.assertAlmostEqual(nu2._computed_inferred_lower_bounds[0],
                               nu._computed_inferred_lower_bounds[0])
        self.assertAlmostEqual(nu2._computed_initial_point[0],
                               nu._computed_initial_point[0])
        # Both have no user initial_point → absent from dump
        self.assertIsNone(nu2.initial_point)

    def test_revalidation_with_user_initial_point_normal(self):
        """When initial_point is provided, it round-trips via exclude_computed dump."""
        from dakota.spec.variables import NormalUncertain
        nu = NormalUncertain(count=1, means=[10.0], std_deviations=[1.0],
                             initial_point=[9.0])
        # initial_point is non-None, so it appears in the dump
        self.assertIsNotNone(nu.initial_point)
        dump = nu.model_dump(exclude_computed_fields=True)
        nu2 = NormalUncertain.model_validate(dump)
        self.assertIsNotNone(nu2.initial_point)
        self.assertAlmostEqual(nu2._computed_initial_point[0], 9.0)

    def test_model_copy_update_gives_fresh_values_normal(self):
        """model_copy(update={"means": [20.0]}) must give fresh computed values."""
        from dakota.spec.variables import NormalUncertain
        nu = NormalUncertain(count=1, means=[10.0], std_deviations=[1.0])
        # model_copy skips validation, so we revalidate manually:
        nu2_raw = nu.model_copy(update={"means": [20.0]})
        dump = nu2_raw.model_dump(exclude_computed_fields=True)
        nu2 = NormalUncertain.model_validate(dump)
        self.assertAlmostEqual(nu2._computed_initial_point[0], 20.0)
        self.assertAlmostEqual(nu2._computed_inferred_lower_bounds[0], 17.0)
        self.assertIsNone(nu2.initial_point)

    # --- Same tests for a second uncertain type (UniformUncertain) ---

    def test_uniform_initial_point_user_provided_field_gone(self):
        from dakota.spec.variables import UniformUncertain
        self.assertNotIn("initial_point_user_provided", UniformUncertain.model_fields)

    def test_uniform_initial_point_user_provided_rejected_as_extra(self):
        from dakota.spec.variables import UniformUncertain
        with self.assertRaises(ValueError):
            UniformUncertain(count=1, lower_bounds=[0.0], upper_bounds=[1.0],
                             initial_point_user_provided=False)

    def test_uniform_computed_initial_point_user_provided_gone(self):
        """_computed_initial_point_user_provided is no longer a computed field."""
        from dakota.spec.variables import UniformUncertain
        self.assertNotIn("_computed_initial_point_user_provided",
                         UniformUncertain.model_computed_fields)

    def test_uniform_assignment_does_not_raise(self):
        """Reassigning lower_bounds on a UniformUncertain must not raise."""
        uu = self._make_uniform(count=1, lower_bounds=[0.0], upper_bounds=[1.0])
        uu.lower_bounds = [0.1]
        self.assertEqual(uu.lower_bounds, [0.1])

    def test_uniform_initial_point_absent_when_not_given(self):
        """initial_point absent from dump when not given (flag stays false via PRESENCE_TRUE)."""
        uu = self._make_uniform(count=1, lower_bounds=[0.0], upper_bounds=[1.0])
        self.assertIsNone(uu.initial_point)
        dump = uu.model_dump(mode="json", exclude_none=True)
        self.assertNotIn("initial_point", dump)

    def test_uniform_initial_point_present_when_given(self):
        """initial_point present in dump when given (triggers PRESENCE_TRUE in materializer)."""
        uu = self._make_uniform(count=1, lower_bounds=[0.0], upper_bounds=[1.0],
                                initial_point=[0.3])
        self.assertIsNotNone(uu.initial_point)
        dump = uu.model_dump(mode="json", exclude_none=True)
        self.assertIn("initial_point", dump)
        self.assertAlmostEqual(uu._computed_initial_point[0], 0.3)


# ============================================================================
# Tests: computed fields rejected as input, round-trip with exclude_computed
# ============================================================================

class TestComputedFieldRejection(unittest.TestCase):
    """Computed fields must be rejected when supplied as input to model_validate.

    The before-validator in DakotaBaseModel raises ValueError (surfaced as
    ValidationError) when any key in the input dict matches a computed field
    name on the target model.
    """

    def test_top_level_computed_field_rejected(self):
        """Passing a computed field directly raises ValidationError."""
        from pydantic import ValidationError
        from dakota.spec.variables import NormalUncertain
        with self.assertRaises(ValidationError) as ctx:
            NormalUncertain.model_validate(
                {"count": 1, "means": [0.0], "std_deviations": [1.0],
                 "_computed_initial_point": [0.0]}
            )
        msg = str(ctx.exception)
        self.assertIn("_computed_initial_point", msg)
        self.assertIn("read-only", msg)

    def test_multiple_computed_fields_rejected(self):
        """Multiple computed fields are listed in the error message."""
        from pydantic import ValidationError
        from dakota.spec.variables import NormalUncertain
        with self.assertRaises(ValidationError) as ctx:
            NormalUncertain.model_validate(
                {"count": 1, "means": [0.0], "std_deviations": [1.0],
                 "_computed_initial_point": [0.0],
                 "_computed_lower_bounds": [-1.0]}
            )
        msg = str(ctx.exception)
        self.assertIn("_computed_initial_point", msg)
        self.assertIn("read-only", msg)

    def test_nested_computed_field_rejected(self):
        """Computed fields on a nested model inside VariablesConfig are also rejected."""
        from pydantic import ValidationError
        from dakota.spec.variables import VariablesConfig
        # normal_uncertain has _computed_initial_point; pass it as if it were user data
        with self.assertRaises(ValidationError) as ctx:
            VariablesConfig.model_validate(
                {"normal_uncertain": {
                    "count": 1, "means": [0.0], "std_deviations": [1.0],
                    "_computed_initial_point": [0.0],
                }}
            )
        msg = str(ctx.exception)
        self.assertIn("_computed_initial_point", msg)

    def test_model_dump_full_raises_on_revalidation(self):
        """model_validate(m.model_dump()) raises because dump includes computed fields."""
        from pydantic import ValidationError
        from dakota.spec.variables import NormalUncertain
        nu = NormalUncertain(count=1, means=[5.0], std_deviations=[1.0])
        full_dump = nu.model_dump()
        with self.assertRaises(ValidationError) as ctx:
            NormalUncertain.model_validate(full_dump)
        msg = str(ctx.exception)
        self.assertIn("read-only", msg)
        self.assertIn("exclude_computed_fields=True", msg)

    def test_round_trip_exclude_computed_normal_uncertain(self):
        """model_validate(m.model_dump(exclude_computed_fields=True)) round-trips."""
        from dakota.spec.variables import NormalUncertain
        nu = NormalUncertain(count=2, means=[1.0, 2.0], std_deviations=[0.5, 1.0])
        dump = nu.model_dump(exclude_computed_fields=True)
        nu2 = NormalUncertain.model_validate(dump)
        self.assertAlmostEqual(nu2._computed_initial_point[0],
                               nu._computed_initial_point[0])
        self.assertAlmostEqual(nu2._computed_initial_point[1],
                               nu._computed_initial_point[1])
        # _computed_initial_point_user_provided is gone; verify initial_point is absent
        self.assertIsNone(nu2.initial_point)

    def test_round_trip_exclude_computed_uniform_uncertain(self):
        """UniformUncertain round-trips with exclude_computed_fields=True."""
        from dakota.spec.variables import UniformUncertain
        uu = UniformUncertain(count=2, lower_bounds=[0.0, 1.0],
                              upper_bounds=[1.0, 2.0])
        dump = uu.model_dump(exclude_computed_fields=True)
        uu2 = UniformUncertain.model_validate(dump)
        self.assertAlmostEqual(uu2._computed_initial_point[0],
                               uu._computed_initial_point[0])
        # _computed_initial_point_user_provided is gone; verify initial_point is absent
        self.assertIsNone(uu2.initial_point)

    def test_round_trip_variables_config(self):
        """VariablesConfig round-trips; computed fields match after re-validation."""
        from dakota.spec.variables import VariablesConfig
        vc = VariablesConfig.model_validate(
            {"normal_uncertain": {"count": 1, "means": [3.0], "std_deviations": [1.0]}}
        )
        dump = vc.model_dump(exclude_computed_fields=True)
        vc2 = VariablesConfig.model_validate(dump)
        nu2 = vc2.normal_uncertain
        nu = vc.normal_uncertain
        self.assertAlmostEqual(nu2._computed_initial_point[0],
                               nu._computed_initial_point[0])


# ============================================================================
# 3a: Binding-existence tests
# ============================================================================

class TestCppBindingsExist(unittest.TestCase):
    """Every C++ function name called from Python must exist as an attribute of
    the extension module (direct calls) or be known to ComputedFieldRegistry
    (compute() calls).

    If this test fails after adding a new validator or computed-field function,
    add the corresponding pybind11 binding in bindings.cpp and register it in
    dakota_validation.cpp.
    """

    # All function names accessed as _get_cpp().<name> or
    # getattr(_get_cpp(), "<name>") in validation/*.py
    DIRECT_BINDINGS = [
        "check_adjacency_matrix",
        "check_all_variable_descriptors_unique",
        "check_analysis_drivers",
        "check_constraint_bounds_ordering",
        "check_descriptors_valid",
        "check_fd_gradient_step_size",
        "check_int_lower_bound",
        "check_interface_block",
        "check_linear_inequality_bounds_ordering",
        "check_lognormal_uncertain_bounds_ordering",
        "check_mixed_gradients",
        "check_mixed_hessians",
        "check_nonnegative_list",
        "check_permitted_values",
        "check_positive_list",
        "check_probability_list",
        "check_real_lower_bound",
        "check_real_upper_bound",
        "check_response_descriptors_length",
        "check_scales_required",
        "check_set_elements_ordering",
        "check_sum_equals_length",
        "check_variable_bounds_ordering",
        "check_variable_descriptors_length",
        "compare_length",
        "compare_length_one",
        "compare_list_lengths",
        "compute",
        "default_set_probabilities",
        "trust_region_validate",
        "uncertain_correlation_matrix_size",
    ]

    # Computed-field function names passed to cpp_computed_field() / compute()
    COMPUTED_FIELD_NAMES = [
        # Generic functions (collapsed from multiple specific functions)
        "constant_int_bound",
        "constant_real_bound",
        "make_descriptors",
        "partitioned_min_max",
        "set_initial_from_elements",
        # Specific functions (each has unique distribution-specific logic)
        "beta_uncertain_initial_point",
        "binomial_lower_bounds", "binomial_upper_bounds", "binomial_uncertain_initial_point",
        "continuous_design_initial_point",
        "continuous_interval_inferred_lower_bounds", "continuous_interval_inferred_upper_bounds",
        "continuous_interval_uncertain_initial_point",
        "continuous_state_initial_state",
        "discrete_design_range_initial_point",
        "discrete_interval_inferred_lower_bounds", "discrete_interval_inferred_upper_bounds",
        "discrete_interval_uncertain_initial_point",
        "discrete_state_range_initial_state",
        "exponential_lower_bounds", "exponential_upper_bounds", "exponential_uncertain_initial_point",
        "frechet_lower_bounds", "frechet_upper_bounds", "frechet_uncertain_initial_point",
        "gamma_lower_bounds", "gamma_upper_bounds", "gamma_uncertain_initial_point",
        "geometric_lower_bounds", "geometric_upper_bounds", "geometric_uncertain_initial_point",
        "gumbel_lower_bounds", "gumbel_upper_bounds", "gumbel_uncertain_initial_point",
        "histogram_bin_lower_bounds", "histogram_bin_upper_bounds", "histogram_bin_uncertain_initial_point",
        "histogram_point_int_uncertain_initial_point",
        "histogram_point_real_uncertain_initial_point",
        "histogram_point_str_uncertain_initial_point",
        "hypergeometric_lower_bounds", "hypergeometric_upper_bounds", "hypergeometric_uncertain_initial_point",
        "lognormal_uncertain_inferred_upper_bounds", "lognormal_uncertain_initial_point",
        "lognormal_uncertain_lower_bounds", "lognormal_uncertain_upper_bounds",
        "loguniform_uncertain_initial_point",
        "negative_binomial_lower_bounds", "negative_binomial_upper_bounds", "negative_binomial_uncertain_initial_point",
        "normal_uncertain_inferred_lower_bounds", "normal_uncertain_inferred_upper_bounds",
        "normal_uncertain_initial_point", "normal_uncertain_lower_bounds", "normal_uncertain_upper_bounds",
        "poisson_lower_bounds", "poisson_upper_bounds", "poisson_uncertain_initial_point",
        "triangular_uncertain_initial_point",
        "uniform_uncertain_initial_point",
        "weibull_lower_bounds", "weibull_upper_bounds", "weibull_uncertain_initial_point",
    ]

    def setUp(self):
        from dakota.spec.validation._cpp_ext import cpp as _get_cpp
        self._cpp = _get_cpp()

    def test_direct_bindings_exist(self):
        """Every validator/helper function name accessed as _get_cpp().name exists."""
        missing = [n for n in self.DIRECT_BINDINGS if not hasattr(self._cpp, n)]
        self.assertEqual(
            missing, [],
            f"Missing direct bindings in dakota_validation_cpp: {missing}"
        )

    def test_computed_field_registry_knows_all_functions(self):
        """Every function name passed to cpp_computed_field() is known to ComputedFieldRegistry.

        We probe by calling compute() on a minimal instance dict; "Unknown computed field
        function" means the function isn't registered, any other exception is ignored.
        """
        import dakota.spec.validation.dakota_validation_cpp as _m
        unknown = []
        for name in self.COMPUTED_FIELD_NAMES:
            try:
                _m.compute({}, name)
            except RuntimeError as e:
                if "Unknown computed field function" in str(e):
                    unknown.append(name)
            except Exception:
                pass  # validation error or similar — function IS registered
        self.assertEqual(
            unknown, [],
            f"Functions not in ComputedFieldRegistry: {unknown}"
        )

    def test_json_schema_validators_are_registered(self):
        """Every validationRuleName in src/dakota.json is registered in ValidatorRegistry."""
        import json as json_mod
        source_root = os.path.normpath(
            os.path.join(os.path.dirname(__file__), "..", "..", "..", "..", "src")
        )
        schema_path = os.path.join(source_root, "dakota.json")
        if not os.path.exists(schema_path):
            self.skipTest(f"dakota.json not found at {schema_path}")

        with open(schema_path) as f:
            schema = json_mod.load(f)

        # Collect all validationRuleNames from x-model-validations in the schema
        rule_names = set()
        def collect_rules(obj):
            if isinstance(obj, dict):
                for rule in obj.get("x-model-validations", []):
                    if "validationRuleName" in rule:
                        rule_names.add(rule["validationRuleName"])
                for v in obj.values():
                    collect_rules(v)
            elif isinstance(obj, list):
                for item in obj:
                    collect_rules(item)

        collect_rules(schema)

        import dakota.spec.validation.dakota_validation_cpp as _m
        registry = _m.ValidatorRegistry.instance()
        missing = [n for n in sorted(rule_names) if not registry.has_validator(n)]
        self.assertEqual(
            missing, [],
            f"Validators in dakota.json with no C++ registry entry: {missing}"
        )


# ============================================================================
# 3b: Smoke tests - construct every variable type with realistic data
# ============================================================================

class TestVariableTypeSmokeTest(unittest.TestCase):
    """Construct one valid VariablesConfig instance for every variable sub-kind
    in the checked-in fixture (test/data/variables_fixture.json) and verify
    that model_dump(mode='json') raises no exceptions.

    The fixture is generated by test/data/make_variables_fixture.py and covers
    all 35 variable sub-kinds (23 simple + 4 container types x 3 each).
    """

    _FIXTURE_FILE = os.path.normpath(
        os.path.join(os.path.dirname(__file__), "data", "variables_fixture.json")
    )

    _CONTAINER_TYPES = frozenset({
        "discrete_design_set",
        "discrete_state_set",
        "discrete_uncertain_set",
        "histogram_point_uncertain",
    })

    _NON_KIND_FIELDS = frozenset({
        "id_variables", "active", "domain", "uncertain_correlation_matrix",
        "linear_inequality_constraint_matrix", "linear_inequality_lower_bounds",
        "linear_inequality_upper_bounds", "linear_inequality_scale_types",
        "linear_inequality_scales",
        "linear_equality_constraint_matrix", "linear_equality_targets",
        "linear_equality_scale_types", "linear_equality_scales",
    })

    @classmethod
    def _load_fixture(cls):
        """Return list of (doc_idx, v_block_idx, v_block) triples."""
        import json as json_mod
        if not os.path.isfile(cls._FIXTURE_FILE):
            return []
        with open(cls._FIXTURE_FILE) as f:
            docs = json_mod.load(f)
        blocks = []
        for di, doc in enumerate(docs):
            for bi, vblock in enumerate(doc.get("variables", [])):
                blocks.append((di, bi, vblock))
        return blocks

    @classmethod
    def _expected_kinds(cls):
        """Compute the full expected set of variable sub-kind keys from VariablesConfig."""
        from dakota.spec.variables import VariablesConfig
        expected = set()
        for field in VariablesConfig.model_fields:
            if field in cls._NON_KIND_FIELDS:
                continue
            if field in cls._CONTAINER_TYPES:
                for sub in ("integer", "real", "string"):
                    expected.add(f"{field}.{sub}")
            else:
                expected.add(field)
        return expected

    @classmethod
    def _kinds_in_blocks(cls, blocks):
        """Return the set of sub-kind keys present across all v_blocks."""
        seen = set()
        for _di, _bi, vblock in blocks:
            for k, v in vblock.items():
                if k in cls._NON_KIND_FIELDS:
                    continue
                if k in cls._CONTAINER_TYPES and isinstance(v, dict):
                    for sk in v:
                        seen.add(f"{k}.{sk}")
                else:
                    seen.add(k)
        return seen

    def test_all_variable_blocks_construct_and_dump(self):
        """Every variable block from the fixture constructs and dumps without error."""
        from dakota.spec.variables import VariablesConfig
        blocks = self._load_fixture()
        if not blocks:
            self.skipTest(f"Fixture not found: {self._FIXTURE_FILE}")

        errors = []
        for di, bi, block in blocks:
            try:
                vc = VariablesConfig.model_validate(block)
                vc.model_dump(mode="json")
            except Exception as e:
                errors.append(
                    f"doc[{di}].variables[{bi}]: {type(e).__name__}: {str(e)[:120]}"
                )

        self.assertEqual(
            errors, [],
            f"{len(errors)} blocks failed:\n" + "\n".join(errors[:10])
        )

    def test_variable_kinds_coverage(self):
        """Fixture covers exactly the full set of variable sub-kinds from VariablesConfig."""
        blocks = self._load_fixture()
        if not blocks:
            self.skipTest(f"Fixture not found: {self._FIXTURE_FILE}")

        seen_kinds = self._kinds_in_blocks(blocks)
        expected_kinds = self._expected_kinds()
        self.assertEqual(
            seen_kinds, expected_kinds,
            f"Coverage mismatch.\n"
            f"  Missing: {sorted(expected_kinds - seen_kinds)}\n"
            f"  Extra:   {sorted(seen_kinds - expected_kinds)}"
        )


# ============================================================================
# 3c: Python-vs-C++ parity test
# ============================================================================

class TestPythonCppParity(unittest.TestCase):
    """Compare Python model_dump(mode='json') computed fields against the
    C++ dakota_parser output for every document in the fixture.

    Computed fields are identified from x-computed-fields annotations in
    src/dakota.json (not by 'computed_' name prefix — some computed fields
    such as lower_bounds, upper_bounds, inferred_* do not carry that prefix).

    Floats are compared exactly; the only allowed divergence is inf/-inf
    represented as a string ('Infinity', '-Infinity') on one side and as a
    Python float on the other.

    Requires DAKOTA_PARSER_EXE to point to the dakota_parser binary; skips
    when the env var is absent or the binary does not exist.
    """

    _FIXTURE_FILE = os.path.normpath(
        os.path.join(os.path.dirname(__file__), "data", "variables_fixture.json")
    )

    # Path to the JSON schema that carries x-computed-fields annotations.
    # Relative from this test file: up 4 dirs to the source root, then src/.
    _SCHEMA_FILE = os.path.normpath(
        os.path.join(
            os.path.dirname(__file__), "..", "..", "..", "..", "src", "dakota.json"
        )
    )

    # Map (json_field_name, sub_kind_or_None) -> schema $defs entry name.
    _KIND_TO_DEF = {
        ("continuous_design", None): "ContinuousDesign",
        ("discrete_design_range", None): "DiscreteDesignRange",
        ("discrete_design_set", "integer"): "DiscreteDesignSetInteger",
        ("discrete_design_set", "real"): "DiscreteDesignSetReal",
        ("discrete_design_set", "string"): "DiscreteDesignSetString",
        ("normal_uncertain", None): "NormalUncertain",
        ("lognormal_uncertain", None): "LognormalUncertain",
        ("uniform_uncertain", None): "UniformUncertain",
        ("loguniform_uncertain", None): "LoguniformUncertain",
        ("triangular_uncertain", None): "TriangularUncertain",
        ("exponential_uncertain", None): "ExponentialUncertain",
        ("beta_uncertain", None): "BetaUncertain",
        ("gamma_uncertain", None): "GammaUncertain",
        ("gumbel_uncertain", None): "GumbelUncertain",
        ("frechet_uncertain", None): "FrechetUncertain",
        ("weibull_uncertain", None): "WeibullUncertain",
        ("histogram_bin_uncertain", None): "HistogramBinUncertain",
        ("poisson_uncertain", None): "PoissonUncertain",
        ("binomial_uncertain", None): "BinomialUncertain",
        ("negative_binomial_uncertain", None): "NegativeBinomialUncertain",
        ("geometric_uncertain", None): "GeometricUncertain",
        ("hypergeometric_uncertain", None): "HypergeometricUncertain",
        ("histogram_point_uncertain", "integer"): "HistogramPointUncertainInteger",
        ("histogram_point_uncertain", "real"): "HistogramPointUncertainReal",
        ("histogram_point_uncertain", "string"): "HistogramPointUncertainString",
        ("continuous_interval_uncertain", None): "ContinuousIntervalUncertain",
        ("discrete_interval_uncertain", None): "DiscreteIntervalUncertain",
        ("discrete_uncertain_set", "integer"): "DiscreteUncertainSetInteger",
        ("discrete_uncertain_set", "real"): "DiscreteUncertainSetReal",
        ("discrete_uncertain_set", "string"): "DiscreteUncertainSetString",
        ("continuous_state", None): "ContinuousState",
        ("discrete_state_range", None): "DiscreteStateRange",
        ("discrete_state_set", "integer"): "DiscreteStateSetInteger",
        ("discrete_state_set", "real"): "DiscreteStateSetReal",
        ("discrete_state_set", "string"): "DiscreteStateSetString",
    }

    _CONTAINER_TYPES = frozenset({
        "discrete_design_set",
        "discrete_state_set",
        "discrete_uncertain_set",
        "histogram_point_uncertain",
    })

    @classmethod
    def _get_parser_exe(cls):
        return os.environ.get("DAKOTA_PARSER_EXE", "")

    @classmethod
    def _load_fixture(cls):
        """Return the list of complete documents from the fixture."""
        import json as json_mod
        if not os.path.isfile(cls._FIXTURE_FILE):
            return []
        with open(cls._FIXTURE_FILE) as f:
            return json_mod.load(f)

    @classmethod
    def _build_schema_index(cls):
        """Return {def_name: [computed_field_names]} from dakota.json x-computed-fields."""
        import json as json_mod
        if not os.path.isfile(cls._SCHEMA_FILE):
            return {}
        with open(cls._SCHEMA_FILE) as f:
            schema = json_mod.load(f)
        result = {}
        for name, defn in schema.get("$defs", {}).items():
            xcf = defn.get("x-computed-fields")
            if xcf:
                result[name] = list(xcf.keys())
        return result

    @staticmethod
    def _normalize_inf(v):
        """Normalize inf/-inf string representations to Python float."""
        if isinstance(v, str):
            vl = v.lower()
            if vl in ("inf", "infinity"):
                return float("inf")
            if vl in ("-inf", "-infinity"):
                return float("-inf")
        return v

    @classmethod
    def _values_equal(cls, a, b):
        """Return True if a == b, treating inf string/float representations as equal."""
        a2 = cls._normalize_inf(a)
        b2 = cls._normalize_inf(b)
        return a2 == b2

    @classmethod
    def _compare_sub_block(cls, kind_key, cpp_sub, py_sub, computed_names):
        """Return a list of difference strings for one (field, sub_kind) block."""
        import math
        diffs = []
        for cname in computed_names:
            cpp_val = cpp_sub.get(cname)
            py_val = py_sub.get(cname)
            if cpp_val is None and py_val is None:
                continue
            if isinstance(cpp_val, list) and isinstance(py_val, list):
                if len(cpp_val) != len(py_val):
                    diffs.append(
                        f"  {kind_key}.{cname}: len cpp={len(cpp_val)} py={len(py_val)}"
                    )
                    continue
                for i, (cv, pv) in enumerate(zip(cpp_val, py_val)):
                    if not cls._values_equal(cv, pv):
                        diffs.append(
                            f"  {kind_key}.{cname}[{i}]: cpp={cv!r} py={pv!r}"
                        )
            else:
                if not cls._values_equal(cpp_val, py_val):
                    diffs.append(
                        f"  {kind_key}.{cname}: cpp={cpp_val!r} py={py_val!r}"
                    )
        return diffs

    def test_parity_with_cpp_parser(self):
        """Python computed fields exactly match C++ parser output on the fixture."""
        import json as json_mod
        import tempfile

        parser_exe = self._get_parser_exe()
        if not parser_exe or not os.path.isfile(parser_exe):
            self.skipTest(
                "DAKOTA_PARSER_EXE not set or not found; "
                "set it to the dakota_parser binary path to run parity tests"
            )

        docs = self._load_fixture()
        if not docs:
            self.skipTest(f"Fixture not found: {self._FIXTURE_FILE}")

        schema_index = self._build_schema_index()
        from dakota.spec.variables import VariablesConfig

        all_diffs = []
        errors = []

        for di, doc in enumerate(docs):
            # Write the no-computed document to a temp file and run parser on it
            with tempfile.NamedTemporaryFile(
                mode="w", suffix=".json", delete=False
            ) as tmp:
                tmp_path = tmp.name
                json_mod.dump(doc, tmp)
            try:
                result = subprocess.run(
                    [parser_exe, tmp_path], capture_output=True, text=True
                )
            finally:
                os.unlink(tmp_path)

            if result.returncode != 0:
                errors.append(
                    f"doc[{di}]: dakota_parser failed: {result.stderr[:200]}"
                )
                continue

            try:
                cpp_doc = json_mod.loads(result.stdout)
            except json_mod.JSONDecodeError as e:
                errors.append(f"doc[{di}]: JSON parse error: {e}")
                continue

            for bi, (no_computed_vblock, cpp_vblock) in enumerate(
                zip(doc.get("variables", []), cpp_doc.get("variables", []))
            ):
                block_key = f"doc[{di}].variables[{bi}]"
                # Build Python model from the no-computed block
                try:
                    vc = VariablesConfig.model_validate(no_computed_vblock)
                    py_vblock = vc.model_dump(mode="json")
                except Exception as e:
                    errors.append(f"{block_key} Python error: {e}")
                    continue

                # Compare computed fields for each variable kind
                for field_name, field_data in no_computed_vblock.items():
                    if (
                        field_name in (
                            "id_variables", "active", "domain",
                            "uncertain_correlation_matrix",
                        )
                        or field_name.startswith("linear_")
                    ):
                        continue

                    if field_name in self._CONTAINER_TYPES and isinstance(
                        field_data, dict
                    ):
                        for sub_name in field_data:
                            def_name = self._KIND_TO_DEF.get((field_name, sub_name))
                            if not def_name:
                                continue
                            computed_names = schema_index.get(def_name, [])
                            cpp_sub = cpp_vblock.get(field_name, {}).get(sub_name, {})
                            py_sub = py_vblock.get(field_name, {}).get(sub_name, {})
                            kind_key = f"{block_key}.{field_name}.{sub_name}"
                            diffs = self._compare_sub_block(
                                kind_key, cpp_sub, py_sub, computed_names
                            )
                            all_diffs.extend(diffs)
                    else:
                        def_name = self._KIND_TO_DEF.get((field_name, None))
                        if not def_name:
                            continue
                        computed_names = schema_index.get(def_name, [])
                        cpp_sub = cpp_vblock.get(field_name, {})
                        py_sub = py_vblock.get(field_name, {})
                        kind_key = f"{block_key}.{field_name}"
                        diffs = self._compare_sub_block(
                            kind_key, cpp_sub, py_sub, computed_names
                        )
                        all_diffs.extend(diffs)

        all_issues = errors + all_diffs
        self.assertEqual(
            all_issues, [],
            f"{len(all_issues)} parity issues found:\n" + "\n".join(all_issues[:20])
        )


# ============================================================================
# Guard test: _computed_ prefix invariants
# ============================================================================

class TestComputedFieldNamingInvariants(unittest.TestCase):
    """Guard that every x-computed-fields key in src/dakota.json starts with
    ``_computed_``, no schema property name or x-aliases entry starts with
    ``_``, and no computed-field name equals a property name in the same
    definition.
    """

    _SOURCE_ROOT = os.path.normpath(
        os.path.join(os.path.dirname(__file__), "..", "..", "..", "..", "src")
    )

    @classmethod
    def _load_schema(cls):
        import json as json_mod
        schema_path = os.path.join(cls._SOURCE_ROOT, "dakota.json")
        if not os.path.exists(schema_path):
            raise unittest.SkipTest(f"dakota.json not found at {schema_path}")
        with open(schema_path) as f:
            return json_mod.load(f)

    def test_all_computed_fields_have_computed_prefix(self):
        """Every x-computed-fields key starts with '_computed_'."""
        schema = self._load_schema()
        bad = []
        for defname, defval in schema.get("$defs", {}).items():
            for fname in defval.get("x-computed-fields", {}):
                if not fname.startswith("_computed_"):
                    bad.append(f"{defname}.{fname}")
        self.assertEqual(
            bad, [],
            "Computed fields without '_computed_' prefix:\n  " + "\n  ".join(bad)
        )

    def test_no_property_starts_with_underscore(self):
        """No schema property name starts with '_' (private computed fields
        must only appear in x-computed-fields, not in properties)."""
        schema = self._load_schema()
        bad = []
        for defname, defval in schema.get("$defs", {}).items():
            for pname in defval.get("properties", {}):
                if pname.startswith("_"):
                    bad.append(f"{defname}.{pname}")
        self.assertEqual(
            bad, [],
            "Properties with leading underscore (should be computed fields):\n  "
            + "\n  ".join(bad)
        )

    def test_no_alias_starts_with_underscore(self):
        """No x-aliases entry starts with '_'."""
        schema = self._load_schema()
        bad = []
        for defname, defval in schema.get("$defs", {}).items():
            for pname, pval in defval.get("properties", {}).items():
                for alias in pval.get("x-aliases", []):
                    if alias.startswith("_"):
                        bad.append(f"{defname}.{pname}: alias '{alias}'")
        self.assertEqual(
            bad, [],
            "x-aliases entries with leading underscore:\n  " + "\n  ".join(bad)
        )

    def test_no_computed_field_name_equals_property_name(self):
        """No computed-field name equals a property name in the same definition."""
        schema = self._load_schema()
        bad = []
        for defname, defval in schema.get("$defs", {}).items():
            props = set(defval.get("properties", {}).keys())
            for fname in defval.get("x-computed-fields", {}):
                if fname in props:
                    bad.append(f"{defname}: computed '{fname}' also in properties")
        self.assertEqual(
            bad, [],
            "Computed fields that clash with property names:\n  " + "\n  ".join(bad)
        )


# ============================================================================
# compare_len1 check-only + elements_per_variable broadcast tests
# ============================================================================

class TestCompareLengthOneBroadcast(unittest.TestCase):
    """Tests that compare_len1 no longer expands; consumers broadcast instead."""

    def test_scales_len1_accepted_not_expanded(self):
        """ContinuousDesign: scale of length 1 stays length 1 after validation."""
        from dakota.spec.variables import ContinuousDesign
        cd = ContinuousDesign(count=3, scale_types=["value"], scales=[2.0])
        assert cd.scale_types == ["value"]
        assert cd.scales == [2.0]

    def test_count_mutation_succeeds_after_len1(self):
        """Changing count after length-1 construction must not raise."""
        from dakota.spec.variables import ContinuousDesign
        cd = ContinuousDesign(count=3, scale_types=["value"], scales=[2.0])
        cd.count = 4
        assert cd.count == 4
        assert cd.scale_types == ["value"]
        assert cd.scales == [2.0]

    def test_wrong_length_still_rejected(self):
        """A list of length != 1 and != count is still an error."""
        from dakota.spec.variables import ContinuousDesign
        with self.assertRaises(Exception):
            ContinuousDesign(count=3, scales=[1.0, 2.0])

    def test_elements_per_variable_len1_gives_same_bounds(self):
        """DiscreteDesignSetInteger: epv=[k] gives same computed bounds as [k, k, ...]."""
        from dakota.spec.variables import DiscreteDesignSetInteger
        # Explicit per-variable (baseline)
        d_full = DiscreteDesignSetInteger(
            count=2,
            elements=[1, 2, 3, 4],
            elements_per_variable=[2, 2],
        )
        # Length-1 broadcast form
        d_len1 = DiscreteDesignSetInteger(
            count=2,
            elements=[1, 2, 3, 4],
            elements_per_variable=[2],
        )
        assert d_full._computed_lower_bounds == d_len1._computed_lower_bounds
        assert d_full._computed_upper_bounds == d_len1._computed_upper_bounds
        assert d_full._computed_initial_point == d_len1._computed_initial_point


# ============================================================================
# TestSetProbabilitiesIdempotent tests
# ============================================================================

class TestSetProbabilitiesIdempotent(unittest.TestCase):
    """set_probabilities normalization must be idempotent.

    - Absent set_probabilities: no uniform values are injected.
    - Present and already summing to 1.0 (or within 8*eps*n): unchanged.
    - Present and NOT summing to 1.0 (outside tolerance): renormalized.
    """

    def _make_dusi(self, elements, set_probabilities=None):
        from dakota.spec.variables import DiscreteUncertainSetInteger
        return DiscreteUncertainSetInteger(
            count=1,
            elements=elements,
            set_probabilities=set_probabilities,
        )

    def test_absent_set_probabilities_not_filled(self):
        """When set_probabilities is absent the validator must NOT inject uniforms."""
        d = self._make_dusi(elements=[1, 2, 3])
        assert d.set_probabilities is None, (
            f"expected None, got {d.set_probabilities}"
        )

    def test_already_normalized_unchanged(self):
        """Probabilities that already sum to 1.0 must not be altered."""
        probs = [1.0 / 3, 1.0 / 3, 1.0 / 3]
        d = self._make_dusi(elements=[1, 2, 3], set_probabilities=probs)
        assert d.set_probabilities is not None
        assert abs(sum(d.set_probabilities) - 1.0) < 1e-12

    def test_probabilities_renormalized_when_off(self):
        """Probabilities that do NOT sum to 1.0 must be renormalized to sum to 1.0."""
        probs = [0.5, 0.5, 0.5]
        d = self._make_dusi(elements=[1, 2, 3], set_probabilities=probs)
        assert d.set_probabilities is not None
        assert abs(sum(d.set_probabilities) - 1.0) < 1e-12

    def test_second_construction_idempotent(self):
        """Constructing from already-normalized probs is a no-op (idempotent)."""
        probs = [1.0 / 3, 1.0 / 3, 1.0 / 3]
        d1 = self._make_dusi(elements=[1, 2, 3], set_probabilities=probs)
        p1 = list(d1.set_probabilities)
        d2 = self._make_dusi(elements=[1, 2, 3], set_probabilities=p1)
        assert d2.set_probabilities == p1, (
            f"second construction changed probabilities: {p1} → {d2.set_probabilities}"
        )


class TestAsWrittenDump(unittest.TestCase):
    """DakotaBaseModel.as_written_dump() returns only user-written fields.

    Covers:
      - Grammar defaults (None fields, Pydantic defaults) omitted via exclude_unset
      - Computed fields omitted via exclude_computed_fields
      - Pointer sentinels (API mode) stripped by _strip_sentinels
      - Pattern 3 union default (None) omitted via exclude_none
      - User-written values present even if equal to a grammar default
    """

    def _make_normal(self, **kwargs):
        from dakota.spec.variables import NormalUncertain
        return NormalUncertain(**kwargs)

    def test_absent_optional_fields_not_in_dump(self):
        """Fields not provided by the user must not appear in as_written_dump."""
        m = self._make_normal(count=1, means=[0.0], std_deviations=[1.0])
        d = m.as_written_dump()
        # lower_bounds, upper_bounds, initial_point etc. were not provided
        assert "lower_bounds" not in d, f"lower_bounds should be absent: {d}"
        assert "upper_bounds" not in d, f"upper_bounds should be absent: {d}"
        assert "initial_point" not in d, f"initial_point should be absent: {d}"
        assert "descriptors" not in d, f"descriptors should be absent: {d}"

    def test_computed_fields_not_in_dump(self):
        """Computed _computed_* fields must be absent from as_written_dump."""
        m = self._make_normal(count=1, means=[0.0], std_deviations=[1.0])
        d = m.as_written_dump()
        computed_keys = [k for k in d if k.startswith("_computed_")]
        assert not computed_keys, f"Computed keys present in as_written_dump: {computed_keys}"

    def test_user_values_present(self):
        """Explicitly provided fields must appear in as_written_dump."""
        m = self._make_normal(
            count=2,
            means=[1.0, 2.0],
            std_deviations=[0.5, 0.5],
            descriptors=["x1", "x2"],
        )
        d = m.as_written_dump()
        assert "count" in d, "count must be in as_written_dump"
        assert "means" in d, "means must be in as_written_dump"
        assert "std_deviations" in d, "std_deviations must be in as_written_dump"
        assert "descriptors" in d, "descriptors must be in as_written_dump"
        assert d["count"] == 2
        assert d["means"] == [1.0, 2.0]

    def test_sentinel_fields_stripped(self):
        """Pointer sentinels injected by API mode must not appear in as_written_dump."""
        # DakotaStudy in API mode will auto-inject sentinels for missing pointer fields.
        # We test with a model that has pointer fields; use ContinuousDesign which
        # doesn't have pointer fields, then test at DakotaBaseModel level directly.
        from dakota.spec.base import POINTER_SENTINEL, _strip_sentinels
        # Simulate a dump that contains sentinels
        data = {
            "field_a": "user_value",
            "field_b": POINTER_SENTINEL,
            "field_c": [POINTER_SENTINEL],
            "nested": {
                "x": POINTER_SENTINEL,
                "y": "real_value",
            },
        }
        cleaned = _strip_sentinels(data)
        assert "field_a" in cleaned
        assert "field_b" not in cleaned, f"field_b (sentinel) should be stripped"
        assert "field_c" not in cleaned, f"field_c ([sentinel]) should be stripped"
        assert "x" not in cleaned["nested"], f"nested sentinel should be stripped"
        assert cleaned["nested"]["y"] == "real_value"

    def test_pattern3_none_not_in_dump(self):
        """Pattern 3: a union field set to None by _validate_union_fields must not appear."""
        # ContinuousDesign doesn't have Pattern 3 unions; use a simple round-trip
        # to verify the exclude_none behavior: construct with no optional fields,
        # dump should contain only the provided fields.
        from dakota.spec.variables import ContinuousDesign
        m = ContinuousDesign(count=1)
        d = m.as_written_dump()
        # No None values should appear
        assert all(v is not None for v in d.values()), \
            f"None values in as_written_dump: {d}"

    def test_round_trip_idempotent(self):
        """model_validate(as_written_dump()) produces an identical model."""
        from dakota.spec.variables import NormalUncertain
        m1 = NormalUncertain(
            count=2,
            means=[1.0, 2.0],
            std_deviations=[0.5, 0.5],
            descriptors=["x", "y"],
        )
        d1 = m1.as_written_dump()
        # Validate from the dump
        m2 = NormalUncertain.model_validate(d1)
        d2 = m2.as_written_dump()
        assert d1 == d2, f"as_written_dump is not idempotent:\npass1={d1}\npass2={d2}"


# ============================================================================
# Guard test: trust_region_validate's built-in defaults match the schema
# ============================================================================

class TestTrustRegionDefaultParity(unittest.TestCase):
    """trust_region_validate uses built-in values for omitted thresholds, because
    --no-defaults/--as-written skip grammar-default expansion.  Those values
    duplicate the schema defaults.  This test derives boundary cases from the
    schema defaults and requires normal and --as-written validation to agree on
    them, so a default changed in the spec but not in C++ fails here."""

    _SOURCE_ROOT = os.path.normpath(
        os.path.join(os.path.dirname(__file__), "..", "..", "..", "..", "src"))
    _TEMPLATES = ["dakota_nowpac.in", "dakota_pcbdo_cantilever_trsb.in"]
    _TR_FIELDS = ("initial_size", "minimum_size", "contract_threshold",
                  "expand_threshold", "contraction_factor", "expansion_factor")

    @classmethod
    def setUpClass(cls):
        cls.parser = os.environ.get("DAKOTA_PARSER_EXE", "")
        if not cls.parser or not os.path.exists(cls.parser):
            raise unittest.SkipTest("DAKOTA_PARSER_EXE not set")
        with open(os.path.join(cls._SOURCE_ROOT, "dakota.json")) as f:
            defs = json.load(f)["$defs"]
        tr = [v for v in defs.values()
              if any(r.get("validationRuleName") == "trust_region_validate"
                     for r in v.get("x-model-validations") or [])]
        assert tr, "no definition uses trust_region_validate"
        cls.defaults = [{f: v["properties"][f].get("default")
                         for f in cls._TR_FIELDS if f in v["properties"]} for v in tr]

    def _block(self, template, body):
        with open(os.path.join(self._SOURCE_ROOT, "..", "test", template)) as f:
            src = f.read()
        fields = "|".join(self._TR_FIELDS)
        return re.sub(
            r"(?m)^(\s*trust_region\b[^\n]*\n)((?:[ \t]+(?:" + fields + r")[^\n]*\n)+)",
            lambda m: m.group(1) + "".join(f"    {line}\n" for line in body),
            src, count=1)

    def _exit_codes(self, text):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "tr.in")
            with open(path, "w") as f:
                f.write(text)
            return [subprocess.run([self.parser, "--json", *mode, path], cwd=d,
                                   capture_output=True).returncode
                    for mode in ([], ["--as-written"])]

    def test_defaults_identical_across_trust_region_definitions(self):
        for d in self.defaults[1:]:
            self.assertEqual(d, self.defaults[0])

    def test_modes_agree_at_schema_default_boundaries(self):
        d = self.defaults[0]
        cases = [  # (lines in the trust_region block, expected to be valid)
            ([], True),
            ([f"expand_threshold = {d['contract_threshold']}"], True),
            ([f"expand_threshold = {d['contract_threshold'] - 0.01}"], False),
            ([f"contract_threshold = {d['expand_threshold']}"], True),
            ([f"contract_threshold = {d['expand_threshold'] + 0.01}"], False),
            ([f"initial_size = {d['minimum_size'] / 2}"], False),
        ]
        for template in self._TEMPLATES:
            for body, valid in cases:
                with self.subTest(template=template, body=body):
                    normal, as_written = self._exit_codes(self._block(template, body))
                    self.assertEqual(normal == 0, valid, f"normal mode exit {normal}")
                    self.assertEqual(as_written == 0, valid, f"--as-written exit {as_written}")


if __name__ == "__main__":
    unittest.main(verbosity=2)
