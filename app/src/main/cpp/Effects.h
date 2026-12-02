// Effects.h - аудио-эффекты трека. Все параметры нормализованы 0..1 (p) + модуляция (m).
#pragma once
#include "DSP.h"

namespace mdaw {

struct FxCtx { double bpm; double beat; };

constexpr int FX_COUNT = 17;
static const float LFO_BEATS[8] = {16, 8, 4, 2, 1, 0.5f, 0.25f, 0.125f};
static const float DLY_BEATS[7] = {0.25f, 0.5f, 0.75f, 1.f, 1.5f, 2.f, 4.f};
inline int pick(float v, int n) { int i = (int)(v * n); return i >= n ? n - 1 : (i < 0 ? 0 : i); }

struct Effect {
    float p[8], m[8];
    int type = 0;
    Effect() { for (int i = 0; i < 8; i++) { p[i] = 0.5f; m[i] = 0.f; } }
    virtual ~Effect() {}
    virtual void process(float* l, float* r, int n, const FxCtx& c) = 0;
    virtual void reset() {}
    inline float v(int i) const { return clampf(p[i] + m[i], 0.f, 1.f); }
};

// 0 Filter: cutoff, reso, mode(LP/HP/BP/Notch), lfoAmt, lfoRate, drive, mix
struct FxFilter : Effect {
    Biquad f[2];
    FxFilter() { p[0] = 0.7f; p[1] = 0.2f; p[2] = 0.f; p[3] = 0.f; p[4] = 0.4f; p[5] = 0.f; p[6] = 1.f; }
    void reset() override { f[0].reset(); f[1].reset(); }
    void process(float* l, float* r, int n, const FxCtx& c) override {
        float lfo = std::sin(TWO_PI_F * (float)std::fmod(c.beat / LFO_BEATS[pick(v(4), 8)], 1.0));
        float cut = expMap(clampf(v(0) + v(3) * lfo * 0.5f, 0.f, 1.f), 25.f, 18000.f);
        static const int mt[4] = {BQ_LP, BQ_HP, BQ_BP, BQ_NOTCH};
        float q = 0.6f + v(1) * v(1) * 14.f;
        for (int i = 0; i < 2; i++) f[i].set(mt[pick(v(2), 4)], cut, q);
        float dg = 1.f + v(5) * 8.f, mix = v(6);
        for (int i = 0; i < n; i++) {
            float xl = l[i], xr = r[i];
            float yl = f[0].proc(v(5) > 0.01f ? softClip(xl * dg) : xl);
            float yr = f[1].proc(v(5) > 0.01f ? softClip(xr * dg) : xr);
            l[i] = xl + (yl - xl) * mix; r[i] = xr + (yr - xr) * mix;
        }
    }
};

// 1 Compressor: thresh, ratio, attack, release, makeup, mix
struct FxComp : Effect {
    float env = 0;
    FxComp() { p[0] = 0.6f; p[1] = 0.3f; p[2] = 0.3f; p[3] = 0.4f; p[4] = 0.2f; p[5] = 1.f; }
    void reset() override { env = 0; }
    void process(float* l, float* r, int n, const FxCtx&) override {
        float th = -60.f + v(0) * 60.f, ratio = 1.f + v(1) * v(1) * 19.f;
        float at = std::exp(-1.f / (expMap(v(2), 0.1f, 100.f) * 0.001f * SR));
        float rl = std::exp(-1.f / (expMap(v(3), 10.f, 1000.f) * 0.001f * SR));
        float mk = dbToLin(v(4) * 24.f), mix = v(5);
        for (int i = 0; i < n; i++) {
            float lv = std::max(std::fabs(l[i]), std::fabs(r[i]));
            env = lv > env ? at * env + (1.f - at) * lv : rl * env + (1.f - rl) * lv;
            float db = linToDb(env), over = db - th, gr = 0.f;
            if (over > 3.f) gr = over * (1.f - 1.f / ratio);
            else if (over > -3.f) { float k = (over + 3.f); gr = (k * k / 12.f) * (1.f - 1.f / ratio); }
            float g = dbToLin(-gr) * mk;
            l[i] = l[i] + (l[i] * g - l[i]) * mix; r[i] = r[i] + (r[i] * g - r[i]) * mix;
        }
    }
};

// 2 EQ: lowGain, midGain, midFreq, midQ, highGain, lowCut
struct FxEq : Effect {
    Biquad lo[2], mid[2], hi[2], hp[2];
    FxEq() { p[0] = 0.5f; p[1] = 0.5f; p[2] = 0.5f; p[3] = 0.4f; p[4] = 0.5f; p[5] = 0.f; }
    void reset() override { for (int i = 0; i < 2; i++) { lo[i].reset(); mid[i].reset(); hi[i].reset(); hp[i].reset(); } }
    void process(float* l, float* r, int n, const FxCtx&) override {
        bool hpOn = v(5) > 0.01f;
        for (int i = 0; i < 2; i++) {
            lo[i].set(BQ_LSHELF, 120.f, 0.7f, (v(0) - 0.5f) * 30.f);
            mid[i].set(BQ_PEAK, expMap(v(2), 200.f, 8000.f), 0.3f + v(3) * 4.f, (v(1) - 0.5f) * 30.f);
            hi[i].set(BQ_HSHELF, 6000.f, 0.7f, (v(4) - 0.5f) * 30.f);
            hp[i].set(BQ_HP, expMap(v(5), 20.f, 500.f), 0.707f);
        }
        for (int i = 0; i < n; i++) {
            float a = hi[0].proc(mid[0].proc(lo[0].proc(l[i]))), b = hi[1].proc(mid[1].proc(lo[1].proc(r[i])));
            if (hpOn) { a = hp[0].proc(a); b = hp[1].proc(b); }
            l[i] = a; r[i] = b;
        }
    }
};

// 3 Saturator: drive, type(soft/hard/fold/tube), tone, output, mix
struct FxSat : Effect {
    Biquad lp[2];
    FxSat() { p[0] = 0.3f; p[1] = 0.f; p[2] = 0.8f; p[3] = 0.6f; p[4] = 1.f; }
    void reset() override { lp[0].reset(); lp[1].reset(); }
    inline float shape(float x, int t) {
        switch (t) {
            case 0: return std::tanh(x);
            case 1: return clampf(x, -1.f, 1.f);
            case 2: { float y = x; for (int k = 0; k < 3 && std::fabs(y) > 1.f; k++) y = y > 1.f ? 2.f - y : (y < -1.f ? -2.f - y : y); return y; }
            default: return std::tanh(x + 0.3f) - 0.2913f;
        }
    }
    void process(float* l, float* r, int n, const FxCtx&) override {
        float dg = dbToLin(v(0) * 30.f), out = dbToLin((v(3) - 0.6f) * 24.f), mix = v(4);
        int t = pick(v(1), 4);
        for (int i = 0; i < 2; i++) lp[i].set(BQ_LP, expMap(v(2), 800.f, 20000.f), 0.707f);
        for (int i = 0; i < n; i++) {
            float a = lp[0].proc(shape(l[i] * dg, t)) * out, b = lp[1].proc(shape(r[i] * dg, t)) * out;
            l[i] += (a - l[i]) * mix; r[i] += (b - r[i]) * mix;
        }
    }
};

// 4 Bitcrush: bits, downsample, mix
struct FxCrush : Effect {
    float hl = 0, hr = 0; int cnt = 0;
    FxCrush() { p[0] = 0.4f; p[1] = 0.2f; p[2] = 1.f; }
    void reset() override { hl = hr = 0; cnt = 0; }
    void process(float* l, float* r, int n, const FxCtx&) override {
        int bits = 16 - (int)(v(0) * 14.f), hold = 1 + (int)(v(1) * 31.f);
        float q = std::pow(2.f, (float)bits - 1.f), mix = v(2);
        for (int i = 0; i < n; i++) {
            if (cnt <= 0) { hl = std::round(l[i] * q) / q; hr = std::round(r[i] * q) / q; cnt = hold; }
            cnt--;
            l[i] += (hl - l[i]) * mix; r[i] += (hr - r[i]) * mix;
        }
    }
};

// Модулируемая линия задержки для chorus/flanger
struct ModDelayLine {
    float b[4096]; int w = 0;
    ModDelayLine() { std::memset(b, 0, sizeof b); }
    inline void push(float x) { b[w] = x; w = (w + 1) & 4095; }
    inline float read(float d) const {
        float pf = (float)w - d; while (pf < 0) pf += 4096.f;
        int i0 = (int)pf & 4095, i1 = (i0 + 1) & 4095; float f = pf - std::floor(pf);
        return b[i0] * (1.f - f) + b[i1] * f;
    }
};

// 5 Chorus: rate, depth, delay, mix        7 Flanger: rate, depth, feedback, mix
struct FxChorus : Effect {
    ModDelayLine d[2]; float ph = 0, fbL = 0, fbR = 0; bool flanger;
    explicit FxChorus(bool fl) : flanger(fl) {
        if (fl) { p[0] = 0.2f; p[1] = 0.6f; p[2] = 0.6f; p[3] = 0.5f; } else { p[0] = 0.3f; p[1] = 0.5f; p[2] = 0.4f; p[3] = 0.5f; }
    }
    void reset() override { d[0] = ModDelayLine(); d[1] = ModDelayLine(); fbL = fbR = 0; }
    void process(float* l, float* r, int n, const FxCtx&) override {
        float rate = expMap(v(0), 0.05f, 6.f) / SR, mix = v(3);
        float base = flanger ? 0.002f * SR : (0.008f + v(2) * 0.02f) * SR;
        float depth = flanger ? 0.0018f * SR * v(1) : 0.006f * SR * v(1);
        float fb = flanger ? (v(2) - 0.5f) * 1.8f : 0.f;
        for (int i = 0; i < n; i++) {
            ph += rate; if (ph >= 1.f) ph -= 1.f;
            float la = std::sin(TWO_PI_F * ph), lb = std::sin(TWO_PI_F * (ph + 0.25f));
            d[0].push(l[i] + fbL * fb); d[1].push(r[i] + fbR * fb);
            float wl = d[0].read(base + depth * la), wr = d[1].read(base + depth * lb);
            fbL = wl; fbR = wr;
            l[i] += (wl - l[i]) * mix * (flanger ? 0.7f : 1.f);
            r[i] += (wr - r[i]) * mix * (flanger ? 0.7f : 1.f);
        }
    }
};

// 6 Phaser: rate, depth, feedback, center, mix
struct FxPhaser : Effect {
    float zl[6] = {0}, zr[6] = {0}, ph = 0, fbl = 0, fbr = 0;
    FxPhaser() { p[0] = 0.3f; p[1] = 0.6f; p[2] = 0.4f; p[3] = 0.5f; p[4] = 0.5f; }
    void reset() override { std::fill(zl, zl + 6, 0.f); std::fill(zr, zr + 6, 0.f); fbl = fbr = 0; }
    void process(float* l, float* r, int n, const FxCtx&) override {
        float rate = expMap(v(0), 0.05f, 8.f) / SR, mix = v(4), fb = v(2) * 0.9f;
        for (int i = 0; i < n; i++) {
            ph += rate; if (ph >= 1.f) ph -= 1.f;
            float lfo = 0.5f + 0.5f * std::sin(TWO_PI_F * ph);
            float fc = expMap(clampf(v(3) * 0.8f + lfo * v(1) * 0.5f, 0.f, 1.f), 150.f, 6000.f);
            float t = std::tan(PI_F * fc / SR), a = (t - 1.f) / (t + 1.f);
            float xl = l[i] + fbl * fb, xr = r[i] + fbr * fb, yl = xl, yr = xr;
            for (int s = 0; s < 6; s++) {
                float o = a * yl + zl[s]; zl[s] = yl - a * o; yl = o;
                float o2 = a * yr + zr[s]; zr[s] = yr - a * o2; yr = o2;
            }
            fbl = yl; fbr = yr;
            l[i] += (0.5f * (l[i] + yl) - l[i]) * mix * 2.f; r[i] += (0.5f * (r[i] + yr) - r[i]) * mix * 2.f;
        }
    }
};

// 8 Delay: division, feedback, tone, pingpong, mix
struct FxDelay : Effect {
    PingPong pp;
    FxDelay() { p[0] = 0.5f; p[1] = 0.4f; p[2] = 0.6f; p[3] = 1.f; p[4] = 0.35f; }
    void reset() override { pp.reset(); }
    void process(float* l, float* r, int n, const FxCtx& c) override {
        float t = DLY_BEATS[pick(v(0), 7)] * (float)(60.0 * SR / c.bpm);
        float fb = v(1) * 0.92f, tone = 0.05f + v(2) * 0.9f, mix = v(4);
        for (int i = 0; i < n; i++) {
            float a, b; pp.proc(l[i], r[i], t, fb, tone, v(3), a, b);
            l[i] += a * mix; r[i] += b * mix;
        }
    }
};

// 9 Reverb: size, damp, width, mix
struct FxReverb : Effect {
    Reverb rv;
    FxReverb() { p[0] = 0.6f; p[1] = 0.4f; p[2] = 1.f; p[3] = 0.3f; }
    void reset() override { rv.reset(); }
    void process(float* l, float* r, int n, const FxCtx&) override {
        rv.room = 0.6f + v(0) * 0.38f; rv.damp = v(1) * 0.8f; rv.width = v(2);
        float mix = v(3);
        for (int i = 0; i < n; i++) { float a, b; rv.proc(l[i], r[i], a, b); l[i] += a * mix; r[i] += b * mix; }
    }
};

// 10 Tremolo/AutoPan: rate, depth, mode, shape
struct FxTrem : Effect {
    FxTrem() { p[0] = 0.5f; p[1] = 0.6f; p[2] = 0.f; p[3] = 0.f; }
    void process(float* l, float* r, int n, const FxCtx& c) override {
        double cyc = c.beat / LFO_BEATS[pick(v(0), 8)], fpb = 60.0 * SR / c.bpm, inc = 1.0 / (LFO_BEATS[pick(v(0), 8)] * fpb);
        int shp = pick(v(3), 3); bool pan = v(2) > 0.5f; float d = v(1);
        for (int i = 0; i < n; i++) {
            float ph = (float)std::fmod(cyc + inc * i, 1.0), lf;
            if (shp == 0) lf = std::sin(TWO_PI_F * ph);
            else if (shp == 1) lf = 1.f - 4.f * std::fabs(ph - 0.5f) ;
            else lf = ph < 0.5f ? 1.f : -1.f;
            if (pan) { float gl = 1.f - d * std::max(0.f, lf), gr = 1.f + d * std::min(0.f, lf); l[i] *= gl; r[i] *= gr; }
            else { float g = 1.f - d * (0.5f - 0.5f * lf); l[i] *= g; r[i] *= g; }
        }
    }
};

// 11 Gate: thresh, release, floor
struct FxGate : Effect {
    float env = 0, g = 0;
    FxGate() { p[0] = 0.3f; p[1] = 0.3f; p[2] = 0.f; }
    void reset() override { env = 0; g = 0; }
    void process(float* l, float* r, int n, const FxCtx&) override {
        float th = dbToLin(-70.f + v(0) * 70.f), fl = v(2) < 0.01f ? 0.f : dbToLin(-80.f + v(2) * 80.f);
        float rl = std::exp(-1.f / (expMap(v(1), 5.f, 500.f) * 0.001f * SR));
        for (int i = 0; i < n; i++) {
            float lv = std::max(std::fabs(l[i]), std::fabs(r[i]));
            env = lv > env ? lv : env * 0.9995f;
            float tgt = env > th ? 1.f : fl;
            g = tgt > g ? g + (tgt - g) * 0.05f : tgt + (g - tgt) * rl;
            l[i] *= g; r[i] *= g;
        }
    }
};

// 12 Pump (темпо-синхронное «сайдчейн»-приглушение): rate, depth, curve, offset
struct FxPump : Effect {
    FxPump() { p[0] = 0.5f; p[1] = 0.7f; p[2] = 0.4f; p[3] = 0.f; }
    void process(float* l, float* r, int n, const FxCtx& c) override {
        double per = LFO_BEATS[pick(v(0), 8)], fpb = 60.0 * SR / c.bpm, inc = 1.0 / (per * fpb);
        double ph0 = c.beat / per + v(3);
        float d = v(1), k = 1.f + v(2) * 5.f;
        for (int i = 0; i < n; i++) {
            float ph = (float)std::fmod(ph0 + inc * i, 1.0);
            float g = 1.f - d * std::pow(1.f - ph, k);
            l[i] *= g; r[i] *= g;
        }
    }
};

// 13 Utility: gain, width, pan, mono
struct FxUtil : Effect {
    FxUtil() { p[0] = 0.667f; p[1] = 0.5f; p[2] = 0.5f; p[3] = 0.f; }
    void process(float* l, float* r, int n, const FxCtx&) override {
        float g = dbToLin(-24.f + v(0) * 36.f), w = v(1) * 2.f, pn = v(2) * 2.f - 1.f;
        float gl = pn > 0 ? 1.f - pn : 1.f, gr = pn < 0 ? 1.f + pn : 1.f; bool mono = v(3) > 0.5f;
        for (int i = 0; i < n; i++) {
            float mid = (l[i] + r[i]) * 0.5f, side = (l[i] - r[i]) * 0.5f * w;
            if (mono) side = 0;
            l[i] = (mid + side) * g * gl; r[i] = (mid - side) * g * gr;
        }
    }
};

// 14 Stutter (повтор кусочка): grid, chance, interval, mix
struct FxStutter : Effect {
    std::vector<float> bl, br; int w = 0, N, rp = 0, sliceLen = 0; bool act = false; long long lastIdx = -1; Rng rng;
    FxStutter() : N(SR * 4) { bl.assign(N, 0.f); br.assign(N, 0.f); p[0] = 0.5f; p[1] = 0.5f; p[2] = 0.3f; p[3] = 1.f; }
    void reset() override { std::fill(bl.begin(), bl.end(), 0.f); std::fill(br.begin(), br.end(), 0.f); act = false; lastIdx = -1; rng.seed(77); }
    void process(float* l, float* r, int n, const FxCtx& c) override {
        static const float G[4] = {1.f, 0.5f, 0.25f, 0.125f}, IV[4] = {1.f, 2.f, 4.f, 8.f};
        double fpb = 60.0 * SR / c.bpm, iv = IV[pick(v(2), 4)];
        long long idx = (long long)std::floor(c.beat / iv);
        if (idx != lastIdx) {
            lastIdx = idx; act = rng.uni() < v(1);
            if (act) { sliceLen = std::max(32, (int)(G[pick(v(0), 4)] * fpb)); rp = 0; }
        }
        float mix = v(3);
        for (int i = 0; i < n; i++) {
            float il = l[i], ir = r[i];
            bl[w] = il; br[w] = ir;
            if (act) {
                int pos = (w - sliceLen + rp + N) % N; if (++rp >= sliceLen) rp = 0;
                l[i] = il + (bl[pos] - il) * mix; r[i] = ir + (br[pos] - ir) * mix;
            }
            // пока эффект активен, не перезаписываем слайс новым материалом
            if (!act) { if (++w >= N) w = 0; }
        }
    }
};

// 15 Ring mod: freq, mix
struct FxRing : Effect {
    float ph = 0;
    FxRing() { p[0] = 0.4f; p[1] = 0.5f; }
    void process(float* l, float* r, int n, const FxCtx&) override {
        float inc = expMap(v(0), 20.f, 4000.f) / SR, mix = v(1);
        for (int i = 0; i < n; i++) {
            ph += inc; if (ph >= 1.f) ph -= 1.f;
            float s = std::sin(TWO_PI_F * ph);
            l[i] += (l[i] * s - l[i]) * mix; r[i] += (r[i] * s - r[i]) * mix;
        }
    }
};

// 16 Limiter: gain, ceiling, release
struct FxLimiter : Effect {
    Limiter lim;
    FxLimiter() { p[0] = 0.2f; p[1] = 0.9f; p[2] = 0.3f; }
    void reset() override { lim.reset(); }
    void process(float* l, float* r, int n, const FxCtx&) override {
        float g = dbToLin(v(0) * 18.f);
        lim.ceiling = dbToLin(-12.f + v(1) * 12.f);
        lim.release = 1.f / (expMap(v(2), 10.f, 1000.f) * 0.001f * SR);
        for (int i = 0; i < n; i++) { float a = l[i] * g, b = r[i] * g; lim.proc(a, b); l[i] = a; r[i] = b; }
    }
};

inline Effect* makeEffect(int type) {
    Effect* e = nullptr;
    switch (type) {
        case 0: e = new FxFilter(); break;     case 1: e = new FxComp(); break;
        case 2: e = new FxEq(); break;         case 3: e = new FxSat(); break;
        case 4: e = new FxCrush(); break;      case 5: e = new FxChorus(false); break;
        case 6: e = new FxPhaser(); break;     case 7: e = new FxChorus(true); break;
        case 8: e = new FxDelay(); break;      case 9: e = new FxReverb(); break;
        case 10: e = new FxTrem(); break;      case 11: e = new FxGate(); break;
        case 12: e = new FxPump(); break;      case 13: e = new FxUtil(); break;
        case 14: e = new FxStutter(); break;   case 15: e = new FxRing(); break;
        case 16: e = new FxLimiter(); break;
        default: return nullptr;
    }
    e->type = type;
    return e;
}

}  // namespace mdaw
