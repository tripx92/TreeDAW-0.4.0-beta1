#include "Engine.h"
#include "DSP.h"
#include <cstdio>
#include <cmath>
#include <memory>
#include <vector>
using namespace mdaw;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s line %d\n", #c, __LINE__); fails++; } } while (0)
int fails = 0;
static void findAudio(Engine& e, int& T, int& S) { T = S = -1; float o[32]; for (int t = 0; t < 8 && T < 0; t++) for (int s = 0; s < 8; s++) if (e.getClipInfo(t, s, o) && o[0] == 1) { T = t; S = s; break; } }
static double run(int shape, float depth, int sec, std::vector<float>* peaks = nullptr) {
    auto e = std::make_unique<Engine>(); e->buildDemo();
    int T = 10, S = 0;
    e->cmd(OP_TRK_CREATE, T, TT_AUDIO, -1, 0, 0);
    std::vector<float> loop(96000 * 2); unsigned r = 12345; for (size_t i = 0; i < loop.size(); i++) { r = r * 1664525u + 1013904223u; loop[i] = 0.5f * ((int)(r >> 9) / 4194304.f - 1.f); }
    { std::vector<float> o(512 * 2); e->process(o.data(), 512, nullptr, 0); }   // применить создание дорожки
    CHECK(e->setClipAudio(T, S, loop.data(), 96000, 2, 48000, 2.f));
    { std::vector<float> o(512 * 2); e->process(o.data(), 512, nullptr, 0); }
    e->cmd(OP_CLIP_SET, T, S, 18, (float)shape, 0); e->cmd(OP_CLIP_SET, T, S, 19, depth, 0);
    e->cmd(OP_PLAY, 0, 0, 0, 0, 0); e->cmd(OP_LAUNCH, T, S, 0, 0, 0);
    std::vector<float> out(512 * 2); double a = 0; long n = 0;
    for (int b = 0; b < sec * 48000 / 512; b++) { e->process(out.data(), 512, nullptr, 0); double pk = 0; for (float v : out) { a += v * v; n++; pk = std::max(pk, (double)std::fabs(v)); } if (peaks) peaks->push_back((float)pk); }
    return std::sqrt(a / n);
}
int main() {
    // 1. свойства функции огибающей
    for (int sh = 1; sh <= 5; sh++) for (double b = 0; b < 8; b += 0.013) for (float d : {0.f, 0.5f, 1.f}) {
        float g = clipEnvGain(sh, d, b, 8.0); CHECK(g >= 1.f - d - 1e-5f && g <= 1.f + 1e-5f); CHECK(std::isfinite(g));
    }
    CHECK(clipEnvGain(0, 1.f, 3.0, 8) == 1.f); CHECK(clipEnvGain(1, 0.f, 3.0, 8) == 1.f);
    CHECK(std::fabs(clipEnvGain(1, 1.f, 0.0, 8)) < 1e-6f); CHECK(std::fabs(clipEnvGain(1, 1.f, 8.0, 8) - 1.f) < 1e-6f);   // fade in
    CHECK(std::fabs(clipEnvGain(2, 1.f, 0.0, 8) - 1.f) < 1e-6f); CHECK(std::fabs(clipEnvGain(2, 1.f, 8.0, 8)) < 1e-6f);   // fade out
    CHECK(std::fabs(clipEnvGain(3, 1.f, 4.0, 8)) < 1e-6f);                                                                 // duck: провал на доле
    float prev = clipEnvGain(5, 1.f, 0, 8), maxStep = 0; for (double b = 0.001; b < 4; b += 0.001) { float g = clipEnvGain(5, 1.f, b, 8); maxStep = std::max(maxStep, std::fabs(g - prev)); prev = g; }
    CHECK(maxStep < 0.1f);   // gate без щелчков: нет скачков
    // 2. в движке
    double off = run(0, 1.f, 8), gate = run(5, 1.f, 8), tremolo = run(4, 1.f, 8), duck = run(3, 1.f, 8), fadeOut = run(2, 1.f, 8);
    printf("rms off=%.4f gate=%.4f trem=%.4f duck=%.4f fadeOut=%.4f\n", off, gate, tremolo, duck, fadeOut);
    CHECK(off > 0.001); CHECK(gate < off * 0.95); CHECK(tremolo < off * 0.95); CHECK(duck < off * 0.98); CHECK(fadeOut < off);
    double half = run(5, 0.5f, 8); CHECK(half > gate && half < off);   // глубина работает монотонно
    printf(fails ? "FAILED %d\n" : "ALL OK\n", fails);
    return fails != 0;
}
