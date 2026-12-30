import struct

from redirect_routes import PARTS, PART_SECONDS, playlist

KEY = b'0123456789abcdef'
SAMPLE_KEY = '#EXT-X-KEY:METHOD=SAMPLE-AES,URI="{}",IV=0x00000000000000000000000000000001'
STEADY = [line for i in range(PARTS) for line in (f'#EXTINF:{PART_SECONDS}.0,', f'/direct/whole/steady{i}.ts')]


def joined():
    return [open(f'steady{i}.ts', 'rb').read() for i in range(PARTS)]


def pieces(name):
    data = open(name, 'rb').read()
    starts, at = [], 0
    while at < len(data):
        size, kind = struct.unpack('>I4s', data[at:at + 8])
        if kind in (b'moof', b'mfra'):
            starts.append(at)
        at += size
    ends = starts[1:] + [len(data)]
    parts = [data[start:end] for start, end in zip(starts, ends)]
    return data[:starts[0]], [part for part in parts if part[4:8] == b'moof']


def ranged(name, parts, first=0, seconds=PART_SECONDS):
    lines = []
    for part in parts:
        lines += [f'#EXTINF:{seconds},', f'#EXT-X-BYTERANGE:{len(part)}@{first}', name]
        first += len(part)
    return lines


def ranged_pieces(name, *after_start):
    head, parts = pieces(name)
    seconds = PARTS * PART_SECONDS / len(parts)
    start = f'#EXT-X-MAP:URI="{name}",BYTERANGE="{len(head)}@0"'
    return playlist(start, *after_start, *ranged(name, parts, len(head), seconds), '#EXT-X-ENDLIST')


def page(name, home):
    if name == 'parts.m3u8':
        return playlist(*ranged('joined.ts', joined()), '#EXT-X-ENDLIST')
    if name == 'moved-parts.m3u8':
        return playlist(*ranged('/to?/lists/joined.ts', joined()), '#EXT-X-ENDLIST')
    if name == 'pieces.m3u8':
        return ranged_pieces('pieces.mp4')
    if name == 'locked-pieces.m3u8':
        return ranged_pieces('locked-pieces.mp4', SAMPLE_KEY.format('key'))
    if name == 'start-home.m3u8':
        return playlist(f'#EXT-X-MAP:URI="{home}/lists/start"', *STEADY, '#EXT-X-ENDLIST')
    if name == 'key-home.m3u8':
        return playlist(SAMPLE_KEY.format(f'{home}/lists/key'), *STEADY, '#EXT-X-ENDLIST')
    if name == 'key-turns-home.m3u8':
        return playlist(SAMPLE_KEY.format(f'/to?{home}/lists/key'), *STEADY, '#EXT-X-ENDLIST')
    if name == 'sound-home.m3u8':
        return (f'#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="a",DEFAULT=YES,URI="{home}/lists/sound"\n'
                '#EXT-X-STREAM-INF:BANDWIDTH=1,AUDIO="a"\n/direct/whole/list.m3u8\n').encode()
    if name.startswith('master-of-'):
        quality = {'file': 'file:///etc/passwd', 'ftp': 'ftp://public.test/x', 'data': 'data:text/plain,x',
                   'master': '/direct/master/index.m3u8', 'itself': name}
        return f'#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\n{quality[name[10:-5]]}\n'.encode()
    if name in ('list-in-list.m3u8', 'master-in-list.m3u8'):
        inner = name.replace('-in-list.m3u8', '-inside')
        return playlist('#EXTINF:2.0,', inner, '#EXT-X-ENDLIST')
    if name == 'list-inside':
        return playlist('#EXTINF:2.0,', f'{home}/lists/part.ts', '#EXT-X-ENDLIST')
    if name == 'master-inside':
        return f'#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\n{home}/lists/quality\n'.encode()
    return None


def file_of(name):
    if name == 'joined.ts':
        return b''.join(joined())
    if name == 'key':
        return KEY
    return open(name, 'rb').read() if name in ('pieces.mp4', 'locked-pieces.mp4') else None


def send_range(handler, data):
    first, _, last = handler.headers.get('Range', 'bytes=0-')[6:].partition('-')
    begin, end = int(first), min(int(last or len(data)), len(data) - 1)
    if begin >= len(data):
        return handler.send_error(416)
    part = data[begin:end + 1]
    handler.send_response(206)
    handler.send_header('Content-Range', f'bytes {begin}-{end}/{len(data)}')
    handler.send_header('Content-Type', 'application/octet-stream')
    handler.send_header('Content-Length', str(len(part)))
    handler.end_headers()
    handler.wfile.write(part)


def answer(handler, path, home):
    if not path.startswith('/lists/'):
        return False
    name = path[7:]
    listed = page(name, home)
    data = None if listed else file_of(name)
    if listed:
        handler.send(listed, 'application/vnd.apple.mpegurl')
    elif data:
        send_range(handler, data)
    else:
        handler.send_error(404)
    return True
