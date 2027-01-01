#!/usr/bin/env python3
"""Temporarily serve only the Windows test ZIP at a random, unlisted LAN URL."""
import argparse
import functools
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import secrets
import json
import re

BUNDLE = Path(__file__).resolve().parent/'build/fh6-lan-windows.zip'


class Handler(BaseHTTPRequestHandler):
    def __init__(self, *args, route, bundle=BUNDLE, update_root=None, update_route=None, **kwargs):
        self.route = route
        self.bundle = bundle
        self.update_root = update_root
        self.update_route = update_route
        super().__init__(*args, **kwargs)

    def do_HEAD(self):
        self.send_bundle(head=True)

    def do_GET(self):
        self.send_bundle(head=False)

    def send_bundle(self, head):
        target = self.bundle if self.path == self.route else None
        if self.update_root and self.update_route and self.path.startswith(self.update_route+'/'):
            relative = self.path[len(self.update_route)+1:]
            if relative in ('latest.ini','latest.sig') or re.fullmatch(r'releases/[0-9a-f]{64}/(?:launcher-ui\.exe|fh6-client\.exe)',relative):
                target = self.update_root/relative
        if target is None or not target.is_file():
            self.send_error(404)
            return
        with target.open('rb') as file:
            content = file.read()
        self.send_response(200)
        self.send_header('Content-Type', 'application/zip' if target.suffix=='.zip' else 'application/octet-stream')
        self.send_header('Content-Length', str(len(content)))
        self.send_header('Content-Disposition', f'attachment; filename="{target.name}"')
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        if not head:
            try:
                self.wfile.write(content)
                self.wfile.flush()
                print(f'ZIP_DOWNLOAD_SERVED bytes={len(content)} client={self.client_address[0]}', flush=True)
            except (BrokenPipeError, ConnectionResetError):
                pass

    def log_message(self, *args):
        pass  # Avoid logging capability URLs.


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bind', required=True)
    parser.add_argument('--port', type=int, default=8765)
    parser.add_argument('--file', type=Path, default=BUNDLE)
    parser.add_argument('--updates', type=Path, help='Signed release directory; enables stable update routes')
    args = parser.parse_args()
    bundle = args.file.expanduser().resolve()
    if not bundle.is_file():
        parser.error('Windows bundle missing')
    token=secrets.token_urlsafe(18)
    if args.updates:
        settings=Path(__file__).resolve().parent/'launcher-update-host.json'
        token=json.loads(settings.read_text())['token']
    route = f'/{token}/{bundle.name}'
    handler = functools.partial(Handler, route=route, bundle=bundle,
                                update_root=args.updates.resolve() if args.updates else None,
                                update_route=f'/{token}/updates' if args.updates else None)
    with ThreadingHTTPServer((args.bind, args.port), handler) as server:
        print(f'DOWNLOAD_URL=http://{args.bind}:{server.server_port}{route}', flush=True)
        server.serve_forever()


if __name__ == '__main__':
    main()
