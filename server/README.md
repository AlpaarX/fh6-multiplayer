# FH6 standalone private server

Requires Python 3.10 or newer on Linux or Windows; standard library only. No game,
launcher, Wine, or graphical desktop is needed on the server machine.

Two explicit modes are available: schema 1 is the private legacy relay; schema 2
is provisioned per-player authenticated protocol 2. Neither mode is an
Internet-hardened production service. The following legacy section describes
schema 1; authenticated setup and limits follow below.

## Legacy mode (schema 1)

This is a **private/LAN legacy-protocol prototype**. Two remote game clients can exchange the existing poses, names/chat,
engine/wheel state, and tire-mark messages. The server survives either departure.
Slots remain 1 and 2: assign different peer IDs to the two clients. A slot number
never grants administration. Joining with legacy clients still requires their
existing manual address, port, room key, and peer-ID settings.

## Start locally

1. Copy `server/server.example.ini` to a private `server.ini` and change the name.
2. Set `FH6MP_ROOM_KEY` to the existing group's private 32-hex room key. Linux:
   `read -rs FH6MP_ROOM_KEY; export FH6MP_ROOM_KEY` (paste the key, then Enter).
   PowerShell: `$env:FH6MP_ROOM_KEY = Read-Host 'Private room key' -MaskInput`
   (PowerShell 7.1+). Do not paste keys into public issue reports or logs.
3. Run `python3 -m server --config server.ini --check-config` from the extracted
   package's parent directory. On Windows use `py -3` instead of `python3`.
4. Run `python3 -m server --config server.ini`. Stop with Ctrl+C or SIGTERM; the
   server sends best-effort stop notices and exits without controlling the game.

For another PC to connect, set `server.bind = 0.0.0.0` or the server's LAN IPv4
address. Share its reachable address and UDP port (default 20067) with players.
Status queries use the same UDP socket; there is no HTTP port in this package.
Optional profile/economy modules are included under `server/services/`; they are
separate and are not started by the relay. Native profile/economy integration
remains unfinished.
The launcher must not stop this process merely because a player disconnects.

## Configuration contract

INI names are case-sensitive. Unknown keys/sections, duplicate fields, DEFAULT
inheritance, malformed values, and unsupported schema/capacity fail startup.
`--check-config` validates secrets too, without binding ports or creating files.
The timeout controls only the server lease. Legacy native clients independently
remove a stale remote player after three seconds; changing this setting does not
change that client timeout or make prolonged packet loss playable.

All settings apply on restart; there is no remote admin endpoint or live reload.
`--bind` and `--port` override just those fields after validating the base config.

| Setting | Default / rule |
| --- | --- |
| `server.schema`, `server.name` | Required schema 1; name up to 96 UTF-8 bytes, no controls |
| `server.bind`, `server.port` | `127.0.0.1`, `20067`; IPv4 and port 1..65535 |
| `server.public_address` | Empty; informational hostname/IP, does not configure NAT |
| `server.capacity`, `server.timeout_seconds` | Exactly 2 players; timeout 3 seconds, allowed 1..30 |
| `server.status_enabled` | `true`; unauthenticated bounded public status on the game port |
| `access.room_key_env` | `FH6MP_ROOM_KEY`; referenced environment variable must contain 32 hex digits |
| `world.disable_ai`, `world.spawn` | `false`, empty; desired settings only, see limits below |
| `storage.state_directory` | `data`, relative to config file; atomically written world-state.json |
| `logging.level` | `info`; `warning` or `error` reduce console output |

`world.spawn` is `x,y,z,heading_radians`, with finite game-world coordinates and
heading between -pi and pi. Config is the source of truth; startup records its
world settings in `world-state.json` without any private room key. Editing that
state file does not override config. This file is not a profile or economy save.

## Dedicated-host limitations

The legacy native client binds spawn/world authority to the other player's
peer-1 pose stream. A dedicated server cannot impersonate that stream without
colliding with a real player. Therefore this server **does not apply configured
spawn or AI policy to legacy clients**. It logs a warning if those desired fields
are set, and blocks client-originated spawn/world control packets. No player
acquires host powers merely by claiming slot 1. Schema-2 dedicated control and authenticated admission are implemented separately
below; they do not change these legacy-client limitations. Remote server
administration remains unavailable.

The room key is a bearer secret sent in cleartext legacy datagrams, not a password
login or encrypted session. Keep this distribution within a trusted private group
or private network. Public hosting additionally needs authenticated admission,
protected control traffic, abuse testing, and a real Internet acceptance test.
There is no remote administration credential in this first schema because there
is no remote administration endpoint. Do not interpret rate limits as full DoS
protection. Malformed data, stale sequences, live-slot takeover, invalid transforms,
and unsupported capacities are rejected; this does not prevent a malicious
already-authorized game client from sending believable false gameplay state.

