import json
import sys
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

GUITAR = ('https://freepats.zenvoid.org/Guitar/SpanishClassicalGuitar/'
          'SpanishClassicalGuitar-SFZ-20190618.7z')
FOLDERS = {
    'VSCO-2-CE': ['Strings/Solo Contrabass/Pizz'],
    'VCSL': ['Idiophones/Struck Idiophones/Glockenspiel', 'Idiophones/Struck Idiophones/Claps',
             'Idiophones/Struck Idiophones/Woodblock', 'Idiophones/Struck Idiophones/Cajon',
             'Aerophones/Edge-blown Aerophones/Ocarina, Small/Staccato',
             'Aerophones/Edge-blown Aerophones/Ocarina, Small/Sustain'],
}


def main(out):
    jobs = [(name, path) for name, folders in FOLDERS.items() for path in listed(name)
            if path.rsplit('/', 1)[0] in folders and path.endswith('.wav')]
    with ThreadPoolExecutor(12) as pool:
        list(pool.map(lambda job: fetch(out, *job), jobs))
    guitar = Path(out) / 'guitar' / GUITAR.rsplit('/', 1)[1]
    guitar.parent.mkdir(parents=True, exist_ok=True)
    urllib.request.urlretrieve(GUITAR, guitar)
    print(f'{len(jobs)} samples; unpack {guitar} with 7zz x')


def listed(name):
    url = f'https://api.github.com/repos/sgossner/{name}/git/trees/master?recursive=1'
    with urllib.request.urlopen(url) as answer:
        return [item['path'] for item in json.load(answer)['tree']]


def fetch(out, name, path):
    target = Path(out) / name / path
    target.parent.mkdir(parents=True, exist_ok=True)
    address = urllib.parse.quote(path)
    urllib.request.urlretrieve(f'https://raw.githubusercontent.com/sgossner/{name}/master/{address}',
                               target)


if __name__ == '__main__':
    main(sys.argv[1])
