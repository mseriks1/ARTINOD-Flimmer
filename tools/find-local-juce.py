#!/usr/bin/env python3
"""Find an existing JUCE source tree on this Mac. Never downloads anything."""
from pathlib import Path
import os, sys

home = Path.home()
base = Path(sys.argv[1]).expanduser() if len(sys.argv) > 1 else home / 'Documents/Flimmer'
paths = []
for env in ('FLIMMER_JUCE_DIR', 'JUCE_SOURCE_DIR', 'JUCE_DIR'):
    if os.environ.get(env):
        paths.append(Path(os.environ[env]).expanduser())
# Flimmer's own folders, STUTTER's, CHOIR HARMONY's, VOCAL HARMONY's, TUNORA's JUCE, AmpForge's JUCE, then common places, then the ARTINOD setup if it exists
for root in (base / 'Dependencies', base, home / 'Documents/Stutter/Dependencies', home / 'Documents/Stutter', home / 'Documents/Tailcraft/Dependencies', home / 'Documents/Tailcraft', home / 'Documents/Tonefall/Dependencies', home / 'Documents/Tonefall', home / 'Documents/Nordlys/Dependencies', home / 'Documents/Nordlys', home / 'Documents/ChoirHarmony/Dependencies', home / 'Documents/ChoirHarmony', home / 'Documents/VocalHarmony/Dependencies', home / 'Documents/VocalHarmony', home / 'Documents/TunoraStudio/Dependencies', home / 'Documents/TunoraStudio', home / 'Documents/Tunora/Dependencies', home / 'Documents/Tunora', home / 'Documents/AmpForge/Dependencies', home / 'Documents/AmpForge', home / 'Documents/ARTINODE/DAW/Dependencies',
             home / 'Documents/ARTINODE/DAW', home / 'Documents', home / 'Developer', home):
    paths.append(root / 'JUCE')
    paths.extend(sorted(root.glob('JUCE-*'), reverse=True))

seen = set()
for p in paths:
    try:
        p = p.resolve()
    except OSError:
        continue
    if p in seen:
        continue
    seen.add(p)
    if (p / 'CMakeLists.txt').is_file() and (p / 'modules/juce_audio_processors').is_dir():
        print(str(p))
        raise SystemExit(0)

print('ERROR: No JUCE source folder found (with CMakeLists.txt and modules/juce_audio_processors).\n'
      'Set e.g.:  export FLIMMER_JUCE_DIR=/path/to/JUCE   and run START.command again.',
      file=sys.stderr)
raise SystemExit(2)
