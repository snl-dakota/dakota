#!/usr/bin/env python3
"""Generate variables_fixture.json from a corpus of dakota_parser --json output files.

Usage:
    python make_variables_fixture.py --corpus <dir> --parser <dakota_parser_exe>
    python make_variables_fixture.py --corpus /projects/source/test \
        --parser /projects/build/packages/dakota_parser/dakota_parser/dakota_parser

The script produces a JSON array of five complete documents:

  Document 1 (full): One document from the corpus whose variables block covers
      all 35 variable sub-kinds.  Five sub-kinds absent from the corpus
      (discrete_design_set.string, discrete_state_set.string,
      discrete_uncertain_set.string, histogram_point_uncertain.integer,
      histogram_point_uncertain.string) are added as synthetic blocks.
      All available optional fields (bounds, interval_probabilities,
      set_probabilities, etc.) are present, but no user descriptors or
      initial_point/initial_state are set.

  Document 2 (stripped): The same document with every removable optional field
      stripped.  Specifically, the following fields are removed wherever possible:
        - lower_bounds / upper_bounds for continuous_design, discrete_design_range,
          continuous_state, discrete_state_range, normal_uncertain, lognormal_uncertain
          (all bounds-optional kinds; bounds-required kinds keep them)
        - interval_probabilities for continuous_interval_uncertain,
          discrete_interval_uncertain
        - set_probabilities for discrete_uncertain_set.*
        - initial_point / initial_state / descriptors / elements_per_variable /
          pairs_per_variable / categorical / adjacency_matrix / scale_types / scales
          wherever present and optional
      Not removed (required or needed for validation):
        - lower_bounds / upper_bounds for uniform_uncertain, loguniform_uncertain,
          triangular_uncertain, beta_uncertain, continuous_interval_uncertain,
          discrete_interval_uncertain (required by schema)

  Document 3 (lower-bounds only): A smaller document containing only the six
      bounds-optional variable kinds (continuous_design, discrete_design_range,
      normal_uncertain, lognormal_uncertain, continuous_state, discrete_state_range),
      each with only lower_bounds set (no upper_bounds).  Exercises the branches in
      computed-default logic where the upper bound defaults to +inf / +max.

  Document 4 (upper-bounds only): Same six kinds, each with only upper_bounds set
      (no lower_bounds).  Exercises the branches where the lower bound defaults to
      -inf / -max / 0 (lognormal natural lower).

  Document 5 (user initial_point + descriptors): Document 1 augmented so that
      every kind has a user ``descriptors`` list (unique names across all kinds) and
      a user ``initial_point`` or ``initial_state`` where the schema allows it.
      All initial_point/state values are within effective bounds (out-of-bounds
      values are rejected with a ValidationError; they are no longer clamped).
      In-bounds values are midpoints of [lb, ub] for the previously-clamped kinds:
        - continuous_design, continuous_state: 15.0 (bounds [10, 20])
        - discrete_design_range, discrete_state_range: 2 (bounds [-3, 7])
        - continuous_interval_uncertain: 3.5 (inferred bounds [2, 8])
        - discrete_interval_uncertain: 4 (inferred bounds [2, 8])
        - uniform_uncertain: 250.0 (bounds [200, 300])
        - loguniform_uncertain: 1.0 (bounds [0.1, 10])
        - triangular_uncertain, beta_uncertain: 0.0 (bounds [-2, 2])
      For other distributions (exponential, gamma, gumbel, frechet, weibull,
      normal, lognormal, poisson, binomial, negative_binomial, geometric,
      hypergeometric, histogram_bin): initial_point is a reasonable in-range value.
      For set/point kinds (discrete_*_set, histogram_point_uncertain.*,
      discrete_uncertain_set.*): initial_point/state is a valid element/abscissa.
      Kinds that do NOT accept initial_point/initial_state: none (all 35 sub-kinds
      accept one of these fields).

Together the five documents cover:
  - All 35 variable sub-kinds (Documents 1, 2, 5)
  - Computed defaults for all removable optional fields (Document 2)
  - Single-bound branches for bounds-optional kinds (Documents 3 and 4)
  - User-supplied descriptors and initial_point/state within effective bounds
    for all 35 sub-kinds (Document 5)
"""
import argparse
import copy
import json
import os
import subprocess
import sys
import tempfile
from typing import Dict, FrozenSet, List, Optional, Set, Tuple

