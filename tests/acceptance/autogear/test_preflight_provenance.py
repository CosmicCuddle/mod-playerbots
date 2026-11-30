"""Acceptance provenance (CS01 #80 7276118491; CS02 #52 7275794697): exact five-component tuple, strict grammar,
untracked files count as dirty, unlisted modules refused. Real temporary git repositories; no network."""
import subprocess
import tempfile
import unittest
from pathlib import Path

from preflight import git_head, parse_expected_tuple, tuple_report

REQUIRED_COMPONENTS = ("core", "mod-playerbots", "mod-individual-progression", "mod-character-services",
                       "mod-naxxramas-core")

SHA = "a" * 40
FULL = [f"{name}={SHA}" for name in REQUIRED_COMPONENTS]


def git(path, *args):
    subprocess.run(["git", "-C", str(path), *args], check=True, capture_output=True)


def repo(path):
    path.mkdir(parents=True, exist_ok=True)
    git(path, "init", "-q")
    git(path, "config", "user.email", "fixture@example.invalid")
    git(path, "config", "user.name", "fixture")
    (path / "README").write_text("x")
    git(path, "add", "README")
    git(path, "commit", "-qm", "init")
    return subprocess.run(["git", "-C", str(path), "rev-parse", "HEAD"], capture_output=True, text=True,
                          check=True).stdout.strip()


class TupleGrammarTest(unittest.TestCase):
    def test_exactly_five_components(self):
        self.assertEqual(set(parse_expected_tuple(FULL)), set(REQUIRED_COMPONENTS))
        for bad in (FULL[:1], FULL[:4], FULL + [f"mod-extra={SHA}"], FULL[:4] + [f"mod-extra={SHA}"]):
            with self.subTest(n=len(bad)), self.assertRaises(ValueError):
                parse_expected_tuple(bad)

    def test_fullmatch_grammar(self):
        for item in (f"core={SHA}\n", f"core\n={SHA}", f"core={SHA.upper()}", f"core= {SHA}", f"Core={SHA}",
                     f"core={SHA}0", f"-core={SHA}"):
            with self.subTest(item=repr(item)), self.assertRaises(ValueError):
                parse_expected_tuple([item] + FULL[1:])
        # A name whose prefix is valid is refused by the grammar itself, not only by the component-set check.
        for item in (f"core.x={SHA}", f"core x={SHA}", f"mod-playerbots/={SHA}"):
            with self.subTest(item=item), self.assertRaisesRegex(ValueError, "unique name="):
                parse_expected_tuple([item] + FULL[1:])

    def test_empty_stays_empty_for_the_missing_tuple_problem(self):
        self.assertEqual(parse_expected_tuple(None), {})


class CheckoutProvenanceTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.core = Path(self.tmp.name) / "core"
        self.shas = {"core": repo(self.core)}
        (self.core / ".gitignore").write_text("")
        for module in REQUIRED_COMPONENTS[1:]:
            self.shas[module] = repo(self.core / "modules" / module)
        git(self.core, "add", "-A")  # registers module roots as gitlinks, like a real composed tree
        git(self.core, "commit", "-qm", "modules")
        self.shas["core"] = subprocess.run(["git", "-C", str(self.core), "rev-parse", "HEAD"], capture_output=True,
                                           text=True, check=True).stdout.strip()

    def tearDown(self):
        self.tmp.cleanup()

    def report(self):
        return tuple_report(self.core, dict(self.shas))[1]

    def test_clean_five_repo_layout_passes(self):
        self.assertEqual(self.report(), [])

    def test_untracked_core_source_is_dirty(self):
        (self.core / "Injected.cpp").write_text("int x;")
        self.assertTrue(any(p.startswith("core:") for p in self.report()))
        self.assertTrue(git_head(self.core)[1])

    def test_untracked_file_inside_a_module_is_dirty(self):
        (self.core / "modules" / "mod-playerbots" / "Injected.cpp").write_text("int x;")
        self.assertTrue(any(p.startswith("mod-playerbots:") for p in self.report()))

    def test_unlisted_module_directory_is_refused(self):
        repo(self.core / "modules" / "mod-unlisted")
        problems = self.report()
        self.assertIn("modules/mod-unlisted: module not in the acceptance tuple", problems)

    def test_untracked_file_directly_under_modules_is_dirty(self):
        (self.core / "modules" / "stray.cmake").write_text("x")
        self.assertTrue(any(p.startswith("core:") for p in self.report()))

    def hidden_state(self, setup):
        with tempfile.TemporaryDirectory() as d:
            core = Path(d) / "core"
            repo(core)
            (core / "tracked").write_text("a")
            git(core, "add", "tracked")
            git(core, "commit", "-qm", "t")
            setup(core)
            return git_head(core)[1]

    def test_hidden_local_state_is_dirty(self):
        """CS02 #52 7277491341: skip-worktree, assume-unchanged, info/exclude, core.excludesFile."""
        def flag(option):
            def setup(core):
                git(core, "update-index", option, "tracked")
                (core / "tracked").write_text("changed")
            return setup

        def info_exclude(core):
            (core / ".git" / "info").mkdir(exist_ok=True)
            (core / ".git" / "info" / "exclude").write_text("hidden.c\n")
            (core / "hidden.c").write_text("x")

        def excludes_file(core):
            (core.parent / "global-ignore").write_text("hidden.c\n")
            git(core, "config", "core.excludesFile", str(core.parent / "global-ignore"))
            (core / "hidden.c").write_text("x")

        for name, setup in (("skip-worktree", flag("--skip-worktree")),
                            ("assume-unchanged", flag("--assume-unchanged")),
                            ("info/exclude", info_exclude), ("core.excludesFile", excludes_file)):
            with self.subTest(name):
                self.assertTrue(self.hidden_state(setup))

    def test_untracked_nested_gitignore_is_dirty(self):
        """CS02 #4: an untracked sub/.gitignore with `*` hides itself and sub/evil.cpp."""
        def nested(core):
            (core / "sub").mkdir()
            (core / "sub" / ".gitignore").write_text("*\n")
            (core / "sub" / "evil.cpp").write_text("x")
        self.assertTrue(self.hidden_state(nested))

        def root_level(core):
            (core / ".gitignore").write_text("*\n")
        self.assertTrue(self.hidden_state(root_level))

        def committed(core):
            (core / "sub").mkdir()
            (core / "sub" / ".gitignore").write_text("*.o\n")
            git(core, "add", "sub/.gitignore")
            git(core, "commit", "-qm", "ignore")
            (core / "sub" / "out.o").write_text("x")
        self.assertFalse(self.hidden_state(committed))

    def test_flags_or_exclude_rules_alone_are_flagged_or_clean_as_intended(self):
        # A flag without an edit still hides future edits: dirty. Exclude rules that hide nothing: clean.
        self.assertTrue(self.hidden_state(lambda c: git(c, "update-index", "--skip-worktree", "tracked")))
        def harmless(core):
            (core / ".git" / "info").mkdir(exist_ok=True)
            (core / ".git" / "info" / "exclude").write_text("*.swp\n")
        self.assertFalse(self.hidden_state(harmless))

    def test_ignored_files_stay_clean(self):
        (self.core / ".gitignore").write_text("build/\n")
        git(self.core, "add", ".gitignore")
        git(self.core, "commit", "-qm", "ignore")
        self.shas["core"] = subprocess.run(["git", "-C", str(self.core), "rev-parse", "HEAD"], capture_output=True,
                                           text=True, check=True).stdout.strip()
        (self.core / "build").mkdir()
        (self.core / "build" / "out.o").write_text("x")
        self.assertEqual(self.report(), [])


if __name__ == "__main__":
    unittest.main()
