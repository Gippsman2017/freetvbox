import json
import socket
import struct
import subprocess
import sys
import threading
import time
import urllib.parse
import urllib.request

API = 'http://127.0.0.1:9981/api/'
STREAM = 'http://127.0.0.1:9981/stream/'
PORT = 9700
HEADER = b'HTTP/1.1 200 OK\r\nContent-Type: video/mp2t\r\nConnection: close\r\n\r\n'
BUSY = b'HTTP/1.1 503 Service Unavailable\r\nContent-Length: 5\r\nConnection: close\r\n\r\nBusy\n'
PACKET = 188
PMT_PID, VIDEO_PID = 256, 257
FRAMES_PER_SECOND = 25
FILL_PACKETS = 20
ENOUGH_BYTES = 1000 * PACKET
WAIT_SECONDS = 15


def main():
    source = Source()
    program = subprocess.Popen(
        [sys.argv[1], '-c', '/tmp/config', '--noacl', '--nosatip', '-l', '/tmp/tvheadend.log', *sys.argv[2:]],
        env={'HOME': '/root'}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        wait_for(lambda: api('serverinfo'), 60)
        mux, service = make_service()
        print(f'SERVICE FOUND, connections {source.connections}')
        wait_for(lambda: not source.streaming(), 60)
        join_dead_stream(source, mux, service)
        drop_a_running_stream(source, service)
        refuse_a_while(source, service)
    finally:
        program.terminate()
        print(f'STOPPED exit {program.wait(60)}')


def join_dead_stream(source, mux, service):
    holder = Reader(f'mux/{mux}')
    holder.wait_for_data()
    source.cut()
    time.sleep(2)
    before = source.connections
    result = Reader(f'service/{service}').result()
    print(f'JOINED {result}, new connections {source.connections - before}')
    holder.close()


def drop_a_running_stream(source, service):
    time.sleep(3)
    viewer = Reader(f'service/{service}')
    try:
        viewer.wait_for_data()
    except TimeoutError:
        print('DROPPED NO START')
        return
    before = source.connections
    source.cut()
    dropped = time.time()
    try:
        wait_for(lambda: source.connections > before, WAIT_SECONDS)
    except TimeoutError:
        print('DROPPED NO DATA, no new connection')
        return
    viewer.forget()
    result = viewer.result()
    print(f'DROPPED {result}, back {time.time() - dropped:.1f} s after the drop')
    viewer.close()


def refuse_a_while(source, service):
    time.sleep(3)
    viewer = Reader(f'service/{service}')
    try:
        viewer.wait_for_data()
    except TimeoutError:
        print('REFUSED NO START')
        return
    lines = reopened_lines()
    source.refusals = ['busy', 'busy', 'busy', 'reset']
    source.cut()
    try:
        wait_for(lambda: not source.refusals and source.streaming(), WAIT_SECONDS)
    except TimeoutError:
        print(f'REFUSED NO DATA, {len(source.refusals)} refusals left')
        return
    viewer.forget()
    print(f'REFUSED {viewer.result()}, log lines {reopened_lines() - lines}')
    viewer.close()


def reopened_lines():
    return open('/tmp/tvheadend.log').read().count('opening it again')


def make_service():
    api('mpegts/network/create', **{'class': 'iptv_network', 'conf': json.dumps(
        {'networkname': 'Test', 'max_streams': 4, 'max_timeout': 20})})
    network = api('mpegts/network/grid')['entries'][0]['uuid']
    api('mpegts/network/mux_create', uuid=network, conf=json.dumps(
        {'enabled': 1, 'epg': 0, 'iptv_url': f'http://127.0.0.1:{PORT}/', 'iptv_muxname': 'Test'}))
    services = lambda: api('mpegts/service/grid')['entries']
    wait_for(services, 90)
    wait_for(lambda: api('mpegts/mux/grid')['entries'][0]['scan_state'] == 0, 90)
    return api('mpegts/mux/grid')['entries'][0]['uuid'], services()[0]['uuid']


class Reader:
    def __init__(self, path):
        self.count = 0
        self.began = time.time()
        self.answer = None
        threading.Thread(target=self.read, args=(path,), daemon=True).start()

    def read(self, path):
        try:
            self.answer = urllib.request.urlopen(STREAM + path, timeout=60)
            while chunk := self.answer.read1(65536):
                self.count += len(chunk)
        except (OSError, ValueError, AttributeError):
            return

    def forget(self):
        self.count = 0
        self.began = time.time()

    def wait_for_data(self):
        wait_for(lambda: self.count >= ENOUGH_BYTES, WAIT_SECONDS)

    def result(self):
        try:
            self.wait_for_data()
        except TimeoutError:
            return f'NO DATA, {self.count} bytes'
        return f'DATA AFTER {time.time() - self.began:.0f} s'

    def close(self):
        if self.answer and self.answer.fp:
            self.answer.fp.raw._sock.shutdown(socket.SHUT_RDWR)


class Source:
    def __init__(self):
        self.connections = 0
        self.clients = set()
        self.refusals = []
        self.listener = socket.create_server(('127.0.0.1', PORT))
        threading.Thread(target=self.accept, daemon=True).start()

    def accept(self):
        while True:
            client, _ = self.listener.accept()
            self.connections += 1
            if self.refusals:
                refuse(client, self.refusals.pop(0))
                continue
            self.clients.add(client)
            threading.Thread(target=self.serve, args=(client,), daemon=True).start()

    def serve(self, client):
        try:
            client.recv(4096)
            client.sendall(HEADER)
            for part in broadcast():
                client.sendall(part)
        except OSError:
            pass
        self.clients.discard(client)
        client.close()

    def streaming(self):
        return len(self.clients)

    def cut(self):
        cut = set(self.clients)
        for client in cut:
            client.shutdown(socket.SHUT_RDWR)
        wait_for(lambda: not cut & self.clients, 10)


def refuse(client, how):
    if how == 'busy':
        client.recv(4096)
        client.sendall(BUSY)
    else:
        client.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0))
    client.close()


