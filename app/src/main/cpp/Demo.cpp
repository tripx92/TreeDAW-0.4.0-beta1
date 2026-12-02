// Demo.cpp - встроенный демо-сет "Rest of" (приветствие): 175 BPM, F minor, прогрессия Fm - Db - Ab - Eb (i-VI-III-VII).
// Драматургия повторяет структуру референс-трека: интро -> нарастание -> дроп -> брейк -> дроп 2 -> аутро.
// Всё синтезируется в памяти: MIDI-клипы встроенных инструментов + аудио-райзер (шум с растущим фильтром).
#include "Engine.h"

namespace mdaw {

namespace {
using V = std::vector<float>;
constexpr double DEMO_BPM = 175.0;
constexpr int BAR16 = 16;   // длина клипа в долях (4 такта)

inline int beatFrames(double beats) { return (int)std::lround(beats * SR * 60.0 / DEMO_BPM); }

struct N { V d; void add(float st, float len, int p, int vel) { d.insert(d.end(), {st, len, (float)p, (float)vel}); } };

// F minor: корни аккордов по тактам (Fm, Db, Ab, Eb)
constexpr int ROOT[4] = {41, 37, 44, 39};                                                                   // F2 Db2 Ab2 Eb2 (бас)
constexpr int CHORD[4][4] = {{53, 56, 60, 65}, {49, 53, 56, 61}, {56, 60, 63, 68}, {51, 55, 58, 63}};      // Fm | Db | Ab | Eb

void notes(Engine& e, int t, int s, const N& n) { e.setClipNotes(t, s, n.d.data(), (int)n.d.size() / 4, (float)BAR16); }

// ---- ударные: 2-step drum&bass на 175. variant: 0 нарастание, 1 основной дроп, 2 дроп 2 (с филлами)
N drums(int variant) {
    N n;
    for (int bar = 0; bar < 4; bar++) {
        float b = bar * 4.f; bool last = bar == 3;
        if (variant >= 1) { n.add(b, 0.25f, 36, 118); n.add(b + 2.5f, 0.25f, 36, 108); if (variant == 2 && (bar & 1)) n.add(b + 1.75f, 0.25f, 36, 90); }
        else if (bar % 2 == 0) n.add(b, 0.25f, 36, 100);
        if (variant >= 1 && !(variant == 2 && last)) { n.add(b + 1.f, 0.25f, 38, 120); n.add(b + 3.f, 0.25f, 38, 122); n.add(b + 1.75f, 0.1f, 38, 45); n.add(b + 3.5f, 0.1f, 38, 50); }
        for (int k = 0; k < 8; k++) n.add(b + k * 0.5f, 0.1f, 42, (k & 1) ? 62 : 84);
        if (variant >= 1) { n.add(b + 1.5f, 0.2f, 43, 70); n.add(b + 3.75f, 0.2f, 43, 66); }
        if (last && variant == 0) for (int q = 0; q < 8; q++) n.add(b + 2.f + q * 0.25f, 0.2f, 38, 50 + q * 9);          // рулад к дропу
        if (last && variant == 2) for (int q = 0; q < 8; q++) { n.add(b + 2.f + q * 0.25f, 0.2f, 38, 70 + q * 7); if (q % 2 == 0) n.add(b + 2.f + q * 0.25f, 0.2f, 36, 90); }
    }
    return n;
}
// ---- бас: редкий (дроп 1) и катящийся 16-й (дроп 2)
N bass(bool rolling) {
    N n;
    for (int bar = 0; bar < 4; bar++) {
        float b = bar * 4.f; int r = ROOT[bar];
        if (!rolling) { n.add(b, 0.75f, r, 118); n.add(b + 1.5f, 0.25f, r + 12, 100); n.add(b + 2.5f, 0.75f, r, 118); n.add(b + 3.5f, 0.25f, r + 7, 96); }
        else for (int k = 0; k < 16; k++) { int p = r + ((k % 8 == 6) ? 12 : (k % 4 == 3) ? 7 : 0); n.add(b + k * 0.25f, 0.2f, p, (k % 4 == 0) ? 120 : 92); }
    }
    return n;
}
// ---- лид: мотив на 4 такта, F minor
N lead(bool sparse) {
    N n;
    struct H { float st, len; int p; };
    static const H hook[] = {{0, .75f, 72}, {.75f, .75f, 68}, {1.5f, .5f, 65}, {2, .5f, 68}, {2.5f, 1.5f, 72},
                             {4, .75f, 73}, {4.75f, .75f, 68}, {5.5f, .5f, 65}, {6, .5f, 68}, {6.5f, 1.5f, 73},
                             {8, .75f, 72}, {8.75f, .75f, 68}, {9.5f, .5f, 63}, {10, .5f, 68}, {10.5f, 1.5f, 75},
                             {12, .75f, 70}, {12.75f, .75f, 67}, {13.5f, .5f, 63}, {14, .5f, 67}, {14.5f, .75f, 70}, {15.25f, .5f, 67}};
    if (sparse) { n.add(0, 3.5f, 72, 100); n.add(4, 3.5f, 73, 100); n.add(8, 3.5f, 75, 100); n.add(12, 3.5f, 70, 100); }   // брейк: длинные ноты
    else for (const H& h : hook) n.add(h.st, h.len, h.p, 105);
    return n;
}
N pad(int oct) {
    N n; for (int bar = 0; bar < 4; bar++) for (int i = 0; i < 4; i++) n.add(bar * 4.f, 4.f, CHORD[bar][i] + oct, 78); return n;
}
N arp(bool dense) {   // Pluck: арпеджио аккордов
    N n; for (int bar = 0; bar < 4; bar++) for (int k = 0; k < (dense ? 16 : 8); k++) {
        static const int order[8] = {0, 1, 2, 3, 2, 1, 3, 2}; float st = bar * 4.f + k * (dense ? 0.25f : 0.5f);
        n.add(st, dense ? 0.2f : 0.4f, CHORD[bar][order[k % 8]] + 12, (k % 4 == 0) ? 100 : 72);
    } return n;
}

// ---- аудио-райзер: фильтрованный шум и глиссандо вверх на 16 долей
void riser(V& l, V& r, bool reverse) {
    int n = beatFrames(BAR16); l.assign(n, 0.f); r.assign(n, 0.f); Rng rng; rng.seed(77); Biquad bp, bq; float ph = 0.f;
    for (int i = 0; i < n; i++) {
        float x = (float)i / n, t = x * x;
        if ((i & 31) == 0) { float f = 250.f * std::pow(32.f, t); bp.set(BQ_BP, f, 1.4f); bq.set(BQ_BP, f * 1.07f, 1.4f); }
        float f0 = 180.f * std::pow(8.f, x); ph += f0 / SR; if (ph >= 1.f) ph -= 1.f;
        float amp = 0.05f + 0.95f * t;
        l[i] = (bp.proc(rng.next()) * 0.9f + std::sin(TWO_PI_F * ph) * 0.2f * x) * amp;
        r[i] = bq.proc(rng.next()) * amp * 0.9f;
    }
    float m = 1e-6f; for (int i = 0; i < n; i++) m = std::max(m, std::max(std::fabs(l[i]), std::fabs(r[i])));
    for (int i = 0; i < n; i++) { l[i] *= 0.6f / m; r[i] *= 0.6f / m; }
    for (int i = 0; i < 64 && i < n; i++) { float g = (float)i / 64.f; l[i] *= g; r[i] *= g; l[n - 1 - i] *= g; r[n - 1 - i] *= g; }   // без щелчков
    if (reverse) { std::reverse(l.begin(), l.end()); std::reverse(r.begin(), r.end()); }
}
void putStereo(Engine& e, int t, int s, const V& l, const V& r) {
    int n = (int)l.size(); std::vector<float> il((size_t)n * 2);
    for (int i = 0; i < n; i++) { il[(size_t)i * 2] = l[i]; il[(size_t)i * 2 + 1] = r[i]; }
    e.setClipAudio(t, s, il.data(), n, 2, SR, (float)BAR16 / 4.f);
}
}  // namespace

void Engine::buildDemo() {
    // треки: 0 Drums, 1 Bass, 2 Lead, 3 Pad, 4 Arp (инструменты), 5 Riser (аудио)
    for (int t = 0; t < 5; t++) cmd(OP_TRK_CREATE, t, TT_INST, -1, 0, 0);
    cmd(OP_TRK_CREATE, 5, TT_AUDIO, -1, 0, 0);
    setInstrument(0, 4);   // DrumKit
    setInstrument(1, 1);   // SubSynth - бас
    setInstrument(2, 0);   // SubSynth - лид
    setInstrument(3, 2);   // SubSynth (wavetable) - пэд
    setInstrument(4, 6);   // Pluck
    cmd(OP_INST_SET, 1, 7, 0, 0.42f, 0); cmd(OP_INST_SET, 1, 15, 0, 1.f, 0);                                       // бас: cutoff, volume
    cmd(OP_INST_SET, 2, 5, 0, 0.55f, 0); cmd(OP_INST_SET, 2, 6, 0, 0.6f, 0); cmd(OP_INST_SET, 2, 7, 0, 0.7f, 0); cmd(OP_INST_SET, 2, 15, 0, 0.85f, 0);   // лид: unison, spread, cutoff, volume
    cmd(OP_INST_SET, 3, 10, 0, 0.35f, 0); cmd(OP_INST_SET, 3, 13, 0, 0.6f, 0); cmd(OP_INST_SET, 3, 15, 0, 1.f, 0); cmd(OP_INST_SET, 4, 4, 0, 0.8f, 0);                                     // пэд: медленная атака и релиз
    // ---- клипы по сценам: 0 Intro, 1 Build, 2 Drop, 3 Break, 4 Drop 2, 5 Outro
    for (int s = 0; s < 6; s++) notes(*this, 3, s, pad(s == 3 ? 12 : 0));
    notes(*this, 4, 0, arp(false)); notes(*this, 4, 1, arp(true)); notes(*this, 4, 2, arp(false)); notes(*this, 4, 4, arp(true)); notes(*this, 4, 5, arp(false));
    notes(*this, 0, 1, drums(0)); notes(*this, 0, 2, drums(1)); notes(*this, 0, 4, drums(2));
    notes(*this, 1, 2, bass(false)); notes(*this, 1, 4, bass(true));
    notes(*this, 2, 2, lead(false)); notes(*this, 2, 3, lead(true)); notes(*this, 2, 4, lead(false));
    { V l, r; riser(l, r, false); putStereo(*this, 5, 1, l, r); V l2, r2; riser(l2, r2, true); putStereo(*this, 5, 3, l2, r2); }
    // ---- эффекты и посылы
    setEffect(1, 0, 0); cmd(OP_FX_SET, 1, 0, 0, 0.62f, 0);                                                          // бас: фильтр
    cmd(OP_MOD_SET, 1, 0, 0, 1, 0); cmd(OP_MOD_SET, 1, 0, 1, 0.3f, 0); cmd(OP_MOD_SET, 1, 0, 3, 1, 0);
    cmd(OP_ROUTE_SET, 1, 0, 0 | (6 << 2) | (0 << 5) | (0 << 7), 0.28f, 0);                                          // LFO -> cutoff
    setEffect(3, 0, 5); setEffect(3, 1, 12); cmd(OP_FX_SET, 3, 1, 1, 0.35f, 0);                                     // пэд
    cmd(OP_TRK_SET, 2, 2, 0, 0.3f, 0); cmd(OP_TRK_SET, 2, 3, 0, 0.25f, 0);                                          // лид: Send A (reverb), Send B (delay)
    cmd(OP_TRK_SET, 3, 2, 0, 0.35f, 0); cmd(OP_TRK_SET, 4, 3, 0, 0.35f, 0); cmd(OP_TRK_SET, 5, 2, 0, 0.3f, 0);
    cmd(OP_TRK_SET, 0, 0, 0, 0.67f, 0); cmd(OP_TRK_SET, 1, 0, 0, 0.9f, 0); cmd(OP_TRK_SET, 2, 0, 0, 0.75f, 0);   // фейдеры: ударные тише, остальное подтянуто
    cmd(OP_TRK_SET, 3, 0, 0, 0.72f, 0); cmd(OP_TRK_SET, 4, 0, 0, 0.75f, 0); cmd(OP_TRK_SET, 5, 0, 0, 0.75f, 0);
    cmd(OP_BPM, 0, 0, 0, (float)DEMO_BPM, 0);
    sceneCount = 6;
    // Next/Follow Action: Pad на сцене Intro переходит дальше после 2 проходов (демо механики Follow Action)
    cmd(OP_CLIP_SET, 3, 0, 9, (float)ACT_NEXT, 0); cmd(OP_CLIP_SET, 3, 0, 12, 2.f, 0);
}

}  // namespace mdaw
