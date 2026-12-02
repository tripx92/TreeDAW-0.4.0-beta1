/* treedaw_api.h - чистый C ABI ядра TreeDAW (собственная реализация).
 * Ядро не знает ни про JNI, ни про Oboe: Android (JNI), десктоп и тесты используют одни и те же функции.
 * Правила: tdaw_process вызывается только из аудиопотока и не выделяет память; остальные функции потокобезопасны
 * (команды попадают в lock-free очередь). */
#ifndef TREEDAW_API_H
#define TREEDAW_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct TdawEngine TdawEngine;

typedef struct TdawParamInfo {
    int32_t idx;            /* номер параметра внутри области */
    const char* key;        /* "track.vol" */
    const char* name;       /* подпись */
    float lo, hi, def;      /* диапазон и значение по умолчанию */
    int32_t unit;           /* 0 norm, 1 dB, 2 pan, 3 Hz, 4 bool, 5 enum, 6 percent */
    const char* hint;       /* подсказка для режима "?" */
    const char* labels;     /* для enum: "A|-|B" */
} TdawParamInfo;

enum { TDAW_SCOPE_TRACK = 0, TDAW_SCOPE_RETURN_A = 1, TDAW_SCOPE_RETURN_B = 2, TDAW_SCOPE_MASTER = 3 };

int32_t tdaw_api_version(void);                       /* 1 */
TdawEngine* tdaw_create(void);
void tdaw_destroy(TdawEngine* e);
void tdaw_process(TdawEngine* e, float* out, int32_t frames, const float* in, int32_t in_channels); /* out: interleaved stereo */
void tdaw_cmd(TdawEngine* e, int32_t op, int32_t a, int32_t b, int32_t c, float f1, float f2);
void tdaw_snapshot(TdawEngine* e, float* out);        /* размер буфера - как в Native.SNAP_* */
void tdaw_build_demo(TdawEngine* e);

/* Реестр параметров */
int32_t tdaw_param_count(int32_t scope);
int32_t tdaw_param_info(int32_t scope, int32_t index, TdawParamInfo* out);   /* 1 = ok */
uint32_t tdaw_param_id(int32_t scope, int32_t object, int32_t idx);
int32_t tdaw_param_set(TdawEngine* e, uint32_t id, float plain);             /* значение обрезается по диапазону; 1 = ok */
int32_t tdaw_param_set_norm(TdawEngine* e, uint32_t id, float norm01);       /* 0..1 -> диапазон параметра; нужно для MIDI Learn и жестов */
int32_t tdaw_param_format(uint32_t id, float plain, char* buf, int32_t buf_size);  /* длина текста или -1 */

#ifdef __cplusplus
}
#endif
#endif
