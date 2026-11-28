"""MySQL client calls for the fixture that never put the password in argv, the environment or a report.

- The password is read from a protected file (`--mysql-password-file`): a regular file, not a symlink,
  owned by this user, with no group or other permissions. A password inside `--mysql` is refused,
  because the runner's own argv is visible to every local user.
- Each call writes a private option file (directory 0700, file 0600) and passes it with
  `--defaults-file`, so no other option file is read. The file is deleted when the call ends.
- `MYSQL_PWD` is removed from the child's environment and never set.
- Every call has a timeout. Failures and timeouts raise `MysqlError` with the return code and a fixed
  classification of the numeric MySQL error code only; no stderr text and no command line is reported.
"""
import json
import os
import re
import stat
import subprocess
import tempfile
from contextlib import contextmanager
from pathlib import Path

DEFAULT_TIMEOUT = 600


class MysqlError(OSError):
    pass


class Credentials:
    __slots__ = ("host", "port", "user", "_password")

    def __init__(self, host, port, user, password):
        self.host, self.port, self.user, self._password = host, port, user, password

    @property
    def password(self):
        return self._password

    def __repr__(self):
        return f"Credentials(host={self.host!r}, port={self.port!r}, user={self.user!r}, password=<redacted>)"

    __str__ = __repr__


MAX_PASSWORD_FILE = 4096


def read_password_file(path, after_open=None):
    """Open once, without following a symlink, then check and read that same descriptor.

    Checking a path and then reading it again would let a swapped file through. Here the type,
    owner and mode come from fstat on the open descriptor. The bytes come from it too, and the read is
    bounded, so a file that grows while it is read is still refused.
    O_NONBLOCK keeps a FIFO from blocking the open; a non-regular file is then refused.
    `after_open` is a test hook, called with the path after the open and before the checks.
    """
    flags = os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC | os.O_NONBLOCK
    try:
        fd = os.open(path, flags)
    except OSError as error:
        raise ValueError(f"cannot open the password file: {error.strerror}") from None
    try:
        if after_open:
            after_open(path)
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode):
            raise ValueError("the password file must be a regular file")
        if info.st_uid != os.getuid():
            raise ValueError("the password file must belong to this user")
        if info.st_mode & 0o077:
            raise ValueError("the password file must not be readable by group or others (chmod 600)")
        data = b""
        while len(data) <= MAX_PASSWORD_FILE:
            try:
                chunk = os.read(fd, MAX_PASSWORD_FILE + 1 - len(data))
            except OSError as error:
                raise ValueError(f"cannot read the password file: {error.strerror}") from None
            if not chunk:
                break
            data += chunk
        if len(data) > MAX_PASSWORD_FILE:
            raise ValueError("the password file is too large")
    finally:
        os.close(fd)
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError:
        raise ValueError("the password file is not UTF-8") from None
    password = text[:-1] if text.endswith("\n") else text
    if not password or "\n" in password:
        raise ValueError("the password file must hold exactly one non-empty line")
    if has_control(password):
        raise ValueError("the password file contains a control character")
    return password


FIXTURE_HOSTS = ("127.0.0.1", "localhost")
USER_RE = re.compile(r"[A-Za-z0-9_.-]{1,32}")
PORT_RE = re.compile(r"[1-9][0-9]{0,4}")


def has_control(text):
    return any(ord(c) < 0x20 or ord(c) == 0x7F for c in text)


