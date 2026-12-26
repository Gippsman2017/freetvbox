#!/usr/bin/env python3
import json
import shlex
import subprocess
import sys
import time
import urllib.parse
from pathlib import Path

HOST = 'freetvbox'
RECORDER = 'http://127.0.0.1:9981'
STATUS = 'http://127.0.0.1:9990/status'
CHANNELS = ['7 Sydney', 'SBS ONE HD', '9HD Sydney', '10 HD']
TITLE = 'BOXTEST four-way'
MINUTES = 10
QUIET_MINUTES = 40
DELETE_GAP_SECONDS = 30
PACKET = 188
STEPS = ('record', 'copy', 'scan', 'delete')


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in STEPS:
        sys.exit(f'Use: four-way-recording.py {"|".join(STEPS)} <empty folder on the Mac>')
    folder = Path(sys.argv[2]).expanduser().resolve()
    {'record': record, 'copy': copy, 'scan': scan, 'delete': delete}[sys.argv[1]](folder)


def record(folder):
    folder.mkdir(parents=True, exist_ok=True)
    if (folder / 'test.json').exists():
        sys.exit(f'{folder} already holds a test')
    refuse_when_busy()
    uuids = [channel_uuid(name) for name in CHANNELS]
    test = {'recordings': [], 'link_resets_before': link_resets()}
    now = int(time.time())
    for name, channel in zip(CHANNELS, uuids):
        conf = {'channel': channel, 'start': now, 'stop': now + MINUTES * 60, 'start_extra': 0,
                'stop_extra': 0, 'title': {'eng': f'{TITLE} {name}'}, 'comment': 'boxtest'}
        uuid = post('/api/dvr/entry/create', conf=json.dumps(conf))['uuid']
        test['recordings'].append({'uuid': uuid, 'channel': name})
        save(folder, test)
        print('recording', name, uuid, flush=True)
    wait_until_finished({item['uuid'] for item in test['recordings']})
    entries = entries_of(test)
    for item in test['recordings']:
        entry = entries[item['uuid']]
        item.update({key: entry[key] for key in ('filename', 'filesize', 'data_errors', 'errors',
                                                 'status', 'start_real', 'stop_real')})
    test['link_resets_after'] = link_resets()
    test['kernel_log'] = box("dmesg | grep -E 'hard resetting|I/O error|XFS.*rror|SError' || true")
    save(folder, test)
    print(json.dumps(test, indent=2))


def copy(folder):
    for item in load(folder)['recordings']:
        target = folder / f'{item["uuid"]}.ts'
        with target.open('wb') as out:
            subprocess.run(['ssh', HOST, f'cat {shlex.quote(item["filename"])}'], stdout=out,
                           check=True)
        same = target.stat().st_size == item['filesize']
        print(item['channel'], target.stat().st_size, 'whole' if same else 'SIZE DIFFERS')
        if not same:
            sys.exit(1)


def scan(folder):
    test = load(folder)
    lost = 0
    for item in test['recordings']:
        breaks = continuity_breaks(folder / f'{item["uuid"]}.ts')
        extra = max(0, sum(breaks.values()) - item['data_errors'])
        lost += extra
        print(f'{item["channel"]}: breaks in file {sum(breaks.values())} {breaks}, '
              f'data_errors {item["data_errors"]}, lost on the disk path {extra}')
    print(f'link resets during the test: {test["link_resets_after"] - test["link_resets_before"]}')
    print(test['kernel_log'] or 'no disk lines in the kernel log')
    print('PASS' if not lost else 'FAIL: a file has breaks that the recorder did not count')
    sys.exit(1 if lost else 0)


def delete(folder):
    test = load(folder)
    for item in test['recordings']:
        entry = entries_of(test).get(item['uuid'])
        if not entry:
            print('already gone', item['uuid'])
            continue
        if not entry['disp_title'].startswith(TITLE) or entry['sched_status'] == 'recording':
            sys.exit(f'{item["uuid"]} is not a finished test recording; nothing more is deleted')
        post('/api/idnode/delete', uuid=item['uuid'])
        time.sleep(DELETE_GAP_SECONDS)
        if item['uuid'] in entries_of(test):
            sys.exit(f'{item["uuid"]} is still listed; stopped')
        print('deleted', item['channel'], flush=True)


