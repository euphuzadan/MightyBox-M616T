import json
import struct
import subprocess
import sys
import time
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Thread

API = 'http://127.0.0.1:9981/api/'
PORT = 9700
PACKET = 188
PMT_PID, VIDEO_PID = 256, 257
NETWORK = 0x1010
RIGHT, WRONG, SHARED = 1, 2, 3
SERVICES = {RIGHT: 0x301, WRONG: 0x302, SHARED: 0x303}
GUIDES = {
    RIGHT: ((0x301, NETWORK, RIGHT, 'Right'),),
    WRONG: ((0x302, NETWORK + 1, 99, 'Other ids'), (0x301, NETWORK + 1, 99, 'Stray')),
    SHARED: ((0x303, NETWORK, SHARED, 'Own'), (0x303, NETWORK + 1, 98, 'Foreign')),
}


def main():
    Thread(target=ThreadingHTTPServer(('127.0.0.1', PORT), Stream).serve_forever, daemon=True).start()
    program = subprocess.Popen(
        [sys.argv[1], '-c', '/tmp/config', '--noacl', '--nosatip', '-l', '/tmp/tvheadend.log'],
        env={'HOME': '/root'}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        wait_until(lambda: api('serverinfo'), 60)
        muxes = make_channels(skips_check=sys.argv[2:] == ['skip-check'])
        grab(len(GUIDES))
        print(f'FIRST {titles()}')
        if sys.argv[2:]:
            return
        for mux in (WRONG, SHARED):
            api('idnode/save', node=json.dumps({'uuid': muxes[mux], 'eit_tsid_nocheck': 1}))
        grab(len(GUIDES) - 1)
        print(f'CHANGED LATER {titles()}')
    finally:
        program.terminate()
        print(f'STOPPED exit {program.wait(60)}')


def make_channels(skips_check):
    network = api('mpegts/network/create', **{'class': 'iptv_network', 'conf': json.dumps(
        {'networkname': 'Test', 'max_streams': 4, 'max_timeout': 20})})['uuid']
    for mux in GUIDES:
        api('mpegts/network/mux_create', uuid=network, conf=json.dumps(
            {'enabled': 1, 'iptv_url': f'http://127.0.0.1:{PORT}/{mux}', 'iptv_muxname': str(mux),
             'eit_tsid_nocheck': int(skips_check)}))
    wait_until(lambda: len(api('mpegts/service/grid')['entries']) == len(GUIDES), 90)
    wait_until(lambda: all(mux['scan_state'] == 0 for mux in api('mpegts/mux/grid')['entries']), 90)
    for service in api('mpegts/service/grid')['entries']:
        api('channel/create', conf=json.dumps({'name': hex(service['sid']), 'services': [service['uuid']]}))
    return {int(mux['name']): mux['uuid'] for mux in api('mpegts/mux/grid')['entries']}


def grab(count):
    before = grabs_done()
    api('epggrab/ota/trigger', trigger=1)
    wait_until(lambda: grabs_done() >= before + count, 240)
    time.sleep(10)


def grabs_done():
    return sum('grab done' in line and '(complete)' in line for line in open('/tmp/tvheadend.log'))


def titles():
    found = {}
    for event in api('epg/events/grid', limit=100)['entries']:
        found.setdefault(event['channelName'], set()).add(event['title'])
    return ', '.join(f'{name}: {"+".join(sorted(found[name]))}' for name in sorted(found))


class Stream(BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header('Content-Type', 'video/mp2t')
        self.end_headers()
        counters = {}
        try:
            while True:
                for pid, data in tables(int(self.path[1:])):
                    self.wfile.write(packets(counters, pid, data))
                self.wfile.write(packets(counters, VIDEO_PID, b'\0' * 1000) * 5)
                time.sleep(.1)
        except OSError:
            pass

    def log_message(self, *_):
        pass


def tables(mux):
    service = SERVICES[mux]
    names = b'\x48\x0c\x01\x04Test\x05Tests'
    yield 0, section(0x00, mux, struct.pack('>HH', service, 0xe000 | PMT_PID))
    yield PMT_PID, section(0x02, service, struct.pack('>HHBHH', 0xe000 | VIDEO_PID, 0xf000, 0x02,
                                                       0xe000 | VIDEO_PID, 0xf000))
    yield 0x11, section(0x42, mux, struct.pack('>HBHBH', NETWORK, 0xff, service, 0xff,
                                                0x8000 | len(names)) + names)
    for about, network, stream, title in GUIDES[mux]:
        yield 0x12, section(0x50, about, struct.pack('>HHBB', stream, network, 0, 0x50) +
                            programme(title, 1 if title != 'Foreign' else 3))


def programme(title, hours):
    start = int(time.time()) // 3600 * 3600 + hours * 3600
    day, clock = start // 86400 + 40587, time.gmtime(start)
    bcd = lambda number: number // 10 << 4 | number % 10
    short = b'eng' + bytes([len(title)]) + title.encode() + b'\0'
    words = b'\x4d' + bytes([len(short)]) + short
    return struct.pack('>HH3B3BH', hours, day, bcd(clock.tm_hour), 0, 0, 1, 0, 0, len(words)) + words


def section(table, extension, body):
    head = struct.pack('>BHHBBB', table, 0xb000 | len(body) + 9, extension, 0xc1, 0, 0)
    return head + body + struct.pack('>I', crc32(head + body))


def crc32(data):
    value = 0xffffffff
    for byte in data:
        value ^= byte << 24
        for _ in range(8):
            value = (value << 1 ^ 0x04c11db7 if value & 0x80000000 else value << 1) & 0xffffffff
    return value


def packets(counters, pid, data):
    parts, data = [], b'\0' + data
    for at in range(0, len(data), PACKET - 4):
        count = counters[pid] = (counters.get(pid, -1) + 1) & 15
        head = struct.pack('>BHB', 0x47, 0x4000 * (at == 0) | pid, 0x10 | count)
        parts.append((head + data[at:at + PACKET - 4]).ljust(PACKET, b'\xff'))
    return b''.join(parts)


def api(path, **fields):
    data = urllib.parse.urlencode(fields).encode() if fields else None
    with urllib.request.urlopen(API + path, data, timeout=10) as answer:
        return json.loads(answer.read() or b'{}')


def wait_until(ready, seconds):
    end = time.time() + seconds
    while time.time() < end:
        try:
            if ready():
                return
        except (OSError, KeyError):
            pass
        time.sleep(.5)
    raise SystemExit('it did not come in time')


main()
