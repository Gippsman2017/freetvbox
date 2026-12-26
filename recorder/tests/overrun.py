import json
import socket
import subprocess
import sys
import time
import urllib.parse
import urllib.request

API = 'http://127.0.0.1:9981/api/'
FOLDER = '/tmp/config'
CHANNEL = '<channel id="test.id"><display-name>Test</display-name></channel>'


def main():
    program = subprocess.Popen(
        [sys.argv[1], '-c', FOLDER, '--noacl', '--nosatip', '-l', '/tmp/tvheadend.log'],
        env={'HOME': '/root'}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    wait_until(lambda: api('serverinfo'))
    for module in api('epggrab/module/list')['entries']:
        if 'XMLTV' in module['title'] and 'xternal' in module['title']:
            api('idnode/save', node=json.dumps({'uuid': module['uuid'], 'enabled': True}))
    api('channel/create', conf=json.dumps({'name': 'Test', 'number': 1}))
    now = int(time.time()) // 60 * 60
    news = (now + 5400, now + 9000, 'News')
    cricket = (now - 600, now + 7200, 'Cricket')
    feed()
    feed(news)
    wait_until(lambda: 'News' in events())
    held = events()['News']['eventId']
    for turn in range(3):
        feed(cricket)
        feed(news)
    found = events()
    kept = 'Cricket' in found and found['Cricket']['stop'] == news[0] and 'News' in found
    print(f'OVERRUN {"KEPT" if kept else "LOST"} {sorted(found)}, same news {kept and found["News"]["eventId"] == held}')
    feed((now + 20000, now + 23600, 'Old'))
    feed((now + 21800, now + 25400, 'New'))
    print(f'REPLACED {"Old" not in events() and "New" in events()}')
    series_after_a_change()
    program.terminate()
    print(f'STOPPED exit {program.wait(60)}')


def series_after_a_change():
    change = int(time.time()) + 12
    feed((change - 1200, change, 'Show'))
    feed((change, change + 1800, 'Show'), (change + 1800, change + 3600, 'Show'))
    time.sleep(max(0, change + 3 - time.time()))
    api('dvr/autorec/create', conf=json.dumps({'enabled': 1, 'title': 'Show', 'stop_extra': 10, 'start_extra': 0}))
    time.sleep(3)
    starts = sorted(entry['start'] - change for entry in api('dvr/entry/grid', limit=100)['entries'])
    print(f'SERIES {"RIGHT" if starts == [0, 1800] else "WRONG"} {starts}')


def events():
    return {event['title']: event for event in api('epg/events/grid', limit=100)['entries']}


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
    for _ in range(120):
        try:
            if ready():
                return
        except (OSError, KeyError):
            pass
        time.sleep(.5)
    raise SystemExit('it did not come in time')


main()
