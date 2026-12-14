/* SPDX-License-Identifier: GPL-3.0-only */
/* PROPHET: Melodee's Prophet-5 Rev 4 engine (Kerem Kilic / Ellic Studio, github.com/keremimo/melodee, a playable
 * prototype whose fidelity is not hardware-verified) as a fm1-dock module. The engine is Melodee's own file
 * (melodee/eng_prophet_test.c, taken by take.py): its fp32 voices with band-limited oscillators, Poly-Mod, the two
 * filter characters (SSI, Curtis) from a coefficient table, both ADSRs, the wheel LFO, Vintage, glide and unison; its
 * sample kernels in RAM (.ram_text), its native 133-byte patches. Under it, this file is what Melodee's track,
 * voice, allocator and second core give the engine (voice.c, engines.c, audio_worker.h in Melodee):
 *   - one part (track_t) with Melodee's voices (voice_t), a control block of 32 frames (CTL), vmod_t as voice.c
 *     fills it for an engine with its own envelopes (ownenv), the pitch bend smoothed as there;
 *   - the allocator: POLY (the same key reuses its voice, else the free voice nearest in pitch, else the oldest
 *     released, else the oldest held but the lowest), UNISON as Melodee's mono_play (the patch's count and detune,
 *     LOW or LAST priority, legato or retriggered by the patch), the sustain pedal;
 *   - the second core: Melodee's audio worker on the host's c1_run / c1_wait. The engine pairs its voices (one on
 *     core 1 while the next renders on core 0) and plays 8 voices while core 1 takes jobs, 5 (the Prophet's own)
 *     while it does not (being screened, failed, or a host without one).
 * The keys and MIDI come in from the main loop and are played at the start of the next render, in order.
 *
 * Patches: INIT (Melodee's) and eight made for this module. Sequential's factory programs, which Melodee carries
 * under Sequential's rights (no licence granted), are not in it: send your own copy of a Prophet-5/10 bank (native
 * single-program dumps, as Sequential's v1.03 .syx) with `tools/dock.py send FILE.syx`; it is kept in the module's
 * flash banks and its programs follow the module's own and yours.
 * Patches of your own: SAVE, PRESETS for USER 1..32, SAVE again keeps the patch as it plays in the module's first
 * bank; PRESETS lists them after the module's own.
 *
 *   PRESETS   the patch            SELECT    the page (MAIN, OSC A ... BEND: Melodee's tone pages)
 *   KNOB1..4  the page's controls  MIDI      notes, velocity, CC 1 wheel, 64 sustain, 74 cutoff, 71 resonance,
 *                                            73 attack, 72 release, 0 bank (x 128) + program change, bend,
 *                                            channel / key pressure */
#include "hb_stub.h"


static const hb_host_t *H;

/* ---- what Melodee's core.h, dsp.c and voice.c give the engine */
#define MELODEE_DUAL_CORE 1
#define P5_OVERSAMPLE 1
#define NPART 1u
#define NTRK 1u
#define NVOICE 8u                               /* = the engine's P5_POLY with the second core */
#define NPOLY 8                                 /* (Melodee's: unison's detune spread) */
#define VOICE_FS 24000                          /* (dsp.c: one voice's level) */
#define RES_OK() 1
#define NELEM(a) (sizeof(a) / sizeof((a)[0]))
#include "p5_tables.h"                          /* (take.py: FS, CTL, the pitch table, ENV_LIN, P5_*) */

enum { V_POLY, V_MONO, V_LEGATO, V_UNISON };   /* P_VOICE */
enum { F_INT, F_SEMI };
enum { P_VOICE, P_PRIO, P_ALLOC, P_DETUNE, P_RESERVED34, P_RESERVED36,
       P_E0, P_E1, P_E2, P_E3, P_E4, P_E5, P_E6, P_E7, P_COUNT };
