"""Exercise the cleanup script's command-line age validation without GitHub."""
import importlib.util
import io
from pathlib import Path
import unittest
from contextlib import redirect_stderr
from unittest.mock import patch

SPEC = importlib.util.spec_from_file_location(
    "cleanup_old_pr_test_builds",
    Path(__file__).with_name("cleanup-old-pr-test-builds.py"),
)
cleanup = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(cleanup)


class AgeArgumentTests(unittest.TestCase):
    def test_negative_age_rejected_before_any_gh_calls(self):
        with patch("sys.argv", ["cleanup", "--older-than", "-1"]), \
                patch.object(cleanup.subprocess, "run",
                             side_effect=AssertionError("Unexpected gh invocation")) as run, \
                redirect_stderr(io.StringIO()) as stderr:
            with self.assertRaises(SystemExit) as exc:
                cleanup.main()
        self.assertEqual(exc.exception.code, 2)
        self.assertIn("non-negative", stderr.getvalue())
        run.assert_not_called()

    def test_valid_ages(self):
        for days in ("0", "14"):
            with self.subTest(days=days):
                with patch("sys.argv", ["cleanup", "--older-than", days]):
                    self.assertEqual(cleanup.parse_args().older_than, int(days))

    def test_omitted_age(self):
        with patch("sys.argv", ["cleanup"]):
            self.assertIsNone(cleanup.parse_args().older_than)


if __name__ == "__main__":
    unittest.main()
