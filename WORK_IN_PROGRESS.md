Latest native garage result (2026-11-06): read-only UI-thread row observation
passes LIVE:58 CarRecord rows, one3176 match, game alive, original descriptors
intact. User may play again; no menu refresh pending. Portable and Windows ABI
fixtures pass. Value-only UI snapshot contract passes expiry/account/session/
room/generation/revision and malformed-row checks. No visible filtering yet.
Page+4C8 is VWPSeparatorPlacement, NOT a source collection. Other-page functions
with coincident offsets must not be called as garage group rebuilding APIs.
See docs/native-garage-presentation.md and PICKUP.md latest section.

Current garage work (2026-11-06): server inventory pages and complete-revision C
cache pass focused tests; capability8 negotiated independently of car admission.
Existing native garage owner verified without hooks/menu refresh; C typed locator
fixture passes. UI filtering, purchase interception and different-model delivery
remain unfinished. Running preview stays on prior binaries; see PICKUP.md current
section before any restart or DLL load. User may keep My Cars open.

Server owned-car admission now passes live: emptygarage ->403; one server-priced
purchase -> oneinstance/98456credits ->runningclient Car authorized. Evidence:
diagnostics/account-ownership-live-20261106. Previewf66ba1a9ea7b connected.
Native autoshow interception, garagefiltering and different-modeldelivery remain.
Pendinguseraction: Cars ->Change car, leavegridopen. See PICKUP.md for tracing.

# Work in progress (WIP)

Native server header milestone now visually passes: server name, money and level;
server purchase debit appears once, and leave restores the original header.
Evidence: diagnostics/account-trial-d1cqooze. Current game PID154564 alive.
Native garage/purchase routing and owned-instance enforcement remain. See PICKUP.md.

Development handoff and accumulated implementation notes. Older sections can describe completed or superseded work. Start with [TASKS.md](TASKS.md) for current tasks and [PICKUP.md](PICKUP.md) for the latest handoff. Detailed documentation is in [docs/](docs/README.md).


Server AI control is now implemented and locally verified: host `/npcs off`, `/npcs on`, `/npcs status`; saved host preference; native spawning blockers and one-time cleanup; restoration on disconnect. User confirmed traffic and Drivatars disappear/return. Full local server-policy toggles with a remote proxy pass. See [AI control](docs/world-ai.md); two-PC confirmation remains.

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

# Graphics-frame social UI published — 2026-11-03

User selected graphics-frame rendering for chat, above-car names and players
list. Implemented in frame_renderer.c + frame_ui_host.h + frame_ui.h; chat_ui.h
uses only a message-only timer window, no desktop overlay windows. Existing
Y/Enter/Escape, backtick list, projection, network and pause behavior retained.
Input hook requires successful rendering. Embedded DLL preserves signed
launcher/helper two-file ABI; MinHook license included in helper and ZIP.

Published signed build 8893f9328c8b; exact live-feed manifest/signature and both
executables verified, Linux immutable pair staged. Detailed report:
diagnostics/frame-ui/published.json. Current live helper/launcher was NOT
terminated or replaced. User next: Disconnect -> Check updates -> reconnect on
both PCs, then verify Y chat / above-car name / hold backtick list. TWO-PC
confirmation pending. No keyboard/mouse automation, no subagents.

Actual hidden DX12 GPU readback fixture passes chat+name, list, pause/hide,
1280x720->1600x900 resize, stale producer, disconnect/reconnect, wrong window,
Present and Present1, unchanged outside pixels and unchanged focus. Images
recordings/frame-ui-fixture.bmp and frame-ui-players-fixture.bmp inspected.
Python65tests OK (1skip), native builds pass. Actual Linux game graphics-only
10s probe:479frames,error0,trace1ff,aliveafter3s; old multiplayer session retained.
First probe0frames: Streamline proxy + enhanced barrier compatibility corrected.
First DLL's hooks retired through its own MH_DisableHook control thread; all5
original patched prologues verified restored before corrected DLL installed.
Current renderer SHA 1f94acbd5485338b2d9cd198a22ec3acb77464bb553d2d24a9f51565d48c49b3; remains resident in game.

Read frame-ui.md for lifecycle/limits: same-version reconnect supported; DLL
and private GPU resources remain resident until game exit; no backbuffer refs
between successful frames. SDR RGBA8/BGRA8 only; HDR/device recreation pending.
Prototype waits for GPU per frame, performance comparison not established.
Do not install another different renderer DLL into this game session without
retiring current hooks via FrameRendererDisable or restarting the game. First
diagnostic DLL is retained but disabled. No car hooks/network peer/input hooks
were installed by graphics-only probes. All actual car work remains current
helper's responsibility. Native minimap and tire/world work remain deferred.

---

# Active user request — 2026-11-01

User asked implement plan items 2 (automatic reconnect + local car changes),
4 (paint/livery/wheels/upgrades/tuning replication), and in-game text chat.
Chat initially T then user changed binding to **Y**, Enter send/Escape close.
User applied a livery to current Silvia specifically to test replication.
Do not stop at partial work. No subagents authorized. Keep progress <=60s.

Current implementation/build (NOT yet packaged for delivery):
- pose_network.h now sends latest local owner's pose rather than requiring old
  owner; missing local player sends LEAVE once and keeps receiving/waiting.
- sp_network in spawn_once.c now persistent waiting/rejoin loop; native proxy
  lifetime cleans up before a retry. sp_live allows moving local player in
  network mode, restarts on identity loss; short1s watches for automatic
  transitions,60s final for manual stop or final bounded test cycle.
  FH6MP_TEST_CYCLES (set1 by run_network_test) bounds tests without production
  session cap. Needs live rejoin AND local car-change tests still.
- launcher.c recognizes intermediate survived_1s, keeps Disconnect available
  during automatic removal, waiting/reconnect status. Native relay now forwards
  validated aux packets ONLY for registered pose peer+stream+address.
- session_wire.h / session_protocol.py FH6AUX01 header52, payload<=1024.
  Chat UTF8<=512 bytes, strict invalid/control rejection; ACKs, spec kinds.
- chat_ui.h Win32 layered NOACTIVATE transparent overlay, low-level keyboard
  hook restricted to foreground GAME PID. Y/Enter/Esc; host UI thread; outgoing
  queue8, logs8, own reliable delivery status. GDI + user32 linker. Keeps focus.
- session_network.h chat ACK retry250ms*12, stream-aware dedup, scoped peer.
  Includes customization_network.h after session_send. net_aux_tick receives
  process/player for read-only local capture. net_poll demuxes larger aux UDP.
- CHAT LIVE PASSED user confirmed typing+echo and NO game controls receiving
  keys. Trial recordings/network-test-20261101-123035-924756.log: CHAT_OVERLAY
  readyyes, CHAT_RECEIVED greeting, SIMULATED_CHAT_RECEIVED bytes5,
  CHAT_DELIVERED, CHAT_RECEIVED echo11. Removal+60s survived nativeexit0.
  Raw uninterrupted timing gate false (focus/user interactions), preserve it.
- 29 Python tests passed BEFORE latest customization code; native module
  fixtures ALSO passed latest full custom import. Need rerun Python suite.

CUSTOMIZATION discovery/implementation:
- Current player owner0x592a24a0 info0x3ffa2d9b0 (PID14690 still game).
  info+298 points current native appearance resource0x3b0ec9470 after livery.
  Resource type+60==2, id+8c4222, input stream +a8=0x14da18e08.
  Stream vt base+6bc9108, buffer+30, length+38, cursor+40, capacity+70.
  Current real serialized livery49327bytes, starts `vlrc`, version2 at4,
  carID4222 at16. **+18 is unrelated tree object, NOT payload**. Correct
  blob diagnostics/customization/current-livery-payload.bin (overwritten with
  correct buffer); earlier wrong capture saved as stream-associated-object...
- Native memory stream constructor base+2bbf760(out,size,flag1), size0x78,
  allocates OWN buffer+30; base constructor sets refcount+8 ZERO, so call
  native vtable+10 AddRef once before transferring key ownership.
- Native payload request wrapper base+4912530(ref,key,flag0) consumes native
  key strings + ref fields after cache submission, resource retains stream.
  key0x68: DWORDtype2, native stdstring at8, DWORDvariant1 at28,
  DWORDcarID at2c, zeroGUID at30, stream pointer48, other refsNULL.
  cache name must UNIQUE content-derived `FH6MP_ID_FNV64` rather than constant
  UGCPayload (cache lookup compares type/name/variant). Host fills API cache name.
