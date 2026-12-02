// TreeDAW Desktop - запуск ядра на Linux.
//   ./treedaw                       окно ImGui (если собрано с -DTREEDAW_GUI=ON), иначе консольный режим
//   ./treedaw --render out.wav [--bars 8] [--bits 16|24|32] [--scene 0]     офлайн-рендер демо-сета / сцены в WAV
//   ./treedaw --strudel 'note("c3 e3 g3").s("sawtooth")'                    проверка Strudel-кода (печатает ноты)
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "Engine.h"
#include "Strudel.h"

#ifdef TREEDAW_AUDIO
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#endif
#ifdef TREEDAW_GUI
#include <GLFW/glfw3.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#endif

using namespace mdaw;
static std::unique_ptr<Engine> gEng;

// Strudel-код -> MIDI-клип в слоте (трек должен быть инструментальным); возвращает текст ошибки или "".
static std::string applyStrudel(int t, int s, const std::string& code) {
    strudel::Result r = strudel::compile(code);
    if (!r.ok) return r.error;
    std::vector<float> d; for (auto& n : r.notes) { d.push_back(n.start); d.push_back(n.len); d.push_back((float)n.pitch); d.push_back((float)n.vel); }
    int voice = r.voice < 0 ? 0 : r.voice;
    gEng->setInstrument(t, voice);
    gEng->setClipNotes(t, s, d.data(), (int)r.notes.size(), r.lenBeats);
    if (r.lpf > 0) gEng->cmd(OP_TRK_SET, t, 10, 0, std::log(r.lpf / 20.f) / std::log(1000.f), 0.f);
    return "";
}

static int renderCli(const std::string& path, int bars, int bits, int scene) {
    int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { std::perror("open"); return 1; }
    gEng->cmd(OP_LAUNCH_SCENE, scene, 0, 0, 0, 0);
    RenderJob j; j.source = 0; j.startScene = scene; j.beats = bars * 4.0; j.tailSec = 1.0; j.bits = bits; j.dither = bits == 16;
    int r = gEng->renderToFd(j, fd); ::close(fd);
    std::printf("rendered %s: %d frames (%d-bit %s, 48 kHz stereo)\n", path.c_str(), r, bits, bits == 32 ? "float" : "int");
    return r < 0 ? 1 : 0;
}

#ifdef TREEDAW_AUDIO
static void audioCb(ma_device*, void* out, const void* in, ma_uint32 frames) { gEng->process((float*)out, (int)frames, (const float*)in, in ? 1 : 0); }
static bool startAudio(ma_device& dev) {
    ma_device_config c = ma_device_config_init(ma_device_type_duplex);
    c.sampleRate = 48000; c.playback.format = ma_format_f32; c.playback.channels = 2; c.capture.format = ma_format_f32; c.capture.channels = 1;
    c.dataCallback = audioCb; c.periodSizeInFrames = 256;
    if (ma_device_init(nullptr, &c, &dev) != MA_SUCCESS) {   // нет микрофона - только вывод
        c.deviceType = ma_device_type_playback; if (ma_device_init(nullptr, &c, &dev) != MA_SUCCESS) return false; }
    return ma_device_start(&dev) == MA_SUCCESS;
}
#endif

