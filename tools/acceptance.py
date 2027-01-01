#!/usr/bin/env python3
"""Collect user-supplied live acceptance evidence; never run or control a game."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import stat
import tempfile
import os

CHECKS = ('two_pc_build_and_driving', 'renewals_no_disruption', 'ai_while_alone',
          'pause_and_loading', 'cleanup_survival')
MIN_SECONDS = {'renewals_no_disruption': 1080, 'ai_while_alone': 30, 'cleanup_survival': 60}
MAX_LOG_BYTES = 64 * 1024 * 1024
MAX_TOTAL_BYTES = 128 * 1024 * 1024
REQUIRED_CAPABILITIES = {'version': 1, 'world_control': True, 'authorization_renewal': True}


class EvidenceError(ValueError):
    pass


def utc_now():
    return datetime.now(timezone.utc).isoformat()


def unique_fields(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise EvidenceError('duplicate JSON field')
        result[key] = value
    return result


def bounded_file(path, maximum, label):
    path = Path(path)
    try:
        info = path.stat()
        if not stat.S_ISREG(info.st_mode) or info.st_size > maximum:
            raise EvidenceError(label + ': expected a bounded regular file')
        with path.open('rb') as stream:
            data = stream.read(maximum + 1)
        if len(data) > maximum:
            raise EvidenceError(label + ': file exceeded size bound')
        return data
    except OSError as error:
        raise EvidenceError(label + ': cannot read supplied file') from error


def new_record(run_id, build):
    if not re.fullmatch(r'[A-Za-z0-9_-]{1,64}', run_id):
        raise EvidenceError('run_id: use 1..64 letters, digits, underscores or hyphens')
    binary = bounded_file(build, 32 * 1024 * 1024, 'build')
    if len(binary) < 64 or binary[:2] != b'MZ':
        raise EvidenceError('build: expected the Windows production helper PE binary')
    pe_offset = int.from_bytes(binary[60:64], 'little')
    if pe_offset > len(binary)-4 or binary[pe_offset:pe_offset+4] != b'PE\0\0':
        raise EvidenceError('build: expected the Windows production helper PE binary')
    return {'schema': 2, 'run_id': run_id, 'build_sha256': hashlib.sha256(binary).hexdigest(),
            'created_at': utc_now(), 'attestations': {},
            'required_capabilities': dict(REQUIRED_CAPABILITIES)}


def valid_timestamp(value):
    if not isinstance(value, str) or not re.fullmatch(r'\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d{1,6})?\+00:00', value):
        return False
    try:
        datetime.fromisoformat(value)
        return True
    except ValueError:
        return False


def validate_record(record):
    if not isinstance(record, dict) or type(record.get('schema')) is not int or record['schema'] not in (1, 2):
        raise EvidenceError('record: invalid schema')
    expected = {'schema', 'run_id', 'build_sha256', 'created_at', 'attestations'}
    if record['schema'] == 2:
        expected.add('required_capabilities')
        requirement = record.get('required_capabilities')
        if (type(requirement) is not dict or set(requirement) != set(REQUIRED_CAPABILITIES) or
                type(requirement.get('version')) is not int or requirement['version'] != 1 or
                requirement.get('world_control') is not True or requirement.get('authorization_renewal') is not True):
            raise EvidenceError('record: invalid capability requirement')
    if (set(record) != expected or
            not isinstance(record['run_id'], str) or
            not re.fullmatch(r'[A-Za-z0-9_-]{1,64}', record['run_id']) or
            not isinstance(record['build_sha256'], str) or
            not re.fullmatch(r'[a-f0-9]{64}', record['build_sha256']) or
            not valid_timestamp(record['created_at']) or
            not isinstance(record['attestations'], dict)):
        raise EvidenceError('record: invalid schema')
    for check, value in record['attestations'].items():
        if (check not in CHECKS or not isinstance(value, dict) or
                set(value) != {'result', 'seconds', 'recorded_at'} or
                value['result'] not in ('pass', 'fail', 'pending') or
                type(value['seconds']) is not int or not 0 <= value['seconds'] <= 86400 or
                not valid_timestamp(value['recorded_at'])):
            raise EvidenceError('record: invalid attestation')
        if value['result'] == 'pass' and value['seconds'] < MIN_SECONDS.get(check, 0):
            raise EvidenceError('record: observation shorter than required duration')
    return record


def load_record(path):
    data = bounded_file(path, 32768, 'record')
    try:
        return validate_record(json.loads(data, object_pairs_hook=unique_fields))
    except (ValueError, TypeError, UnicodeError, RecursionError) as error:
        raise EvidenceError('record: invalid JSON or evidence schema') from error


def record_attestation(record, check, result, seconds):
    validate_record(record)
    if check not in CHECKS or result not in ('pass', 'fail', 'pending'):
        raise EvidenceError('record: unknown check or result')
    if type(seconds) is not int or not 0 <= seconds <= 86400:
        raise EvidenceError('record: seconds must be 0..86400')
    if result == 'pass' and seconds < MIN_SECONDS.get(check, 0):
        raise EvidenceError('record: observation shorter than required duration')
    record['attestations'][check] = {'result': result, 'seconds': seconds, 'recorded_at': utc_now()}
    return record


def save_new(path, value):
    with Path(path).open('x', encoding='utf-8') as stream:
        json.dump(value, stream, indent=2, sort_keys=True)
        stream.write('\n')


def save_record(path, value):
    path = Path(path)
    fd, temporary = tempfile.mkstemp(prefix='.acceptance-', dir=path.parent)
    try:
        with os.fdopen(fd, 'w', encoding='utf-8') as stream:
            json.dump(value, stream, indent=2, sort_keys=True)
            stream.write('\n')
        os.replace(temporary, path)
    finally:
        Path(temporary).unlink(missing_ok=True)


def boolean_fields(line, names):
    fields = dict(re.findall(r'\b([A-Za-z_0-9]+)=([^\s]+)', line))
    return {name: fields.get(name) == 'yes' for name in names}, all(name in fields for name in names)


def parse_client(text):
    events, failures = [], []
    for number, line in enumerate(text.splitlines(), 1):
        if re.search(r'\bfixture=yes\b|\b[A-Z0-9_]*FIXTURE[A-Z0-9_]*=|\bAUTH_NATIVE_|\bNETWORK_TEST_', line):
            failures.append({'line': number, 'code': 'fixture_or_simulated_source'})
        if line.startswith(('NETWORK_AUTH_REFUSED=', 'NETWORK_REFUSED=', 'NETWORK_AUTH_EXPIRED ',
                            'SPAWN_REFUSED=', 'NETWORK_GAME_CLOSED ', 'TARGET_EXITED')):
            failures.append({'line': number, 'code': 'native_session_error_or_game_exit'})
        event = None
        if line.startswith('NETWORK_CAPABILITIES '):
            match = re.fullmatch(r'NETWORK_CAPABILITIES version=([0-9]{1,10}) world_control=(yes|no) authorization_renewal=(yes|no)', line)
            if match and int(match[1]) <= 0xffffffff:
                event = {'event': 'capabilities', 'version': int(match[1]),
                         'world_control': match[2] == 'yes', 'authorization_renewal': match[3] == 'yes'}
                if any(event[name] != value for name, value in REQUIRED_CAPABILITIES.items()):
                    failures.append({'line': number, 'code': 'capability_agreement_mismatch'})
            else:
                failures.append({'line': number, 'code': 'capability_agreement_invalid'})
        elif line.startswith('NETWORK_READY '):
            peer = re.search(r'\bpeer=([12])\b', line)
            event = {'event': 'admitted', 'authenticated': bool(re.search(r'\bauthenticated=yes\b', line)),
                     'peer': int(peer.group(1)) if peer else 0}
            if not event['authenticated'] or not event['peer']:
                failures.append({'line': number, 'code': 'not_authenticated_protocol2'})
        elif line == 'NETWORK_AUTH_RENEWED native_session=preserved':
            event = {'event': 'renewed'}
        elif line.startswith('NETWORK_PEER_JOINED '):
            event = {'event': 'peer_joined'}
        elif line in ('NETWORK_PEER_LEFT', 'NETWORK_PEER_TIMEOUT'):
            event = {'event': 'peer_left'}
        elif line.startswith('SPAWN_READY '):
            verified = bool(re.search(r'\bverified=yes\b', line))
            event = {'event': 'native_ready', 'verified': verified}
            if not verified:
                failures.append({'line': number, 'code': 'native_creation_unverified'})
        elif line.startswith('WORLD_POLICY_LOCAL '):
            match = re.fullmatch(r'WORLD_POLICY_LOCAL flags=([01]) status=([0-3])', line)
            if match:
                event = {'event': 'world', 'flags': int(match[1]), 'status': int(match[2])}
                if event['status'] >= 2:
                    failures.append({'line': number, 'code': 'native_world_unsupported_or_failed'})
        elif line.startswith('NETWORK_WAITING '):
            event = {'event': 'waiting'}
        elif line == 'NETWORK_LOCAL_UNAVAILABLE waiting=yes':
            event = {'event': 'local_unavailable'}
        elif line == 'NETWORK_LOCAL_READY':
            event = {'event': 'local_ready'}
        elif line == 'SESSION_EVENT server-stopped':
            event = {'event': 'server_stopped'}
        elif line == 'SESSION_EVENT session-stopped':
            event = {'event': 'session_stopped'}
        elif line.startswith('SPAWN_RESULT '):
            names = ('ready', 'removed', 'original_code', 'callback_original', 'allocation_released')
            fields, complete = boolean_fields(line, names)
            survival, survival_present = boolean_fields(line, ('survived_1s',))
            if 'survived_60s=' in line:
                survival, survival_present = boolean_fields(line, ('survived_60s',))
            complete = complete and survival_present and bool(re.search(r'\bmode=6\b', line))
            good = complete and all(fields.values()) and all(survival.values())
            event = {'event': 'cleanup', 'complete': complete, 'verified': good}
            explicitly_bad = any(re.search(r'\b' + name + r'=(?:NO|no)\b', line) for name in names + ('survived_1s', 'survived_60s'))
            if explicitly_bad or (complete and not good):
                failures.append({'line': number, 'code': 'native_cleanup_failed'})
        elif line.startswith('SPAWN_STATUS '):
            match = re.search(r'\berror=([0-9]+)\b', line)
            if match and int(match[1]):
                failures.append({'line': number, 'code': 'native_status_error'})
        if event:
            events.append({'line': number, **event})
    if sum(e['event'] == 'admitted' for e in events) > 1:
        failures.append({'line': 0, 'code': 'multiple_admissions_split_log_by_helper_run'})
    if sum(e['event'] == 'capabilities' for e in events) > 1:
        failures.append({'line': 0, 'code': 'multiple_capability_agreements_split_log_by_helper_run'})
    admissions = [e for e in events if e['event'] == 'admitted']
    stops = [e for e in events if e['event'] == 'session_stopped']
    if admissions:
        for event in events:
            if event['event'] not in ('admitted', 'capabilities') and event['line'] < admissions[0]['line']:
                failures.append({'line': event['line'], 'code': 'native_event_before_admission'})
            if event['event'] == 'capabilities' and event['line'] >= admissions[0]['line']:
                failures.append({'line': event['line'], 'code': 'capability_agreement_after_admission'})
            if stops and event['line'] > stops[0]['line']:
                failures.append({'line': event['line'], 'code': 'native_event_after_session_stopped'})
            if event['event'] == 'renewed' and (event['line'] < admissions[0]['line'] or
                    any(stop['line'] < event['line'] for stop in stops)):
                failures.append({'line': event['line'], 'code': 'renewal_outside_admission'})
    joined = [e for e in events if e['event'] == 'peer_joined']
    server_stop = next((e['line'] for e in events if e['event'] == 'server_stopped'), float('inf'))
    if joined and any(e['event'] == 'world' and e['flags'] == 1 and e['status'] == 1 and
                      e['line'] < joined[0]['line'] for e in events):
        for event in events:
            if event['event'] == 'world' and event['flags'] == 0 and joined[0]['line'] < event['line'] < server_stop:
                failures.append({'line': event['line'], 'code': 'configured_ai_policy_reset_before_server_stop'})
    return {'events': events, 'failures': failures}


def parse_server(text):
    events, failures = [], []
    for number, line in enumerate(text.splitlines(), 1):
        try:
            value = json.loads(line, object_pairs_hook=unique_fields)
        except (ValueError, TypeError, RecursionError):
            continue
        if not isinstance(value, dict):
            continue
        name = value.get('event')
        event = None
        if value.get('level') == 'error':
            failures.append({'line': number, 'code': 'server_error_event'})
        if name == 'server_ready':
            good = type(value.get('protocol')) is int and value.get('protocol') == 2 and value.get('mode') == 'authenticated'
            event = {'event': 'server_ready', 'authenticated': good}
            if not good:
                failures.append({'line': number, 'code': 'server_not_authenticated_protocol2'})
        elif name == 'membership_changed' and type(value.get('players')) is int and 0 <= value['players'] <= 2:
            event = {'event': name, 'players': value['players']}
        elif name == 'server_stopped':
            event = {'event': name}
        elif name in ('udp_send_failed', 'native_world_delivery_unavailable'):
            failures.append({'line': number, 'code': 'server_runtime_error'})
        if event:
            events.append({'line': number, **event})
    if sum(e['event'] == 'server_ready' for e in events) > 1:
        failures.append({'line': 0, 'code': 'multiple_server_runs_split_log'})
    return {'events': events, 'failures': failures}


def collect(path, role, index):
    identity = f'{role}:{index}'
    data = bounded_file(path, MAX_LOG_BYTES, identity)
    try:
        text = data.decode('utf-8')
    except UnicodeError as error:
        raise EvidenceError(identity + ': expected UTF-8 log') from error
    if text.count('\n') > 100000:
        raise EvidenceError(identity + ': log line count exceeds bound')
    if any(len(line) > 65536 for line in text.splitlines()):
        raise EvidenceError(identity + ': log line exceeds bound')
    parsed = parse_server(text) if role == 'server' else parse_client(text)
    if role == 'server' and re.search(r'\bfixture=yes\b|\b[A-Z0-9_]*FIXTURE[A-Z0-9_]*=|\bAUTH_NATIVE_|\bNETWORK_TEST_', text):
        parsed['failures'].append({'line': 0, 'code': 'fixture_or_simulated_source'})
    return {'id': identity, 'role': role, 'bytes': len(data),
            'sha256': hashlib.sha256(data).hexdigest(), **parsed}


def events(source, kind):
    return [e for e in source['events'] if e['event'] == kind]


def capability_evidence(sources):
    clients = [s for s in sources if s['role'] in ('client_a', 'client_b')]
    if not clients or not all(any(s['role'] == role for s in clients) for role in ('client_a', 'client_b')):
        return False
    for source in clients:
        admitted, agreements = events(source, 'admitted'), events(source, 'capabilities')
        # The production helper prints agreement immediately before readiness.
        # An earlier run/preflight or another reconnect source cannot supply it.
        if len(admitted) != 1 or len(agreements) != 1 or agreements[0]['line'] != admitted[0]['line']-1:
            return False
        if any(agreements[0][name] != value for name, value in REQUIRED_CAPABILITIES.items()):
            return False
    return True


def machine_checks(sources, require_capabilities=False):
    clients = {role: [s for s in sources if s['role'] == role] for role in ('client_a', 'client_b')}
    servers = [s for s in sources if s['role'] == 'server']
    both_native = all(any(events(s, 'admitted') and events(s, 'peer_joined') and
                              any(e['verified'] for e in events(s, 'native_ready'))
                              for s in clients[role]) for role in clients)
    server_join = any(events(s, 'server_ready') and
                      any(e['players'] == 2 for e in events(s, 'membership_changed')) for s in servers)
    renewals = all(any(len(events(s, 'renewed')) >= 2 and len(events(s, 'admitted')) == 1
                       and all(e['line'] > events(s, 'admitted')[0]['line'] for e in events(s, 'renewed'))
                       and not any(e['line'] < events(s, 'renewed')[-1]['line']
                                   for e in events(s, 'session_stopped')) for s in clients[role]) for role in clients)
    alone = False
    for source in clients['client_a']:
        joined, left = events(source, 'peer_joined'), events(source, 'peer_left')
        applied = [e for e in events(source, 'world') if e['flags'] == 1 and e['status'] == 1]
        if not joined or not left or not applied or applied[0]['line'] >= joined[0]['line']:
            continue
        for departure in left:
            if departure['line'] <= joined[0]['line']:
                continue
            ending = next((e['line'] for e in events(source, 'server_stopped')
                           if e['line'] > departure['line']), float('inf'))
            reset = any(e['flags'] == 0 and departure['line'] < e['line'] < ending
                        for e in events(source, 'world'))
            continued = any(departure['line'] < e['line'] < ending for e in events(source, 'waiting'))
            alone |= continued and not reset
    loading = any(any(ready['line'] > unavailable['line'] for ready in events(s, 'local_ready')
                      for unavailable in events(s, 'local_unavailable')) for role in clients for s in clients[role])
    cleanup = True
    for role in clients:
        if not clients[role] or not any(events(s, 'server_stopped') and events(s, 'session_stopped')
                                       and events(s, 'server_stopped')[-1]['line'] < events(s, 'session_stopped')[-1]['line']
                                       for s in clients[role]):
            cleanup = False
        for source in clients[role]:
            native = events(source, 'native_ready')
            results = events(source, 'cleanup')
            # Each resource-owning cycle needs its own later successful cleanup;
            # an earlier preflight/result cannot certify the most recent cycle.
            if not events(source, 'session_stopped') or any(not r['verified'] for r in results):
                cleanup = False
            for start in native:
                next_start = next((e['line'] for e in native if e['line'] > start['line']), float('inf'))
                if not any(start['line'] < r['line'] < next_start and r['verified'] for r in results):
                    cleanup = False
    cleanup &= any(events(s, 'server_stopped') for s in servers)
    result = dict(zip(CHECKS, (both_native and server_join, renewals, alone, loading, cleanup)))
    if require_capabilities and not capability_evidence(sources):
        result = {check: False for check in CHECKS}
    return result


def make_report(record, client_a_logs=(), client_b_logs=(), server_logs=()):
    validate_record(record)
    supplied = [('client_a', client_a_logs), ('client_b', client_b_logs), ('server', server_logs)]
    sources, fingerprints, total = [], set(), 0
    for role, paths in supplied:
        if len(paths) > 8:
            raise EvidenceError(role + ': at most eight logs per role')
        for index, path in enumerate(paths, 1):
            source = collect(path, role, index)
            if source['sha256'] in fingerprints:
                source['failures'].append({'line': 0, 'code': 'duplicate_log_source'})
            fingerprints.add(source['sha256'])
            total += source['bytes']
            if total > MAX_TOTAL_BYTES:
                raise EvidenceError('logs: combined size exceeds bound')
            sources.append(source)
    slots = {role: {e['peer'] for source in sources if source['role'] == role
                    for e in events(source, 'admitted') if e['peer']}
             for role in ('client_a', 'client_b')}
    if slots['client_a'] & slots['client_b']:
        # This case keeps A admitted while B leaves/rejoins, so their assigned
        # slots cannot overlap. Membership alone cannot establish this binding.
        next(source for source in sources if source['role'] == 'client_b')['failures'].append(
            {'line': 0, 'code': 'client_roles_share_assigned_slot'})
    requires_capabilities = record['schema'] == 2
    machine = machine_checks(sources, requires_capabilities)
    source_failed = any(s['failures'] for s in sources)
    checks = {}
    for check in CHECKS:
        attestation = record['attestations'].get(check)
        manual = attestation['result'] if attestation else 'pending'
        status = 'fail' if source_failed or manual == 'fail' else 'pass' if machine[check] and manual == 'pass' else 'pending'
        checks[check] = {'status': status, 'machine_evidence': 'present' if machine[check] else 'missing',
                         'manual_attestation': manual, 'minimum_observed_seconds': MIN_SECONDS.get(check, 0)}
    overall = 'fail' if any(c['status'] == 'fail' for c in checks.values()) else 'pass' if all(c['status'] == 'pass' for c in checks.values()) else 'pending'
    report = {'schema': record['schema'], 'run_id': record['run_id'], 'build_sha256': record['build_sha256'],
            'generated_at': utc_now(), 'status': overall, 'checks': checks,
            'attestations': record['attestations'], 'sources': sources,
            'capability_evidence': ('present' if capability_evidence(sources) else 'missing') if requires_capabilities else 'not-required-by-schema1-record',
            'scope': 'User-attested live evidence only; logs are not cryptographically attested. No game/process actions performed.'}
    if requires_capabilities:
        report['required_capabilities'] = dict(record['required_capabilities'])
    return report


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    init = commands.add_parser('init', help='create an empty evidence record; does not start anything')
    init.add_argument('--record', required=True)
    init.add_argument('--run-id', required=True)
    init.add_argument('--build', required=True, help='explicit production helper binary path to fingerprint')
    record = commands.add_parser('record', help='explicitly record a user observation')
    record.add_argument('--record', required=True)
    record.add_argument('--check', choices=CHECKS, required=True)
    record.add_argument('--result', choices=('pass', 'fail', 'pending'), required=True)
    record.add_argument('--seconds', type=int, default=0)
    report = commands.add_parser('report', help='read supplied logs; write a redacted evidence report')
    report.add_argument('--record', required=True)
    report.add_argument('--client-a-log', action='append', default=[])
    report.add_argument('--client-b-log', action='append', default=[])
    report.add_argument('--server-log', action='append', default=[])
    report.add_argument('--output', help='new output path; an existing file is never overwritten')
    args = parser.parse_args(argv)
    try:
        if args.command == 'init':
            value = new_record(args.run_id, args.build)
            save_new(args.record, value)
            print(json.dumps({'created': True, 'run_id': value['run_id'], 'build_sha256': value['build_sha256']}))
            return 0
        if args.command == 'record':
            value = record_attestation(load_record(args.record), args.check, args.result, args.seconds)
            save_record(args.record, value)
            print(json.dumps({'recorded': args.check, 'result': args.result}))
            return 0
        value = make_report(load_record(args.record), args.client_a_log, args.client_b_log, args.server_log)
        if args.output:
            save_new(args.output, value)
        print(json.dumps(value, indent=2, sort_keys=True))
        return {'pass': 0, 'fail': 1, 'pending': 3}[value['status']]
    except (EvidenceError, OSError) as error:
        # Never echo supplied paths, file contents, raw logs, or credential values.
        message = str(error) if isinstance(error, EvidenceError) else 'output: cannot create or update named evidence file'
        print(json.dumps({'error': message}))
        return 2


if __name__ == '__main__':
    raise SystemExit(main())