- portable parts/tuning block descriptor first0x258 bytes is numeric, pointer
  free. `car_spec.h`/py header32 FH6SPEC1 version1,carID,parts600,appearancebytes,
  flag1 iffappearance. validate part IDcells2..0x198/4 <=0x10000000 orFFFFFFFF;
  tuning48floats (0x198..258) finite abs<=1e6; vlrc version/id match. Cap16MiB.
- remote_model.c PIC preparer in third RX page: standard model resolution and
  stock setup, optional spec valid, copy numeric600 bytes, construct native
  memory stream, deep-copy livery bytes into native-owned buffer, length set,
  cursor0, build typed key + native string, native payload load. No wire pointers.
- RemoteModelApi fields extra MemoryStream,PayloadLoad,cache_name48.
  SpawnCommand remote_spec pointer/bytes still<=1024. Host remote source copied
  by module_allocate into SEPARATE remote RW mapping; module_route.spec_allocation
  freed after native refs unload and callback restoration/quiescence. Does NOT
  let game cache retain helper memory; native stream owns independent buffer.
- build_spawn_hook.py puts remote object's .text/.remote/.rodata in third page
  at8192; main code/constants remain first4K. Blob9340B, alloc12288. Main command
  control/vtable/API unchanged4352/6144+8/7000. Extra mapping standalone RW.
- spawn_once.c sp_verify_customization verifies created numeric600 block and
  ACTUAL loaded appearance stream bytes match mapped received spec. Prints
  NETWORK_CUSTOMIZATION_RESULT verified=... bytes generation.
- customization_network.h captures current local specs read-only every1s,
  snapshots compare descriptor/res pointer; sends manifest24, chunk16+<=1008,
  ACK16, CRC32, bitmap reassembly, final COMMIT ACK.4chunks/40ms ~100KB/s;
  relay aux cap256pps/peer leaves room for reverse transfer ACKs and chat.
  New remote completed generation triggers safe proxy reload even same carID.
  Local export env FH6MP_SPEC_EXPORT writes .tmp then MoveFileEx atomic.
- car_spec.py, customization_peer.py simulated compatible reliable transport.
- pose_demo_peer --spec-file loads portable file, SpecTransfer handles incoming
  native aux and sends its own specification. --chat remains working.
- run_network_test.py --customization forwards flag in background mode, sets
  spec export = anchor.with_suffix('.spec'), supplies --spec-file to demo;
  also --chat flag. Needs actual integration check for new options.
- New test_car_spec.py has C validator crosscheck, loss/duplicate/commit ACK
  loss, badCRC/oversize tests. NOT RUN YET.
- Latest native module fixture PASS:
  recordings/spawn-module-fixture-20261101-124134-118011.log exit0.
  Includes MODULE_FIXTURE_PORTABLE_PARTS_LIVERY_NATIVE_STREAM_OWNERSHIP=PASS,
  validates native temp stream and extra mapping cleanup with real generated
  PIC code + mocked APIs. Full previous fixture suites pass.

NEXT:
1. Run Python suite and inspect option forwarding. Fix bounded issues.
2. Live local customization test `python3 tools/run_network_test.py
   --customization --chat --seconds90 --background` after checking no active
   service/helper. This mirrors user's current livery onto simulated peer's
   same Silvia. Require NETWORK_CUSTOMIZATION_RECEIVED and RESULT verifiedyes,
   user visual livery confirmation, normal unload/restoration+60s survival.
   No live native custom attempt yet; stop after3 failed fixes per user rule.
3. Add bounded --rejoin harness/test (FH6MP_TEST_CYCLES2, first demo leaves,
   wait2-3s then second demo newstream samepeer; native stays alive). Test
   peer rejoin. Need a user-assisted actual LOCAL car change while trial runs
   long enough (e.g120s) to prove latest local owner and peer model remain.
4. Native launcher --self-test should exercise aux forwarding; add one case
   to launcher_tests.h (not done). Can run isolated existing /tmp testprefix
   Proton directly --self-test, see launcher.c argument. Never test in game
   prefix or kill live native helper. make launcher linksGDI already.
5. Fix any issues, final independent cleanup via verify_module_route.py,
   docs/PICKUP/README, Windows ZIP. Reopened GUI is immutable old build so
   user must close/reopen after delivery. New Windows features not live-tested.

GUI chat currently has fixed35px rows (long-message wrapping limited), keyboard
capture user-confirmed functional. No Cua skill needed/used this turn.
Do not accidentally switch back to T. Do not claim timing gate passed if not.
No active native test expected now; last chat trial finished. Check first.

## 2026-11-01 13:20 UTC — chat confirmed; livery crash isolated
- User confirmed Y opens chat, typing/send/echo work, and only chat receives
  keys while open. Chat live verification complete; key remains Y.
- First actual livery import crashed simulation with FHE21 (null read in
  livery render access); cached main window remains but crash modal reports
  termination. PID14690 and owning helper31959 still alive. NEVER kill helper:
  pending native request0x3ff75bd60/load4 needs game exit to release ownership.
- Pending user approval (already asked): close crash dialog and relaunch after
  fix, or user handles restart. Do not repeat question or click Exit before reply.
- Correct native payload request size is0x70, includes DWORD+68. Updated key
  initialization accordingly. Added resource load call332f5a0 with global
  manager+a967ef8 matching stock loader. Require resource renderdata+120 before
  native car factory; error22 refuses safely if missing. Live fix NOT tested.
- Native isolated fixture PASS all checks including new
  MODULE_FIXTURE_UNREADY_LIVERY_REFUSED_BEFORE_FACTORY; log
  recordings/spawn-module-fixture-20261101-131613-485977.log exit0.
- Portable spec partIDs end0x1a0;46 tuningfloats follow. Added regression for
  real Silvia FFFFFFFF sentinels at198/19c. Full32 Python checks PASS with
  loopback sockets available. Sandbox-only run had socket permission errors,
  reran outside sandbox successfully; no code failures.
- Native launcher --self-test PASS including new registered-peer auxiliary
  chat/customization forwarding, no pose keepalive and address/stream rejection.
  Report launcher-self-test.log (isolated /tmp test prefix).
- run_network_test.py now supports --rejoin: testcycles2, restart simulated
  peer with fresh stream only after first native cleanup survived_1s=yes;
  30s cooperative-stop fallback if cleanup does not finish. Syntax/CLI checked;
  live rejoin not run. Customization test now requires actual verified result
  before overall pass (previous overall gate omitted customization condition).
- Next: approved close crash modal, wait helper natural exit, relaunch unchanged
  Steam shortcut/prefix. Then guarded livery live test, visual match, followed
  rejoin and actual local car change. No new Windows package until live fix passes.

## 2026-11-01 14:36 UTC — livery visual failure; STOP further loader fixes
- User authorized closing/restarting crashed game, then closed it themselves.
  Old PID14690 and helper31959 exited naturally (no forced termination).
  Steam shortcut launch initially waited on old prefix because idle launcher
  PID25137 remained open. User closed launcher and returned to Solo parked.
  Current game PID35885; current player0x3575d050 info0x3ff8e9120;
  module0x3f8a02400. Rediscover on restart.
- First restarted local customization trial142401 stopped BEFORE game writes:
  saved livery uses readonly stream vtable base+6bc9360, not editable6bc9108.
  Verified native methods share buffer+30/length+38/cursor+40. Readonly stream
  has NO capacity at70 (different subclass fields). Capture now accepts BOTH
  exact verified vtables, capacitycheck onlyeditable; checks stream/buffer/len
  unchanged after copying. Rebuild passed.
- Trial142618 created/removed moving Silvia safely; input parts600 and rawvlrc
 49327 bytes exactly matched, cadence max112ms,2390approxnativeupdates, cleanup
  normal+60s survival. USER: car visible but livery differs, specifically decals
  different/incomplete. Do NOT treat matching input as successful appearance.
  network-test-20261101-142618-708028.json updated passed=false and visualfalse.
