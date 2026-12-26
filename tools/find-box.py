import concurrent.futures
import ipaddress
import socket

from box_config import box_setting

NETWORK = ipaddress.ip_network(box_setting('FREETVBOX_LAN', 1, '192.168.1.0/24'))


def freetvboxd_at(address):
    try:
        with socket.create_connection((str(address), 9990), timeout=0.6) as connection:
            connection.sendall(b'GET /status HTTP/1.1\r\nHost: x\r\n\r\n')
            return str(address) if b'"tuners"' in connection.recv(400) else None
    except OSError:
        return None


with concurrent.futures.ThreadPoolExecutor(64) as pool:
    found = [a for a in pool.map(freetvboxd_at, NETWORK.hosts()) if a]
print('FREETVBOX', found or 'not found')
