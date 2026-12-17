"""Computed field support for Dakota variable models.

This module provides helper classes for using C++-backed computed fields in Pydantic
models. The computed field logic is implemented in C++ to ensure consistency between
Python models and the C++ DSL reader.

The C++ extension (dakota_validation_cpp) is loaded lazily on first use. Import and
JSON schema generation work without it; only constructing/validating model instances
requires the extension to be present.

Usage Pattern
-------------
Use the provided helper classes (e.g., PoissonBounds) in your Pydantic model:

    from pydantic import computed_field
    from dakota.spec.validation.computed_fields import PoissonBounds, computed_field_schema

    class PoissonUncertain(DakotaBaseModel):
        count: int
        lambdas: List[float]
        initial_point: List[int] | None = None

        @computed_field(**computed_field_schema("poisson_lower_bounds"))
        @property
        def lower_bounds(self) -> List[int]:
            return PoissonBounds.lower_bounds(self)

        @computed_field(**computed_field_schema("poisson_upper_bounds"))
        @property
        def upper_bounds(self) -> List[int]:
            return PoissonBounds.upper_bounds(self)

The helper classes use the C++ registry via the generic ``compute`` function.

Schema Generation
-----------------
Computed fields are emitted in a separate `x-computed-fields` section of the model
schema (not in `properties`, which represents parsed input). The model generator
handles this by converting Python type annotations to JSON Schema:

    {
      "x-computed-fields": {
        "lower_bounds": {
          "type": "array",
          "items": {"type": "integer"},
          "function": "poisson_lower_bounds",
          "description": "Lower bounds (always 0 for Poisson)"
        }
      }
    }

Available Helper Classes
------------------------
- PoissonBounds: lower_bounds (zeros), upper_bounds (ceil(λ + 3√λ))
- BinomialBounds: lower_bounds (zeros), upper_bounds (num_trials)
- NegativeBinomialBounds: lower_bounds (num_trials), upper_bounds (ceil(mean + 3*stdev))
- GeometricBounds: lower_bounds (zeros), upper_bounds (ceil(mean + 3*stdev))
- HypergeometricBounds: lower_bounds (zeros), upper_bounds (min(num_drawn, selected_pop))
"""

from typing import Any, List
from ._cpp_ext import cpp as _get_cpp


def computed_field_schema(function_name: str) -> dict:
    """Generate json_schema_extra for a computed field.

    Args:
        function_name: Name of the C++ function in the registry

    Returns:
        Dict suitable for passing to @computed_field(**result)
    """
    return {"json_schema_extra": {"x-computed-field": {"function": function_name}}}


def cpp_computed_field(function_name: str, instance: Any) -> Any:
    """Call a C++ computed field function via the registry.

    Args:
        function_name: Name of the function in the registry
        instance: Pydantic model instance

    Returns:
        The computed field value
    """
    instance_dict = instance.model_dump(mode="python", exclude_computed_fields=True)
    return _get_cpp().compute(instance_dict, function_name)


