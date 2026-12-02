// DSP.h - базовые DSP-блоки (без выделения памяти в обработке).
#pragma once
// Защита от денормалей (медленные субнормальные числа в хвостах ревербератора/дилэя/фильтров перегружают ARM-процессор):
//   1) в обратных связях добавляется смещение 1e-18 (-360 дБ), 2) в аудио-потоке включается flush-to-zero (см. enableFlushToZero).
#if defined(__SSE__)
#include <xmmintrin.h>
#endif
inline void enableFlushToZero() {
#if defined(__aarch64__)
    unsigned long long fpcr; asm volatile("mrs %0, fpcr" : "=r"(fpcr)); fpcr |= (1ull << 24); asm volatile("msr fpcr, %0" : : "r"(fpcr));
#elif defined(__SSE__)
    _mm_setcsr(_mm_getcsr() | 0x8040);   // FTZ | DAZ
#endif
}
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace mdaw {

constexpr int SR = 48000;
constexpr float PI_F = 3.14159265358979f;
constexpr float TWO_PI_F = 6.28318530717959f;

inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float dbToLin(float db) { return std::pow(10.f, db * 0.05f); }
inline float linToDb(float x) { return 20.f * std::log10(std::max(x, 1e-9f)); }
inline float midiToHz(float n) { return 440.f * std::pow(2.f, (n - 69.f) / 12.f); }
inline float expMap(float v, float lo, float hi) { return lo * std::pow(hi / lo, clampf(v, 0.f, 1.f)); }
inline float softClip(float x) {
    if (x > 1.5f) return 1.f;
    if (x < -1.5f) return -1.f;
    return x - (x * x * x) / 6.75f;
}
// Фейдер 0..1 -> усиление: 0.85 = 0 дБ, 1.0 = +6 дБ, внизу до -60 дБ и тишина.
inline float faderToDb(float v) {
    if (v <= 0.002f) return -90.f;
    if (v >= 0.85f) return (v - 0.85f) / 0.15f * 6.f;
    return 60.f * (v / 0.85f - 1.f);
}
inline float faderToGain(float v) { return v <= 0.002f ? 0.f : dbToLin(faderToDb(v)); }

struct Rng {
    uint32_t s = 22222u;
    void seed(uint32_t x) { s = x ? x : 1u; }
    float next() { s = s * 1664525u + 1013904223u; return ((s >> 8) * (1.f / 8388608.f)) - 1.f; }
    float uni() { return (next() + 1.f) * 0.5f; }
};

inline float hermite(float y0, float y1, float y2, float y3, float t) {
    float c1 = 0.5f * (y2 - y0);
    float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
    float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

enum BQType { BQ_LP, BQ_HP, BQ_BP, BQ_NOTCH, BQ_PEAK, BQ_LSHELF, BQ_HSHELF };

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(int type, float f, float q, float gdb = 0.f) {
        f = clampf(f, 15.f, SR * 0.45f);
        q = std::max(q, 0.1f);
        float w = TWO_PI_F * f / SR, cw = std::cos(w), sw = std::sin(w), al = sw / (2.f * q);
        float A = std::pow(10.f, gdb / 40.f);
        float sq = 2.f * std::sqrt(A) * al;
        float a0 = 1, aa1 = 0, aa2 = 0, bb0 = 1, bb1 = 0, bb2 = 0;
        switch (type) {
            case BQ_LP: bb0 = (1 - cw) / 2; bb1 = 1 - cw; bb2 = bb0; a0 = 1 + al; aa1 = -2 * cw; aa2 = 1 - al; break;
            case BQ_HP: bb0 = (1 + cw) / 2; bb1 = -(1 + cw); bb2 = bb0; a0 = 1 + al; aa1 = -2 * cw; aa2 = 1 - al; break;
            case BQ_BP: bb0 = al; bb1 = 0; bb2 = -al; a0 = 1 + al; aa1 = -2 * cw; aa2 = 1 - al; break;
            case BQ_NOTCH: bb0 = 1; bb1 = -2 * cw; bb2 = 1; a0 = 1 + al; aa1 = -2 * cw; aa2 = 1 - al; break;
            case BQ_PEAK: bb0 = 1 + al * A; bb1 = -2 * cw; bb2 = 1 - al * A; a0 = 1 + al / A; aa1 = -2 * cw; aa2 = 1 - al / A; break;
            case BQ_LSHELF:
                bb0 = A * ((A + 1) - (A - 1) * cw + sq); bb1 = 2 * A * ((A - 1) - (A + 1) * cw);
                bb2 = A * ((A + 1) - (A - 1) * cw - sq); a0 = (A + 1) + (A - 1) * cw + sq;
                aa1 = -2 * ((A - 1) + (A + 1) * cw); aa2 = (A + 1) + (A - 1) * cw - sq; break;
            case BQ_HSHELF:
                bb0 = A * ((A + 1) + (A - 1) * cw + sq); bb1 = -2 * A * ((A - 1) + (A + 1) * cw);
                bb2 = A * ((A + 1) + (A - 1) * cw - sq); a0 = (A + 1) - (A - 1) * cw + sq;
                aa1 = 2 * ((A - 1) - (A + 1) * cw); aa2 = (A + 1) - (A - 1) * cw - sq; break;
        }
        float ia = 1.f / a0;
        b0 = bb0 * ia; b1 = bb1 * ia; b2 = bb2 * ia; a1 = aa1 * ia; a2 = aa2 * ia;
    }
    inline float proc(float x) {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y + 1e-18f;
        return y;
    }
    void reset() { z1 = z2 = 0; }
    void coefs(const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
};

struct Adsr {
    enum { IDLE, ATK, DEC, SUS, REL };
    int st = IDLE;
    float v = 0, s = 0.7f, atkInc = 0.01f, decC = 0.999f, relC = 0.999f;
    void set(float a, float d, float sus, float r) {
        atkInc = 1.f / (std::max(a, 0.0008f) * SR);
        decC = std::exp(-5.f / (std::max(d, 0.002f) * SR));
        relC = std::exp(-5.f / (std::max(r, 0.002f) * SR));
        s = sus;
    }
    void on() { st = ATK; }
    void off() { if (st != IDLE) st = REL; }
    void kill() { st = IDLE; v = 0; }
    inline float tick() {
        switch (st) {
            case ATK: v += atkInc; if (v >= 1.f) { v = 1.f; st = DEC; } break;
            case DEC: v = s + (v - s) * decC; if (v - s < 0.0005f) { v = s; st = SUS; } break;
            case SUS: v = s; break;
            case REL: v *= relC; if (v < 1e-4f) { v = 0; st = IDLE; } break;
            default: v = 0; break;
        }
        return v;
    }
};

// PolyBLEP
inline float polyBlep(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.f; }
    if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; }
    return 0.f;
}