## Dedicated operation

Run the documented command under the machine's service manager as an ordinary
service account, with the config's absolute path and extracted directory as the
working directory. Supply the room key through that account's protected service
environment; do not place it in command-line arguments. Console output is one
JSON event per line; service managers can retain/rotate it. Logs omit the key,
raw datagrams, player addresses, and chat contents.

Only the configured UDP port needs inbound reachability. Router port forwarding
is needed when clients cannot directly reach the server through a public address;
a server behind carrier-grade NAT may need another host/network. Configure only
the intended private network's firewall access for this prototype. No server
command changes firewall rules, router settings, services, or system startup.

Stop normally before upgrading. Back up the private INI, protected environment
secret, and state directory; unzip the new source-only package into a separate
folder, run config validation, and start it on an unused port for a smoke test.
Rollback means starting the previous package/config. Schema 1 has no player
persistence migrations. Profile/economy database backups remain a separate task.

## Status wire and packaging

Request: exactly `FH6STAT1` followed by a fresh 16-byte client nonce. Response:
`FH6INFO1`, that nonce, and compact UTF-8 JSON, at most 1024 bytes total. Public
fields are numeric `schema=1`, `protocol=1`, `players`, `capacity`, and strings
`name`, `mode=dedicated-legacy`, `access=private-room-key`. No identity, key,
filesystem path, public-address setting, or world payload is returned. Clients
must check response source, nonce, size, JSON types, and schema. Responses are
limited to four per source IPv4/second and 32 total/second, with bounded source
tracking. Status may be disabled in config.

Build the portable source distribution with:

```sh
python3 -m server.package --output build/fh6-server-source.zip
```

The package uses an explicit source-file allowlist, never directory recursion;
runtime config, state, room secrets, profiles, captures, and game files are excluded.
Run `python3 -m unittest discover -s tests -p 'test_dedicated_*.py' -v` for config,
real UDP subprocess, remote-peer relay, status, compatibility, and package checks.
These tests do not constitute two-PC native or Internet confirmation.

## Authenticated dedicated mode (schema 2)

Use `server/server.auth.example.ini` as a separate private config. Its explicit
`[access] mode = authenticated` selects protocol 2; failure never downgrades to
legacy. Remove `room_key_env`: the server generates a random inner-protocol room
for the process and releases it only after authenticating each player. The room
is not an admission or administration credential in this mode.

1. Create a private player registry based on `players.example.json` and point
   `access.players_file` at it (relative to the INI). Each record has exactly
   `identity` (nonzero random 16 bytes, 32 hex), `key_env` (environment name), and
   `enabled` (true/false). Owner-generated player identities must be distinct.
2. Generate a separate nonzero random 32-byte key for each player, supply its
   64-hex value through the named server environment variable, and provision only
   that player's identity/key on their client through a private channel. Do not
   reuse another player's key or include credentials in release packages.
3. Run `python3 -m server --config server.auth.ini --check-config`, then start with
   the same command without `--check-config`. Configuration checks do not bind
   ports, write state, or change the game. An empty registry intentionally admits
   nobody; an enabled record with a missing key prevents startup.
4. Connect using a protocol-2 client and its dedicated authentication setting.
   The server checks the supported game SHA-256, authenticates challenge/proof,
   assigns one of two slots, and authenticates every gameplay/control datagram.
   Requested slot numbers do not grant authority or override assignment.
5. To revoke a player, set that registry record's `enabled` to false or remove
   it. The registry reloads at most once per second; disabled/removed identities
   and changed keys lose their sessions. Invalid/missing registry data fails
   closed and expires all sessions rather than silently retaining old access.

Example registry structure (identity shown is illustrative, not a provisioned
account; supply a fresh random identity for actual use):

```json
{"schema":1,"players":[{"identity":"11111111111111111111111111111111","key_env":"FH6_PLAYER_ALICE_KEY","enabled":true}]}
```

Registry parsing is strict: duplicate/extra JSON fields, duplicate identities,
invalid types, oversized files (64 KiB), and more than 256 players are rejected.
Keys live only in environment variables; the registry stores their names. There
is no password sharing, public registration, remote admin API, or host privilege.
Configuration/world rules change by owner editing the INI and restarting.

