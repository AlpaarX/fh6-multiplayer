# Peer engine audio

The module-route client samples local engine RPM and engine-running state alongside each 20 Hz pose. Updated launchers relay these values to the other client. Native audio uses each remote model’s engine banks and the accepted peer’s RPM, with no synthetic sweep in normal sessions.

Wheel rotation and steering are also transmitted in normal sessions. A172-byte
packet adds a WHE1 extension containing steering, four wheel angles and four
angular speeds. Native setters apply only to the remote chassis, with at most
100ms of wheel-angle extrapolation.112/120/132-byte peers remain compatible;
relays remove wheel fields for engine-only recipients.

## Wire compatibility

Legacy poses remain 112 bytes; timed poses remain 120 bytes. A 132-byte packet appends `ENG1`, an IEEE754 float RPM and a uint32 running state. Reject non-finite/negative RPM, RPM above 30,000, running outside0/1, invalid extension tags and malformed lengths. Room, peer, stream and monotonic sequence checks apply before engine data is accepted. Both Python and Windows relays strip the extension for recipients that have not advertised it.

## Native lifecycle

RPM and pose are published together through the pending/claimed/consumed handshake. The callback applies only the retained remote car’s physics RPM setter, smooths toward new RPM over approximately 50ms, and submits native detailed audio frames at quality 100. Engine-off, invalid data or data older than 500ms stops the native event. New valid input restarts it. The controller can wait for late engine capability without respawning the car.

Audio request/callback ownership is private to each remote car lifetime. Model changes and disconnects cancel pending callbacks and release audio before removing the car or freeing callback memory. Native car runtime role and engine-running flags remain unchanged. The supported native build and method fingerprints are required.

## Build and verification

Use `make spawn build/ForzaMultiplayer.exe` for the updated local helper/launcher. Both players and the hosting relay need the updated binaries to transmit engine data. No release has been published.

`python3 tools/run_network_test.py --background --peer-audio --car-id 342 --seconds 30` sends engine states from a simulated UDP peer. It does not set `FH6MP_NATIVE_AUDIO` or enable the native diagnostic sweep. The older `--native-audio` option remains an explicitly separate synthetic-sweep diagnostic. Automated lifecycle success is recorded separately from listener confirmation.

Validation covers Python protocol/relay compatibility, native Windows UDP relay, relocated native audio callback, engine-off/stale/invalid/recovery transitions, ASan/UBSan and native model lifecycle. Live results are saved under `diagnostics/presentation/peer-audio-integration-20261102/`.

## Limits

This integrates RPM and engine-running state. Throttle/load and gear are not yet transmitted, so the engine timbre is unloaded. Native attenuation and model gain are preserved. One-PC simulated-peer tests do not establish two-PC network acceptance. Existing two-player/one-remote-car limits remain.
