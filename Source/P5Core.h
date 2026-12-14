/* 本物のC言語エンジン（Melodee + fm1-dock）の入口。
 * Cのエンジンは「static変数だらけで1個しか動かせない」ので、同じコードを16回別々にコンパイルして
 * （P5SLOT=0..15）、プラグイン1つにつき1つの「枠」を割り当てる。DAWで同時に16個まで立ち上げられる。 */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define P5_SLOT_LIST(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15)
#define P5_DECL(k) \
  void p5s##k##_init(int poly8); void p5s##k##_set_poly(int poly8); void p5s##k##_ev(int type, int a, int b); \
  int  p5s##k##_patch(const uint8_t* frame, int n); void p5s##k##_render(int32_t* stereo, uint32_t n);
P5_SLOT_LIST(P5_DECL)
enum { P5EV_ON, P5EV_OFF, P5EV_CC, P5EV_BEND, P5EV_AT, P5EV_EDIT, P5EV_PATCH, P5EV_PANIC };
#ifdef __cplusplus
}
#endif
