/*
 * stutter.h - portabel stutter-kjerne for ARTINOD STUTTER (C-API, C++17-implementasjon, uten JUCE).
 *
 * Rytmisk repetisjon av vokal, låst til tempoet: kjernen tar opp inngangen hele tiden. Når en gest starter
 * (MIDI-tast, STUTTER-knappen eller et steg i patternet), merkes et startpunkt S på rutenettet (QUANTIZE), og
 * stykket fra S gjentas i valgt rate (1 takt .. 1/128, trioler). Over gestens lengde (RAMP) kan raten, tonehøyden,
 * gaten, nivået, filteret og panoreringen gli fra en startverdi til en sluttverdi (f.eks. 1/8 -> 1/64 = «build-up»-rull).
 *
 * Ingen forsinkelse (latency 0): kjernen gjentar bare det som allerede er spilt. Første repetisjon (fra S) er den
 * levende vokalen, så en gest som starter på rutenettet går sømløst over fra tørt til gjentatt.
 * Hver repetisjon får en kort crossfade (SMOOTH), så kuttene klikker ikke.
 *
 *   st_core* c = st_create(48000.0, 2);
 *   st_params p; st_default_params(&p);
 *   st_set_params(c, &p);
 *   st_transport t = { 1, 1, 120.0, ppq, 4.0 };   // per vertsblokk, før st_process
 *   st_set_transport(c, &t);
 *   st_note_on(c, 60, 100);                       // C3 = gest A (sample-nøyaktig: del blokken ved MIDI-hendelser)
 *   st_process(c, in, out, nframes);              // vilkårlig blokkstørrelse
 *
 * Tråd-sikkerhet: alt unntatt st_create/st_destroy kalles fra lydtråden (eller beskyttes av verten).
 * Ingen minneallokering i st_process, st_set_params, st_set_transport, st_note_* eller st_get_state.
 */
#ifndef STUTTER_H
#define STUTTER_H

