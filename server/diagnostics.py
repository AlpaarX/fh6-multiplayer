"""Export bounded, allowlisted diagnostics from explicitly supplied server logs."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import stat
import sys

MAX_BYTES = 8 * 1024 * 1024
MAX_LINE = 4096
MAX_LINES = 100000
MAX_RUNS = 256
EVENTS = ('server_ready', 'membership_changed', 'server_stopped',
          'native_world_delivery_unavailable', 'udp_send_failed',
          'configuration_error', 'server_start_or_io_failed',
          'configuration_valid', 'local_server_runtime_failed')
FIXES = {
    'configuration_error': 'Run --check-config locally; correct its named field and private access inputs.',
    'server_start_or_io_failed': 'Check bind address, UDP port conflicts, and state-directory permissions.',
    'native_world_delivery_unavailable': 'Use matching authenticated clients/server for server-owned AI and spawn.',
    'udp_send_failed': 'Check local network availability, firewall rules, and peer connectivity.',
    'local_server_runtime_failed': 'Check local server configuration, runtime permissions, and Python installation.',
}


class DiagnosticError(ValueError):
    pass


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError('duplicate key')
        result[key] = value
    return result


def read_log(path):
    """Bounded ordinary-file snapshot; paths/raw content never enter the report."""
    path = Path(path)
    try:
        if path.is_symlink():
            raise DiagnosticError('log: expected a bounded ordinary file')
        fd = os.open(path, os.O_RDONLY | getattr(os, 'O_NOFOLLOW', 0) | getattr(os, 'O_NONBLOCK', 0))
        with os.fdopen(fd, 'rb') as stream:
            info = os.fstat(stream.fileno())
            if not stat.S_ISREG(info.st_mode) or info.st_size > MAX_BYTES:
                raise DiagnosticError('log: expected a bounded ordinary file')
            data = stream.read(MAX_BYTES + 1)
    except OSError as error:
        raise DiagnosticError('log: cannot read a bounded ordinary file') from error
    if len(data) > MAX_BYTES:
        raise DiagnosticError('log: exceeds byte limit')
    return data


def summarize(paths):
    paths = list(paths)
    if not 1 <= len(paths) <= 8:
        raise DiagnosticError('log: supply one to eight files')
    counts = Counter()
    runs = []
    sources = []
    seen_files = set()
    for source_id, path in enumerate(paths, 1):
        # A file repeated under another name must not inflate evidence.
        info = Path(path).stat()
        identity = (info.st_dev, info.st_ino)
        if identity in seen_files:
            raise DiagnosticError('log: duplicate input file')
        seen_files.add(identity)
        data = read_log(path)
        lines = data.splitlines()
        if len(lines) > MAX_LINES:
            raise DiagnosticError('log: exceeds line limit')
        source = dict(id=source_id, bytes=len(data), lines=len(lines), ignored_lines=0, accepted_events=0)
        # Session IDs are never exported; local ordinals cannot reveal credentials.
        sessions = {}
        for line in lines:
            if len(line) > MAX_LINE:
                source['ignored_lines'] += 1
                continue
            try:
                item = json.loads(line, object_pairs_hook=unique)
            except (ValueError, UnicodeError, RecursionError):
                source['ignored_lines'] += 1
                continue
            if type(item) is not dict or item.get('event') not in EVENTS:
                source['ignored_lines'] += 1
                continue
            event = item['event']
            counts[event] += 1
            source['accepted_events'] += 1
            session = item.get('session')
            if type(session) is not str or len(session) != 16 or any(c not in '0123456789abcdef' for c in session):
                continue
            run = sessions.get(session)
            if run is None:
                if len(runs) >= MAX_RUNS:
                    raise DiagnosticError('log: exceeds session limit')
                run = dict(id=len(runs)+1, source=source_id, ready=False, stopped=False,
                           last_players=None, protocol=None, mode=None)
                sessions[session] = run
                runs.append(run)
            if event == 'server_ready':
                run['ready'] = True
                run['stopped'] = False
                protocol, mode = item.get('protocol'), item.get('mode')
                if type(protocol) is int and protocol in (1, 2):
                    run['protocol'] = protocol
                if mode in ('authenticated', 'dedicated-legacy'):
                    run['mode'] = mode
            elif event == 'server_stopped':
                run['stopped'] = True
            players = item.get('players')
            if type(players) is int and 0 <= players <= 2:
                run['last_players'] = players
        sources.append(source)
    issues = [dict(code=event, count=counts[event], action=action)
              for event, action in FIXES.items() if counts[event]]
    return dict(schema=1, kind='server-diagnostic-summary',
                observation='supplied-log-snapshots-only', live_health='not-probed',
                sources=sources, runs=runs, events=dict(sorted(counts.items())), issues=issues)


def write_report(path, report):
    # A new output prevents accidental replacement of source logs or earlier evidence.
    try:
        fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, 'w', encoding='utf-8') as stream:
            json.dump(report, stream, indent=2, sort_keys=True)
            stream.write('\n')
    except OSError as error:
        raise DiagnosticError('output: cannot create a new report file') from error


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--log', action='append', required=True, type=Path, help='explicit server stdout log; repeat up to eight times')
    parser.add_argument('--output', required=True, type=Path, help='new report file in an existing directory')
    args = parser.parse_args(argv)
    try:
        report = summarize(args.log)
        write_report(args.output, report)
    except (DiagnosticError, OSError):
        # Exception text can contain private filenames; never render it.
        print(json.dumps(dict(error='diagnostic_export_failed',
                              action='Use one to eight bounded ordinary log files and a new output path in an existing writable directory.')), file=sys.stderr)
        return 2
    print(json.dumps(dict(event='diagnostic_exported', sources=len(report['sources']), runs=len(report['runs']))))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
