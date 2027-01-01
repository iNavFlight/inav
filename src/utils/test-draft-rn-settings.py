"""Run with python3 src/utils/test-draft-rn-settings.py (requires Ruby and Git)."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


SCRIPT = Path(__file__).with_name("draft_rn_settings.rb").resolve()


class ReleaseNotesTest(unittest.TestCase):
    def test_reports_changes_to_existing_items_not_table_names(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            repo = root / "repo"
            repo.mkdir()
            settings = repo / "src" / "main" / "fc" / "settings.yaml"
            settings.parent.mkdir(parents=True)

            def git(*args):
                return subprocess.check_output(["git", *args], cwd=repo, text=True)

            git("init", "-q")
            git("config", "user.name", "Test")
            git("config", "user.email", "test@example.invalid")

            def commit(members):
                # JSON is also valid YAML and avoids a Python YAML dependency.
                settings.write_text(json.dumps({
                    "tables": [{"name": "theme_values", "values": ["light", "dark"]}],
                    "groups": [{"members": members}],
                }), encoding="utf-8")
                git("add", str(settings))
                git("commit", "-qm", "fixture")
                return git("rev-parse", "HEAD").strip()

            old = commit([
                {"name": "text", "description": "Old description"},
                {"name": "count", "default_value": 1},
                {"name": "unchanged", "description": "Same"},
                {"name": "removed", "description": "Removed"},
            ])
            new = commit([
                {"name": "text", "description": "New description"},
                {"name": "count", "default_value": 2},
                {"name": "unchanged", "description": "Same"},
                {"name": "added", "description": "Added"},
            ])

            env = dict(os.environ, TMPDIR=tmp)
            ruby = os.environ.get("RUBY") or shutil.which("ruby")
            self.assertIsNotNone(ruby, "Ruby is required for this test")
            result = subprocess.run(
                [ruby, str(SCRIPT), "-b", str(repo), "-f", old, "-t", new],
                text=True, capture_output=True, env=env, check=True,
            )
            changed = result.stdout.split("## Changed Items", 1)[1]
            self.assertIn("| count | Default:  2 |", changed)
            self.assertIn("| text | New description |", changed)
            self.assertNotIn("| unchanged |", changed)
            self.assertNotIn("| added |", changed)
            self.assertNotIn("| removed |", changed)
            self.assertIn("| added | Added |", result.stdout)
            self.assertIn("| removed |  |", result.stdout)


if __name__ == "__main__":
    unittest.main()