- Diagnostic trial same build90s succeeded lifecycle, userpausedgap2949ms;
  did not constitute loader fix. Snapshots diagnostics/customization/compare-*
  and render-compare.json compare local and spawned appearance objects.
  Local source savedresource0x294884000, stream0x294695790 buffer0x45777f10,
  payload49327 vlrc2 car4222, native nameLivery_4222_20261101121521.
  Localresource variant88=4 (afterload), trailingc8=4661. Earlier live-applied
  source in old session variant1; don't assume allresources use1 permanently.
  Imported afterload variant4 too, so merely changingvariant NOT justified.
  Source renderobj flags+8=4, decal vector pointers10..60zero, texture refs at
  e8 etc NONNULL. Imported flags+8=0x66, decal vectorsNONNULL, those texture
  refsNULL. Localresource100/108/110 hasstate absentimport; source1d0=14,
  imported1d0=0. Semantics notfully proven. No direct gamewrites diagnostic.
- Native actual resource loader vt+d8=4917f10: type2 chooses b0texturestream
  ifavailable, otherwisea8vectorstream; importedvector decoded4933770. Then
  calls49358c0,492a320,4924780; does NOT invokeSubmitLiveryRender4937160.
  Stream native e0 sets readmode+10=0; both editable/readonly share serializer
  vfunc1e8 and b0, so stream readmode wasn't missing. Constructorflag1 is
  growthstrategy not serializationdirection. Do NOT flipthisflag guessing.
- Added RemoteModelApi livery_render ptr4937160; imported resource+d0, dirty1
  AFTERresource ready, beforefactory. Native routine normal job queue retains
  ownrefs (do not pass helper pointers). Isolatedfixture143438 allPASS, validates
  imported-only target, afterload ordering, skipped on failed renderdata.
- Trial network-test-20261101-143540-196161.log uses this render-submit version;
  user confirms STILL decals differ. THIRD unsuccessful livery fix threshold:
  per user's AGENTS, STOP further loader fixes and name doubtful assumption:
  **rawvlrc input contains everything needed for visiblelivery reproduction**.
  Tolduser stoppingnativechanges, finishingcleanup, notshippingexperimentalZIP.
  Currenttrial60s peer then60s survival; mustverifyfinishbeforefinalresponse.
  Do not killhelper. Existing WindowsZIP stilloldstable release, unchanged.
- Renamed misleading native proof to NETWORK_CUSTOMIZATION_PAYLOAD
  verified=yes visual_match=unverified. Harnessnowrecords
  customization_payload_verified and customization_visual_verified=None.
  Overall automatedpassed is NOT visualproof; annotate actualtrialfalse.
- Chat Y/Enter/Escape USERCONFIRMED works and swallows gamekeys. No newpackage
  delivered; reconnect/localcar-change tests stillpending. Do NOTmarkwhole
  featuregoalcomplete. Need changed plan/usersteering before moreliveryfixes.

FINAL cleanup:143540 trial exit0, native removed, restoration/free PASS and60s survival PASS. Independent verify_module_route PID35885 PASS alloriginal/code/callback/module/noextra type7. Service inactive. Visualtrial annotatedfalse. No active helper remains.

## 2026-11-01 14:51 UTC — investigation resumed; direct-copy control PASS
User confirmed ownliverycorrect and explicitly requested continued investigation.
- Added --module-copy-trial mode2 on engine callback, 60s hold then60s survival;
  skips remote model/livery import completely, uses existing native descriptor
  copy and its retained appearance resource. Commandrun_spawn.py--module-copy-trial.
  Log spawn-module-copy-trial-20261101-144047-083412.log PASS ready/remove/
  restore/free/60s; USER visual: Yes decals match. Isolates fault to import,
  not no-driver type7 renderer or allocator. No localcar/save edits.
- Read ONLY matching saved livery container. C_livery compressed fileheader
  (11550,49327), zlib from+8 decodes EXACT transferredvlrc bytes (sha256
  f60a10d0666aa3f3555f3683fdc4cbcee04d03ccd8104c455d006b394b851a5d).
  No missing file data. Containeronlyheader,C_livery,bigThumb.webp. Did NOT
  modify saves. Saveddecodedbin in diagnostics/customization/.
- Native stream importer function actually starts4912ce0 (NOT4912cf0; thatis
  interiorinstruction). Signature outref,nativestring,streamref. It constructs
  type2, variantsentinelFFFFFFFF, ID0, GUIDFFFFFFFFsentinels, and increments
  globalresourcecounter8fbb8e8 into key+68. Calls4914ac0 flag0, which constructs
  native resource. Separate resource_load332f5a0 stillneeded.
- First canonical-import trial144519 failed: I mistakenly treated input stream
  ref as borrowed and released aftercall. FULLfunctionepilogue4912edc derefs
  incomingstreamref and releases via vtable18: IT CONSUMES THIS REFERENCE.
  This caused double release, payloadverifyNO then FHE21 ACCESS_VIOLATION_DEP,
  EXCEPTION_INFO0x00000145eaa38e00. Acknowledged mistake plainly to user.
  Mock initiallyborrowed too -> fixturepassdidNOTtestrealownership semantics.
  Crashsummary canonical-import-crash.json; full relevant disasm function
  epilogue in payload-load-body.asm. Nativeownerremainedalivependingcleanup.
- Corrected actual code removes extra release after native4912ce0. AddedRef
  beforecall stillneeded (constructorrefcount0); importerconsumesour1, cache
  keepsindependentref. Native string argument borrowed, destroystringaftercall.
  fx_payload_load now simulatesCONSUMPTION releasingstreaminside mock; fixture
  checks one streamrelease, fullfixture145019 PASS. This correction NOTliveyet.
  remote_model.h SpPayloadLoad now3pointerargs; spawn_onceapi RVA4912ce0.
  Existing livery_render4937160 and readinessguard remainafterresourceload.
- Userclosederror dialog manually after two Cua Exitclicks hadnoeffect.
  GamePID35885 exited; fh6-network-test inactive; owninghelperexited naturally,
  noforcedkill. Originalcode restoration notapplicable afterprocessdestroyed;
  allocation releasedbyOS. NEVERclaimnormalunload forcrashedtrial.
- Relaunchrequested through same Steam shortcut URI16108024039066304512.
  Cua recovery session ended, daemonleftalone. Pending asyncuser question:
  afterForzarestartbackinSolo parked? optionsReady/Stillloading. Needanswer
  beforelivecorrectedownershiptrial. No more nativechanges whileawaiting.
- New WindowsZIP stillNOTupdated. Chatconfirmedpreviously; reconnectactualcar
  change tests stillpending. Entireuserfeaturegoal incomplete.

## Corrected importer live outcome and new community-livery clue
- Current gamePID39510, player0x3cd27cd0, module0x3f8a02400. Trial145424
  corrected native4912ce0 consumedstream ownership succeeded spawn/motion,
  payloadbytesmatch, normalunload/free/restoration+60s survival. User says
  decalsSTILLdiffer. JSONannotatedvisualfalse/passedfalse. Independentcleanup
  proof livery-corrected-import-cleanup-20261101.json alloriginal/noextraPASS.
- Importedresource0x3f8a11820 (duringtrial) ordinal4662 vs source4661,
  variant88=4both, source/rendertexturecomparison savedcorrected-import-
  comparison.json. Three texture-refslots at render+e8+i*58 nonNULLsource,
  NULLimported. Labels render_flags+8 notproven; DO NOTuseasreadinessflag.
  RenderobjectAddRef at4929660 uses+e70, NOT+8.
- Do NOTimplement blindlywaittexturepolicing: earlieridea nativefactory
  convertsbakedtextures was notproven. Native4916b80 readsresource+1d4, NOT88.
  Nativefactory2ab55xx if1d4==1 callsCarDataAssign4913c90 with4. Thatfunc
  serializesCCarLivery vectorstream via4928660 and copiesCCarLivery+68 ref
  into key+60. 4928660 serializes4933770, NOTbakedtextureexport.
  Native4919480 resetsresource1d8 and calls4936d90. Needtracecompletepipeline,
  no more speculative livefixes. Current native code stillcorrected4912ce0
  plusrender_submit4937160, featureexperimental/notpackaged.
- Usernewinformation: livery was downloaded from community. Answered itCOULD
  affectimportbutNOTproven. Asked asynccompare: keepdownloadeddesignsaved,
  temporarilyapplyonebasicshapeusercreates, returnSolo parked; optionsReady
  orKeepinvestigatingdownloaded. Awaitreplybeforetrial. Direct-copycontrol
  alreadyUSERPASS, so display/extra-car support good; importerstateproblem.
- No active helper. No save/account/prefix edits. WindowsZIP unchanged.

