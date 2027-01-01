# Current handoff — launcher-only fast startup complete

## Result and live state

The installed Forza Multiplayer shortcut’s **Start game** now runs loading
spinner → native sign-in/Continue → drivable free roam outside the house.
The implementation sends no simulated game input. Direct Steam launches retain
normal logos, video and Start Game. Game assets, executable and saves were not
directly edited; normal native sign-in/autosave still operate.

FH6 Linux PID **728130**, Windows PID344, is parked outside Mei’s House and paused.
Press Escape to resume. The normal launcher runs behind the game without taking
focus (`fh6-launcher.service`). No user action or question is pending. The user
explicitly delegated game controls while away; operate autonomously as needed.
No commit, publication or release-manifest change was made.

## Final verification

Current immutable local folder: `build/launcher-runs/51119b2ddb8b22a3`.
Normal desktop launches passed twice with no game input during startup:
`launcher-state/logs/startup-20261109-003035.log` and `...003550.log`.
Both recorded Start1/Continue1, house preference1→0, released ownership, error0,
and dispatcher retired with active0/pending0. The repeated run stayed alive
beyond two minutes. Earlier ordinary throttle/brake inputs verified movement.
Final restart returned a clean parked spawn; no driving inputs followed it.

Direct Steam control PID727523 showed Playground Games and the original
three-entry intro, then waited at Start Game. No startup DLL was loaded, no
startup log/helper was created, the builder/Splash vtable stayed original, and
the default estate preference was1. Thus the override does not persist to Steam.
Evidence: `diagnostics/startup-20261109/desktop-final-proof/` and
`direct-steam-control/`, including screenshots, logs and completion.json.

## Implementation and contracts

- `startup_native.c`: original builder first; validate natural caller return
  RVA10FC2E2, unwound RDI viewport VT65AE9D0 and renderer VT65AF3E8 BEFORE mutation.
  Validate exact native records/flags/timings/paths. Swap complete0x110 records
  at config+0/+110, then count880→1. Preserve the spinner’s native six seconds,
  geometry, strings and references, plus all eight records for native cleanup.
  Restore the mutable builder callback by CAS; stale copies forward only.
- `startup_flow_dispatch_native.h`: native UI queue38D2730 and proven NativeWork
  clone/empty/invoke/type/destroy ABI. No vtable/code patch. Validate queue
  metadata, UI owner480 and AVUI domain. Locate, retain and release Splash only
  inside the UI callback. One pending job, tracked clones and retirement drain.
- `startup_flow_native.h`: full native Start525FD00(page,0), then Continue524E8A0.
  Preserve real profile initialization and readiness guards. SelectedIndex flags
  are WORD+0, index WORD+4, value QWORD+8; reserved high bits may be nonzero.
  Never call post-profile525DD90 directly or fabricate authentication state.
- `startup_house_queue_native.h`: before Continue, validate the retained page’s
  owner/service; native48319D0 obtains an owned GameEntryModule pair. One native
  setter1C5C1F0(false), readback and pair release happen on the same UI callback.
  Existing-profile, empty custom destination, offline and type guards remain.
  Already-false is a no-op; absent selector is allowed; wrong live type refuses.
- `startup_host.h` requires a valid fresh launcher ticket and supported PE/SHA.
  Full flow is enabled by default for that helper. Only explicit launcher Start
  invokes it; direct Steam handoff does not. The90-second exit observer now runs
  only with the research environment token, not ordinary desktop startup.

`run_launcher.py --local-build` stages current production binaries instead of the
old published manifest. Both matching installed shortcuts and the repo shortcut
use it. GUI reopening passes `--background`/SW_SHOWNOACTIVATE; explicit activation
remains foreground. No new user toggle or published release was introduced.

## Checks and identity

`make production` passed. `make startup-native-check` covers:
151 actual-native spinner/caller/lease/selection checks,280 dispatcher checks,
253 house preference/ownership checks, and14 Python launcher/process tests.
All passed. Native fixtures use isolated system Wine at
`/tmp/fh6-account-native-fixture`, with no game process or Steam-prefix access.

Final SHA256:
- DLL:299357a88e7bb10531a4c4b466b477e234deabc5043eb45cb60b0b91c2e2ad2a
- Client:52c5ddfba7d287b8b54fe2656a1ce6c77d47504e9021b37ae385927892f67aaf
- GUI:e2cc8649647249be134cfcb96c323e2b561f1a018ad68541b4225cc6fadca8e0
- Supported game:b8c18ec88ab3143da03c3bb9bd9d0761f23e00f809b1bd9d50cf07496e5d1ce5

## Failed paths to preserve as evidence

The old shared Splash Update vtable hook caused clean Exit0 even with automatic
actions disabled and ordinary keyboard input. It is retired and not included;
do not reintroduce it or the unused vtable-based house prototype. No underlying
integrity-check cause was established, and no checks were disabled.
NULL builder hung; very short durations/count0 caused GPU timeout102. Queued Stop
is not natural completion. Preserve the native six-second spinner lifetime.
Cua X11 capture returns black for this accelerated KDE Wayland window; that is
not proof the game is black. Use `spectacle --background --nonotify --activewindow`
and inspect the PNG, confirming which window was active.

Garage baseline `b6f40b84c1f5e691` remains recoverable. Purchases, paint and
thumbnails were not changed by this startup task. Direct server join remains a
separate unfinished roadmap item; do not describe fast startup as server joining.
