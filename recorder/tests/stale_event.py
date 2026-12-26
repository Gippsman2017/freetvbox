import json
import socket
import subprocess
import sys
import time
import urllib.parse
import urllib.request

API = 'http://127.0.0.1:9981/api/'
FOLDER = '/tmp/config'
FREED = 0x5a5a5a5a
CHANNEL = '<channel id="test.id"><display-name>Test</display-name></channel>'


def main():
    program = subprocess.Popen(
        [sys.argv[1], '-c', FOLDER, '--noacl', '--nosatip', '-l', '/tmp/tvheadend.log'],
        env={'LD_PRELOAD': '/tmp/junk_free.so', 'HOME': '/root'},
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    wait_until(lambda: api('serverinfo'))
    print(api('serverinfo')['sw_version'])
    for module in api('epggrab/module/list')['entries']:
        if 'XMLTV' in module['title'] and 'xternal' in module['title']:
            api('idnode/save', node=json.dumps({'uuid': module['uuid'], 'enabled': True}))
    api('channel/create', conf=json.dumps({'name': 'Test', 'number': 1}))
    now = int(time.time()) // 60 * 60
    feed()
    feed((now - 3600, now + 3600, 'X'), (now + 3600, now + 7200, 'Y'))
    wait_until(lambda: 'X' in events())
    held = events()['X']
    api('dvr/entry/create_by_event', event_id=held, config_uuid='')
    time.sleep(4)
    feed((now - 1800, now + 1800, 'Z'))
    wait_until(lambda: 'Z' in events())
    print('next event of the held one', load(held).get('nextEventId'))
    feed((now - 1500, now + 5400, 'Q'))
    wait_until(lambda: 'Q' in events() and 'Z' not in events())
    try:
        loaded = load(held)
    except OSError:
        print(f'CRASHED exit {program.wait(20)}')
        sys.exit(1)
    if loaded.get('nextEventId') == FREED:
        print('READ FREED MEMORY')
        sys.exit(1)
    print(f'ALIVE {program.poll() is None}, next event {loaded.get("nextEventId")}')
    program.terminate()
    print(f'STOPPED exit {program.wait(30)}')


def load(event):
    return api('epg/events/load', eventId=event)['entries'][0]


def events():
    return {event['title']: event['eventId'] for event in api('epg/events/grid', limit=100)['entries']}


def feed(*programmes):
    stamp = lambda at: time.strftime('%Y%m%d%H%M%S +0000', time.gmtime(at))
    listed = ''.join(f'<programme start="{stamp(start)}" stop="{stamp(stop)}" channel="test.id">'
                     f'<title>{title}</title></programme>' for start, stop, title in programmes)
    with socket.socket(socket.AF_UNIX) as pipe:
        wait_until(lambda: pipe.connect(f'{FOLDER}/epggrab/xmltv.sock') is None)
        pipe.sendall(f'<?xml version="1.0"?><tv>{CHANNEL}{listed}</tv>'.encode())
    time.sleep(2)


def api(path, **fields):
    data = urllib.parse.urlencode(fields).encode() if fields else None
    with urllib.request.urlopen(API + path, data, timeout=10) as answer:
        return json.loads(answer.read() or b'{}')


def wait_until(ready):
    for _ in range(60):
        try:
            if ready():
                return
        except (OSError, KeyError):
            pass
        time.sleep(0.5)
    raise SystemExit('NOT READY')


main()
