import json
import subprocess
import sys
import time
import urllib.parse
import urllib.request

API = 'http://127.0.0.1:9981/api/'
FOLDER = '/tmp/config'
SETTINGS = f'{FOLDER}/epggrab/config'


def main():
    program = start()
    wait_until_answers()
    api('epggrab/config/save', node=json.dumps({'ota_timeout': 700}))
    stop(program)
    saved = json.load(open(SETTINGS))
    print(f'SAVED AT THE STOP limit {saved["ota_timeout"]}, guide reader {is_on(saved)}')
    print(f'NEXT START guide reader {reader_after_start()}')
    keep(saved, modules={})
    print(f'EMPTY LIST guide reader {reader_after_start()}')
    keep(saved, modules={'eit': {'class': 'epggrab_mod_ota', 'enabled': False}})
    print(f'TURNED OFF guide reader {reader_after_start()}')


def start():
    return subprocess.Popen(
        [sys.argv[1], '-c', FOLDER, '--noacl', '--nosatip', '-l', '/tmp/tvheadend.log'],
        env={'HOME': '/root'}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def stop(program):
    program.terminate()
    print(f'STOPPED exit {program.wait(60)}')


def reader_after_start():
    program = start()
    wait_until_answers()
    modules = api('epggrab/module/list')['entries']
    stop(program)
    return next(module['status'] == 'epggrabmodEnabled'
                for module in modules if module['title'].endswith('EIT: EPG Grabber'))


def is_on(saved):
    return saved['modules'].get('eit', {}).get('enabled', False)


def keep(saved, modules):
    with open(SETTINGS, 'w') as file:
        json.dump({**saved, 'modules': modules}, file)


def api(path, **fields):
    data = urllib.parse.urlencode(fields).encode() if fields else None
    with urllib.request.urlopen(API + path, data, timeout=10) as answer:
        return json.loads(answer.read() or b'{}')


def wait_until_answers():
    for _ in range(120):
        try:
            return api('serverinfo')
        except OSError:
            time.sleep(.5)
    raise SystemExit('the recorder gave no answer')


main()
