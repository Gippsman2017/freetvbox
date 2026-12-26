import json
import os
import subprocess
import sys
import time
import urllib.parse
import urllib.request

API = 'http://127.0.0.1:9981/api/'
FOLDER = '/tmp/config'
REPORT = '/tmp/unsafe-renames'


def main():
    program = subprocess.Popen(
        [sys.argv[1], '-c', FOLDER, '--noacl', '--nosatip', '-l', '/tmp/tvheadend.log'],
        env={'LD_PRELOAD': '/tmp/unsafe_rename.so', 'HOME': '/root'},
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    wait_until_answers()
    api('mpegts/network/create', **{'class': 'iptv_network', 'conf': json.dumps({'networkname': 'Test'})})
    network = api('mpegts/network/grid')['entries'][0]['uuid']
    api('idnode/save', node=json.dumps({'uuid': network, 'max_timeout': 20}))
    api('channel/create', conf=json.dumps({'name': 'Test', 'number': 1}))
    time.sleep(3)
    program.terminate()
    print(f'STOPPED exit {program.wait(60)}')
    saved = f'{FOLDER}/input/iptv/networks/{network}/config'
    print(f'SAVED {json.load(open(saved))["max_timeout"] == 20}')
    unsafe = open(REPORT).read().split('\n')[:-1] if os.path.exists(REPORT) else []
    print(f'UNSAFE SAVES {len(unsafe)}, the network {saved in unsafe}')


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
