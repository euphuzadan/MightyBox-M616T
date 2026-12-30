import http.server
import socket
import ssl
import struct
import sys
import threading
import time
import urllib.parse

import ad_routes
import locked_routes
import playlist_routes
import redirect_routes

PRIVATE, OWN, PUBLIC, PUBLIC6, HOME6 = sys.argv[1:6]
PORT = 8098
FAR_PORT = 8108
FAR_SECONDS = 1.2
BLOCK = 8000
SONG = open('song.mp3', 'rb').read()
TITLES = [b"StreamTitle='';", b"StreamTitle='The Salt Flats - Low Tide';StreamUrl='';", b'',
          b"StreamTitle='Don't Stop\nstart 999000\nend 5';", b"StreamTitle='" + b'\xe6\x9d\xb1' * 1355 + b"';",
          b"StreamTitle='Caf\xe9';", b"StreamTitle='Caf\xe9';StreamUrl='x';", b"StreamTitle='';"]
NAMES = {'public.test': [PUBLIC], 'private.test': [PRIVATE], 'mixed.test': [PRIVATE, PUBLIC],
         'six.test': [PUBLIC6], 'homesix.test': [HOME6], 'mapped.test': [f'::ffff:{PRIVATE}'],
         'cdn.test': [PUBLIC], 'loop.test': ['127.0.0.1'], 'own.test': [OWN], 'long.test': [PUBLIC]}
hits = []
flips = [0]


def playlist(*lines):
    return '\n'.join(('#EXTM3U', '#EXT-X-TARGETDURATION:3', '#EXT-X-MEDIA-SEQUENCE:0') + lines).encode() + b'\n'


def segments(root, count=4):
    return [line for i in range(count) for line in ('#EXTINF:3.0,', f'{root}/index{i}.ts')]


PAGES = {
    '/live.m3u8': playlist(*segments('/clip')),
    '/master.m3u8': b'#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\n/whole.m3u8\n',
    '/whole.m3u8': playlist(*segments('/clip'), '#EXT-X-ENDLIST'),
    '/hung.m3u8': playlist('#EXTINF:3.0,', '/clip/index0.ts', '#EXTINF:3.0,', '/hang', *segments('/clip', 3),
                          '#EXT-X-ENDLIST'),
    '/child-private.m3u8': f'#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\nhttp://{PRIVATE}:{PORT}/whole.m3u8\n'.encode(),
    '/segment-private.m3u8': playlist(*segments(f'http://{PRIVATE}:{PORT}/clip'), '#EXT-X-ENDLIST'),
    '/segment-redirect.m3u8': playlist(*segments(f'/to?http://{PRIVATE}:{PORT}/clip'), '#EXT-X-ENDLIST'),
    '/key-private.m3u8': playlist(f'#EXT-X-KEY:METHOD=SAMPLE-AES,URI="http://{PRIVATE}:{PORT}/key"',
                                  *segments('/clip'), '#EXT-X-ENDLIST'),
    '/segment-file.m3u8': playlist('#EXTINF:3.0,', 'file:///etc/passwd', '#EXTINF:3.0,',
                                   'tcp://0.0.0.0:7000?listen=1', '#EXT-X-ENDLIST'),
    '/list.m3u': '#EXTM3U\r\n#EXTINF:-1,Café\r\nhttp://a.example/x\r\n'.encode(),
    '/zero.m3u': b'#EXTM3U\0\n',
    '/page-as-text': b'\xef\xbb\xbf\n <!DOCTYPE html><p>Hello',
    '/empty': b'',
}


def flood():
    first = int(time.time() * 2000)
    parts = [line for i in range(4) for line in ('#EXTINF:0.0,', f'/to?/clip/index0.ts%3f{first + i}')]
    return '\n'.join(('#EXTM3U', '#EXT-X-TARGETDURATION:0', f'#EXT-X-MEDIA-SEQUENCE:{first}', *parts)).encode()


