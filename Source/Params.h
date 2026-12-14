// プラグインのつまみ（= Prophet-5の音色データの項目）の一覧。順番と番号は Melodee の prophet_patch.c と同じ。
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Syx.h"
namespace p5 {
enum Kind { kInt, kBool, kChoice };
struct PDef { int idx; const char* id; Kind kind; int max; const char* group; };
inline const std::vector<PDef>& defs() {
    static const std::vector<PDef> d = {
        {0,"FREQ_A",kInt,127,"OSC A"},{3,"SAW_A",kBool,1,"OSC A"},{4,"PULSE_A",kBool,1,"OSC A"},{8,"PW_A",kInt,127,"OSC A"},
        {1,"FREQ_B",kInt,127,"OSC B"},{2,"FINE_B",kInt,127,"OSC B"},{9,"PW_B",kInt,127,"OSC B"},{5,"SAW_B",kBool,1,"OSC B"},{6,"TRI_B",kBool,1,"OSC B"},
        {7,"PULSE_B",kBool,1,"OSC B"},{10,"SYNC",kBool,1,"OSC B"},{11,"LOW_B",kBool,1,"OSC B"},{12,"KEY_B",kBool,1,"OSC B"},
        {14,"LEVEL_A",kInt,127,"MIXER"},{15,"LEVEL_B",kInt,127,"MIXER"},{16,"NOISE",kInt,127,"MIXER"},
        {17,"CUTOFF",kInt,127,"FILTER"},{18,"RESONANCE",kInt,127,"FILTER"},{40,"ENV_FILTER",kInt,127,"FILTER"},{19,"KEY_FILTER",kChoice,2,"FILTER"},{20,"FILTER_REV",kChoice,1,"FILTER"},
        {43,"ATTACK_FILTER",kInt,127,"FILTER ENV"},{45,"DECAY_FILTER",kInt,127,"FILTER ENV"},{47,"SUSTAIN_FILTER",kInt,127,"FILTER ENV"},{49,"RELEASE_FILTER",kInt,127,"FILTER ENV"},
        {44,"ATTACK_AMP",kInt,127,"AMP ENV"},{46,"DECAY_AMP",kInt,127,"AMP ENV"},{48,"SUSTAIN_AMP",kInt,127,"AMP ENV"},{50,"RELEASE_AMP",kInt,127,"AMP ENV"},{51,"RELEASE_ON",kBool,1,"AMP ENV"},
        {32,"POLY_ENV",kInt,127,"POLY-MOD"},{33,"POLY_B",kInt,127,"POLY-MOD"},{34,"POLY_FREQ",kBool,1,"POLY-MOD"},{35,"POLY_PW",kBool,1,"POLY-MOD"},{36,"POLY_FILTER",kBool,1,"POLY-MOD"},
        {21,"LFO_RATE",kInt,127,"LFO / WHEEL"},{23,"LFO_SAW",kBool,1,"LFO / WHEEL"},{24,"LFO_TRI",kBool,1,"LFO / WHEEL"},{25,"LFO_PULSE",kBool,1,"LFO / WHEEL"},{22,"LFO_INITIAL",kInt,127,"LFO / WHEEL"},
        {26,"WHEEL_MIX",kInt,127,"LFO / WHEEL"},{27,"WHEEL_FREQ_A",kBool,1,"LFO / WHEEL"},{28,"WHEEL_FREQ_B",kBool,1,"LFO / WHEEL"},{29,"WHEEL_PW_A",kBool,1,"LFO / WHEEL"},
        {30,"WHEEL_PW_B",kBool,1,"LFO / WHEEL"},{31,"WHEEL_FILTER",kBool,1,"LFO / WHEEL"},
        {13,"GLIDE",kInt,127,"PERFORMANCE"},{37,"VINTAGE",kInt,127,"PERFORMANCE"},{41,"VEL_FILTER",kBool,1,"PERFORMANCE"},{42,"VEL_AMP",kBool,1,"PERFORMANCE"},
        {38,"PRESS_FILTER",kBool,1,"PERFORMANCE"},{39,"PRESS_LFO",kBool,1,"PERFORMANCE"},{86,"BEND",kInt,11,"PERFORMANCE"},
        {52,"UNISON",kBool,1,"UNISON"},{53,"UNISON_COUNT",kInt,8,"UNISON"},{54,"UNISON_DETUNE",kInt,7,"UNISON"},{87,"RETRIGGER",kChoice,3,"UNISON"},
    };
    return d;
}
inline juce::StringArray choicesFor(const juce::String& id) {
    if (id == "KEY_FILTER") return { "OFF", "HALF", "FULL" };
    if (id == "FILTER_REV") return { "SSI (Rev1/2)", "CURTIS (Rev3/4)" };
    return { "LOW", "LOW RETRIG", "LAST", "LAST RETRIG" };
}
inline Patch initPatch() {                       // Melodee の INIT（prophet_patch.c の p5_patch_init と同じ）
    Patch p; auto& r = p.raw; p.command = 3;
    r[0] = r[1] = 24; r[3] = r[12] = 1; r[8] = r[9] = 64; r[14] = r[17] = 127; r[20] = 1; r[45] = r[46] = 60; r[47] = r[48] = 127;
    r[49] = r[50] = 35; r[51] = 1; r[53] = 5; p.setName("INIT PROPHET"); return p;
}
}  // namespace p5