## Two-PC retest package prepared (user paused livery investigation)
- User: forget liveryfornow, wants2PCmultiplayer and asksupdatedlauncherneeded.
- PreparedupdatedpackageincludingchatY/reconnectimplementation; customization
  nowEXPLICITOPTIN viaFH6MP_CUSTOMIZATION=1. customization_receive/tick return
  immediatelydefaultoff. Local--customization harnesssetsenvonlytestchild.
  NormalLANlauncherstockremoteactualmodelpathkept. Noexperimentalappearance
  import/transmission indefaultlauncher. Upgrades/tuningalsodisableddefault.
- make launcher cleancompile; py_compile runner/packagepass; ZIPtestzipPASS;
  archivedEXEs byteequalcurrentLinuxbuild binaries. UpdatedpackagedREADME
  chatkey, defaultoffcustomization, remainingWindows2PCvalidationstatus.
- Linuxlauncher openedmatchingnewimmutablebuild (PID41371), game39510alive.
  NoHost/Connectclicked; userwillstartLANsessionthemselves. Nativeownerinactive.
- fh6-launcher-download user service restarted4h sameexisting8765interface
  192.168.0.135. NewprivateLANURLreportedtouser; contentdownloadverifiedexact
  updatedZIP89858bytes. No firewall/prefix/save/accountchanges. Olddownload
  expiredruntime, oldURLdoesnotwork.
- Pending oldasynctemporaryselfmadedecalquestionNOWSTALE: userpausedthiswork.
  DoNOTspawnlocaltestifthatoldreplyarrivesunlessuserresumesliveryinvestigation.
- ZIPbuild/forza-multiplayer-windows.zip nowupdated(twoPCretetcandidate). Both
  EXEs mustupdateonWindows; extractnewfolderpreservesoldconfig. LinuxGUIalready
  matching. UsernextdownloadZIP,HostLinux/ConnectWindows,Ychat.

## Normal disconnect delay shortened
- Userreportsdisconnecttoolong. Foundhardcoded60s postcleanupwatch alsoin
  normalmode6launcher sessions. Added sp_cleanup_watch_ms(mode,final,diagnostic):
  normalnetwork1000ms; automaticreload1000; boundedlocalfinaldiagnostic60000;
  nonnetworkdiagnostic60000; hotkeyintermediate1000. Nativeunload/quiescence/
  module_release checksunchanged. Neverbypasssafeunload.
- NewSP_FIXTURE_NORMAL_DISCONNECT_SHORT_DIAGNOSTICS_LONG PASS plusallnative
  fixtures, logspawn-module-fixture-20261101-152259-027111.log exit0.
- AddedSPAWN_CLEANUP_CHECKseconds, GUI final1sstatus, removedmisleading60snormal
  text. PackagedREADMEupdated. make launcherPASS; rebuiltZIP90043bytes;
  ZIPtestzipPASS; LANdownloadbyteequalPASS viaexistingURLsamepath.
- Current userLANsessionoldimmutableGUI41371/client41725; currentlognative
  unloadstate5ticksstalleduntilgameresumed, thennormalunloadcompletedandold
  60swatchstarted. Warnedresumeifpaused. Noerror dialog inCua windowinventory.
  DidNOTkillorhotpatchactivehelper. Newshortwatchappliesnexthelperlaunch.
- Userneedsclose/reopenLinuxlauncherafteroldsessionends, andWindowsdownload
  latestZIPsameexistingURLextractallfiles/reopen. ExistingGUIcannotreplaceits
  immutablehelpermidcleanup. Liveryoptin/defaultoffremains; userpausedresearch.

## ChatGPT keyboard input problem — recovery pending app restart
- Usercannot type/CtrlV inChatGPT; contextmenuPasteworks. Otherapps accept
  typing. DoNOTclaimthechatWH_KEYBOARD_LLhookcausedthis; rootcauseunconfirmed.
- Addedread-only-no-game --chat-off nativeentry beforemutex: FindWindowW
  FH6MPChatOverlay, PostMessageW WM_CLOSE. run_spawn.py optionadded. Executed
  samegameprefix; firstCHAT_DISABLE_REQUESTED=yes; secondno-overlay confirms
  closed. NativeUI WM_DESTROYpostsquit, loopunhooks LLkeyboard. Multiplayer
  client42548andcarssessionleftalive. Userstillcouldn'ttypeafteroverlayclosed.
  CurrentLinuxingamechatoffuntilnexthelperstart. No chat_ui.h changes made.
- NativeX11 actualkeyboardfocus andNET_ACTIVE_WINDOW both16777220ChatGPT,
  so compositorfocusownerisapp. Cua app snapshotcomposerempty; attempted
  unsent'a' viaforeground press_key butnotvisiblyinserted. Backgroundrefused.
  TriedViewmenupixelactionbutnomenuopened; UIautomationeffectunverified.
  NOmessages sent, noapprestart, noaccount/settings/gamechanges.
- AppliedOpenAI Docsskill(search+fetchofficialtroubleshooting), noexacttyping
  rootcauseestablished. NeednormalChatGPTapprestartafterturnends; usermust
  doappclose/reopenbecausewewouldinterruptthisactivechat. Don'trestartgame.
  Cua keyboardrecoverysessionended;shared daemonleftalone.
- Currenttreebuildspawnexeincludes --chat-off utility; packagedZIP90043bytes
  previouslypublisheddoesNOTincludeutility(changeirrelevantWindowsbehaviour).
  CurrentGUI41371oldimmutablealreadydoesn'tfastdisconnect untilreopened;
  packagecontains1sdisconnectpolicy/customizationdefaultoff/Ychat.

## Two-PC feedback — 2026-11-02
- User switched to CLI after unresolved ChatGPT-only keyboard issue. Do not
  continue app recovery or claim an established cause.
- LAN movement improved but still visibly jittery, especially when driving.
  Different remote models work correctly on both PCs (user confirmed).
- User reports remote cars silent, wheels not animated, no map/minimap peers,
  and independent NPC/destruction state. Current NetPose carries car ID and
  rigid transform only: these additional states are not transmitted. Native
  sound/animation/map integration still requires investigation; do not claim
  that adding wire fields alone enables those systems.
- Chat transport works both directions, but overlay visible only on Linux.
  chat_ui.h uses a separate layered topmost desktop window, not game rendering.
  Windows fullscreen occlusion is a hypothesis, not confirmed. Next bounded
  display check: Windows borderless/windowed mode, focus game, press Y.
- Priorities: diagnose Windows visibility and driving jitter first; then remote
  wheel/steering/engine presentation; then peer map markers. Shared traffic and
  destruction require a separate authority/event design, not smoothing changes.
- No native/game/process/launcher changes or live tests in this feedback review.
  Livery investigation remains paused; customization stays default-off.

## Signed launcher updates implemented — 2026-11-02
- User prioritized remote updates before movement/chat/world features. Added
  stable Windows starter (launcher_updater.c) packaged as ForzaMultiplayer.exe;
  original UI is launcher-ui.exe in signed immutable release directories. Each
  start checks host; Check updates relaunches starter only while no child active.
  Existing GUI is activated without updating. No game/helper force-stop.
- RSA-2048 PKCS1/SHA256 signed bounded manifests, pinned publisher public key,
  exact size/hash verification of both executable files and cached releases.
  Interrupted/tampered/offline download retains installed version; corrupt local
  release refused. Root launcher.ini/logs persist outside release directories.
  New persistent publisher key mode0600 NEVER packaged; missing/replaced key is
  explicitly refused after identity established. Stable starter does not update
  itself in this first format. See launcher-updates.md for maintenance details.
- Package builder publishes build/launcher-updates automatically; version is hash
  of GUI/helper digests. Atomic immutable directory publication and latest-file
  replacement; manifest/signature mismatch during publication falls back safely.
- Installed/enabled persistent user fh6-launcher-download.service, same existing
  LAN address192.168.0.135 port8765, no firewall changes/no expiry. Narrow routes
  use stable token in launcher-update-host.json. Old temporary URL superseded.
- Compiled starter isolated-Proton integration PASS: signed initial/upgrade,
  truncated/wrong-hash/bad-signature rejection, old/current dirs retained, settings
  unchanged, offline installed fallback, corrupt-cache refusal. No game access.
  All Python regressions: 34 tests OK, native opt-in suite separately passed.
  Published ZIP99830bytes: live LAN byte match, ZIP integrity, signed manifest
  endpoint, private key exclusion PASS. Native Windows first-open still pending.
