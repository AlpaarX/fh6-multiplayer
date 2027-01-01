# Preview support and acceptance

For private owner provisioning, start with [the setup command](server-setup.md).
Use the matching client and server preview versions. Downloading a newer client
does not upgrade an existing server or its private configuration. Current reviewed
artifact paths and offline check counts are in [TASKS.md](../TASKS.md).

## What owners and players can use

| Capability | Implemented behavior | Evidence still required |
| --- | --- | --- |
| Standalone server | Python 3.10+ standard-library server; no game, launcher or desktop needed | Actual Windows runtime and Internet deployment acceptance |
| Private setup | One offline command generates validated config, two player identities and separate credentials in a new private directory | Windows ACL/runtime execution; provisioning does not certify Internet readiness |
| Authenticated sessions | Separate player keys, assigned slots, authenticated traffic, revocation and automatic renewal | Matching candidate on two physical PCs for the full live procedure |
| Local hosting | Launcher controls for a separately installed standalone server; independent lifetime and graceful stop | Visual GUI checks and Windows controller/ACL execution |
| Linux hosting bridge | Temporary real user-service integration passes: start, status, independence and graceful stop | Actual GUI interaction through the installed project wrapper |
| Direct connections | IPv4 and ASCII hostname up to 63 characters; saved endpoints and status | Real network/DNS/Internet acceptance for the chosen deployment |
| World policy and solo spawn | Server-issued AI/spawn controls; guarded placement route while alone | First-player placement, peer handoff, pause/loading and two-PC observations |
| Server progress | Optional profile/economy storage, versioned migrations, backup and rehearsal tools | Native Xbox/server profile switching and economy application are unimplemented |
| Diagnostics | Filtered reports from explicitly supplied server logs | Reports describe past log snapshots; they do not probe current health |
| Distribution | Separate credential-free unsigned client/server ZIPs, hashes and offline review gate | Signed generic delivery, remote CI result and required live gates |

The current limit is **two players**. Higher capacity, synchronized NPC traffic,
destruction replay, and server-authoritative races/events are future work.
Normal game startup and Solo retain the Xbox profile.

## Platform and test boundaries

| Check | Observed evidence | Scope |
| --- | --- | --- |
| Linux clean build | Pinned container source tests, Windows cross-compilation and native fixtures | No game, GPU or actual Windows host |
| Linux standalone process | Real temporary UDP servers and graceful stop | Synthetic private loopback configuration |
| Linux service manager | Opt-in temporary transient service and launcher bridge test | No persistent service installation or GUI clicks |
| Windows executables | Cross-builds and selected isolated Proton fixtures | Proton execution does not certify Windows controller ACL/runtime behavior |
| Earlier gameplay | Previously user-confirmed movement/social UI/AI behavior recorded in TASKS | Does not certify every change in the latest authenticated preview |
| Current combined gameplay | Empty candidate acceptance records remain PENDING | User observations and logs are required before a pass |

The [live procedure](live-acceptance.md) takes 35 minutes and covers two PCs,
two renewals per admission, AI while alone, pause/loading, server stop and cleanup
survival. [Solo placement](solo-server-spawn.md) has additional explicit checks.
The user performs game input; helpers must finish normal native cleanup.

## Release review

The [release gate](release-readiness.md) matches source receipts, exact executable
hashes, version/protocol metadata and allowlisted package files. It certifies
offline consistency. It does not publish, sign, install, approve gameplay, or
declare a server safe for arbitrary public Internet use.

The [upgrade rehearsal](server-upgrades.md) restores a pre-upgrade snapshot into
new files. It does not prove older application binaries can read a newer schema.
Progress recorded after that snapshot is absent from a rollback.

Next action — 1 minute: open [TASKS.md](../TASKS.md) and check the current candidate
version before selecting its matching client and server downloads.
