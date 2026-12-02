// Instruments.h - встроенные инструменты (полифония, без аллокаций в render).
#pragma once
#include "DSP.h"

namespace mdaw {

struct SampleData {
    float* l = nullptr; float* r = nullptr; int frames = 0, cap = 0; std::atomic<int> refs{1};
    SampleData(int n, bool stereo) : frames(n), cap(n) {
        l = new float[n > 0 ? n : 1](); r = stereo ? new float[n > 0 ? n : 1]() : l;
    }
    ~SampleData() { if (r != l) delete[] r; delete[] l; }
};
inline void sampleRelease(SampleData* s) { if (s && s->refs.fetch_sub(1) == 1) delete s; }

constexpr int INST_COUNT = 7;

struct Instrument {
    float p[16], m[16];
    int type = 0;
    Instrument() { for (int i = 0; i < 16; i++) { p[i] = 0.5f; m[i] = 0.f; } }
    virtual ~Instrument() {}
    virtual void noteOn(int note, float vel) = 0;
    virtual void noteOff(int note) = 0;
    virtual void allOff() = 0;
    virtual void render(float* l, float* r, int n, double bpm) = 0;   // прибавляет в буферы
    virtual SampleData* swapSample(SampleData* s, int root) { (void)root; return s; }
    inline float v(int i) const { return clampf(p[i] + m[i], 0.f, 1.f); }
};

// ---------------- Таблицы волн ----------------
struct WaveTables {
    static constexpr int N = 2048;
    float t[7][N];
    WaveTables() {
        Rng rng; rng.seed(1234);
        for (int k = 0; k < 7; k++) {
            float mx = 1e-6f;
            for (int i = 0; i < N; i++) {
                float ph = (float)i / N, s = 0.f;
                for (int h = 1; h <= 40; h++) {
                    float a = 0.f, fh = (float)h, phs = 0.f;
                    switch (k) {
                        case 0: a = (h == 1 || h == 2 || h == 3 || h == 4 || h == 6 || h == 8) ? 1.f / (0.6f + 0.25f * h) : 0.f; break;
                        case 1: a = std::exp(-(fh - 3) * (fh - 3) / 4.f) + 0.7f * std::exp(-(fh - 9) * (fh - 9) / 6.f) + 0.3f * std::exp(-(fh - 17) * (fh - 17) / 10.f); break;
                        case 2: a = 1.f / std::sqrt(fh); break;
                        case 3: a = (h & 1) ? 1.f / fh : 0.f; phs = ((h % 4) == 1) ? 0.f : 0.5f; break;
                        case 4: a = ((h & 1) ? 1.f : 0.3f) / std::pow(fh, 0.8f); break;
                        case 5: a = (h == 1 || h == 2 || h == 3 || h == 5 || h == 7 || h == 11 || h == 13) ? 1.f / (1.f + 0.3f * h) : 0.f; phs = 0.1f * h; break;
                        default: { uint32_t z = (uint32_t)h * 2654435761u; a = 1.f / fh; phs = (z >> 16) / 65536.f; } break;
                    }
                    s += a * std::sin(TWO_PI_F * (fh * ph + phs));
                }
                t[k][i] = s; mx = std::max(mx, std::fabs(s));
            }
            for (int i = 0; i < N; i++) t[k][i] /= mx;
        }
    }
    inline float read(int k, float ph) const {
        float x = ph * N; int i = (int)x; float f = x - i; int j = (i + 1) & (N - 1); i &= (N - 1);
        return t[k][i] * (1.f - f) + t[k][j] * f;
    }
};
inline const WaveTables& waveTables() { static WaveTables w; return w; }

// ---------------- SubSynth: Analog / Hybrid / Wave ----------------
// 0 shape1, 1 shape2, 2 osc2 mix, 3 osc2 detune, 4 sub, 5 unison, 6 spread, 7 cutoff, 8 res,
// 9 envAmt, 10 A, 11 D, 12 S, 13 R, 14 shapeParam(PW/fold/sync), 15 volume
class SubSynth : public Instrument {
    struct V {
        bool on = false, gate = false; int note = -1; float vel = 0; uint32_t age = 0;
        float ph[5] = {0, 0, 0, 0, 0}, ph2 = 0, phs = 0, hz = 440.f;
        Adsr env; Biquad a1, a2, b1, b2;
    };
    V vs[8]; uint32_t clock = 0; Rng rng;
    float osc(int shp, float ph, float dt, float pw) {
        switch (shp) {
            case 0: return 2.f * ph - 1.f - polyBlep(ph, dt);
            case 1: { float w = 0.1f + 0.8f * pw; float s = ph < w ? 1.f : -1.f; s += polyBlep(ph, dt); float q = ph - w; if (q < 0) q += 1.f; s -= polyBlep(q, dt); return s; }
            case 2: return 1.f - 4.f * std::fabs(ph - 0.5f);
            case 3: return std::sin(TWO_PI_F * ph);
            case 4: { float sl = (float)std::fmod(ph * (1.f + pw * 7.f), 1.0); return 2.f * sl - 1.f; }
            case 5: return std::sin(std::sin(TWO_PI_F * ph) * (0.5f + pw * 5.f) * 1.5708f * 2.f);
            case 6: return rng.next();
            default: return waveTables().read(std::min(shp - 7, 6), ph);
        }
    }
public:
    explicit SubSynth(int kind) {
        type = kind;
        float d[16] = {0, 0, 0.f, 0.5f, 0.2f, 0.2f, 0.3f, 0.55f, 0.25f, 0.4f, 0.02f, 0.4f, 0.6f, 0.35f, 0.5f, 0.7f};
        if (kind == 1) { float h[16] = {0.15f, 0.f, 0.f, 0.5f, 0.f, 0.f, 0.f, 0.5f, 0.35f, 0.5f, 0.02f, 0.45f, 0.5f, 0.3f, 0.5f, 0.7f}; std::memcpy(d, h, sizeof d); }
        if (kind == 2) { float h[16] = {0.57f, 0.64f, 0.5f, 0.52f, 0.1f, 0.4f, 0.3f, 0.7f, 0.15f, 0.2f, 0.15f, 0.5f, 0.7f, 0.5f, 0.5f, 0.7f}; std::memcpy(d, h, sizeof d); }
        for (int i = 0; i < 16; i++) p[i] = d[i];
        rng.seed(4321);
    }
    void noteOn(int note, float vel) override {
        int k = -1; uint32_t oldest = 0;
        for (int i = 0; i < 8; i++) if (!vs[i].on) { k = i; break; }
        if (k < 0) for (int i = 0; i < 8; i++) { uint32_t a = clock - vs[i].age; if (a >= oldest) { oldest = a; k = i; } }
        V& v0 = vs[k];
        v0.on = true; v0.gate = true; v0.note = note; v0.vel = vel; v0.age = ++clock; v0.hz = midiToHz((float)note);
        for (int i = 0; i < 5; i++) v0.ph[i] = rng.uni();
        v0.ph2 = rng.uni(); v0.phs = 0; v0.env.kill(); v0.env.on();
        v0.a1.reset(); v0.a2.reset(); v0.b1.reset(); v0.b2.reset();
    }
    void noteOff(int note) override { for (auto& x : vs) if (x.on && x.gate && x.note == note) { x.gate = false; x.env.off(); } }
    void allOff() override { for (auto& x : vs) { x.on = false; x.gate = false; x.env.kill(); } }
    void render(float* l, float* r, int n, double) override {
        int s1 = (int)(v(0) * 13.99f), s2 = (int)(v(1) * 13.99f);
        int uni = 1 + (int)(v(5) * 4.99f);
        float spread = v(6) * 50.f, mix2 = v(2), det2 = std::pow(2.f, (v(3) - 0.5f) * 100.f / 1200.f);
        float pw = v(14), vol = v(15) * 0.6f, sub = v(4) * 0.7f, envAmt = v(9), res = v(8);
        float A = expMap(v(10), 0.001f, 4.f), D = expMap(v(11), 0.01f, 4.f), Rr = expMap(v(13), 0.005f, 6.f), S = v(12);
        float uniNorm = 1.f / std::sqrt((float)uni);
        for (auto& x : vs) {
            if (!x.on) continue;
            x.env.set(A, D, S, Rr);
            for (int off = 0; off < n; off += 16) {
                int len = std::min(16, n - off);
                float cut = expMap(clampf(v(7) + envAmt * x.env.v, 0.f, 1.f), 30.f, 18000.f);
                float q = 0.55f + res * res * 12.f;
                x.a1.set(BQ_LP, cut, q); x.a2.coefs(x.a1); x.b1.coefs(x.a1); x.b2.coefs(x.a1);
                for (int i = 0; i < len; i++) {
                    float e = x.env.tick();
                    float dt = x.hz / SR, sl = 0.f, sr = 0.f, so = 0.f;
                    for (int k = 0; k < uni; k++) {
                        float pos = uni == 1 ? 0.f : ((float)k / (uni - 1)) * 2.f - 1.f;
                        float f = dt * std::pow(2.f, pos * spread / 1200.f);
                        x.ph[k] += f; if (x.ph[k] >= 1.f) x.ph[k] -= 1.f;
                        float s = osc(s1, x.ph[k], f, pw) * uniNorm;
                        sl += s * (1.f - 0.8f * pos) * 0.5f; sr += s * (1.f + 0.8f * pos) * 0.5f;
                    }
                    float f2 = dt * det2; x.ph2 += f2; if (x.ph2 >= 1.f) x.ph2 -= 1.f;
                    float o2 = osc(s2, x.ph2, f2, pw);
                    so = o2 * mix2; sl = sl * (1.f - mix2) + so; sr = sr * (1.f - mix2) + so;
                    x.phs += dt * 0.5f; if (x.phs >= 1.f) x.phs -= 1.f;
                    float sb = std::sin(TWO_PI_F * x.phs) * sub; sl += sb; sr += sb;
                    float g = e * x.vel * vol;
                    float yl = x.a2.proc(x.a1.proc(sl)), yr = x.b2.proc(x.b1.proc(sr));
                    l[off + i] += yl * g; r[off + i] += yr * g;
                }
                if (x.env.st == Adsr::IDLE) { x.on = false; break; }
            }
        }
    }
};

// ---------------- FM Four ----------------
// 0 algo, 1..4 ratio idx, 5..7 level op2..op4, 8 feedback, 9 A, 10 D, 11 S, 12 R, 13 modEnv, 14 detune, 15 volume
class FMSynth : public Instrument {
    struct V { bool on = false, gate = false; int note = -1; float vel = 0, ph[4] = {0, 0, 0, 0}, fb = 0, hz = 440; uint32_t age = 0; Adsr env; };
    V vs[8]; uint32_t clock = 0;
public:
    FMSynth() {
        type = 3;
        float d[16] = {0.f, 0.11f, 0.22f, 0.33f, 0.44f, 0.3f, 0.2f, 0.3f, 0.1f, 0.01f, 0.45f, 0.4f, 0.3f, 0.6f, 0.5f, 0.7f};
        for (int i = 0; i < 16; i++) p[i] = d[i];
    }
    void noteOn(int note, float vel) override {
        int k = -1; uint32_t oldest = 0;
        for (int i = 0; i < 8; i++) if (!vs[i].on) { k = i; break; }
        if (k < 0) for (int i = 0; i < 8; i++) { uint32_t a = clock - vs[i].age; if (a >= oldest) { oldest = a; k = i; } }
        V& x = vs[k]; x.on = true; x.gate = true; x.note = note; x.vel = vel; x.age = ++clock; x.hz = midiToHz((float)note);
        for (int i = 0; i < 4; i++) x.ph[i] = 0.f; x.fb = 0; x.env.kill(); x.env.on();
    }
    void noteOff(int note) override { for (auto& x : vs) if (x.on && x.gate && x.note == note) { x.gate = false; x.env.off(); } }
    void allOff() override { for (auto& x : vs) { x.on = false; x.gate = false; x.env.kill(); } }
    void render(float* l, float* r, int n, double) override {
        static const float RT[9] = {0.5f, 1.f, 2.f, 3.f, 4.f, 5.f, 6.f, 7.f, 8.f};
        static const uint8_t MOD[6][4] = {{2, 4, 8, 0}, {2, 0, 8, 0}, {14, 0, 0, 0}, {4, 0, 8, 0}, {8, 8, 8, 0}, {0, 0, 0, 0}};
        static const uint8_t CAR[6] = {1, 5, 1, 3, 7, 15};
        int algo = pick(v(0), 6);
        float ratio[4], lvl[4] = {1.f, v(5), v(6), v(7)}, det = std::pow(2.f, (v(14) - 0.5f) * 40.f / 1200.f);
        for (int i = 0; i < 4; i++) ratio[i] = RT[pick(v(1 + i), 9)] * det;
        float fbk = v(8) * 2.5f, vol = v(15) * 0.5f, menv = v(13);
        float A = expMap(v(9), 0.001f, 3.f), D = expMap(v(10), 0.02f, 4.f), S = v(11), Rr = expMap(v(12), 0.01f, 5.f);
        for (auto& x : vs) {
            if (!x.on) continue;
            x.env.set(A, D, S, Rr);
            for (int i = 0; i < n; i++) {
                float e = x.env.tick(), ms = (1.f - menv) + menv * e, o[4] = {0, 0, 0, 0}, sum = 0.f;
                for (int op = 3; op >= 0; op--) {
                    float pm = 0.f;
                    for (int j = op + 1; j < 4; j++) if (MOD[algo][op] & (1 << j)) pm += o[j] * 5.f;
                    pm *= ms; if (op == 3) pm += x.fb * fbk;
                    x.ph[op] += x.hz * ratio[op] / SR; if (x.ph[op] >= 1.f) x.ph[op] -= 1.f;
                    float y = std::sin(TWO_PI_F * x.ph[op] + pm) * lvl[op];
                    o[op] = y; if (op == 3) x.fb = y;
                    if (CAR[algo] & (1 << op)) sum += y;
                }
                float g = e * x.vel * vol; l[i] += sum * g; r[i] += sum * g;
            }
            if (x.env.st == Adsr::IDLE) x.on = false;
        }
    }
};

// ---------------- Drum Kit (16 пэдов, ноты 36..51) ----------------
// 0 kick tune, 1 kick decay, 2 snare tone, 3 snare decay, 4 hat decay, 5 tom tune, 6 perc tune, 7 drive, 8 volume
class DrumKit : public Instrument {
    struct D { bool on = false; float t = 0, vel = 0, ph = 0, ph2 = 0, a = 0, b = 0; Biquad bp; };
    D d[16]; Rng rng;
    static float pan(int k) { static const float P[16] = {0, 0, 0, 0.1f, -0.1f, 0.3f, 0.35f, 0.35f, -0.4f, -0.5f, -0.5f, 0.0f, 0.5f, 0.3f, -0.3f, 0.f}; return P[k]; }
public:
    DrumKit() { type = 4; float df[16] = {0.4f, 0.5f, 0.5f, 0.5f, 0.4f, 0.5f, 0.5f, 0.15f, 0.8f}; for (int i = 0; i < 16; i++) p[i] = i < 9 ? df[i] : 0.5f; rng.seed(999); }
    void noteOn(int note, float vel) override {
        int k = note - 36; if (k < 0 || k > 15) return;
        if (k == 6 || k == 7) { d[6].on = false; d[7].on = false; }   // hi-hat choke
        D& x = d[k]; x.on = true; x.t = 0; x.vel = vel; x.ph = 0; x.ph2 = 0; x.a = x.b = 0;
        float hz = 0.f; int ty = BQ_BP; float q = 1.f;
        switch (k) { case 2: case 3: hz = 2500.f; ty = BQ_HP; q = 0.7f; break; case 4: hz = 1300.f; q = 1.5f; break; case 5: hz = 2800.f; q = 2.f; break;
            case 6: case 7: hz = 8000.f; ty = BQ_HP; q = 0.8f; break; case 8: hz = 6500.f; q = 1.f; break; case 9: hz = 5000.f; ty = BQ_HP; q = 0.7f; break; case 13: hz = 800.f; q = 1.2f; break; default: break; }
        if (hz > 0) x.bp.set(ty, hz, q); x.bp.reset();
    }
    void noteOff(int) override {}
    void allOff() override { for (auto& x : d) x.on = false; }
    void render(float* l, float* r, int n, double) override {
        float drive = 1.f + v(7) * 6.f, vol = v(8) * 0.9f, kt = 38.f + v(0) * 40.f, kd = 0.1f + v(1) * 0.7f;
        float sd = 0.05f + v(3) * 0.25f, hd = 0.1f + v(4) * 0.6f, tt = 0.6f + v(5) * 0.9f, pt = 0.6f + v(6) * 0.9f, st = v(2);
        for (int k = 0; k < 16; k++) {
            D& x = d[k]; if (!x.on) continue;
            float pn = pan(k), gl = 0.5f * (1.f - pn) + 0.25f, gr = 0.5f * (1.f + pn) + 0.25f;
            for (int i = 0; i < n; i++) {
                float t = x.t, s = 0.f, nz = rng.next(), life = 0.5f;
                switch (k) {
                    case 0: { float f = kt + 110.f * std::exp(-t * 38.f); x.ph += f / SR; s = std::sin(TWO_PI_F * x.ph) * std::exp(-t / kd) + nz * std::exp(-t * 700.f) * 0.3f; life = kd * 5.f; break; }
                    case 1: { float f = 44.f + 80.f * std::exp(-t * 30.f); x.ph += f / SR; s = std::sin(TWO_PI_F * x.ph) * std::exp(-t / 0.9f); life = 4.f; break; }
                    case 2: { x.ph += (170.f + st * 60.f) / SR; s = std::sin(TWO_PI_F * x.ph) * std::exp(-t / 0.07f) * 0.7f + x.bp.proc(nz) * std::exp(-t / sd) * 0.9f; life = sd * 6.f; break; }
                    case 3: { x.ph += 230.f / SR; s = std::sin(TWO_PI_F * x.ph) * std::exp(-t / 0.04f) * 0.6f + x.bp.proc(nz) * std::exp(-t / (sd * 0.6f)) * 0.9f; life = 0.5f; break; }
                    case 4: { float e = std::exp(-t / 0.12f) * (1.f + 0.8f * (t < 0.01f ? 1.f : 0.f) + (t > 0.01f && t < 0.02f ? 0.8f : 0.f) + (t > 0.02f && t < 0.03f ? 0.6f : 0.f)); s = x.bp.proc(nz) * e * 1.6f; life = 0.5f; break; }
                    case 5: { x.ph += 1700.f / SR; s = (x.bp.proc(nz) * 0.5f + std::sin(TWO_PI_F * x.ph)) * std::exp(-t / 0.012f); life = 0.1f; break; }
                    case 6: s = x.bp.proc(nz) * std::exp(-t / 0.03f); life = 0.2f; break;
                    case 7: s = x.bp.proc(nz) * std::exp(-t / hd); life = hd * 6.f; break;
                    case 8: s = x.bp.proc(nz) * (t / 0.02f) * std::exp(-t / 0.05f) * 2.5f; life = 0.4f; break;
                    case 9: s = x.bp.proc(nz) * std::exp(-t / 0.9f); life = 4.f; break;
                    case 10: case 11: case 12: { float base = (k == 10 ? 100.f : (k == 11 ? 140.f : 190.f)) * tt; float f = base * (1.f + 0.8f * std::exp(-t * 30.f)); x.ph += f / SR; s = std::sin(TWO_PI_F * x.ph) * std::exp(-t / 0.28f); life = 1.4f; break; }
                    case 13: { x.ph += 560.f / SR; x.ph2 += 845.f / SR; float sq = (x.ph - std::floor(x.ph) < 0.5f ? 1.f : -1.f) + (x.ph2 - std::floor(x.ph2) < 0.5f ? 1.f : -1.f); s = x.bp.proc(sq) * std::exp(-t / 0.22f) * 0.8f; life = 1.2f; break; }
                    case 14: { float f = 330.f * pt * (1.f + 0.3f * std::exp(-t * 40.f)); x.ph += f / SR; s = std::sin(TWO_PI_F * x.ph) * std::exp(-t / 0.12f); life = 0.7f; break; }
                    default: { float f = 3000.f * std::exp(-t * 9.f) + 90.f; x.ph += f / SR; s = std::sin(TWO_PI_F * x.ph) * std::exp(-t / 0.3f) * 0.8f; life = 1.8f; break; }
                }
                if (k == 4) { /* клэп: огибающая «хлопков» */ }
                s = softClip(s * drive) * x.vel * vol;
                l[i] += s * gl; r[i] += s * gr;
                x.t += 1.f / SR;
                if (x.t > life) { x.on = false; break; }
            }
        }
    }
};

// ---------------- Sampler ----------------
// 0 start, 1 loop, 2 tune, 3 cutoff, 4 res, 5 envAmt, 6 A, 7 D, 8 S, 9 R, 10 volume
class SamplerInst : public Instrument {
    struct V { bool on = false, gate = false; int note = -1; float vel = 0; double pos = 0; uint32_t age = 0; Adsr env; Biquad fl, fr; };
    V vs[8]; uint32_t clock = 0; SampleData* smp = nullptr; int root = 60;
public:
    SamplerInst() { type = 5; float d[16] = {0.f, 0.f, 0.5f, 1.f, 0.1f, 0.f, 0.f, 0.5f, 1.f, 0.3f, 0.8f}; for (int i = 0; i < 16; i++) p[i] = i < 11 ? d[i] : 0.5f; }
    ~SamplerInst() override { sampleRelease(smp); }
    SampleData* swapSample(SampleData* s, int rootNote) override {
        for (auto& x : vs) { x.on = false; x.env.kill(); }
        SampleData* o = smp; smp = s; root = rootNote; return o;
    }
    void noteOn(int note, float vel) override {
        if (!smp) return;
        int k = -1; uint32_t oldest = 0;
        for (int i = 0; i < 8; i++) if (!vs[i].on) { k = i; break; }
        if (k < 0) for (int i = 0; i < 8; i++) { uint32_t a = clock - vs[i].age; if (a >= oldest) { oldest = a; k = i; } }
        V& x = vs[k]; x.on = true; x.gate = true; x.note = note; x.vel = vel; x.age = ++clock;
        x.pos = v(0) * smp->frames * 0.9; x.env.kill(); x.env.on(); x.fl.reset(); x.fr.reset();
    }
    void noteOff(int note) override { for (auto& x : vs) if (x.on && x.gate && x.note == note) { x.gate = false; x.env.off(); } }
    void allOff() override { for (auto& x : vs) { x.on = false; x.gate = false; x.env.kill(); } }
    void render(float* l, float* r, int n, double) override {
        if (!smp || smp->frames < 4) return;
        bool loop = v(1) > 0.5f; float vol = v(10), tune = (v(2) - 0.5f) * 24.f;
        float A = expMap(v(6), 0.001f, 3.f), D = expMap(v(7), 0.02f, 4.f), Rr = expMap(v(9), 0.005f, 5.f), S = v(8);
        int fr = smp->frames; int start = (int)(v(0) * fr * 0.9f);
        for (auto& x : vs) {
            if (!x.on) continue;
            x.env.set(A, D, S, Rr);
            double rate = std::pow(2.0, (x.note - root + tune) / 12.0);
            float cut = expMap(clampf(v(3) + v(5) * x.env.v * 0.5f, 0.f, 1.f), 30.f, 18000.f);
            x.fl.set(BQ_LP, cut, 0.6f + v(4) * v(4) * 10.f); x.fr.coefs(x.fl);
            for (int i = 0; i < n; i++) {
                int ip = (int)x.pos; float t = (float)(x.pos - ip);
                auto g = [&](const float* d, int k) { if (loop) { int len = std::max(1, fr - start); k = start + (((k - start) % len) + len) % len; } else if (k < 0 || k >= fr) return 0.f; return d[k]; };
                float sl = hermite(g(smp->l, ip - 1), g(smp->l, ip), g(smp->l, ip + 1), g(smp->l, ip + 2), t);
                float sr = hermite(g(smp->r, ip - 1), g(smp->r, ip), g(smp->r, ip + 1), g(smp->r, ip + 2), t);
                float e = x.env.tick() * x.vel * vol;
                l[i] += x.fl.proc(sl) * e; r[i] += x.fr.proc(sr) * e;
                x.pos += rate;
                if (x.pos >= fr) { if (loop) x.pos = start + std::fmod(x.pos - start, (double)std::max(1, fr - start)); else { x.on = false; break; } }
            }
            if (x.env.st == Adsr::IDLE) x.on = false;
        }
    }
};

// ---------------- Pluck (Karplus-Strong) ----------------
// 0 brightness, 1 decay, 2 pick color, 3 stereo, 4 volume
class PluckSynth : public Instrument {
    struct V { bool on = false, gate = false; int note = -1, len = 100, w = 0; float buf[2048], lp = 0, vel = 0, pan = 0, rel = 1.f; uint32_t age = 0; };
    V vs[8]; uint32_t clock = 0; Rng rng;
public:
    PluckSynth() { type = 6; float d[16] = {0.6f, 0.7f, 0.5f, 0.4f, 0.8f}; for (int i = 0; i < 16; i++) p[i] = i < 5 ? d[i] : 0.5f; rng.seed(55); }
    void noteOn(int note, float vel) override {
        int k = -1; uint32_t oldest = 0;
        for (int i = 0; i < 8; i++) if (!vs[i].on) { k = i; break; }
        if (k < 0) for (int i = 0; i < 8; i++) { uint32_t a = clock - vs[i].age; if (a >= oldest) { oldest = a; k = i; } }
        V& x = vs[k]; x.on = true; x.gate = true; x.note = note; x.vel = vel; x.age = ++clock;
        x.len = clampf(SR / midiToHz((float)note), 8.f, 2040.f); x.w = 0; x.lp = 0; x.rel = 1.f; x.pan = rng.next() * v(3);
        float c = v(2);
        for (int i = 0; i < x.len; i++) { float nz = rng.next(); x.lp = x.lp * c + nz * (1.f - c); x.buf[i] = x.lp * (1.f + c); }
        x.lp = 0;
    }
    void noteOff(int note) override { for (auto& x : vs) if (x.on && x.gate && x.note == note) x.gate = false; }
    void allOff() override { for (auto& x : vs) x.on = false; }
    void render(float* l, float* r, int n, double) override {
        float br = 0.2f + v(0) * 0.78f, fb = 0.9f + v(1) * 0.0995f, vol = v(4) * 0.8f;
        for (auto& x : vs) {
            if (!x.on) continue;
            float gl = 0.5f * (1.f - x.pan) + 0.25f, gr = 0.5f * (1.f + x.pan) + 0.25f;
            for (int i = 0; i < n; i++) {
                int nx = x.w + 1; if (nx >= x.len) nx = 0;
                float y = x.buf[x.w], avg = 0.5f * (y + x.buf[nx]);
                x.lp += (avg - x.lp) * br;
                if (!x.gate) x.rel *= 0.9996f;
                x.buf[x.w] = x.lp * fb * (x.gate ? 1.f : 0.995f);
                x.w = nx;
                float o = y * x.vel * vol * x.rel; l[i] += o * gl; r[i] += o * gr;
            }
            if (!x.gate && x.rel < 0.001f) x.on = false;
        }
    }
};

inline Instrument* makeInstrument(int type) {
    switch (type) {
        case 0: case 1: case 2: return new SubSynth(type);
        case 3: return new FMSynth();
        case 4: return new DrumKit();
        case 5: return new SamplerInst();
        case 6: return new PluckSynth();
        default: return nullptr;
    }
}

}  // namespace mdaw
