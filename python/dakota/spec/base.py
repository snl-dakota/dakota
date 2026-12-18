"""Base model for all Dakota specification models

This module provides DakotaBaseModel, which all generated Dakota models inherit from.
It provides:
- Automatic oneOf validation for Union fields
- Rejection of extra/unknown fields (extra='forbid')
- Re-validation on field assignment
- Consistent configuration across all models
- Special handling for Pattern 3 (optional Union with dict and default)
- Automatic integration of validation rules from mixins
- Dakota numeric constants (DBL_MAX, INT_MAX, etc.)
- Optional suppression of protected namespace warnings via DAKOTA_SHOW_PYDANTIC_WARNINGS env var
"""

import os
import math
import contextvars
from contextlib import contextmanager
from dataclasses import dataclass
from typing import Any, Type, get_origin, get_args, Union, Annotated
from pydantic import BaseModel, ConfigDict, model_validator, Field



# ---------------------------------------------------------------------------
# API mode / input-file mode toggle
# ---------------------------------------------------------------------------

_input_file_mode: contextvars.ContextVar[bool] = contextvars.ContextVar(
    '_input_file_mode', default=False
)

#: Sentinel value injected for missing required ``str`` pointer fields in API mode.
POINTER_SENTINEL = "__dakota_api_unused_pointer__"


@contextmanager
def input_file_mode():
    """Context manager that switches validation to input-file mode.

    In input-file mode, required pointer fields are **not** auto-filled with
    sentinels, so Pydantic enforces their presence as usual.

    The default (outside this context manager) is API mode, where required
    pointer fields are auto-filled with :data:`POINTER_SENTINEL` so callers
    constructing components via dependency injection do not have to supply
    pointer keywords that are meaningless outside of a freeform ``.in`` file.

    Example::

        from dakota.spec.base import input_file_mode
        from pydantic import ValidationError
        import pytest

        with input_file_mode():
            with pytest.raises(ValidationError):
                GlobalApproxTruthModelPointer()
    """
    token = _input_file_mode.set(True)
    try:
        yield
    finally:
        _input_file_mode.reset(token)


def DakotaField(*, dakota: dict | None = None, **field_kwargs):
    """Dakota wrapper around pydantic.Field that emits Dakota JSON-schema extensions.

    Args:
        dakota: Dakota-specific field metadata expressed with Python-friendly keys.
            Known keys (Python -> JSON Schema key):
              - aliases -> x-aliases
              - block_pointer -> x-block-pointer
              - union_pattern -> x-union-pattern
              - model_default -> x-model-default
              - materialization -> x-materialization
              - argument -> argument
              - anchor -> anchor
              - group -> x-group (str: GUI display category for this keyword)
              - group_label -> x-group-label (str: wraps siblings in <group> container)
              - complexity -> x-complexity (int: >0 means advanced; omit for 0/default)
              - taglist -> x-taglist (str: block type this id_* field registers into)

            For forward-compatibility, any unknown key is emitted as 'x-<key>' unless
            it already starts with 'x-' or is one of ('argument','anchor').

        **field_kwargs: forwarded to pydantic.Field.

    Returns:
        A pydantic FieldInfo produced by pydantic.Field.
    """
    extra: dict = {}
    # Start from any user-provided json_schema_extra, but let `dakota` override on conflicts.
    existing = field_kwargs.pop("json_schema_extra", None)
    if isinstance(existing, dict):
        extra.update(existing)

    if dakota:
        friendly_map = {
            "aliases": "x-aliases",
            "block_pointer": "x-block-pointer",
            "union_pattern": "x-union-pattern",
            "model_default": "x-model-default",
            "materialization": "x-materialization",
            "argument": "argument",
            "anchor": "anchor",
            "pointer_group": "x-pointer-group",
            "pointer_union": "x-pointer-union",
            "group": "x-group",
            "group_label": "x-group-label",
            "complexity": "x-complexity",
            "taglist": "x-taglist",
        }
        for k, v in dakota.items():
            if v is None:
                continue
            out_key = friendly_map.get(k)
            if out_key is None:
                if k in ("argument", "anchor") or k.startswith("x-"):
                    out_key = k
                else:
                    out_key = f"x-{k}"
            extra[out_key] = v

    if extra:
        field_kwargs["json_schema_extra"] = extra

    return Field(**field_kwargs)


