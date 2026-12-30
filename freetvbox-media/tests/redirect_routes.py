import itertools
import time

EDGE = 'http://cdn.test:8098'
HOSTS = {'': EDGE, 'secure': 'https://public.test:8443', 'capitals': EDGE.replace('http', 'HTTP'),
         'secure-capitals': 'HTTPS://public.test:8443', 'other-name': 'https://cdn.test:8443'}
TOKEN_SECONDS = 8
FILM_TOKEN_USES = 7
PART_SECONDS = 2
PARTS = 18
WINDOW = 5
LONG_NAME = 'x' * 5000
MANIFEST = b'<?xml version="1.0"?><MPD xmlns="urn:mpeg:dash:schema:mpd:2011"></MPD>'
MOVED = {'0': 301, '1': 302, '2': 307, '3': 308}
KINDS = {'plain': 'application/octet-stream', 'typed': 'application/vnd.apple.mpegurl'}

tokens = {}
live_since = {}
visits = {}
numbers = itertools.count(1)


def extinf(names):
    return [line for name in names for line in (f'#EXTINF:{PART_SECONDS}.0,', name)]


def playlist(*lines, first=0):
    head = ('#EXTM3U', f'#EXT-X-TARGETDURATION:{PART_SECONDS}', f'#EXT-X-MEDIA-SEQUENCE:{first}')
    return ('\n'.join(head + lines) + '\n').encode()


def whole(*before):
    return playlist(*before, *extinf([f'steady{i}.ts' for i in range(PARTS)]), '#EXT-X-ENDLIST')


def sliding(name):
    since = live_since.setdefault(name, time.monotonic())
    first = min(int((time.monotonic() - since) / PART_SECONDS), PARTS - WINDOW)
    ends = ['#EXT-X-ENDLIST'] if first == PARTS - WINDOW else []
    return playlist(*extinf([f'steady{i}.ts' for i in range(first, first + WINDOW)]), *ends, first=first)


def qualities(count, tail='', first=1):
    lines = [f'#EXT-X-STREAM-INF:BANDWIDTH={i}00000,RESOLUTION={i * 64}x{i * 36}{tail}\nquality/{i}/list.m3u8'
             for i in range(first, count + 1)]
    return ('#EXTM3U\n' + '\n'.join(lines) + '\n').encode()


def languages(count):
    return b'\n'.join(
        f'#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="sound",NAME="Sound {i}",DEFAULT={"YES" if i == count else "NO"},'
        f'URI="sound/{i}/list.m3u8"'.encode() for i in range(1, count + 1))


def with_languages(count, sounds):
    head, _, rest = qualities(count, ',AUDIO="sound"').partition(b'\n')
    return b'\n'.join((head, languages(sounds), rest))


def turned_round(master, turned):
    head, *lines = master.decode().strip().split('\n')
    sounds = [line for line in lines if line.startswith('#EXT-X-MEDIA')]
    pairs = [line for line in lines if line not in sounds]
    pairs = [pairs[i:i + 2] for i in range(0, len(pairs), 2)]
    step = -1 if turned else 1
    return '\n'.join([head, *sounds[::step], *(line for pair in pairs[::step] for line in pair), '']).encode()


LOCKED = {
    'drm': '#EXT-X-KEY:METHOD=SAMPLE-AES-CTR,URI="skd://a",KEYFORMAT="urn:uuid:edef8ba9-79d6-4ace-a3c8-27dcd51d21ed"',
    'fairplay': '#EXT-X-KEY:METHOD=SAMPLE-AES,URI="skd://a",KEYFORMAT="com.apple.streamingkeydelivery"',
}


