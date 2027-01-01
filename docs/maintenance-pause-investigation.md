# One-second pause investigation — 2026-11-01

## Resolved for network mode

The follow-up [engine callback route](module-route.md) keeps the pose applier
on the existing CarModule post-physics callback. Original application instruction
bytes and the integrity callback stay unchanged, so this route needs no
periodic clean-hook window. The 30-second and two-minute local movement trials
had maximum observed update gaps of 84 and 89 ms, respectively, rather than
roughly 1000 ms. See the new route's evidence and remaining validation limits.
The legacy application route retains its existing maintenance protocol.

Further disassembly also established why the velocity experiment below failed:
RVA 0x31d7ce0 writes cached velocity/speed fields and makes no physics-world
call. A nonzero readback from this function did not establish body integration.
Evidence: diagnostics/proxy-native-update/linear_velocity.asm.

## Confirmed cause in the legacy route

The multiplayer pose applier is the application-update trampoline. sp_window
restores its original code and the original callback for1000ms every10000ms.
During that time packets continue to arrive, but no native pose applications
can execute. This is a client application gap, not a network delivery stall.
The1000/10000 cadence came from the pinned reference used for the previous
stability recovery. Earlier continuous-swap tests failed. This investigation
preserved that cadence, ordering, native ownership and cleanup protocol.

Measured local baseline, with one simulated peer:

| Window | Duration | Packets received | Native pose updates | Proxy path | Remote target path |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 1007ms | 22 | 0 | 0.0000m | 0.6144m |
| 2 | 1013ms | 24 | 0 | 0.0000m | 1.2027m |

Evidence: recordings/network-test-20261101-110045-958835.log and
recordings/maintenance-window-investigation-20261101.json.

## Velocity-only coasting experiment

A developer-only FH6MP_COAST_WINDOWS=1 flag lets a bounded experiment set a
predicted world velocity on ONLY the retained proxy body just before unhooking.
The value is computed from the local interpolator, limited to5m/s, submitted
through the already-validated linear-velocity setter on the native application
thread, and acknowledged before unpatching. It remains applied after each
placement while armed, so a subsequent placement cannot zero it before the
window begins. The flag is cleared before hook reinstallation. Default is OFF;
there is no launcher switch and ordinary users don't get this behavior.

A native fixture verifies the setter gets only the extra body's interface,
aligned velocity data, and no calls after cancellation/unload. The native blob
still fits the existing4096byte RX page with unchanged control offsets. Host
window diagnostics increased stack use; spawn_once now links the already-used
standard Windows stack-probe assembly rather than omitting stack probing.

Live comparison:

| Window | Duration | Packets | Proxy path | Remote path | Velocity before/after |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 1007ms | 24 | 0.0000m | 1.2346m | 1.3280/1.3280m/s |
| 2 | 1004ms | 24 | 0.0000m | 0.6176m | 0.0881/0.0881m/s |

The setter was acknowledged in both windows. Nonzero velocity persisted in
readback, but authoritative proxy position didn't integrate. Velocity alone
therefore did not hide the pause in this setup. Don't enable it by default or
report this as a fix. Evidence: recordings/network-test-20261101-110326-168875.log.

The game screenshot showed free roam, not a pause menu. A read-only one-second
probe found18traffic cars,12with changed authoritative positions; some large
changes were streaming/teleports. That suggests other game updates continue,
but is not a direct measurement of the proxy physics clock or conclusive proof
of its activation rules. The unresolved assumption is that setting velocity
makes a no-driver type7proxy participate in normal physics integration.

## Cleanup and next research target

Both30second local trials removed the proxy, restored original code/callback,
released the allocation, survived another60seconds, and exited0. No physical
Windows PC was needed. The prior smoothing algorithm and session-cap removal
remain unchanged. Coasting is experimental/off, and maintenance cadence wasn't
shortened or disabled. The ordinary Windows package wasn't updated for this
investigation.

Next target: trace the proxy's native physics activation/update path, or an
engine-owned per-car playback path that remains active while application code
is original. Simply changing velocity or the network interpolation buffer is
insufficient for the observed gap. A future candidate should prove body/frame
integration and heading behavior before any default change. Also reseed the
pending playback view before reapplying the hook, to avoid replaying an old
snapshot on the first returning frame; that transition change is not yet made.