#ifdef TREEDAW_GUI
// Минимальный «кокпит»: транспорт, сетка запуска сцен, Strudel-терминал. Цвета - как в Android-версии.
static void applyTheme() {
    ImGuiStyle& s = ImGui::GetStyle(); s.WindowRounding = 0; s.FrameRounding = 2; s.WindowBorderSize = 1;
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.035f, 0.043f, 0.063f, 1); c[ImGuiCol_Border] = ImVec4(0.f, 0.94f, 1.f, 0.35f);
    c[ImGuiCol_Button] = ImVec4(0.06f, 0.10f, 0.14f, 1); c[ImGuiCol_ButtonHovered] = ImVec4(0.f, 0.94f, 1.f, 0.35f); c[ImGuiCol_ButtonActive] = ImVec4(0.f, 1.f, 0.53f, 0.7f);
    c[ImGuiCol_FrameBg] = ImVec4(0.06f, 0.08f, 0.12f, 1); c[ImGuiCol_Text] = ImVec4(0.81f, 0.91f, 0.94f, 1);
}
static int runGui() {
    if (!glfwInit()) return 1;
    GLFWwindow* w = glfwCreateWindow(1280, 720, "TreeDAW", nullptr, nullptr); if (!w) return 1;
    glfwMakeContextCurrent(w); glfwSwapInterval(1);
    IMGUI_CHECKVERSION(); ImGui::CreateContext(); applyTheme();
    ImGui_ImplGlfw_InitForOpenGL(w, true); ImGui_ImplOpenGL3_Init("#version 130");
    static char code[2048] = "s(\"bd*2 [hh oh] sn <hh cp>\")"; static std::string status; static int selT = 5, selS = 0; static float bpm = 120.f;
    while (!glfwWindowShouldClose(w)) {
        glfwPollEvents(); ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
        float snap[SNAP_SIZE]; gEng->snapshot(snap);
        ImGui::SetNextWindowPos(ImVec2(0, 0)); ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("TREEDAW", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
        if (ImGui::Button(snap[2] > 0.5f ? "PLAY ●" : "PLAY ▶")) gEng->cmd(OP_PLAY, 0, 0, 0, 0, 0);
        ImGui::SameLine(); if (ImGui::Button("STOP")) gEng->cmd(OP_STOP, 0, 0, 0, 0, 0);
        ImGui::SameLine(); if (ImGui::Button("STOP ALL")) gEng->cmd(OP_STOP_ALL, 0, 0, 0, 0, 0);
        ImGui::SameLine(); ImGui::SetNextItemWidth(160); if (ImGui::SliderFloat("BPM", &bpm, 60, 200, "%.1f")) gEng->cmd(OP_BPM, 0, 0, 0, bpm, 0);
        ImGui::SameLine(); ImGui::Text("%d.%d.%d  CPU %.0f%%  M %.2f/%.2f", (int)(snap[0] / 4) + 1, (int)snap[0] % 4 + 1, (int)((snap[0] - (int)snap[0]) * 4) + 1, snap[12] * 100.f, snap[4], snap[5]);
        ImGui::Separator();
        for (int s = 0; s < 8; s++) {
            if (ImGui::Button(("##sc" + std::to_string(s)).c_str(), ImVec2(24, 24))) gEng->cmd(OP_LAUNCH_SCENE, s, 0, 0, 0, 0);
            ImGui::SameLine();
            for (int t = 0; t < 8; t++) {
                float cfg[176]; if (!gEng->getTrackCfg(t, cfg) || cfg[0] < .5f) continue;
                float ci[24]; gEng->getClipInfo(t, s, ci);
                const float* p = snap + SNAP_HDR + t * SNAP_TRK; bool play = (int)p[2] == s, queued = (int)p[3] == s;
                ImGui::PushStyleColor(ImGuiCol_Button, play ? ImVec4(0, 1, .53f, 1) : queued ? ImVec4(1, .6f, 0, 1) : ci[0] > 0 ? ImVec4(0, .5f, .6f, 1) : ImVec4(.06f, .1f, .14f, 1));
                if (ImGui::Button((std::string(ci[0] > 0 ? "▶" : "■") + "##" + std::to_string(t * 64 + s)).c_str(), ImVec2(92, 24))) { selT = t; selS = s; gEng->cmd(ci[0] > 0 ? OP_LAUNCH : OP_STOP_TRACK, t, s, 0, 0, 0); }
                ImGui::PopStyleColor(); ImGui::SameLine();
            }
            ImGui::NewLine();
        }
        ImGui::Separator(); ImGui::Text("SYNTH / CODE  (track %d, scene %d)   Ctrl+Enter = Eval", selT + 1, selS + 1);
        bool ev = ImGui::InputTextMultiline("##code", code, sizeof(code), ImVec2(-1, 110), ImGuiInputTextFlags_CtrlEnterForNewLine);
        (void)ev; if (ImGui::Button("EVAL") || (ImGui::IsKeyPressed(ImGuiKey_Enter) && ImGui::GetIO().KeyCtrl)) status = applyStrudel(selT, selS, code);
        ImGui::SameLine(); ImGui::TextColored(status.empty() ? ImVec4(0, 1, .53f, 1) : ImVec4(1, .16f, .33f, 1), "%s", status.empty() ? "OK" : status.c_str());
        ImGui::End(); ImGui::Render();
        int dw, dh; glfwGetFramebufferSize(w, &dw, &dh); glViewport(0, 0, dw, dh); glClearColor(.035f, .043f, .063f, 1); glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); glfwSwapBuffers(w);
    }
    return 0;
}
#endif

