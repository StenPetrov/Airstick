"""Copy the current successful IDF build into dist/ with offsets and hashes."""
import hashlib
import json
import shutil
from pathlib import Path

root = Path(__file__).resolve().parents[1]
build = root / 'build'
output = root / 'dist'
args = json.loads((build / 'flasher_args.json').read_text())
artifacts = []
for offset, relative in args['flash_files'].items():
    source = build / relative
    target = output / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, target)
    artifacts.append({'file': relative, 'offset': offset, 'bytes': source.stat().st_size,
                      'sha256': hashlib.sha256(source.read_bytes()).hexdigest()})
for filename in ['flasher_args.json', 'flash_args']:
    shutil.copy2(build / filename, output / filename)
for filename in ['dependencies.lock', 'sdkconfig.defaults', 'sdkconfig']:
    shutil.copy2(root / filename, output / filename)
(output / 'manifest.json').write_text(json.dumps({'project': 'Airstick', 'version': '0.1.0',
    'sdk': 'ESP-IDF v6.1.1', 'flash_settings': args['flash_settings'], 'artifacts': artifacts}, indent=2) + '\n')
print(output)
