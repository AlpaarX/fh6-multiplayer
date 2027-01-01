# FH6 Multiplayer

Private two-player multiplayer for Forza Horizon 6, with a launcher, an in-game client and a standalone server.

> **Experimental preview.** Unofficial fan project, not affiliated with or endorsed by Microsoft, Xbox Game Studios or Playground Games. No game files are included. It modifies a running game, so expect crashes and keep your saves backed up.

## Features

- **See each other drive:** remote car with smoothed movement, engine audio and tire marks
- **Social:** in-game chat, name tags, player list with pings, minimap and full-map markers
- **Launcher:** host or join, check server status, start the game straight into free roam
- **Standalone server:** Python standard library only, runs on Linux or Windows without the game
- **Authenticated sessions:** per-player keys, server-assigned slots, revocation and automatic renewal

## Status

Features differ in how far they have been tested in the real game. The [support matrix](docs/support-matrix.md) has the details.

| Area | State |
| --- | --- |
| Players | Two |
| Client platform | Developed on Linux with Proton; Windows builds need more live testing |
| Server | Tested on Linux; actual Windows runtime not yet verified |
| Authenticated two-PC gameplay | Full acceptance run still pending |
| Public Internet hosting | Not ready; use a LAN or a trusted private network |
| Server-side profiles and economy | Experimental |
| Shared traffic, destruction, races | Not implemented |

Native features are tied to one specific game build. A game update can break them.

## Quick start: server

Requires Python 3.10 or newer. No packages to install.

```sh
git clone https://github.com/AlpaarX/fh6-multiplayer.git
cd fh6-multiplayer

# Creates config and two player credentials in a new private directory
python3 -m server.setup ~/fh6-server
```

By default the server only accepts connections from the same machine. For another PC, add `--bind 0.0.0.0 --address <your LAN IP>`.

Then follow the [server setup guide](docs/server-setup.md) to start it and hand out player credentials.

## Client

There are no published downloads yet, so the client has to be built from source:

```sh
make launcher
```

This cross-compiles Windows binaries on Linux. The pinned build environment is defined in [release/Containerfile](release/Containerfile).

The development scripts expect the game in a sibling folder:

```text
parent/
├── fh6-multiplayer/        # this repository
└── Forza Horizon 6/game/   # your own game installation
```

See the [launcher guide](docs/launcher.md) for connecting and playing.

## Repository layout

| Path | Contents |
| --- | --- |
| [`src/`](src/README.md) | Native client, launcher and game integration (C) |
| [`server/`](server/README.md) | Standalone server (Python) |
| [`tools/`](tools/README.md) | Build, release and investigation scripts |
| [`tests/`](tests/README.md) | Regression tests and native fixtures |
| [`docs/`](docs/README.md) | Guides, architecture notes and research history |
| `release/` | Packaging and release checks |
| `vendor/`, `patches/` | Third-party source and debugger patches |

## Development

```sh
make test
```

Some tests compile native fixtures and need the cross-compiler or an installed Proton.

- [Source map](docs/source-map.md): which code is core, optional or an earlier experiment
- [Task list](TASKS.md) and [latest handoff](PICKUP.md): current work
- [Trainer](docs/trainer.md): a separate single-player tool kept in the same repository

## License

No license has been chosen for this project yet. The bundled [MinHook](vendor/minhook/LICENSE.txt) library keeps its own license.
