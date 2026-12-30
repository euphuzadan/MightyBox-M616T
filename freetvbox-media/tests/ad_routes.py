import itertools
import time

CDN = 'http://cdn.test:8098'
ADS = 'http://public.test:8098'
WINDOW = 5
PART_SECONDS = 2
AD_SECONDS = 3
SHORT_SESSION_SECONDS = 8
SHOW_PARTS = 18
BREAK_AT = 8
KINDS = {'live': {}, 'short': {}, 'later': {'ads': 'late-'}, 'earlier': {'show': 'late-'},
         'untagged': {'ads': 'late-', 'tagged': False}, 'split': {'split': True},
         'split-later': {'split': True, 'ads': 'late-'}, 'split-earlier': {'split': True, 'show': 'late-'}}
SPLIT = (b'#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="a",DEFAULT=YES,URI="variant/sound-.m3u8"\n'
         b'#EXT-X-STREAM-INF:BANDWIDTH=900000,RESOLUTION=640x360,AUDIO="a"\nvariant/picture-.m3u8\n')
JOINED = b'#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=900000,RESOLUTION=640x360\nvariant/both.m3u8\n'

sessions = {}
began = {}
numbers = itertools.count(1)


def parts_of(track, ads='', show='', tagged=True, split=False):
    mark = '#EXT-X-DISCONTINUITY' if tagged else ''
    parts = [['', f'{CDN}/clip/{track}{show}steady{i}.ts', PART_SECONDS] for i in range(SHOW_PARTS)]
    adverts = [[mark if i == 0 else '', f'{ADS}/clip/{track}{ads}index{i}.ts', AD_SECONDS] for i in range(2)]
    parts[BREAK_AT][0] = mark
    return parts[:BREAK_AT] + adverts + parts[BREAK_AT:]


def redirect(handler, target):
    handler.send_response(302)
    handler.send_header('Location', target)
    handler.send_header('Content-Length', '0')
    handler.end_headers()


def window(kind, track):
    parts = parts_of(track, **KINDS[kind])
    first = min(int((time.monotonic() - began[kind]) / PART_SECONDS), len(parts) - WINDOW)
    breaks = sum(1 for mark, _, _ in parts[:first] if mark)
    lines = ['#EXTM3U', '#EXT-X-VERSION:3', '#EXT-X-TARGETDURATION:3', f'#EXT-X-MEDIA-SEQUENCE:{first}',
             f'#EXT-X-DISCONTINUITY-SEQUENCE:{breaks}']
    for mark, address, seconds in parts[first:first + WINDOW]:
        lines += [line for line in (mark, f'#EXTINF:{seconds}.0,', address) if line]
    if first == len(parts) - WINDOW:
        lines.append('#EXT-X-ENDLIST')
    return ('\n'.join(lines) + '\n').encode()


def answer(handler, path):
    if not path.startswith('/ads/'):
        return False
    step, kind, *rest = path[5:].split('/')
    if step == 'watch':
        redirect(handler, f'/ads/start/{kind.removesuffix(".m3u8")}/master.m3u8')
    elif step == 'start':
        began.setdefault(kind, time.monotonic())
        session = f's{next(numbers)}'
        sessions[session] = time.monotonic()
        redirect(handler, f'{CDN}/ads/session/{kind}/{session}/master.m3u8')
    elif kind == 'short' and time.monotonic() - sessions.get(rest[0], -1e9) > SHORT_SESSION_SECONDS:
        handler.send_error(404)
    elif rest[1] == 'master.m3u8':
        handler.send(SPLIT if KINDS[kind].get('split') else JOINED, 'application/x-mpegURL')
    else:
        track = rest[-1].removesuffix('.m3u8')
        handler.send(window(kind, '' if track == 'both' else track), 'application/x-mpegURL')
    return True
