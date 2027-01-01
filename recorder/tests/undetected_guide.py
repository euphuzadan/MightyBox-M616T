import glob
import json
import os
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
PMT_PID, MEDIA_PID = 256, 257
NETWORK = 0x1010
GOOD, SILENT, DROPPED, RADIO, BARE, WEAK, COPY = 1, 2, 3, 4, 5, 6, 7
NAMES = {GOOD: 'good', SILENT: 'silent', DROPPED: 'dropped', RADIO: 'radio', BARE: 'bare', WEAK: 'weak'}
HEALED = {'good', 'silent', 'dropped', 'radio'}
MUXES = (*NAMES, COPY)
LOG = '/tmp/tvheadend.log'
STOCK, TESTED = sys.argv[1:3]
SHORT_LIMIT, OUR_LIMIT = 30, 600


class Air:
    faulty = {}
    busy = False
    round = 0
    open = set()


def main():
    Thread(target=ThreadingHTTPServer(('127.0.0.1', PORT), Stream).serve_forever, daemon=True).start()
    program = start(STOCK)
    try:
        make_network()
        set_limit(SHORT_LIMIT)
        Air.faulty = {SILENT: 'silent', DROPPED: 'dropped', RADIO: 'silent', BARE: 'bare', WEAK: 'refused'}
        make_channels()
        wait_until(lambda: marked() >= set(NAMES.values()), 400)
        set_limit(OUR_LIMIT)
        print(f'MARKED {sorted(marked())}', flush=True)
        time.sleep(15)
        stop(program)
        Air.faulty = {BARE: 'bare', WEAK: 'refused'}
        copy_reads = asked(COPY)
        program = start(TESTED)
        check('AFTER A NEW VERSION')
        if fresh() < HEALED:
            return
        print(f'COPY READ {asked(COPY) > copy_reads}', flush=True)
        print(f'BARE {seconds_read(BARE)}', flush=True)
        print(f'WEAK {seconds_read(WEAK)}', flush=True)
        rescan()
        check('AFTER A SCAN', trigger=True)
        Air.busy = True
        update()
        time.sleep(20)
        Air.busy = False
        check('AFTER BUSY TUNERS')
        Air.faulty[SILENT] = 'bare'
        update()
        wait_until(lambda: SILENT in Air.open, 60)
        time.sleep(3)
        Air.faulty[SILENT] = 'cut'
        wait_until(lambda: SILENT not in Air.open, 60)
        del Air.faulty[SILENT]
        check('AFTER A CUT')
        stop(program)
        program = start(TESTED)
        check('AFTER A RESTART')
    finally:
        print(f'STOPPED exit {stop(program)}', flush=True)


