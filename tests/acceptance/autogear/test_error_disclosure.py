"""Residual disclosure through client errors and reports (CS01 #80 7244318861). Fictional secrets only."""
import json
import unittest
from types import SimpleNamespace

from mysql_client import Credentials, MysqlError, classify, run, scrub

SECRET = 'fic"tion\\al#pw'


def fake(stderr, rc=1):
    def runner(command, **kwargs):
        return SimpleNamespace(returncode=rc, stdout="", stderr=stderr)
    return runner


def creds():
    return Credentials("127.0.0.1", "3306", "agacc", SECRET)


class ErrorDisclosureTest(unittest.TestCase):
    def test_no_representation_of_stderr_reaches_the_error(self):
        variants = [
            SECRET,
            json.dumps(SECRET),                                  # JSON-escaped
            SECRET.encode("unicode_escape").decode(),            # backslash-escaped
            SECRET.encode().hex(),                               # hex
            SECRET[:5] + "\n" + SECRET[5:],                      # split across lines
            " ".join(SECRET),                                    # spread out
            "ERROR 1045 (28000): Access denied for user 'agacc' using password '" + SECRET[::-1] + "'",
        ]
        for stderr in variants:
            with self.subTest(stderr=stderr[:20]), self.assertRaises(MysqlError) as caught:
                run(creds(), ["-e", "x"], runner=fake("noise\n" + stderr + "\ntrailer ZZmarkerZZ"))
            message = str(caught.exception)
            self.assertNotIn("ZZmarkerZZ", message)
            self.assertNotIn("noise", message)
            for fragment in (SECRET[:5], SECRET[5:], SECRET[::-1][:5], SECRET.encode().hex()[:8]):
                self.assertNotIn(fragment, message)
            self.assertRegex(message, r"^mysql failed rc=1: [a-z ]+$")

    def test_classification_is_bounded(self):
        self.assertEqual(classify("ERROR 1045 (28000): Access denied ..."), "access denied")
        self.assertEqual(classify("ERROR 2003 (HY000): Can't connect"), "cannot connect")
        self.assertEqual(classify("ERROR 9999 (X): " + SECRET), "other error")
        self.assertEqual(classify(SECRET), "no error code")
        self.assertEqual(classify(None), "no error code")

    def test_report_scrub_removes_escaped_forms_the_runner_produces(self):
        report = json.dumps({"errors_log": [f"line with {SECRET}"], "repr": repr(SECRET)})
        scrubbed = scrub(report, creds())
        self.assertNotIn(SECRET, scrubbed)
        self.assertNotIn(json.dumps(SECRET)[1:-1], scrubbed)
        self.assertNotIn(repr(SECRET)[1:-1], scrubbed)
        self.assertIn("<redacted>", scrubbed)

    def test_each_escaped_form_is_removed(self):
        secret = "\u00fc\"'\\x"  # non-ASCII, both quotes and a backslash: every form below differs
        c = Credentials("127.0.0.1", "3306", "agacc", secret)
        forms = {"json": json.dumps(secret)[1:-1], "json-utf8": json.dumps(secret, ensure_ascii=False)[1:-1],
                 "repr": repr(secret)[1:-1], "unicode_escape": secret.encode("unicode_escape").decode()}
        self.assertEqual(len(set(forms.values()) | {secret}), 5)
        for name, form in forms.items():
            with self.subTest(form=name):
                self.assertNotIn(form, scrub(f"before {form} after", c))

    def test_report_scrub_cannot_find_split_copies_documented_residual(self):
        # Not a guarantee: a split copy in a server log survives scrubbing. Errors therefore carry no stderr at all.
        split = SECRET[:5] + " " + SECRET[5:]
        self.assertIn(split, scrub(split, creds()))


if __name__ == "__main__":
    unittest.main()