typedef struct {
    const char *label;
    uint8_t fmt;
    int16_t min, max, def;
    const char *const *names;
    const char *unit;
} param_desc_t;
typedef struct {                                /* (Melodee's voice_t: what the engine reads of it) */
    uint8_t note, gate, active, mvel;
    int32_t pitch16, pitch_cur;                 /* 1/16 semitone (the engine glides itself) */
    int32_t fine;                               /* unison detune, 1/4096 */
    int32_t env_out;                            /* the last block's amplitude, Q15 */
    uint32_t ph[3];
    uint32_t age;
} voice_t;
typedef struct {
    uint32_t inc;
    int32_t pitch16;
    int32_t amp0, amp1;
    int32_t cutoff;
    int32_t shape;
    int32_t envq15;
    int32_t fine;
    int32_t plog;
} vmod_t;
typedef struct track {
    int16_t p[P_COUNT];
    voice_t *v;
    uint8_t mw, at;                             /* CC 1, pressure */
    int16_t bend_raw;                           /* -8192..8191 */
} track_t;
typedef struct { uint8_t env[4]; } preset_t;
typedef struct engine {
    const char *name;
    const char *page_title[2];
    param_desc_t edit[8];
    uint8_t npresets, poly, ownenv;
    uint8_t knob[4];
    void (*preset_make)(uint32_t k, preset_t *p, char *name);
    void (*note_on)(struct track *t, voice_t *v);
    void (*render)(struct track *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m);
    int (*done)(struct track *t, voice_t *v);
    void (*block)(struct track *t);
    uint32_t (*units)(const struct track *t);
    uint32_t (*cap)(const struct track *t);
    void (*legato)(struct track *t, voice_t *v);
    void (*post)(struct track *t, int32_t *out, uint32_t n, uint32_t nr);
} engine_t;

static voice_t vo[NVOICE];
static track_t trk[NTRK] = {{.v = vo}};
static uint8_t voice_was;                       /* what the voice a note starts did before: 0 free, 1 released, 2 held */
static uint8_t midi_verb[NTRK];                 /* (Melodee's MIDI release override: none) */

static inline __attribute__((always_inline)) int32_t clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
static inline __attribute__((always_inline)) uint32_t noise32(int32_t *st)   /* xorshift32 */
{
    uint32_t s = (uint32_t)*st;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    *st = (int32_t)s;
    return s;
}
#define tuned_pitch_inc pitch_inc               /* (A4 = 440 Hz) */
static inline uint32_t cents_inc(int32_t pitch16, int32_t ct, int32_t fine)
{
    int32_t d16 = ct * 16 / 100, rem = ct * 16 - d16 * 100;
    uint32_t inc = tuned_pitch_inc((uint32_t)clamp(pitch16 + d16, 0, 2047));
    return inc + (uint32_t)((int32_t)(inc >> 12) * (rem * 2367 / 16000 + fine));
}
static void str_cpy(char *d, const char *s, uint32_t max)
{
    uint32_t i = 0;
    while (s[i] && i + 1u < max) { d[i] = s[i]; i++; }
    d[i] = 0;
}
/* Melodee's batched renderer (audio_batch.h) is not used here */
#define audio_batch_active 0
#define AUDIO_BATCH_BYTES 256u
#define AP_PROPHET 0u
static inline void audio_batch_push(void (*k)(const void *, int32_t *), const void *d, uint32_t sz, int32_t *out,
                                    uint32_t n, uint32_t ap)
{
    (void)k; (void)d; (void)sz; (void)out; (void)n; (void)ap;
}

/* ---- Melodee's audio worker (audio_worker.h) on the host's second core (c1_run / c1_wait), from the render only.
 * audio_worker_online: core 1 took the last job offered (the engine then plays 8 voices and pairs them). Until it
 * does (the host is screening it, or it failed), a probe each render asks again; a job it does not finish in time
 * (c1_wait -1: the host holds core 1 from then on) is rendered on core 0, from where core 1 left it. */
typedef void (*audio_worker_fn)(void *);
static int audio_worker_online;
static uint8_t c1_have, c1_dead, aw_out;
static audio_worker_fn aw_fn;
static void *aw_ctx;
static uint32_t c1_jobs;
static void aw_job(uint32_t arg) { (void)arg; aw_fn(aw_ctx); }   /* on core 1 */
static void aw_nop(uint32_t arg) { (void)arg; }
static int audio_worker_submit(audio_worker_fn fn, void *ctx)
{
    if (!audio_worker_online || aw_out)
        return 0;
    aw_fn = fn;
    aw_ctx = ctx;
    if (!H->c1_run(aw_job, 0)) {
        audio_worker_online = 0;                /* (asked again next render) */
        return 0;
    }
    aw_out = 1;
    c1_jobs++;
    return 1;
}
static int audio_worker_join(void)
{
    if (!aw_out)
        return 1;
    aw_out = 0;
    if (H->c1_wait() != 0) {
        c1_dead = 1;
        audio_worker_online = 0;
        aw_fn(aw_ctx);
    }
    return 1;
}
static void c1_probe(void)
{
    if (!c1_have || c1_dead || audio_worker_online)
        return;
    if (H->c1_run(aw_nop, 0)) {
        if (H->c1_wait() == 0) audio_worker_online = 1;
        else c1_dead = 1;
    }
}


