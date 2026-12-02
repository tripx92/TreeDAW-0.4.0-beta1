// EngineRender.cpp - офлайн-рендер: экспорт WAV 16/24 бит 48 кГц (мастер, трек, группа), Bounce и Group Bounce в клип.
#include <unistd.h>
#include <chrono>
#include <memory>
#include <thread>
#include "Engine.h"

namespace mdaw {

namespace {
bool writeAll(int fd, const void* p, size_t n) {
    const uint8_t* b = (const uint8_t*)p;
    while (n > 0) { ssize_t w = ::write(fd, b, n); if (w <= 0) return false; b += w; n -= (size_t)w; }
    return true;
}
void le32(uint8_t* p, uint32_t v) { p[0] = v & 255; p[1] = (v >> 8) & 255; p[2] = (v >> 16) & 255; p[3] = (v >> 24) & 255; }
void le16(uint8_t* p, uint16_t v) { p[0] = v & 255; p[1] = (v >> 8) & 255; }

struct WavOut {
    int fd, bits; bool dither; Rng rng; long long frames = 0; bool ok = true; std::vector<uint8_t> buf;
    WavOut(int f, int b, bool d) : fd(f), bits(b == 16 ? 16 : b == 32 ? 32 : 24), dither(d) { rng.seed(31337); ok = header(0); }
    bool header(long long n) {
        uint8_t h[44]; int bytes = bits / 8; uint32_t data = (uint32_t)(n * 2 * bytes);
        std::memcpy(h, "RIFF", 4); le32(h + 4, 36 + data); std::memcpy(h + 8, "WAVEfmt ", 8); le32(h + 16, 16);
        le16(h + 20, bits == 32 ? 3 : 1); le16(h + 22, 2); le32(h + 24, SR); le32(h + 28, SR * 2 * bytes); le16(h + 32, (uint16_t)(2 * bytes)); le16(h + 34, (uint16_t)bits);
        std::memcpy(h + 36, "data", 4); le32(h + 40, data);
        return writeAll(fd, h, 44);
    }
    void put(const float* in, int n, float gain) {
        int bytes = bits / 8; buf.resize((size_t)n * 2 * bytes); uint8_t* o = buf.data();
        for (int i = 0; i < n * 2; i++) {
            if (bits == 32) { float f = in[i] * gain; std::memcpy(o, &f, 4); o += 4; continue; }   // 32-bit float, без ограничения
            float x = clampf(in[i] * gain, -1.f, 1.f);
            if (bits == 16) {
                float d = dither ? (rng.uni() - rng.uni()) : 0.f;
                int v = (int)std::lround(x * 32767.f + d); v = std::max(-32768, std::min(32767, v));
                le16(o, (uint16_t)(int16_t)v); o += 2;
            } else {
                int v = (int)std::lround(x * 8388607.f); v = std::max(-8388608, std::min(8388607, v));
                o[0] = v & 255; o[1] = (v >> 8) & 255; o[2] = (v >> 16) & 255; o += 3;
            }
        }
        if (ok) ok = writeAll(fd, buf.data(), buf.size());
        frames += n;
    }
    void finish() { if (::lseek(fd, 0, SEEK_SET) == 0) header(frames); }
};

struct Saved {
    TrackRT rt[MAX_TRACKS]; double beat, bpm; bool playing; long long lastQ, lastBi;
};
}  // namespace

void Engine::resetAllFx() {
    for (int t = 0; t < MAX_TRACKS; t++) {
        if (!trk[t].exists) continue;
        for (auto* f : trk[t].fx) if (f) f->reset();
        if (trk[t].inst) trk[t].inst->allOff();
        rt[t].tailL = rt[t].tailR = 0.f; rt[t].stripL.reset(); rt[t].stripR.reset();
    }
    limiter.reset(); reverb.reset(); pingpong.reset(); clickEnv = 0.f;
}

long long Engine::renderCore(const RenderJob& job, const std::function<void(const float*, int)>& sink) {
    offline.store(true);
    while (busy.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    std::unique_ptr<Saved> sv(new Saved());
    for (int t = 0; t < MAX_TRACKS; t++) sv->rt[t] = rt[t];
    sv->beat = beat; sv->bpm = bpm; sv->playing = playing; sv->lastQ = lastQ; sv->lastBi = lastBi;
    Cmd cm; while (cmds.pop(cm)) applyCmd(cm);
    if (orderDirty) rebuildOrder();

    bool mask[MAX_TRACKS];
    renderMaskOn = job.source == 1 && job.srcTrack >= 0 && job.srcTrack < MAX_TRACKS && trk[job.srcTrack].exists;
    renderIgnoreMute = renderMaskOn && job.ignoreMute;
    capTrack = renderMaskOn ? job.srcTrack : -1; capPre = job.preFader;
    for (int t = 0; t < MAX_TRACKS; t++) {
        mask[t] = !renderMaskOn;
        if (renderMaskOn && trk[t].exists) { int p = t, g = 0; while (p >= 0 && g++ < 20) { if (p == job.srcTrack) { mask[t] = true; break; } p = trk[p].parent; } }
        renderMask[t] = mask[t];
    }
    resetAllFx(); rng.seed(2024);
    for (int t = 0; t < MAX_TRACKS; t++) for (auto& m : trk[t].mod) { m.phase = 0; m.lastPh = 0; m.rng.seed(100 + t); }
    playing = true; lastQ = -1; lastBi = -1;
    bool sArrOn = arrOn, sArrRec = arrRec; double sArrPrev = arrPrev;
    if (job.startScene == -2) {   // экспорт диапазона Arrangement
        beat = arrExportStart.load(); arrOn = arr != nullptr; arrRec = false; arrPrev = -1.0;
        for (int t = 0; t < MAX_TRACKS; t++) if (trk[t].exists) { stopNow(t); rt[t].recState = 0; rt[t].gPrev = 0.f; }
    }
    if (job.startScene >= 0) {
        beat = 0;
        for (int t = 0; t < MAX_TRACKS; t++) if (trk[t].exists) { stopNow(t); rt[t].recState = 0; rt[t].gPrev = 0.f; }
        launchScene(job.startScene, true, renderMaskOn ? mask : nullptr);
    }
    const int B = 512;
    std::vector<float> tmp((size_t)B * 2), cap((size_t)B * 2);
    capOut = renderMaskOn ? cap.data() : nullptr;
    double startBeat = beat; long long total = 0;
    while (!cancel.load()) {
        double fpb = 60.0 * SR / bpm, remB = job.beats - (beat - startBeat);
        if (remB <= 1e-9) break;
        int n = (int)std::max<long long>(1, std::min<long long>(B, (long long)std::llround(remB * fpb)));
        runFrames(tmp.data(), n, nullptr, 0);
        sink(renderMaskOn ? cap.data() : tmp.data(), n); total += n;
        progress.store(passOff + passScale * (float)std::min(1.0, (beat - startBeat) / std::max(1e-6, job.beats)));
    }
    long long tail = (long long)(job.tailSec * SR);
    if (tail > 0 && !cancel.load()) {
        for (int t = 0; t < MAX_TRACKS; t++) if (trk[t].exists) stopNow(t);
        while (tail > 0 && !cancel.load()) { int n = (int)std::min<long long>(B, tail); runFrames(tmp.data(), n, nullptr, 0); sink(renderMaskOn ? cap.data() : tmp.data(), n); total += n; tail -= n; }
    }
    capOut = nullptr; capTrack = -1; renderMaskOn = false; renderIgnoreMute = false;
    arrOn = sArrOn; arrRec = sArrRec; arrPrev = sArrPrev;
    resetAllFx();
    for (int t = 0; t < MAX_TRACKS; t++) rt[t] = sv->rt[t];
    beat = sv->beat; bpm = sv->bpm; playing = sv->playing; lastQ = sv->lastQ; lastBi = sv->lastBi;
    for (int t = 0; t < MAX_TRACKS; t++) if (trk[t].exists && trk[t].inst) trk[t].inst->allOff();
    offline.store(false);
    return total;
}

int Engine::renderToFd(const RenderJob& job, int fd) {
    cancel.store(false); progress.store(0.f);
    float gain = 1.f;
    if (job.normalize) {
        float peak = 0.f; passOff = 0.f; passScale = 0.5f;
        renderCore(job, [&](const float* b, int n) { for (int i = 0; i < n * 2; i++) peak = std::max(peak, std::fabs(b[i])); });
        gain = peak > 1e-6f ? 0.95f / peak : 1.f; passOff = 0.5f;
    } else passOff = 0.f;
    WavOut w(fd, job.bits, job.dither && job.bits == 16);
    long long total = renderCore(job, [&](const float* b, int n) { w.put(b, n, gain); });
    w.finish();
    passOff = 0.f; passScale = 1.f; progress.store(cancel.load() ? 0.f : 1.f);
    return w.ok && !cancel.load() ? (int)total : -1;
}

int Engine::bounceToClip(const RenderJob& job, int dstTrack, int dstSlot) {
    cancel.store(false); progress.store(0.f); passOff = 0.f; passScale = 1.f;
    std::vector<float> data; data.reserve((size_t)(job.beats * 30000.0));
    long long total = renderCore(job, [&](const float* b, int n) { data.insert(data.end(), b, b + (size_t)n * 2); });
    progress.store(1.f);
    if (cancel.load() || total < 64 || dstTrack < 0 || dstTrack >= MAX_TRACKS || dstSlot < 0 || dstSlot >= MAX_SCENES) return -1;
    long long tailFr = (long long)(job.tailSec * SR), loopFr = std::max(1LL, total - tailFr);
    SampleData* sd = new SampleData((int)total, true);
    for (long long i = 0; i < total; i++) { sd->l[i] = data[(size_t)i * 2]; sd->r[i] = data[(size_t)i * 2 + 1]; }
    ClipCfg* cfg = new ClipCfg();
    cfg->type = 1; cfg->sample = sd; cfg->lenBeats = (float)job.beats; cfg->srcBpm = (float)(60.0 * job.beats * SR / (double)loopFr); cfg->warpMode = WM_COMPLEX;
    cmd(OP_CLIP_PUT, dstTrack, dstSlot, 0, 0, 0, cfg);
    return (int)total;
}

}  // namespace mdaw