from pydantic.functional_serializers import PlainSerializer
import numpy as np


def _serialize_dakota_float(v: float) -> float | str:
    """Serialize float, converting non-finite values to JSON-safe strings.

    JSON does not support NaN, Infinity, or -Infinity as literals.
    This serializer converts them to string representations that can be
    parsed by the C++ nlohmann JSON library with custom handling.

    Returns:
        The original float for finite values, or "nan", "inf", "-inf" for non-finite.
    """
    if v is None:
        return None
    if math.isnan(v):
        return "nan"
    elif math.isinf(v):
        return "-inf" if v < 0 else "inf"
    return v


# Custom float type that serializes non-finite values as strings for JSON compatibility
# Use this instead of float for all Dakota model fields that may contain NaN/Inf values
DakotaFloat = Annotated[
    float,
    PlainSerializer(_serialize_dakota_float, return_type=float | str, when_used="json"),
]


@dataclass(frozen=True)
class ComputedFieldSpec:
    """Specification for a computed field exported to JSON schema.

    Attributes:
        function: Name of the C++ function in the registry
        description: Human-readable description of the field
        return_type: Python type (e.g., int, list[int], list[float])
        materialization: Optional IR materialization metadata to expose in schema
        args: Optional arguments passed to the C++ function.  Omit (or pass
            None) for functions that take no args.  When present, exported as
            ``"args": {...}`` in the x-computed-fields schema entry and passed
            to the registry's ``compute(instance, name, args)`` overload.

            Special values that JSON cannot represent natively:
            - ``"-inf"`` → -infinity (double)
            - ``"inf"``  → +infinity (double)
            - ``"INT32_MIN"`` → std::numeric_limits<int>::min()
            - ``"INT32_MAX"`` → std::numeric_limits<int>::max()

    A computed function must not read another computed field from the instance.
    If it needs one (e.g. an initial point needs the effective bounds), the C++
    function calls that field's function directly.  Python passes only user
    fields, and the C++ pipeline evaluates fields in declaration order with no
    dependency ordering.
    """

    function: str
    description: str
    return_type: Type
    materialization: list[dict[str, Any]] | None = None
    args: dict[str, Any] | None = None

    def to_json_schema(self) -> dict:
        """Convert this spec to JSON schema format."""
        out = {
            "function": self.function,
            "description": self.description,
            **_python_type_to_json_schema(self.return_type),
        }
        if self.materialization:
            out["x-materialization"] = self.materialization
        if self.args:
            out["args"] = self.args
        return out


def _strip_annotated(t):
    """Strip a single layer of Annotated[T, ...] → T, leaving other types unchanged."""
    if get_origin(t) is Annotated:
        return get_args(t)[0]
    return t


def _python_type_to_json_schema(python_type: Type) -> dict:
    """Convert a Python type to JSON schema.

    Strips ``Annotated[T, ...]`` wrappers (e.g. ``DakotaFloat``) so that the
    underlying type drives the schema, not the serializer annotation.
    """
    python_type = _strip_annotated(python_type)
    origin = get_origin(python_type)

    # Handle list[X] types
    if origin is list:
        args = get_args(python_type)
        if args:
            inner = _strip_annotated(args[0])
            items = {
                int: {"type": "integer"},
                float: {"type": "number"},
                str: {"type": "string"},
                bool: {"type": "boolean"},
            }.get(inner, {"type": "string"})
            return {"type": "array", "items": items}
        return {"type": "array"}

    # Handle simple types
    return {
        int: {"type": "integer"},
        float: {"type": "number"},
        str: {"type": "string"},
        bool: {"type": "boolean"},
    }.get(python_type, {"type": "string"})