/* ---- Melodee's engine (take.py) */
static void p5_update_bend(track_t *t);
#include "eng_prophet_test.c"
#define ENG ENG_P5_TEST

static p5_part_t p5_state;                      /* (engines.c's p5_part: the part's state in its arena) */
static p5_part_t *p5_part(uint32_t part) { (void)part; return &p5_state; }

static int32_t bend_q8, bend_target;            /* the bend, Q8 semitones: smoothed as voice.c does */
static void p5_update_bend(track_t *t)          /* (voice.c's: the patch's own range, 1..12 semitones) */
{
    int32_t range = (clamp(p5_patch_of(t)->raw[P5_BEND], 0, 11) + 1) * 256;
    bend_target = t->bend_raw * range / (t->bend_raw < 0 ? 8192 : 8191);
}

/* ---- the voices (the audio interrupt's) */
static uint32_t vage;
static uint8_t key_held[128], key_sus[128], sustain;
static uint8_t mstack[16], nmono, mono_cur, mono_vel;
static volatile uint32_t voices_live;           /* for the screen */

static uint32_t seed = 0x1234567u;              /* (プラグイン用: 枠をつくり直すときに戻せるよう、関数の外に出した) */
static int unison(void) { return trk[0].p[P_VOICE] == V_UNISON; }

static void voice_start(voice_t *v, uint32_t note, uint32_t vel)   /* (voice.c's, for an engine with its own envelopes) */
{
    track_t *t = &trk[0];
    int sounding = v->active;
    voice_was = (uint8_t)(!v->active ? 0u : v->gate ? 2u : 1u);
    v->note = (uint8_t)note;
    v->gate = v->active = 1;
    v->age = ++vage;
    v->pitch16 = v->pitch_cur = (int32_t)note * 16;
    v->mvel = (uint8_t)vel;
    if (!sounding)
        v->env_out = 0;
    ENG.note_on(t, v);
}

static void poly_on(uint32_t note, uint32_t vel)   /* (voice.c voice_alloc, with P_ALLOC: the nearest free voice) */
{
    track_t *t = &trk[0];
    uint32_t i, np = ENG.cap(t), best = np, low = np;
    int32_t bd = 0x7FFFFFFF;
    if (np > NVOICE) np = NVOICE;
    for (i = 0; i < np; i++)
        if (vo[i].active && vo[i].note == note) {
            voice_start(&vo[i], note, vel);
            return;
        }
    for (i = 0; i < np; i++) {
        int32_t d = vo[i].pitch_cur - (int32_t)note * 16;
        if (vo[i].active)
            continue;
        d = d < 0 ? -d : d;
        if (!vo[i].pitch_cur)
            d = 0x7FFFFFF0;                     /* never played: last choice */
        if (d < bd) { bd = d; best = i; }
    }
    if (best == np) {
        for (i = 0; i < np; i++)                /* the lowest held note is kept */
            if (vo[i].gate && (low == np || vo[i].note < vo[low].note))
                low = i;
        for (i = 0; i < np; i++)                /* the oldest released */
            if (!vo[i].gate && (best == np || vo[i].age < vo[best].age))
                best = i;
        if (best == np)
            for (i = 0; i < np; i++)            /* the oldest held, not the bass */
                if (i != low && (best == np || vo[i].age < vo[best].age))
                    best = i;
    }
    voice_start(&vo[best == np ? 0 : best], note, vel);
}

/* UNISON: the patch's count of voices on one note, spread by its detune (voice.c mono_play) */
static void mono_play(uint32_t note, uint32_t vel, int retrig)
{
    track_t *t = &trk[0];
    uint32_t nv = ENG.cap(t), i;
    if (nv > NVOICE) nv = NVOICE;
    for (i = 0; i < nv; i++) {
        voice_t *v = &vo[i];
        int32_t k = 2 * (int32_t)i - (int32_t)(nv - 1u);
        if (nv > 1u && nv != NPOLY)
            k = k * (NPOLY - 1) / (int32_t)(nv - 1u);
        v->fine = nv > 1u ? k * t->p[P_DETUNE] * 56 / 889 : 0;
        if (retrig || !v->active || !v->gate) {
            if (i && !v->active) {              /* free-running oscillators: in phase they would stack */
                seed = seed * 1664525u + 1013904223u;
                v->ph[0] = seed;
                v->ph[1] = seed * 747796405u;
            }
            voice_start(v, note, vel);
        } else {                                /* legato: the new pitch, the same envelopes (or retriggered) */
            v->note = (uint8_t)note;
            v->pitch16 = v->pitch_cur = (int32_t)note * 16;
            v->mvel = (uint8_t)vel;
            ENG.legato(t, v);
        }
    }
    mono_cur = (uint8_t)note;
}
static uint32_t mono_pick(void)                 /* LOW (P_PRIO 1) or LAST */
{
    uint32_t i, n = mstack[nmono - 1u];
    if (trk[0].p[P_PRIO] == 1)
        for (i = 0; i < nmono; i++)
            if (mstack[i] < n) n = mstack[i];
    return n;
}
static void mono_drop(uint32_t note)
{
    uint32_t i, j;
    for (i = j = 0; i < nmono; i++)
        if (mstack[i] != note) mstack[j++] = mstack[i];
    nmono = (uint8_t)j;
}

