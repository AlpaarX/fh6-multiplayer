# Standalone server

The canonical setup, configuration, operating limits, and packaging instructions
are in [server/README.md](../server/README.md), also included in the server package.

Schema 1 retains the private legacy relay. Schema 2 adds provisioned per-player
authentication, assigned slots, authenticated gameplay/control, revocation, and
server-owned world policy. Both run without a game, launcher, Wine, or desktop.
Matching updated clients renew authorization automatically; expired, revoked,
or unsupported renewals still end normally. Traffic is authenticated but not encrypted. Native/two-PC/Internet acceptance is
unfinished, and runtime profile switching remains unavailable.

See [launcher setup](launcher-sessions.md), [admission protocol](admission-protocol.md),
[dedicated native control](dedicated-control.md), and [remaining tasks](../TASKS.md).
