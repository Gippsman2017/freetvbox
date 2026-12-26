import http.server
import re
import socket
import struct
import sys
import threading
from html import escape

OWN = sys.argv[1]
FILES = [('v1', 'Trip 1', 'object.item.videoItem', 'video/mp4', 'h264-aac.mp4'),
         ('m1', 'Low & slow', 'object.item.audioItem.musicTrack', 'audio/mpeg', 'song.mp3'),
         ('p1', '\u6771\u4eac', 'object.item.imageItem.photo', 'image/jpeg', 'turned.jpg')]
DEVICE = f'''<?xml version="1.0"?><root xmlns="urn:schemas-upnp-org:device-1-0"><device>
<friendlyName>Study &amp; PC</friendlyName><UDN>uuid:study</UDN><serviceList><service>
<serviceType>urn:schemas-upnp-org:service:ConnectionManager:1</serviceType><controlURL>/wrong</controlURL></service>
<service><controlURL>/ctl/files</controlURL><serviceType>urn:schemas-upnp-org:service:ContentDirectory:1</serviceType>
</service><service><serviceType>urn:schemas-upnp-org:service:ContentDirectory:1</serviceType>
<controlURL>/ctl/files</controlURL></service></serviceList></device></root>'''


def item(entry):
    name, title, kind, mime, file = entry
    address = f'http://{OWN}:8200/{file}'
    return (f'<item id="{name}" parentID="0"><dc:title>{escape(title)}</dc:title>'
            f'<upnp:class>{kind}</upnp:class><upnp:artist>The Salt Flats</upnp:artist><upnp:album>Bays</upnp:album><dc:date>2026-11-14</dc:date>'
            f'<res protocolInfo="http-get:*:{mime}:DLNA.ORG_CI=1" size="99">http://{OWN}:8200/small</res>'
            f'<res protocolInfo="http-get:*:{mime}:*" size="1000" duration="0:00:12.500">{address}</res></item>')


def answer(rows, total):
    didl = ('<DIDL-Lite xmlns:dc="d" xmlns:upnp="u">' + ''.join(rows) + '</DIDL-Lite>')
    return (f'<?xml version="1.0"?><s:Envelope xmlns:s="e"><s:Body><u:BrowseResponse xmlns:u="b"><Result>'
            f'{escape(didl)}</Result><NumberReturned>{len(rows)}</NumberReturned>'
            f'<TotalMatches>{total}</TotalMatches></u:BrowseResponse></s:Body></s:Envelope>')


class Handler(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/device.xml':
            self.send(DEVICE.encode())
        elif self.path == '/device-away.xml':
            self.send(DEVICE.replace('/ctl/files', 'http://192.0.2.1/ctl').encode())
        else:
            super().do_GET()

    def do_POST(self):
        body = self.rfile.read(int(self.headers['Content-Length'])).decode()
        wanted = re.search('<ObjectID>(.*?)</ObjectID>', body)[1]
        start = int(re.search('<StartingIndex>(.*?)<', body)[1])
        if 'ContentDirectory:1#Browse' not in self.headers.get('SOAPACTION', ''):
            self.send_error(500)
        elif 'BrowseMetadata' in body:
            self.send(answer([item(e) for e in FILES if e[0] == wanted], 1).encode())
        elif wanted == '0':
            folder = '<container id="many&amp;more" parentID="0" childCount="450"><dc:title>Many</dc:title><upnp:class>object.container</upnp:class></container>'
            self.send(answer([folder] + [item(e) for e in FILES], 4).encode())
        elif wanted == 'many&amp;more':
            rows = [item((f'x{i}', f'File {i}', 'object.item.videoItem', 'video/mp4', 'a.mp4')) for i in range(start, min(start + 90, 450))]
            self.send(answer(rows, 450).encode())
        elif wanted == 'loop':
            self.send(answer([item(FILES[0])] * 50, 10 ** 9).encode())
        elif wanted == 'wide':
            rows = [item((f'x{i}', f'File {i}', 'object.item.videoItem', 'video/mp4', 'a' * 490 + f'{i}.mp4')) for i in range(start, min(start + 200, 9000))]
            self.send(answer(rows, 9000).encode())
        elif wanted == 'long-title':
            self.send(answer([item(('t1', 'a' + '\u6771' * 90, 'object.item.videoItem', 'video/mp4', 'a.mp4'))], 1).encode())
        elif wanted == 'broken':
            self.send(b'<s:Envelope><Result>&lt;item id="1"&gt;&lt;dc:title')
        else:
            self.send_error(500)

    def send(self, data):
        self.send_response(200)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *words):
        pass


def answer_searches():
    server = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(('', 1900))
    server.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP,
                      struct.pack('4s4s', socket.inet_aton('239.255.255.250'), socket.inet_aton(OWN)))
    while True:
        data, sender = server.recvfrom(2048)
        if b'M-SEARCH' not in data:
            continue
        for where in (f'http://{OWN}:8200/device.xml', f'http://{OWN}:8200/device-away.xml',
                      'http://127.0.0.1:9990/status', f'http://{sender[0]}:8200/device.xml'):
            server.sendto(f'HTTP/1.1 200 OK\r\nLocation: {where}\r\nST: x\r\n\r\n'.encode(), sender)


threading.Thread(target=answer_searches, daemon=True).start()
http.server.ThreadingHTTPServer(('0.0.0.0', 8200), Handler).serve_forever()
