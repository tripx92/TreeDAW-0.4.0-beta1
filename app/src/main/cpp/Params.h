// Params.h - единый реестр параметров движка (собственная реализация).
// Один источник правды: стабильные ID, диапазоны, значения по умолчанию, единицы и форматирование.
// Им пользуются UI (подписи, значения ручек, подсказки), автоматизация, MIDI Learn и тесты.
// Файл не зависит от Android.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "DSP.h"

namespace mdaw { namespace params {

enum Scope { SC_TRACK = 0, SC_RETURN_A = 1, SC_RETURN_B = 2, SC_MASTER = 3, SC_COUNT = 4 };
enum Unit { U_NORM = 0, U_DB, U_PAN, U_HZ, U_BOOL, U_ENUM, U_PERCENT };

struct Desc {
    int idx;                 // номер параметра внутри команды движка (OP_TRK_SET / OP_RET_SET / OP_MASTER_SET)
    const char* key;         // стабильный строковый ключ ("track.vol")
    const char* name;        // подпись для UI
    float lo, hi, def;       // диапазон и значение по умолчанию (в "plain"-единицах движка)
    Unit unit;
    const char* hint;        // короткая подсказка (для режима "?")
    const char* labels;      // для U_ENUM: варианты через '|'
};

static const Desc TRACK[] = {
    {0,  "track.vol",    "Volume",   0.f, 1.f, 0.85f, U_DB,      "Громкость дорожки. 0 дБ на 85% хода фейдера.", nullptr},
    {1,  "track.pan",    "Pan",     -1.f, 1.f, 0.f,   U_PAN,     "Панорама дорожки. L100% - R100%.", nullptr},
    {2,  "track.sendA",  "Send A",   0.f, 1.f, 0.f,   U_PERCENT, "Посыл на Return A (реверб).", nullptr},
    {3,  "track.sendB",  "Send B",   0.f, 1.f, 0.f,   U_PERCENT, "Посыл на Return B (дилей).", nullptr},
    {4,  "track.active", "Activator",0.f, 1.f, 1.f,   U_BOOL,    "Включение дорожки (выкл = Mute).", nullptr},
    {5,  "track.solo",   "Solo",     0.f, 1.f, 0.f,   U_BOOL,    "Слушать только эту дорожку.", nullptr},
    {6,  "track.xf",     "Crossfader",0.f, 2.f, 1.f,  U_ENUM,    "Назначение на кроссфейдер.", "A|-|B"},
    {7,  "track.arm",    "Arm",      0.f, 1.f, 0.f,   U_BOOL,    "Готовность к записи с входа.", nullptr},
    {8,  "track.mon",    "Monitor",  0.f, 2.f, 1.f,   U_ENUM,    "Прослушивание входа: In / Auto / Off.", "In|Auto|Off"},
    {9,  "track.strip",  "Filter",   0.f, 2.f, 0.f,   U_ENUM,    "Фильтр канала: выкл / ФНЧ / ФВЧ.", "Off|LP|HP"},
    {10, "track.cut",    "Cutoff",   0.f, 1.f, 0.6f,  U_HZ,      "Частота среза фильтра, 20 Гц - 20 кГц.", nullptr},
    {11, "track.res",    "Resonance",0.f, 1.f, 0.2f,  U_PERCENT, "Резонанс фильтра.", nullptr},
    {12, "track.drive",  "Drive",    0.f, 1.f, 0.f,   U_PERCENT, "Мягкий сатуратор канала.", nullptr},
};
static const Desc RETURN_A[] = {
    {0, "retA.vol",  "Volume", 0.f, 1.f, 0.85f, U_DB,      "Громкость Return A.", nullptr},
    {1, "retA.size", "Size",   0.f, 1.f, 0.5f,  U_PERCENT, "Размер комнаты реверберации.", nullptr},
    {2, "retA.damp", "Damp",   0.f, 1.f, 0.5f,  U_PERCENT, "Поглощение высоких частот в хвосте.", nullptr},
};
static const Desc RETURN_B[] = {
    {0, "retB.vol",  "Volume", 0.f, 1.f, 0.85f, U_DB,      "Громкость Return B.", nullptr},
    {1, "retB.time", "Time",   0.f, 1.f, 0.5f,  U_ENUM,    "Длительность задержки от темпа.", "1/16|1/8|1/8D|1/4|1/4D|1/2|1 Bar"},
    {2, "retB.fdbk", "Feedback",0.f, 1.f, 0.4f, U_PERCENT, "Обратная связь дилея.", nullptr},
    {3, "retB.tone", "Tone",   0.f, 1.f, 0.5f,  U_PERCENT, "Тембр повторов.", nullptr},
};
static const Desc MASTER[] = {
    {0, "master.vol",   "Volume",   0.f, 1.f, 0.85f, U_DB,      "Общая громкость.", nullptr},
    {1, "master.xf",    "Crossfader",0.f, 1.f, 0.5f, U_NORM,    "Кроссфейдер A-B (равная мощность).", nullptr},
    {2, "master.ceil",  "Ceiling", -12.f, 0.f, -0.3f, U_DB,     "Потолок лимитера, дБ.", nullptr},
    {3, "master.limit", "Limiter",  0.f, 1.f, 1.f,   U_BOOL,    "Лимитер мастера.", nullptr},
    {4, "master.click", "Click",    0.f, 1.f, 0.5f,  U_PERCENT, "Громкость метронома.", nullptr},
};

inline int count(int scope) {
    switch (scope) {
        case SC_TRACK: return (int)(sizeof(TRACK) / sizeof(Desc));
        case SC_RETURN_A: return (int)(sizeof(RETURN_A) / sizeof(Desc));
        case SC_RETURN_B: return (int)(sizeof(RETURN_B) / sizeof(Desc));
        case SC_MASTER: return (int)(sizeof(MASTER) / sizeof(Desc));
    }
    return 0;
}
inline const Desc* table(int scope) {
    switch (scope) { case SC_TRACK: return TRACK; case SC_RETURN_A: return RETURN_A; case SC_RETURN_B: return RETURN_B; case SC_MASTER: return MASTER; }
    return nullptr;
}
inline const Desc* find(int scope, int idx) {
    const Desc* t = table(scope); int n = count(scope);
    for (int i = 0; i < n; i++) if (t[i].idx == idx) return &t[i];
    return nullptr;
}

// ID: [scope:4][object:16][param:12]; object = номер дорожки (для SC_TRACK), иначе 0.
inline uint32_t makeId(int scope, int obj, int idx) { return ((uint32_t)(scope & 15) << 28) | ((uint32_t)(obj & 0xFFFF) << 12) | (uint32_t)(idx & 0xFFF); }
inline int idScope(uint32_t id) { return (int)(id >> 28); }
inline int idObject(uint32_t id) { return (int)((id >> 12) & 0xFFFF); }
inline int idParam(uint32_t id) { return (int)(id & 0xFFF); }
inline const Desc* findId(uint32_t id) { return find(idScope(id), idParam(id)); }

inline float clampToRange(const Desc& d, float v) { return v < d.lo ? d.lo : (v > d.hi ? d.hi : v); }
inline float toNorm(const Desc& d, float v) { return d.hi > d.lo ? (clampToRange(d, v) - d.lo) / (d.hi - d.lo) : 0.f; }
inline float fromNorm(const Desc& d, float n) { n = n < 0.f ? 0.f : (n > 1.f ? 1.f : n); return d.lo + n * (d.hi - d.lo); }

// Текст значения для UI. Возвращает длину записанной строки.
inline int format(const Desc& d, float v, char* buf, int n) {
    v = clampToRange(d, v);
    switch (d.unit) {
        case U_DB: { float db = (d.hi <= 0.f + 1e-6f && d.lo < 0.f) ? v : faderToDb(v);
                     return db <= -60.f ? std::snprintf(buf, n, "-inf") : std::snprintf(buf, n, "%.1f dB", db); }
        case U_PAN: { int p = (int)std::lround(std::fabs(v) * 100.f); return p == 0 ? std::snprintf(buf, n, "C") : std::snprintf(buf, n, "%c%d%%", v < 0 ? 'L' : 'R', p); }
        case U_HZ: { float hz = expMap(v, 20.f, 20000.f); return hz >= 1000.f ? std::snprintf(buf, n, "%.2f kHz", hz / 1000.f) : std::snprintf(buf, n, "%.0f Hz", hz); }
        case U_BOOL: return std::snprintf(buf, n, v > 0.5f ? "On" : "Off");
        case U_PERCENT: return std::snprintf(buf, n, "%d%%", (int)std::lround(toNorm(d, v) * 100.f));
        case U_ENUM: {
            const bool scaled = d.key[0] == 'r' && d.key[3] == 'B' && d.idx == 1;   // retB.time хранится 0..1 и делится на 7 шагов
            int want = (int)std::lround(scaled ? std::floor(v * 6.99f) : v), k = 0; const char* s = d.labels ? d.labels : "";
            const char* st = s;
            for (const char* p = s;; p++) { if (*p == '|' || *p == 0) { if (k == want) return std::snprintf(buf, n, "%.*s", (int)(p - st), st); k++; st = p + 1; if (*p == 0) break; } }
            return std::snprintf(buf, n, "%d", want);
        }
        default: return std::snprintf(buf, n, "%.2f", v);
    }
}

}}  // namespace mdaw::params