static void gates_off(void)
{
    uint32_t i;
    for (i = 0; i < NVOICE; i++)
        vo[i].gate = 0;
    nmono = 0;
    memset(key_sus, 0, sizeof key_sus);
}

static void note_release(uint32_t key)
{
    uint32_t i;
    if (unison()) {
        uint32_t was = nmono;
        mono_drop(key);
        if (!nmono) {
            if (was) for (i = 0; i < NVOICE; i++) vo[i].gate = 0;
        } else if (mono_pick() != mono_cur) {
            mono_play(mono_pick(), mono_vel, 0);
        }
        return;
    }
    for (i = 0; i < NVOICE; i++)
        if (vo[i].gate && vo[i].note == key)
            vo[i].gate = 0;
}
static void key_on(uint32_t key, uint32_t vel)
{
    key_held[key] = 1;
    key_sus[key] = 0;
    if (unison()) {
        int first = !nmono;
        mono_drop(key);
        if (nmono < sizeof mstack) mstack[nmono++] = (uint8_t)key;
        mono_vel = (uint8_t)vel;
        if (first || mono_pick() != mono_cur)
            mono_play(mono_pick(), vel, first);
        return;
    }
    poly_on(key, vel);
}
static void key_off(uint32_t key)
{
    key_held[key] = 0;
    if (sustain) { key_sus[key] = 1; return; }
    note_release(key);
}

/* ---- from the main loop to the audio interrupt: events, played in order at the next render */
enum { EV_ON, EV_OFF, EV_CC, EV_BEND, EV_AT, EV_EDIT, EV_PATCH, EV_PANIC };
typedef struct { uint8_t type, a, b, c; } ev_t;
#define EVQ 128u
static ev_t evq[EVQ];
static volatile uint32_t ev_w, ev_r;
static p5_patch_t stage;                        /* EV_PATCH's patch (the main loop writes it only while none is pending) */
static volatile uint8_t stage_pending;

static void ev_put(uint32_t type, uint32_t a, uint32_t b)
{
    uint32_t w = ev_w;
    if (w - ev_r >= EVQ)
        return;
    evq[w % EVQ].type = (uint8_t)type;
    evq[w % EVQ].a = (uint8_t)a;
    evq[w % EVQ].b = (uint8_t)b;
    __asm__ volatile("" ::: "memory");
    ev_w = w + 1u;
}

static int voice_param(uint32_t id) { return id == P5_UNISON || id == P5_UNISON_COUNT || id == P5_UNISON_DETUNE || id == P5_RETRIGGER; }

static void ev_play(const ev_t *e)
{
    track_t *t = &trk[0];
    uint32_t k;
    switch (e->type) {
    case EV_ON: key_on(e->a & 127u, e->b ? e->b : 1u); break;
    case EV_OFF: key_off(e->a & 127u); break;
    case EV_CC:
        if (e->a == 1u) t->mw = e->b;
        else if (e->a == 64u) {
            sustain = e->b >= 64u;
            if (!sustain)
                for (k = 0; k < 128u; k++)
                    if (key_sus[k]) { key_sus[k] = 0; if (!key_held[k]) note_release(k); }
        } else if (e->a == 120u || e->a == 123u) {
            gates_off();
        }
        break;
    case EV_BEND: t->bend_raw = (int16_t)((int32_t)(e->a | e->b << 7) - 8192); break;
    case EV_AT: t->at = e->a; break;
    case EV_EDIT: {
        int was = unison();
        p5_patch[0].raw[e->a] = e->b;
        if (voice_param(e->a)) {
            p5_track_accept(t);
            if (was != unison()) gates_off();
        }
        break;
    }
    case EV_PATCH:
        p5_patch[0] = stage;
        p5_ready[0] = 1;
        stage_pending = 0;
        p5_track_accept(t);
        gates_off();
        break;
    case EV_PANIC: gates_off(); t->mw = t->at = 0; t->bend_raw = 0; sustain = 0; break;
    }
}

