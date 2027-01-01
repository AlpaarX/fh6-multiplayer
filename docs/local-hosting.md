# Host a standalone server from the launcher

The **Local server...** button controls the same `server.config` and
`server.runtime.run` implementation used by `python -m server`. The server runs
in a separate process. Player **Disconnect**, launcher **Close**, and launcher
updates do not stop it. Use **Stop standalone server...** explicitly when you
want to disconnect players and shut down the server gracefully.

## First setup

1. Download/extract the standalone server separately from the player client.
   Keep its `server/` package together, including `server/local_host.py`. Install
   Python 3.10 or newer. On Linux, the standard launcher desktop entry supplies
   the host Python interpreter automatically.
2. Create a server configuration from its supplied example. Configure the bind
   address, game port, access mode, player allowlist, world rules and data folder
   using the [server guide](../server/README.md). The launcher accepts IPv4 literals and ASCII DNS names up to 63 characters.
   The new asynchronous hostname path still needs native/runtime acceptance.
3. Create a private JSON file containing only the server's required key
   environment variables. Select **Local server... -> Choose private server
   secrets...**. On Linux, make this file readable only by your account
   (`chmod 600 /absolute/path/server.secrets.json`). Do not reuse the launcher's
   installed player credential file or package real server secrets.
4. Select **Choose server configuration...** and **Choose server controller...**
   (`server/local_host.py` from the extracted server). Windows also requires
   **Choose Python executable...** and the actual installed `python.exe`, not a
   command or shell script. Linux can use the controller in this source checkout
   by default if another controller is not selected.
5. Choose **Check server configuration**. Fix the field named in the controller
   log if validation fails. Then choose **Start standalone server**. Use
   **Local server status** or the player's public **Status** query to inspect
   availability; starting the server does not start a game or join a player.

Example private input shape (replace these placeholders locally):

```json
{
  "schema": 1,
  "environment": {
    "FH6MP_ROOM_KEY": "32_HEXADECIMAL_DIGITS_FOR_LEGACY_MODE",
    "FH6MP_PLAYER_ONE_KEY": "64_HEXADECIMAL_DIGITS_IF_REFERENCED_BY_PLAYERS_JSON"
  }
}
```

Use only the variables required by your chosen access mode. The placeholders
above are intentionally invalid; check mode rejects them until you provide real
32/64-digit hexadecimal values. Secrets are loaded in the separate server
process, not copied into launcher bookmarks, command arguments, control results,
or public status. Authentication-mode keys must match the separately provisioned
player allowlist; the controller does not create or grant player identities.

## Lifecycle and local administration

**Start** validates configuration before detaching. **Stop** asks for explicit
confirmation and sends a private local control request; the ordinary runtime then
notifies players and releases its socket. The controller never looks up or kills
a process by PID. A running server can be managed again after reopening the
launcher, provided you retain the same controller installation and private state.

On Windows, Python starts the server with detached-process flags and independent
standard handles. On Linux, `run_launcher.py` relays explicit GUI requests to a
separate transient `systemd --user` service. Its unit is named
`fh6-local-server-<state-path-hash>` and is collected after normal shutdown. This
creates no persistent service definition and does not modify firewall/router
rules. A working user service manager and a selected private server secrets file
are required for Linux GUI hosting. It is independent of the launcher service;
server lifetime across logout depends on the system's existing user-manager
policy, not this feature.

Only one manager may own a state directory. Operating-system locks release on
process death; a later Start can safely recover stale control metadata without
signalling a possibly reused PID. SIGINT/SIGTERM request graceful shutdown.
A simultaneous Start is refused while the other request is pending. Starting a
different configuration requires stopping the currently owned server first.

## Settings and logs

`[local_server]` in the existing private launcher INI stores paths to `config`,
`secrets_file`, `controller`, and, on Windows, `python`. It stores no secret
values. **Open standalone server logs** opens `local-server/` beside that INI.
The directory must be private to the server owner; the controller creates it
with mode 0700 on Linux. On Windows it verifies current-user ownership and
protects its own runtime directory/control files with an inheritable DACL granting
only that user and SYSTEM access. This Windows ACL path is implemented but has
not been runtime-verified. The controller only inspects permissions on a selected
secrets file; it does not change permissions on secrets or server configurations.

`server.log` records runtime startup, membership, shutdown, and stable errors.
`controller.log` records check/start/stop results and known invalid configuration
field names. Both are separate from player session logs. `control.json` contains
a random owner-local stop/status capability and must remain private. The lock
files, last-state result, and launcher result are runtime state, not distributable
server examples. Do not delete control metadata to stop a running server.

If the selected controller installation differs from the active owner's recorded
installation, Stop fails closed. Select the original controller to manage that
instance. A response timeout does not terminate a process: inspect logs/status
before retrying. A port conflict reports a start failure; it never stops the
process that already owns the port.

## Headless equivalent and verification

```sh
python3 tools/local_server.py check --config /absolute/path/server.ini --secrets-file /absolute/path/server.secrets.json --state-dir /absolute/path/private-host-state
python3 tools/local_server.py start --config /absolute/path/server.ini --secrets-file /absolute/path/server.secrets.json --state-dir /absolute/path/private-host-state
python3 tools/local_server.py status --state-dir /absolute/path/private-host-state
python3 tools/local_server.py stop --state-dir /absolute/path/private-host-state
```

These commands use a detached process by default. The Linux launcher bridge
selects `--detach systemd` explicitly so its server survives the launcher service
ending. Direct `python -m server` remains available for dedicated operators who
want their own foreground or service supervision.

Run `python3 -m unittest discover -s tests -p test_local_hosting.py -v` for isolated
real-process checks: detached start, client departure, graceful stop packets,
wrong capability/root rejection, concurrent starts, owned-process crash recovery,
and signal cleanup. The standard suite mocks Linux systemd command construction. An additional
opt-in integration check has passed against the actual user service manager:

```sh
FH6_RUN_SYSTEMD_HOSTING_TESTS=1 python3 -m unittest tests.test_local_hosting_systemd -v
```

It uses a temporary private loopback server, exercises the launcher bridge
check/start/status/stop requests, verifies UDP status after the original bridge
lifetime ends, and confirms graceful service shutdown. No game is opened and no
persistent unit is installed. This verifies bridge/service integration; clicking
the actual Windows GUI remains a separate check. Native launcher builds are checked
separately. The opt-in native hostname fixture now passes in a fresh temporary
Proton prefix after linking the project's required stack-probing support. It
checks real resolver/cache/cancellation/timeout/mode/close behavior and exact
hostname credential binding without game or GUI actions. User-driven
Windows/Linux visual checks, Windows controller/ACL execution, an actual
GUI-started user service, two-PC gameplay, and real Internet acceptance remain
unverified.

## Hostnames and credentials

DNS resolution runs off the GUI thread with one process-lifetime worker context.
The requested action has a three-second deadline; endpoint/mode changes, a
preflight request, or closing the launcher cancel it. A system resolver that
continues after cancellation retains its static context, and another lookup is
not started until it finishes. A numeric IPv4 address remains usable while a
cancelled lookup drains. A late result cannot start a helper or replace the
selected endpoint.

The displayed/bookmarked hostname remains separate from the resolved IPv4
transport address. Cached results expire after 60 seconds, allowing a fresh
lookup for later sessions/status requests. Private player credentials must match the selected endpoint
name and port exactly; resolving it does not silently rebind a credential file
to the returned IP. Only ASCII hostnames up to 63 characters are supported in
this pass. IPv6, Unicode DNS names, DNS server identity authentication, and live
hostname acceptance are not established by these changes.
