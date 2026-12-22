#!/usr/bin/env python3
"""Install a built + verified Flimmer AU/VST3 into the CURRENT USER's plugin folders.

- never compiles, downloads, or touches system-global plugin folders
- backs up any existing Flimmer bundle first
- validates the AU with auval; rolls back on a real validation failure
- the user must type INSTALL before anything is changed
"""
from pathlib import Path
import datetime, hashlib, importlib.util, os, plistlib, re, shutil, subprocess, sys, tempfile, time

spec = importlib.util.spec_from_file_location('verify', Path(__file__).with_name('verify-built-package.py'))
verify = importlib.util.module_from_spec(spec); spec.loader.exec_module(verify)
ID = verify.ID
AU_ID = [('type', ID.AU_TYPE), ('subtype', ID.AU_SUBTYPE), ('manufacturer', ID.AU_MANUFACTURER)]
PLUGINS = Path.home() / 'Library/Audio/Plug-Ins'
BACKUPS = Path.home() / 'Documents/Flimmer/Backups'
LSREGISTER = Path('/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister')
DAWS = ('Logic Pro', 'Logic Pro X', 'GarageBand', 'REAPER', 'Live', 'Ableton Live 12 Suite', 'Ableton Live 11 Suite',
        'Studio One', 'Cubase', 'Bitwig Studio', 'Ardour', 'Pro Tools')


def identity(bundle, ext, current=True):
    p = bundle / 'Contents/Info.plist'
    if bundle.is_symlink() or not bundle.is_dir() or not p.is_file() or p.is_symlink():
        raise RuntimeError(f'Invalid bundle: {bundle}')
    with p.open('rb') as f:
        data = plistlib.load(f)
    if data.get('CFBundleIdentifier') != verify.BUNDLE_ID or bundle.suffix != ext:
        raise RuntimeError(f'Refusing to overwrite unrelated plugin: {bundle}')
    if ext == '.component':
        comps = data.get('AudioComponents', [])
        # an installed older Flimmer may carry an earlier AU type/subtype (0.1.0-0.1.3); it may be replaced, never installed
        ids = {(ID.AU_TYPE, ID.AU_SUBTYPE)} if current else {(ID.AU_TYPE, ID.AU_SUBTYPE), *getattr(ID, 'LEGACY_AU_IDS', ())}
        if (len(comps) != 1 or (comps[0].get('type'), comps[0].get('subtype')) not in ids
                or comps[0].get('manufacturer') != ID.AU_MANUFACTURER):
            raise RuntimeError(f'Wrong AU registration identity: {bundle}')
    version = str(data.get('CFBundleShortVersionString', ''))
    if not version or (current and version not in verify.VERSIONS):
        raise RuntimeError(f'Wrong plugin version in {bundle}: {version}')
    return version


def checked_bundle(bundle, ext):
    identity(bundle, ext)
    info = plistlib.loads((bundle / 'Contents/Info.plist').read_bytes())
    exe = info.get('CFBundleExecutable', '')
    if not exe or Path(exe).name != exe:
        raise RuntimeError(f'Invalid CFBundleExecutable: {exe!r}')
    binary = bundle / 'Contents/MacOS' / exe
    if not binary.is_file() or not os.access(binary, os.X_OK):
        raise RuntimeError(f'Executable missing or not executable: {binary}')
    if ext == '.component':
        comps = info.get('AudioComponents', [])
        print('Installed AudioComponents:', comps, flush=True)
        if comps[0].get('version') != verify.AU_VERSION:
            raise RuntimeError('Wrong installed AU numeric version')
    subprocess.run(['codesign', '--verify', '--deep', '--strict', '--verbose=2', str(bundle)], check=True)
    return binary


def same_bundle(src, dst):
    def manifest(root):
        return {str(x.relative_to(root)): hashlib.sha256(x.read_bytes()).digest()
                for x in root.rglob('*') if x.is_file() and not x.is_symlink()}
    return manifest(src) == manifest(dst)


