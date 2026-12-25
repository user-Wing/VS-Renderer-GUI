"""Install the tested VS extensions outside the automatic plugin directory."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import zipfile

parser = argparse.ArgumentParser()
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--cache', type=Path, default=Path('.deps/vs-extensions'))
args = parser.parse_args()
args.cache.mkdir(parents=True, exist_ok=True)
site = args.output / 'Lib/site-packages'
here = Path(__file__).parent
lock = here / 'vs-extensions.json'
for package, spec in json.loads(lock.read_text(encoding='utf8')).items():
    archive = args.cache / (spec['sha256'] + Path(spec['url']).suffix)
    if not archive.exists():
        subprocess.run(['curl.exe', '-fsSL', '--proto', '=https', '--retry', '2',
                        '--max-time', '600', spec['url'], '-o', str(archive)], check=True)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != spec['sha256']:
        raise ValueError(f'Hash mismatch for {package}: {archive}')
    for member, relative in spec['files'].items():
        target = (site / relative).resolve()
        if not target.is_relative_to(site.resolve()):
            raise ValueError(relative)
        target.parent.mkdir(parents=True, exist_ok=True)
        if not member:
            shutil.copyfile(archive, target)
        elif archive.suffix == '.whl':
            with zipfile.ZipFile(archive) as wheel:
                target.write_bytes(wheel.read(member))
        else:
            target.write_bytes(subprocess.check_output(['tar.exe', '-xOf', str(archive), member]))
shutil.copyfile(lock, args.output / 'packages.json')
shutil.copyfile(here / 'vs-catalog.json', args.output / 'catalog.json')