def parse_endpoint(spec, password_file):
    """`host;port;user` for the local fixture. Each field is checked exactly; errors never echo input.

    - host: exactly `127.0.0.1` or `localhost`, the only documented fixture endpoints;
    - port: decimal 1-65535, no sign, space or leading zero;
    - user: 1-32 of `A-Z a-z 0-9 _ . -` (MySQL's user length limit), so no quote, backslash or control.
    """
    parts = spec.split(";")
    if len(parts) == 4:
        raise ValueError("--mysql must be host;port;user; a password in argv is refused, use --mysql-password-file")
    if len(parts) != 3 or not all(parts):
        raise ValueError("--mysql must be host;port;user")
    host, port, user = parts
    if host not in FIXTURE_HOSTS:
        raise ValueError("--mysql host must be 127.0.0.1 or localhost")
    if not PORT_RE.fullmatch(port) or not 1 <= int(port) <= 65535:
        raise ValueError("--mysql port must be a decimal number from 1 to 65535")
    if not USER_RE.fullmatch(user):
        raise ValueError("--mysql user must be 1-32 characters of letters, digits, '_', '.' or '-'")
    if not password_file:
        raise ValueError("--mysql-password-file is required")
    return Credentials(host, port, user, read_password_file(password_file))


def option_text(creds):
    """Serialise for `--defaults-file`. Refuses any control character in any field, so a value can never end
    its line and start another option, even if Credentials was built without parse_endpoint."""
    def quoted(value):
        value = str(value)
        if has_control(value):
            raise ValueError("option file value contains a control character")
        return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'
    return ("[client]\n" f"host={quoted(creds.host)}\n" f"port={quoted(creds.port)}\n"
            f"user={quoted(creds.user)}\n" f"password={quoted(creds.password)}\n" "protocol=TCP\n")


@contextmanager
def option_file(creds):
    directory = tempfile.mkdtemp(prefix="agacc-my-")  # created 0700
    path = Path(directory) / "client.cnf"
    try:
        fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "w", encoding="utf-8") as handle:
            handle.write(option_text(creds))
        yield path
    finally:
        try:
            path.unlink()
        except FileNotFoundError:
            pass
        os.rmdir(directory)


def secret_forms(secret):
    """The password and the escaped forms the runner itself can produce (JSON and Python repr/unicode escapes).
    A split or otherwise transformed copy cannot be found this way; the runner therefore never copies untrusted
    client output into errors at all (see `run`)."""
    forms = {secret, json.dumps(secret)[1:-1], json.dumps(secret, ensure_ascii=False)[1:-1], repr(secret)[1:-1],
             secret.encode("unicode_escape").decode("ascii")}
    return sorted((f for f in forms if f), key=len, reverse=True)


def scrub(text, creds):
    secret = creds.password if creds else None
    if not secret or not text:
        return text
    for form in secret_forms(secret):
        text = text.replace(form, "<redacted>")
    return text


ERROR_CLASSES = {1045: "access denied", 1044: "access denied", 1049: "unknown database", 2002: "cannot connect",
                 2003: "cannot connect", 2005: "unknown host", 2013: "connection lost", 1064: "syntax error"}


def classify(stderr):
    """A bounded, non-secret classification. Only the numeric MySQL error code is read; no stderr text is kept."""
    match = re.search(r"\bERROR (\d{4}) ", stderr or "")
    return ERROR_CLASSES.get(int(match.group(1)), "other error") if match else "no error code"


def child_env():
    return {k: v for k, v in os.environ.items() if k != "MYSQL_PWD"}


def run(creds, arguments, stdin=None, timeout=DEFAULT_TIMEOUT, runner=subprocess.run):
    """Run `mysql` with `arguments` (never secrets). Returns stdout; raises MysqlError without argv."""
    with option_file(creds) as path:
        command = ["mysql", f"--defaults-file={path}", *arguments]
        try:
            done = runner(command, stdin=stdin, capture_output=True, text=True, env=child_env(), timeout=timeout)
        except subprocess.TimeoutExpired:
            raise MysqlError(f"mysql timed out after {timeout}s") from None
        except OSError as error:
            raise MysqlError(f"cannot run mysql: {error.strerror}") from None
    if done.returncode:
        # Untrusted client output is never copied: only the return code and a fixed classification.
        raise MysqlError(f"mysql failed rc={int(done.returncode)}: {classify(done.stderr)}")
    return done.stdout


def rows(creds, statement, database=None, **kwargs):
    out = run(creds, ["-N", "-B", "-e", statement] + ([database] if database else []), **kwargs)
    return [line.split("\t") for line in out.splitlines() if line]
