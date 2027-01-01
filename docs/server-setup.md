# Create a private authenticated server instance

```sh
python3 -m server.setup /absolute/private/path/my-server
```

Run from the directory containing the downloaded `server/` package, or from the
project root. Windows can use `py -3` instead of `python3`. The destination must
be new and its parent must already exist. Prefer a private location outside the
source checkout and downloads folder. The command generates configuration only;
it starts no server, game, service, or network connection.

## Configure another computer's connections

```sh
python3 -m server.setup /absolute/private/path/my-server --name "My Server" --bind 0.0.0.0 --address play.example.test --port 20067 --disable-ai
```

The default bind and selected player address are both `127.0.0.1`, for local
testing only. `--bind` selects the server's listening IPv4 address; explicit
`0.0.0.0` listens on all local IPv4 interfaces. `--address` is the exact IPv4 or
ASCII hostname players will select in the launcher. Use the owner's reachable LAN
address for LAN hosting or a correctly configured public endpoint for remote
hosting. Setup performs no DNS lookup, port forwarding, firewall changes or
Internet readiness test. Hostnames are limited to 63 characters; IPv6 and Unicode
hostnames are unavailable in this launcher pass.

`--spawn X Y Z HEADING` optionally selects a bounded game-world spawn and heading
in radians. Spawn and AI control require matching authenticated clients; actual
first-player spawn and new gameplay behavior still require live acceptance.
Capacity stays at two players, normal Xbox startup is unchanged, and native
server-profile/economy integration is unfinished.

## Generated private files

| File | Purpose |
| --- | --- |
| `server.private.ini` | Validated schema-2 server name, bind, selected address, port, AI/spawn policy and relative paths. |
| `players.private.json` | Two enabled distinct player identities and their key environment names. |
| `server.secrets.json` | Both private player keys, in the existing local-host controller's secrets format. Owner only. |
| `player-1/server-auth.ini`, `player-2/server-auth.ini` | Separate endpoint-bound launcher credentials. Give each player only their own file. |
| `README.txt`, `.gitignore` | Local next steps and source-control exclusion for the entire instance. |

Identities and keys are generated from the operating system's cryptographic
random source and must be distinct and nonzero. No key is accepted on the command
line or printed. The production config parser validates the generated instance
against an explicitly supplied environment without changing the owner's process
environment. No persistence directory or profile database is created by setup.

On POSIX, new directories are private mode 0700 and files 0600 (subject to a more
restrictive umask). On Windows, setup uses the existing controller helper to
protect the newly created directory before generating credentials and applies
owner/SYSTEM ACLs to its new files and subdirectories. Failures refuse setup;
actual Windows ACL/runtime acceptance remains unverified. Never share this whole
directory, add it to a public release, or attach it to a diagnostic report.

An existing destination, including a symlink to another directory, is refused
without changing existing files or permissions. A failure after creation may
leave a private partial instance; retain it for local review and choose a new
destination for another attempt. Setup does not rotate or merge existing keys.

## Start and distribute credentials

1. In the launcher's **Local server** menu, select `server.private.ini`,
   `server.secrets.json`, the installed `server/local_host.py`, and Python as
   described in [local hosting](local-hosting.md). Run **Check** before **Start**.
   A headless owner can use the same `server.local_host` controller CLI instead.
2. Send only `player-1/server-auth.ini` to the first player and only
   `player-2/server-auth.ini` to the second through a private channel. Each places
   their file beside persistent `launcher.ini` and selects **Authenticated**.
3. Players select the exact address and UDP port generated into their credential.
   A resolved IP does not replace the hostname binding. To change endpoints,
   review/reprovision each credential consistently; do not send server secrets.
4. Use normal Disconnect and controller Stop for cleanup. The server survives a
   player departure or launcher exit. Changing player registry permissions and
   revoking identities follows the [server guide](../server/README.md).

The standalone package still requires Python 3.10 or newer. Linux visual launcher
hosting uses the installed project bridge; direct Wine users can operate the
standalone controller separately. A generated configuration is not a claim of
signed delivery, actual gameplay acceptance, or public-hosting security.

## Verify without private player data

```sh
python3 -m unittest tests.test_server_setup -v
```

Seven isolated tests validate new-path refusal and permissions, distinct keys,
settings/private-secret interoperability, actual generated two-player UDP
admission, the compiled native launcher's credential codec and endpoint refusal,
invalid settings, RNG failure, and bounded CLI output. The tests use temporary
identities and never change an existing instance.

Next action (under one minute): run `python3 -m server.setup --help`.