- Windows needs ONE final starter ZIP install to a new folder; choose game once
  or copy only old game= config line. Next releases require reopen/Check updates.
  Linux uses local new builds on reopen as before. Current game/session untouched.
- Also corrected remaining outdated launcher Disconnect text claiming60seconds;
  native short postcleanup policy unchanged. Livery work remains paused.
- Rebuilt launcher native relay/cooperative-stop self-test EXIT0 in isolated prefix.

## Modern launcher UI and first remote release — 2026-11-02
- User requested a modern interface as the first updater test. Reworked native
  launcher into a dark 720x696 layout with game/server/status cards, mint Connect
  action, muted labels, rounded owner-drawn buttons, hover/pressed/disabled/focus
  feedback and flat padded edit fields. Native edit controls/tab-space handling,
  command IDs, game/session lifecycle and settings paths retained.
- make launcher clean PASS (no warnings). Existing compiled launcher relay and
  cooperative child stop self-test EXIT0 in isolated updater test prefix.
- Used superset-computer skill/Cua0.22.1 to inspect an isolated --fixture-ui window
  PID6396, native41943043. Render screenshot verified readable/full bounds, saved
  recordings/launcher-modern-preview-20261102.png. Cua background/foreground
  Room-key clicks reported unverifiable and made no visible change: do not claim
  interactive click validation. No real game/helper used by preview or tests.
- Published signed release899a09fbc92c (full hash in build/launcher-updates/latest.ini).
  Previous starter ZIP extracted to /tmp/fh6-modern-update-client and its compiled
  updater fetched THIS new release over actual192.168.0.135:8765 endpoint using
  --update-fixture. New UI byte-equal current build; settings byte-unchanged;
  previous release retained. All PASS. New starter ZIP101460bytes.
- Windows user can now click Check updates while disconnected, or close/reopen
  their installed root ForzaMultiplayer.exe; no new ZIP needed. Linux reopens its
  local launcher for new build. Game/session/appearance code unchanged.

## Steam launch blocked by idle launcher — recovered and handoff fixed
- User interrupted smoothing/chat work: Forza would not launch from Steam.
  No smoothing/protocol/native movement changes were made. Optional Windows
  fullscreen/borderless question remains pending; do not let it replace this issue.
- Observed Steam Proton waitforexitandrun stalled in wineserver -w, with native
  GUI8042 in the SAME game prefix and no game/helper. Verified installed Proton
  script explicitly waits for all prefix processes before starting the target.
- Added --close-launcher utility (WM_CLOSE, normal cooperative path), verified
  no game/helper, then closed only idle GUI. Retried existing Steam URI; actual
  gamePID9730 started. No launch-option/prefix/save/game-file edits or gamekill.
- Permanent Linuxwrapper monitors only exact-prefix Forza and pending Steam
  loader commands. On Start-game request or external Steam wait, it sends guarded
  --yield-for-game native WM_APP+41. UI refuses if its child exists; otherwise
  saves settings/closes. Wrapper stays alive while prefix releases and game
  starts (up to120seconds), then reopens GUI. Existing helpers are never killed.
  Preexisting queued Steam launch delays GUI startup. Pending marker prevents
  a second launcher click from stopping the scope during handoff.
- Python policy/exact-prefix detection regressions passed; overall36 tests OK
  with compiled updater suite opt-in skipped (previously passed separately).
  Native idle GUI handoff/relay test run in isolated /tmp prefix; see turn output
  for final native result. No full game-restart test performed: current game left
  running. Root recovery verified game alive + one Linux GUI + zero helpers.
- Reopened corrected Linuxlauncher service. Published signed launcher binaries
  via existing feed; Windows change is utility-only and not required to play.
  First subsequent normal Steam launch is the remaining real handoff validation.
- Isolated native handoff initially timed out under Proton run (prefix/session
  initialization while UI alive). Retrying ONLY the command with runinprefix,
  matching the real wrapper, succeeded EXIT0 and fixture UI exited. Do not call
  the initial timeout a native handoff failure. No forced game/helper termination.
- Refined pending detection to require actual exact-prefix wineserver -w as well
  as target Proton launch command; the parent retains waitforexitandrun after
  startup, so its command alone would falsely treat normal game exit as a launch.
  Regression for that distinction PASS; five launcher process tests PASS.

## Windows invisible chat overlay — candidate fix published, user check pending
- User confirms messages work both ways but Windows overlay invisible in BOTH
  windowed and fullscreen. Fullscreen-only hypothesis is insufficient; no claim
  of actual Windows root cause without its window/log evidence. Smoothing paused.
- Found generic selection failure: first visible unowned game window accepted
  without client-size checks. Tiny utility windows could yield negative panel
  width, while owned render windows were excluded outright. Replaced with
  focused GA_ROOT game HWND first, then largest usable same-PID fallback. Owned
  roots accepted; hidden/minimized/<320x200 windows rejected.
- UI thread uses optional per-monitor DPI V2 context; bounds validated/clamped
  within game client, including negative monitor coordinates. Narrow/short panels
  paint newest fitting lines with dynamic text bounds. Overlay topmost at create;
  opaque fallback if alpha-layer setup fails; show result and repaint checked.
- New CHAT_WINDOW logs window/hook/layer/timer setup and errors; CHAT_DISPLAY
  state transitions log chosen HWND/panel/paint count and failed positioning.
  Timer creation failure now disables startup cleanly instead of silent ready.
  Transport, chat hotkeys and game lifecycle/movement code unchanged.
- New UI-only chat_fixture.c: no game access and NO keyboard hook installation.
  Owned render/focused child, tiny/hidden/other PID, short/negative-monitor layout,
  minimized rejection, focus-preservation tests allPASS on final compiled code.
  Log recordings/chat-window-fixture-20261102.log. First cold Proton run exited1
  before tests; unchanged binary ran successfully via runinprefix, matching real
  helper mode. Debug Wine log retained; no game process accessed in tests.
- Entire native module/air/spawn ownership/lifecycle fixture passed after rebuild:
  recordings/chat-update-module-fixture-20261102.log, exit0. Candidate published
  through existing signed feed. Windows real visibility remains UNVERIFIED.
- Next Windows-only step: disconnect normally; Check updates; reconnect; focus
  windowed game and Y. If still invisible, inspect Windows CHAT_WINDOW and
  CHAT_DISPLAY lines via Open logs, rather than guessing another renderer fix.

## Sender-timed driving jitter fix — local integration passed
- Windows overlay candidate b2177937689a USER-CONFIRMED working. Chat visibility
  issue complete. User authorized local jitter work next; no sound/wheel/map/world
  implementation in this turn.
- Added standalone benchmark_pose_jitter.py compiling actual pose_smoothing.h.
  At216km/h original arrival+poll timing caused45..90m/s apparent speeds; batches
  and missing packets caused holds/catch-up. Sender mapping resolves source
  timing from transit delay. New sender uses QPC monotonic microseconds appended
  to112-byte base as120-byte datagram. Python/native relay accepts both and
  strips timestamp for legacy recipients; OLD relays need update for new senders.
- PoseBuffer maps independent source epoch to localTSC via32-sample min transit
  estimate, bounded50microsecond phase change/packet; keeps every timed sample
  from batches. High-res sender timestamp; no wall clocks compared. Legacy mode
  still coalesces arrivals. Clock drift/duplicate/backward/gap cases tested.
- Adds bounded prediction segment to existing3-snapshot PoseFrame: at most50ms,
  displacement<=5m, normalized bounded quaternion extrapolation, then holds.
  Native command ABI/code path and local player handling unchanged. Longer loss
  can still hold and a delayed stop can have bounded prediction error. This is
  not a claim that native rendering/physics jitter is solved at driving speed.
- 20second deterministic straight+turning cases with jitter, batches and missing
  updates: no holds after fix in tested patterns. Straight jitter speedstd
 18.3666->0.00334m/s; loss27.1149->0.01665; turning-loss27.1123->0.06670.
  Reports recordings/driving-jitter-baseline-20261102.json and timed JSON.
- Final44 Python tests OK (compiled updater opt-in skipped, tested previously),
  including realUDP demo injection/capture. Compiled Windows relay timestamp
  forward/legacy downgrade/invalid-extension checks and entire native module/
  car lifecycle fixtures PASS, logs timed-pose-relay/module-fixture-20261102.log.