def edge_page(kind, name):
    if name.startswith('quality/7') and kind == 'top-missing':
        return None
    if name.endswith('list.m3u8') and kind.startswith('live'):
        return sliding(kind)
    if name.endswith('list.m3u8'):
        return whole()
    if name != 'index.m3u8' and name != 'index':
        return None
    if kind in LOCKED:
        return whole(LOCKED[kind])
    if kind.startswith('live-master'):
        return qualities(2)
    if kind == 'live-turned-qualities':
        return turned_round(qualities(2), visits[kind] % 2)
    if kind == 'live-turned-sounds':
        return turned_round(with_languages(2, 2), visits[kind] % 2)
    if kind == 'capital-parts':
        root = f'{HOSTS["capitals"]}/direct/whole'
        return playlist(*extinf([f'{root}/steady{i}.ts' for i in range(PARTS)]), '#EXT-X-ENDLIST')
    if kind.startswith('live'):
        return sliding(kind)
    if kind.startswith('many-'):
        return qualities(int(kind[5:]))
    if kind == 'top-missing':
        return qualities(7)
    if kind == 'too-large':
        return qualities(40, first=20)
    if kind == 'new-codec':
        return qualities(8).replace(b'RESOLUTION=512x288', b'RESOLUTION=512x288,CODECS="av01.0.08M.08"')
    if kind.startswith('sounds-'):
        return with_languages(3, int(kind[7:]))
    if kind == 'master':
        return qualities(2)
    if kind == 'long-part':
        return playlist(*extinf([f'{LONG_NAME}.ts']), '#EXT-X-ENDLIST')
    return whole()


def token_for(kind):
    token = f't{next(numbers)}'
    tokens[token] = [kind, time.monotonic(), 0]
    return token


def token_good(token, kind):
    given = tokens.get(token)
    if not given or given[0] != kind:
        return False
    given[2] += 1
    if kind.startswith('live'):
        return time.monotonic() - given[1] < TOKEN_SECONDS
    return kind != 'film' or given[2] <= FILM_TOKEN_USES


def redirect(handler, code, target):
    handler.send_response(code)
    handler.send_header('Location', target)
    handler.send_header('Content-Length', '0')
    handler.end_headers()


def watch(handler, asked, home):
    kind = asked.removesuffix('.m3u8')
    if '/' in kind or kind.endswith('.ts'):
        return handler.send_error(404)
    visits[kind] = visits.get(kind, 0) + 1
    if kind == 'long':
        return redirect(handler, 302, f'{EDGE}/edge/{LONG_NAME}/index.m3u8')
    if kind == 'live-turns-home' and visits[kind] > 1:
        return redirect(handler, 302, f'{home}/edge/home/live-turns-home/index.m3u8')
    base, _, place = kind.partition('@')
    end = 'index' if base in KINDS else 'index.m3u8'
    redirect(handler, 302, f'{HOSTS[place]}/edge/{token_for(base)}/{base}/{end}?token=1')


def hop(handler, rest):
    left, _, kind = rest.partition('/')
    if left == '0':
        return redirect(handler, 307, f'/watch/{kind}')
    redirect(handler, MOVED[str(int(left) % 4)], f'{EDGE}/hop/{int(left) - 1}/{kind}')


def edge(handler, rest):
    token, kind, name = rest.split('/', 2)
    host = handler.headers.get('Host', '')
    if not host.startswith(('cdn.test', 'public.test:8443')):
        return handler.send_error(404)
    if not token_good(token, kind):
        return handler.send_error(403)
    send_named(handler, kind, name)


def send_named(handler, kind, name):
    page = edge_page(kind, name)
    if page:
        return handler.send(page, KINDS.get(kind, 'application/vnd.apple.mpegurl'))
    if name.endswith('/key') or name == 'key':
        return handler.send(b'0' * 16, 'application/octet-stream')
    part = name.rsplit('/', 1)[-1]
    if part.startswith('steady'):
        return handler.send(open(part, 'rb').read(), 'video/mp2t')
    handler.send_error(404)


def answer(handler, path, home):
    if path.startswith('/watch/'):
        watch(handler, path[7:], home)
    elif path.startswith('/hop/'):
        hop(handler, path[5:])
    elif path.startswith('/edge/'):
        edge(handler, path[6:])
    elif path.startswith('/direct/'):
        send_named(handler, *path[8:].split('/', 1))
    elif path.startswith('/status/'):
        handler.send_error(int(path[8:11]))
    elif path == '/dash':
        handler.send(MANIFEST, 'application/dash+xml')
    elif path == '/film.mpd':
        handler.send(MANIFEST, 'application/octet-stream')
    else:
        return False
    return True
