"""Single source of truth for the FLIMMER plugin identity (read by all tools)."""
VERSION = '0.2.0'
VERSIONS = {'0.2.0', '0.2.0.0'}
_maj, _min, _pat = (int(x) for x in VERSION.split('.'))
AU_VERSION = (_maj << 16) + (_min << 8) + _pat        # same formula as JUCE (0.5.0 -> 0x500)
BUNDLE_ID = 'no.artinod.flimmer'
# aumu = AU instrument (a synth played with MIDI). Subtype FlMr is FLIMMER's own: never shared with another ARTINOD plugin
# (STUTTER is StUt, STRING TUNER StTr, TAILCRAFT TlCr, NORDLYS NrLy, TONEFALL TnFl). The installer refuses to go on if any other
# installed AU already uses aumu FlMr Artn.
AU_TYPE, AU_SUBTYPE, AU_MANUFACTURER = 'aumu', 'FlMr', 'Artn'
LEGACY_AU_IDS = ()
# AU subtypes of the other ARTINOD plugins that are known here: FLIMMER must never use one of them
KNOWN_OTHER_SUBTYPES = ('StUt', 'StTr', 'TlCr', 'NrLy', 'TnFl')
ARTEFACT_DIR = 'Flimmer_artefacts'
PACKAGE_ROOT = f'Flimmer-{VERSION}-BUILT/'
BASE_NAME = 'FLIMMER'
