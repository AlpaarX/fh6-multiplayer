# Launcher connections and authentication

The launcher supports the existing private LAN workflow and an explicit
provisioned authenticated connection to the standalone server. Runtime profile
switching is still unavailable; normal startup and Solo retain the Xbox profile.

## Connect

1. Enter the owner's IPv4 address or ASCII hostname (up to 63 characters) and UDP
   port. IPv6 and Unicode names are not yet supported. **Status** requests the server's name/player count with a 1.5-second
   timeout; public discovery itself does not authenticate server identity.
2. Choose a connection mode. **Authenticated** requests protocol 2 and a
   server-assigned slot. Legacy servers use **Slot 1** or **Slot 2**; assign
   different slots on the two remote clients and enter their shared room key.
3. For authenticated mode, install your separately provisioned private credential
   file as described below. No room key or manual slot is needed. Failed
   authentication never falls back to legacy. Unknown saved modes require a new
   explicit selection before connection.
4. Start the supported game normally, park in Horizon Solo, then choose
   **Connect**. Authentication/game compatibility and required transport features
   are checked before native car allocation. Keep the helper alive until
   disconnect cleanup finishes.
5. **Disconnect** or F7 requests cooperative cleanup. Another player leaving
   does not stop a dedicated server or remove its AI policy. Server stop/lease
   expiry requests native cleanup. Resume the game if native work waits on pause.

**Host server** remains the embedded legacy LAN flow. **Local server...** manages
the separate standalone server: choose its config, optional private secrets file,
controller/Python, then check/start/status/stop or open logs. Its lifetime is
independent of player Disconnect and launcher Close. See
[local hosting](local-hosting.md) for Windows and Linux setup.

## Private player credentials

The owner provisions a distinct random identity/key for each player; see
[authenticated server setup](../server/README.md#authenticated-dedicated-mode-schema-2).
Place a private `server-auth.ini` beside the persistent `launcher.ini`, or set
`[launcher] auth_file` to its absolute Windows/Wine path. The file has this shape
(replace placeholders with the owner's values; do not distribute configured files):

```ini
[authentication]
server=203.0.113.10
port=20067
identity=YOUR_32_HEXADECIMAL_DIGIT_IDENTITY
key=YOUR_64_HEXADECIMAL_DIGIT_KEY
```

The address/port must exactly match the selected endpoint. For DNS, use the
selected hostname in the credential file; it is distinct from the resolved
transport IPv4 address. The parser rejects
missing/extra/duplicate fields, zero/malformed identities or keys, and files
larger than 512 bytes. Private files are excluded from source/container contexts
and all preview packages. A configured file contains a secret: restrict its local
permissions and transfer it privately. The launcher passes credentials only to
its helper, clears its temporary environment immediately, and wipes temporary
buffers. The helper clears its credential environment after reading it.

`[launcher] client_mode=authenticated` persists the selection. Legacy remains
available explicitly; fresh preview settings contain no credentials or room key.
Authenticated sessions retain a three-second idle lease. Matching updated client
and server automatically renew ten-minute authorization leases one minute before
expiry, without disconnecting, reassigning slots, or recreating native cars.
Current clients require an authenticated version-1 capability agreement for
server world-control transport and automatic renewal before becoming ready.
Admission and capability agreement each have a three-second bound. An older
server without the agreement, a missing required feature, or a wrong/invalid
reply refuses connection before native allocation. Update the matching client
and server pair; there is no fallback to legacy. New servers still allow older
protocol-2 clients under their previously tested behavior. If an agreed renewal
later fails, ordinary expiry requests normal cleanup and explicit reconnect.
Traffic is authenticated, not encrypted.

## Saved endpoints and discovery

**Servers...** stores up to eight favorites and eight recent address/port pairs.
Recent entries mean a helper started, not proof that admission or gameplay
completed. Selecting a different endpoint clears the legacy room-key field;
bookmarks never store a room key or player credential. The credential file's
endpoint check prevents accidentally sending another server's player proof.

Hostname resolution runs off the UI thread with one worker and a three-second
action deadline; changing endpoint/mode or closing cancels the action. A late
result cannot start a helper. Cached IPv4 results expire after 60 seconds.
Discovery then uses a nonblocking connected UDP socket and a random 16-byte nonce.
`FH6STAT1 || nonce` requests a bounded response `FH6INFO1 || nonce || JSON` of
at most 1024 bytes. Schema 1 accepts protocol 1 (legacy) and 2 (authenticated).
The parser checks source/nonce, complete JSON, field types, Unicode, counts,
duplicate/unknown fields, and lengths. Endpoint changes or helper start cancel
outstanding queries. Legacy embedded hosts do not answer status but still accept
explicit legacy connections.

## Builds and verification

`make production` builds `build/launcher-ui.exe` and `build/fh6-client.exe` without
synthetic test dependencies. The research launcher at `build/ForzaMultiplayer.exe`
retains isolated self-tests. Production rejects fixture/self-test switches before
opening sockets, settings, windows, or a game helper. Generic unsigned previews
have manual updates; existing signed private releases retain their updater path.

`python3 -m release.check source` runs credential/codec, adversarial admission,
actual native-C-transport-to-Python-server UDP, world-policy state, packaging,
and legacy regressions. `python3 -m release.check native` cross-compiles both
production components and runs selected native fixtures. Neither command changes
a running game. The research launcher's compiled self-test and production CLI
refusal checks were separately run in a new temporary Proton prefix.

Authenticated GUI/native gameplay still requires user-driven live/two-PC
acceptance. Solo spawn now has an implemented placement-only callback route with
passing relocated fixtures; see [solo spawn](solo-server-spawn.md).
Windows controller/ACL execution, actual GUI-started Linux service operation,
native profile/economy integration, and Internet acceptance remain unfinished. See [protocol contract](admission-protocol.md).
