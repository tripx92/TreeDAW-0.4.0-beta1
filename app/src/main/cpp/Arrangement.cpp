// Arrangement.cpp - линейный таймлайн: воспроизведение размещённых клипов, автоматизация, приём данных от UI.
#include "Engine.h"
#include "Stems.h"

namespace mdaw {

bool Engine::splitStems(int t, int s, const int* dst) {
    if (t < 0 || t >= MAX_TRACKS || s < 0 || s >= MAX_SCENES || clips[t][s].type != 1 || !clips[t][s].sample) return false;
    SampleData* sd = clips[t][s].sample;
    sd->refs.fetch_add(1);
    int n = std::min(sd->frames, SR * 120); float bars = clips[t][s].lenBeats / 4.f;
    std::vector<float> l(sd->l, sd->l + n), r(sd->r, sd->r + n);
    sampleRelease(sd);
    std::array<std::vector<float>, 8> o;
    if (!stems::split(l, r, o, (float)SR)) return false;
    for (int k = 0; k < 4; k++) {
        if (dst[k] < 0 || dst[k] >= MAX_TRACKS || !trk[dst[k]].exists) return false;
        std::vector<float> inter((size_t)n * 2); for (int i = 0; i < n; i++) { inter[(size_t)i * 2] = o[k * 2][i]; inter[(size_t)i * 2 + 1] = o[k * 2 + 1][i]; }
        if (!setClipAudio(dst[k], s, inter.data(), n, 2, SR, bars)) return false;
    }
    return true;
}

int Engine::waveform(int t, int s, int bins, float* out) {
    if (t < 0 || t >= MAX_TRACKS || s < 0 || s >= MAX_SCENES || clips[t][s].type != 1 || !clips[t][s].sample || bins < 1) return 0;
    const SampleData* sd = clips[t][s].sample; int n = sd->frames;
    for (int b = 0; b < bins; b++) {
        long long a = (long long)n * b / bins, e = std::max(a + 1, (long long)n * (b + 1) / bins); float mn = 1e9f, mx = -1e9f;
        long long step = std::max<long long>(1, (e - a) / 64);
        for (long long i = a; i < e && i < n; i += step) { float v = 0.5f * (sd->l[i] + sd->r[i]); mn = std::min(mn, v); mx = std::max(mx, v); }
        out[b * 2] = mn > 1e8f ? 0.f : mn; out[b * 2 + 1] = mx < -1e8f ? 0.f : mx;
    }
    return n;
}

bool Engine::setArrangement(const float* pl, int nP, const float* ln, int lf) {
    Arr* a = new Arr();
    nP = std::min(nP, ARR_MAX_PLACE);
    for (int i = 0; i < nP; i++) {
        ArrPlace p{(int)pl[i * 4], (int)pl[i * 4 + 1], pl[i * 4 + 2], pl[i * 4 + 3]};
        if (p.track < 0 || p.track >= MAX_TRACKS || p.scene < 0 || p.scene >= MAX_SCENES || p.len <= 0.f || p.start < 0.f) continue;
        a->pl[a->nPlace++] = p;
    }
    std::sort(a->pl, a->pl + a->nPlace, [](const ArrPlace& x, const ArrPlace& y) { return x.start < y.start; });
    int i = 0;
    while (i + 3 <= lf && a->nLane < ARR_MAX_LANES) {
        ArrLane& L = a->lane[a->nLane]; L.track = (int)ln[i]; L.param = (int)ln[i + 1]; int n = (int)ln[i + 2]; i += 3;
        if (n < 0 || i + n * 2 > lf) break;
        L.n = std::min(n, ARR_MAX_PTS);
        for (int k = 0; k < L.n; k++) L.pts[k] = ArrPt{ln[i + k * 2], ln[i + k * 2 + 1]};
        i += n * 2;
        std::sort(L.pts, L.pts + L.n, [](const ArrPt& x, const ArrPt& y) { return x.beat < y.beat; });
        if (L.track >= 0 && L.track < MAX_TRACKS && L.n > 0) a->nLane++;
    }
    cmd(OP_ARR_PUT, 0, 0, 0, 0, 0, a);
    return true;
}

void Engine::analyzerStats(float* o) { o[0] = an.momentary.load(); o[1] = an.shortTerm.load(); o[2] = an.integrated(); o[3] = an.truePeakDb.load(); }

int Engine::pollArrEvents(float* out, int maxEv) {
    int n = 0; ArrEv e;
    while (n < maxEv && arrEv.pop(e)) { out[n * 3] = (float)e.track; out[n * 3 + 1] = (float)e.slot; out[n * 3 + 2] = e.beat; n++; }
    return n;
}

// вызывается в аудио-потоке в начале чанка [b0, b1)
void Engine::arrangementStep(double b0, double b1) {
    const Arr& A = *arr;
    bool jumped = arrPrev < 0.0 || std::fabs(b0 - arrPrev) > 1e-6;
    for (int i = 0; i < A.nPlace; i++) {
        const ArrPlace& p = A.pl[i];
        int t = p.track; if (!trk[t].exists || clips[t][p.scene].type == 0) continue;
        double end = (double)p.start + p.len;
        if (jumped) {   // старт воспроизведения / перемотка: входим в клип, который сейчас «звучит» на таймлайне
            if (b0 >= p.start - 1e-9 && b0 < end - 1e-9) {
                startClip(t, p.scene, LG_OFF);
                double cl = std::max(0.25f, clips[t][p.scene].lenBeats);
                rt[t].clipBeat = std::fmod(b0 - p.start, cl); rt[t].fadeIn = rt[t].clipBeat > 0 ? 1.f : 0.f;
            }
        } else {
            if (p.start >= b0 - 1e-9 && p.start < b1 - 1e-9) startClip(t, p.scene, LG_OFF);
            else if (end > b0 + 1e-9 && end <= b1 + 1e-9 && rt[t].playing == p.scene) {
                bool nextStarts = false;   // если сразу за этим клипом начинается другой на той же дорожке - не гасим
                for (int k = 0; k < A.nPlace; k++) if (A.pl[k].track == t && std::fabs(A.pl[k].start - end) < 1e-4) nextStarts = true;
                if (!nextStarts) stopNow(t);
            }
        }
    }
    if (jumped) {   // дорожки, которых нет на таймлайне в этой точке, замолкают
        for (int t = 0; t < MAX_TRACKS; t++) {
            if (!trk[t].exists || trk[t].type == TT_GROUP || rt[t].playing < 0) continue;
            bool covered = false;
            for (int i = 0; i < A.nPlace; i++) if (A.pl[i].track == t && b0 >= A.pl[i].start - 1e-9 && b0 < A.pl[i].start + A.pl[i].len - 1e-9) { covered = true; break; }
            if (!covered) stopNow(t);
        }
    }
    arrPrev = b1;
}

void Engine::applyAutomation(double b) {
    const Arr& A = *arr;
    for (int i = 0; i < A.nLane; i++) {
        const ArrLane& L = A.lane[i]; int t = L.track; if (!trk[t].exists || L.n == 0) continue;
        float v;
        if (b <= L.pts[0].beat) v = L.pts[0].value;
        else if (b >= L.pts[L.n - 1].beat) v = L.pts[L.n - 1].value;
        else {
            int k = 0; while (k + 1 < L.n && L.pts[k + 1].beat <= b) k++;
            double span = L.pts[k + 1].beat - L.pts[k].beat; float f = span > 1e-9 ? (float)((b - L.pts[k].beat) / span) : 0.f;
            v = L.pts[k].value + (L.pts[k + 1].value - L.pts[k].value) * f;
        }
        Track& T = trk[t];
        switch (L.param) {
            case 0: T.vol = clampf(v, 0.f, 1.f); break;
            case 1: T.pan = clampf(v, -1.f, 1.f); break;
            case 2: T.sendA = clampf(v, 0.f, 1.f); break;
            case 3: T.sendB = clampf(v, 0.f, 1.f); break;
            case 4: T.stripCut = clampf(v, 0.f, 1.f); break;
        }
    }
}

}  // namespace mdaw
