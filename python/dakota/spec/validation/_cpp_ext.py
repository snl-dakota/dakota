"""Lazy loader for the dakota_validation_cpp C++ extension.

This module provides a single entry point for accessing the C++ extension,
loading it on first use rather than at import time. This allows the Pydantic
models and JSON schema generation to work without the extension (e.g., for
building documentation or the C++ input parser), while still failing clearly
if validation or computed fields are actually executed.
"""

_module = None
_attempted = False


def cpp():
    """Return the C++ extension module, loading it lazily on first call.

    Raises:
        ImportError: If the extension is not installed, with a clear message
            explaining how to build it.
    """
    global _module, _attempted
    if not _attempted:
        _attempted = True
        try:
            from . import dakota_validation_cpp as _m
            _module = _m
        except ImportError:
            pass
    if _module is None:
        raise ImportError(
            "dakota_validation_cpp is required to validate Dakota inputs "
            "(build with BUILD_PYTHON_BINDINGS=ON)"
        )
    return _module
