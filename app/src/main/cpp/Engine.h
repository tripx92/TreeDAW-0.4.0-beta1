// Engine.h - сессионный движок: клипы, сцены, треки (до 128), группы, модуляторы, рендер/экспорт.
#pragma once
#include <functional>
#include <mutex>
#include <thread>
#include "DSP.h"
#include "Effects.h"
#include "Instruments.h"
#include "Analyzer.h"

namespace mdaw {

constexpr int MAX_TRACKS = 128, MAX_SCENES = 128, CHUNK = 64, FX_SLOTS = 4, MOD_SLOTS = 4, MOD_ROUTES = 8;
constexpr int MAX_NOTES = 512, SNAP_HDR = 16, SNAP_TRK = 8, SNAP_SIZE = SNAP_HDR + MAX_TRACKS * SNAP_TRK;
constexpr int REC_SECONDS = 32;
constexpr int IDLE_CHUNKS = 8 * 48000 / 64;  // ~8 с хвоста эффектов, затем дорожка спит

enum TrackType { TT_AUDIO = 0, TT_INST = 1, TT_GROUP = 2 };
enum LaunchMode { LM_TRIGGER = 0, LM_GATE = 1, LM_TOGGLE = 2, LM_REPEAT = 3 };
enum Legato { LG_OFF = 0, LG_CONTINUE = 1, LG_SYNCED = 2 };
enum WarpMode { WM_OFF = 0, WM_REPITCH = 1, WM_BEATS = 2, WM_TONES = 3, WM_TEXTURE = 4, WM_COMPLEX = 5 };
// Next/Follow Actions (объединяют Follow Actions и Next Actions)
enum Action { ACT_NONE = 0, ACT_STOP, ACT_AGAIN, ACT_PREV, ACT_NEXT, ACT_FIRST, ACT_LAST, ACT_ANY, ACT_OTHER };
enum ReleaseAct { REL_NONE = 0, REL_STOP, REL_RETURN, REL_NEXT, REL_PREV };

enum Op {
    OP_PLAY = 1, OP_STOP, OP_BPM, OP_GLOBALQ, OP_METRO,
    OP_LAUNCH = 10, OP_RELEASE, OP_STOP_TRACK, OP_STOP_ALL, OP_LAUNCH_SCENE,
    OP_TRK_SET = 20, OP_RET_SET, OP_MASTER_SET, OP_SCENE_BPM, OP_PROJECT, OP_TRK_CREATE, OP_TRK_DELETE,
    OP_CLIP_SET = 30, OP_CLIP_CLEAR, OP_CLIP_PUT,
    OP_INST_SET = 40, OP_INST_PUT, OP_NOTE_ON, OP_NOTE_OFF, OP_ALL_OFF, OP_INST_SAMPLE, OP_MIDI_REC,
    OP_FX_PUT = 50, OP_FX_SET, OP_FX_BYPASS,
    OP_MOD_SET = 60, OP_ROUTE_SET, OP_ROUTE_CLEAR,
    OP_REC_BUF = 70,
    OP_ARR_PUT = 80, OP_ARR_ON, OP_ARR_REC, OP_SEEK, OP_WARP_MK
};

// ---- Arrangement: размещение клипов на линейном таймлайне + кривые автоматизации
constexpr int ARR_MAX_PLACE = 1024, ARR_MAX_LANES = 128, ARR_MAX_PTS = 64;
struct ArrPlace { int track, scene; float start, len; };
struct ArrPt { float beat, value; };
struct ArrLane { int track, param, n; ArrPt pts[ARR_MAX_PTS]; };   // param: 0 vol, 1 pan, 2 sendA, 3 sendB, 4 strip cutoff
struct Arr { int nPlace = 0, nLane = 0; ArrPlace pl[ARR_MAX_PLACE]; ArrLane lane[ARR_MAX_LANES]; };
struct ArrEv { int track, slot; float beat; };   // событие Global Record (slot -1 = стоп)

struct NoteEv { float start, len; uint8_t pitch, vel; };
struct NoteList { std::atomic<int> count{0}; NoteEv n[MAX_NOTES]; };

struct ClipCfg {
    uint8_t type = 0;  // 0 пусто, 1 аудио, 2 MIDI
    bool loop = true, reverse = false;
    uint8_t warpMode = WM_COMPLEX, launchMode = LM_TRIGGER, legato = LG_OFF, launchQ = 255;  // 255 = глобальное
    uint8_t actA = ACT_NONE, actB = ACT_NONE, chance = 100, repeats = 1, releaseAct = REL_NONE;
    uint8_t nMk = 0; float mk[16][2] = {};   // Warp-маркеры: (доля клипа, доля исходника), по возрастанию
    float lenBeats = 8.f, startBeat = 0.f, srcBpm = 120.f, gainDb = 0.f, transpose = 0.f, detune = 0.f;
    uint8_t envShape = 0; float envDepth = 1.f;   // огибающая громкости внутри клипа (0 выкл, см. clipEnvGain)
    SampleData* sample = nullptr;
    NoteList* notes = nullptr;
};

struct ModSlot {
    uint8_t type = 0, shape = 0, sync = 1;
    float rate = 0.5f, value = 0.5f, steps[8] = {0.f, 0.5f, 1.f, 0.5f, 0.25f, 0.75f, 0.5f, 0.1f};
    float phase = 0, out = 0, hold = 0, prevRand = 0, lastPh = 0;
    Rng rng;
};
struct Route { uint8_t src = 0, tgt = 0, slot = 0, param = 0; float amount = 0.f; };

struct Track {
    bool exists = false;
    uint8_t type = TT_AUDIO; int parent = -1, depth = 0;
    float vol = 0.85f, pan = 0.f, sendA = 0.f, sendB = 0.f;
    bool active = true, solo = false, arm = false; uint8_t xf = 1, monitor = 1, stripType = 0;
    float stripCut = 0.6f, stripRes = 0.2f, stripDrive = 0.f;
    Instrument* inst = nullptr; Effect* fx[FX_SLOTS] = {nullptr, nullptr, nullptr, nullptr};
    bool fxOn[FX_SLOTS] = {true, true, true, true};
    ModSlot mod[MOD_SLOTS]; Route route[MOD_ROUTES]; bool hadMods = false;
    SampleData* recBuf = nullptr;
    float mVol = 0, mPan = 0, mSA = 0, mSB = 0, mCut = 0;
};

struct Grain { double pos = 0; int age = 0, len = 1; bool on = false; };

struct TrackRT {
    int playing = -1, queued = -1, prev = -1;
    bool qAlt = false, qRec = false, qNow = false, held = false, altLaunched = false, audible = true;
    int loops = 0;
    double clipBeat = 0, rdPos = 0, idealPos = 0;
    Grain g[2]; int grainTimer = 0, grainNext = 0;
    float xfPos = 0, tailL = 0, tailR = 0, fadeIn = 1.f, gPrev = 0.f;
    int xfN = 0; double xfRd = 0;
    // MIDI
    bool noteHeld[128]; float noteOff[128]; bool midiRec = false; int recIdx[128]; float lastVel = 0;
    // запись аудио
    int recState = 0, recSlot = -1, recPos = 0; double recBeats = 0, recBpm = 120;
    // DSP-состояния
    Biquad stripL, stripR; float envF = 0, mtrL = 0, mtrR = 0;
    int idle = 0;  // чанков подряд без активности (для пропуска неактивных дорожек)
};

struct Cmd { int op, a, b, c; float f1, f2; void* ptr; };
struct Retired { int kind; void* p; };

template <typename T, int N>
struct Ring {
    T buf[N]; std::atomic<int> r{0}, w{0};
    bool push(const T& v) {
        int ww = w.load(std::memory_order_relaxed), nx = (ww + 1) % N;
        if (nx == r.load(std::memory_order_acquire)) return false;
        buf[ww] = v; w.store(nx, std::memory_order_release); return true;
    }
    bool pop(T& v) {
        int rr = r.load(std::memory_order_relaxed);
        if (rr == w.load(std::memory_order_acquire)) return false;
        v = buf[rr]; r.store((rr + 1) % N, std::memory_order_release); return true;
    }
};

struct RenderJob {
    int source = 0;          // 0 мастер, 1 трек/группа (с потомками)
    int srcTrack = 0;
    int startScene = -1;     // -1 = с текущего состояния сессии
    double beats = 16;       // длина в долях
    double tailSec = 0;
    bool preFader = false;   // для source=1: снимать до фейдера
    bool ignoreMute = false; // для source=1
    int bits = 24;           // 16 / 24
    bool dither = true, normalize = false;
};

class Engine {
public:
    Engine();
    ~Engine();
    // ---- реальное время ----
    void process(float* out, int frames, const float* in, int inCh);
    // ---- UI-поток ----
    void cmd(int op, int a, int b, int c, float f1, float f2, void* ptr = nullptr);
    void snapshot(float* out);
    void drainRetired();
    bool setClipAudio(int t, int s, const float* interleaved, int frames, int ch, int rate, float bars);
    bool setClipNotes(int t, int s, const float* data, int count, float lenBeats);
    int getNotes(int t, int s, float* out, int cap);
    bool getClipInfo(int t, int s, float* out);
    bool duplicateClip(int t, int s, int t2, int s2);
    bool getTrackCfg(int t, float* out);   // out[176]
    void getProjectCfg(float* out);        // out[64]
    void captureScene(int dst);
    bool setInstrument(int t, int type);
    bool setEffect(int t, int slot, int type);
    std::atomic<int> scrubCount{0};   // сколько раз найдены NaN/Inf на выходе (эффекты сброшены)
    std::atomic<bool> analyzerOn{false};   // анализаторы считаются только пока открыта панель TEL (экономия CPU)
    void analyzerStats(float* out);                 // out[4]: momentary, short-term, integrated LUFS, true peak dBTP
    void analyzerScope(float* l, float* r, int n) { an.copy(l, r, n); }
    void analyzerReset() { an.reset(); }
    // Разделение клипа (t,s) на 4 стэма в клипы dst[0..3] сцены s (Drums, Bass, Vocals, Other). Тяжёлая операция: вызывать вне UI-потока.
    bool splitStems(int t, int s, const int* dst);
    int waveform(int t, int s, int bins, float* out);   // out[bins*2] = (min,max) по бинам; возвращает число кадров
    bool setArrangement(const float* places, int nPlaces, const float* lanes, int laneFloats);
    int pollArrEvents(float* out, int maxEv);   // тройки (track, slot, beat)
    bool setInstrumentSample(int t, const float* interleaved, int frames, int ch, int rate, int rootNote);
    void armBuffer(int t);
    void buildDemo();
    // ---- рендер/экспорт ----
    int renderToFd(const RenderJob& job, int fd);
    int bounceToClip(const RenderJob& job, int dstTrack, int dstSlot);
    std::atomic<float> progress{0.f};
    std::atomic<bool> cancel{false};
    std::atomic<double> arrExportStart{0.0};   // для startScene = -2: рендер с таймлайна Arrangement с этой доли
    // для тестов
    void renderBlock(float* out, int frames) { runFrames(out, frames, nullptr, 0); }
    int sceneCount = 8;
    long long renderCore(const RenderJob& job, const std::function<void(const float*, int)>& sink);

private:
    friend struct EngineTest;
    // состояние
    Track trk[MAX_TRACKS]; TrackRT rt[MAX_TRACKS]; ClipCfg clips[MAX_TRACKS][MAX_SCENES];
    float sceneBpm[MAX_SCENES];
    int order[MAX_TRACKS], nOrder = 0; bool orderDirty = true;
    double bpm = 120.0, beat = 0.0; bool playing = false; int globalQ = 5; bool emptyStop = true, recQuant = true;
    long long lastQ = -1, lastBi = -1;
    // миксер
    float tbL[MAX_TRACKS][CHUNK], tbR[MAX_TRACKS][CHUNK];
    float retL[2][CHUNK], retR[2][CHUNK], mixL[CHUNK], mixR[CHUNK];
    float retVol[2] = {0.85f, 0.85f}, retP[2][3] = {{0.6f, 0.4f, 0.f}, {0.2f, 0.45f, 0.6f}};
    float masterVol = 0.85f, xfPos = 0.5f, metroVol = 0.5f, limCeil = 0.98f; bool metroOn = false, limOn = true;
    Reverb reverb; PingPong pingpong; Limiter limiter; Rng rng;
    float clickPh = 0, clickEnv = 0, clickHz = 1000.f;
    // мониторинг
    std::atomic<float> mtr[MAX_TRACKS][2], mtrM[2], mtrR[4], inPeak{0.f}; std::atomic<int> clipRev{0};
    std::atomic<float> cpu{0.f};
    void scrubOutput(float* out, int frames);
    // рендер
    std::atomic<bool> offline{false}, busy{false};
    float* capOut = nullptr; int capTrack = -1; bool capPre = false; bool renderMaskOn = false; bool renderMask[MAX_TRACKS]; bool renderIgnoreMute = false;
    float passOff = 0.f, passScale = 1.f;
    float capBufL[CHUNK], capBufR[CHUNK];
    // очереди
    Analyzer an;
    Arr* arr = nullptr; bool arrOn = false, arrRec = false; double arrPrev = -1.0; Ring<ArrEv, 2048> arrEv;
    void arrangementStep(double b0, double b1);
    void applyAutomation(double b);
    Ring<Cmd, 8192> cmds; Ring<Retired, 4096> retired; std::mutex pushMx;
    void retire(int kind, void* p);

    void runFrames(float* out, int frames, const float* in, int inCh);
    void processChunk(int n, const float* inL, const float* inR, float* outL, float* outR);
    void applyCmd(const Cmd& c);
    void rebuildOrder();
    void computeAudible();
    void fireQuant(long long q);
    int unitFor(int t, bool stop) const;
    void doLaunch(int t, int slot, bool alt, bool rec);
    void queueStop(int t);
    void doRelease(int t, int slot);
    void startClip(int t, int slot, int legato);
    void stopNow(int t);
    void releaseMidi(int t);
    bool handleWrap(int t);
    int pickTarget(int t, int cur, int act);
    void launchScene(int s, bool immediate, const bool* mask);
    void finalizeRec(int t);
    void updateMods(int t, int n);
    void processTrack(int t, int n, const float* inL, const float* inR);
    void renderAudio(int t, int n, float* L, float* R);
    void scheduleMidi(int t, int n);
    void midiNoteOn(int t, int pitch, int vel);
    void midiNoteOff(int t, int pitch);
    void resetTrackRT(int t);
    void resetAllFx();
    ClipCfg* newCfgFrom(int t, int s);
};

}  // namespace mdaw
