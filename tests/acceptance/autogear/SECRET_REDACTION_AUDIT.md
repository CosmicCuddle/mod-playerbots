# Acceptance harness: secret redaction audit

CS01 [#80 7216999038](https://github.com/CosmicCuddle/Naxxramas-Server-Coordination/issues/80#issuecomment-7216999038) item 2.
The only secret the harness holds is the fixture MySQL password. The game account passwords are fixed fixture
constants for disposable accounts. This audit traces the MySQL password from input to every place it can go.

| Path | Before | Now |
|---|---|---|
| Runner argv (`--mysql host;port;user;password`) | visible to every local user in `/proc/<pid>/cmdline` and `ps` | `--mysql host;port;user`; a fourth field is refused. The password comes from `--mysql-password-file`: a regular file (no symlink), owned by the user, mode 600, one line |
| `mysql` child argv (`-p<password>`) in `Fixture.sql` and the world SQL step | visible in `ps`; a `CalledProcessError` from `check=True` printed the full command, password included, in the traceback | every call goes through `mysql_client.run`, using `--defaults-file=<private option file>`. The argv has no secret. The 0600 file sits in a 0700 temp directory and is deleted when the call ends, including on failure, timeout or a missing client |
| `MYSQL_PWD` | set by the PR77 preflight query, and inherited from the operator's shell | never set, and removed from every `mysql` child's environment |
| Errors | `CalledProcessError` text, including argv | `MysqlError` gives the return code and the last stderr line, scrubbed of the password, with no cause chained. A timeout reports only its duration |
| Timeouts | none on `Fixture.sql`, so a hung server stalled the run | every call has one: 600 s by default, 60 s for preflight, 3600 s for world SQL |
| Credential object | a dict holding the password | `Credentials` with `__slots__`; `repr` and `str` redact the password |
| Preflight output, refusal text, final report | `json.dumps` of collected text | each is scrubbed of the password before printing or writing |
| Build manifest and DB identity files | not secret-bearing | the identity file holds grants, not passwords. Grant lines are redacted (`db_identity.redact`) |

**Part 42 correction:** the password file used to be checked with `lstat` and then read again by path, so a
file swapped in between those two steps was accepted. It is now opened once with
`O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK`; `fstat` checks type, owner and mode on that descriptor, and the bounded
read (4096 bytes) comes from the same descriptor. Invalid UTF-8, NUL, CR and multi-line content are refused, and
errors carry no data.

**Endpoint correction (CS01 7242446289):** `--mysql` fields were only split and checked for being non-empty. A
newline in the user field wrote extra lines into the option file (for example a second `host=`), and ports such as
`99999 ` or `+3306` were accepted. Now:
- the host must be exactly `127.0.0.1` or `localhost`;
- the port must be ASCII decimal 1-65535, with no sign, space or leading zero;
- the user must be 1-32 characters of `[A-Za-z0-9_.-]`.

The serialiser itself refuses a control character in any field, so the option file can't be injected even through
an unvalidated `Credentials`. The password file also refuses every C0 control character and DEL. Errors never echo
the input. A model of the option-file reader confirms that legal special passwords, such as `#`, `"`, `\`, `;`,
`'`, `=[client]=` and Unicode, round-trip, with exactly one host entry.

**Stderr correction (CS01 7244318861):** a client error used to include the last stderr line with the raw
password replaced. A JSON-escaped, hex, reversed or split copy would have survived that. Errors now carry no
stderr text at all: only `rc` and a fixed classification read from the numeric `ERROR nnnn` code, such as
`access denied` or `cannot connect`. Report scrubbing also removes the JSON, UTF-8 JSON, repr and unicode-escape
forms the runner itself can produce. A split or otherwise transformed copy, for example in a server log, can't be
found by scrubbing; that is a documented residual.

**Residual risks, unchanged in this scope:**
- **The servers' environment.** Core reads database credentials only from its config or `AC_*_DATABASE_INFO`, so
  the authserver and worldserver environments hold the password. On Linux that's readable only by the same user
  and root, through `/proc/<pid>/environ`. The runner never prints that environment. Removing the password from
  it would need a Core change.
- **Server logs.** The runner scrubs its own report, including `Errors.log` lines copied into it. It doesn't
  rewrite the server log files themselves. Core doesn't log the password in its connection lines, but this has
  only been checked by reading the source.
- **Option file lifetime.** The file exists on disk while each `mysql` call runs. Same user only.
- **Not executed natively.** All of this is tested with fakes. No real MySQL, server or credential was used.