/* ---- the sound: control blocks of CTL frames, as Melodee's voice.c renders a part */
static int32_t mono_buf[CTL];

#define LIM_T 26000                             /* Melodee mix.c: -2 dBFS, only overs */
static int32_t lim_env = LIM_T;                 /* its envelope */

static void part_block(int32_t *out, uint32_t n)
{
    track_t *t = &trk[0];
    uint32_t i, nr = 0, live = 0;
    int32_t d = bend_target - bend_q8, bend16, bend_fine;
    bend_q8 += d > 0 ? (d < 4 ? d : (d + 3) / 4) : (d > -4 ? d : (d - 3) / 4);
    for (i = 0; i < n; i++)
        mono_buf[i] = 0;
    ENG.block(t);
    for (i = 0; i < NVOICE; i++)
        live |= vo[i].active;
    if (!live) {
        ENG.post(t, mono_buf, n, 0);
        return;
    }
    bend16 = bend_q8 >= 0 ? bend_q8 / 16 : -((-bend_q8 + 15) / 16);
    bend_fine = (bend_q8 - bend16 * 16) * 2367 / 2560;
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &vo[i];
        vmod_t m;
        int32_t amp = 32767;
        if (!v->active)
            continue;
        if (ENG.done(t, v) || (i >= 5u && !audio_worker_online)) {   /* its envelopes ended, or a voice past the
                                                 * Prophet's five without core 1 (it was lost): one more block, faded */
            v->active = v->gate = 0;
            amp = 0;
        }
        m.amp0 = v->env_out;
        m.amp1 = amp;
        v->env_out = amp;
        m.envq15 = 0;
        m.pitch16 = clamp(v->pitch_cur + bend16, 0, 2047);
        m.inc = pitch_inc((uint32_t)m.pitch16);
        m.fine = v->fine + bend_fine;
        if (m.fine)
            m.inc += (uint32_t)((int32_t)(m.inc >> 12) * m.fine);
        m.cutoff = 0;
        m.shape = 64 << 8;
        m.plog = 0;
        ENG.render(t, v, mono_buf, n, &m);
        nr++;
    }
    ENG.post(t, mono_buf, n, nr);
    /* Melodee's own mix (mix.c), which this module stands in for: the part at its default level (P_LEVEL 104, -4 dB),
     * then the master's limiter (master_out: above LIM_T 26000, -2 dBFS, an envelope that rises fast and falls slowly,
     * so a chord turns the whole down instead of its peaks being cut) and its soft clip (dsp.c softclip: tanh(x / 32768)
     * x 32767, from take.py's P5_TANH, Melodee's own formula; at most 31588). A voice peaks at up to +-48000 (2 x
     * VOICE_FS; the nine programs here near 20000); a chord sums far above Q15, where a 4:1 knee here bent each peak
     * and cut at full scale */
    for (i = 0; i < n; i++) {
        int32_t s = (mono_buf[i] >> 2) * 2584 >> 10, a = s < 0 ? -s : s;    /* -4 dB (Melodee's LEVEL_Q12[104]) */
        if (a > lim_env)
            lim_env += (a - lim_env) >> 2;
        else if (lim_env > LIM_T)
            lim_env -= ((lim_env - LIM_T) >> 12) + 1;
        if (lim_env > LIM_T) {
            int32_t g = (int32_t)(((uint32_t)LIM_T << 15) / (uint32_t)lim_env);   /* < 32768 */
            s = ((s >> 4) * g) >> 11;                    /* >> 4 first: |s| may be far above Q15 */
            a = s < 0 ? -s : s;
        }
        {
            uint32_t k = (uint32_t)a >> 8;
            float y = k >= 256u ? P5_TANH[256]
                                : P5_TANH[k] + (P5_TANH[k + 1u] - P5_TANH[k]) * (float)(a & 255) * (1.0f / 256.0f);
            a = (int32_t)(y * 32767.0f);
            s = s < 0 ? -a : a;
        }
        out[2u * i] += s;
        out[2u * i + 1u] += s;
    }
}

static void render(int32_t *out, uint32_t n)
{
    uint32_t r = ev_r, i, live = 0;
    while (r != ev_w) {
        ev_play(&evq[r % EVQ]);
        r++;
    }
    ev_r = r;
    c1_probe();
    for (i = 0; i < n; i += CTL)
        part_block(out + 2u * i, n - i < CTL ? n - i : CTL);
    for (i = 0; i < NVOICE; i++)
        live += vo[i].active;
    voices_live = live;
}
