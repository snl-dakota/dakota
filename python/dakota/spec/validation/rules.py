"""Concrete validation rule implementations for Dakota models.

This module provides reusable validation rules for common patterns:
- DefaultBoundsReal/Int: Set default lower/upper bounds when not provided
- CompareLength: Validate list length equals a count field
- CompareLengthOne: Validate list length equals 1 or count (with auto-expansion)
- DefaultInitialPointReal/Int: Set/clamp initial_point based on bounds
- CheckNonnegativeList: Validate all list elements >= 0
- CheckPositiveList: Validate all list elements > 0
- CheckProbabilityList: Validate all list elements in [0, 1]
- CheckRealLowerBound: Validate all list elements > a bound
- CheckRealUpperBound: Validate all list elements < a bound
- CheckIntLowerBound: Validate all integer list elements > a bound
- CheckSumEqualsLength: Validate sum of one list equals length of another
- TrustRegionValidate: Cross-field validation for trust region parameters
- CheckInterfaceBlock: Validate interface block parameters

The actual validation logic is implemented in C++ (dakota_validation_cpp module)
and called via pybind11 bindings. This ensures consistent behavior between
Python/Pydantic validation and C++ DSL reader validation.

All validators use a standardized signature matching the JSON schema export:
    validator(instance, fields, literals, context) -> mutations
"""

from typing import Any, List
from .base import ValidationRule
from ._cpp_ext import cpp as _get_cpp


def _call_cpp_validator(func, instance_dict, fields, literals, context):
    """Call a C++ validator function and convert RuntimeError to ValueError.

    On macOS, C++ exceptions thrown across shared library boundaries may not
    be properly translated by pybind11. This wrapper catches RuntimeError
    (which is how they appear in Python) and re-raises as ValueError.
    """
    try:
        return func(instance_dict, fields, literals, context)
    except RuntimeError as e:
        raise ValueError(str(e)) from None


def _apply_mutations(instance: Any, mutations: dict) -> None:
    """Apply field mutations to a Pydantic model instance.

    Uses object.__setattr__ to bypass Pydantic's __setattr__ hook,
    which would trigger re-validation and cause infinite recursion.

    Supports dotted paths for nested field mutations:
        {"child.value": 42} sets instance.child.value = 42
        {"a.b.c": [1,2,3]} sets instance.a.b.c = [1,2,3]

    Constraints:
        - All intermediate path components must be BaseModel instances
        - The leaf field must NOT be a BaseModel type (primitives/lists only)
        - You cannot replace an entire nested model, only its primitive fields

    Raises:
        RuntimeError: If a mutation path is invalid, targets an unknown field,
                      or attempts to replace a nested model instance.
    """
    if not mutations:
        return

    for field_path, value in mutations.items():
        _apply_single_mutation(instance, field_path, value)


def _apply_single_mutation(instance: Any, field_path: str, value: Any) -> None:
    """Apply a single mutation, potentially to a nested field.

    Args:
        instance: The root Pydantic model instance
        field_path: Dotted path to the field (e.g., "child.value" or "a.b.c")
        value: The value to set

    Raises:
        RuntimeError: If the path is invalid or targets a model type
    """
    from typing import get_origin, get_args, Union
    from pydantic import BaseModel

    components = field_path.split(".")

    # Navigate to the parent of the target field
    current = instance
    path_so_far = []

    for component in components[:-1]:
        path_so_far.append(component)
        model_fields = current.__class__.model_fields

        # Check that the component exists on current model
        if component not in model_fields:
            raise RuntimeError(
                f"Cannot apply mutation to '{field_path}': "
                f"field '{component}' not found on {current.__class__.__name__}. "
                f"Valid fields are: {', '.join(model_fields.keys())}"
            )

        next_obj = getattr(current, component)

        # Check that it's a BaseModel instance (required for further navigation)
        if not isinstance(next_obj, BaseModel):
            if next_obj is None:
                raise RuntimeError(
                    f"Cannot apply mutation to '{field_path}': "
                    f"intermediate field '{'.'.join(path_so_far)}' is None"
                )
            raise RuntimeError(
                f"Cannot apply mutation to '{field_path}': "
                f"intermediate field '{'.'.join(path_so_far)}' is not a model instance "
                f"(type: {type(next_obj).__name__}). Cannot navigate through non-model fields."
            )

        current = next_obj

    # Now 'current' is the parent of the leaf field
    leaf_field = components[-1]
    model_fields = current.__class__.model_fields

    # Check that the leaf field exists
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

    # Unwrap Optional/Union to get the actual type(s)
    if origin is Union:
        types = [t for t in get_args(annotation) if t is not type(None)]
    else:
        types = [annotation]

    for t in types:
        # Check if it's a BaseModel subclass (but not BaseModel itself)
        if isinstance(t, type) and issubclass(t, BaseModel) and t is not BaseModel:
            raise RuntimeError(
                f"Cannot apply mutation to '{field_path}': "
                f"target field '{leaf_field}' is a nested model type ({t.__name__}). "
                "Mutations must target primitive or list fields, not model instances."
            )

    # Apply the mutation
    object.__setattr__(current, leaf_field, value)