def launchservices(action, bundle):
    if not LSREGISTER.is_file():
        return
    try:
        r = subprocess.run([str(LSREGISTER), action, str(bundle)], stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, timeout=15)
        print('LaunchServices', action, bundle, 'return:', r.returncode, flush=True)
    except (OSError, subprocess.TimeoutExpired) as err:
        print('Optional LaunchServices operation failed:', err, flush=True)


def refresh_registrar(force=False):
    # Current user's AU registrar only (not system services, not other users).
    try:
        r = subprocess.run(['pkill', '-KILL' if force else '-TERM', '-u', str(os.getuid()), '-f',
                            r'(^|/)AudioComponentRegistrar([[:space:]]|$)'], check=False, timeout=10)
        print('AU registrar refresh return:', r.returncode, flush=True)
    except (OSError, subprocess.TimeoutExpired) as err:
        print('Registrar refresh failed:', err, flush=True)


def validate_target():
    cmd = ['auval', '-v', ID.AU_TYPE, ID.AU_SUBTYPE, ID.AU_MANUFACTURER]
    print('Validating:', ' '.join(cmd), flush=True)
    try:
        r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=240)
    except subprocess.TimeoutExpired as e:
        partial = e.stdout or ''
        if isinstance(partial, bytes):
            partial = partial.decode('utf-8', 'replace')
        if partial:
            print(partial, flush=True)
        print('auval timed out; registration unresolved (no PASS).', flush=True)
        return 'pending'
    print(r.stdout, flush=True)
    low = r.stdout.lower()
    if r.returncode == 0 and 'AU VALIDATION SUCCEEDED' in r.stdout:
        m = re.search(r'(?im)^\s*Component Version:\s*(\d+\.\d+\.\d+)', r.stdout)
        if m and m.group(1) == ID.VERSION:
            return 'pass'
        print(f'Unexpected registered AU version; expected {ID.VERSION}.', flush=True)
        return 'stale'
    if "didn't find the component" in low:
        return 'missing'
    if r.returncode < 0:
        return 'pending'
    if 'AU VALIDATION FAILED' in r.stdout or 'DSP validation failed' in r.stdout:
        return 'fail'
    return 'pending'


def pending(backup):
    print('REGISTRATION PENDING: AU and VST3 are on disk, but auval did not confirm the new version.', flush=True)
    print('Quit all DAWs, log out/in or restart, then run START.command again. Backups:', backup, flush=True)
    return 2


