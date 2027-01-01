#!/usr/bin/env python3
"""Read-only, resumable LAN copy of the installed game; no intermediate archive."""
import argparse
from functools import partial
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import io
import json
from pathlib import Path
import re
import secrets
import zipfile

ROOT = Path(__file__).resolve().parent
GAME = ROOT.parent/'Forza Horizon 6/game'


def inventory(root):
    files = []
    for path in sorted(root.rglob('*')):
        if path.is_symlink() or not path.is_file() or path.name.startswith('vkd3d-proton.cache'):
            continue
        path.resolve().relative_to(root.resolve())
        stat = path.stat()
        files.append({'index': len(files), 'path': path.relative_to(root).as_posix(),
                      'size': stat.st_size, 'mtime_ns': stat.st_mtime_ns})
    raw = json.dumps(files, separators=(',', ':')).encode()
    return {'id': hashlib.sha256(raw).hexdigest(), 'bytes': sum(f['size'] for f in files), 'files': files}


class Handler(BaseHTTPRequestHandler):
    def __init__(self, *args, root, manifest, prefix, bundle, **kwargs):
        self.root, self.manifest, self.prefix, self.bundle = root, manifest, prefix, bundle
        super().__init__(*args, **kwargs)

    def log_message(self, *args):
        pass

    def reply(self, content, mime, head=False):
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(content)))
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        if not head:
            self.wfile.write(content)

    def do_HEAD(self):
        self.route(True)

    def do_GET(self):
        try:
            self.route(False)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def route(self, head):
        if not self.path.startswith(self.prefix + '/'):
            self.send_error(404);return
        route = self.path[len(self.prefix)+1:]
        if route == 'forza-launcher.zip':
            return self.reply((ROOT/'build/forza-multiplayer-windows.zip').read_bytes(), 'application/zip', head)
        if route == 'copy-game.zip':
            return self.reply(self.bundle, 'application/zip', head)
        if route == 'manifest.json':
            return self.reply(json.dumps(self.manifest).encode(), 'application/json', head)
        match = re.fullmatch(r'(file|sha256)/(\d+)', route)
        if not match:
            self.send_error(404);return
        index = int(match[2])
        if index >= len(self.manifest['files']):
            self.send_error(404);return
        record = self.manifest['files'][index]
        path = self.root/record['path']
        try:
            path.resolve().relative_to(self.root.resolve())
            if path.is_symlink():
                self.send_error(409);return
            with path.open('rb') as source:
                import os
                stat = os.fstat(source.fileno())
                if stat.st_size != record['size'] or stat.st_mtime_ns != record['mtime_ns']:
                    self.send_error(409, 'Source changed; ask host to refresh transfer');return
                if match[1] == 'sha256':
                    digest = hashlib.file_digest(source, 'sha256').hexdigest()
                    return self.reply(json.dumps({'sha256': digest}).encode(), 'application/json', head)
                start, end = 0, stat.st_size-1
                ranged = self.headers.get('Range')
                if ranged:
                    bounds = re.fullmatch(r'bytes=(\d+)-(\d*)', ranged)
                    if not bounds:
                        self.send_error(416);return
                    start = int(bounds[1]);end = min(int(bounds[2]) if bounds[2] else end, end)
                    if start > end:
                        self.send_error(416);return
                length = max(0, end-start+1)
                self.send_response(206 if ranged else 200)
                self.send_header('Content-Type', 'application/octet-stream')
                self.send_header('Accept-Ranges', 'bytes')
                self.send_header('Content-Length', str(length))
                if ranged:
                    self.send_header('Content-Range', f'bytes {start}-{end}/{stat.st_size}')
                self.end_headers()
                if head:return
                source.seek(start)
                remaining = length
                while remaining:
                    data = source.read(min(1024*1024, remaining))
                    if not data:break
                    self.wfile.write(data);remaining -= len(data)
        except (FileNotFoundError, ValueError):
            self.send_error(404)


def make_bundle(url):
    script = (ROOT/'copy_game.ps1').read_bytes()
    command = ('@echo off\r\ncd /d "%~dp0"\r\n'
               'echo Enter a NEW destination folder with at least 180 GB free when prompted.\r\n'
               f'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0copy-game.ps1" -Server "{url}"\r\n'
               'pause\r\n')
    data = io.BytesIO()
    with zipfile.ZipFile(data, 'w', zipfile.ZIP_DEFLATED) as archive:
        archive.writestr('copy-game.ps1', script)
        archive.writestr('START-COPY.cmd', command)
    return data.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bind', required=True)
    parser.add_argument('--port', type=int, default=8765)
    args = parser.parse_args()
    # Stable token within this transfer allows the Windows helper to resume.
    token_file = ROOT/'recordings/game-copy-token.txt'
    try:token = token_file.read_text().strip()
    except FileNotFoundError:
        import os
        token = secrets.token_urlsafe(24)
        fd = os.open(token_file, os.O_WRONLY|os.O_CREAT|os.O_EXCL, 0o600)
        with os.fdopen(fd, 'w') as out:out.write(token+'\n')
    prefix = '/'+token
    url = f'http://{args.bind}:{args.port}{prefix}'
    manifest = inventory(GAME)
    bundle = make_bundle(url)
    handler = partial(Handler, root=GAME, manifest=manifest, prefix=prefix, bundle=bundle)
    with ThreadingHTTPServer((args.bind, args.port), handler) as server:
        print(f'GAME_COPY_HELPER={url}/copy-game.zip', flush=True)
        print(f'GAME_COPY_READY files={len(manifest["files"])} bytes={manifest["bytes"]}', flush=True)
        server.serve_forever()


if __name__ == '__main__':
    main()