# Dakota numeric constants
# These mirror Dakota's schema/parser-facing fixed-width semantics.
INT_MAX = int(np.iinfo(np.int32).max)
USHRT_MAX = int(np.iinfo(np.uint16).max)
SZ_MAX = int(np.iinfo(np.int64).max)
DBL_MAX = float(np.finfo(np.float64).max)
DBL_EPSILON = float(np.finfo(np.float64).eps)
NEG_DBL_MAX = -DBL_MAX


# Check environment for whether to show Pydantic warnings
SHOW_WARNINGS = os.getenv("DAKOTA_SHOW_PYDANTIC_WARNINGS", "false").lower() == "true"

# Base configuration for all Dakota models
base_model_config = {
    "extra": "forbid",  # Reject unknown fields
    "validate_assignment": True,  # Re-validate on assignment
    "str_strip_whitespace": True,  # Clean string inputs
    "use_enum_values": True,  # Future-proof for enums
}

# Only override protected_namespaces in production (suppress warnings)
# In dev mode (SHOW_WARNINGS=true), use Pydantic's default behavior
if not SHOW_WARNINGS:
    base_model_config["protected_namespaces"] = ()


# ---------------------------------------------------------------------------
# Helper functions for pointer-union and pointer-group support
# ---------------------------------------------------------------------------

def _is_all_pointer_model(model_class, _visited=None) -> bool:
    """Return True if every required field in *model_class* is pointer-related,
    recursively.  "Pointer-related" means:

    - ``x-block-pointer``: a plain str/list[str] block pointer ✓
    - ``x-pointer-union``: a Union where at least one branch is all-pointer ✓
    - ``x-pointer-group``: a model-typed field whose wrapped model is itself
      all-pointer ✓ (checked recursively)

    Fields that have a default are optional and do not count against the check.

    The *_visited* set prevents infinite recursion via circular model references
    (unusual but defensive).
    """
    if not hasattr(model_class, 'model_fields'):
        return False
    if _visited is None:
        _visited = set()
    if id(model_class) in _visited:
        return True  # assume ok to break cycle
    _visited = _visited | {id(model_class)}

    for _fname, finfo in model_class.model_fields.items():
        if not finfo.is_required():
            continue  # optional fields are fine regardless of type
        extra = finfo.json_schema_extra or {}

        if extra.get("x-block-pointer"):
            continue  # plain block pointer — ok

        if extra.get("x-pointer-union"):
            # Pointer-union: ok if at least one branch is all-pointer
            from typing import Union, get_origin, get_args
            annotation = finfo.annotation
            if get_origin(annotation) is Union:
                branch_variants = [a for a in get_args(annotation) if a is not type(None)]
                if not any(_is_all_pointer_model(v, _visited) for v in branch_variants):
                    return False
            # else: non-Union pointer_union annotation — treat as ok
            continue

        if extra.get("x-pointer-group"):
            # Pointer-group: ok only if the wrapped model is itself all-pointer
            annotation = finfo.annotation
            # Unwrap Optional/Union to get the concrete model type
            from typing import Union, get_origin, get_args
            if get_origin(annotation) is Union:
                concrete = next(
                    (a for a in get_args(annotation) if a is not type(None)),
                    None,
                )
            else:
                concrete = annotation
            if concrete is None or not hasattr(concrete, 'model_fields'):
                # Can't determine; conservatively return False
                return False
            if not _is_all_pointer_model(concrete, _visited):
                return False
            continue

        # Required field with no pointer annotation — not an all-pointer model
        return False

    return True


def _find_all_pointer_branch(variants: list):
    """Return the first variant in *variants* that qualifies as an all-pointer
    branch (i.e. every required field is pointer-related), or ``None`` if no
    such branch exists.
    """
    for variant in variants:
        if _is_all_pointer_model(variant):
            return variant
    return None