Protocol 2 uses source-bound five-second challenges and HMAC-SHA256 proof with
an independently authenticated acceptance. Retrying an accepted proof for five
seconds returns the same acceptance without extending a session. Live duplicate
identity login cannot replace an admitted session. Challenges do not reserve
slots; successful proof does. Keys are derived separately for client-to-server
and server-to-client envelopes. Source, session, length, sequence, and HMAC are
checked; raw legacy gameplay and reflected/replayed envelopes are refused.
Handshakes are limited to 8/source/second and 64 total/second, with at most 256
pending challenges and bounded source tracking. Authenticated datagrams also
have bounded per-source/global budgets.

Current clients additionally require an authenticated capability agreement before
native allocation: negotiation version 1, world-control transport (mask 1), and
automatic renewal (mask 2), supported/required mask 3. Requests/replies use existing
session HMAC envelopes, nonces and replay checks. They do not create native cars,
grant administration, change policy or extend authorization. The client retries
for at most three seconds after the separate bounded admission. Missing or
incompatible support refuses readiness and releases the proved slot with a
best-effort Close (normal idle expiry remains the fallback). Update the matching
client/server pair. New servers continue accepting older protocol-2 clients under
their existing behavior; new clients refuse older servers that do not answer this
agreement. These capabilities describe transport implementation, not verified
native profile or gameplay support.

Idle sessions expire after three seconds. Authorization starts with a ten-minute
lease; matching updated clients automatically renew it starting one minute before
expiry, without replacing the session, slot, pose stream, keys, or world state.
Dropped replies are retried; duplicate requests return the remaining lifetime
without extending it again. Revoked or expired sessions cannot renew. If renewal
fails after agreement, the original authorization deadline still expires with
cooperative client cleanup; explicit reconnect is then needed. Older clients
without renewal retain their existing fixed-ten-minute behavior; current clients
refuse a server lacking required capability negotiation before readiness.
Signed control ACKs can renew idle leases during loading, but ordinary gameplay
and ACKs alone cannot renew authorization. A legacy inner LEAVE removes the player's visible pose but retains its
admitted slot; the authenticated `FH6BYE02` payload releases the session. This
keeps temporary loading from surrendering identity/slot ownership. The server
continues desired control delivery while a player is alone: every 250 ms until
acknowledged and every second thereafter for lease heartbeat.

Server-owned AI flags and optional spawn are transmitted in authenticated,
epoch/revision/local-stream-bound state, with ACKs accepted from either assigned
slot. A peer cannot send server policy or impersonate the server. Spawn basis is
constructed from the configured heading and validated by the native receiver.
Updated clients implement a temporary placement-only CarModule observer for
first-player spawn while alone, with no remote-car creation. Pause/loading and
native identity checks still defer/refuse unsafe placement. The observer drains
before remote playback takes over, and only matching native completion confirms
application. Relocated fixtures pass; first-player live placement remains unverified. Profile switching remains unavailable and startup stays Xbox.
Native two-PC application, prolonged gameplay, loading, disconnect restoration,
and real Internet operation still require live verification; codec/UDP tests do
not establish those results.

Authentication does not encrypt chat, positions, or other payloads. Protect player
keys and the private network; HMAC admission/rate limits do not by themselves
establish public service readiness. Player registry/key backup is a separate
private operator task and is never part of the allowlisted source package.

Run the authentication suite with:

```sh
python3 -m unittest discover -s tests -p 'test_authenticated_server.py' -v
```

It covers actual two-client UDP admission/relay/control/close and deterministic
attacks against source/session/stream/sequence binding, keys, builds, reflection,
capacity, expired challenges, idle/absolute leases, revocation, malformed registry
reload, and server-only controls. The legacy suite remains separate and passing.


Automatic renewal is checked with:

```sh
python3 -m unittest tests.test_session_renewal tests.test_auth_wire -v
```

Tests use logical monotonic clocks to cross multiple
lease boundaries without a ten-minute wall-clock wait, while retaining actual
UDP and compiled native transport. Long-duration in-game acceptance remains open.


## Local hosting and optional progress services

The launcher can manage this same standalone runtime through `server/local_host.py`.
See [local hosting](../docs/local-hosting.md) when working from the source tree;
portable packages retain the CLI helper's `--help`. Controller state is private,
stop is capability-authenticated, and player disconnect/launcher close does not
stop the server. The Linux project wrapper uses an independent transient user
unit; Windows uses a detached Python process. Windows controller/ACL and actual
GUI-started service acceptance remain open.

Optional snapshot/economy implementations live in `server/services/`. They do not
start with gameplay hosting and do not enable native profile switching. Existing
`tools/profile_server.py` and `tools/economy_store.py` are compatibility wrappers.
Component version-1 migrations preserve known legacy data and refuse unknown or
future schemas; take a consistent backup and stop the optional service before an
upgrade. Do not use a protocol-2 temporary room or slot as persistent identity.


