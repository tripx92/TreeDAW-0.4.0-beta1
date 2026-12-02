// Stems.h - разделение микса на 4 стэма (Drums / Bass / Vocals / Other) средствами DSP (не нейросеть):
//   HPSS (медианная фильтрация спектрограммы: гармоническая / ударная части) + разделение по частоте (бас)
//   + выделение центра стерео-панорамы в полосе голоса. Сумма четырёх стэмов равна исходному сигналу.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace stems {

using cf = std::complex<float>;

inline void fft(std::vector<cf>& a, bool inv) {
    int n = (int)a.size();
    for (int i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (int len = 2; len <= n; len <<= 1) {
        float ang = 2.f * 3.14159265358979f / len * (inv ? 1 : -1); cf wl(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) { cf w(1.f, 0.f); for (int k = 0; k < len / 2; k++) { cf u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl; } }
    }
    if (inv) for (auto& x : a) x /= (float)n;
}

constexpr int NF = 2048, HOP = 512, NB = NF / 2 + 1, MW = 17;

struct Spec { std::vector<std::vector<cf>> fr; };

inline Spec stft(const std::vector<float>& x, const std::vector<float>& win, int nFrames) {
    Spec s; s.fr.assign(nFrames, std::vector<cf>(NB)); std::vector<cf> buf(NF);
    for (int f = 0; f < nFrames; f++) {
        long long off = (long long)f * HOP - NF / 2 + HOP;   // центрируем, чтобы края были покрыты
        for (int i = 0; i < NF; i++) { long long p = off + i; buf[i] = cf((p >= 0 && p < (long long)x.size() ? x[p] : 0.f) * win[i], 0.f); }
        fft(buf, false); for (int k = 0; k < NB; k++) s.fr[f][k] = buf[k];
    }
    return s;
}
inline std::vector<float> istft(const Spec& s, int len, const std::vector<float>& win) {
    std::vector<float> out(len, 0.f), norm(len, 0.f); std::vector<cf> buf(NF);
    for (size_t f = 0; f < s.fr.size(); f++) {
        for (int k = 0; k < NB; k++) buf[k] = s.fr[f][k];
        for (int k = 1; k < NF / 2; k++) buf[NF - k] = std::conj(buf[k]);
        fft(buf, true);
        long long off = (long long)f * HOP - NF / 2 + HOP;
        for (int i = 0; i < NF; i++) { long long p = off + i; if (p >= 0 && p < len) { out[p] += buf[i].real() * win[i]; norm[p] += win[i] * win[i]; } }
    }
    for (int i = 0; i < len; i++) if (norm[i] > 1e-6f) out[i] /= norm[i];
    return out;
}

inline float ramp(float x, float a, float b) { return x <= a ? 0.f : x >= b ? 1.f : (x - a) / (b - a); }

// l, r -> out[0..3] = Drums, Bass, Vocals, Other (каждый стерео). Возвращает false для слишком коротких данных.
inline bool split(const std::vector<float>& l, const std::vector<float>& r, std::array<std::vector<float>, 8>& out, float sr = 48000.f) {
    int len = (int)l.size(); if (len < NF * 2) return false;
    std::vector<float> win(NF); for (int i = 0; i < NF; i++) win[i] = 0.5f - 0.5f * std::cos(2.f * 3.14159265f * i / NF);
    int nFr = (len + HOP - 1) / HOP + NF / HOP;
    Spec L = stft(l, win, nFr), R = stft(r, win, nFr);
    // магнитуда микса
    std::vector<std::vector<float>> mag(nFr, std::vector<float>(NB));
    for (int f = 0; f < nFr; f++) for (int k = 0; k < NB; k++) mag[f][k] = std::abs(L.fr[f][k]) + std::abs(R.fr[f][k]);
    std::vector<std::vector<float>> H(nFr, std::vector<float>(NB)), P = H;
    std::vector<float> tmp(MW);
    for (int f = 0; f < nFr; f++) for (int k = 0; k < NB; k++) {      // гармоническая: медиана по времени
        int c = 0; for (int d = -MW / 2; d <= MW / 2; d++) { int ff = std::max(0, std::min(nFr - 1, f + d)); tmp[c++] = mag[ff][k]; }
        std::nth_element(tmp.begin(), tmp.begin() + MW / 2, tmp.end()); H[f][k] = tmp[MW / 2];
    }
    for (int f = 0; f < nFr; f++) for (int k = 0; k < NB; k++) {      // ударная: медиана по частоте
        int c = 0; for (int d = -MW / 2; d <= MW / 2; d++) { int kk = std::max(0, std::min(NB - 1, k + d)); tmp[c++] = mag[f][kk]; }
        std::nth_element(tmp.begin(), tmp.begin() + MW / 2, tmp.end()); P[f][k] = tmp[MW / 2];
    }
    Spec o[4][2]; for (int s = 0; s < 4; s++) for (int c = 0; c < 2; c++) o[s][c].fr.assign(nFr, std::vector<cf>(NB));
    for (int f = 0; f < nFr; f++) for (int k = 0; k < NB; k++) {
        float h2 = H[f][k] * H[f][k], p2 = P[f][k] * P[f][k], den = h2 + p2 + 1e-12f, mh = h2 / den, mp = p2 / den;
        float hz = k * sr / NF;
        float fb = 1.f - ramp(hz, 150.f, 260.f);                              // бас: гармоника ниже ~200 Гц
        cf a = L.fr[f][k], b = R.fr[f][k];
        float sum = std::abs(a + b), dif = std::abs(a - b), cen = std::max(0.f, 1.f - dif / (sum + 1e-9f)); cen *= cen;
        float band = ramp(hz, 180.f, 320.f) * (1.f - ramp(hz, 4500.f, 8000.f));
        float vw = cen * band;
        float w[4] = {mp, mh * fb, mh * (1.f - fb) * vw, mh * (1.f - fb) * (1.f - vw)};   // сумма = 1
        for (int s = 0; s < 4; s++) { o[s][0].fr[f][k] = a * w[s]; o[s][1].fr[f][k] = b * w[s]; }
    }
    for (int s = 0; s < 4; s++) { out[s * 2] = istft(o[s][0], len, win); out[s * 2 + 1] = istft(o[s][1], len, win); }
    return true;
}

}  // namespace stems