def _build_pointer_branch_injection(branch_model) -> dict:
    """Build a minimal injection dict for the given pointer branch model.

    The branch is typically a single-field wrapper model whose sole field is:
    - a ``str`` / ``list[str]`` with ``x-block-pointer``  → inject sentinel
    - a model type with ``x-pointer-group``               → inject ``{}``
    - another Union with ``x-pointer-union``              → recurse

    Returns a dict that, when passed to the branch model's validator, will
    produce a valid instance (with sentinels filled in by the child validators).
    """
    injection: dict = {}
    for fname, finfo in branch_model.model_fields.items():
        if not finfo.is_required():
            continue
        extra = finfo.json_schema_extra or {}
        annotation = finfo.annotation

        if extra.get("x-block-pointer"):
            # Plain block pointer — inject sentinel directly
            if get_origin(annotation) is list:
                injection[fname] = [POINTER_SENTINEL]
            else:
                injection[fname] = POINTER_SENTINEL

        elif extra.get("x-pointer-group"):
            # Pointer-group — inject empty dict; child fills the sentinel
            injection[fname] = {}

        elif extra.get("x-pointer-union"):
            # Nested pointer-union — recurse
            if get_origin(annotation) is Union:
                nested_variants = [a for a in get_args(annotation) if a is not type(None)]
                nested_branch = _find_all_pointer_branch(nested_variants)
                if nested_branch is not None:
                    injection[fname] = _build_pointer_branch_injection(nested_branch)
                else:
                    injection[fname] = {}
            else:
                injection[fname] = {}

        # Fields with no pointer annotation but required: omit — the child
        # validator will handle them (they shouldn't exist on a pointer branch
        # per the plan's design, but we are defensive here).

    return injection


def _strip_sentinels(data: Any) -> Any:
    """Recursively remove pointer-sentinel values from a model_dump result.

    ``_fill_api_mode_pointer_sentinels`` inserts :data:`POINTER_SENTINEL` (and
    lists of it) into the input dict so that API-mode users can omit required
    pointer fields.  After ``model_dump(exclude_unset=True)`` those keys are
    still present (because a before-validator inserted them, making them
    'set').  This helper removes them so that :meth:`DakotaBaseModel.as_written_dump`
    returns only genuinely user-written data.
    """
    if isinstance(data, dict):
        return {
            k: _strip_sentinels(v)
            for k, v in data.items()
            if v != POINTER_SENTINEL and v != [POINTER_SENTINEL]
        }
    if isinstance(data, list):
        return [_strip_sentinels(item) for item in data]
    return data


