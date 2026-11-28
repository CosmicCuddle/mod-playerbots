"""Endpoint input and option-file serialisation (CS01 #80 7242446289). Fictional secrets only; no mysql is run."""
import os
import tempfile
import unittest
from pathlib import Path

from mysql_client import Credentials, option_text, parse_endpoint, read_password_file


def parse_option_file(text):
    """A model of MySQL's option-file reader for one [client] group: key=value per line, and a double-quoted
    value is unescaped (backslash escapes). It's enough to show what a line-based reader would see."""
    group, values = None, {}
    for line in text.split("\n"):
        if not line:
            continue
        if line.startswith("["):
            group = line
            continue
        key, _, raw = line.partition("=")
        if raw.startswith('"') and raw.endswith('"') and len(raw) >= 2:
            out, i, body = [], 0, raw[1:-1]
            while i < len(body):
                if body[i] == "\\" and i + 1 < len(body):
                    out.append({"n": "\n", "t": "\t", "\\": "\\", '"': '"'}.get(body[i + 1], body[i + 1]))
                    i += 2
                else:
                    out.append(body[i])
                    i += 1
            raw = "".join(out)
        values.setdefault((group, key), []).append(raw)
    return values


class EndpointTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.pw = Path(self.tmp.name) / "pw"
        self.pw.write_text("fictional-password\n")
        os.chmod(self.pw, 0o600)

    def tearDown(self):
        self.tmp.cleanup()

    def test_documented_fixture_endpoints_pass(self):
        for spec in ("127.0.0.1;3306;agacc", "localhost;13306;agacc_fixture", "127.0.0.1;1;a", "127.0.0.1;65535;a.b-c"):
            with self.subTest(spec=spec):
                creds = parse_endpoint(spec, self.pw)
                self.assertEqual(f"{creds.host};{creds.port};{creds.user}", spec)

    def test_control_characters_in_any_field_refuse(self):
        for spec in ("127.0.0.1;3306;agacc\n[client]\nhost=evil.example", "127.0.0.1;3306;ag\racc",
                     "127.0.0.1\n;3306;agacc", "127.0.0.1;3306\t;agacc", "127.0.0.1;3306;agacc\x00",
                     "127.0.0.1;3306;agacc\x7f"):
            with self.subTest(spec=repr(spec)), self.assertRaises(ValueError) as caught:
                parse_endpoint(spec, self.pw)
            self.assertNotIn("evil", str(caught.exception))

    def test_malformed_or_out_of_range_port_refuses(self):
        for port in ("0", "65536", "99999", "+3306", "-1", " 3306", "3306 ", "03306", "3306.0", "0x10", "", "٣٣٠٦",
                     "1" * 40):
            with self.subTest(port=repr(port)), self.assertRaises(ValueError):
                parse_endpoint(f"127.0.0.1;{port};agacc", self.pw)

    def test_hosts_other_than_the_fixture_endpoints_refuse(self):
        for host in ("evil.example", "127.0.0.2", "LOCALHOST", " localhost", "localhost ", "::1", "[::1]",
                     "127.0.0.1:3307", "localhost#x", "127.0.0.1/sock"):
            with self.subTest(host=repr(host)), self.assertRaises(ValueError):
                parse_endpoint(f"{host};3306;agacc", self.pw)

    def test_user_with_quote_backslash_space_or_overlong_refuses(self):
        for user in ('ag"acc', "ag\\acc", "ag acc", "ag;acc", "ag#acc", "ag'acc", "a" * 33, "agacc@localhost"):
            with self.subTest(user=user), self.assertRaises(ValueError):
                parse_endpoint(f"127.0.0.1;3306;{user}", self.pw)

    def test_field_count_ambiguity_refuses(self):
        for spec in ("127.0.0.1;3306", "127.0.0.1;3306;agacc;", "127.0.0.1;3306;agacc;x;y", ";;", "127.0.0.1;;agacc"):
            with self.subTest(spec=spec), self.assertRaises(ValueError):
                parse_endpoint(spec, self.pw)

    def test_errors_never_echo_the_input(self):
        marker = "ZZmarkerZZ"
        for spec in (f"{marker};3306;agacc", f"127.0.0.1;{marker};agacc", f"127.0.0.1;3306;{marker}\n"):
            with self.subTest(spec=repr(spec)), self.assertRaises(ValueError) as caught:
                parse_endpoint(spec, self.pw)
            self.assertNotIn(marker, str(caught.exception))

    def test_serialiser_refuses_control_characters_even_without_parse(self):
        for creds in (Credentials("127.0.0.1", "3306", "agacc\nhost=evil", "x"),
                      Credentials("127.0.0.1", "3306\n", "agacc", "x"),
                      Credentials("127.0.0.1", "3306", "agacc", "fic\ntional"),
                      Credentials("127.0.0.1", "3306", "agacc", "fic\ttional")):
            with self.subTest(creds=creds), self.assertRaises(ValueError) as caught:
                option_text(creds)
            self.assertNotIn("fic", str(caught.exception))

    def test_option_file_round_trips_special_but_legal_passwords(self):
        for password in ('p#ss"w\\rd;x', "a'b", "trailing\\", "\\n literally", "=[client]=", "ünïcødé", "x" * 4000):
            with self.subTest(password=password[:20]):
                parsed = parse_option_file(option_text(Credentials("127.0.0.1", "3306", "agacc", password)))
                self.assertEqual(parsed[("[client]", "password")], [password])
                self.assertEqual(parsed[("[client]", "host")], ["127.0.0.1"])
                self.assertEqual(len([k for k in parsed if k[1] == "host"]), 1)
                self.assertEqual(sorted(k[1] for k in parsed), ["host", "password", "port", "protocol", "user"])

    def test_password_file_control_characters_refuse(self):
        for data in (b"fic\ttional\n", b"fic\x1btional\n", b"fic\x7ftional\n", b"fic\x0btional\n"):
            with self.subTest(data=data):
                self.pw.write_bytes(data)
                with self.assertRaises(ValueError) as caught:
                    read_password_file(self.pw)
                self.assertNotIn("fic", str(caught.exception))


if __name__ == "__main__":
    unittest.main()