# ---------------------------------------------------------------------------
# Constants
# ---------------------------------------------------------------------------

CONTAINER_TYPES: FrozenSet[str] = frozenset({
    "discrete_design_set",
    "discrete_state_set",
    "discrete_uncertain_set",
    "histogram_point_uncertain",
})

NON_KIND_FIELDS: FrozenSet[str] = frozenset({
    "id_variables",
    "active",
    "domain",
    "uncertain_correlation_matrix",
    "linear_inequality_constraint_matrix",
    "linear_inequality_lower_bounds",
    "linear_inequality_upper_bounds",
    "linear_inequality_scale_types",
    "linear_inequality_scales",
    "linear_equality_constraint_matrix",
    "linear_equality_targets",
    "linear_equality_scale_types",
    "linear_equality_scales",
})

# Optional user fields per kind that are stripped in Document 2.
# Key: field name (str) or (container_name, sub_name) tuple for nested kinds.
# Value: list of optional field names to remove.
# Fields NOT listed here are either required or deliberately kept.
_OPTIONAL_TO_STRIP: Dict = {
    "continuous_design": [
        "lower_bounds", "upper_bounds", "initial_point",
        "descriptors", "scale_types", "scales",
    ],
    "discrete_design_range": [
        "lower_bounds", "upper_bounds", "initial_point", "descriptors",
    ],
    ("discrete_design_set", "integer"): [
        "initial_point", "descriptors", "elements_per_variable", "categorical",
    ],
    ("discrete_design_set", "real"): [
        "initial_point", "descriptors", "elements_per_variable", "categorical",
    ],
    ("discrete_design_set", "string"): [
        "initial_point", "descriptors", "elements_per_variable", "adjacency_matrix",
    ],
    # uniform/loguniform/triangular/beta/interval: bounds REQUIRED, only strip these:
    "uniform_uncertain": ["initial_point", "descriptors"],
    "loguniform_uncertain": ["initial_point", "descriptors"],
    "triangular_uncertain": ["initial_point", "descriptors"],
    "beta_uncertain": ["initial_point", "descriptors"],
    "normal_uncertain": [
        "lower_bounds", "upper_bounds", "initial_point", "descriptors",
    ],
    "lognormal_uncertain": [
        "lower_bounds", "upper_bounds", "initial_point", "descriptors",
    ],
    "exponential_uncertain": ["initial_point", "descriptors"],
    "gamma_uncertain": ["initial_point", "descriptors"],
    "gumbel_uncertain": ["initial_point", "descriptors"],
    "frechet_uncertain": ["initial_point", "descriptors"],
    "weibull_uncertain": ["initial_point", "descriptors"],
    "histogram_bin_uncertain": [
        "initial_point", "descriptors", "pairs_per_variable",
    ],
    "poisson_uncertain": ["initial_point", "descriptors"],
    "binomial_uncertain": ["initial_point", "descriptors"],
    "negative_binomial_uncertain": ["initial_point", "descriptors"],
    "geometric_uncertain": ["initial_point", "descriptors"],
    "hypergeometric_uncertain": ["initial_point", "descriptors"],
    ("histogram_point_uncertain", "integer"): [
        "initial_point", "descriptors", "pairs_per_variable",
    ],
    ("histogram_point_uncertain", "real"): [
        "initial_point", "descriptors", "pairs_per_variable",
    ],
    ("histogram_point_uncertain", "string"): [
        "initial_point", "descriptors", "pairs_per_variable",
    ],
    # interval: bounds REQUIRED; strip everything else
    "continuous_interval_uncertain": [
        "initial_point", "descriptors", "interval_probabilities", "num_intervals",
    ],
    "discrete_interval_uncertain": [
        "initial_point", "descriptors", "interval_probabilities", "num_intervals",
    ],
    ("discrete_uncertain_set", "integer"): [
        "initial_point", "descriptors", "elements_per_variable",
        "set_probabilities", "categorical",
    ],
    ("discrete_uncertain_set", "real"): [
        "initial_point", "descriptors", "elements_per_variable",
        "set_probabilities", "categorical",
    ],
    ("discrete_uncertain_set", "string"): [
        "initial_point", "descriptors", "elements_per_variable", "set_probabilities",
    ],
    "continuous_state": [
        "lower_bounds", "upper_bounds", "initial_state", "descriptors",
    ],
    "discrete_state_range": [
        "lower_bounds", "upper_bounds", "initial_state", "descriptors",
    ],
    ("discrete_state_set", "integer"): [
        "initial_state", "descriptors", "elements_per_variable", "categorical",
    ],
    ("discrete_state_set", "real"): [
        "initial_state", "descriptors", "elements_per_variable", "categorical",
    ],
    ("discrete_state_set", "string"): [
        "initial_state", "descriptors", "elements_per_variable",
    ],
}

