import os
import pathlib
import sys

CONFIG_FILE = pathlib.Path.home() / '.config' / 'freetvbox' / 'tools.env'


def box_setting(name, argument_index, example):
    if len(sys.argv) > argument_index:
        return sys.argv[argument_index]
    value = os.environ.get(name) or config_file_value(name)
    if value:
        return value
    sys.exit(f'Set {name} (for example {name}={example}), or add that line to {CONFIG_FILE}.')


def config_file_value(name):
    if not CONFIG_FILE.exists():
        return None
    lines = CONFIG_FILE.read_text().splitlines()
    values = [line.split('=', 1)[1].strip() for line in lines if line.startswith(f'{name}=')]
    return values[-1] if values else None