Owner-local controller examples from an extracted server package:

```sh
python3 -m server.local_host check --config server.ini --state-dir /absolute/private/local-server --secrets-file /absolute/private/server.secrets.json
python3 -m server.local_host start --config server.ini --state-dir /absolute/private/local-server --secrets-file /absolute/private/server.secrets.json
python3 -m server.local_host status --state-dir /absolute/private/local-server
python3 -m server.local_host stop --state-dir /absolute/private/local-server
```

The private secrets file is `{"schema":1,"environment":{"PLAYER_KEY_ENV":"OWNER_PROVISIONED_HEX_KEY"}}`;
use each environment name required by the selected configuration/registry and its
actual 32/64-hex secret. On POSIX, keep this file mode 0600 and runtime directory
mode 0700. Windows uses owner/SYSTEM-protected controller state and read-only
secret-file ACL validation. See `python3 -m server.local_host --help` for platform
options. The source guide linked above has the complete launcher setup.

## Export a diagnostic summary

From the directory containing the extracted `server/` folder:

```sh
python3 -m server.diagnostics --log /path/to/server.log --output /path/to/new-report.json
```

Use an existing standalone-server stdout/stderr log. Repeat `--log` for up to
eight files, each at most 8 MiB. Choose a new output filename in an existing
writable directory. The export counts known events and reports numbered runs,
observed ready/stopped flags, player count, and fixed issue codes with repair
instructions. It drops raw messages, addresses, paths, names, session/player IDs,
keys, native pointers and arbitrary fields; it never changes the input logs.

This is an offline snapshot, not a live health check or gameplay acceptance.
A missing stop event does not prove the server is running. Exit 0 means export
succeeded; exit 2 means the bounded inputs or new output were refused. The command
reads no configuration/database and makes no network connection. Reports use
mode 0600 on POSIX; Windows inherits the chosen directory's permissions. Keep
original logs local and store exports in an owner-private directory. Source-tree
owners can read the fuller [diagnostic guide](../docs/server-diagnostics.md).

## Generate a private authenticated instance

```sh
python3 -m server.setup /absolute/private/path/my-server
```

This creates a **new** private directory with `server.private.ini`,
`players.private.json`, `server.secrets.json`, and separate
`player-1/server-auth.ini` / `player-2/server-auth.ini` credentials. It validates
configuration without starting a server, service or game. Existing directories
are refused; no keys are printed or accepted on the command line.

Defaults are loopback-only. For another PC explicitly select the listener and
reachable player endpoint, for example:

```sh
python3 -m server.setup /absolute/private/path/my-server --bind 0.0.0.0 --address 192.168.1.20 --name "My Server"
```

Use the real server address; setup does not discover it or change firewall/NAT.
The address must exactly match the address selected by each player in the launcher.
Optional flags include `--port`, `--disable-ai`, and `--spawn X Y Z HEADING`.

Select the generated config and secrets in **Local server**, then **Check** and
**Start**, or use the controller from the folder containing the server package:

```sh
python3 -m server.local_host check --config /absolute/private/path/my-server/server.private.ini --secrets-file /absolute/private/path/my-server/server.secrets.json --state-dir /absolute/private/path/my-server/local-server
```

Replace `check` with `start` to start; `status` and `stop` use the same state-dir.
Give each player **only their own** `server-auth.ini` through a private channel;
they place it beside `launcher.ini` and select **Authenticated**. Never distribute
`server.secrets.json`, the other player's credential, or the entire instance.
New POSIX directories/files are owner-private (0700/0600). Windows uses protected
owner/SYSTEM ACLs through the controller helper; real Windows runtime verification
remains pending. Setup errors may leave a private partial directory: retain it
for review and select a new destination. No runtime profile switching is enabled.

## Autoshow purchase catalogue

Authenticated servers default to `[economy] catalogue=autoshow`. On first account
access, the server atomically inserts the 498 Autoshow models for the supported
FH6 build from its bundled, validated local manifest. Prices are native,
undiscounted `BaseCost` values. The client sends a model ID, never an accepted
price or permission to add a model. The normal quote, balance, version and
idempotent-receipt checks still apply.

Existing catalogue entries are preserved, including administrator prices,
disabled models and versions. Use `catalogue=manual` to keep a fully owner-managed
catalogue. Changing an existing price or disabling a car remains a trusted local
administration action. Imports neither grant cars nor alter player balances.

The snapshot comes from the native Autoshow source, not all hidden/reward-only
models. A different game build needs a matching verified snapshot. Manufacturer
paint is supported; custom paint/designs are a separate unfinished feature.
