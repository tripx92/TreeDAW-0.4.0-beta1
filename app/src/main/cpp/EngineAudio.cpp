// EngineAudio.cpp - воспроизведение аудио-клипов (warp/гранулярный стретч), MIDI-планировщик, модуляторы, обработка трека.
#include "Engine.h"

namespace mdaw {

static inline float readH(const float* d, int frames, double pos, bool wrap, int rs, int rl) {
    int i = (int)std::floor(pos); float t = (float)(pos - i);
    auto g = [&](int k) -> float {
        if (wrap) { k = rs + (((k - rs) % rl) + rl) % rl; }
        if (k < 0 || k >= frames) return 0.f;
        return d[k];
    };
    return hermite(g(i - 1), g(i), g(i + 1), g(i + 2), t);
}

// отображение доли клипа -> доля исходника по Warp-маркерам (кусочно-линейное, вне маркеров наклон 1)
static double warpSrcBeat(const ClipCfg& c, double cb) {
    double pa = 0.0, pb = c.startBeat;
    for (int k = 0; k < c.nMk; k++) {
        double a = c.mk[k][0], b = c.mk[k][1];
        if (cb < a) { double d = a - pa; return d > 1e-9 ? pb + (b - pb) * (cb - pa) / d : b; }
        pa = a; pb = b;
    }
    return pb + (cb - pa);
}

void Engine::renderAudio(int t, int n, float* L, float* Rr) {
    TrackRT& R = rt[t];
    int cur = -2, frames = 0, mode = 0;
    const ClipCfg* c = nullptr; SampleData* s = nullptr;
    double srcFPB = 1, rs = 0, rl = 1, pitch = 1, gain = 1;
    auto load = [&]() -> bool {
        cur = R.playing;
        if (cur < 0) return false;
        c = &clips[t][cur];
        if (c->type != 1 || !c->sample) return false;
        s = c->sample; frames = s->frames;
        srcFPB = 60.0 * SR / std::max(20.f, c->srcBpm);
        rs = std::min<double>(c->startBeat * srcFPB, std::max(0, frames - 1));
        rl = std::max(64.0, (double)c->lenBeats * srcFPB);
        pitch = std::pow(2.0, (c->transpose + c->detune * 0.01) / 12.0);
        gain = dbToLin(c->gainDb); mode = c->warpMode;
        return true;
    };
    bool have = load();
    const double bpb = bpm / (60.0 * SR);
    static const int GL[6] = {1024, 1024, 1024, 4096, 2048, 3072};
    for (int i = 0; i < n; i++) {
        if (R.playing != cur) have = load();
        if (!have) {   // затухающий хвост (деклик)
            L[i] += R.tailL; Rr[i] += R.tailR; R.tailL *= 0.992f; R.tailR *= 0.992f;
            if (std::fabs(R.tailL) < 1e-7f) R.tailL = 0.f; if (std::fabs(R.tailR) < 1e-7f) R.tailR = 0.f;
            continue;
        }
        const bool rev = c->reverse, mono = (s->l == s->r);
        float oL = 0.f, oR = 0.f; double step = 0.0;
        double ideal = rev ? (c->startBeat + c->lenBeats - R.clipBeat) * srcFPB : (c->startBeat + R.clipBeat) * srcFPB;
        if (c->nMk > 0 && mode != WM_OFF) ideal = warpSrcBeat(*c, rev ? c->lenBeats - R.clipBeat : R.clipBeat) * srcFPB;
        if (mode == WM_OFF || mode == WM_REPITCH) {
            double pos;
            if (mode == WM_OFF) {
                if (R.rdPos < 0) R.rdPos = rs + R.clipBeat * srcFPB;
                pos = rev ? (rs + rl) - (R.rdPos - rs) : R.rdPos; step = pitch;
            } else { pos = ideal; step = bpb * pitch * srcFPB; }
            oL = readH(s->l, frames, pos, false, 0, 1); oR = mono ? oL : readH(s->r, frames, pos, false, 0, 1);
            if (R.xfN > 0) {   // 5 мс кроссфейд на границе петли
                float w = (float)R.xfN / 240.f;
                float aL = readH(s->l, frames, R.xfRd, false, 0, 1), aR = mono ? aL : readH(s->r, frames, R.xfRd, false, 0, 1);
                oL = oL * (1.f - w) + aL * w; oR = oR * (1.f - w) + aR * w;
                R.xfRd += rev ? -step : step; R.xfN--;
            }
            if (mode == WM_OFF) { R.rdPos += step; R.clipBeat = (R.rdPos - rs) / srcFPB; }
            else R.clipBeat += bpb * pitch;
            if (R.clipBeat >= c->lenBeats) { R.xfN = 240; R.xfRd = pos + (rev ? -step : step); }
        } else {
            int G = GL[mode], ri = (int)rs, rli = std::max(1, (int)rl);
            if (R.grainTimer <= 0) {
                Grain& g = R.g[R.grainNext]; bool first = !R.g[0].on && !R.g[1].on;
                R.grainNext ^= 1; g.on = true; g.len = G; g.age = first ? G / 2 : 0;
                g.pos = ideal + (mode == WM_TEXTURE ? rng.next() * G * 0.25 : 0.0);
                R.grainTimer = G / 2;
            }
            R.grainTimer--;
            for (int k = 0; k < 2; k++) {
                Grain& g = R.g[k]; if (!g.on) continue;
                float w = 0.5f - 0.5f * std::cos(TWO_PI_F * (float)g.age / (float)g.len);
                oL += w * readH(s->l, frames, g.pos, true, ri, rli); oR += w * (mono ? 0.f : readH(s->r, frames, g.pos, true, ri, rli));
                if (mono) oR = oL;
                g.pos += rev ? -pitch : pitch;
                if (++g.age >= g.len) g.on = false;
            }
            R.clipBeat += bpb;
        }
        oL *= (float)gain; oR *= (float)gain;
        if (c->envShape) { float e = clipEnvGain(c->envShape, c->envDepth, R.clipBeat, c->lenBeats); oL *= e; oR *= e; }
        float w = R.fadeIn;
        if (w < 1.f) { oL = oL * w + R.tailL * (1.f - w); oR = oR * w + R.tailR * (1.f - w); R.fadeIn = std::min(1.f, w + 1.f / 240.f); }
        R.tailL = oL; R.tailR = oR;
        L[i] += oL; Rr[i] += oR;
        if (R.clipBeat >= c->lenBeats) {
            have = handleWrap(t);
            R.rdPos = -1.0;
            if (have) have = load();
        }
    }
}

void Engine::scheduleMidi(int t, int n) {
    TrackRT& R = rt[t]; Track& T = trk[t];
    if (!T.inst || R.playing < 0) return;
    double bpb = bpm / (60.0 * SR), remain = n * bpb;
    int guard = 0;
    while (remain > 1e-12 && guard++ < 8) {
        if (R.playing < 0) return;
        ClipCfg& c = clips[t][R.playing];
        if (c.type != 2 || !c.notes) return;
        double len = std::max(0.25f, c.lenBeats), s0 = R.clipBeat;
        if (s0 >= len - 1e-12) { if (!handleWrap(t)) return; continue; }
        double s1 = std::min(len, s0 + remain);
        int cnt = c.notes->count.load(std::memory_order_acquire);
        int tr = (int)c.transpose;
        for (int i = 0; i < cnt; i++) {
            const NoteEv& e = c.notes->n[i];
            if (e.start >= s0 && e.start < s1) {
                int p = std::max(0, std::min(127, e.pitch + tr));
                if (R.noteHeld[p]) T.inst->noteOff(p);
                T.inst->noteOn(p, e.vel / 127.f); R.lastVel = e.vel / 127.f;
                R.noteHeld[p] = true; R.noteOff[p] = (float)std::min(len, (double)e.start + e.len);
            }
        }
        for (int p = 0; p < 128; p++) if (R.noteHeld[p] && R.noteOff[p] <= s1 + 1e-9) { T.inst->noteOff(p); R.noteHeld[p] = false; }
        remain -= (s1 - s0); R.clipBeat = s1;
        if (s1 >= len - 1e-12) { if (!handleWrap(t)) return; }
    }
}

void Engine::updateMods(int t, int n) {
    Track& T = trk[t]; TrackRT& R = rt[t];
    bool any = false;
    for (int r = 0; r < MOD_ROUTES; r++) if (T.route[r].tgt) { any = true; break; }
    if (!any) {
        if (T.hadMods) {
            T.mVol = T.mPan = T.mSA = T.mSB = T.mCut = 0.f;
            for (auto* f : T.fx) if (f) for (int i = 0; i < 8; i++) f->m[i] = 0.f;
            if (T.inst) for (int i = 0; i < 16; i++) T.inst->m[i] = 0.f;
            for (auto& m : T.mod) m.out = 0.f;
            T.hadMods = false;
        }
        return;
    }
    T.hadMods = true;
    double dt = n / (double)SR;
    for (int s = 0; s < MOD_SLOTS; s++) {
        ModSlot& m = T.mod[s]; float out = 0.f;
        switch (m.type) {
            case 1: {
                float ph;
                if (m.sync) ph = (float)std::fmod(beat / LFO_BEATS[pick(m.rate, 8)], 1.0);
                else { m.phase += (float)(expMap(m.rate, 0.05f, 20.f) * dt); m.phase -= std::floor(m.phase); ph = m.phase; }
                if (ph < m.lastPh) { m.prevRand = m.hold; m.hold = m.rng.next(); }
                m.lastPh = ph;
                switch (m.shape) {
                    case 0: out = std::sin(TWO_PI_F * ph); break;
                    case 1: out = 1.f - 4.f * std::fabs(ph - 0.5f); break;
                    case 2: out = 2.f * ph - 1.f; break;
                    case 3: out = ph < 0.5f ? 1.f : -1.f; break;
                    case 4: out = m.hold; break;
                    default: out = m.prevRand + (m.hold - m.prevRand) * ph; break;
                }
                break;
            }
            case 2: { float ph = (float)std::fmod(beat / LFO_BEATS[pick(m.rate, 8)], 1.0); out = m.steps[(int)(ph * 8.f) & 7]; break; }
            case 3: out = std::min(1.f, R.envF * 2.f); break;
            case 4: out = m.value; break;
            case 5: out = R.lastVel; break;
            case 6: out = R.playing >= 0 ? (float)(std::fmod(R.clipBeat, (double)std::max(0.25f, clips[t][R.playing].lenBeats)) / std::max(0.25f, clips[t][R.playing].lenBeats)) : 0.f; break;
            default: out = 0.f;
        }
        m.out = out;
    }
    T.mVol = T.mPan = T.mSA = T.mSB = T.mCut = 0.f;
    for (auto* f : T.fx) if (f) for (int i = 0; i < 8; i++) f->m[i] = 0.f;
    if (T.inst) for (int i = 0; i < 16; i++) T.inst->m[i] = 0.f;
    for (int r = 0; r < MOD_ROUTES; r++) {
        const Route& ro = T.route[r]; if (!ro.tgt) continue;
        float v = T.mod[ro.src & 3].out * ro.amount;
        switch (ro.tgt) {
            case 1: T.mVol += v; break; case 2: T.mPan += v; break; case 3: T.mSA += v; break; case 4: T.mSB += v; break;
            case 5: T.mCut += v; break;
            case 6: if (T.fx[ro.slot & 3]) T.fx[ro.slot & 3]->m[ro.param & 7] += v; break;
            case 7: if (T.inst) T.inst->m[ro.param & 15] += v; break;
        }
    }
}

void Engine::processTrack(int t, int n, const float* inL, const float* inR) {
    Track& T = trk[t]; TrackRT& R = rt[t];
    float* L = tbL[t]; float* Rr = tbR[t];
    FxCtx fc{bpm, beat};
    if (T.type == TT_AUDIO) {
        renderAudio(t, n, L, Rr);
        if (R.recState == 2 && T.recBuf) {
            int cap = T.recBuf->cap;
            for (int i = 0; i < n && R.recPos < cap; i++) { T.recBuf->l[R.recPos] = inL[i]; T.recBuf->r[R.recPos] = inR[i]; R.recPos++; }
            R.recBeats += n * bpm / (60.0 * SR);
            if (R.recPos >= cap) finalizeRec(t);
        }
        bool mon = T.monitor == 0 || (T.monitor == 1 && T.arm && R.playing < 0);
        if (mon) for (int i = 0; i < n; i++) { L[i] += inL[i]; Rr[i] += inR[i]; }
    } else if (T.type == TT_INST) {
        scheduleMidi(t, n);
        if (T.inst) T.inst->render(L, Rr, n, bpm);
    }
    float pk = 0.f;
    for (int i = 0; i < n; i++) pk = std::max(pk, std::max(std::fabs(L[i]), std::fabs(Rr[i])));
    R.envF = pk > R.envF ? pk : R.envF * 0.93f;
    for (int s = 0; s < FX_SLOTS; s++) if (T.fx[s] && T.fxOn[s]) T.fx[s]->process(L, Rr, n, fc);
    if (T.stripType || T.stripDrive > 0.01f) {
        float cut = expMap(clampf(T.stripCut + T.mCut, 0.f, 1.f), 20.f, 20000.f), q = 0.6f + T.stripRes * T.stripRes * 10.f;
        bool filt = T.stripType != 0; float dg = 1.f + T.stripDrive * 3.f; bool dr = T.stripDrive > 0.01f;
        if (filt) { R.stripL.set(T.stripType == 1 ? BQ_LP : BQ_HP, cut, q); R.stripR.coefs(R.stripL); }
        for (int i = 0; i < n; i++) {
            float a = L[i], b = Rr[i];
            if (dr) { a = softClip(a * dg); b = softClip(b * dg); }
            if (filt) { a = R.stripL.proc(a); b = R.stripR.proc(b); }
            L[i] = a; Rr[i] = b;
        }
    }
    if (t == capTrack && capPre) for (int i = 0; i < n; i++) { capBufL[i] = L[i]; capBufR[i] = Rr[i]; }
    float vol = faderToGain(clampf(T.vol + T.mVol, 0.f, 1.f)), pan = clampf(T.pan + T.mPan, -1.f, 1.f);
    float gl = pan > 0 ? 1.f - pan : 1.f, gr = pan < 0 ? 1.f + pan : 1.f;
    float xg = 1.f;
    if (T.xf == 0) xg = std::cos(xfPos * PI_F * 0.5f); else if (T.xf == 2) xg = std::sin(xfPos * PI_F * 0.5f);
    bool on = (T.active && R.audible) || (renderIgnoreMute && renderMaskOn && renderMask[t]);
    float target = on ? vol * xg : 0.f;
    float sa = clampf(T.sendA + T.mSA, 0.f, 1.f), sb = clampf(T.sendB + T.mSB, 0.f, 1.f); sa *= sa; sb *= sb;
    float* dL = T.parent >= 0 ? tbL[T.parent] : mixL; float* dR = T.parent >= 0 ? tbR[T.parent] : mixR;
    float g0 = R.gPrev, pl = 0.f, pr = 0.f;
    for (int i = 0; i < n; i++) {
        float g = g0 + (target - g0) * (float)(i + 1) / (float)n;
        float l = L[i] * g * gl, r = Rr[i] * g * gr;
        if (t == capTrack && !capPre) { capBufL[i] = l; capBufR[i] = r; }
        pl = std::max(pl, std::fabs(l)); pr = std::max(pr, std::fabs(r));
        dL[i] += l; dR[i] += r;
        if (sa > 0.0001f) { retL[0][i] += l * sa; retR[0][i] += r * sa; }
        if (sb > 0.0001f) { retL[1][i] += l * sb; retR[1][i] += r * sb; }
    }
    R.gPrev = target;
    if (pl > mtr[t][0].load()) mtr[t][0].store(pl);
    if (pr > mtr[t][1].load()) mtr[t][1].store(pr);
}

}  // namespace mdaw