def start(binary):
    Air.round += 1
    program = subprocess.Popen(
        [binary, '-c', '/tmp/config', '--noacl', '--nosatip', '--debug', 'epggrab', '-l', LOG],
        env={'HOME': '/root'}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    wait_until(lambda: api('serverinfo'), 90)
    return program


def stop(program):
    program.terminate()
    return program.wait(60)


def set_limit(seconds):
    api('epggrab/config/save', node=json.dumps({'ota_timeout': seconds}))


def make_network():
    network = api('mpegts/network/create', **{'class': 'iptv_network', 'conf': json.dumps(
        {'networkname': 'Test', 'max_streams': 4, 'max_timeout': 20})})['uuid']
    for mux in MUXES:
        api('mpegts/network/mux_create', uuid=network, conf=json.dumps(
            {'enabled': 1, 'iptv_url': f'http://127.0.0.1:{PORT}/{mux}', 'iptv_muxname': str(mux)}))
    wait_until(lambda: len(services()) == len(MUXES), 180)
    wait_for_scan()


def make_channels():
    names = {mux['uuid']: int(mux['name']) for mux in muxes()}
    for service in services():
        mux = names[service['multiplex_uuid']]
        if mux in NAMES:
            api('channel/create', conf=json.dumps({'name': NAMES[mux], 'services': [service['uuid']]}))
    update()


def rescan():
    for mux in muxes():
        if mux['name'] != str(WEAK):
            api('idnode/save', node=json.dumps({'uuid': mux['uuid'], 'scan_state': 1}))
    time.sleep(3)
    wait_for_scan()


def wait_for_scan():
    wait_until(lambda: all(mux['scan_state'] == 0 for mux in muxes()), 180)


def update():
    Air.round += 1
    api('epggrab/ota/trigger', trigger=1)


def check(name, trigger=False):
    if trigger:
        update()
    end = time.time() + 240
    while fresh() < HEALED and time.time() < end:
        time.sleep(1)
    print(f'{name} {sorted(fresh())}', flush=True)


def fresh():
    return {event['channelName'] for event in api('epg/events/grid', limit=100)['entries']
            if event['title'].endswith(f' {Air.round}')}


def marked():
    names = {mux['uuid']: NAMES.get(int(mux['name'])) for mux in muxes()}
    saved = {os.path.basename(path): json.load(open(path))
             for path in glob.glob('/tmp/config/epggrab/otamux/*')}
    return {names[uuid] for uuid, state in saved.items() if state['complete'] and names.get(uuid)}


def asked(mux):
    return sum(f'"epggrab" subscribing to mux "{mux}"' in line for line in open(LOG))


def seconds_read(mux):
    seen = lambda: [line for line in open(LOG) if f'grab done for {mux} in ' in line]
    before = [line for line in seen() if '(no data)' not in line]
    try:
        wait_until(lambda: len(seen()) > len(before), 200)
    except SystemExit:
        return 'not read'
    began = [line for line in open(LOG) if f'"epggrab" subscribing to mux "{mux}"' in line][-1]
    return f'read for {clock(seen()[-1]) - clock(began)} seconds, {seen()[-1].split("(")[-1].strip(")\n ")}'


def clock(line):
    return int(time.mktime(time.strptime(line[:19], '%Y-%m-%d %H:%M:%S')))


def muxes():
    return api('mpegts/mux/grid')['entries']


def services():
    return api('mpegts/service/grid')['entries']


class Stream(BaseHTTPRequestHandler):
    def do_GET(self):
        mux = int(self.path[1:])
        if Air.busy or Air.faulty.get(mux) == 'refused':
            return self.send_error(503)
        self.send_response(200)
        self.send_header('Content-Type', 'video/mp2t')
        self.end_headers()
        Air.open.add(mux)
        try:
            self.send_stream(mux, {}, time.time() + 10)
        except OSError:
            pass
        Air.open.discard(mux)

    def send_stream(self, mux, counters, drop_time):
        while True:
            fault = Air.faulty.get(mux)
            if fault == 'cut' or (fault == 'dropped' and time.time() > drop_time):
                return
            if fault != 'silent':
                for pid, data in tables(mux, has_guide=not fault):
                    self.wfile.write(packets(counters, pid, data))
                self.wfile.write(packets(counters, MEDIA_PID, b'\0' * 1000) * 5)
            time.sleep(.1)

    def log_message(self, *_):
        pass


def tables(mux, has_guide):
    stream = SILENT if mux == COPY else mux
    service = 0x300 + stream
    names = (b'\x48\x0c\x02' if mux == RADIO else b'\x48\x0c\x01') + b'\x04Test\x05Tests'
    kind = 0x04 if mux == RADIO else 0x02
    yield 0, section(0x00, stream, struct.pack('>HH', service, 0xe000 | PMT_PID))
    yield PMT_PID, section(0x02, service, struct.pack('>HHBHH', 0xe000 | MEDIA_PID, 0xf000, kind,
                                                       0xe000 | MEDIA_PID, 0xf000))
    yield 0x11, section(0x42, stream, struct.pack('>HBHBH', NETWORK, 0xff, service, 0xff,
                                                   0x8000 | len(names)) + names)
    if has_guide:
        yield 0x12, section(0x50, service, struct.pack('>HHBB', stream, NETWORK, 0, 0x50) +
                            programme(f'Show {Air.round}'))


def programme(title, hours=1):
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
    with urllib.request.urlopen(API + path, data, timeout=30) as answer:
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