// ---------------- Reverb (Freeverb-подобный) ----------------
class Reverb {
    struct Comb {
        std::vector<float> b; int i = 0; float f = 0;
        void init(int n) { b.assign(n, 0.f); i = 0; f = 0; }
        inline float proc(float x, float fb, float damp) {
            float o = b[i]; f = o * (1.f - damp) + f * damp + 1e-18f; b[i] = x + f * fb;
            if (++i >= (int)b.size()) i = 0; return o;
        }
    };
    struct AP {
        std::vector<float> b; int i = 0;
        void init(int n) { b.assign(n, 0.f); i = 0; }
        inline float proc(float x) {
            float bo = b[i]; float o = -x + bo; b[i] = x + bo * 0.5f + 1e-18f;
            if (++i >= (int)b.size()) i = 0; return o;
        }
    };
    Comb cl[8], cr[8]; AP al[4], ar[4];
public:
    float room = 0.84f, damp = 0.25f, width = 1.f;
    Reverb() {
        static const int ct[8] = {1215, 1293, 1390, 1475, 1548, 1622, 1695, 1760};
        static const int at[4] = {605, 480, 371, 245};
        for (int i = 0; i < 8; i++) { cl[i].init(ct[i]); cr[i].init(ct[i] + 23); }
        for (int i = 0; i < 4; i++) { al[i].init(at[i]); ar[i].init(at[i] + 23); }
    }
    void reset() {
        for (int i = 0; i < 8; i++) { cl[i].init((int)cl[i].b.size()); cr[i].init((int)cr[i].b.size()); }
        for (int i = 0; i < 4; i++) { al[i].init((int)al[i].b.size()); ar[i].init((int)ar[i].b.size()); }
    }
    inline void proc(float inL, float inR, float& oL, float& oR) {
        float in = (inL + inR) * 0.015f, sl = 0, sr = 0;
        for (int i = 0; i < 8; i++) { sl += cl[i].proc(in, room, damp); sr += cr[i].proc(in, room, damp); }
        for (int i = 0; i < 4; i++) { sl = al[i].proc(sl); sr = ar[i].proc(sr); }
        float w1 = 0.5f + 0.5f * width, w2 = 0.5f - 0.5f * width;
        oL = (sl * w1 + sr * w2) * 3.f; oR = (sr * w1 + sl * w2) * 3.f;
    }
};

// ---------------- Ping-Pong Delay с синхронизацией по долям ----------------
class PingPong {
    std::vector<float> bl, br; int w = 0; float dsm = SR * 0.25f, lpL = 0, lpR = 0;
    int N;
public:
    PingPong() : N(SR * 4) { bl.assign(N, 0.f); br.assign(N, 0.f); }
    void reset() { std::fill(bl.begin(), bl.end(), 0.f); std::fill(br.begin(), br.end(), 0.f); lpL = lpR = 0; }
    inline float rd(const std::vector<float>& b, float d) const {
        float p = (float)w - d; while (p < 0) p += N;
        int i0 = (int)p; float f = p - i0; int i1 = i0 + 1; if (i1 >= N) i1 = 0;
        return b[i0] * (1.f - f) + b[i1] * f;
    }
    inline void proc(float inL, float inR, float timeSamples, float fb, float tone, float pp, float& oL, float& oR) {
        timeSamples = clampf(timeSamples, 64.f, (float)(N - 4));
        dsm += (timeSamples - dsm) * 0.0008f;
        float rl = rd(bl, dsm), rr = rd(br, dsm);
        lpL += (rl - lpL) * tone + 1e-18f; lpR += (rr - lpR) * tone + 1e-18f;
        float mono = (inL + inR) * 0.5f;
        // pp=1 -> чистый пинг-понг, pp=0 -> стерео-дилэй
        bl[w] = (pp * mono + (1.f - pp) * inL) + (pp * lpR + (1.f - pp) * lpL) * fb;
        br[w] = ((1.f - pp) * inR) + (pp * lpL + (1.f - pp) * lpR) * fb;
        if (++w >= N) w = 0;
        oL = rl; oR = rr;
    }
};

// ---------------- Brickwall Lookahead Limiter ----------------
class Limiter {
    static constexpr int LA = 96;  // 2 мс lookahead
    float dl[LA] = {0}, dr[LA] = {0}, gi[LA], gm[LA];
    int w = 0; float sum = 0, rel = 1.f;
public:
    float ceiling = 0.98f, release = 0.0002f;  // release-коэффициент на сэмпл
    Limiter() { for (int i = 0; i < LA; i++) { gi[i] = 1.f; gm[i] = 1.f; } sum = (float)LA; }
    void reset() { std::memset(dl, 0, sizeof dl); std::memset(dr, 0, sizeof dr); for (int i = 0; i < LA; i++) { gi[i] = 1.f; gm[i] = 1.f; } sum = (float)LA; rel = 1.f; w = 0; }
    inline void proc(float& l, float& r) {
        float pk = std::max(std::fabs(l), std::fabs(r));
        float g = pk > ceiling ? ceiling / pk : 1.f;
        dl[w] = l; dr[w] = r; gi[w] = g;
        float mn = 1.f; for (int i = 0; i < LA; i++) mn = std::min(mn, gi[i]);
        sum += mn - gm[w]; gm[w] = mn;
        float avg = sum * (1.f / LA);
        if (avg < rel) rel = avg; else rel += (1.f - rel) * release;
        float gg = std::min(avg, rel);
        int rp = w + 1; if (rp >= LA) rp = 0;   // самый старый сэмпл
        l = dl[rp] * gg; r = dr[rp] * gg;
        if (++w >= LA) w = 0;
    }
};

}  // namespace mdaw


// ---------------- Огибающая внутри клипа (собственная реализация; идея "clip envelopes" из списка возможностей Nota) ----------------
// shape: 0 выкл, 1 Fade In, 2 Fade Out, 3 Duck (проседание на каждой доле), 4 Tremolo (1/8), 5 Gate (1/16). depth 0..1.
// beat - позиция внутри клипа в долях, len - длина клипа. Возвращает множитель громкости (1 = без изменений).
namespace mdaw {
inline float clipEnvGain(int shape, float depth, double beat, double len) {
    if (shape <= 0 || depth <= 0.f) return 1.f;
    const double TWO_PI_D = 6.283185307179586;
    auto frac = [](double v) { return v - std::floor(v); };
    float d = depth > 1.f ? 1.f : depth, g = 1.f;
    switch (shape) {
        case 1: { float x = len > 0 ? (float)(beat / len) : 0.f; x = x < 0.f ? 0.f : (x > 1.f ? 1.f : x); g = (1.f - d) + d * x; break; }
        case 2: { float x = len > 0 ? (float)(beat / len) : 0.f; x = x < 0.f ? 0.f : (x > 1.f ? 1.f : x); g = 1.f - d * x; break; }
        case 3: { float p = (float)frac(beat); float x = p >= 0.5f ? 1.f : p * 2.f; x = x * x * (3.f - 2.f * x); g = 1.f - d * (1.f - x); break; }
        case 4: g = 1.f - d * 0.5f * (1.f - (float)std::cos(TWO_PI_D * beat * 2.0)); break;
        case 5: { float p = (float)frac(beat * 4.0), lo = 1.f - d;
                  if (p < 0.45f) g = 1.f; else if (p < 0.5f) g = 1.f - d * ((p - 0.45f) / 0.05f);
                  else if (p < 0.95f) g = lo; else g = lo + d * ((p - 0.95f) / 0.05f); break; }
    }
    return g;
}
}  // namespace mdaw
