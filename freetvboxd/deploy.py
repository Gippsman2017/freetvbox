import pathlib
import socket
import subprocess
import sys
import time

BOX = '10.0.0.89'
MAC = '10.0.0.88'
HERE = pathlib.Path(__file__).resolve().parent
BOXSH = HERE.parent / 'tools' / 'boxsh.py'
FILES = ['freetvboxd', 'start-freetvboxd.sh', 'log-cap.sh', 'watchdog.sh']
CLEAN_REBOOT = '/root/freetvbox/update.sh'


def box(commands, timeout=60):
    return subprocess.run(['python3', '-I', str(BOXSH), BOX, str(timeout)], input=commands,
                          capture_output=True, text=True).stdout


def reachable(port):
    try:
        socket.create_connection((BOX, port), timeout=0.5).close()
        return True
    except OSError:
        return False


def wait_until(condition, seconds):
    started = time.time()
    while time.time() - started < seconds:
        if condition():
            return round(time.time() - started)
        time.sleep(0.5)
    return None


def upload():
    server = subprocess.Popen(['python3', '-m', 'http.server', '8000', '--bind', MAC], cwd=HERE,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1)
    fetches = ' && '.join(f'rm -f {f} && wget -q http://{MAC}:8000/{f}' for f in FILES)
    out = box('mount | grep -q /tmp/sda1 || { mkdir -p /tmp/sda1 && mount -t xfs /dev/sda1 /tmp/sda1; }\n'
              f'cd /tmp/sda1/freetvbox && {fetches} && chmod +x {" ".join(FILES)} && md5sum {FILES[0]}\n')
    server.terminate()
    return [line for line in out.splitlines() if FILES[0] in line and len(line.split()[0]) == 32]


def reboot():
    box(f'cd /; sync; if [ -f {CLEAN_REBOOT} ]; then '
        f'setsid sh {CLEAN_REBOOT} clean-reboot deploy </dev/null >/dev/null 2>&1 & '
        'else setsid sh -c "sleep 2; reboot" </dev/null >/dev/null 2>&1 & fi\n', 10)
    wait_until(lambda: not reachable(23), 60)
    return wait_until(lambda: reachable(23), 300)


def start():
    out = box('mkdir -p /tmp/sda1; mount | grep -q /tmp/sda1 || mount -t xfs /dev/sda1 /tmp/sda1\n'
              '/tmp/sda1/freetvbox/start-freetvboxd.sh\n')
    return [line for line in out.splitlines() if line.startswith(('STARTED', 'STOP'))]


if __name__ == '__main__':
    steps = sys.argv[1:] or ['upload', 'reboot', 'start']
    if 'upload' in steps:
        print('UPLOAD', upload(), flush=True)
    if 'reboot' in steps:
        print('REBOOT_UP_AFTER', reboot(), flush=True)
    if 'start' in steps:
        print('START', start(), flush=True)
        print('FREETVBOXD_UP_AFTER', wait_until(lambda: reachable(9990), 90), flush=True)
