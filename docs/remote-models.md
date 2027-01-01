# Remote car model selection — 2026-11-01

**2026-11-02 ownership fix:** the published baseline omitted a database retain.
Native stock-parts0x7eb190 consumes its argument reference; the preparer now
retains via vtable+0x10 before transfer and does not release again afterward.
A consuming-callee fixture reproduces the old defect and verifies65 balanced
loads with the fix. See [evidence](../diagnostics/presentation/database-reference-fix-20261102/README.md).
The signed release/feed has not been updated; keep the published client
disconnected while validation is completed.

Network mode now uses the remote pose packet's car ID to select the model.
The 112-byte wire protocol already carried that ID; no protocol/room changes
were needed. The engine catalog resolves the ID to its own asset name. There
is no hard-coded multiplayer model whitelist. Available game data/assets still
limit what can load; testing two models does not certify every car or DLC.

## Native descriptor preparation

The existing deep copy owns all temporary native strings and references.
Only that copy is changed, on the engine callback thread. Native catalog
lookup constructs the model string; its validated name is assigned to both
asset fields. The requested ID is written to the copy, stock upgrades and
parts are populated through the native database, and the native car-data
loader replaces the copied setup reference for this model. Factory submission
uses the established no-driver type7, placement, activation and unload path.

Relevant supported-build RVAs:

- Car builder: app+0x1d8, vtable0x64b1870; +0x40 name lookup0x96cad0.
- Native string destroy0x4189f0, assignment0x429840.
- Stock upgrades0xbcc320; stock parts0x7eb190 using the native database reference
  at [base+0xa8ac0c8]+0x160.
- Stock car-data load0x4918610 on descriptor+0x290; resource+0x8c must match
  the requested ID before factory submission.

Zero/out-of-range IDs, empty/invalid asset names and NUL_ placeholder assets
are rejected. The host also verifies the created descriptor ID AND the actual
loaded resource's name, not merely the requested values.

The native command control block remains within its 1024-byte capacity.
The optional remote preparation routine occupies a separate RX page at8192.
The module allocation is now12288bytes: RX code, RW command/vtable/API, RX model
preparation. The API record at7000 is written AFTER the generated blob, so
padding cannot overwrite it. Thread/register/stack guards cover all three
pages before restoration/free. The legacy instruction-hook mode remains a
cloning diagnostic; remote model preparation is used by default network mode.

## Model changes and scope

A changed remote ID requests native unload of the old proxy, restores/releases
its callback mapping, then creates a new proxy for the latest ID. Only one
proxy lifecycle is active at a time. The intermediate cleanup has a1second
survival check; disconnect/departure still completes the60second final check.
The existing parked preflight still applies when starting a new lifecycle.
Changing the LOCAL player car can still require reconnecting because the
existing controller is bound to its original local owner; that is separate
from receiving a changed remote ID while the local owner remains stable.

This feature matches make/model/year using a stock setup. It does not replicate
remote upgrades, tuning, paint, liveries, damage or wheel/steering animation.

## Validation

Isolated native fixtures cover unknown-ID refusal before factory, reserved
placeholder refusal, correct asset fields/stock parts, untouched source,
native placement/activation/unload and module restoration/free. The existing
25Python regression tests pass. Natural session observations identified
342=FER_F50_95 and3629=TOY_YarisGR_21; local player4222=NIS_SilviaKs_89.

The initial1215trial loaded NUL_Car_00, the engine's invisible placeholder.
That was a useful ID/resource/lifecycle check but NOT a valid visual model test.
The implementation now explicitly rejects that asset class. Preserve its raw
log without claiming it proves a visible alternate car.

First Ferrari trial: recordings/network-test-20261101-115849-621592.log/.json.
The created ID342 and loaded FER_F50_95 both matched.1809pose applications;
79ms maximum observed update gap. Native unload/restoration/release and60s
survival passed, exit0. A longer repeat/model-switch trial is recorded separately.
The user explicitly confirmed the repeat Ferrari was visible and moving.
Read-only source check: recordings/remote-model-local-during-20261101.json
confirms the Silvia descriptor is byte-for-byte unchanged and app instruction
bytes/integrity callback remain original.

Windows is cross-compiled but has not been live-tested with this new feature.

Final repeat/switch proof: recordings/network-test-20261101-120113-790267.json.
Both requested IDs matched created descriptors and loaded resources. Ferrari
removal/restoration/free completed before Yaris creation.5116total pose updates;
final removal/restoration/free and60second survival passed, native exit0.
User visual confirmation and source preservation are recorded in
recordings/remote-model-visual-assessment-20261101.json. Independent final
cleanup and source hash checks: remote-model-final-cleanup-20261101.json and
remote-model-local-after-20261101.json, under recordings.

The longer repeat recorded one1863ms gap in the Ferrari segment, so its raw
uninterrupted-cadence gate remains false. Its cause was not independently
established; do not relabel it as a passed continuity test or assert a pause
caused it. Model identity, replacement, source preservation and cleanup passed.
The first real Ferrari trial's79ms cadence result remains separate.
