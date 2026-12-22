"""Computed field support for Dakota variable models.

Each computed field is declared in one class-body line::

    _computed_lower_bounds = cpp_computed_field_decl(
        "continuous_design_lower_bounds", List[DakotaFloat],
        description="Effective lower bounds: user value or -inf",
        materialization=[{"ir_key": ..., "storage_type": "DIRECT_VALUE", ...}])

The C++ ``ComputedFieldRegistry`` (``dakota_validation_cpp``) is the single
implementation.  The Python getter calls it via the generic ``compute`` entry
point; the C++ validator computes fields in declaration order after all rules
run.  ``import dakota.spec`` and ``DakotaStudy.model_json_schema()`` both work
without the extension; constructing or validating an instance requires it.

``DakotaBaseModel.__init_subclass__`` collects ``cpp_computed_field_decl``
declarations in declaration order and builds ``cls._COMPUTED_FIELDS``, which
is then exported as ``x-computed-fields`` in the JSON schema.
"""

from typing import Any, List
from ._cpp_ext import cpp as _get_cpp
from pydantic import computed_field as _pydantic_computed_field


def cpp_computed_field(function_name: str, instance: Any, args: dict | None = None) -> Any:
    """Call a C++ computed field function via the registry.

    Args:
        function_name: Name of the function in the registry
        instance: Pydantic model instance
        args: Optional arguments to pass to the function (for generic functions
            that differ only by constants or field names).

    Returns:
        The computed field value
    """
    instance_dict = instance.model_dump(mode="python", exclude_computed_fields=True)
    cpp = _get_cpp()
    if args is not None:
        return cpp.compute(instance_dict, function_name, args)
    return cpp.compute(instance_dict, function_name)


def cpp_computed_field_decl(
    function_name: str,
    return_type,
    *,
    description: str = "",
    materialization=None,
    args: dict | None = None,
):
    """Declare a C++-backed computed field in one class-body line.

    Usage::

        class ContinuousDesign(DakotaBaseModel):
            _computed_lower_bounds = cpp_computed_field_decl(
                "constant_real_bound", List[DakotaFloat],
                description="Effective lower bounds: user value or -inf",
                args={"field": "lower_bounds", "default": "-inf"},
                materialization=[{"ir_key": ..., ...}])

    This creates a Pydantic computed_field with the given return type, and also
    registers a ComputedFieldSpec for schema export. The spec is collected
    automatically in DakotaBaseModel.__init_subclass__ from the class body.

    Nothing C++-related runs at import or schema time; the C++ call happens only
    when an instance is validated.

    Args:
        function_name: Name of the C++ function in the ComputedFieldRegistry.
        return_type: Python type for the field (e.g. ``List[DakotaFloat]``,
            ``List[int]``, ``List[str]``). Used by Pydantic for serialization
            and by the schema exporter.
        description: Human-readable description of the field.
        materialization: IR materialization metadata for the schema.
        args: Optional dict of arguments passed to the C++ function.  When
            present, the dict is forwarded verbatim to
            ``compute(instance, name, args)`` and is exported as ``"args"``
            in the x-computed-fields schema entry.  Omit (or pass None) for
            functions that take no arguments.

    Returns:
        A Pydantic ``ComputedFieldInfo`` descriptor (stored as ``property``
        in the class after Pydantic processes it).
    """
    from dakota.spec.base import ComputedFieldSpec

    spec = ComputedFieldSpec(
        function=function_name,
        description=description,
        return_type=return_type,
        materialization=materialization,
        args=args,
    )

    _fn_name = function_name  # captured by closure
    _args = args              # captured by closure

    def _getter(self):
        return cpp_computed_field(_fn_name, self, _args)

    # Attach the spec to the getter function.  After Pydantic processes the
    # class the descriptor becomes a plain property in cls.__dict__; the getter
    # function (property.fget) is not modified, so _dakota_spec survives.
    _getter._dakota_spec = spec
    _getter._is_dakota_cpp_computed_field = True

    return _pydantic_computed_field(
        property(_getter),
        return_type=return_type,
        description=description,
    )