def install(package):
    if sys.platform != 'darwin':
        raise RuntimeError('Install/auval requires macOS')
    verify.check(package)
    home = Path.home()
    with tempfile.TemporaryDirectory(prefix='flimmer-install-') as folder:
        subprocess.run(['ditto', '-x', '-k', str(package), folder], check=True)
        staged = Path(folder) / ID.PACKAGE_ROOT.rstrip('/')
        entries = []
        for fmt, ext in [('Components', '.component'), ('VST3', '.vst3')]:
            paths = list((staged / fmt).glob('*' + ext))
            if len(paths) != 1:
                raise RuntimeError(f'Unexpected number of {fmt} bundles: {paths}')
            src = paths[0]; identity(src, ext)
            dest = PLUGINS / fmt / src.name
            if dest.is_symlink():
                raise RuntimeError(f'Destination is a symlink; refusing: {dest}')
            old = identity(dest, ext, current=False) if dest.exists() else 'not installed'
            print(f'{fmt}: {old} -> {ID.VERSION} | {dest}', flush=True)
            entries.append((src, dest, ext))

        # Another AU with the same identity (e.g. in /Library) would make auval ambiguous.
        expected_au = next(d for s, d, e in entries if e == '.component')
        duplicates = []
        for root in (PLUGINS / 'Components', Path('/Library/Audio/Plug-Ins/Components')):
            for cand in root.glob('*.component'):
                if cand == expected_au:
                    continue
                try:
                    info = plistlib.loads((cand / 'Contents/Info.plist').read_bytes())
                except (OSError, ValueError, plistlib.InvalidFileException):
                    continue
                same_au = any(isinstance(c, dict) and all(c.get(k) == v for k, v in AU_ID)
                              for c in (info.get('AudioComponents') or []))
                if info.get('CFBundleIdentifier') == verify.BUNDLE_ID or same_au:
                    duplicates.append(str(cand))
        if duplicates:
            raise RuntimeError('Duplicate Flimmer AU copies; move them out first (no changes made): ' + ', '.join(duplicates))

        running = []
        for proc in DAWS:
            r = subprocess.run(['pgrep', '-x', proc], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
            if r.returncode == 0:
                running.append(proc)
        if running:
            raise RuntimeError('Quit these programs first, then run START.command again: ' + ', '.join(running))
        if not sys.stdin.isatty():
            raise RuntimeError('Interactive Terminal required for installation')

        print(f'\nFlimmer {ID.VERSION} will be installed for your user in ~/Library/Audio/Plug-Ins. An existing Flimmer is backed up first.')
        if input('Type INSTALL to install AU/VST3 and validate (Enter cancels): ').strip().upper() not in ('INSTALL', 'INSTALLER'):
            print('Cancelled, nothing changed.')
            return 0

        backup = BACKUPS / (datetime.datetime.now().strftime('%Y%m%d-%H%M%S') + '-' + str(os.getpid()))
        backup.mkdir(parents=True, exist_ok=False)
        edits = []
        try:
            for src, dst, ext in entries:
                dst.parent.mkdir(parents=True, exist_ok=True)
                if ext == '.vst3' and dst.exists() and same_bundle(src, dst):
                    print('Identical VST3 already installed; keeping:', dst, flush=True)
                    checked_bundle(dst, ext)
                    continue
                prev = None
                if dst.exists():
                    if ext == '.component':
                        launchservices('-u', dst)
                    prev = backup / dst.parent.name / (dst.name + '.backup')
                    prev.parent.mkdir(parents=True, exist_ok=True)
                    dst.rename(prev)
                edits.append((dst, prev))
                subprocess.run(['ditto', str(src), str(dst)], check=True)
                checked_bundle(dst, ext)

            au = expected_au
            os.utime(au / 'Contents/Info.plist', None); os.utime(au, None); os.utime(au.parent, None)
            launchservices('-f', au)
            refresh_registrar()
            time.sleep(3)
            status = validate_target()
            if status in ('missing', 'stale'):
                print('Registration missing/stale; retrying once.', flush=True)
                launchservices('-u', au); launchservices('-f', au)
                refresh_registrar(force=True)
                time.sleep(5)
                status = validate_target()
            if status in ('missing', 'pending', 'stale'):
                return pending(backup)
            if status != 'pass':
                raise RuntimeError('AU validation failed; restoring previous Flimmer plugins')
        except BaseException:
            for dst, prev in reversed(edits):
                if dst.suffix == '.component' and dst.is_dir():
                    launchservices('-u', dst)
                if dst.is_dir() and not dst.is_symlink():
                    shutil.rmtree(dst)
                if prev and prev.is_dir():
                    prev.rename(dst)
                    if dst.suffix == '.component':
                        launchservices('-f', dst)
            print('ROLLBACK: restored only Flimmer user plugins; nothing else was touched.', file=sys.stderr)
            raise
        print(f'\nPASS: Flimmer {ID.VERSION} is installed and the AU is validated by auval.')
        print('Restart your DAW. Logic: New Software Instrument track > Instrument > AU Instruments > ARTINOD > FLIMMER. The VST3 is in ~/Library/Audio/Plug-Ins/VST3.')
        print('Backups (if any):', backup)
    return 0


if __name__ == '__main__':
    try:
        if len(sys.argv) != 2:
            raise ValueError('Usage: install-and-auval.py <built-AU-VST3.zip>')
        sys.exit(install(Path(sys.argv[1])) or 0)
    except Exception as e:
        print('INSTALL/VALIDATION FAIL:', e, file=sys.stderr)
        sys.exit(1)
