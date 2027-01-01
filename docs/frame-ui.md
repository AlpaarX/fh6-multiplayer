# Chat delivery labels removed — published 1ccf4ddc8235, 2026-11-04

User confirmed chat appears and sends while hosting alone, then requested removal of the “not delivered” presentation. Chat now displays ordinary messages in white without delivery suffixes, including when no peer is connected. Colored system notices are preserved. Network acknowledgements and retry behavior are unchanged.

Validation: launcher/helper built; all six Windows chat fixture checks passed; Python suite ran 74 tests (one skipped). Signed launcher/helper pair and Windows ZIP published; exact live HTTP bytes and manifest signature verified. Linux immutable pair staged at build/launcher-runs/d759f07a6d81a907. Evidence: diagnostics/social/chat-no-delivery-20261104/. User confirmed on 2026-11-04: “works.” Solo chat now sends and displays normally without delivery labels or red failure coloring. This confirmation request is closed.

---

# Retired renderer reconnect fix — published 7f4a254fd038, 2026-11-04

Hosting starts the relay and local chat immediately, before another player joins. A renderer retired by a different helper build could remain resident with its hooks disabled. Loading that same DLL again does not rerun DllMain, leaving the new chat producer at WAITING with zero drawn frames. The keyboard intentionally refuses invisible chat input, so Y also appeared unavailable.

The renderer now exports FrameRendererEnable, and the helper explicitly resumes a matching resident renderer. Enable, disable, and installation are serialized; draw work is drained before changing hooks. Retired code stays resident and is never unloaded. Fresh renderer loads use the normal installation path. The host launcher now says “Server running” while waiting for the remote player and mentions Y for chat.

Real GPU regression tests explicitly retire the renderer, recreate the producer, resume the resident DLL, and verify chat/tag pixels across three cycles. Existing flicker-contention, per-present name projection, resize, stale producer, disconnect/reconnect, Present/Present1, and focus checks also pass. User confirmed on 2026-11-04: “chat appears now.” Current-game chat visibility is confirmed.

---

# Smooth name positions + text flicker fix — 2026-11-03

Published **ad4801898116**, signed and exact live HTTP feed bytes verified; Linux pair
staged. User confirmed the previous graphics-frame UI worked, then reported
low-rate name positioning and text flickering every 2–3 seconds. Fixes built
and fixture-tested; user has now confirmed the name-smoothing/flicker fix.

Name projection now runs inside every Present using current camera and native
proxy position, via safe read-only self ReadProcessMemory and the same validated
camera/proxy layouts in player_tag_sample.h. The helper's ~30Hz identity/source
publication no longer determines position cadence. Text rasterization remains
on the 33ms timer. FrameUI ABI2 publishes source base/owner/time; stale or invalid
sources hide the name. No engine function is called and no car state is written.

Renderer now keeps the last complete atlas/metadata snapshot when the producer
mutex is busy instead of skipping that game frame. The prior branch could omit
all UI for one frame during a 2MB publication. Existing focus/pause/disconnect
hiding and 500ms stale-heartbeat limit remain. This addresses a proven dropout
path; the user has now confirmed the smoothing/flicker fix.

frame_retire_previous safely invokes resident previous renderer's exported
FrameRendererDisable on a control thread before loading the new version. Old
code/resources stay mapped, hooks retire without unload. Same-version reconnect
continues working. Unknown unretirable versions refuse loading; the one known
pre-release unexported diagnostic was previously verified retired and is ignored.

recordings/frame-ui-smooth-name-fixture.log: actual GPU readback PASS for car
movement and camera movement between Presents WITHOUT any helper/atlas tick;
stale source and invalid physics layout hide the label. Eight forced publication
lock-contention cycles retain both chat and names with no dropped pixels.
Previous release's real resident hooks installed -> retired -> new hooks render
successfully in the same fixture process. All resize/stale/hide/disconnect/
reconnect/Present1 regressions PASS; focus unchanged. Python65 OK (1skip), builds
clean. No new live probe was run against user's active multiplayer session.

Next user action: on both launchers Disconnect -> Check updates -> reconnect;
check footerad4801898116, turn camera/drive and watch chat/name stability. No game restart
required for this supported upgrade. User performs all keyboard/mouse actions;
no subagents, no forced helper termination. Both active live game/helper left
alone. Details and exact hashes: diagnostics/frame-ui/published.json.

---

# Graphics-frame chat, names and players list

Published build **8893f9328c8b**, 2026-11-03. User chose graphics-frame rendering
for all three social UI elements. Update with Disconnect -> Check updates ->
reconnect on both PCs. Existing sessions keep using their old helper until
disconnected. Y opens chat, Enter sends, Escape cancels, and holding backtick
shows the player list. Pause/focus hiding and remote-car projection are kept.

## Implementation

`frame_ui_host.h` paints the existing outlined Unicode text into an offscreen
1024x512 BGRA atlas. A versioned per-game-PID mapping and mutex transfer that
atlas and panel/name positions to `frame_renderer.c`, an independent DX12 DLL
embedded in the helper. The signed updater still distributes exactly the same
two executables; the helper verifies/extracts its exact DLL bytes to a
content-addressed filename in the user's temporary directory, then resolves
LoadLibraryW in the target's actual containing module before loading it.