- User confirmed disconnected/parked. Live30s jitter-injected local Solo test
  recordings/network-test-20261102-030239-090138.json passed: AudiR8GT3917,
  579timed samples,997native poses,91ms max observed callback gap, movement/yaw,
  normalunload, originalcode/callback restored, allocation released,60s survival,
  exit0. Initial gamepause delayed callback start; user resumed; no restart.
- Async visual question pending: Smooth/Stilljittery/Missedtrial. Do not claim
  user-confirmed smoothness. High-speed comparison is synthetic only; live trial
  kept bounded1.5m/0.18rad low-speed movement8m ahead. Customization remainsoff.
- Publishing tested release through signed feed. Linux idleGUI reload only with
  native no-child guard, no game restart. Windows Check updates before2PCtest.

## Road-speed local test prepared after user rejected slow visual test
- User correctly notes slow movement looked smooth even before the fix. Do not
  interpret the previous slow trial as road-speed visual verification. Updated
  network-test-20261102-030239-090138.json with exact user concern and explicit
  driving_smoothness_verified=false; automated lifecycle passed remains true.
- Added pose_follow.py and --follow-player in demo/runner: simulated peer echoes
  actual native outgoing source poses12m forward/4m right, same orientation and
  EXACT original sample timestamp. It does not read game memory or generate a
  fast car across the map. Sender stream/sequence remain distinct peer2 identity.
- Bootstrap timestamp1 advertises timed format so relay provides cached local
  timed pose, then real source reanchors. Source updates/replays/backward times
  validated; no repeated outgoing pose without new sample; leaves if source is
  stale/left. Jitter batching now uses relative per-batch deadlines so source
  pacing gaps do not bypass the intended injected delay.
- Measures max source km/h and continuous duration above100km/h, ignores
  teleports/invalid intervals; test cannot pass as a driving trial unless at
  least5continuous seconds above100km/h. Straight driving need not turn to meet
  old stationary yaw-span condition. Human instruction: drive100..200km/h for
  >=10seconds during90s trial; cleanup/stabilitywatch remains60s; F7 early stop.
- Four follow unit checks PASS; ten pose-network tests PASS, including real UDP
  follow subprocess at simulated216km/h preserving time/offsets. Existing
  sinusoidal jitter UDP test stillPASS. py_compile demo/runner/followPASS.
  No native movement/helper/launcher binaries changed this turn; no new package
  necessary. Current game alive, launcher helpers empty (read-only check).
- Async readiness pending: disconnect/park open road then drive once proxy
  appears; optionsReady-I-can-drive / Prepare-test-later. DO NOT launch until
  user readiness arrives. No live driving test has been run yet. Once ready,
  recheck helper ownership, run above90s --follow-player --packet-jitter trial,
  monitor qualified actualspeed and cleanup, request road-speed visual result.

## Real driving trial failed visually; native reset-path diagnostic active
- User requested repeat because absent. First follow run034139 ended early:
  FollowPlayer's1s stale cutoff expired during native preflight. Cleanup restored
  pointers/freedallocation/survived60s, but no car/movement; test exit1. Fixed
  source grace to10s and250ms heartbeat with ORIGINAL unchanged source timestamp
  (receiver ignores duplicate sample for interpolation). Full90s driving timer
  now begins after SPAWN_READY via --ready-log; startup readiness timeout120s.
  Five follow unitchecks and ten realUDP/protocol tests PASS after fix.
- Corrected repeat034420 spawned/driven/unloaded/restored/freed/survived60s exit0.
  4829nativeupdates,1605timed,104ms max observedgap, source speedderivedmax440.312
  km/h and5.424continuousseconds>=100km/h (estimated positional speed, notdash).
  USER: VERY JITTERY. JSON passed=false, automated_checks_passed=true,
  driving_smoothness_verified=false, smoothing_goal_passed=false. DoNOTcallfix.
- Read existing cached-velocity evidence:31d7ce0 does NOT integrate the body.
  Do not repeat/promote old failed velocity coasting experiment.
- Read-only runtime dumps in diagnostics/driving-jitter (PID9730) validate native
  setter31d7280 (vtable590), basis31d7110 (600). Wrapper2abd8d0 also zeros linear/
  angular velocity and calls extra reset methods EVERY pose. Causal role notyet
  proven, but continuous setters isolate those extras. Disk .text bytes were not
  usable; corrected diagnostics are loaded image reads O_RDONLY, no attach/writes.
- First attempt to inline an extra motion strategy exceeded RX4k. Three compile
  variants failed. Explicitly stopped that approach and named false assumption
  that extra branch fits callback. Rejected sources saveddriving-jitter/
  rejected-inline-candidate. Redesigned into existing third RX helper page:
  spawn_move_continuous in remote_model.c; SpMove sentinel1 replaced only inside
  module_allocate. SpawnCommand restored960bytes; FIRST4096 CALLBACK BYTES
  EXACTLY IDENTICAL to tested baseline (callback-baseline.sha256). Blob9452bytes
  stayswithin12288; sharedactive/contextoffsets unchanged.
- Host optin FH6MP_CONTINUOUS_POSE=1 / runner --continuous-pose, module route only.
  Validates setter entry bytes AND physics vtable slots before installation.
  Default sessions still use original reset-wrapper. No candidate packagepublish.
- Native fixture MODULE_FIXTURE_CONTINUOUS_SETTERS_PROXY_ONLY_CANCEL_AND_UNLOAD
  PASS plusentiremodulefixture restored/freePASS, logcontinuous-motion-module-
  fixture-20261102.log. It verifies injected ABI, proxyphysics only, no wrapper,
  source unchanged, cancellation stopssettercalls, normalunload/cleanup.
- UserREADY parked for another90s road comparison. Live diagnostic CURRENT:
  network-test-20261102-040354-131880.log, strategycontinuous-setters-diagnostic,
  spawnedowner0x9298f0b0 Audi3917,sourcegen72 created401. Running/moving witherror0.
  Need finish90s trial +60swatch, request visualcomparison, annotateJSON honestly.
  If stilljittery, do NOTguess/resetmore parameters: unresolvedassumption may be
  smoothness of sourcephysics snapshots vs actualrender integration. A useful
  futurecontrol could mirror localtransform insidecallback withoutUDP to isolate
  inputsampling fromrenderpath; notimplemented. No userinput automatied.

## Continuous setters not sufficient; direct engine-source control prepared
- Live continuous diagnostic network-test-20261102-040354-131880 completed:5320
  nativeupdates,94ms max observedgap, source-derivedmax376.813km/h and7.521s
  continuous>=100km/h. Normalunload/restored/freed/survived60s exit0.
  USER: a bit better, overallsame symptoms. AnnotatedJSON passed=false,
  automated_checks_passed=true, driving_smoothness_verified=false. DO NOTpromote
  continuous setters orclaim jitterfixed. No packageupdate (normalfc28stillcurrent).
- Named doubtfulassumption: smooth network targets were assumed to mean smooth
  source/render motion. Stopped speculative parameter changes; nextiscontrol,
  notanother claimedfix. Native wrapper repeatedlyresets butnotsolecause.
- Added spawn_move_reference in EXISTING3rdRXpage, linkedRIPrel spawn_context.
  It finds exact local source in simulation'sretainedlist, validatesVT/sim, retains
  during reading physics position/basis, releases, and moves ONLYproxy via
  continuoussetter helper atcurrentenginecallback. Original source remains
  unmodified except ordinary balancedrefcount lifetime. Cancel ifsource gone.
- Native module alloc sentinel2 resolves MODULE_MOVE_REFERENCE. Host env
  FH6MP_LOCAL_REFERENCE=1 onlynestedundercontinuous optin. Runner
  --local-reference requires --follow-player and enables --continuous-pose;
  module-route only. Protocol stillrunsforlifecycle/statistics but its positions
  are ignored forproxy movement. Neither defaultnorWindowspackagechanged.
- New nativefixture source retain/read/release, localpositionunchanged,
  relativeoffsetexpected104,200,312, proxyonly, cancel/unloadPASS. ENTIREmodule
  suiteexit0/logrecordings/local-reference-module-fixture-20261102.log. Blob9796
  <=12288; first4096callbackbytes STILLbyteidentical tobaseline; command960.
