#!/usr/bin/env python3
"""Reject a wrong Flimmer identity/version or a malformed AU/VST3 ZIP."""
from pathlib import Path
import importlib.util, plistlib, sys, zipfile

_spec = importlib.util.spec_from_file_location('flimmer_id', Path(__file__).with_name('flimmer_id.py'))
ID = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(ID)
VERSION, VERSIONS, BUNDLE_ID, ROOT, AU_VERSION = ID.VERSION, ID.VERSIONS, ID.BUNDLE_ID, ID.PACKAGE_ROOT, ID.AU_VERSION


class PackageError(Exception):
    pass


def check(p):
    p = Path(p)
    if not p.is_file():
        raise PackageError(f'Built package missing: {p}')
    with zipfile.ZipFile(p) as z:
        bad = z.testzip()
        if bad:
            raise PackageError(f'Corrupt ZIP member: {bad}')
        members = z.namelist()
        if not members or any(not n.startswith(ROOT) or '/../' in n or '\\' in n for n in members):
            raise PackageError(f'Incorrect or unsafe top-level ZIP directory; expected {ROOT}')
        for i in z.infolist():
            if ((i.external_attr >> 16) & 0o170000) == 0o120000:
                raise PackageError(f'Unsafe symlink in ZIP: {i.filename}')
        for fmt, ext in [('Components', '.component'), ('VST3', '.vst3')]:
            prefix = ROOT + fmt + '/'
            found = {n[:-len('/Contents/Info.plist')] for n in members
                     if n.startswith(prefix) and n.endswith(ext + '/Contents/Info.plist')}
            if len(found) != 1:
                raise PackageError(f'Expected one {fmt} bundle, got {sorted(found)}')
            bundle = found.pop()
            info = plistlib.loads(z.read(bundle + '/Contents/Info.plist'))
            if info.get('CFBundleIdentifier') != BUNDLE_ID:
                raise PackageError(f'Wrong {fmt} bundle identity: {info.get("CFBundleIdentifier")}')
            if str(info.get('CFBundleShortVersionString')) not in VERSIONS:
                raise PackageError(f'Wrong {fmt} version: {info.get("CFBundleShortVersionString")}')
            if str(info.get('CFBundleVersion')) not in VERSIONS:
                raise PackageError(f'Wrong {fmt} CFBundleVersion: {info.get("CFBundleVersion")}')
            if not any(n.startswith(bundle + '/Contents/MacOS/') and not n.endswith('/') for n in members):
                raise PackageError(f'Compiled binary missing for {fmt}')
            if fmt == 'Components':
                comps = info.get('AudioComponents')
                if not isinstance(comps, list) or len(comps) != 1:
                    raise PackageError('AU component registration missing')
                for key, expected in [('type', ID.AU_TYPE), ('subtype', ID.AU_SUBTYPE),
                                      ('manufacturer', ID.AU_MANUFACTURER), ('version', AU_VERSION)]:
                    if comps[0].get(key) != expected:
                        raise PackageError(f'Wrong AU {key}: {comps[0].get(key)} (expected {expected})')
            print(f'PASS {fmt}: {bundle} (v{info.get("CFBundleShortVersionString")})')
    return True


if __name__ == '__main__':
    try:
        check(Path(sys.argv[1]))
    except Exception as e:
        print('PACKAGE FAIL:', e, file=sys.stderr)
        sys.exit(1)
