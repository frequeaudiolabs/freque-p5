/* fm1-dock の hb_module.h の代わり。プラグインでは「2つめのコア」を同じスレッドで実行するだけ */
#pragma once
#include <stdint.h>
#include <string.h>
typedef struct hb_host { int (*c1_run)(void (*fn)(uint32_t), uint32_t arg); int (*c1_wait)(void); } hb_host_t;
