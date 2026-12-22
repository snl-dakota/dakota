"""Variable-specific validation rules for Dakota models.

This module provides ValidationRule subclasses for Dakota variable types:
- Continuous/discrete design and state variables
- Continuous aleatory uncertain (normal, uniform, lognormal, etc.)
- Discrete aleatory uncertain (poisson, binomial, etc.)

The actual validation logic is implemented in C++ (dakota_validation_cpp module)
and called via pybind11 bindings.

All validators follow the standard signature matching JSON schema export:
    validator(instance, fields, literals, context) -> mutations
"""

from typing import Any
from .base import ValidationRule

from ._cpp_ext import cpp as _get_cpp
from .rules import _call_cpp_validator


def _apply_mutations(instance: Any, mutations: dict) -> None:
    """Apply field mutations to a Pydantic model instance.

    Supports dotted paths for nested field mutations.
    See rules._apply_mutations for full documentation.
    """
    from typing import get_origin, get_args, Union
    from pydantic import BaseModel

    if not mutations:
        return

    for field_path, value in mutations.items():
        components = field_path.split(".")

        # Navigate to the parent of the target field
        current = instance
        path_so_far = []

        for component in components[:-1]:
            path_so_far.append(component)
            model_fields = current.__class__.model_fields

            if component not in model_fields:
                raise RuntimeError(
                    f"Cannot apply mutation to '{field_path}': "
                    f"field '{component}' not found on {current.__class__.__name__}. "
                    f"Valid fields are: {', '.join(model_fields.keys())}"
                )

            next_obj = getattr(current, component)

            if not isinstance(next_obj, BaseModel):
                if next_obj is None:
                    raise RuntimeError(
                        f"Cannot apply mutation to '{field_path}': "
                        f"intermediate field '{'.'.join(path_so_far)}' is None"
                    )
                raise RuntimeError(
                    f"Cannot apply mutation to '{field_path}': "
                    f"intermediate field '{'.'.join(path_so_far)}' is not a model instance"
                )

            current = next_obj

        # Apply mutation to the leaf field
        leaf_field = components[-1]
        model_fields = current.__class__.model_fields

        if leaf_field not in model_fields:
            raise RuntimeError(
                f"Cannot apply mutation to '{field_path}': "
                f"field '{leaf_field}' not found on {current.__class__.__name__}. "
                f"Valid fields are: {', '.join(model_fields.keys())}"
            )

        # Check that the leaf field is NOT a nested model type
        field_info = model_fields[leaf_field]
        annotation = field_info.annotation
        origin = get_origin(annotation)

        if origin is Union:
            types = [t for t in get_args(annotation) if t is not type(None)]
        else:
            types = [annotation]

        for t in types:
            if isinstance(t, type) and issubclass(t, BaseModel) and t is not BaseModel:
                raise RuntimeError(
                    f"Validator returned mutation for nested model field '{field_path}' "
                    f"(type {t.__name__}). Mutations to nested model fields are not supported."
                )

        object.__setattr__(current, leaf_field, value)


def _variable_model_dump(instance: Any) -> dict:
    """Dump only explicitly provided fields for the C++ variable validators."""
    return instance.model_dump(mode="python", exclude_defaults=True)


# =============================================================================
# Continuous Aleatory Uncertain Validators
# =============================================================================


