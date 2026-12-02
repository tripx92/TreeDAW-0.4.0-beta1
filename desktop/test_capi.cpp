#include "treedaw_api.h"
#include "Params.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <set>
#include <string>
#define CHECK(c) do { if (!(c)) { printf("FAIL %s line %d\n", #c, __LINE__); fails++; } } while (0)
int main() {
    int fails = 0;
    CHECK(tdaw_api_version() == 1);
    // 1. реестр: уникальные ключи и индексы, дефолт внутри диапазона
    std::set<std::string> keys; int total = 0;
    for (int sc = 0; sc < 4; sc++) {
        std::set<int> idxs;
        for (int i = 0; i < tdaw_param_count(sc); i++) {
            TdawParamInfo p; CHECK(tdaw_param_info(sc, i, &p));
            CHECK(keys.insert(p.key).second); CHECK(idxs.insert(p.idx).second);
            CHECK(p.def >= p.lo && p.def <= p.hi); CHECK(p.hi > p.lo); CHECK(p.name && p.hint && p.hint[0]); total++;
        }
    }
    printf("params: %d\n", total);
    CHECK(!tdaw_param_info(0, 99, nullptr)); TdawParamInfo tmp; CHECK(!tdaw_param_info(0, 99, &tmp));
    // 2. ID кодирование
    uint32_t id = tdaw_param_id(TDAW_SCOPE_TRACK, 37, 10);
    CHECK(mdaw::params::idScope(id) == 0 && mdaw::params::idObject(id) == 37 && mdaw::params::idParam(id) == 10);
    // 3. форматирование
    char b[48];
    tdaw_param_format(tdaw_param_id(0, 0, 0), 0.85f, b, 48); CHECK(!strcmp(b, "0.0 dB"));
    tdaw_param_format(tdaw_param_id(0, 0, 0), 1.0f, b, 48); CHECK(!strcmp(b, "6.0 dB"));
    tdaw_param_format(tdaw_param_id(0, 0, 0), 0.0f, b, 48); CHECK(!strcmp(b, "-inf"));
    tdaw_param_format(tdaw_param_id(0, 0, 1), -0.35f, b, 48); CHECK(!strcmp(b, "L35%"));
    tdaw_param_format(tdaw_param_id(0, 0, 1), 0.f, b, 48); CHECK(!strcmp(b, "C"));
    tdaw_param_format(tdaw_param_id(0, 0, 10), 1.f, b, 48); CHECK(!strcmp(b, "20.00 kHz"));
    tdaw_param_format(tdaw_param_id(0, 0, 10), 0.f, b, 48); CHECK(!strcmp(b, "20 Hz"));
    tdaw_param_format(tdaw_param_id(0, 0, 6), 2.f, b, 48); CHECK(!strcmp(b, "B"));
    tdaw_param_format(tdaw_param_id(0, 0, 8), 0.f, b, 48); CHECK(!strcmp(b, "In"));
    tdaw_param_format(tdaw_param_id(2, 0, 1), 0.2f, b, 48); CHECK(!strcmp(b, "1/8"));
    tdaw_param_format(tdaw_param_id(2, 0, 1), 0.99f, b, 48); CHECK(!strcmp(b, "1 Bar"));
    tdaw_param_format(tdaw_param_id(3, 0, 2), -0.3f, b, 48); CHECK(!strcmp(b, "-0.3 dB"));
    CHECK(tdaw_param_format(tdaw_param_id(0, 0, 99), 0.f, b, 48) == -1);
    // 4. команды доходят до движка и меняют звук
    TdawEngine* e = tdaw_create(); tdaw_build_demo(e);
    tdaw_cmd(e, 1 /*PLAY*/, 0, 0, 0, 0, 0);
    tdaw_cmd(e, 14 /*LAUNCH_SCENE*/, 2, 0, 0, 0, 0);   // сцена Drop демо-сета
    std::vector<float> out(512 * 2);
    auto rms = [&](int blocks) { double a = 0; long n = 0; for (int i = 0; i < blocks; i++) { tdaw_process(e, out.data(), 512, nullptr, 0); for (float v : out) { a += v * v; n++; } } return std::sqrt(a / n); };
    double loud = rms(200);
    CHECK(tdaw_param_set(e, tdaw_param_id(3, 0, 0), 0.f));       // master volume -> тишина
    rms(10); double quiet = rms(100);
    CHECK(tdaw_param_set_norm(e, tdaw_param_id(3, 0, 0), 0.85f / 1.f));
    rms(10); double back = rms(100);
    printf("rms loud=%.4f quiet=%.6f back=%.4f\n", loud, quiet, back);
    CHECK(loud > 0.001); CHECK(quiet < loud * 0.01); CHECK(back > loud * 0.5);
    CHECK(!tdaw_param_set(e, tdaw_param_id(0, 0, 99), 1.f));
    // 5. вне диапазона: обрезается, движок не падает
    CHECK(tdaw_param_set(e, tdaw_param_id(0, 0, 1), 55.f)); CHECK(tdaw_param_set(e, tdaw_param_id(0, 5000, 0), 0.5f));
    rms(20);
    tdaw_destroy(e);
    printf(fails ? "FAILED %d\n" : "ALL OK\n", fails);
    return fails != 0;
}