class ExponentialBounds:
    """Computed bounds for exponential_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("exponential_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("exponential_upper_bounds", instance)


class GammaBounds:
    """Computed bounds for gamma_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("gamma_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("gamma_upper_bounds", instance)


class GumbelBounds:
    """Computed bounds for gumbel_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("gumbel_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("gumbel_upper_bounds", instance)


class FrechetBounds:
    """Computed bounds for frechet_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("frechet_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("frechet_upper_bounds", instance)


class WeibullBounds:
    """Computed bounds for weibull_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("weibull_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("weibull_upper_bounds", instance)


class PoissonBounds:
    """Computed bounds for poisson_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("poisson_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("poisson_upper_bounds", instance)


class BinomialBounds:
    """Computed bounds for binomial_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("binomial_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("binomial_upper_bounds", instance)


class NegativeBinomialBounds:
    """Computed bounds for negative_binomial_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("negative_binomial_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("negative_binomial_upper_bounds", instance)


class GeometricBounds:
    """Computed bounds for geometric_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("geometric_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("geometric_upper_bounds", instance)


class HypergeometricBounds:
    """Computed bounds for hypergeometric_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("hypergeometric_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("hypergeometric_upper_bounds", instance)


class HistogramBinBounds:
    """Computed bounds for histogram_bin_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("histogram_bin_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("histogram_bin_upper_bounds", instance)


class HistogramPointIntBounds:
    """Computed bounds for histogram_point_uncertain integer."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("histogram_point_int_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("histogram_point_int_upper_bounds", instance)


class HistogramPointStrBounds:
    """Computed bounds for histogram_point_uncertain string."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[str]:
        return cpp_computed_field("histogram_point_str_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[str]:
        return cpp_computed_field("histogram_point_str_upper_bounds", instance)


class HistogramPointRealBounds:
    """Computed bounds for histogram_point_uncertain real."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("histogram_point_real_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("histogram_point_real_upper_bounds", instance)


class ContinuousIntervalBounds:
    """Computed overall bounds for continuous_interval_uncertain."""

    @staticmethod
    def inferred_lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("continuous_interval_inferred_lower_bounds", instance)

    @staticmethod
    def inferred_upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("continuous_interval_inferred_upper_bounds", instance)


class DiscreteIntervalBounds:
    """Computed overall bounds for discrete_interval_uncertain."""

    @staticmethod
    def inferred_lower_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_interval_inferred_lower_bounds", instance)

    @staticmethod
    def inferred_upper_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_interval_inferred_upper_bounds", instance)


class DiscreteSetIntBounds:
    """Computed bounds for discrete_uncertain_set integer."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_set_int_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_set_int_upper_bounds", instance)


class DiscreteSetStrBounds:
    """Computed bounds for discrete_uncertain_set string."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[str]:
        return cpp_computed_field("discrete_set_str_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[str]:
        return cpp_computed_field("discrete_set_str_upper_bounds", instance)


class DiscreteSetRealBounds:
    """Computed bounds for discrete_uncertain_set real."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("discrete_set_real_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("discrete_set_real_upper_bounds", instance)


class NormalUncertainBoundsComputed:
    """Computed bounds for normal_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("normal_uncertain_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("normal_uncertain_upper_bounds", instance)

    @staticmethod
    def inferred_lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("normal_uncertain_inferred_lower_bounds", instance)

    @staticmethod
    def inferred_upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("normal_uncertain_inferred_upper_bounds", instance)


class ContinuousDesignBounds:
    """Computed bounds for continuous_design: user value or ±inf."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("continuous_design_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("continuous_design_upper_bounds", instance)


class ContinuousStateBounds:
    """Computed bounds for continuous_state: user value or ±inf."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("continuous_state_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("continuous_state_upper_bounds", instance)


class DiscreteDesignRangeBounds:
    """Computed bounds for discrete_design_range: user value or INT_MIN/MAX."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_design_range_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_design_range_upper_bounds", instance)


class DiscreteStateRangeBounds:
    """Computed bounds for discrete_state_range: user value or INT_MIN/MAX."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_state_range_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_state_range_upper_bounds", instance)


class ContinuousDesignInitialPoint:
    """Computed initial_point for continuous_design: midpoint of bounds, or user value clamped."""

    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("continuous_design_initial_point", instance)


class ContinuousStateInitialState:
    """Computed initial_state for continuous_state: midpoint of bounds, or user value clamped."""

    @staticmethod
    def initial_state(instance: Any) -> List[float]:
        return cpp_computed_field("continuous_state_initial_state", instance)


class DiscreteDesignRangeInitialPoint:
    """Computed initial_point for discrete_design_range: midpoint of bounds, or user value clamped."""

    @classmethod
    def initial_point(cls, instance: Any) -> List[int]:
        return cpp_computed_field("discrete_design_range_initial_point", instance)


class DiscreteStateRangeInitialState:
    """Computed initial_state for discrete_state_range: midpoint of bounds, or user value clamped."""

    @classmethod
    def initial_state(cls, instance: Any) -> List[int]:
        return cpp_computed_field("discrete_state_range_initial_state", instance)


class VariableDescriptors:
    """Computed descriptors for all variable types."""

    @staticmethod
    def compute(instance: Any, func_name: str, prefix: str) -> List[str]:
        return cpp_computed_field(func_name, instance)


class LognormalUncertainBoundsComputed:
    """Computed bounds for lognormal_uncertain."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("lognormal_uncertain_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("lognormal_uncertain_upper_bounds", instance)

    @staticmethod
    def inferred_upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("lognormal_uncertain_inferred_upper_bounds", instance)


# --- Continuous aleatory uncertain types ---

class NormalUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("normal_uncertain_initial_point", instance)


class LognormalUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("lognormal_uncertain_initial_point", instance)


class UniformUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("uniform_uncertain_initial_point", instance)


class LoguniformUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("loguniform_uncertain_initial_point", instance)


class TriangularUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("triangular_uncertain_initial_point", instance)


class ExponentialUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("exponential_uncertain_initial_point", instance)


class BetaUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("beta_uncertain_initial_point", instance)


class GammaUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("gamma_uncertain_initial_point", instance)


class GumbelUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("gumbel_uncertain_initial_point", instance)


class FrechetUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("frechet_uncertain_initial_point", instance)


class WeibullUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("weibull_uncertain_initial_point", instance)


# --- Discrete aleatory uncertain types ---

class PoissonUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[int]:
        return cpp_computed_field("poisson_uncertain_initial_point", instance)


class BinomialUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[int]:
        return cpp_computed_field("binomial_uncertain_initial_point", instance)


class NegativeBinomialUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[int]:
        return cpp_computed_field("negative_binomial_uncertain_initial_point", instance)


class GeometricUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[int]:
        return cpp_computed_field("geometric_uncertain_initial_point", instance)


class HypergeometricUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[int]:
        return cpp_computed_field("hypergeometric_uncertain_initial_point", instance)


# --- Histogram uncertain types ---

class HistogramBinUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("histogram_bin_uncertain_initial_point", instance)


class HistogramPointIntUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[int]:
        return cpp_computed_field("histogram_point_int_uncertain_initial_point", instance)


class HistogramPointStrUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[str]:
        return cpp_computed_field("histogram_point_str_uncertain_initial_point", instance)


class HistogramPointRealUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("histogram_point_real_uncertain_initial_point", instance)


# --- Interval uncertain types ---

class ContinuousIntervalUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("continuous_interval_uncertain_initial_point", instance)


class DiscreteIntervalUncertainInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_interval_uncertain_initial_point", instance)


# --- Discrete uncertain set types ---

class DiscreteUncertainSetIntInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_uncertain_set_int_initial_point", instance)


class DiscreteUncertainSetStrInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[str]:
        return cpp_computed_field("discrete_uncertain_set_str_initial_point", instance)


class DiscreteUncertainSetRealInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("discrete_uncertain_set_real_initial_point", instance)


# --- Discrete design set types ---

class DiscreteDesignSetStrInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[str]:
        return cpp_computed_field("discrete_design_set_str_initial_point", instance)


class DiscreteDesignSetIntInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_design_set_int_initial_point", instance)


class DiscreteDesignSetRealInitialPoint:
    @staticmethod
    def initial_point(instance: Any) -> List[float]:
        return cpp_computed_field("discrete_design_set_real_initial_point", instance)


# --- Discrete state set types ---

class DiscreteStateSetIntInitialState:
    @staticmethod
    def initial_state(instance: Any) -> List[int]:
        return cpp_computed_field("discrete_state_set_int_initial_state", instance)


class DiscreteStateSetStrInitialState:
    @staticmethod
    def initial_state(instance: Any) -> List[str]:
        return cpp_computed_field("discrete_state_set_str_initial_state", instance)


class DiscreteStateSetRealInitialState:
    @staticmethod
    def initial_state(instance: Any) -> List[float]:
        return cpp_computed_field("discrete_state_set_real_initial_state", instance)


# --- Response computed fields ---

class ResponsesDescriptors:
    """Computed descriptors for ResponsesConfig."""

    @staticmethod
    def descriptors(instance: Any) -> List[str]:
        return cpp_computed_field("responses_descriptors", instance)


class NlnInequalityBounds:
    """Computed bounds for nonlinear inequality constraints."""

    @staticmethod
    def lower_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("nln_inequality_lower_bounds", instance)

    @staticmethod
    def upper_bounds(instance: Any) -> List[float]:
        return cpp_computed_field("nln_inequality_upper_bounds", instance)


class NlnEqualityTargets:
    """Computed targets for nonlinear equality constraints."""

    @staticmethod
    def targets(instance: Any) -> List[float]:
        return cpp_computed_field("nln_equality_targets", instance)
