/* 枠(P5SLOT)ごとにコンパイルされる、Cエンジンの包み。中身は fm1-dock の prophet_module.c（GPL-3.0）。 */
#ifndef P5SLOT
#define P5SLOT 0
#endif
#include "p5core_body.c"
#include "P5Core.h"
#define P5CAT2(a, b) a##b
#define P5CAT(a, b) P5CAT2(a, b)
#define EXPORT(n) P5CAT(P5CAT(p5s, P5SLOT), P5CAT(_, n))
static int run_inline(void (*fn)(uint32_t), uint32_t a) { fn(a); return 1; }   /* 2コア目の仕事を、その場で実行 */
static int wait_ok(void) { return 0; }
static hb_host_t HH = { run_inline, wait_ok };

/* 枠を使い始めるとき、前の持ち主の状態（鳴りっぱなしの声など）を全部ゼロに戻す */
static void reset_all(void)
{
    voice_t *keep = trk[0].v;
    aw_out = c1_dead = c1_have = mono_cur = mono_vel = nmono = stage_pending = sustain = voice_was = 0;
    audio_worker_online = 0; c1_jobs = 0; bend_q8 = bend_target = 0; ev_r = ev_w = 0; lim_env = LIM_T; p5_pairs = 0; p5_pending = 0;
    p5_pending_out = 0; vage = 0; voices_live = 0; seed = 0x1234567u; aw_fn = 0; aw_ctx = 0;
    memset(mstack, 0, sizeof mstack); memset(key_held, 0, sizeof key_held); memset(key_sus, 0, sizeof key_sus);
    memset(mono_buf, 0, sizeof mono_buf); memset(p5_patch, 0, sizeof p5_patch); memset(p5_ready, 0, sizeof p5_ready);
    memset(&stage, 0, sizeof stage); memset(vo, 0, sizeof vo); memset(&p5_job, 0, sizeof p5_job); memset(evq, 0, sizeof evq);
    memset(&p5_state, 0, sizeof p5_state); memset(&trk[0], 0, sizeof trk[0]); trk[0].v = keep;
}
void EXPORT(init)(int poly8)
{
    reset_all();
    H = &HH; c1_have = poly8 ? 1 : 0;
    p5_patch_init(&p5_patch[0]); p5_ready[0] = 1; p5_track_accept(&trk[0]);
    ev_put(EV_PANIC, 0, 0);
}
void EXPORT(set_poly)(int poly8) { c1_have = poly8 ? 1 : 0; if (!poly8) audio_worker_online = 0; }
void EXPORT(ev)(int type, int a, int b) { ev_put((uint32_t)type, (uint32_t)a, (uint32_t)b); }
int EXPORT(patch)(const uint8_t* frame, int n)
{
    p5_patch_t p;
    if (!p5_patch_decode(&p, frame, (uint32_t)n)) return 0;
    stage = p; stage_pending = 1; ev_put(EV_PATCH, 0, 0); return 1;
}
void EXPORT(render)(int32_t* stereo, uint32_t n)
{
    memset(stereo, 0, sizeof(int32_t) * 2u * n);
    render(stereo, n);
}
