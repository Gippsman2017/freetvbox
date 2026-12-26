import contextlib
import os
import subprocess

SSH_HOST = os.environ.get('FREETVBOX_SSH', 'freetvbox')


@contextlib.contextmanager
def open_mux(frequency, tuner=None):
    query = f'?tuner={tuner}' if tuner else ''
    url = f'http://127.0.0.1:9990/mux/{frequency}{query}'
    process = subprocess.Popen(['ssh', SSH_HOST, f"curl -s -N '{url}'"],
                               stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    try:
        yield process.stdout
    finally:
        process.kill()
        process.wait()