#ifdef __cplusplus
extern "C" {
#endif

#define ST_VERSION "0.3.2"
#define ST_SLOTS 4           /* gester A..D */
#define ST_STEPS 16          /* steg i patternet (16-deler i en takt) */

/* Rater. Rekkefølgen er en del av lagrede økter: legg nye til bakerst. */
enum {
  ST_RATE_BAR = 0, ST_RATE_2, ST_RATE_4, ST_RATE_4T, ST_RATE_8, ST_RATE_8T, ST_RATE_16, ST_RATE_16T,
  ST_RATE_32, ST_RATE_32T, ST_RATE_64, ST_RATE_128,
  ST_RATE_COUNT
};

enum { ST_REVERSE_OFF = 0, ST_REVERSE_ALL, ST_REVERSE_ALTERNATE, ST_REVERSE_COUNT };

/* QUANTIZE: startpunktet S legges på siste linje i dette rutenettet (tilbake i tid, så ingen venting) */
enum { ST_Q_OFF = 0, ST_Q_32, ST_Q_16, ST_Q_8, ST_Q_4, ST_Q_2, ST_Q_BAR, ST_Q_COUNT };

/* RAMP: hvor lang tid gesten bruker fra startverdiene til sluttverdiene */
enum { ST_RAMP_8 = 0, ST_RAMP_4, ST_RAMP_2, ST_RAMP_BAR, ST_RAMP_2BARS, ST_RAMP_4BARS, ST_RAMP_COUNT };

/* hvem som styrer gesten nå (st_state.source) */
enum { ST_SRC_NONE = 0, ST_SRC_KEY, ST_SRC_QUICK, ST_SRC_BUTTON, ST_SRC_PATTERN, ST_SRC_AUTO, ST_SRC_CHOP };

/* AUTO (0.2.0): STUTTER trigger seg selv */
enum { ST_AUTO_OFF = 0,
       ST_AUTO_SYLLABLES,   /* på starten av ord/stavelser (onset i vokalen), et utvalg styrt av auto_amount */
       ST_AUTO_BARS,        /* fill på slutten av hver N. takt (auto_every), lengde auto_fill */
       ST_AUTO_COUNT };
enum { ST_ALEN_16 = 0, ST_ALEN_8, ST_ALEN_4, ST_ALEN_2, ST_ALEN_BAR, ST_ALEN_COUNT };      /* hvor lenge en stavelse stutterer */
enum { ST_EVERY_1 = 0, ST_EVERY_2, ST_EVERY_4, ST_EVERY_8, ST_EVERY_16, ST_EVERY_COUNT }; /* hver N. takt */
enum { ST_FILL_4 = 0, ST_FILL_2, ST_FILL_BAR, ST_FILL_COUNT };                            /* fill: siste slag, siste halve, hele takten */

/* GEST-TYPE (0.3.0): hva gesten gjør */
enum { ST_TYPE_STUTTER = 0,   /* gjentar stykket fra S (som før) */
       ST_TYPE_TAPESTOP,      /* vokalen bremser ned til stopp over RAMP (ekte båndstopp, uten repetisjon) */
       ST_TYPE_HALFTIME,      /* hvert stykke (RATE) spilles i halv fart: half-time som holder takten */
       ST_TYPE_SWELL,         /* reverse-swell: det som ble sunget før S (RAMP lang) spilles baklengs og sveller opp til S + RAMP */
       ST_TYPE_COUNT };

/* MELODI (0.3.0): hver repetisjon får en ny tone fra skala/akkord (formant-bevarende tonehøyde, PSOLA) */
enum { ST_SCALE_MAJOR = 0, ST_SCALE_MINOR, ST_SCALE_DORIAN, ST_SCALE_MIXOLYDIAN, ST_SCALE_HARM_MINOR,
       ST_SCALE_PENTA_MAJOR, ST_SCALE_PENTA_MINOR,
       ST_SCALE_CHORD_MAJOR, ST_SCALE_CHORD_MINOR, ST_SCALE_CHORD_MAJ7, ST_SCALE_CHORD_MIN7, ST_SCALE_CHORD_SUS4,
       ST_SCALE_CHORD_POWER, ST_SCALE_COUNT };
enum { ST_MEL_UP = 0, ST_MEL_DOWN, ST_MEL_UPDOWN, ST_MEL_RANDOM, ST_MEL_HOLD, ST_MEL_COUNT };
/* SPACE: delay-tid */
enum { ST_DT_16 = 0, ST_DT_8T, ST_DT_8, ST_DT_8D, ST_DT_4, ST_DT_4D, ST_DT_2, ST_DT_COUNT };

/* MIDI-taster (Logic-navn, C3 = 60) */
#define ST_KEY_SLOT_A 60     /* C3, D3, E3, F3 = gest A, B, C, D */
#define ST_KEY_QUICK_C4 72   /* C4 D4 E4 F4 G4 A4 B4 = rask repeat 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/64 */
#define ST_KEY_CHOP_C5 84    /* C5 .. C6 = det frosne ordet (FREEZE) som chop, 0 .. +12 halvtoner (0.3.0) */

typedef struct st_gesture {
  int rate_start;           /* ST_RATE_*: repetisjonslengde når gesten starter */
  int rate_end;             /* ST_RATE_*: repetisjonslengde etter RAMP (lik rate_start = fast rate) */
  int ramp;                 /* ST_RAMP_* */
  double curve;             /* -1..1: formen på rampen. 0 = jevn, + = sakte start/rask slutt, - = rask start */
  double pitch_start;       /* -36..24 halvtoner (varispeed: kortere/lysere opp, lengre/mørkere ned) */
  double pitch_end;
  double gate_start;        /* 0.05..1: hvor stor del av hver repetisjon som høres (1 = hele) */
  double gate_end;
  double fade_db;           /* -48..6: nivået på slutten av rampen (start 0 dB) */
  double filter_start;      /* -1..1: DJ-filter. 0 = av, minus = lavpass (lukket ved -1), pluss = høypass */
  double filter_end;
  int reverse;              /* ST_REVERSE_* */
  double pan;               /* 0..1: repetisjonene veksler venstre/høyre med så stor utslag */
  /* 0.3.0 */
  int type;                 /* ST_TYPE_* */
  int melody;               /* 1 = repetisjonene følger MELODI (skala/akkord) */
} st_gesture;

typedef struct st_params {
  st_gesture g[ST_SLOTS];
  int quantize;             /* ST_Q_* (standard 1/16) */
  int rate_steps;           /* 1 = rampen hopper mellom rater på lista (musikalsk), 0 = glir jevnt (akselererer) */
  int pitch_steps;          /* 1 = tonehøyden står fast i hver repetisjon, avrundet til hele halvtoner (trapp) */
  double mix;               /* 0..1: andel gjentatt lyd mens en gest spiller (1 = bare repetisjonene) */
  double smooth_ms;         /* 0.5..20: crossfade ved hvert kutt og når gesten starter/slutter */
  double velocity;          /* 0..1: hvor mye anslagsstyrken (MIDI) demper repetisjonene. 0 = alltid fullt */
  double output_db;         /* -24..12 */
  int tempo_manual;         /* 0 = vertens tempo, 1 = manual_bpm */
  double manual_bpm;        /* 40..240 */
  int pattern_on;           /* patternet spiller når verten spiller (eller alltid uten vert-posisjon) */
  int pattern_slot;         /* 0..3: hvilken gest (A..D) patternet låner pitch/gate/filter/... fra */
  int steps[ST_STEPS];      /* 0 = av, ellers 1 + ST_RATE_* */
  int trigger;              /* STUTTER-knappen (automasjon): 1 = gesten trigger_slot spiller */
  int trigger_slot;         /* 0..3 */
  int bypass;
  /* 0.2.0 */
  int auto_mode;            /* ST_AUTO_* */
  int auto_slot;            /* 0..3: gesten auto spiller */
  double auto_amount;       /* 0..1: andel stavelser som stutterer (SYLLABLES), sjansen for en fill (BARS) */
  int auto_length;          /* ST_ALEN_*: hvor lenge hver stavelse stutterer */
  double auto_sens_db;      /* 3..24: hvor mye nivået må hoppe for å regnes som en ny stavelse (lavere = flere) */
  int auto_every;           /* ST_EVERY_* */
  int auto_fill;            /* ST_FILL_* */
  double chance[ST_STEPS];  /* 0..1 per pattern-steg (1 = alltid) */
  /* 0.3.0 */
  int mel_key;              /* 0..11 = C .. B */
  int mel_scale;            /* ST_SCALE_* */
  int mel_shape;            /* ST_MEL_* */
  int mel_range;            /* 2..8 toner før mønsteret starter på nytt */
  int mel_step;             /* 1..4 skalatrinn per repetisjon */
  double formant;           /* 0..1: 1 = stemmen beholder klangen når tonen flyttes, 0 = «chipmunk» */
  int capture;              /* CAPTURE: 1 = ta opp (frys) det som synges nå, fra siste QUANTIZE-linje */
  int play_frozen;          /* 1 = gestene spiller det frosne ordet i stedet for vokalen */
  double swing;             /* 0.5..0.75: annenhver repetisjon (og annethvert pattern-steg) kommer senere */
  double humanize;          /* 0..1: små tilfeldige forskjeller i tid, nivå og tonehøyde per repetisjon */
  double verb;              /* 0..1: romklang bare på repetisjonene */
  double verb_size;         /* 0..1 */
  double delay;             /* 0..1: ping-pong-delay bare på repetisjonene */
  int delay_time;           /* ST_DT_* */
  double delay_fb;          /* 0..0.9 */
} st_params;

typedef struct st_transport {
  int has_position;         /* 1 = verten melder posisjon (ppq) */
  int playing;              /* 1 = verten spiller */
  double bpm;               /* vertens tempo (<= 0 = ukjent) */
  double ppq;               /* posisjon i slag (kvartnoter) ved starten av neste st_process */
  double bar_beats;         /* slag per takt (4/4 = 4). <= 0 = 4 */
} st_transport;

typedef struct st_state {
  int active;               /* en gest spiller (eller toner ut) */
  int source;               /* ST_SRC_* */
  int slot;                 /* 0..3 (gest), -1 for rask repeat */
  int repeat;               /* repetisjonsnummer i gesten (0 = den levende første) */
  double period_beats;      /* repetisjonslengde nå, i slag */
  double progress;          /* 0..1 gjennom RAMP */
  double pitch_st;          /* tonehøyde nå */
  double beat;              /* posisjon i slag */
  double bpm;               /* tempo i bruk */
  int step;                 /* steg i patternet nå (0..15), -1 når patternet ikke går */
  int onsets;               /* stavelser funnet siden start (0.2.0, teller) */
  int reversed;             /* repetisjonen nå spilles baklengs */
  float in_db, out_db;      /* toppnivå siden forrige st_get_state */
  /* 0.3.0: for bølgeformen (posisjoner i samples siden start/reset) */
  double now_sample;        /* neste sample som spilles */
  double slice_start;       /* S: starten på stykket som gjentas */
  double slice_len;         /* lengden på det som høres av stykket (0 = ingen) */
  double rep_start;         /* starten på repetisjonen nå */
  double rep_len;           /* lengden på repetisjonen nå */
  int type;                 /* ST_TYPE_* for gesten nå */
  int frozen;               /* 1 = gesten spiller det frosne ordet */
  int capturing;            /* 1 = CAPTURE tar opp */
  double capture_start;     /* hvor opptaket startet */
  double frozen_start;      /* hvor det frosne ordet ble tatt opp */
  double frozen_len;        /* lengden (0 = ingenting frosset) */
  double mel_st;            /* MELODI-forskyvningen for repetisjonen nå (halvtoner) */
  double note;              /* tonen som ble funnet i stykket (MIDI, desimal), -1 = ukjent */
  double frozen_note;       /* tonen i det frosne ordet, -1 = ukjent */
} st_state;

typedef struct st_core st_core;

void st_default_params(st_params* p);
void st_default_gesture(st_gesture* g);

st_core* st_create(double sample_rate, int channels);   /* channels 1 eller 2. NULL ved feil */
void st_destroy(st_core* c);
void st_reset(st_core* c);                               /* glemmer opptak, gester og holdte taster */
void st_set_params(st_core* c, const st_params* p);
void st_set_transport(st_core* c, const st_transport* t);
void st_note_on(st_core* c, int note, int velocity);     /* taster utenfor kartet ignoreres */
void st_note_off(st_core* c, int note);
void st_all_notes_off(st_core* c);
void st_process(st_core* c, const float* const* in, float* const* out, int nframes);
int st_latency_samples(const st_core* c);                /* alltid 0 */
void st_get_state(st_core* c, st_state* s);              /* nullstiller toppnivåene */

/* hjelpere for vinduet og testene */
double st_rate_beats(int rate);                          /* lengde i slag (kvartnoter), 0 for ugyldig */
const char* st_rate_name(int rate);                      /* "1/16T" ... */
int st_key_role(int note, int* slot_or_rate);            /* 0 = ingen, ST_SRC_KEY (slot), ST_SRC_QUICK (rate) eller ST_SRC_CHOP (halvtoner) */
/* 0.3.0 */
double st_detect_pitch(const float* x, int n, double sample_rate);   /* grunntone i Hz (0 = ustemt). Allokerer ikke for n <= 8192 */
double st_melody_shift(const st_params* p, double note_midi, int repeat, unsigned* rng);  /* MELODI: halvtoner for repetisjon nr. repeat */
double st_delay_beats(int delay_time);
long long st_frozen_length(const st_core* c);                                     /* samples (0 = ingenting frosset) */
long long st_get_frozen(const st_core* c, float* left, float* right, long long maxn); /* kopierer det frosne ordet */
void st_set_frozen(st_core* c, const float* left, const float* right, long long n);  /* fra en lagret økt (right kan være NULL) */

#ifdef __cplusplus
}
#endif
#endif
