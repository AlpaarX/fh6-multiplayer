"""python -m server --config server.ini [--check-config]."""
import argparse
import json
import signal
import sys
import threading
from .config import ConfigError, load_config
from .runtime import run


def main(argv=None):
    parser = argparse.ArgumentParser(description='FH6 standalone private two-player server')
    parser.add_argument('--config', required=True, help='versioned INI configuration')
    parser.add_argument('--check-config', action='store_true', help='validate settings without binding or writing state')
    parser.add_argument('--bind', help='override server.bind with an IPv4 address')
    parser.add_argument('--port', type=int, help='override server.port')
    args = parser.parse_args(argv)
    try:
        config = load_config(args.config, bind=args.bind, port=args.port)
    except ConfigError as error:
        print(json.dumps({'event': 'configuration_error', 'message': str(error)}), file=sys.stderr)
        return 2
    if args.check_config:
        print(json.dumps({'event': 'configuration_valid', 'schema': config.schema, 'protocol': 2 if config.mode == 'authenticated' else 1,
                          'mode': config.mode}))
        return 0
    stop = threading.Event()
    def request_stop(signum, frame):
        stop.set()
    for name in ('SIGINT', 'SIGTERM', 'SIGBREAK'):
        if hasattr(signal, name):
            signal.signal(getattr(signal, name), request_stop)
    try:
        run(config, stop)
    except OSError:
        # OSError messages can contain private local paths; expose a stable public error.
        print(json.dumps({'event': 'server_start_or_io_failed',
                          'message': 'Check bind address/port and state-directory permissions.'}), file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