int main(int argc, char** argv) {
    std::string render, strudelCode; int bars = 8, bits = 24, scene = 0;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--render" && i + 1 < argc) render = argv[++i];
        else if (a == "--bars" && i + 1 < argc) bars = std::atoi(argv[++i]);
        else if (a == "--bits" && i + 1 < argc) bits = std::atoi(argv[++i]);
        else if (a == "--scene" && i + 1 < argc) scene = std::atoi(argv[++i]);
        else if (a == "--strudel" && i + 1 < argc) strudelCode = argv[++i];
        else { std::printf("usage: treedaw [--render out.wav --bars N --bits 16|24|32 --scene N] [--strudel 'code']\n"); return a == "--help" ? 0 : 1; }
    }
    if (!strudelCode.empty()) {
        strudel::Result r = strudel::compile(strudelCode);
        if (!r.ok) { std::printf("error: %s\n", r.error.c_str()); return 1; }
        std::printf("cycles=%d lenBeats=%.2f voice=%d notes=%zu\n", r.cycles, r.lenBeats, r.voice, r.notes.size());
        for (auto& n : r.notes) std::printf("  beat %.3f len %.2f pitch %d vel %d  src[%d,%d)\n", n.start, n.len, n.pitch, n.vel, n.srcS, n.srcE);
        return 0;
    }
    gEng.reset(new Engine()); gEng->buildDemo(); gEng->drainRetired();
    if (!render.empty()) return renderCli(render, bars, bits, scene);
#ifdef TREEDAW_AUDIO
    ma_device dev; bool audio = startAudio(dev);
    if (!audio) std::fprintf(stderr, "audio device failed to start\n");
#endif
#ifdef TREEDAW_GUI
    int rc = runGui();
#else
    std::printf("TreeDAW console. Commands: play | stop | scene N | bpm X | eval T S <code> | quit\n");
    char line[1024]; int rc = 0;
    while (std::fgets(line, sizeof line, stdin)) {
        std::string l = line; while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        if (l == "quit") break;
        else if (l == "play") gEng->cmd(OP_PLAY, 0, 0, 0, 0, 0);
        else if (l == "stop") gEng->cmd(OP_STOP, 0, 0, 0, 0, 0);
        else if (l.rfind("scene ", 0) == 0) gEng->cmd(OP_LAUNCH_SCENE, std::atoi(l.c_str() + 6), 0, 0, 0, 0);
        else if (l.rfind("bpm ", 0) == 0) gEng->cmd(OP_BPM, 0, 0, 0, (float)std::atof(l.c_str() + 4), 0);
        else if (l.rfind("eval ", 0) == 0) { int t = 0, s = 0, off = 0; if (std::sscanf(l.c_str() + 5, "%d %d %n", &t, &s, &off) >= 2) { std::string e = applyStrudel(t - 1, s - 1, l.substr(5 + off)); std::printf("%s\n", e.empty() ? "ok" : e.c_str()); } }
        gEng->drainRetired();
    }
#endif
#ifdef TREEDAW_AUDIO
    if (audio) ma_device_uninit(&dev);
#endif
    return rc;
}
