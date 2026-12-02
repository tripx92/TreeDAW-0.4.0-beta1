#include "Engine.h"
#include "DSP.h"
#include <cstdio>
#include <cmath>
#include <memory>
#include <vector>
using namespace mdaw;
int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s line %d\n", #c, __LINE__); fails++; } } while (0)
int main() {
    float rmsScene[6]; float pkAll = 0;
    for (int s = 0; s < 6; s++) {
        auto e = std::make_unique<Engine>(); e->buildDemo();
        std::vector<float> o(512 * 2); e->process(o.data(), 512, nullptr, 0);   // применить команды
        float pc[64]; e->getProjectCfg(pc); if (s == 0) { printf("bpm=%.2f scenes=%d\n", pc[0], (int)pc[17]); CHECK(std::fabs(pc[0] - 175.f) < 0.01f); CHECK((int)pc[17] == 6); }
        e->cmd(OP_PLAY, 0, 0, 0, 0, 0); e->cmd(OP_LAUNCH_SCENE, s, 0, 0, 0, 0);
        double a = 0; long n = 0; bool bad = false; int secs = 12;
        for (int b = 0; b < secs * 48000 / 512; b++) { e->process(o.data(), 512, nullptr, 0); for (float v : o) { if (!std::isfinite(v)) bad = true; if (b > 100) { a += v * v; n++; pkAll = std::max(pkAll, std::fabs(v)); } } }
        rmsScene[s] = (float)std::sqrt(a / std::max(1L, n)); CHECK(!bad);
        printf("scene %d rms=%.4f\n", s, rmsScene[s]);
        CHECK(rmsScene[s] > 0.004f);
    }
    CHECK(rmsScene[2] > rmsScene[0] * 1.5f);   // дроп заметно плотнее интро
    CHECK(rmsScene[4] > rmsScene[3]);          // дроп 2 плотнее брейка
    CHECK(rmsScene[1] > rmsScene[0]);          // нарастание громче интро
    CHECK(pkAll <= 1.0001f); printf("peak=%.3f\n", pkAll);
    // клипы: типы
    auto e = std::make_unique<Engine>(); e->buildDemo(); std::vector<float> o(1024); e->process(o.data(), 512, nullptr, 0);
    float c[32]; CHECK(e->getClipInfo(5, 1, c) && c[0] == 1); CHECK(e->getClipInfo(2, 2, c) && c[0] == 2); CHECK(c[1] == 16.f);
    CHECK(e->getClipInfo(0, 0, c) && c[0] == 0);   // интро без ударных
    printf(fails ? "FAILED %d\n" : "ALL OK\n", fails); return fails != 0;
}