- LiveO_RDONLYcheckPID9730: source0x4173e520 is PRESENT in34-car retainedsimlist,
  ownerVT andsimulationvalidated. Currentgamealive; no furtherlivecarspawn yet.
- ASYNCREADY QUESTIONPENDING: 45-second direct-copy control, parkSolothendrive;
  optionsReady/Testlater. Onready recheckhelper/serviceownership; run
  python3 tools/run_network_test.py --background --seconds45
  --packet-jitter --follow-player --local-reference
  (use separate tokens--seconds 45). TimerstartsafterSPAWN_READY; finalwatch60s.
  Ask whethercontrolis smoothatroadspeed. Thisseparateshost/networksource sampling
  fromnativephysics/renderpath. DO NOTcallcontrola multiplayerfix.
- If controlsmooth: investigatecapturinglocalpose+timestampINSIDEenginecallback
  instead ofstampinghostpollreads ofdiscretephysicspositions. ExistingQPCstamp
  representshostreadtime, notphysicsframewhenpositionchanged. Offlinebenchmark
  usedperfectcontinuoussource; itdidnotcoverthis. Couldaddnativecaptureblock in
  unusedRWspace5376..6144 withseqlock andsource-owner/TSC/pos/basis (no source
  writes), sampledbyhostnet_local; outputmatchedframetime inus. JustanideaNOTCODE.
  If controlstilljittery: investigateactualrenderer/frameintegration; cached
  velocityfield isn'tphysicsintegration anditsoldcoasttestfailed. Avoidrepeating
  speculative setter/timingfixes. No new physicsworld/renderAPI established.

## User-requested memo saved — 2026-11-02
- Prepended concise current handoff to PICKUP.md covering working features,
  published release, failed road-speed visual results, experimental controls,
  and pending direct-reference driving test. No game/test actions performed.

- Added explicit agreed priority order to PICKUP.md: driving jitter active;
  Windows chat complete; remote sound/wheel animation next; map markers next;
  shared NPC/destruction later. Livery remains deferred.

## Remote presentation native diagnostics — 2026-11-02
- User requested remote presentation/map work; shared NPC/destruction remains later.
  Explicit map preference: native map/minimap only, no overlay. Jitter unresolved.
- Read remote-presentation.md. Native direct-copy wheel spin and steering are
  user-confirmed; no UDP presentation transport/default release yet. Livery off.
- Audi mirror051220:1660updates/gap106ms; steering seen, audio/wheels inconclusive.
  Paired409read-only samples match source/proxy wheel/steer/RPM states.
- Ferrari independent sweep051723:1814updates/gap77ms; user saw wheel spin but
  heard NO sound. JSON audio=false/passed=false despite lifecycle automation pass.
  Source moved~55km/h during trial; do not claim stationary-source verification.
  Both runs normally unloaded/restored/freed/survived60s; independent checks pass.
- Current engine speed physics+1b0 verified against192DataOut samples, difference
  <0.000082RPM. Fixed limit+248 was NOT current RPM. Native setters: steering
  vt1358, wheel phase928/speed950, engine angular speed668. Proxy only, guarded
  retained source, finite/bounded four-wheel values, invalid input cancels.
- Native enable LEAD: CarAudioComponent CarAIInitialised19d38a0 invokes vehicle
  vt268 (8f72f0 ->2ac67a0) for roles4..6, excluding7. Constructor initializes
  flag9278=0; routine sets9278/924e and native notifications. No proof it solves
  audio yet. --presentation-engine-on calls it once on ONLY proxy, then cycles
  RPM1000..6000, steer+/-0.3, wheels pi rad/s. Never spoof local/car role.
- Latest native fixture052431passes once-only proxy enable, nativeABI, source
  unchanged, bounded sweep timing, invalid-source cancellation, unload/restoration
  and allocation release. All53Pythonchecks pass (one opt-in updater skipped).
  First4096callbackbytes SHA256 still ee71f469f9d1efd491b7ec162c0d2152ed9842ec6670457cab801c7a4d67c7ae;
  blob10612<=12288;command960. Default/published sessions unchanged.
- NEXT: user parked-readiness question pending (last source speed~18km/h).
  Once ready revalidate game/native ownership and run managed20s Ferrari test:
  python3 tools/run_network_test.py --background --seconds 20 --car-id 342 --follow-player --presentation-engine-on
  Start watch_presentation.py --pid CURRENT_PID --log NEW_TRIAL_LOG immediately,
  before SPAWN_READY. It observes flags9278, RPM, wheel/steer, raw8228/8238 audio
  pointers through O_RDONLY. Keep own Audi idling/hold brake; ask if Ferrari
  engine is now audible. Finish normal unload+60s watch, annotate user result.
  Never terminate native owner; no further live test started after sweep.

## STOP native presentation trials — game crashed in engine-on attempt
- User ready/parked; native check confirmed0m/s/no active owner. Managed test
  network-test-20261102-053735-661198 attempted20s Ferrari engine-on candidate.
  Game exited0xc0000005 after~6s; no READY proxy or applied pose recorded.
  User reported crash. No successful removal/restoration/survival is claimed.
- Game CrashReport.xml identifies ACCESS_VIOLATION_READ, exceptioninfoFFFFFFFF
  FFFFFFFF, stack29a7a4a,29a287f,49183ef,779032,8a8672,... stackhash8ec59c36.
  Exact fault/call remains unresolved; zero recordedposes does not prove enable
  was never reached. Report/code/blob/EXE (sha10771bce8093e75b611bae7afef33144221414c5ef4e797b137343c310aa3b8b)
  quarantined under diagnostics/presentation/engine-on-crash-20261102.
- Doubtful assumption: routine used by roles4..6 was assumed valid on role7.
  STOP this route. Enable call removed from active source/blob. Python refuses
  all presentation trial flags before tools; rebuilt native client refuses env
  flags before opening game. Preserve visual wheel/steer results from earlier
  trials; audio still failed, normal network presentation not implemented.
- Final post-quarantine54Pythonchecks pass (one updater opt-in skipped), full
  retained nativefixturepasses including unload/restoration/allocation release.
  Workspace helper restored AFTER fixture builds to publishedfc28 client SHA
  da821183d4bdab1dc133c7c9745debbf1d0bd3c205c8ae22bdb67af745b15b57.
  No candidate publish; no game/settings/save files changed. Managed native
  helper/relay/demo exited. All oldPID9730heap addressesinvalid. User canrestart
  normally; keep multiplayerdisconnected duringrecovery. Anynewgameprocessmust
  be rediscovered. Nextagentworkread-onlycrashanalysis; no morelivetests orreuse
  ofpreviousreadiness. PICKUP.md andremote-presentation.md supersedeearliernotes.

- Recovery process-only observation: new game PID21375 started14:42:59JST;
  running at14:43:52. No new-process memory access or live test performed;
  menu/Solo state unverified. Test services allinactive.

## Database ownership fix after crash — 2026-11-02
- Loaded-code review proves stock-parts0x7eb190 consumes its database argument;
  native caller0x2a06235 retains first. Our preparer omitted that retain. Added
  vtable+0x10 retain immediately before transfer; no post-call release.
- Existing fixture omitted callee consumption. Revised consuming fixture fails
  on old source and passes65 balanced references with fixed source. Full native
  module fixture passes after keeping repeated descriptors' allocate/free
  accounting balanced. Original callback page hash unchanged.
- Local fixed helper ef59646ae22b6ff508b65a74366c8f2b107c0aafaf7440362f38ef6834ebe75e
  archived under diagnostics/presentation/database-reference-fix-20261102. No
  signed release/feed publication. Presentation modes remain disabled.
- User newly confirmed parked/ready; normal20s Ferrari model loader trial
  network-test-20261102-060244-486798 is undergoing60s survival cleanup.
  Independent O_RDONLY database count watcher running; no sound enable call.

- Fixed loader trial COMPLETED PASS: Ferrari342/FER_F50_95 verified,813pose
  updates,maxgap83ms,normal unload/restoration/free and60s survival. Independent
  read-only validation confirms game alive, proxy absent, original module/app,
  DBrefs9 before/after (temporary observed range9..13). Watcher completed105s.
  Fixed helper remains local; signed feed unchanged. This fixes a proven
  ownership defect; exact historical crash causation remains unproven.

## Engine sound resumed — native role/eligibility gates, offline request prototype
- Native2ad10a0 skips roles3/7 before creating audio;29ff000 looks up per-generation
  quality status and missing entries return0.98a8 constructor references horn
  events; stop treating it as an established engine-audio wrapper.
