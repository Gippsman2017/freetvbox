import http.server
import os
import sys
import time

OWN = sys.argv[1]
SLOW_BYTES = 8192
asked = []
sent = [0]
SLOW_WAIT_S = 0.1
PART_BYTES = 65536
SEND_TO = {
    '/to-loopback': 'http://127.0.0.1:8099/h264-aac.mp4',
    '/to-own': f'http://{OWN}:8099/h264-aac.mp4',
    '/to-file': 'file:///etc/passwd',
    '/to-good': '/h264-aac.mp4',
}


class Handler(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        self.captions = ''
        if self.path == '/requests':
            count = len(asked)
            asked.clear()
            self.send_response(200)
            self.end_headers()
            self.wfile.write(str(count).encode())
            return
        if self.path == '/bytes':
            count, sent[0] = sent[0], 0
            self.send_response(200)
            self.end_headers()
            self.wfile.write(str(count).encode())
            return
        asked.append(self.path)
        slow = self.path.startswith('/slow/')
        if slow:
            self.path = self.path.replace('/slow', '', 1)
        if self.path.startswith('/wait-'):
            wait, self.path = self.path.removeprefix('/wait-').split('/', 1)
            self.path = '/' + self.path
            time.sleep(int(wait) / 1000)
        if self.path.startswith('/captioned/'):
            self.path = self.path.replace('/captioned', '', 1)
            if self.headers.get('getCaptionInfo.sec') == '1':
                self.captions = f'http://{self.headers["Host"]}/film.srt'
        if self.path.startswith('/captioned-away/'):
            self.path = self.path.replace('/captioned-away', '', 1)
            self.captions = 'http://192.0.2.1:8099/film.srt'
        if self.path == '/huge.srt':
            self.send_response(200)
            self.end_headers()
            self.wfile.write(b'1\n00:00:01,000 --> 00:00:02,000\nHello\n\n' * 110000)
            return
        if self.path == '/page.srt':
            self.send_response(200)
            self.end_headers()
            self.wfile.write(b'<!DOCTYPE html><html></html>')
            return
        if self.path in SEND_TO:
            self.send_response(302)
            self.send_header('Location', SEND_TO[self.path])
            self.end_headers()
            return
        wanted = self.headers.get('Range', '')
        if not wanted.startswith('bytes='):
            super().do_GET()
            return
        path = self.translate_path(self.path)
        size = os.path.getsize(path)
        start = int(wanted[6:].split('-')[0])
        self.send_response(206)
        self.send_header('Content-Range', f'bytes {start}-{size - 1}/{size}')
        self.send_header('Content-Length', str(size - start))
        self.end_headers()
        with open(path, 'rb') as file:
            file.seek(start)
            while part := file.read(SLOW_BYTES if slow else PART_BYTES):
                self.wfile.write(part)
                sent[0] += len(part)
                if slow:
                    time.sleep(SLOW_WAIT_S)

    def end_headers(self):
        if getattr(self, 'captions', ''):
            self.send_header('CaptionInfo.sec', self.captions)
        super().end_headers()

    def log_message(self, *words):
        pass


http.server.ThreadingHTTPServer(('0.0.0.0', 8099), Handler).serve_forever()