# Minimal synthetic sub-kind blocks for sub-kinds absent from the corpus.
_SYNTHETIC_BLOCKS: Dict[Tuple[str, str], dict] = {
    ("discrete_design_set", "string"): {
        "count": 1,
        "elements": ["aaa", "bbb", "ccc"],
    },
    ("discrete_state_set", "string"): {
        "count": 1,
        "elements": ["aaa", "bbb", "ccc"],
    },
    ("discrete_uncertain_set", "string"): {
        "count": 1,
        "elements": ["low", "med", "top"],
        "set_probabilities": [0.3, 0.4, 0.3],
    },
    ("histogram_point_uncertain", "integer"): {
        "count": 1,
        "abscissas": [1, 2, 3],
        "counts": [1.0, 1.0, 1.0],
    },
    ("histogram_point_uncertain", "string"): {
        "count": 1,
        "abscissas": ["low", "med", "top"],
        "counts": [1.0, 1.0, 1.0],
    },
}

# Variables block for Document 3 (lower-bounds only for bounds-optional kinds).
_LOWER_ONLY_VBLOCK: dict = {
    "continuous_design": {"count": 1, "lower_bounds": [0.0]},
    "discrete_design_range": {"count": 1, "lower_bounds": [1]},
    "normal_uncertain": {
        "count": 1,
        "means": [0.0],
        "std_deviations": [1.0],
        "lower_bounds": [-5.0],
    },
    "lognormal_uncertain": {
        "count": 1,
        "parameters": {"option_1": {"means": [1.0], "std_deviations": [0.5]}},
        "lower_bounds": [0.0],
    },
    "continuous_state": {"count": 1, "lower_bounds": [0.0]},
    "discrete_state_range": {"count": 1, "lower_bounds": [0]},
}

# Variables block for Document 4 (upper-bounds only for bounds-optional kinds).
_UPPER_ONLY_VBLOCK: dict = {
    "continuous_design": {"count": 1, "upper_bounds": [1.0]},
    "discrete_design_range": {"count": 1, "upper_bounds": [10]},
    "normal_uncertain": {
        "count": 1,
        "means": [0.0],
        "std_deviations": [1.0],
        "upper_bounds": [5.0],
    },
    "lognormal_uncertain": {
        "count": 1,
        "parameters": {"option_1": {"means": [1.0], "std_deviations": [0.5]}},
        "upper_bounds": [10.0],
    },
    "continuous_state": {"count": 1, "upper_bounds": [1.0]},
    "discrete_state_range": {"count": 1, "upper_bounds": [10]},
}

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------


