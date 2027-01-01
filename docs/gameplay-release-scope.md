# Gameplay release scope and prerequisites

The first release targets the existing two-player launcher and standalone server.
The server runs independently of either game and owns admission, membership,
configured AI/spawn policy and graceful shutdown. Current candidate/evidence are
in [TASKS.md](../TASKS.md) and the [support matrix](support-matrix.md).

## Finish the first release

| Deliverable | Required completion evidence |
| --- | --- |
| Durable sessions and native cleanup | Current pair passes two-PC join, leave/rejoin, pause/loading, two renewals, server restart/stop and 60-second survival. Loss/replay fixtures remain required too. |
| Server world rules | First player spawns alone; AI remains configured before and after peer departure; peer handoff does not repeat placement; loading/cancel/lease cleanup is observed. |
| Server account presentation | Authenticated server account supplies name/balance to the existing top-right pause header; leaving restores normal presentation without changing Xbox save fields. |
| Authoritative economy | Server-owned money, XP/level and car instances; validated purchase/reward receipts and server ownership checks govern use. Native UI, action routing and safe vehicle delivery are verified; client snapshots cannot mint assets. |
| Owner operations | Private configuration, credentials, independent lifetime, diagnostics, backup/restore and reviewed upgrade/cutover; Windows and Linux behavior tested separately. |

Offline helpers, a storage ledger, SDK imports and synthetic transition models
cannot substitute for these native and live requirements. The relevant native
gaps are recorded in [the investigation](profile-api-investigation.md).

## Subsequent bounded gameplay work

| Feature | Authority and implementation boundary | Gate before implementation is enabled |
| --- | --- | --- |
| Vehicle collision | Explicitly choose remote-car visual-only behavior or verified collision participation. Server membership does not make a client pose physically authoritative. | Recover safe native collision configuration; define duplicate contacts, correction limits and pause/streaming cleanup; observe both PCs. |
| Shared NPC traffic | Server assigns simulation owners for stable traffic entities; generation-bound IDs, interest areas, handover and late-join snapshots must precede pose replay. | Verify native enumeration/create/remove and reference ownership. A reused native slot or pointer is not a network identity. |
| Destruction | Server deduplicates requests for stable props and retains broken state for interest changes and late joins. | Establish cross-PC prop identity and verified native break/replay. Hiding a mesh does not establish collision agreement. |
| Races/events | Server owns event definition, entrants, start/finish state and reward receipts. Client observations need an explicit validation policy. | Implement after persistent identity/economy and session recovery; define checkpoint bounds, timing, duplicate finish, reconnect and cancellation cases. |
| Customization and capacity | Keep validated model/parts/livery loading and cleanup; higher capacity requires multiple independent remote entities and bounded resource/traffic budgets. | Current client represents one remote peer. Do not increase only the server's capacity setting; verify per-peer UI, models, maps, audio, skids and unload on supported hardware. |

Each feature needs a separately versioned wire contract, fixture coverage and
user-operated native acceptance. Unimplemented features must stay unavailable;
do not advertise them from the presence of a data model or protocol message.
Tire/impact audio experiments and uncertain wheel presentation remain behind the
core session/progress goals.

## Completion boundaries

The first release remains unfinished while native progress/economy and current
live acceptance are pending. Shared NPCs, destruction, races and higher capacity
remain actual unimplemented backlog items; this document specifies their scope
without marking their implementation complete.

Next action — 1 minute: read the first-release table and select the missing native
or live evidence before starting a dependent gameplay feature.
