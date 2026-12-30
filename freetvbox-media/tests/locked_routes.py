import functools
import subprocess
import time

from playlist_routes import pieces
from redirect_routes import PARTS, PART_SECONDS, WINDOW

KEYS = {'one': b'0123456789abcdef', 'two': b'fedcba9876543210', 'wrong': b'0000000000000000',
        'short': b'0123456789', 'long': b'0123456789abcdef0'}
START = 'a0b1c2d3e4f5061728394a5b6c7d8e9f'
FIRST = 7
WIDEVINE = 'urn:uuid:edef8ba9-79d6-4ace-a3c8-27dcd51d21ed'
FAULTS = {'wrong': 'key/wrong', 'short': 'key/short', 'long': 'key/long', 'missing': 'key/none',
          'refused': '/status/403', 'expired': '/status/410'}
PROTECTED = {'fairplay': 'METHOD=AES-128,URI="skd://a"', 'data-key': 'METHOD=AES-128,URI="data:text/plain,0123456789abcdef"',
             'widevine': f'METHOD=AES-128,URI="key/one",KEYFORMAT="{WIDEVINE}"',
             'playready': 'METHOD=AES-128,URI="key/one",KEYFORMAT="com.microsoft.playready"',
             'unknown': 'METHOD=AES-256,URI="key/one"'}
began = {}


@functools.lru_cache(maxsize=None)
def lock(data, key, start):
    return subprocess.run(['openssl', 'enc', '-aes-128-cbc', '-K', KEYS[key].hex(), '-iv', start], input=data,
                          stdout=subprocess.PIPE, check=True).stdout


def steady(i):
    return open(f'steady{i}.ts', 'rb').read()


def counted(i):
    return f'{FIRST + i:032x}'


def key_of(kind, i):
    return 'two' if kind in ('rotated', 'live') and i // 6 % 2 else 'one'


def start_of(kind, i):
    return counted(i) if kind in ('counted', 'rotated', 'live') else START


@functools.lru_cache(maxsize=None)
def joined():
    return [lock(steady(i), 'one', START) for i in range(PARTS)]


@functools.lru_cache(maxsize=None)
def film(map_locked):
    head, parts = pieces('pieces.mp4')
    return [lock(head, 'one', START) if map_locked else head, *(lock(part, 'one', START) for part in parts)]


def key_line(address, start=START):
    return f'#EXT-X-KEY:METHOD=AES-128,URI="{address}"' + (f',IV=0x{start}' if start else '')


def ranged(name, parts, first, seconds):
    lines = []
    for part in parts:
        lines += [f'#EXTINF:{seconds},', f'#EXT-X-BYTERANGE:{len(part)}@{first}', name]
        first += len(part)
    return lines


def listed(kind, home):
    parts = [line for i in range(PARTS) for line in (f'#EXTINF:{PART_SECONDS}.0,', f'part/{i}.ts')]
    if kind in FAULTS:
        return [key_line(FAULTS[kind]), *parts]
    if kind in PROTECTED:
        return ['#EXT-X-KEY:' + PROTECTED[kind], *parts]
    if kind == 'home':
        return [key_line(f'{home}/locked/given/key/one'), *parts]
    if kind == 'turns-home':
        return [key_line(f'/to?{home}/locked/given/key/one'), *parts]
    if kind == 'moved':
        return [key_line('/to?/locked/given/key/one'), *parts]
    if kind == 'page-type':
        return [key_line('page/one'), *parts]
    if kind == 'counted':
        return [key_line('key/one', None), *parts]
    if kind == 'half':
        return [key_line('key/one'), *parts[:PARTS], '#EXT-X-KEY:METHOD=NONE', *parts[PARTS:]]
    if kind == 'ranges':
        return [key_line('key/one'), *ranged('joined.ts', joined(), 0, PART_SECONDS)]
    if kind in ('film', 'open-start'):
        whole = film(kind == 'film')
        begin = f'#EXT-X-MAP:URI="film.mp4",BYTERANGE="{len(whole[0])}@0"'
        head = [key_line('key/one'), begin] if kind == 'film' else [begin, key_line('key/one')]
        return head + ranged('film.mp4', whole[1:], len(whole[0]), PARTS * PART_SECONDS / (len(whole) - 1))
    if kind in ('rotated', 'live'):
        lines = []
        for i in range(PARTS):
            token = f'?t={time.monotonic()}' if kind == 'live' else ''
            lines += [key_line(f'key/{key_of(kind, i)}{token}', None), *parts[2 * i:2 * i + 2]]
        return lines
    return [key_line('key/one'), *parts]


def page(kind, home):
    lines, first, ends = listed(kind, home), 0, ['#EXT-X-ENDLIST']
    if kind == 'live':
        since = began.setdefault(kind, time.monotonic())
        first = min(int((time.monotonic() - since) / PART_SECONDS), PARTS - WINDOW)
        lines = lines[3 * first:3 * (first + WINDOW)]
        ends = ends if first == PARTS - WINDOW else []
    head = ['#EXTM3U', f'#EXT-X-TARGETDURATION:{PART_SECONDS}', f'#EXT-X-MEDIA-SEQUENCE:{FIRST + first}']
    return ('\n'.join(head + lines + ends) + '\n').encode()


def file_of(kind, name):
    if name == 'joined.ts':
        return b''.join(joined())
    if name == 'film.mp4':
        return b''.join(film(kind == 'film'))
    return None


def answer(handler, path, home, send_range):
    if not path.startswith('/locked/'):
        return False
    kind, _, name = path[8:].partition('/')
    whole = file_of(kind, name)
    if name == 'index.m3u8' and kind == 'session':
        handler.send(f'#EXTM3U\n{key_line("key/one").replace("KEY", "SESSION-KEY", 1)}\n#EXT-X-STREAM-INF:BANDWIDTH=1,'
                     'RESOLUTION=640x360\nlist.m3u8\n'.encode(), 'application/vnd.apple.mpegurl')
    elif name in ('index.m3u8', 'list.m3u8'):
        handler.send(page(kind, home), 'application/vnd.apple.mpegurl')
    elif name.startswith(('key/', 'page/')) and name.split('/')[1] in KEYS:
        kind_of_key = 'text/html' if name.startswith('page/') else 'application/octet-stream'
        handler.send(KEYS[name.split('/')[1]], kind_of_key)
    elif whole:
        send_range(handler, whole)
    elif name.startswith('part/'):
        i = int(name[5:-3])
        is_open = kind == 'half' and i >= PARTS // 2
        handler.send(steady(i) if is_open else lock(steady(i), key_of(kind, i), start_of(kind, i)), 'video/mp2t')
    else:
        handler.send_error(404)
    return True
