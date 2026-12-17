"""Configuration normalization tests; runnable without the native extension."""

import copy
import importlib.util
import os
import subprocess
import sys
import textwrap
from pathlib import Path
import unittest

from pydantic import BaseModel, RootModel, ValidationError
from dakota.spec.method import SamplingConfig, MultiStartConfig
from dakota.spec.model import NestedConfig, SingleConfig
from dakota.spec.variables import VariablesConfig

# Load this pure Python helper directly, avoiding dakota.study.__init__'s native
# imports. Production imports still use the ordinary package path.
_spec = importlib.util.spec_from_file_location(
    "study_validation_under_test",
    Path(__file__).resolve().parents[2] / "python/dakota/study/_validation.py",
)
_validation = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_validation)
normalize = _validation.normalize_factory_config

_signature_spec = importlib.util.spec_from_file_location(
    "study_signature_under_test",
    Path(__file__).resolve().parents[2] /
    "docs/user/_extensions/study_signature.py",
)
_study_signature = importlib.util.module_from_spec(_signature_spec)
_signature_spec.loader.exec_module(_study_signature)


class ConfigNormalizationTests(unittest.TestCase):
    def test_dict_kwargs_validate_once_and_instances_are_revalidated(self):
        from unittest.mock import patch

        data = {"samples": 10, "seed": 1234}
        before = copy.deepcopy(data)
        config = SamplingConfig.model_validate(data)
        expected = config.model_dump(mode="json", exclude_none=True)
        with patch.object(SamplingConfig, "model_validate",
                          wraps=SamplingConfig.model_validate) as validate:
            self.assertEqual(normalize(data, {}, "MethodFactory.sampling"), expected)
            self.assertEqual(validate.call_count, 1)
            self.assertEqual(normalize(None, data, "MethodFactory.sampling"), expected)
            self.assertEqual(validate.call_count, 2)
            # Instances are now revalidated to catch post-construction mutations.
            self.assertEqual(normalize(config, {}, "MethodFactory.sampling"), expected)
            self.assertEqual(validate.call_count, 3)
        self.assertEqual(data, before)

    def test_conflicts_and_wrong_types(self):
        for config in ({}, SamplingConfig(samples=10)):
            with self.assertRaisesRegex(TypeError, "pass config"):
                normalize(config, {"samples": 10}, "MethodFactory.sampling")
        for config in ([], False, "bad", SingleConfig(),
                       RootModel[list[int]]([1])):
            with self.subTest(config=config), self.assertRaisesRegex(TypeError, "SamplingConfig"):
                normalize(config, {}, "MethodFactory.sampling")

    def test_schema_errors_and_defaults(self):
        for data in ({"unknown": True}, {"samples": "not a number"}):
            with self.assertRaises(ValidationError):
                normalize(data, {}, "MethodFactory.sampling")
        # Injected dependencies replace input-file pointers in API mode, so
        # pointer-only selections are populated with the API sentinel.
        self.assertIn("sub_method_pointer",
                      normalize(None, {}, "ModelFactory.nested"))
        self.assertIn("sub_method",
                      normalize(None, {}, "MethodFactory.multi_start"))
        self.assertEqual(normalize(None, {}, "ModelFactory.simulation"),
                         SingleConfig().model_dump(mode="json", exclude_none=True))

    def test_every_factory_schema(self):
        from dakota.spec.interface import InterfaceConfig
        from dakota.spec.responses import ResponsesConfig
        from dakota.spec.method import DotBfgsConfig

        fixtures = [
            ("Study.variables", VariablesConfig, {"uniform_uncertain": {
                "count": 2, "lower_bounds": [0., 0.], "upper_bounds": [1., 1.]}}),
            ("Study.responses", ResponsesConfig, {
                "response_type": {"response_functions": {"count": 1}},
                "gradient_type": {"no_gradients": True},
                "hessian_type": {"no_hessians": True}}),
            ("Study.interface", InterfaceConfig, {"analysis_drivers": {
                "drivers": ["text_book"], "interface_type": {"fork": {}}}}),
            ("MethodFactory.sampling", SamplingConfig, {"samples": 10}),
            ("MethodFactory.dot_bfgs", DotBfgsConfig, {}),
            ("ModelFactory.simulation", SingleConfig, {}),
            ("ModelFactory.nested", NestedConfig, {"sub_method_pointer": {"pointer": "inner"}}),
            ("MethodFactory.multi_start", MultiStartConfig, {
                "sub_method": {"method_pointer": "inner"}, "starting_points": [0.5, 0.5]}),
        ]
        for name, schema, data in fixtures:
            with self.subTest(factory=name):
                config = schema.model_validate(data)
                expected = config.model_dump(mode="json", exclude_none=True)
                self.assertEqual(normalize(data, {}, name), expected)
                self.assertEqual(normalize(None, data, name), expected)
                self.assertEqual(normalize(config, {}, name), expected)

    def test_variable_internal_and_derived_values_are_preserved(self):
        # Originally this test patched VariablesConfig.model_validate with
        # side_effect=AssertionError("must not revalidate") to encode the old
        # trust-instances design (commit 45d5aca00, "Fix unit tests"). The
        # trust behavior was intentional at the time but is now changed: the
        # study build revalidates all instances to prevent SIGABRT from C++
        # computed-field code that assumes validated inputs. The assertions
        # below verify the new behaviour: revalidation produces the same dump
        # as the original, and computed values reflect the user-supplied data.
        for kind, fragment in [
            ("uniform_uncertain", {"count": 2, "lower_bounds": [0., 0.], "upper_bounds": [1., 1.]}),
            ("normal_uncertain", {"count": 2, "means": [0., 1.], "std_deviations": [1., 2.]}),
        ]:
            for initial in (None, [0.25, 0.75]):
                data = {kind: dict(fragment, initial_point=initial)}
                config = VariablesConfig.model_validate(data)
                before = config.model_dump(mode="json", exclude_none=True)
                with self.subTest(kind=kind, initial=initial):
                    # Revalidation now happens; result must equal the original dump.
                    result = normalize(config, {}, "Study.variables")
                    self.assertEqual(result, before)
                    # _computed_initial_point_user_provided is gone; replaced by
                    # PRESENCE_TRUE materialization on initial_point directly.
                    self.assertNotIn("_computed_initial_point_user_provided", result[kind])
                    self.assertIn("_computed_initial_point", result[kind])
                    self.assertEqual("initial_point" in result[kind], initial is not None)
                    if kind == "normal_uncertain":
                        self.assertIn("_computed_inferred_lower_bounds", result[kind])
                    self.assertEqual(normalize(data, {}, "Study.variables"), before)
                    self.assertEqual(config.model_dump(mode="json", exclude_none=True), before)
        # initial_point_user_provided was removed in step 7; it is now an
        # unknown field rejected by Pydantic (extras = "forbid").
        invalid = {"uniform_uncertain": {"count": 1, "lower_bounds": [0.0],
                    "upper_bounds": [1.0], "initial_point_user_provided": False}}
        with self.assertRaises(ValidationError):
            normalize(invalid, {}, "Study.variables")

    def test_legacy_method_validators_are_registered_and_instances_are_revalidated(self):
        from unittest.mock import patch

        config = SamplingConfig(samples=10)
        expected = config.model_dump(mode="json", exclude_none=True)
        # Instances are now revalidated; model_validate must be called once.
        with patch.object(SamplingConfig, "model_validate",
                          wraps=SamplingConfig.model_validate) as validate:
            self.assertEqual(_validation.validate_sampling_fragment(config), expected)
            self.assertEqual(validate.call_count, 1)
        self.assertTrue(callable(_validation.validate_vector_parameter_study_fragment))


    def test_bad_instance_rejected_before_computed_field_crash(self):
        """model_copy(update=…) can silently violate cross-field constraints.
        Without revalidation, passing such an instance to normalize would
        SIGABRT the process when C++ computed-field code indexes past the end
        of a list. This test runs the scenario in a subprocess so a regression
        (SIGABRT) fails the test without killing the test runner.
        """
        # Use the test runner's import path (build-tree python first, which has
        # the dakota_validation_cpp extension); the source tree has no extension.
        python_path = os.pathsep.join(p for p in sys.path if p)
        validation_path = str(
            Path(__file__).resolve().parents[2] / "python/dakota/study/_validation.py"
        )
        script = textwrap.dedent(f"""\
            import sys, importlib.util
            from dakota.spec.variables import VariablesConfig
            from pydantic import ValidationError
            spec = importlib.util.spec_from_file_location("_validation", {validation_path!r})
            mod = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(mod)
            # Build a VariablesConfig whose normal_uncertain has count=3 but only
            # 1-element means / std_deviations — a cross-field constraint violation.
            nu_data = {{"normal_uncertain": {{"count": 1, "means": [10.0], "std_deviations": [1.0]}}}}
            vc = VariablesConfig.model_validate(nu_data)
            bad_nu = vc.normal_uncertain.model_copy(update={{"count": 3}})
            bad_vc = vc.model_copy(update={{"normal_uncertain": bad_nu}})
            try:
                mod.normalize_factory_config(bad_vc, {{}}, "Study.variables")
                # Reached here: no error raised — unexpected.
                sys.exit(2)
            except ValidationError:
                # Clean ValidationError raised — expected.
                sys.exit(0)
        """)
        result = subprocess.run(
            [sys.executable, "-W", "ignore", "-c", script],
            capture_output=True, text=True, timeout=30,
            env={**os.environ, "PYTHONPATH": python_path},
        )
        self.assertEqual(
            result.returncode, 0,
            f"Expected ValidationError in subprocess (returncode 0), got "
            f"{result.returncode}. stderr: {result.stderr[:500]}"
        )

    def test_attribute_assignment_gives_fresh_computed_values(self):
        """An instance mutated via attribute assignment (which validate_assignment
        accepts field-by-field but does not re-run cross-model validators) must
        still produce correct computed values after normalize, because normalize
        revalidates the whole instance from its current field values.
        """
        nu_data = {"normal_uncertain": {"count": 1, "means": [10.0], "std_deviations": [1.0]}}
        vc = VariablesConfig.model_validate(nu_data)
        original_result = normalize(vc, {}, "Study.variables")
        self.assertEqual(original_result["normal_uncertain"]["_computed_initial_point"], [10.0])

        # Assign a new (still valid) means value via attribute access.
        vc.normal_uncertain.means = [20.0]

        result = normalize(vc, {}, "Study.variables")
        # Computed initial point must reflect the new means, not the old ones.
        self.assertEqual(result["normal_uncertain"]["_computed_initial_point"], [20.0])
        self.assertNotEqual(result, original_result)


class StudySignatureDocumentationTests(unittest.TestCase):
    def test_bound_self_and_private_module_are_hidden(self):
        result = _study_signature.normalize_study_signature(
            None, "method", "dakota.study.Study.interface", None, None,
            "(self: dakota.study._study.Study, config: object = None, **kwargs)",
            "dakota.study._study.Interface")
        self.assertEqual(
            result,
            ("(config: object = None, **kwargs)", "dakota.study.Interface"))

    def test_non_study_signatures_are_unchanged(self):
        self.assertIsNone(_study_signature.normalize_study_signature(
            None, "method", "dakota.spec.Model.method", None, None,
            "(self: dakota.spec.Model)", "dakota.spec.Result"))

    def test_classes_keep_first_parameter_but_use_public_types(self):
        result = _study_signature.normalize_study_signature(
            None, "class", "dakota.study.Wrapper", None, None,
            "(value: dakota.study._study.Model)",
            "dakota.study._study.Wrapper")
        self.assertEqual(
            result,
            ("(value: dakota.study.Model)", "dakota.study.Wrapper"))


if __name__ == "__main__":
    unittest.main()
