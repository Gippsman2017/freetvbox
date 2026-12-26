import json, pathlib, socket, sys, time
PASSWORD_FILE = pathlib.Path.home() / '.config/freetvbox/box-root.json'
host = sys.argv[1]
cmds = sys.stdin.read()
s = socket.create_connection((host, 23), timeout=10)
def drain(wait):
    end = time.time() + wait
    out = b''
    s.settimeout(0.3)
    while time.time() < end:
        try:
            d = s.recv(65536)
            if not d: break
            out += d
            end = max(end, time.time() + 0.8)
        except socket.timeout:
            pass
    return out
def strip_iac(b):
    o = bytearray(); i = 0
    while i < len(b):
        if b[i] == 255 and i + 2 < len(b):
            if b[i+1] in (251, 252, 253, 254):
                s.sendall(bytes([255, 252 if b[i+1] in (253,) else 254, b[i+2]])); i += 3; continue
            i += 2; continue
        o.append(b[i]); i += 1
    return bytes(o)
sys.stdout.write(strip_iac(drain(3)).decode('utf-8', 'replace'))
s.sendall(b'root\r\n')
prompt = strip_iac(drain(3))
if b'assword' in prompt and PASSWORD_FILE.exists():
    s.sendall(json.loads(PASSWORD_FILE.read_text())['password'].encode() + b'\r\n')
    prompt += strip_iac(drain(3))
sys.stdout.write(prompt.decode('utf-8', 'replace'))
s.sendall(cmds.replace('\n', '\r\n').encode() + b'echo __END__\r\n')
out = b''
deadline = time.time() + float(sys.argv[2] if len(sys.argv) > 2 else 30)
while b'__END__\r\n' not in out.split(b'echo __END__', 1)[-1] and time.time() < deadline:
    out += strip_iac(drain(2))
sys.stdout.write(out.decode('utf-8', 'replace'))
