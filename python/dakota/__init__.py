"""
The dakota package collects various Dakota-related Python functionality.
"""

__author__ = "J. Adam Stephens"
__copyright__ = "Copyright 2014-2025 National Technology & Engineering Solutions of Sandia, LLC (NTESS)"
__license__ = "GNU Lesser General Public License"

try:
    from dakota.version import version as __version__
except ImportError:
    __version__ = "unknown"