`chat_ui.h` now creates only a message-only timer window. It creates no layered,
topmost, click-through chat/name windows. Existing network queues, acknowledgments,
names, IDs, pings, notices, and keyboard handling remain. Input capture is gated
on successful graphics drawing, so an unsupported renderer cannot invisibly
consume chat keys. A disconnected, unfocused, paused or >500ms stale producer
draws nothing.

The compositor intercepts Present/Present1 and discovers the exact presenting
queue by following a backbuffer's final PRESENT transition through recorded
command lists to ExecuteCommandLists. Both classic and enhanced DX12 barriers
are handled. It does not choose the first available direct queue. The game's
Streamline swapchain proxy is unwrapped using NVIDIA's documented native-interface
GUID before selecting hook targets. See
[NVIDIA's third-party integration guidance](https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuide.md#53-how-to-check-if-sl-proxies-are-used).

Private commands upload the atlas and alpha-blend two clipped textured quads
into the current backbuffer and restore PRESENT state. Three independent slots
own command allocators/lists, fences, descriptor heaps, atlas textures and upload
buffers. Present submits without waiting; a slot is reused only when its fence
has completed. If every slot is busy, that overlay submission is skipped.
Submitted backbuffer/queue references remain retained until completion.
ResizeBuffers/ResizeBuffers1 and renderer retirement drain pending work before
releasing those references. No game executable instruction or native car hook is changed.
MinHook v1.3.4 is vendored with its license and pinned origin.

## Evidence

- `recordings/frame-ui-results.log`: hidden-window DX12 GPU readback checks pass
  for chat + name, player list, hidden UI, resize 1280x720 -> 1600x900, stale
  heartbeat, disconnect/reconnect, wrong target window, Present and Present1.
  Pixels outside the expected UI areas remain unchanged; focus remains unchanged.
- `recordings/frame-ui-fixture.bmp` and `frame-ui-players-fixture.bmp`: actual
  presented-buffer readbacks, visually inspected. They are not atlas-only previews.
- `recordings/frame-ui-live-probe.log`: supported running Linux game, 479 rendered
  frames in the ten-second sample, error 0, all rendering-stage trace bits reached
  (0x1ff), game alive after a further three seconds. No input or car hooks were
  installed by the probe. The existing multiplayer helper/session stayed running.
- The first live probe drew zero frames. Its hooks were retired through its own
  MinHook disable routine and the original five target prologues were verified
  restored read-only before the corrected DLL was installed. That probe and its
  exact DLL/map are retained under `diagnostics/frame-ui/`.
- Python suite: 65 tests, OK, one skipped. Native helper/launcher and fixture
  builds pass. `diagnostics/frame-ui/published.json` records signed publication,
  exact live HTTP feed-byte verification and Linux immutable staging.

## Current limits and lifecycle

This is the first graphics-frame implementation. The live probe validates DX12
rendering in the Linux game; full chat/input and two-PC Windows behavior still
require user confirmation. The prototype explicitly supports SDR RGBA8/BGRA8
backbuffers. HDR formats and device recreation are not implemented.

The initial compositor's per-Present GPU wait caused a confirmed multiplayer
performance regression: the user reported roughly60FPS/50%GPU while connected,
with performance returning on disconnect. The replacement removes that wait.
In the native GPU-gate regression, the old Present blocked802ms; the new Present
returned in0–1ms before the800ms gate opened. Pending-GPU ResizeBuffers1 and all
existing chat/tag/resize/reconnect/Present1/focus tests pass. This test proves
nonblocking submission, not a specific gameplay FPS; live performance after the
update still requires confirmation. Evidence: diagnostics/gpu-overlay-{before,after}.log.
The resource lifetimes follow the [D3D12 synchronization requirements](https://microsoft.github.io/DirectX-Specs/d3d/CPUEfficiency.html)
and [DXGI buffer reference requirements](https://learn.microsoft.com/en-us/windows/desktop/direct3ddxgi/d3d10-graphics-programming-guide-dxgi).

Disconnect hides text and releases helper-side bitmap/mapping handles. The DLL,
trampolines, queue references and private GPU resources stay resident until game
exit; they are never unloaded underneath a callback. `FrameRendererDisable` can
retire hooks on a control thread without unloading code. Updates retire a supported previous compositor through its exported
FrameRendererDisable control entry before installing the new version. Unknown
unretirable compositor versions require a game restart. Ordinary reconnects
with this same version work without a restart. A GPU timeout/device failure disables
further drawing and retains possibly in-flight resources.

Build the fixture with `make -C . frame-fixture`. Run its EXE from
`multiplayer/` under the isolated `/tmp/fh6-native-probe-tests` Proton prefix.
The graphics-only live diagnostic is `build/frame_probe.exe`; it never creates
cars, connects a network peer, or installs keyboard hooks.