class DakotaBaseModel(BaseModel):
    """Base model for all Dakota specification models

    Provides automatic validation of oneOf (Union) fields and consistent
    configuration for all Dakota models.
    """

    model_config = ConfigDict(**base_model_config)

    @model_validator(mode="before")
    @classmethod
    def _validate_union_fields(cls, data):
        """Validate that Union fields have exactly one variant

        This validator automatically checks all Union-typed fields in the model
        and ensures they contain exactly one of their allowed variants.
        For optional Union fields, applies defaults when the field is omitted.

        Only validates typing.Union (not pipe syntax) since all unions are
        generated using Union[...] syntax for Python 3.9+ compatibility.
        """
        if not isinstance(data, dict):
            return data

        # Reject computed fields — they are read-only and cannot be provided
        # as input.  To round-trip a validated model back through validation
        # use model_dump(exclude_computed_fields=True).
        computed = set(cls.model_computed_fields.keys())
        if computed:
            provided_computed = sorted(k for k in data if k in computed)
            if provided_computed:
                raise ValueError(
                    f"Computed fields are read-only and cannot be provided as "
                    f"input: {', '.join(provided_computed)}. "
                    f"To round-trip a model, use "
                    f"model_dump(exclude_computed_fields=True)."
                )

        for field_name, field_info in cls.model_fields.items():
            # Check if this is a Union field
            annotation = field_info.annotation
            origin = get_origin(annotation)
            if origin is not Union:
                continue

            # Get Union variants (excluding None)
            args = get_args(annotation)
            variants = [arg for arg in args if arg is not type(None)]
            is_optional = type(None) in args

            # Analyze Union structure
            dict_allowed = dict in variants
            model_variants = [
                v for v in variants if v is not dict and hasattr(v, "model_fields")
            ]

            # Build discriminator map for model variants
            key_to_model = {}
            for variant in model_variants:
                fields = list(variant.model_fields.keys())
                if len(fields) == 1:
                    key_to_model[fields[0]] = variant

            # Validate Union structure
            # If there's only one model variant, this is just an optional field, not oneOf
            # Let Pydantic handle it normally (skip oneOf validation)
            if len(model_variants) <= 1:
                continue

            if not key_to_model and not dict_allowed:
                raise TypeError(
                    f"Union field '{field_name}' has no valid variants with single-field models or dict. "
                    f"Cannot perform oneOf validation."
                )

            # Handle missing field
            if field_name not in data:
                # Special case Pattern 3: Optional Union with dict, defaulting to a Model
                # Convert omission to None instead of using the Model default
                if (
                    is_optional
                    and dict_allowed
                    and field_info.default_factory is not None
                    and field_info.default_factory in model_variants
                ):
                    data[field_name] = None
                    continue

                # For other optional fields, let Pydantic apply defaults
                # For required fields, let Pydantic raise the error
                continue

            field_value = data[field_name]

            # Handle None value for optional fields
            if field_value is None:
                continue

            # Handle already-validated model instances
            if isinstance(field_value, BaseModel):
                if not any(isinstance(field_value, v) for v in model_variants):
                    variant_names = [v.__name__ for v in model_variants]
                    raise ValueError(
                        f"{field_name} must be an instance of one of: {', '.join(variant_names)}, "
                        f"got {type(field_value).__name__}"
                    )
                continue

            # From here on, field_value must be a dict
            if not isinstance(field_value, dict):
                raise ValueError(
                    f"{field_name} must be a dictionary, got {type(field_value).__name__}"
                )

            # Handle empty dict case
            if len(field_value) == 0:
                if dict_allowed:
                    # Special case Pattern 3: {} with Model default should instantiate default
                    if (
                        field_info.default_factory is not None
                        and field_info.default_factory in model_variants
                    ):
                        data[field_name] = field_info.default_factory()
                    # Otherwise empty dict is valid as-is (Patterns 5, 6)
                    continue
                valid_keys = sorted(key_to_model.keys())
                raise ValueError(
                    f"{field_name} requires exactly one of: {', '.join(valid_keys)}"
                )

            # Handle non-empty dict - must match exactly one discriminator key
            keys = list(field_value.keys())
            if len(keys) > 1:
                raise ValueError(
                    f"{field_name} accepts only one option, got: {', '.join(keys)}"
                )

            provided_key = keys[0]
            if provided_key not in key_to_model:
                valid_keys = sorted(key_to_model.keys())
                raise ValueError(
                    f"{field_name} received unknown option '{provided_key}'. "
                    f"Must be one of: {', '.join(valid_keys)}"
                )

            # Validate using the selected branch
            selected_model = key_to_model[provided_key]
            try:
                validated_instance = selected_model(**field_value)
                data[field_name] = validated_instance
            except Exception as e:
                raise ValueError(
                    f"{field_name} failed validation for '{provided_key}': {str(e)}"
                )

        return data
    @model_validator(mode="before")
    @classmethod
    def _fill_api_mode_pointer_sentinels(cls, data):
        """In API mode, fill missing required pointer fields with a sentinel.

        This lets API users omit pointer keywords that are meaningless when the
        study graph is assembled via dependency injection rather than a freeform
        ``.in`` file.  The sentinel value :data:`POINTER_SENTINEL` is used for
        ``str`` pointer fields; ``[POINTER_SENTINEL]`` for ``list[str]`` fields.

        When :func:`input_file_mode` is active the sentinel is *not* injected,
        so Pydantic enforces the field as required in the usual way.

        Also handles two higher-level structural patterns:

        * **pointer-union** (``x-pointer-union``): a required ``Union`` field
          where at least one branch is a pointer-only or pointer-group wrapper.
          In API mode, if absent, the first all-pointer branch is selected and
          injected so that its own before-validator can fill in the sentinel.

        * **pointer-group** (``x-pointer-group``): a required model-typed field
          whose model contains required ``block_pointer`` (and/or
          ``pointer_group``) fields plus optional configuration siblings.
          In API mode, if absent, an empty dict ``{}`` is injected so that the
          child model's before-validator fills in the pointer sentinel.
        """
        if not isinstance(data, dict):
            return data
        if _input_file_mode.get():
            return data  # input-file mode: enforce pointers as usual

        # ------------------------------------------------------------------
        # Pass 1: pointer-union fields
        # ------------------------------------------------------------------
        for field_name, field_info in cls.model_fields.items():
            if field_name in data:
                continue  # user provided a value — keep it
            extra = field_info.json_schema_extra or {}
            if not extra.get("x-pointer-union"):
                continue
            if not field_info.is_required():
                continue  # optional — Pydantic handles it

            annotation = field_info.annotation
            if get_origin(annotation) is not Union:
                continue

            args = get_args(annotation)
            variants = [a for a in args if a is not type(None)]

            # Find the first all-pointer branch.
            pointer_branch = _find_all_pointer_branch(variants)
            if pointer_branch is None:
                raise ValueError(
                    f"pointer_union field '{field_name}' on {cls.__name__} "
                    f"has no all-pointer branch"
                )

            # Build the injection dict for the selected branch.
            # A branch model is typically a single-field wrapper.
            injection = _build_pointer_branch_injection(pointer_branch)
            data[field_name] = injection

        # ------------------------------------------------------------------
        # Pass 2: pointer-group fields
        # ------------------------------------------------------------------
        for field_name, field_info in cls.model_fields.items():
            if field_name in data:
                continue  # user provided a value — keep it
            extra = field_info.json_schema_extra or {}
            if not extra.get("x-pointer-group"):
                continue
            if not field_info.is_required():
                continue  # optional — Pydantic handles it
            # Inject an empty dict; the child model's own validator fills in
            # the pointer sentinel.
            data[field_name] = {}

        # ------------------------------------------------------------------
        # Pass 3: plain block-pointer fields (existing logic, unchanged)
        # ------------------------------------------------------------------
        for field_name, field_info in cls.model_fields.items():
            if field_name in data:
                continue  # user provided a value — keep it
            extra = field_info.json_schema_extra or {}
            if "x-block-pointer" not in extra:
                continue  # not a pointer field
            if not field_info.is_required():
                continue  # optional — Pydantic handles it
            # Determine scalar vs list annotation
            annotation = field_info.annotation
            if get_origin(annotation) is list:
                data[field_name] = [POINTER_SENTINEL]
            else:
                data[field_name] = POINTER_SENTINEL
        return data

    def as_written_dump(self) -> dict:
        """Dump only user-written fields: no grammar defaults, no computed fields,
        no pointer sentinels inserted by API mode.

        Equivalent to what ``dakota_parser --as-written`` outputs on the C++ side.
        Feeding the result back through ``model_validate`` produces an identical
        model (round-trip idempotent for the user-written fields).

        Returns:
            dict: A JSON-serialisable dict containing only the fields the user
            explicitly provided, with Pydantic's standard in-place normalisations
            (e.g. float coercion, string "inf" → float) already applied.
        """
        # mode="json": non-finite floats become "inf"/"-inf"/"nan" strings, as in
        # dakota_parser's output, so the result is valid JSON and matches it.
        data = self.model_dump(
            mode="json",
            exclude_unset=True,
            exclude_none=True,
            exclude_computed_fields=True,
        )
        return _strip_sentinels(data)

    def __init_subclass__(cls, **kwargs):
        """Automatically add validation and computed fields support to subclasses"""
        super().__init_subclass__(**kwargs)

        # Check what this class defines
        VALIDATION_RULES_ATTR = "_VALIDATION_RULES"
        COMPUTED_FIELDS_ATTR = "_COMPUTED_FIELDS"

        # Check annotations for old-style ClassVar declarations
        annotations = getattr(cls, "__annotations__", {})
        has_validation_rules = VALIDATION_RULES_ATTR in annotations
        has_old_computed_fields = COMPUTED_FIELDS_ATTR in annotations

        # Collect new-style computed field specs from class body attributes.
        # During __init_subclass__ Pydantic has wrapped each cpp_computed_field_decl
        # result as a PydanticDescriptorProxy(wrapped=property(fget=_getter)).
        # We detect our own getters by the sentinel attribute and collect their specs
        # in class-body declaration order.
        _new_computed_specs = {}
        for _attr_name, _attr_val in cls.__dict__.items():
            _wrapped = getattr(_attr_val, 'wrapped', None)
            if _wrapped is None:
                continue
            _fget = getattr(_wrapped, 'fget', None)
            if _fget is None:
                continue
            if getattr(_fget, '_is_dakota_cpp_computed_field', False):
                _new_computed_specs[_attr_name] = _fget._dakota_spec

        if _new_computed_specs:
            # Set _COMPUTED_FIELDS from new-style declarations so that
            # schema_extra_with_computed can read it (unchanged logic below).
            cls._COMPUTED_FIELDS = _new_computed_specs

        has_computed_fields = has_old_computed_fields or bool(_new_computed_specs)

        # Early exit if nothing to do
        if not has_validation_rules and not has_computed_fields:
            return

        # Try to import validation tools (needed for validation rules)
        collect_and_execute_validation_rules = None
        add_validation_schema = None
        if has_validation_rules:
            try:
                from dakota.spec.validation import (
                    collect_and_execute_validation_rules as collect_func,
                    add_validation_schema as schema_func,
                )

                collect_and_execute_validation_rules = collect_func
                add_validation_schema = schema_func
            except ImportError:
                pass

        validation_available = add_validation_schema is not None

        # Add validation collector if we have validation rules and tools
        if has_validation_rules and validation_available:

            @model_validator(mode="after")
            def _validation_collector_method(self):
                return collect_and_execute_validation_rules(self.__class__, self)

            validator_name = f"_validation_collector_{id(cls)}"
            setattr(cls, validator_name, _validation_collector_method)

        # Build schema customization function
        # Capture add_validation_schema in closure
        _add_validation_schema = add_validation_schema

        def schema_extra_with_validation(schema: dict) -> None:
            if _add_validation_schema is not None:
                _add_validation_schema(schema, cls)

        def schema_extra_with_computed(schema: dict) -> None:
            computed_fields = getattr(cls, COMPUTED_FIELDS_ATTR, None)
            if computed_fields:
                schema["x-computed-fields"] = {
                    name: spec.to_json_schema()
                    for name, spec in computed_fields.items()
                }

        # Get current model_config and update json_schema_extra
        existing_extra = cls.model_config.get("json_schema_extra")

        def combined_schema_extra(schema: dict) -> None:
            if existing_extra is not None:
                if callable(existing_extra):
                    existing_extra(schema)
                else:
                    schema.update(existing_extra)
            if has_validation_rules and validation_available:
                schema_extra_with_validation(schema)
            if has_computed_fields:
                schema_extra_with_computed(schema)

        # Update model_config with new json_schema_extra
        new_config = dict(cls.model_config)
        new_config["json_schema_extra"] = combined_schema_extra
        cls.model_config = ConfigDict(**new_config)
