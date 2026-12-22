#!/usr/bin/env python3
"""Package the freshly compiled AU + VST3 (ad-hoc signed) into one ZIP."""
from pathlib import Path
import importlib.util, plistlib, subprocess, sys, tempfile

spec = importlib.util.spec_from_file_location('verify', Path(__file__).with_name('verify-built-package.py'))
verify = importlib.util.module_from_spec(spec); spec.loader.exec_module(verify)


def match(build, ext):
    candidates = []
    for bundle in build.rglob('*' + ext):
        if not bundle.is_dir() or bundle.is_symlink() or verify.ID.ARTEFACT_DIR not in bundle.parts:
            continue
        p = bundle / 'Contents/Info.plist'
        if not p.is_file() or p.is_symlink():
            continue
        with p.open('rb') as fh:
            info = plistlib.load(fh)
        if info.get('CFBundleIdentifier') != verify.BUNDLE_ID or str(info.get('CFBundleShortVersionString')) not in verify.VERSIONS:
            raise RuntimeError(f'Unexpected built {ext} bundle/version: {bundle}')
        if not any((bundle / 'Contents/MacOS').glob('*')):
            raise RuntimeError(f'No compiled binary in {bundle}')
        candidates.append(bundle)
    if len(candidates) != 1:
        raise RuntimeError(f'Expected exactly one {ext} bundle, found {candidates}')
    return candidates[0]


def package(build, out):
    au, vst = match(build, '.component'), match(build, '.vst3')
    print('Built AU:  ', au)
    print('Built VST3:', vst)
    with tempfile.TemporaryDirectory(prefix='flimmer-pack-') as scratch:
        staged = Path(scratch) / verify.ROOT.rstrip('/')
        for src, folder in [(au, 'Components'), (vst, 'VST3')]:
            dest = staged / folder / src.name
            dest.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(['ditto', str(src), str(dest)], check=True)
            subprocess.run(['codesign', '--force', '--deep', '--sign', '-', str(dest)], check=True)
        out.parent.mkdir(parents=True, exist_ok=True)
        if out.exists():
            out.unlink()
        subprocess.run(['ditto', '-c', '-k', '--keepParent', str(staged), str(out)], check=True)
        verify.check(out)
    print('PACKAGING PASS:', out)


if __name__ == '__main__':
    try:
        if len(sys.argv) != 3:
            raise ValueError('Usage: package-built-bundles.py <builddir> <output.zip>')
        package(Path(sys.argv[1]), Path(sys.argv[2]))
    except Exception as e:
        print('PACKAGING FAIL:', e, file=sys.stderr)
        sys.exit(1)
