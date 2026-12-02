#include "treedaw_api.h"
#include "Engine.h"
#include "Params.h"

using namespace mdaw;
static Engine* E(TdawEngine* e) { return reinterpret_cast<Engine*>(e); }

extern "C" {
int32_t tdaw_api_version(void) { return 1; }
TdawEngine* tdaw_create(void) { return reinterpret_cast<TdawEngine*>(new Engine()); }
void tdaw_destroy(TdawEngine* e) { delete E(e); }
void tdaw_process(TdawEngine* e, float* out, int32_t frames, const float* in, int32_t ch) { if (e) E(e)->process(out, frames, in, ch); }
void tdaw_cmd(TdawEngine* e, int32_t op, int32_t a, int32_t b, int32_t c, float f1, float f2) { if (e) E(e)->cmd(op, a, b, c, f1, f2); }
void tdaw_snapshot(TdawEngine* e, float* out) { if (e) E(e)->snapshot(out); }
void tdaw_build_demo(TdawEngine* e) { if (e) E(e)->buildDemo(); }

int32_t tdaw_param_count(int32_t scope) { return params::count(scope); }
int32_t tdaw_param_info(int32_t scope, int32_t index, TdawParamInfo* o) {
    if (!o || index < 0 || index >= params::count(scope)) return 0;
    const params::Desc& d = params::table(scope)[index];
    o->idx = d.idx; o->key = d.key; o->name = d.name; o->lo = d.lo; o->hi = d.hi; o->def = d.def;
    o->unit = (int32_t)d.unit; o->hint = d.hint; o->labels = d.labels ? d.labels : "";
    return 1;
}
uint32_t tdaw_param_id(int32_t scope, int32_t object, int32_t idx) { return params::makeId(scope, object, idx); }

int32_t tdaw_param_set(TdawEngine* e, uint32_t id, float v) {
    const params::Desc* d = params::findId(id);
    if (!e || !d) return 0;
    v = params::clampToRange(*d, v);
    int obj = params::idObject(id);
    switch (params::idScope(id)) {
        case params::SC_TRACK:    E(e)->cmd(OP_TRK_SET, obj, d->idx, 0, v, 0.f); break;
        case params::SC_RETURN_A: E(e)->cmd(OP_RET_SET, 0, d->idx, 0, v, 0.f); break;
        case params::SC_RETURN_B: E(e)->cmd(OP_RET_SET, 1, d->idx, 0, v, 0.f); break;
        case params::SC_MASTER:   E(e)->cmd(OP_MASTER_SET, 0, d->idx, 0, v, 0.f); break;
        default: return 0;
    }
    return 1;
}
int32_t tdaw_param_set_norm(TdawEngine* e, uint32_t id, float n) {
    const params::Desc* d = params::findId(id);
    return d ? tdaw_param_set(e, id, params::fromNorm(*d, n)) : 0;
}
int32_t tdaw_param_format(uint32_t id, float v, char* buf, int32_t n) {
    const params::Desc* d = params::findId(id);
    if (!d || !buf || n <= 0) return -1;
    return params::format(*d, v, buf, n);
}
}  // extern "C"