class Handler(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        path, _, query = self.path.partition('?')
        if path == '/hits':
            answer = ' '.join(hits).encode()
            hits.clear()
            return self.send(answer, 'text/plain')
        hits.append(self.connection.getsockname()[0].replace('::ffff:', '') + path)
        home = f'http://{PRIVATE}:{PORT}'
        if redirect_routes.answer(self, path, home) or playlist_routes.answer(self, path, home) or \
                ad_routes.answer(self, path) or \
                locked_routes.answer(self, path, home, playlist_routes.send_range):
            return None
        if path in PAGES:
            return self.send(PAGES[path], 'application/octet-stream')
        if path == '/flood.m3u8':
            return self.send(flood(), 'application/octet-stream')
        if path.startswith('/clip/'):
            return self.send(open(path[6:], 'rb').read(), 'video/mp2t')
        if path.startswith('/file/'):
            return self.send(open(path[6:], 'rb').read(), 'application/octet-stream')
        if path == '/to' or path in ('/loop-a', '/loop-b'):
            target = {'/loop-a': '/loop-b', '/loop-b': '/loop-a'}.get(path, urllib.parse.unquote(query))
            self.send_response(302 if path == '/to' else 301)
            self.send_header('Location', target)
            self.send_header('Content-Length', '0')
            self.end_headers()
        elif path == '/page':
            self.send(b'<html>Hello', 'text/html; charset=utf-8')
        elif path == '/broken':
            self.send_error(500)
        elif path == '/radio':
            self.radio(b'HTTP/1.0 200 OK\r\n')
        elif path == '/old-radio':
            self.radio(b'ICY 200 OK\r\n')
        elif path == '/blocks':
            self.blocks(**{name: float(value) for name, value in urllib.parse.parse_qsl(query)})
        elif path == '/silent':
            time.sleep(60)
        elif path == '/hang':
            self.wfile.write(b'HTTP/1.0 200 OK\r\nContent-Type: video/mp2t\r\n\r\n')
            time.sleep(60)
        elif path == '/drip':
            self.wfile.write(b'HTTP/1.0 200 OK\r\n')
            for i in range(60):
                self.wfile.write(f'X-{i}: y\r\n'.encode())
                self.wfile.flush()
                time.sleep(1)
        elif path == '/endless':
            self.wfile.write(b'HTTP/1.0 200 OK\r\nContent-Type: audio/x-mpegurl\r\n\r\n')
            while True:
                self.wfile.write(b'#' * 65536)
        elif path == '/short':
            self.wfile.write(b'HTTP/1.0 200 OK\r\nContent-Length: 5000\r\n\r\n#EXTM3U\n')
        else:
            self.send_error(404)

    def radio(self, status):
        asked = self.headers.get('Icy-MetaData') == '1'
        self.wfile.write(status + b'Content-Type: audio/mpeg\r\nicy-name: Caf\xe9\t FM\r\n')
        if asked:
            self.wfile.write(f'icy-metaint: {BLOCK}\r\n'.encode())
        self.wfile.write(b'\r\n')
        titles = list(TITLES)
        for at in range(0, len(SONG), BLOCK):
            block = SONG[at:at + BLOCK]
            self.wfile.write(block)
            if asked and len(block) == BLOCK:
                title = titles.pop(0) if titles else b''
                size = (len(title) + 15) // 16
                self.wfile.write(bytes([size]) + title.ljust(size * 16, b'\0'))

    def blocks(self, pause, count=2, first=100000, dies=0):
        self.wfile.write(b'HTTP/1.0 200 OK\r\nContent-Type: audio/mpeg\r\n\r\n')
        at = int(first)
        self.wfile.write(SONG[:at])
        for _ in range(int(count)):
            time.sleep(pause)
            self.wfile.write(SONG[at:at + 16000])
            at += 16000
        hits.append(f'blocks-sent-{at}')
        time.sleep(dies)

    def send(self, data, kind):
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *words):
        pass