def _resolve_path(instance: Any, path: str) -> Any:
    """Resolve a dotted path on a Pydantic model instance.

    Args:
        instance: Pydantic model instance
        path: Dotted path like "field" or "child.field" or "a.b.c"

    Returns:
        The value at the path, or None if any component is None/missing
    """
    components = path.split(".")
    current = instance

    for component in components:
        if current is None:
            return None
        try:
            current = getattr(current, component)
        except AttributeError:
            return None

    return current
class CompareLength(ValidationRule):
    """Validate that a list field has length equal to a target field.

    Skips validation if the list field is None.
    Supports dotted paths for accessing nested model fields (e.g., "child.count").

    Fields: [list_field, target_field]
    Literals: []

    Args:
        context: Validation context (e.g., "continuous_design")
        list_field: Name/path of the list field to check
        target_field: Name/path of the field containing the required length
    """

    def __init__(self, context: str, list_field: str, target_field: str):
        super().__init__(
            context=context,
            rule_name="compare_len",
            fields=[list_field, target_field],
            literals=[],
            error_message="For {context}, length of {F0} must equal {F1}.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        mutations = _call_cpp_validator(
            _get_cpp().compare_length,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
        _apply_mutations(instance, mutations)
class CompareListLengths(ValidationRule):
    """Validate that two list fields have equal length.

    Skips validation if either field is None.
    Supports dotted paths for accessing nested model fields.

    Fields: [list_a, list_b]
    Literals: []

    Args:
        context: Validation context
        list_a: Name/path of the first list field
        list_b: Name/path of the second list field
    """

    def __init__(self, context: str, list_a: str, list_b: str):
        super().__init__(
            context=context,
            rule_name="compare_list_len",
            fields=[list_a, list_b],
            literals=[],
            error_message="For {context}, length of {F0} must equal length of {F1}.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().compare_list_lengths,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CompareLengthOne(ValidationRule):
    """Validate that a list field has length equal to 1 or a target field.

    Length-1 lists are accepted as-is (broadcast semantics: the C++ consumers
    already expand length-1 to the full count).  The field is never rewritten.
    Skips validation if the list field is None.
    Supports dotted paths for both list_field and target_field.

    Fields: [list_field, target_field]
    Literals: []

    Args:
        context: Validation context (e.g., "continuous_design")
        list_field: Name/path of the list field to check
        target_field: Name/path of the field containing the required length
    """

    def __init__(self, context: str, list_field: str, target_field: str):
        super().__init__(
            context=context,
            rule_name="compare_len1",
            fields=[list_field, target_field],
            literals=[],
            error_message="For {context}, length of {F0} must equal 1 or {F1}.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().compare_length_one,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckNonnegativeList(ValidationRule):
    """Validate that all elements in a list are >= 0.

    Skips validation if the list field is None.

    Fields: [list_field]
    Literals: []

    Used by keyword handlers: method_usharray, method_szarray, model_usharray

    Args:
        context: Validation context
        list_field: Name of the list field to check
    """

    def __init__(self, context: str, list_field: str):
        super().__init__(
            context=context,
            rule_name="check_nonnegative_list",
            fields=[list_field],
            literals=[],
            error_message="For {context}, all elements of {F0} must be >= 0.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_nonnegative_list,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckPositiveList(ValidationRule):
    """Validate that all elements in a list are > 0.

    Skips validation if the list field is None.

    Fields: [list_field]
    Literals: []

    Used by keyword handlers: model_id_index_set

    Args:
        context: Validation context
        list_field: Name of the list field to check
    """

    def __init__(self, context: str, list_field: str):
        super().__init__(
            context=context,
            rule_name="check_positive_list",
            fields=[list_field],
            literals=[],
            error_message="For {context}, all elements of {F0} must be > 0.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_positive_list,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckProbabilityList(ValidationRule):
    """Validate that all elements in a list are in [0, 1].

    Skips validation if the list field is None.

    Fields: [list_field]
    Literals: []

    Used by keyword handlers: method_resplevels01

    Args:
        context: Validation context
        list_field: Name of the list field to check
    """

    def __init__(self, context: str, list_field: str):
        super().__init__(
            context=context,
            rule_name="check_probability_list",
            fields=[list_field],
            literals=[],
            error_message="For {context}, all elements of {F0} must be in [0, 1].",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_probability_list,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckRealLowerBound(ValidationRule):
    """Validate that all elements in a real list are above a bound.

    Skips validation if the list field is None.

    Fields: [list_field]
    Literals: [lower_bound, inclusive]

    Used by keyword handlers: var_RealLb

    Args:
        context: Validation context
        list_field: Name of the list field to check
        lower_bound: The lower bound
        inclusive: If False (default), checks > lower_bound.
                   If True, checks >= lower_bound.
    """

    def __init__(
        self, context: str, list_field: str, lower_bound: float, inclusive: bool = False
    ):
        op = ">=" if inclusive else ">"
        super().__init__(
            context=context,
            rule_name="check_real_lower_bound",
            fields=[list_field],
            literals=[lower_bound, inclusive],
            error_message=f"For {{context}}, all elements of {{F0}} must be {op} {lower_bound}.",
        )
        self._inclusive = inclusive

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_real_lower_bound,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckRealUpperBound(ValidationRule):
    """Validate that all elements in a real list are below a bound.

    Skips validation if the list field is None.

    Fields: [list_field]
    Literals: [upper_bound, inclusive]

    Used by keyword handlers: var_RealUb

    Args:
        context: Validation context
        list_field: Name of the list field to check
        upper_bound: The upper bound
        inclusive: If False (default), checks < upper_bound.
                   If True, checks <= upper_bound.
    """

    def __init__(
        self, context: str, list_field: str, upper_bound: float, inclusive: bool = False
    ):
        op = "<=" if inclusive else "<"
        super().__init__(
            context=context,
            rule_name="check_real_upper_bound",
            fields=[list_field],
            literals=[upper_bound, inclusive],
            error_message=f"For {{context}}, all elements of {{F0}} must be {op} {upper_bound}.",
        )
        self._inclusive = inclusive

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_real_upper_bound,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckIntLowerBound(ValidationRule):
    """Validate that all elements in an integer list are > a bound.

    Skips validation if the list field is None.

    Fields: [list_field]
    Literals: [lower_bound]

    Used by keyword handlers: var_IntLb

    Args:
        context: Validation context
        list_field: Name of the list field to check
        lower_bound: The exclusive lower bound
    """

    def __init__(self, context: str, list_field: str, lower_bound: int):
        super().__init__(
            context=context,
            rule_name="check_int_lower_bound",
            fields=[list_field],
            literals=[lower_bound],
            error_message=f"For {{context}}, all elements of {{F0}} must be > {lower_bound}.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_int_lower_bound,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckSumEqualsLength(ValidationRule):
    """Validate that the sum of a list equals the length of another list.

    Skips validation if either field is None.

    Fields: [num_list_field, levels_list_field]
    Literals: []

    Used by keyword handlers: method_num_resplevs

    Args:
        context: Validation context
        num_list_field: Name of the list to sum
        levels_list_field: Name of the list whose length should equal the sum
    """

    def __init__(self, context: str, num_list_field: str, levels_list_field: str):
        super().__init__(
            context=context,
            rule_name="check_sum_equals_length",
            fields=[num_list_field, levels_list_field],
            literals=[],
            error_message="For {context}, sum of {F0} must equal length of {F1}.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_sum_equals_length,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class TrustRegionValidate(ValidationRule):
    """Validate trust_region parameters.

    Checks:
    - Each initial_size in (0, 1]
    - Each initial_size >= minimum_size
    - minimum_size in [0, 1]
    - 0 < contract_threshold <= expand_threshold <= 1
    - contraction_factor in (0, 1]
    - expansion_factor >= 1

    Fields: [initial_size_field, minimum_size_field, contract_threshold_field,
             expand_threshold_field, contraction_factor_field, expansion_factor_field]
    Literals: []

    Used by keyword handlers: method_tr_final

    Args:
        context: Validation context
        initial_size: Field name for initial size list
        minimum_size: Field name for minimum size scalar
        contract_threshold: Field name for contract threshold scalar
        expand_threshold: Field name for expand threshold scalar
        contraction_factor: Field name for contraction factor scalar
        expansion_factor: Field name for expansion factor scalar
    """

    def __init__(
        self,
        context: str,
        initial_size: str = "initial_size",
        minimum_size: str = "minimum_size",
        contract_threshold: str = "contract_threshold",
        expand_threshold: str = "expand_threshold",
        contraction_factor: str = "contraction_factor",
        expansion_factor: str = "expansion_factor",
    ):
        super().__init__(
            context=context,
            rule_name="trust_region_validate",
            fields=[
                initial_size,
                minimum_size,
                contract_threshold,
                expand_threshold,
                contraction_factor,
                expansion_factor,
            ],
            literals=[],
            error_message="For {context}, trust region parameters are invalid.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().trust_region_validate,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckInterfaceBlock(ValidationRule):
    """Validate interface parameters."""

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_interface_block",
            fields=[],
            literals=[],
            error_message="For interface, some block parameters are invalid",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_interface_block,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckAnalysisDrivers(ValidationRule):
    """Validate analysis_drivers-specific constraints."""

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_analysis_drivers",
            fields=[],
            literals=[],
            error_message="For analysis_drivers, some block parameters are invalid",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_analysis_drivers,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
def _get_attr_or_default(instance: Any, field: str, default: Any) -> Any:
    """Get attribute value or return default if None/missing."""
    val = getattr(instance, field, None)
    return default if val is None else val
class CheckFdGradientStepSize(ValidationRule):
    """Validate that vendor numerical gradients use single fd_step_size.

    This validator runs on ResponsesConfig and checks if the gradient_type
    is NumericalGradients or MixedGradients with vendor method_source.

    Structure from ResponseGradientsMixin:
    - gradient_type: Union[NoGradients, AnalyticGradients, MixedGradients, NumericalGradients]
    - For NumericalGradients: numerical_gradients.method_source is a Union
    - For MixedGradients: mixed_gradients.method_source is a Union
    - method_source can be MixedGradientsMethodSourceVendor or similar

    Fields: [] (navigates gradient_type structure)
    Literals: []
    """

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_fd_gradient_step_size",
            fields=[],
            literals=[],
            error_message="For {context}, vendor numerical gradients only support a single fd_step_size.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_fd_gradient_step_size,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
    def _is_vendor(self, method_source: Any) -> bool:
        """Check if method_source is a vendor variant."""
        if method_source is None:
            return False
        # Check for vendor attribute (MixedGradientsMethodSourceVendor or NumericalGradientsMethodSourceVendor)
        return hasattr(method_source, "vendor")


class CheckMixedGradients(ValidationRule):
    """Validate mixed gradient ID lists cover all functions exactly once.

    This validator runs on ResponsesConfig. When gradient_type is MixedGradients,
    validates that id_analytic_gradients and id_numerical_gradients cover all
    functions exactly once.

    Structure from ResponseGradientsMixin:
    - gradient_type: Union[NoGradients, AnalyticGradients, MixedGradients, NumericalGradients]
    - For MixedGradients:
      - mixed_gradients: MixedGradientsConfig
        - id_analytic_gradients: list[int]
        - id_numerical_gradients: list[int]

    Fields: [] (navigates gradient_type structure)
    Literals: []
    """

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_mixed_gradients",
            fields=[],
            literals=[],
            error_message="For {context}, mixed gradient ID lists must cover all functions exactly once.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_mixed_gradients,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
    def _compute_num_functions(self, instance: Any) -> int:
        """Compute total number of functions from nested ResponsesConfig structure."""
        response_type = getattr(instance, "response_type", None)
        if response_type is None:
            return 0

        # CalibrationTerms case
        calibration_terms = _resolve_path(response_type, "calibration_terms")
        if calibration_terms is not None:
            num_cal = _get_attr_or_default(calibration_terms, "count", 0)
            ineq = _resolve_path(calibration_terms, "nonlinear_inequality_constraints")
            eq = _resolve_path(calibration_terms, "nonlinear_equality_constraints")
            num_ineq = _get_attr_or_default(ineq, "count", 0) if ineq else 0
            num_eq = _get_attr_or_default(eq, "count", 0) if eq else 0
            return num_cal + num_ineq + num_eq

        # ObjectiveFunctions case
        objective_functions = _resolve_path(response_type, "objective_functions")
        if objective_functions is not None:
            num_obj = _get_attr_or_default(objective_functions, "count", 0)
            ineq = _resolve_path(
                objective_functions, "nonlinear_inequality_constraints"
            )
            eq = _resolve_path(objective_functions, "nonlinear_equality_constraints")
            num_ineq = _get_attr_or_default(ineq, "count", 0) if ineq else 0
            num_eq = _get_attr_or_default(eq, "count", 0) if eq else 0
            return num_obj + num_ineq + num_eq

        # ResponseFunctions case
        response_functions = _resolve_path(response_type, "response_functions")
        if response_functions is not None:
            return _get_attr_or_default(response_functions, "count", 0)

        return 0

    def _check_ids(
        self, ids: List[int], nf: int, coverage: List[int], what: str
    ) -> None:
        """Check ID list and update coverage."""
        for id_val in ids:
            if id_val < 1 or id_val > nf:
                raise ValueError(f"{what} values must be between 1 and {nf}")
            coverage[id_val - 1] += 1

    def _check_coverage(self, nf: int, coverage: List[int], what: str) -> None:
        """Validate all functions covered exactly once."""
        for i in range(nf):
            if coverage[i] == 0:
                raise ValueError(f"Function {i + 1} missing from mixed {what} lists")
            elif coverage[i] > 1:
                raise ValueError(f"Function {i + 1} replicated in mixed {what} lists")


class CheckMixedHessians(ValidationRule):
    """Validate mixed Hessian ID lists cover all functions exactly once.

    This validator runs on ResponsesConfig. When hessian_type is MixedHessians,
    validates that id_analytic_hessians, id_numerical_hessians, and id_quasi_hessians
    cover all functions exactly once.

    Structure from ResponseHessiansMixin:
    - hessian_type: Union[NoHessians, NumericalHessians, QuasiHessians, AnalyticHessians, MixedHessians]
    - For MixedHessians:
      - mixed_hessians: MixedHessiansConfig
        - id_analytic_hessians: list[int] | None
        - id_numerical_hessians: IdNumericalHessians | None (has `values` attribute)
        - id_quasi_hessians: IdQuasiHessians | None (has `values` attribute)

    Fields: [] (navigates hessian_type structure)
    Literals: []
    """

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_mixed_hessians",
            fields=[],
            literals=[],
            error_message="For {context}, mixed Hessian ID lists must cover all functions exactly once.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_mixed_hessians,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
    def _compute_num_functions(self, instance: Any) -> int:
        """Compute total number of functions from nested ResponsesConfig structure."""
        response_type = getattr(instance, "response_type", None)
        if response_type is None:
            return 0

        # CalibrationTerms case
        calibration_terms = _resolve_path(response_type, "calibration_terms")
        if calibration_terms is not None:
            num_cal = _get_attr_or_default(calibration_terms, "count", 0)
            ineq = _resolve_path(calibration_terms, "nonlinear_inequality_constraints")
            eq = _resolve_path(calibration_terms, "nonlinear_equality_constraints")
            num_ineq = _get_attr_or_default(ineq, "count", 0) if ineq else 0
            num_eq = _get_attr_or_default(eq, "count", 0) if eq else 0
            return num_cal + num_ineq + num_eq

        # ObjectiveFunctions case
        objective_functions = _resolve_path(response_type, "objective_functions")
        if objective_functions is not None:
            num_obj = _get_attr_or_default(objective_functions, "count", 0)
            ineq = _resolve_path(
                objective_functions, "nonlinear_inequality_constraints"
            )
            eq = _resolve_path(objective_functions, "nonlinear_equality_constraints")
            num_ineq = _get_attr_or_default(ineq, "count", 0) if ineq else 0
            num_eq = _get_attr_or_default(eq, "count", 0) if eq else 0
            return num_obj + num_ineq + num_eq

        # ResponseFunctions case
        response_functions = _resolve_path(response_type, "response_functions")
        if response_functions is not None:
            return _get_attr_or_default(response_functions, "count", 0)

        return 0

    def _check_ids(
        self, ids: List[int], nf: int, coverage: List[int], what: str
    ) -> None:
        """Check ID list and update coverage."""
        for id_val in ids:
            if id_val < 1 or id_val > nf:
                raise ValueError(f"{what} values must be between 1 and {nf}")
            coverage[id_val - 1] += 1

    def _check_coverage(self, nf: int, coverage: List[int], what: str) -> None:
        """Validate all functions covered exactly once."""
        for i in range(nf):
            if coverage[i] == 0:
                raise ValueError(f"Function {i + 1} missing from mixed {what} lists")
            elif coverage[i] > 1:
                raise ValueError(f"Function {i + 1} replicated in mixed {what} lists")


class CheckResponseDescriptorsLength(ValidationRule):
    """Validate that descriptors length is 0 or equals total number of functions.

    Runs on ResponsesConfig. Ensures user-provided descriptors list has
    exactly the right length to match all functions.

    Fields: [] (navigates nested response_type structure)
    Literals: []
    """

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_response_descriptors_length",
            fields=[],
            literals=[],
            error_message="For {context}, descriptors length must match total number of responses.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_response_descriptors_length,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
    def _compute_num_functions(self, instance: Any) -> int:
        """Compute total number of functions from nested ResponsesConfig structure."""
        response_type = getattr(instance, "response_type", None)
        if response_type is None:
            return 0

        # CalibrationTerms case
        calibration_terms = _resolve_path(response_type, "calibration_terms")
        if calibration_terms is not None:
            num_cal = _get_attr_or_default(calibration_terms, "count", 0)
            ineq = _resolve_path(calibration_terms, "nonlinear_inequality_constraints")
            eq = _resolve_path(calibration_terms, "nonlinear_equality_constraints")
            num_ineq = _get_attr_or_default(ineq, "count", 0) if ineq else 0
            num_eq = _get_attr_or_default(eq, "count", 0) if eq else 0
            return num_cal + num_ineq + num_eq

        # ObjectiveFunctions case
        objective_functions = _resolve_path(response_type, "objective_functions")
        if objective_functions is not None:
            num_obj = _get_attr_or_default(objective_functions, "count", 0)
            ineq = _resolve_path(
                objective_functions, "nonlinear_inequality_constraints"
            )
            eq = _resolve_path(objective_functions, "nonlinear_equality_constraints")
            num_ineq = _get_attr_or_default(ineq, "count", 0) if ineq else 0
            num_eq = _get_attr_or_default(eq, "count", 0) if eq else 0
            return num_obj + num_ineq + num_eq

        # ResponseFunctions case
        response_functions = _resolve_path(response_type, "response_functions")
        if response_functions is not None:
            return _get_attr_or_default(response_functions, "count", 0)

        return 0


import re

# Regex to detect if a string looks like a number
# Matches: optional sign, digits with optional decimal, optional exponent (e/E/d/D), or nan/inf
# This matches Dakota's isfloat() regex pattern
_FLOAT_REGEX = re.compile(
    r"^[+-]?[0-9]*\.?[0-9]+\.?[0-9]*[eEdD]?[+-]?[0-9]*$|^[Nn][Aa][Nn]$|^[+-]?[Ii][Nn][Ff](?:[Ii][Nn][Ii][Tt][Yy])?$"
)
class CheckDescriptorsValid(ValidationRule):
    """Validate that descriptors follow naming rules.

    Rules:
    - Not zero-length
    - No whitespace
    - Cannot be a number (would be ambiguous in Dakota input)
    - Optionally checks for uniqueness

    kwargs:
    - field_name: str (defaults to "descriptors")
    - check_uniqueness: bool (defaults to False)
    """

    def __init__(
        self,
        context: str,
        field_name: str = "descriptors",
        check_uniqueness: bool = False,
    ):
        super().__init__(
            context=context,
            rule_name="check_descriptors_valid",
            fields=[field_name],
            literals=[check_uniqueness],
            error_message="For {context}, descriptors must be valid.",
        )
        self.field_name = field_name
        self.check_uniqueness = check_uniqueness

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_descriptors_valid,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckPermittedValues(ValidationRule):
    """Generic validator: every element of a string list must be in a permitted set.

    fields[0] = field name (e.g., "scale_types", "flags")
    literals = permitted values (e.g., ["value", "auto", "log", "none"])
    """

    def __init__(self, context: str, field_name: str, permitted_values: List[str]):
        super().__init__(
            context=context,
            rule_name="check_permitted_values",
            fields=[field_name],
            literals=permitted_values,
            error_message=f"For {context}, {field_name} must be one of {permitted_values}.",
        )
        self.field_name = field_name
        self.permitted_values = set(permitted_values)

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_permitted_values,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckAdjacencyMatrix(ValidationRule):
    """Validate adjacency_matrix length and contents for categorical set variables.

    Checks:
    1. All entries are 0 or 1
    2. Total length equals sum(k_i^2) for each categorical variable,
       where k_i is the number of elements for that variable

    The number of categorical variables is determined by counting T/t entries
    in the flags field. If flags_path is empty, all variables are categorical
    (used for string set types which have no flags).

    k_i is taken from elements_per_variable[i] if provided, otherwise
    computed as len(elements) / count.

    Fields: [adjacency_matrix_path, flags_path, elements_per_variable_path,
             elements_path, count_path]
    Literals: []
    """

    def __init__(
        self,
        context: str,
        adjacency_matrix_path: str,
        flags_path: str,
        elements_per_variable_path: str,
        elements_path: str,
        count_path: str,
    ):
        super().__init__(
            context=context,
            rule_name="check_adjacency_matrix",
            fields=[
                adjacency_matrix_path,
                flags_path,
                elements_per_variable_path,
                elements_path,
                count_path,
            ],
            literals=[],
            error_message="For {context}, adjacency_matrix size is incorrect.",
        )
        self.adjacency_matrix_path = adjacency_matrix_path
        self.flags_path = flags_path
        self.elements_per_variable_path = elements_per_variable_path
        self.elements_path = elements_path
        self.count_path = count_path

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_adjacency_matrix,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckScalesRequired(ValidationRule):
    """Generic validator: if any scale_types are 'value', scales must be provided.

    fields[0] = scale_types field name
    fields[1] = scales field name
    """

    def __init__(self, context: str, scale_types_field: str, scales_field: str):
        super().__init__(
            context=context,
            rule_name="check_scales_required",
            fields=[scale_types_field, scales_field],
            literals=[],
            error_message=f"For {context}, {scales_field} must be provided when {scale_types_field} includes 'value'.",
        )
        self.scale_types_field = scale_types_field
        self.scales_field = scales_field

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_scales_required,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckConstraintBoundsOrdering(ValidationRule):
    """Validate that lower_bounds are element-wise less than or equal to upper_bounds.

    Applied to NonlinearInequalityConstraints.

    Fields: [] (uses: lower_bounds, upper_bounds)
    Literals: []
    """

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_constraint_bounds_ordering",
            fields=[],
            literals=[],
            error_message="For {context}, lower_bounds must not exceed upper_bounds.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_constraint_bounds_ordering,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckVariableDescriptorsLength(ValidationRule):
    """Validate that descriptors length is 0 or equals count.

    Applied to individual variable type models.

    Fields: [] (uses: descriptors, count)
    Literals: []
    """

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_variable_descriptors_length",
            fields=[],
            literals=[],
            error_message="For {context}, descriptors length must equal count.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_variable_descriptors_length,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckVariableBoundsOrdering(ValidationRule):
    """Validate that lower_bounds are element-wise less than upper_bounds.

    Applied to variable types with user-provided bounds.

    Fields: [] (uses: lower_bounds, upper_bounds)
    Literals: []
    """

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_variable_bounds_ordering",
            fields=[],
            literals=[],
            error_message="For {context}, lower_bounds must not exceed upper_bounds.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_variable_bounds_ordering,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckLinearInequalityBoundsOrdering(ValidationRule):
    """Validate linear inequality bounds ordering.

    Fields: [] (uses: linear_inequality_lower_bounds, linear_inequality_upper_bounds)
    Literals: []
    """

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_linear_inequality_bounds_ordering",
            fields=[],
            literals=[],
            error_message="For {context}, linear_inequality_lower_bounds must not exceed upper_bounds.",
        )

    def __call__(self, instance: Any) -> None:
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_linear_inequality_bounds_ordering,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )
class CheckAllVariableDescriptorsUnique(ValidationRule):
    """Check that all variable descriptors are unique across all variable types.

    Applied to VariablesConfig.

    Fields: []
    Literals: []
    """

    # Paths to child models within VariablesConfig that carry descriptors.
    # Each path is resolved with _resolve_path; the child's _computed_descriptors
    # property returns effective descriptors (user-supplied or generated).
    # This list must match src/dakota.json x-computed-fields entries and the
    # C++ var_table in check_all_variable_descriptors_unique; see the guard
    # test TestCheckAllVariableDescriptorsUniqueTableGuard in test_validation.py.
    VAR_CHILD_PATHS = [
        "continuous_design",
        "discrete_design_range",
        "discrete_design_set.integer",
        "discrete_design_set.string",
        "discrete_design_set.real",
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
        "histogram_point_uncertain.integer",
        "histogram_point_uncertain.string",
        "histogram_point_uncertain.real",
        "continuous_interval_uncertain",
        "discrete_interval_uncertain",
        "discrete_uncertain_set.integer",
        "discrete_uncertain_set.string",
        "discrete_uncertain_set.real",
        "continuous_state",
        "discrete_state_range",
        "discrete_state_set.integer",
        "discrete_state_set.string",
        "discrete_state_set.real",
    ]

    def __init__(self, context: str):
        super().__init__(
            context=context,
            rule_name="check_all_variable_descriptors_unique",
            fields=[],
            literals=[],
            error_message="For {context}, all variable descriptors must be unique.",
        )

    def __call__(self, instance: Any) -> None:
        # Pass user-only fields; C++ calls each child's descriptor function
        # directly rather than reading _computed_descriptors from the dict.
        instance_dict = instance.model_dump(
            mode="python", exclude_computed_fields=True
        )
        _call_cpp_validator(
            _get_cpp().check_all_variable_descriptors_unique,
            instance_dict,
            self.fields,
            self.literals,
            self.context,
        )

