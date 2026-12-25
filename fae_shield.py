"""Fae's built-in blocker: the network rules of EasyList and EasyPrivacy, applied by the engine itself.

Writes assets/extensions/fae-shield/ (ignored, like uBlock Origin Lite's folder): a manifest and the static
declarativeNetRequest rules, nothing that runs. No background script, no content script, no popup: the engine
matches the requests in its own process and starts none for this extension. build.py runs this at every build.

The rules are those uBlock Origin Lite compiles from the two lists (fetch-ublock-lite.py, pinned): copied, only their
ids are renumbered. EasyList and EasyPrivacy: GPL-3.0-or-later or CC BY-SA 3.0-or-later; see the NOTICE.
"""
from pathlib import Path
import json, shutil

ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / 'assets/extensions/ublock-lite'
TARGET = ROOT / 'assets/extensions/fae-shield'
LISTS = ('easylist', 'easyprivacy')
REVISION = 1   # to raise when this script writes something else from the same lists


def read(path):
    return json.loads(path.read_text(encoding='utf-8')) if path.exists() else []


def main() -> int:
    version = json.loads((SOURCE / 'manifest.json').read_text(encoding='utf-8'))['version'] + f'.{REVISION}'
    staging = TARGET.with_name(TARGET.name + '.staging')
    shutil.rmtree(staging, ignore_errors=True)
    (staging / 'rules').mkdir(parents=True)
    used = set()
    for name in LISTS:
        rules = [r for part in ('main', 'regex') for r in read(SOURCE / f'rulesets/{part}/{name}.json')]
        if not rules:
            raise SystemExit(f'fae-shield: no rule for {name}')
        for i, rule in enumerate(rules, 1):
            rule['id'] = i
            used.update(filter(None, [rule['action'].get('redirect', {}).get('extensionPath')]))
        (staging / f'rules/{name}.json').write_text(json.dumps(rules, separators=(',', ':')), encoding='utf-8', newline='\n')
    for path in sorted(used):   # the harmless stand-ins some rules answer with
        copy = staging / path.lstrip('/')
        copy.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(SOURCE / path.lstrip('/'), copy)
    (staging / 'sites.html').write_text('<!doctype html><meta charset="utf-8"><title>Fae</title>\n', encoding='utf-8', newline='\n')
    shutil.copy2(SOURCE / 'LICENSE.txt', staging / 'LICENSE.txt')
    shutil.copy2(ROOT / 'third_party/easylist/NOTICE.txt', staging / 'NOTICE.txt')
    (staging / 'manifest.json').write_text(json.dumps({
        'manifest_version': 3, 'name': 'Fae Shield', 'version': version,
        'permissions': ['declarativeNetRequest'], 'host_permissions': ['<all_urls>'],
        'declarative_net_request': {'rule_resources': [{'id': n, 'enabled': True, 'path': f'rules/{n}.json'} for n in LISTS]},
        'web_accessible_resources': [{'resources': sorted(used), 'matches': ['<all_urls>'], 'use_dynamic_url': True}],
    }, indent=2) + '\n', encoding='utf-8', newline='\n')
    shutil.rmtree(TARGET, ignore_errors=True)
    staging.replace(TARGET)
    print(f'Fae Shield {version}: {", ".join(LISTS)} in {TARGET}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