- Added standalone audio_request_prototype.c/h and host fixture (not linked in
  client/blob). Four test groups pass: input/role/pending refusals, allocation
  failures,65 balanced prepare/release cycles, expired weak-control lifetime.
  ASan/UBSan pass. Native constructors/backend are synthetic in this fixture.
- Verified first-stage weak promotion29f7db0, native shared/physics/string
  lifetimes and raw-car completion2aa3140. Read-only thread metadata helper
  found Windows488/652/680 share TLS executor; no single-thread guarantee.
  Next work: result-only callback bridge and engine-thread attach/teardown
  guards, detailed update policy, then bounded audible trial. No new live audio
  call/spawn/publish; tested database-fix helper remains unchanged.

- Added OFFLINE audio_completion_bridge.c/h: no car pointer in producer context;
  retains3 returned refs, respects native resource-pair indirection, drops stale/
  duplicate results and late completions after cancel.256 two-producer/cancel
  races and ASan/UBSan pass. Next native integration must wire copy/move/destroy
  functor leases and PC/stack-tail guards; tests only model those lifetimes.
  All new audio source remains unlinked from client/blob. No live sound trial
  ready; audible sound, native markers, NPC/destruction statuses unchanged.

## Native audio callback adapter integrated at isolated ABI/PIC boundary
- Added audio_callback_adapter.c/h. Real six-slot native functor ABI with24-byte
  capture, leases on BOTH copy/move slots (native inline move copies then destroys),
  result-only invocation, unique type metadata and correct native heap delete.
- Consumer attach checks thread/state/simulation membership before dereference,
  car/physics/model/generation/role, existing audio and returned interface type.
  Native attach/backend are still mocked in fixtures; no actual game audio call.
- Saved native move438ab0 executes in own-process RX fixture mapping. Standalone
  relocatable3857-byte module has no unresolved symbols/runtime relocations.
  Windows PIC fixture excludes host adapter implementation, executes real blob
  exports and callback methods, and passes128 delayed-callback cancel lifetimes.
  Source/PIC ASan/UBSan and prior request/bridge fixtures pass. Windows interface
  macro clash and raw-code UBSan prefix were corrected in the fixture/source.
- Local fixed loader helper unchanged; no live spawn/injection/game audio call
  or package/feed publication. Next native submit/lifecycle controller and live
  page cleanup guards, detail update policy and then audible verification.


# Current work — live native audio controller built, 2026-11-02

Actual audio request submission, result-only completion and guarded engine-side
attachment are now connected to CarModule PostPhysicsUpdate. Native detailed
parameter, transform and interface flag updates run on the extra car. The
isolated diagnostic cycles its RPM; it never calls the quarantined engine-enable
method or changes the car runtime role. This is opt-in via --native-audio,
not enabled by the normal launcher. Real peer RPM transport remains pending.

Host/Windows relocated controller fixtures, source ASan/UBSan, full native module
fixture and diagnostic launch-boundary tests pass. Cancellation holds executable
memory until native callback leases drain; full 32 KiB allocation retains the
existing PC/register/stack cleanup guards. Command layout remains 960 bytes.

Candidate helper SHA d92df134810936ac731cb1cbef70f84df83bc8dc98df274e51d544c88727b987.
Evidence: diagnostics/presentation/audio-live-integration-20261102/.
No live audio trial yet. Fresh parked readiness requested before a 30-second
Ferrari F50 listening test and 60-second post-cleanup survival check.
Engine sound is UNCONFIRMED. Do not equate mocked backend fixtures with audibility.
No signed package/feed publication. The previous fixed-loader fallback is archived
under diagnostics/presentation/database-reference-fix-20261102/spawn_once.exe
(SHA ef59646ae22b6ff508b65a74366c8f2b107c0aafaf7440362f38ef6834ebe75e).

---



# Current work — native audio live capture blocked on missing telemetry, 2026-11-02

Engine sound remains UNCONFIRMED. Stop further live retries in this session:
three live attempts were used, and the last is diagnostic evidence rather than
an audible success. Native map/minimap markers remain next; shared NPC/object
destruction stays deferred.

Live outcomes:
1. recordings/network-test-20261102-103759-852831.log: request preparation
   refused error46. Native constructor always creates event pair8218/8220 and
   default resource8248/8250; the old all-zero guard was incorrect. Cancellation
   also exposed a stale host SP_REMOVE write over SP_UNLOADING, causing failed
   state7/error8 with a retained native unload request. Narrow recovery of this
   exact private command to SP_UNLOADING completed its original request. Hook
   restored, allocation freed; independent O_RDONLY 60s survival passed.
2. recordings/network-test-20261102-104315-808894.log: base-object ownership fix
   submitted actual native audio, but completion attachment refused error60.
   Ordinary unload/restoration/free passed (1s check), no crash.
3. recordings/network-test-20261102-104557-623332.log: diagnostic capture returned
   reason2, completion_status96 (0x60), result_mask15 (0x0f),
   interface_vtable0x146b6abf0 (supported queued audio interface). Resource and
   interface shared pairs present; BOTH telemetry pointers absent. No occupied
   owner fields. No detailed RPM updates ran. Final 60s cleanup watch PASSED: native car removed, hook restored, allocation
   released, process survived. Test exited with failure as expected (no audio).

Doubtful assumption: every native audio completion has a nonempty telemetry pair.
The stock attachment2aa3140 permits empty telemetry and skips initial parameter
updates; our adapter requires all three result pairs. Simply relaxing this guard
would not establish engine sound or provide the missing detailed RPM telemetry.
NEXT SESSION: determine supported native telemetry creation/eligibility using the
captured status0x60 and native pipeline, before another live listening test.
Do not spoof runtime roles or restore quarantined engine-enable method.

Implemented fixes now passing host/Windows relocated audio fixture, source
ASan/UBSan and full native module fixture:
- Recognize/validate constructor-created base shared objects by exact control
  vtables. Retain the event pair into description4f8/500 before native constructor
  MOVES it. Default resource remains owned by car until stock attachment replaces
  it through ordinary native reference release.
- Host remove now writes cancellation only, preserving an unload already started
  by native code. Regression pulses a repeated host removal during SP_UNLOADING.
- Audio failure ends the isolated diagnostic session, preserves failure exit,
  and completes 60s cleanup monitoring instead of waiting for a model change.
- Persist attachment reason/status/result mask/interface vtable/occupied offset.
- PIC fixture mapping rounds up to cover code growth beyond4096.

Current local candidate SHA ba91203bb8f8a8cb97e1d066436f200243065d892ba9de336b7625bcf2458387.
Opt-in --native-audio only; normal launcher audio and actual peer RPM replication
are not complete. No signed package/feed publication. Archived candidates and
fixtures in base-objects-fix/ and attachment-diagnostics/ under this evidence dir.
Previous verified fixed-loader fallback ef59646ae22b6ff508b65a74366c8f2b107c0aafaf7440362f38ef6834ebe75e
is at diagnostics/presentation/database-reference-fix-20261102/spawn_once.exe.
Never restore the published helper with the database-reference defect.

---



# Current engine-audio work — remote audio profile fix, 2026-11-02

REA/Ghidra found an independent native role gate: telemetry factory2a69aa0
rejects audio profile7 and accepts remote profile1 (with resource capability).
Our standalone request wrongly copied the physical no-driver role7. Corrected
only description534 to remote AUDIO_REQUEST_RENDER_REMOTE=1. Car runtime role,
descriptor role7 and engine flag9278 are untouched.2a691a0 also sets remote engine
parameters for profile1. Earlier missing-telemetry=>capability-zero inference was
not established; do not repeat it as fact.

Host/Windows native72-byte gate40-case fixture, async request/attachment/lifecycle,
65 request lifetimes, source ASan/UBSan and full CarModule fixture pass.
Current candidate9ca34cdf1d242fe19eb50fe0ddb44265993413f33d84f97d262625c618bd23c1.
Audible sound UNCONFIRMED. Fresh parked readiness question pending before one30s
Ferrari F50 trial+60s cleanup watch. No live attempt for this candidate yet.
See diagnostics/presentation/audio-remote-profile-fix-20261102/README.md.
REA/Ghidra MCP analysis session closed; toolchain remains installed and usable.
Native map/minimap markers still pending; shared NPC/destruction later.

---

