// fl_presets.h - FLIMMER factory presets (shared by plugin, render tool and tests).
#pragma once
#include "flimmer.h"

#ifdef __cplusplus
extern "C" {
#endif

int fl_preset_count(void);
const char* fl_preset_name(int i);
const char* fl_preset_group(int i);
const char* fl_preset_info(int i);                 // one line on what the preset is for
const char* fl_preset_macro_name(int i, int m);    // the name of macro m (0..3)
int fl_preset_test_note(int i);                    // a good note to audition it on (bass lower, bells higher)
// fills everything except output_db and bpm (kept from p). The macros go to 0, FREEZE and the STUTTER hold go off.
void fl_preset_params(int i, fl_params* p);

// RANDOM: a new playable patch from a seed (same seed = same result). Keeps output_db and bpm.
void fl_random_params(fl_params* p, unsigned seed);
const char* fl_random_macro_name(int m);

#ifdef __cplusplus
}
#endif