def dns_answer(question, over_tcp):
    at, labels = 12, []
    while question[at]:
        labels.append(question[at + 1:at + 1 + question[at]].decode())
        at += question[at] + 1
    kind = struct.unpack('>H', question[at + 1:at + 3])[0]
    name = '.'.join(labels).lower()
    asked = question[12:at + 5]
    if name == 'long.test' and not over_tcp:
        return question[:2] + b'\x87\x80\0\1\0\0\0\0\0\0' + asked
    hosts = NAMES.get(name)
    if name == 'flip.test':
        flips[0] += kind == 1
        hosts = [PUBLIC if flips[0] % 2 else PRIVATE]
    if hosts is None:
        return question[:2] + b'\x85\x83\0\1\0\0\0\0\0\0' + asked
    family = {1: socket.AF_INET, 28: socket.AF_INET6}.get(kind)
    found = [socket.inet_pton(family, h) for h in hosts if (':' in h) == (kind == 28)] if family else []
    rows = b''.join(b'\xc0\x0c' + struct.pack('>HHIH', kind, 1, 0, len(f)) + f for f in found)
    return question[:2] + b'\x85\x80\0\1' + struct.pack('>H', len(found)) + b'\0\0\0\0' + asked + rows


def serve_dns():
    server = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    server.bind((PRIVATE, 53))
    while True:
        question, sender = server.recvfrom(2048)
        server.sendto(dns_answer(question, False), sender)


def serve_dns_over_tcp():
    server = socket.create_server((PRIVATE, 53))
    while True:
        client, _ = server.accept()
        with client:
            question = client.recv(2048)[2:]
            hits.append('dns-over-tcp')
            answer = dns_answer(question, True)
            client.sendall(struct.pack('>H', len(answer)) + answer)


class FarHandler(Handler):
    protocol_version = 'HTTP/1.1'

    def setup(self):
        time.sleep(FAR_SECONDS)
        hits.append('far-connection')
        super().setup()

    def do_GET(self):
        path = self.path.partition('?')[0]
        hits.append('far' + path)
        if path == '/dropped.m3u8':
            self.close_connection = True
            return self.send(PAGES['/whole.m3u8'].replace(b'/clip/', b'/drop/'), 'application/octet-stream')
        if path.startswith('/drop/'):
            self.close_connection = True
            return self.send(open(path[6:], 'rb').read(), 'video/mp2t')
        if path.startswith('/clip/'):
            return self.send(open(path[6:], 'rb').read(), 'video/mp2t')
        if path == '/to-home.m3u8':
            lines = [line for i in range(4) for line in ('#EXTINF:3.0,', f'/away/index{i}.ts' if i else '/clip/index0.ts')]
            return self.send(playlist(*lines, '#EXT-X-ENDLIST'), 'application/octet-stream')
        if path.startswith('/away/'):
            return redirect_routes.redirect(self, 302, f'http://{PRIVATE}:{PORT}/clip/{path[6:]}')
        if path.startswith('/direct/'):
            return redirect_routes.send_named(self, *path[8:].split('/', 1))
        self.send_error(404)


class Server(http.server.ThreadingHTTPServer):
    address_family = socket.AF_INET6
    daemon_threads = True

    def server_bind(self):
        self.socket.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 0)
        super().server_bind()


threading.Thread(target=serve_dns, daemon=True).start()
threading.Thread(target=serve_dns_over_tcp, daemon=True).start()
if len(sys.argv) > 6:
    secure = Server(('::', PORT + 345), Handler)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(sys.argv[6], sys.argv[7])
    secure.socket = context.wrap_socket(secure.socket, server_side=True)
    threading.Thread(target=secure.serve_forever, daemon=True).start()
threading.Thread(target=Server(('::', FAR_PORT), FarHandler).serve_forever, daemon=True).start()
Server(('::', PORT), Handler).serve_forever()