def broadcast():
    counters = {}
    began = time.time()
    frame = 0
    while True:
        clock = 90000 * 10 + frame * 90000 // FRAMES_PER_SECOND
        yield b''.join(tables(counters) if frame % 5 == 0 else []) + b''.join(video(counters, clock))
        frame += 1
        time.sleep(max(0, began + frame / FRAMES_PER_SECOND - time.time()))


def tables(counters):
    pat = section(0x00, 1, struct.pack('>HH', 1, 0xe000 | PMT_PID))
    pmt = section(0x02, 1, struct.pack('>HHBHH', 0xe000 | VIDEO_PID, 0xf000, 0x02, 0xe000 | VIDEO_PID, 0xf000))
    names = b'\x48\x0c\x01\x04Test\x05Tests'
    sdt = section(0x42, 1, struct.pack('>HBHBH', 1, 0xff, 1, 0xfc, 0x8000 | len(names)) + names)
    return [table_packet(counters, pid, data) for pid, data in ((0, pat), (PMT_PID, pmt), (0x11, sdt))]


def section(table, extension, body):
    length = len(body) + 9
    head = struct.pack('>BHHBBB', table, 0xb000 | length, extension, 0xc1, 0, 0)
    return head + body + struct.pack('>I', crc32(head + body))


def crc32(data):
    value = 0xffffffff
    for byte in data:
        value ^= byte << 24
        for _ in range(8):
            value = (value << 1 ^ 0x04c11db7 if value & 0x80000000 else value << 1) & 0xffffffff
    return value


def table_packet(counters, pid, data):
    return (header(counters, pid, True, 0x10) + b'\0' + data).ljust(PACKET, b'\xff')


def video(counters, clock):
    base = clock - 9000
    pcr = struct.pack('>Q', base << 15 | 0x7e00)[2:]
    pes = b'\0\0\1\xe0\0\0\x80\x80\x05' + stamp(clock)
    sequence = b'\0\0\1\xb3\x2d\x02\x40\x33\xff\xff\xe0\x18' + b'\0\0\1\xb8\0\x08\0\0' + b'\0\0\1\0\0\x0f\xff\xf8'
    first = header(counters, VIDEO_PID, True, 0x30) + b'\x07\x50' + pcr + pes + sequence
    yield first.ljust(PACKET, b'\x55')
    for _ in range(FILL_PACKETS):
        yield header(counters, VIDEO_PID, False, 0x10).ljust(PACKET, b'\x55')


def stamp(clock):
    return bytes((0x21 | clock >> 29 & 0x0e, clock >> 22 & 0xff, 0x01 | clock >> 14 & 0xfe,
                  clock >> 7 & 0xff, 0x01 | clock << 1 & 0xfe))


def header(counters, pid, starts, control):
    count = counters[pid] = (counters.get(pid, -1) + 1) & 15
    return struct.pack('>BHB', 0x47, 0x4000 * starts | pid, control | count)


def api(path, **fields):
    data = urllib.parse.urlencode(fields).encode() if fields else None
    with urllib.request.urlopen(API + path, data, timeout=10) as answer:
        return json.loads(answer.read() or b'{}')


def wait_for(ready, seconds):
    end = time.time() + seconds
    while time.time() < end:
        try:
            if found := ready():
                return found
        except (OSError, KeyError, IndexError):
            pass
        time.sleep(.2)
    raise TimeoutError('it did not come in time')


main()