def _kinds_in_block(vblock: dict) -> Set[str]:
    """Return the set of variable sub-kind keys present in a variables block."""
    kinds: Set[str] = set()
    for k, v in vblock.items():
        if k in NON_KIND_FIELDS:
            continue
        if k in CONTAINER_TYPES and isinstance(v, dict):
            for sk in v:
                kinds.add(f"{k}.{sk}")
        else:
            kinds.add(k)
    return kinds


def _parse_in_file(parser: str, in_file: str) -> Optional[dict]:
    result = subprocess.run(
        [parser, "--json", "--no-computed", in_file],
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        return None
    try:
        return json.loads(result.stdout)
    except json.JSONDecodeError:
        return None


def _verify_document(parser: str, doc: dict) -> Tuple[bool, str]:
    """Return (ok, stderr) for running dakota_parser on doc."""
    with tempfile.NamedTemporaryFile(
        mode="w", suffix=".json", delete=False
    ) as tmp:
        tmp_path = tmp.name
        json.dump(doc, tmp)
    try:
        result = subprocess.run([parser, tmp_path], capture_output=True, text=True)
        return result.returncode == 0, result.stderr[:300]
    finally:
        os.unlink(tmp_path)


def _strip_optional(vblock: dict) -> Tuple[dict, Dict[str, List[str]]]:
    """Return (stripped_vblock, {kind: [removed_fields]})."""
    out: dict = {}
    removed: Dict[str, List[str]] = {}
    for field, data in vblock.items():
        if field in CONTAINER_TYPES and isinstance(data, dict):
            out[field] = {}
            for sub, sub_data in data.items():
                strip_list = _OPTIONAL_TO_STRIP.get((field, sub), [])
                out[field][sub] = {k: v for k, v in sub_data.items() if k not in strip_list}
                rm = [k for k in strip_list if k in sub_data]
                if rm:
                    removed[f"{field}.{sub}"] = rm
        else:
            strip_list = _OPTIONAL_TO_STRIP.get(field, [])
            out[field] = {k: v for k, v in data.items() if k not in strip_list}
            rm = [k for k in strip_list if k in data]
            if rm:
                removed[field] = rm
    return out, removed


def _build_doc5(doc1: dict) -> dict:
    """Return Document 5: doc1 with user descriptors and initial_point/state added.

    Every kind gets a unique ``descriptors`` entry.  Every kind that accepts an
    ``initial_point`` or ``initial_state`` gets one.  All values are within
    effective bounds (out-of-bounds values are now rejected with a ValidationError
    instead of being silently clamped).

    In-bounds values are chosen as midpoints of [lb, ub] for each kind, using
    the bounds present in doc1 (which is derived from the best corpus document).
    """
    doc = copy.deepcopy(doc1)
    v = doc["variables"][0]

    def _aug(block: dict, desc: str, ip_key: str, ip_val) -> None:
        block["descriptors"] = [desc]
        if ip_val is not None:
            block[ip_key] = ip_val

    # --- Simple (non-container) kinds ---
    # Previously-clamped kinds: initial value now within bounds (midpoint of [lb, ub])
    _aug(v["continuous_design"], "my_cd", "initial_point", [15.0])      # bounds [10,20]
    _aug(v["discrete_design_range"], "my_ddr", "initial_point", [2])    # bounds [-3,7]
    _aug(v["continuous_state"], "my_cs", "initial_state", [15.0])       # bounds [10,20]
    _aug(v["discrete_state_range"], "my_dsr", "initial_state", [2])     # bounds [-3,7]
    _aug(v["continuous_interval_uncertain"], "my_ciu", "initial_point", [3.5])  # inferred [2,8]
    _aug(v["discrete_interval_uncertain"], "my_diu", "initial_point", [4])      # inferred [2,8]
    _aug(v["uniform_uncertain"], "my_uu", "initial_point", [250.0])     # bounds [200,300]
    _aug(v["loguniform_uncertain"], "my_luu", "initial_point", [1.0])   # bounds [0.1,10]
    _aug(v["triangular_uncertain"], "my_tu", "initial_point", [0.0])    # bounds [-2,2]
    _aug(v["beta_uncertain"], "my_bu", "initial_point", [0.0])          # bounds [-2,2]
    # Pass-through kinds: reasonable in-range initial_point
    _aug(v["normal_uncertain"], "my_nu", "initial_point", [70.0])
    _aug(v["lognormal_uncertain"], "my_lnu", "initial_point", [1.5])
    _aug(v["exponential_uncertain"], "my_eu", "initial_point", [2.0])
    _aug(v["gamma_uncertain"], "my_gu", "initial_point", [5.0])
    _aug(v["gumbel_uncertain"], "my_gbu", "initial_point", [1.0])
    _aug(v["frechet_uncertain"], "my_fu", "initial_point", [3.0])
    _aug(v["weibull_uncertain"], "my_wu", "initial_point", [200.0])
    _aug(v["histogram_bin_uncertain"], "my_hbu", "initial_point", [7.0])
    _aug(v["poisson_uncertain"], "my_pu", "initial_point", [1])
    _aug(v["binomial_uncertain"], "my_binu", "initial_point", [3])
    _aug(v["negative_binomial_uncertain"], "my_nbu", "initial_point", [10])  # lb = num_trials = 10
    _aug(v["geometric_uncertain"], "my_geu", "initial_point", [1])
    _aug(v["hypergeometric_uncertain"], "my_hgu", "initial_point", [2])

    # --- Container kinds: initial_point/state must be a valid element/abscissa ---
    v["discrete_design_set"]["integer"].update(
        {"descriptors": ["my_ddsi"], "initial_point": [4]}
    )
    v["discrete_design_set"]["real"].update(
        {"descriptors": ["my_ddsr"], "initial_point": [40.0]}
    )
    v["discrete_design_set"]["string"].update(
        {"descriptors": ["my_ddss"], "initial_point": ["bbb"]}
    )
    v["discrete_state_set"]["integer"].update(
        {"descriptors": ["my_dssi"], "initial_state": [4]}
    )
    v["discrete_state_set"]["real"].update(
        {"descriptors": ["my_dssr"], "initial_state": [40.0]}
    )
    v["discrete_state_set"]["string"].update(
        {"descriptors": ["my_dsss"], "initial_state": ["bbb"]}
    )
    v["discrete_uncertain_set"]["integer"].update(
        {"descriptors": ["my_dusi"], "initial_point": [4]}
    )
    v["discrete_uncertain_set"]["real"].update(
        {"descriptors": ["my_dusr"], "initial_point": [5.2]}
    )
    v["discrete_uncertain_set"]["string"].update(
        {"descriptors": ["my_duss"], "initial_point": ["med"]}
    )
    v["histogram_point_uncertain"]["integer"].update(
        {"descriptors": ["my_hpui"], "initial_point": [2]}
    )
    v["histogram_point_uncertain"]["real"].update(
        {"descriptors": ["my_hpur"], "initial_point": [4.0]}
    )
    v["histogram_point_uncertain"]["string"].update(
        {"descriptors": ["my_hpus"], "initial_point": ["med"]}
    )
    return doc


# ---------------------------------------------------------------------------
# Main logic
# ---------------------------------------------------------------------------


def build_fixture(corpus_dir: str, parser: str) -> List[dict]:
    """Scan *corpus_dir*, build and return the five-document fixture list."""
    # Phase 1: find the best-covering document
    best_doc: Optional[dict] = None
    best_kinds: Set[str] = set()

    for fname in sorted(os.listdir(corpus_dir)):
        if not fname.endswith(".in"):
            continue
        doc = _parse_in_file(parser, os.path.join(corpus_dir, fname))
        if doc is None:
            continue
        for vblock in doc.get("variables", []):
            kinds = _kinds_in_block(vblock)
            if len(kinds) > len(best_kinds):
                best_kinds = kinds
                best_doc = doc

    if best_doc is None:
        raise RuntimeError(
            f"No parseable *.in files found in {corpus_dir!r}."
        )

    # Phase 2: augment with any missing sub-kinds
    vblock = best_doc["variables"][0]
    for (container, sub_kind), synthetic in _SYNTHETIC_BLOCKS.items():
        kind_key = f"{container}.{sub_kind}"
        if kind_key not in best_kinds:
            if container not in vblock:
                vblock[container] = {}
            if sub_kind not in vblock[container]:
                vblock[container][sub_kind] = synthetic
                best_kinds.add(kind_key)
                print(f"  Added synthetic {kind_key}")

    # Phase 3: verify Document 1
    ok, err = _verify_document(parser, best_doc)
    if not ok:
        raise RuntimeError(f"Document 1 (full) failed parser validation: {err}")

    print(f"Document 1 (full): {len(best_kinds)} variable sub-kinds")

    # Phase 4: Document 2 — stripped optional fields
    v_stripped, strip_summary = _strip_optional(copy.deepcopy(vblock))
    doc2 = {**{k: v for k, v in best_doc.items() if k != "variables"},
            "variables": [v_stripped]}
    ok, err = _verify_document(parser, doc2)
    if not ok:
        raise RuntimeError(f"Document 2 (stripped) failed parser validation: {err}")

    total_stripped = sum(len(v) for v in strip_summary.values())
    print(
        f"Document 2 (stripped): {total_stripped} optional fields removed across "
        f"{len(strip_summary)} kinds"
    )
    for kind, fields in sorted(strip_summary.items()):
        print(f"    {kind}: removed {fields}")

    # Phase 5: Document 3 — lower-bounds only
    skeleton = {k: v for k, v in best_doc.items() if k != "variables"}
    doc3 = {**skeleton, "variables": [copy.deepcopy(_LOWER_ONLY_VBLOCK)]}
    ok, err = _verify_document(parser, doc3)
    if not ok:
        raise RuntimeError(f"Document 3 (lower-only) failed parser validation: {err}")
    print(
        f"Document 3 (lower-bounds only): "
        f"{len(_LOWER_ONLY_VBLOCK)} bounds-optional kinds"
    )

    # Phase 6: Document 4 — upper-bounds only
    doc4 = {**skeleton, "variables": [copy.deepcopy(_UPPER_ONLY_VBLOCK)]}
    ok, err = _verify_document(parser, doc4)
    if not ok:
        raise RuntimeError(f"Document 4 (upper-only) failed parser validation: {err}")
    print(
        f"Document 4 (upper-bounds only): "
        f"{len(_UPPER_ONLY_VBLOCK)} bounds-optional kinds"
    )

    # Phase 7: Document 5 — user descriptors + initial_point/state (all within bounds)
    doc5 = _build_doc5(best_doc)
    ok, err = _verify_document(parser, doc5)
    if not ok:
        raise RuntimeError(f"Document 5 (user IP + descriptors) failed parser validation: {err}")
    print(
        "Document 5 (user initial_point + descriptors): "
        "all 35 sub-kinds with descriptors and initial_point/state within effective bounds"
    )

    return [best_doc, doc2, doc3, doc4, doc5]


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--corpus",
        required=True,
        help="Directory of *.in Dakota input files (e.g. /projects/source/test)",
    )
    ap.add_argument(
        "--parser",
        required=True,
        help="Path to the dakota_parser binary",
    )
    args = ap.parse_args()

    if not os.path.isdir(args.corpus):
        print(f"Error: corpus directory not found: {args.corpus}", file=sys.stderr)
        sys.exit(1)
    if not os.path.isfile(args.parser):
        print(f"Error: parser binary not found: {args.parser}", file=sys.stderr)
        sys.exit(1)

    print(f"Scanning corpus: {args.corpus}")
    fixture = build_fixture(args.corpus, args.parser)

    out_path = os.path.join(os.path.dirname(__file__), "variables_fixture.json")
    with open(out_path, "w") as fh:
        json.dump(fixture, fh, indent=2)
    print(f"\nWrote {len(fixture)} document(s) to {out_path}")
    print(f"Fixture size: {os.path.getsize(out_path) // 1024} KB")


if __name__ == "__main__":
    main()
