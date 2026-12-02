#include "treedaw_api.h"
#include <cstdio>
#include <cmath>
#include <vector>
#define CHECK(c) do { if (!(c)) { printf("FAIL %s line %d\n", #c, __LINE__); fails++; } } while (0)
int main() {
    int fails = 0;
    TdawEngine* e = tdaw_create(); tdaw_build_demo(e);
    tdaw_cmd(e, 1, 0, 0, 0, 0, 0);
    // дорожка 0: вход напрямую (Monitor In) + фильтр канала ФНЧ
    tdaw_cmd(e, 20, 5, 8, 0, 0.f, 0);   // T_MON = In (дорожка 5 - аудио)
    tdaw_cmd(e, 20, 5, 9, 0, 1.f, 0);   // T_STRIP = LP
    const int N = 512; std::vector<float> out(N * 2), in(N);
    auto finite = [&](const std::vector<float>& v) { for (float x : v) if (!std::isfinite(x) || std::fabs(x) > 1.0001f) return false; return true; };
    // 1. нормальный сигнал
    for (int i = 0; i < N; i++) in[i] = 0.3f * std::sin(i * 0.05f);
    for (int b = 0; b < 20; b++) { tdaw_process(e, out.data(), N, in.data(), 1); CHECK(finite(out)); }
    // 2. ядовитый вход: NaN и Inf
    for (int i = 0; i < N; i++) in[i] = (i % 7 == 0) ? NAN : INFINITY;
    for (int b = 0; b < 3; b++) { tdaw_process(e, out.data(), N, in.data(), 1); CHECK(finite(out)); }
    // 3. после яда чистый сигнал снова слышен (без сброса состояния фильтра выход остался бы NaN навсегда)
    for (int i = 0; i < N; i++) in[i] = 0.3f * std::sin(i * 0.05f);
    double energy = 0; bool ok = true;
    for (int b = 0; b < 40; b++) { tdaw_process(e, out.data(), N, in.data(), 1); ok = ok && finite(out); for (float x : out) energy += x * x; }
    CHECK(ok); CHECK(energy > 1.0);
    // 4. огромные значения ограничиваются
    for (int i = 0; i < N; i++) in[i] = 1e5f * std::sin(i * 0.05f);
    for (int b = 0; b < 5; b++) { tdaw_process(e, out.data(), N, in.data(), 1); CHECK(finite(out)); }
    // 5. нулевой и нестандартные размеры блоков
    for (int n : {1, 2, 3, 63, 64, 65, 127, 4095, 4096}) { std::vector<float> o(n * 2 + 4, 7.f); tdaw_process(e, o.data(), n, nullptr, 0); for (int i = 0; i < n * 2; i++) CHECK(std::isfinite(o[i])); }
    tdaw_destroy(e);
    printf(fails ? "FAILED %d\n" : "ALL OK\n", fails);
    return fails != 0;
}