def continuity_breaks(path):
    expected, breaks = {}, {}
    pmt_pids, streams = set(), set()
    with path.open('rb') as file:
        while block := file.read(PACKET * 20000):
            for at in range(0, len(block) - PACKET + 1, PACKET):
                if block[at] != 0x47:
                    sys.exit(f'{path} loses packet sync')
                pid = (block[at + 1] & 0x1f) << 8 | block[at + 2]
                if pid == 0 or pid in pmt_pids:
                    read_tables(block[at:at + PACKET], pid, pmt_pids, streams)
                    continue
                if pid == 0x1fff:
                    continue
                damaged = block[at + 1] >> 7
                count = block[at + 3] & 15
                if block[at + 3] & 0x10:
                    broken = pid in expected and expected[pid] != count
                    expected[pid] = (count + 1) & 15
                    damaged = damaged or broken
                if damaged:
                    breaks[pid] = breaks.get(pid, 0) + 1
    return {pid: count for pid, count in breaks.items() if pid in streams}


def read_tables(packet, pid, pmt_pids, streams):
    if not packet[1] & 0x40:
        return
    at = 4 + (1 + packet[4] if packet[3] & 0x20 else 0)
    if at >= PACKET:
        return
    section = packet[at + 1 + packet[at]:]
    if len(section) < 12:
        return
    end = min(len(section), 3 + ((section[1] & 15) << 8 | section[2])) - 4
    if pid == 0 and section[0] == 0:
        for i in range(8, end - 3, 4):
            if section[i] << 8 | section[i + 1]:
                pmt_pids.add((section[i + 2] & 0x1f) << 8 | section[i + 3])
    elif section[0] == 2:
        i = 12 + ((section[10] & 15) << 8 | section[11])
        while i + 5 <= end:
            streams.add((section[i + 1] & 0x1f) << 8 | section[i + 2])
            i += 5 + ((section[i + 3] & 15) << 8 | section[i + 4])


def refuse_when_busy():
    status = json.loads(box(f'curl -sf {STATUS}'))
    busy = [tuner['state'] for tuner in status['tuners'] if tuner['state'] != 'idle']
    if busy:
        sys.exit(f'Tuners are in use: {busy}')
    limit = time.time() + QUIET_MINUTES * 60
    soon = [entry['disp_title'] for entry in grid('grid_upcoming')
            if entry['enabled'] and entry['start_real'] < limit]
    if soon:
        sys.exit(f'A recording starts within {QUIET_MINUTES} minutes: {soon}')


def wait_until_finished(uuids):
    give_up = time.time() + QUIET_MINUTES * 60
    while uuids & {entry['uuid'] for entry in grid('grid_upcoming')}:
        if time.time() > give_up:
            sys.exit('The recordings did not finish')
        time.sleep(15)


def entries_of(test):
    uuids = {item['uuid'] for item in test['recordings']}
    return {entry['uuid']: entry for name in ('grid_finished', 'grid_failed', 'grid_upcoming')
            for entry in grid(name) if entry['uuid'] in uuids}


def channel_uuid(name):
    found = get('/api/channel/grid?limit=1000')['entries']
    uuid = next((entry['uuid'] for entry in found if entry['name'] == name), None)
    return uuid or sys.exit(f'No channel named {name}')


def link_resets():
    return json.loads(box(f'curl -sf {STATUS}'))['sensors']['disk']['link_resets']


def grid(name):
    return get(f'/api/dvr/entry/{name}?limit=1000')['entries']


def get(path):
    return json.loads(box(f'curl -sf {shlex.quote(RECORDER + path)}'))


def post(path, **fields):
    text = box(f'curl -sf --data-binary @- {shlex.quote(RECORDER + path)}',
               urllib.parse.urlencode(fields))
    return json.loads(text or '{}')


def box(command, text=''):
    return subprocess.run(['ssh', HOST, command], input=text, stdout=subprocess.PIPE, check=True,
                          text=True).stdout.strip()


def load(folder):
    return json.loads((folder / 'test.json').read_text())


def save(folder, test):
    (folder / 'test.json').write_text(json.dumps(test, indent=2))


main()
