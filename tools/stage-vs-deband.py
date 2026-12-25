"""Install pinned VSRepo debanders and VS-Jetpack for embedded CPython 3.15 x64."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import urllib.request
import zipfile

parser = argparse.ArgumentParser()
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--cache', type=Path, default=Path('.deps/vs-deband'))
args = parser.parse_args()
args.cache.mkdir(parents=True, exist_ok=True)
site = args.output / 'Lib/site-packages'
package = site / 'vapoursynth'


def fetch(name, url, digest):
    path = args.cache / name
    if not path.exists():
        with urllib.request.urlopen(url, timeout=90) as response:
            data = response.read()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f'Invalid download: {name}')
        path.write_bytes(data)
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f'Invalid cached file: {path}')
    return path


wheels = json.loads(Path(__file__).with_name('vs-deband-wheels.json').read_text())
for name, digest in wheels.items():
    project, version = name.split('-')[:2]
    url = None
    if not (args.cache / name).exists():
        with urllib.request.urlopen(f'https://pypi.org/pypi/{project}/{version}/json', timeout=30) as response:
            url = next(item['url'] for item in json.load(response)['urls'] if item['filename'] == name)
    with zipfile.ZipFile(fetch(name, url, digest)) as wheel:
        for member in wheel.namelist():
            if not {'tests', '__pycache__'}.intersection(Path(member).parts) and not member.endswith(('.pdb', '.pyc')):
                wheel.extract(member, site)

neo = fetch('neo_f3kdb_r10.7z',
            'https://github.com/HomeOfAviSynthPlusEvolution/neo_f3kdb/releases/download/r10/neo_f3kdb_r10.7z',
            'f7af7dbc73fcfb5181f4a1222ad78d6453484ab01d003a45687b543b324f82c1')
# VS API 3 is unsupported. Load the AviSynth entry point explicitly through avscompat.
(package / 'avs').mkdir(exist_ok=True)
for member in ('x64/neo-f3kdb.dll', 'LICENSE'):
    data = subprocess.check_output(['tar.exe', '-xOf', str(neo), member])
    (package / 'avs' / Path(member).name).write_bytes(data)

cambi = fetch('cambi-x86_64-pc-windows-gnu.zip',
              'https://github.com/sgt0/vapoursynth-cambi/releases/download/v1.2.0/cambi-x86_64-pc-windows-gnu.zip',
              '35f9f2efdad22a4dfe1618096f2c7d9e1e8ccbfaa2f3097e9c0890dac06bc5f1')
with zipfile.ZipFile(cambi) as archive:
    archive.extract('cambi.dll', package / 'plugins')
license_file = fetch('cambi-LICENSE', 'https://raw.githubusercontent.com/sgt0/vapoursynth-cambi/v1.2.0/LICENSE.md',
                     'e2b9a8bd9cda22b449488ca60565cc490445bbd68d67390b23b31d243dbd2f75')
(package / 'licenses').mkdir(exist_ok=True)
shutil.copyfile(license_file, package / 'licenses/cambi-LICENSE')
nrdb = fetch('NRDB.py',
             'https://raw.githubusercontent.com/dubhatervapoursynth/vapoursynth-nrdb/dd2f56a2e34cf73b74f34543479a68a6bc591c81/NRDB.py',
             'f54696461da6f20aed47dde50d8318f0a738c07dc7bc2d01032f7d85548957d0')
shutil.copyfile(nrdb, site / 'NRDB.py')