class CheckLognormalUncertainBoundsOrdering(ValidationRule):
    """Check bounds ordering for lognormal_uncertain using effective bounds.

    Effective lower = user lower_bounds if provided, else 0 (lognormal natural lower).
    Only checks when the user has provided upper_bounds.

    Replaces CheckVariableBoundsOrdering for lognormal_uncertain so that a
    user-supplied negative upper_bounds is rejected even when lower_bounds is absent.
    """

    def __init__(self, context: str = "lognormal_uncertain"):
        super().__init__(
            context=context,
            rule_name="check_lognormal_uncertain_bounds_ordering",
            fields=[],
            literals=[],
            error_message="For {context}, lower_bounds must not exceed upper_bounds.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_lognormal_uncertain_bounds_ordering,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class UncertainCorrelationMatrixSize(ValidationRule):
    """Validate uncertain_correlation_matrix length equals n^2.

    n is the sum of counts for aleatory uncertain variable blocks:
    normal, lognormal, uniform, loguniform, triangular, exponential, beta,
    gamma, gumbel, frechet, weibull, histogram_bin_uncertain, poisson,
    binomial, negative_binomial, geometric, hypergeometric, and
    histogram_point_uncertain.
    """

    _ALEATORY_FIELDS = (
        "normal_uncertain",
        "lognormal_uncertain",
        "uniform_uncertain",
        "loguniform_uncertain",
        "triangular_uncertain",
        "exponential_uncertain",
        "beta_uncertain",
        "gamma_uncertain",
        "gumbel_uncertain",
        "frechet_uncertain",
        "weibull_uncertain",
        "histogram_bin_uncertain",
        "poisson_uncertain",
        "binomial_uncertain",
        "negative_binomial_uncertain",
        "geometric_uncertain",
        "hypergeometric_uncertain",
        "histogram_point_uncertain",
    )

    def __init__(self, context: str = "variables"):
        super().__init__(
            context=context,
            rule_name="uncertain_correlation_matrix_size",
            fields=["uncertain_correlation_matrix"],
            literals=[],
            error_message=(
                "For {context}, uncertain_correlation_matrix must have length n^2, "
                "where n is the total count of aleatory uncertain variables"
            ),
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(mode="python")
        mutations = _get_cpp().uncertain_correlation_matrix_size(
            instance_dict, self.fields, self.literals, self.context
        )
        _apply_mutations(instance, mutations)


def _mid_or_next_lower_index(n: int) -> int:
    """Return the middle index (or next lower for even n).

    Matches C++ mid_or_next_lower_index: midpoint(0, n-1) = (n-1)//2
    """
    return (n - 1) // 2


# =============================================================================
# Epistemic Uncertain - Interval Types
# =============================================================================


class CheckSetElementsOrdering(ValidationRule):
    """Validate that elements are strictly increasing within each variable's subset.

    Partitions the flat elements array by variable using elements_per_variable
    (or even split if absent), then checks strict ordering within each partition.
    Works for int, real, and string element types.

    Fields: [elements_per_variable, elements, count]
    Literals: []
    """

    def __init__(
        self,
        context: str,
        elements_per_variable_field: str = "elements_per_variable",
        elements_field: str = "elements",
        count_field: str = "count",
    ):
        self._epv_field = elements_per_variable_field
        self._elements_field = elements_field
        self._count_field = count_field
        super().__init__(
            context=context,
            rule_name="check_set_elements_ordering",
            fields=[elements_per_variable_field, elements_field, count_field],
            literals=[],
            error_message="For {context}, set elements must be strictly increasing per variable.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        cpp_fn = getattr(_get_cpp(), "check_set_elements_ordering")
        cpp_fn(instance_dict, self.fields, self.literals, self.context)
class DefaultSetProbabilities(ValidationRule):
    """Default or normalize set_probabilities for discrete uncertain set variables.

    If set_probabilities is null, generates uniform probabilities (1/k per element).
    If provided, normalizes each variable's subset to sum to 1.0.

    Fields: [set_probabilities, elements_per_variable, elements, count]
    Literals: []
    """

    def __init__(
        self,
        context: str,
        set_probabilities_field: str = "set_probabilities",
        elements_per_variable_field: str = "elements_per_variable",
        elements_field: str = "elements",
        count_field: str = "count",
    ):
        self._prob_field = set_probabilities_field
        self._epv_field = elements_per_variable_field
        self._elements_field = elements_field
        self._count_field = count_field
        super().__init__(
            context=context,
            rule_name="default_set_probabilities",
            fields=[
                set_probabilities_field,
                elements_per_variable_field,
                elements_field,
                count_field,
            ],
            literals=[],
            error_message="For {context}, failed to set/normalize set_probabilities.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        cpp_fn = getattr(_get_cpp(), "default_set_probabilities")
        mutations = cpp_fn(instance_dict, self.fields, self.literals, self.context)
        _apply_mutations(instance, mutations)


class CheckInitialPointInBounds(ValidationRule):
    """Reject a user-provided initial_point or initial_state element that lies
    outside effective bounds.

    Effective bounds are obtained from the ComputedFieldRegistry by calling the
    named functions directly (§3.2: computed functions never read computed values
    from the instance; the validator calls the same bounds functions).

    Parameters
    ----------
    context : str
        Variable kind name used in error messages (e.g. "continuous_design").
    ip_field : str
        Name of the initial point/state field ("initial_point" or "initial_state").
    lb_fn : str
        ComputedFieldRegistry function name for the lower bounds vector.
        Pass "" or None to skip the lower-bound check.
    lb_args : dict or None
        Args for ``lb_fn`` (required when the bounds function is an args function,
        e.g. ``constant_real_bound``).  None for no-args functions.
    ub_fn : str
        ComputedFieldRegistry function name for the upper bounds vector.
        Pass "" or None to skip the upper-bound check.
    ub_args : dict or None
        Args for ``ub_fn``.

    Design note — one generic rule, not per-type rules
    ---------------------------------------------------
    All 16 covered kinds reduce to the same pattern: get effective lb and ub
    vectors from the registry, compare element-wise.  A single parameterised rule
    avoids repeating the check logic for every distribution and simplifies future
    additions.  Per-type rules would only be needed if the error message or
    comparison logic differed per type, which it does not.
    """

    def __init__(
        self,
        context: str,
        ip_field: str,
        lb_fn: str = "",
        lb_args: Any = None,
        ub_fn: str = "",
        ub_args: Any = None,
    ):
        super().__init__(
            context=context,
            rule_name="check_initial_point_in_bounds",
            fields=[ip_field],
            literals=[lb_fn, lb_args, ub_fn, ub_args],
            error_message=(
                "For {context}, {F0} element lies outside effective bounds."
            ),
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_initial_point_in_bounds,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )


