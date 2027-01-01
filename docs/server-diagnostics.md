# Export server diagnostics

```sh
python3 -m server.diagnostics --log /path/to/server.log --output /path/to/new-report.json
```

Run this from the folder containing the downloaded `server/` package or from the
project root. Supply only explicit standalone-server stdout/stderr logs. Repeat
`--log` for up to eight different files; use a new output filename in an existing
writable directory. The command does not read configurations, credentials,
databases, game memory, or neighbouring files. It starts no server and sends no
network request. Input logs remain unchanged.

## What the owner gets

The JSON summary contains counts for known server events, numbered input/run
records, observed ready/stopped flags, valid protocol/mode, last observed player
count, and bounded issue codes with concrete repair actions. Raw session IDs are
replaced with local run ordinals. This supports reports such as “run 1 started in
authenticated mode, reached two players, and logged normal server shutdown”.

A saved log cannot establish current server health, successful native cleanup, or
Internet reachability. The report explicitly says `live_health: not-probed` and
`observation: supplied-log-snapshots-only`. A missing stop marker means only that
one was not in the supplied snapshot; it does not prove the process is still
running. Events are not cryptographically attested. Separate log files may cover
the same run; run ordinals are scoped to each input and cannot deduplicate copied
content from distinct files.

## Privacy and limits

Only known event names and validated enum/boolean/count fields are exported. The
collector drops raw messages, unknown fields/events, server names, addresses,
ports, private paths, player identifiers, room/player tokens, native pointers and
raw log text. Even known errors receive fixed repair text instead of their raw
message. Reports identify sources by ordinal, not filename or content hash.

Each input must be an ordinary file no larger than 8 MiB, with at most 100,000
lines. Lines above 4,096 bytes, invalid JSON, duplicate JSON keys and unknown events
are ignored and counted. At most 256 run records are accepted across all inputs.
Oversize files, duplicate input files, symlinks and non-regular inputs are refused.
A log growing during reading is bounded to 8 MiB plus one detection byte.

The report is created exclusively: existing outputs, input logs, and output
symlinks are never overwritten. On POSIX its mode is `0600`; Windows permissions
inherit from the selected output directory. Use a directory private to the owner
when saving a report. The source logs themselves retain their existing content
and permissions; this command does not sanitize those original files.

## Fix the reported issue

| Code | Owner action |
| --- | --- |
| `configuration_error` | Run `python3 -m server --config YOUR.ini --check-config` locally. Correct the named setting and private access inputs; never attach the INI or registry to a public report. |
| `server_start_or_io_failed` | Confirm the bind IPv4 address belongs to this machine, the UDP port is free, and the state directory is writable. |
| `native_world_delivery_unavailable` | Legacy clients cannot receive dedicated AI/spawn policy. Use the matching authenticated server/client pair. |
| `udp_send_failed` | Check local network availability, firewall rules and peer reachability. |
| `local_server_runtime_failed` | Check the selected configuration, installed Python runtime and local server directory permissions. |

Exit `0` means a report was exported, not that the server passed acceptance. Exit
`2` means inputs/output were refused; the CLI returns a fixed path-free error.
Check the input count/size/type and choose a new filename in an existing writable
directory. Preserve the original logs locally for deeper investigation.

Next action (under one minute): run the export against one existing server log,
then open `issues` and `runs` in the resulting JSON.
