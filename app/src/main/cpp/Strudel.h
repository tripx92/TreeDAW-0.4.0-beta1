// Strudel.h - live-coding паттерн-движок TreeDAW (без зависимостей от Android).
// Собственная реализация идей мини-нотации TidalCycles/Strudel (оригинальный код, не копия).
//
// Поддерживается:
//   s("bd*2 [hh oh] sn <hh cp>")  note("c3 e3 g3")  n("0 3 7")  sound("...")
//   мини-нотация:  пробел = шаги, [a b] группа, [a, b] стек, <a b c> смена по циклам,
//                  ~ пауза, a*2 ускорение, a/2 замедление, a!3 повтор, a@3 вес, a? случайное
//                  выпадение, a(3,8) / a(3,8,2) евклидов ритм
//   цепочки:  .fast(n) .slow(n) .rev() .add(n) .gain(x) .lpf(x | sine.range(a,b)) .hpf(x)
//             .s("sawtooth"|"square"|"sine"|"fm"|"wavetable"|"pluck"|"drums") .every(n, "rev"|"fast2")
//   1 цикл = 1 такт = 4 доли. Результат: список нот в долях клипа + позиции в исходном тексте
//   (для подсветки шагов).
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

namespace strudel {

struct Ev { double t0, t1; std::string name; int srcS, srcE; };

struct Node;
using NP = std::shared_ptr<Node>;
enum NT { N_ATOM, N_REST, N_SEQ, N_STACK, N_ALT, N_FAST, N_SLOW, N_REV, N_DEGRADE };
struct Node {
    NT type = N_REST; std::string text; int srcS = 0, srcE = 0;
    std::vector<NP> kids; std::vector<double> weights;
    double factor = 1.0, prob = 0.5; uint32_t seed = 0;
};

inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

// ----------------------------------------------------------------- парсер мини-нотации
class Mini {
public:
    Mini(const std::string& s, int base) : s_(s), base_(base) {}
    NP parse(std::string& err) {
        NP n = parseStack(err);
        if (err.empty() && i_ < s_.size()) err = "unexpected '" + std::string(1, s_[i_]) + "' in pattern";
        return n;
    }
private:
    const std::string& s_; int base_; size_t i_ = 0; uint32_t seedCtr_ = 1;
    void ws() { while (i_ < s_.size() && std::isspace((unsigned char)s_[i_])) i_++; }
    static NP mk(NT t) { auto n = std::make_shared<Node>(); n->type = t; return n; }
    NP parseStack(std::string& err) {   // seq (',' seq)*
        std::vector<NP> parts; parts.push_back(parseSeq(err)); if (!err.empty()) return nullptr;
        ws();
        while (i_ < s_.size() && s_[i_] == ',') { i_++; parts.push_back(parseSeq(err)); if (!err.empty()) return nullptr; ws(); }
        if (parts.size() == 1) return parts[0];
        NP st = mk(N_STACK); st->kids = parts; return st;
    }
    NP parseSeq(std::string& err) {
        NP seq = mk(N_SEQ);
        for (;;) {
            ws();
            if (i_ >= s_.size() || s_[i_] == ']' || s_[i_] == '>' || s_[i_] == ',') break;
            double w = 1.0; int rep = 1;
            NP t = parseTerm(err, w, rep); if (!err.empty()) return nullptr;
            for (int r = 0; r < rep; r++) { seq->kids.push_back(t); seq->weights.push_back(w); }
        }
        if (seq->kids.empty()) { return mk(N_REST); }
        return seq;
    }
    bool number(double& v) {
        size_t st = i_; if (i_ < s_.size() && (s_[i_] == '-' || s_[i_] == '+')) i_++;
        bool dot = false; size_t ds = i_;
        while (i_ < s_.size() && (std::isdigit((unsigned char)s_[i_]) || (!dot && s_[i_] == '.'))) { if (s_[i_] == '.') dot = true; i_++; }
        if (i_ == ds) { i_ = st; return false; }
        v = std::atof(s_.substr(st, i_ - st).c_str()); return true;
    }
    NP parseTerm(std::string& err, double& weight, int& rep) {
        NP node;
        char c = s_[i_];
        if (c == '[') {
            i_++; node = parseStack(err); if (!err.empty()) return nullptr; ws();
            if (i_ >= s_.size() || s_[i_] != ']') { err = "missing ']'"; return nullptr; } i_++;
        } else if (c == '<') {
            i_++; NP inner = parseSeq(err); if (!err.empty()) return nullptr; ws();
            if (i_ >= s_.size() || s_[i_] != '>') { err = "missing '>'"; return nullptr; } i_++;
            NP alt = mk(N_ALT);
            if (inner->type == N_SEQ) alt->kids = inner->kids; else alt->kids.push_back(inner);
            node = alt;
        } else if (c == '~' || c == '-') {
            i_++; node = mk(N_REST);
        } else if (std::isalnum((unsigned char)c) || c == '#' || c == '.' ) {
            size_t st = i_;
            while (i_ < s_.size() && (std::isalnum((unsigned char)s_[i_]) || s_[i_] == '#' || s_[i_] == '_' || s_[i_] == '.' || (s_[i_] == '-' && i_ > st && std::isdigit((unsigned char)s_[i_ + 1 < s_.size() ? i_ + 1 : i_])))) i_++;
            if (i_ == st) { err = "bad character '" + std::string(1, c) + "'"; return nullptr; }
            node = mk(N_ATOM); node->text = s_.substr(st, i_ - st); node->srcS = base_ + (int)st; node->srcE = base_ + (int)i_;
        } else { err = "unexpected '" + std::string(1, c) + "'"; return nullptr; }
        // модификаторы
        for (;;) {
            if (i_ >= s_.size()) break;
            char m = s_[i_];
            if (m == '*' || m == '/') {
                i_++; double v; if (!number(v) || v <= 0) { err = "number expected after '" + std::string(1, m) + "'"; return nullptr; }
                NP f = mk(m == '*' ? N_FAST : N_SLOW); f->factor = v; f->kids.push_back(node); node = f;
            } else if (m == '!') {
                i_++; double v; if (number(v)) rep = std::max(1, (int)v); else rep = rep + 1;
            } else if (m == '@') {
                i_++; double v; if (!number(v) || v <= 0) { err = "weight expected after '@'"; return nullptr; } weight = v;
            } else if (m == '?') {
                i_++; double v = 0.5; number(v);
                NP d = mk(N_DEGRADE); d->prob = v; d->seed = hash32(seedCtr_++ * 2654435761u); d->kids.push_back(node); node = d;
            } else if (m == '(') {
                i_++; double k, n, rot = 0; ws();
                if (!number(k)) { err = "euclid: bad k"; return nullptr; } ws(); if (i_ < s_.size() && s_[i_] == ',') i_++; ws();
                if (!number(n) || n < 1 || n > 64) { err = "euclid: bad steps"; return nullptr; } ws();
                if (i_ < s_.size() && s_[i_] == ',') { i_++; ws(); number(rot); } ws();
                if (i_ >= s_.size() || s_[i_] != ')') { err = "missing ')'"; return nullptr; } i_++;
                node = euclid(node, (int)k, (int)n, (int)rot);
            } else break;
        }
        return node;
    }
    static NP euclid(NP child, int k, int n, int rot) {
        std::vector<bool> pat(n, false);
        for (int i = 0; i < n; i++) pat[i] = k > 0 && ((i * k) % n) < k;
        NP seq = mk(N_SEQ);
        for (int i = 0; i < n; i++) { seq->kids.push_back(pat[(((i + rot) % n) + n) % n] ? child : mk(N_REST)); seq->weights.push_back(1.0); }
        return seq;
    }
};

// ----------------------------------------------------------------- запрос событий (по времени начала)
inline void query(const NP& n, double a, double b, std::vector<Ev>& out);

inline void querySeqCycle(const Node& n, long long c, double a, double b, std::vector<Ev>& out) {
    double W = 0; for (double w : n.weights) W += w; if (W <= 0) return;
    double off = 0;
    for (size_t i = 0; i < n.kids.size(); i++) {
        double s = c + off / W, e = c + (off + n.weights[i]) / W; off += n.weights[i];
        if (e <= a || s >= b) continue;
        std::vector<Ev> tmp; query(n.kids[i], (double)c, (double)c + 1.0, tmp);
        for (auto& ev : tmp) {
            Ev m = ev; m.t0 = s + (ev.t0 - c) * (e - s); m.t1 = s + (ev.t1 - c) * (e - s);
            if (m.t0 >= a - 1e-9 && m.t0 < b - 1e-9) out.push_back(m);
        }
    }
}

inline void query(const NP& n, double a, double b, std::vector<Ev>& out) {
    if (!n || b <= a) return;
    long long c0 = (long long)std::floor(a + 1e-9), c1 = (long long)std::ceil(b - 1e-9);
    switch (n->type) {
        case N_REST: break;
        case N_ATOM: for (long long c = c0; c < c1; c++) if (c >= a - 1e-9 && c < b - 1e-9) out.push_back({(double)c, (double)c + 1.0, n->text, n->srcS, n->srcE}); break;
        case N_SEQ: for (long long c = c0; c < c1; c++) querySeqCycle(*n, c, a, b, out); break;
        case N_STACK: for (auto& k : n->kids) query(k, a, b, out); break;
        case N_ALT: {
            long long cnt = (long long)n->kids.size(); if (!cnt) break;
            for (long long c = c0; c < c1; c++) {
                long long k = ((c % cnt) + cnt) % cnt, inner = (c - k) / cnt;   // номер внутреннего цикла
                std::vector<Ev> tmp; query(n->kids[k], (double)inner, (double)inner + 1.0, tmp);
                for (auto& ev : tmp) { Ev m = ev; m.t0 = c + (ev.t0 - inner); m.t1 = c + (ev.t1 - inner); if (m.t0 >= a - 1e-9 && m.t0 < b - 1e-9) out.push_back(m); }
            }
            break;
        }
        case N_FAST: case N_SLOW: {
            double f = n->type == N_FAST ? n->factor : 1.0 / n->factor;
            std::vector<Ev> tmp; query(n->kids[0], a * f, b * f, tmp);
            for (auto& ev : tmp) { Ev m = ev; m.t0 = ev.t0 / f; m.t1 = ev.t1 / f; if (m.t0 >= a - 1e-9 && m.t0 < b - 1e-9) out.push_back(m); }
            break;
        }
        case N_REV: {
            for (long long c = c0; c < c1; c++) {
                std::vector<Ev> tmp; query(n->kids[0], (double)c, (double)c + 1.0, tmp);
                for (auto& ev : tmp) { Ev m = ev; m.t0 = c + (c + 1.0 - ev.t1); m.t1 = c + (c + 1.0 - ev.t0); if (m.t0 >= a - 1e-9 && m.t0 < b - 1e-9) out.push_back(m); }
            }
            break;
        }
        case N_DEGRADE: {
            std::vector<Ev> tmp; query(n->kids[0], a, b, tmp);
            for (auto& ev : tmp) {
                uint32_t h = hash32(n->seed ^ hash32((uint32_t)(int64_t)std::llround(ev.t0 * 1024.0)));
                if ((h & 0xFFFF) / 65536.0 >= n->prob) out.push_back(ev);
            }
            break;
        }
    }
}

// период паттерна в циклах (НОК размеров <...>), не больше 16
inline int period(const NP& n) {
    if (!n) return 1;
    int p = 1;
    if (n->type == N_ALT) p = (int)n->kids.size();
    for (auto& k : n->kids) { int q = period(k); p = std::lcm(p, q); if (p > 16) return 16; }
    if (n->type == N_SLOW) p = (int)std::min<double>(16, std::ceil(p * n->factor));
    return std::max(1, std::min(p, 16));
}

// ----------------------------------------------------------------- результат компиляции
struct Note { float start, len; int pitch, vel; int srcS, srcE; };
struct Result {
    bool ok = false; std::string error;
    int cycles = 1;                 // длина паттерна в циклах (1 цикл = 4 доли)
    float lenBeats = 4.f;
    int voice = -1;                 // -1 по умолчанию, 0 saw/square/sine (Analog), 2 wavetable, 3 fm, 4 drums, 6 pluck
    int shape = 0;                  // форма осциллятора для voice 0: 0 saw, 1 square, 2 sine, 3 triangle
    float gain = 1.f;
    float lpf = -1.f, hpf = -1.f;   // Гц, -1 = не задано
    bool lpfMod = false; float modLo = 0.f, modHi = 0.f, modCycles = 1.f; int modShape = 0;   // lpf(sine.range(a,b))
    std::vector<Note> notes;
};

inline int drumPitch(const std::string& n) {
    static const struct { const char* k; int p; } T[] = {
        {"bd", 36}, {"kick", 36}, {"808", 37}, {"sn", 38}, {"sd", 38}, {"snare", 38}, {"sn2", 39}, {"cp", 40}, {"clap", 40}, {"rm", 41}, {"rim", 41},
        {"hh", 42}, {"ch", 42}, {"oh", 43}, {"sh", 44}, {"shaker", 44}, {"cy", 45}, {"cr", 45}, {"crash", 45}, {"lt", 46}, {"mt", 47}, {"ht", 48},
        {"cb", 49}, {"cow", 49}, {"cg", 50}, {"fx", 51}, {"zap", 51}};
    for (auto& e : T) if (n == e.k) return e.p;
    return -1;
}
inline int notePitch(const std::string& s0, bool offsetMode) {
    std::string s; for (char c : s0) s += (char)std::tolower((unsigned char)c);
    if (s.empty()) return -1;
    if (std::isdigit((unsigned char)s[0]) || s[0] == '-') {
        double v = std::atof(s.c_str()); return offsetMode ? 48 + (int)std::lround(v) : (int)std::lround(v);
    }
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7};   // a b c d e f g
    if (s[0] < 'a' || s[0] > 'g') return -1;
    int semi = base[s[0] - 'a']; size_t i = 1;
    while (i < s.size() && (s[i] == '#' || s[i] == 's' || s[i] == 'b' || s[i] == 'f')) { semi += (s[i] == '#' || s[i] == 's') ? 1 : -1; i++; }
    int oct = 3; if (i < s.size()) { if (!(std::isdigit((unsigned char)s[i]) || s[i] == '-')) return -1; oct = std::atoi(s.c_str() + i); }
    return 12 * (oct + 1) + semi;
}

// ---------------- разбор верхнего уровня:  fn("pattern").method(args)...
struct Lex {
    const std::string& s; size_t i = 0;
    explicit Lex(const std::string& str) : s(str) {}
    void ws() { for (;;) { while (i < s.size() && std::isspace((unsigned char)s[i])) i++; if (i + 1 < s.size() && s[i] == '/' && s[i + 1] == '/') { while (i < s.size() && s[i] != '\n') i++; } else break; } }
    bool eof() { ws(); return i >= s.size(); }
};

inline Result compile(const std::string& code) {
    Result R; Lex L(code);
    std::string kind; NP root; bool offsetMode = false; bool drums = false;
    L.ws();
    size_t st = L.i; while (L.i < code.size() && (std::isalpha((unsigned char)code[L.i]) || code[L.i] == '_')) L.i++;
    kind = code.substr(st, L.i - st);
    if (kind != "s" && kind != "sound" && kind != "note" && kind != "n") { R.error = "start with s(\"...\"), note(\"...\") or n(\"...\")"; return R; }
    L.ws(); if (L.i >= code.size() || code[L.i] != '(') { R.error = "'(' expected after " + kind; return R; } L.i++; L.ws();
    if (L.i >= code.size() || (code[L.i] != '"' && code[L.i] != '\'' && code[L.i] != '`')) { R.error = "pattern string expected"; return R; }
    char q = code[L.i++]; size_t ps = L.i; while (L.i < code.size() && code[L.i] != q) L.i++;
    if (L.i >= code.size()) { R.error = "unterminated string"; return R; }
    std::string pat = code.substr(ps, L.i - ps); L.i++; L.ws();
    if (L.i >= code.size() || code[L.i] != ')') { R.error = "')' expected"; return R; } L.i++;
    std::string err; { Mini m(pat, (int)ps); root = m.parse(err); } if (!err.empty()) { R.error = err; return R; }
    offsetMode = kind == "n"; drums = kind == "s" || kind == "sound";
    int addSemi = 0; int cycleShift = 0; (void)cycleShift;
    // методы
    for (;;) {
        L.ws(); if (L.i >= code.size()) break;
        if (code[L.i] == ';') { L.i++; continue; }
        if (code[L.i] != '.') { R.error = "'.' expected near position " + std::to_string(L.i); return R; }
        L.i++; size_t ms = L.i; while (L.i < code.size() && (std::isalnum((unsigned char)code[L.i]) || code[L.i] == '_')) L.i++;
        std::string m = code.substr(ms, L.i - ms); L.ws();
        if (L.i >= code.size() || code[L.i] != '(') { R.error = "'(' expected after ." + m; return R; } L.i++;
        // собираем аргументы как сырой текст до парной ')'
        int depth = 1; size_t as = L.i; bool inStr = false; char sq = 0;
        while (L.i < code.size()) { char c = code[L.i]; if (inStr) { if (c == sq) inStr = false; } else if (c == '"' || c == '\'') { inStr = true; sq = c; } else if (c == '(') depth++; else if (c == ')') { if (--depth == 0) break; } L.i++; }
        if (depth != 0) { R.error = "missing ')' in ." + m; return R; }
        std::string args = code.substr(as, L.i - as); L.i++;
        auto trim = [](std::string x) { size_t a = x.find_first_not_of(" \t\r\n"), b = x.find_last_not_of(" \t\r\n"); return a == std::string::npos ? std::string() : x.substr(a, b - a + 1); };
        args = trim(args);
        auto num = [&](double& v) { char* e = nullptr; v = std::strtod(args.c_str(), &e); return e != args.c_str() && trim(e).empty(); };
        auto strArg = [&](std::string& v) { if (args.size() >= 2 && (args[0] == '"' || args[0] == '\'') && args.back() == args[0]) { v = args.substr(1, args.size() - 2); return true; } return false; };
        double v = 0;
        if (m == "fast" || m == "slow") {
            if (!num(v) || v <= 0) { R.error = "." + m + "(n): positive number expected"; return R; }
            NP f = std::make_shared<Node>(); f->type = m == "fast" ? N_FAST : N_SLOW; f->factor = v; f->kids.push_back(root); root = f;
        } else if (m == "rev") {
            NP f = std::make_shared<Node>(); f->type = N_REV; f->kids.push_back(root); root = f;
        } else if (m == "add") {
            if (!num(v)) { R.error = ".add(n): number expected"; return R; } addSemi += (int)std::lround(v);
        } else if (m == "gain" || m == "velocity") {
            if (!num(v)) { R.error = "." + m + "(x): number expected"; return R; } R.gain = (float)std::max(0.0, std::min(2.0, v));
        } else if (m == "lpf" || m == "hpf" || m == "cutoff") {
            float* dst = m == "hpf" ? &R.hpf : &R.lpf;
            if (num(v)) { *dst = (float)std::max(20.0, std::min(20000.0, v)); }
            else if (m != "hpf") {   // sine.range(a,b) / saw.range / tri.range / square.range, необязательно .slow(n)
                size_t dot = args.find(".range("); std::string sh = dot == std::string::npos ? "" : args.substr(0, dot);
                if (sh != "sine" && sh != "saw" && sh != "tri" && sh != "square" && sh != "rand") { R.error = "." + m + ": number or sine.range(a,b) expected"; return R; }
                size_t e = args.find(')', dot); std::string in = args.substr(dot + 7, e - dot - 7); size_t cm = in.find(',');
                if (cm == std::string::npos) { R.error = ".range(a,b): two numbers expected"; return R; }
                R.lpfMod = true; R.modLo = (float)std::atof(in.substr(0, cm).c_str()); R.modHi = (float)std::atof(in.substr(cm + 1).c_str());
                R.modShape = sh == "sine" ? 0 : sh == "tri" ? 1 : sh == "saw" ? 2 : sh == "square" ? 3 : 4;
                size_t sl = args.find(".slow(", e); if (sl != std::string::npos) R.modCycles = (float)std::max(0.25, std::atof(args.c_str() + sl + 6));
                size_t fs = args.find(".fast(", e); if (fs != std::string::npos) R.modCycles = (float)std::max(0.03125, 1.0 / std::max(0.0001, std::atof(args.c_str() + fs + 6)));
            } else { R.error = ".hpf(x): number expected"; return R; }
        } else if (m == "s" || m == "sound" || m == "voice") {
            std::string sn; if (!strArg(sn)) { R.error = "." + m + "(\"name\"): string expected"; return R; }
            if (sn == "sawtooth" || sn == "saw") { R.voice = 0; R.shape = 0; } else if (sn == "square") { R.voice = 0; R.shape = 1; }
            else if (sn == "sine") { R.voice = 0; R.shape = 2; } else if (sn == "triangle" || sn == "tri") { R.voice = 0; R.shape = 3; }
            else if (sn == "fm") R.voice = 3; else if (sn == "wavetable" || sn == "wt") R.voice = 2; else if (sn == "pluck") R.voice = 6;
            else if (sn == "drums" || sn == "drum") R.voice = 4; else { R.error = "unknown voice '" + sn + "' (sawtooth square sine triangle fm wavetable pluck drums)"; return R; }
        } else if (m == "every") {
            size_t cm = args.find(','); if (cm == std::string::npos) { R.error = ".every(n, \"rev\")"; return R; }
            int n = std::max(2, std::atoi(args.c_str())); std::string fn = trim(args.substr(cm + 1)); if (fn.size() >= 2) fn = fn.substr(1, fn.size() - 2);
            // every(n, f): цикл n-1 из n играет f(pattern) -> <pat*(n-1) f(pat)>
            NP alt = std::make_shared<Node>(); alt->type = N_ALT;
            NP tr = root;
            if (fn == "rev") { tr = std::make_shared<Node>(); tr->type = N_REV; tr->kids.push_back(root); }
            else if (fn.rfind("fast", 0) == 0) { tr = std::make_shared<Node>(); tr->type = N_FAST; tr->factor = std::max(1.0, std::atof(fn.c_str() + 4)); if (tr->factor <= 0) tr->factor = 2; tr->kids.push_back(root); }
            else { R.error = ".every: use \"rev\" or \"fast2\""; return R; }
            for (int i = 0; i < n - 1; i++) alt->kids.push_back(root);
            alt->kids.push_back(tr);
            NP seq = std::make_shared<Node>(); seq->type = N_SEQ; seq->kids.push_back(alt); seq->weights.push_back(1.0); root = seq;
        } else { R.error = "unknown method ." + m + "(...)"; return R; }
    }
    // ---- вычисление событий
    R.cycles = period(root); R.lenBeats = 4.f * R.cycles;
    if (R.voice < 0 && drums) { R.voice = 4; }
    std::vector<Ev> evs; query(root, 0.0, (double)R.cycles, evs);
    std::sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.t0 < b.t0; });
    for (auto& e : evs) {
        if ((int)R.notes.size() >= 512) { R.error = "too many events (max 512)"; return R; }
        int p = R.voice == 4 ? drumPitch(e.name) : -1;
        if (p < 0) { p = notePitch(e.name, offsetMode); if (p < 0 && drums) p = drumPitch(e.name); }
        if (p < 0) { R.error = "unknown sound or note '" + e.name + "'"; R.notes.clear(); return R; }
        if (R.voice != 4) p += addSemi;
        p = std::max(0, std::min(127, p));
        float len = (float)((e.t1 - e.t0) * 4.0 * 0.92); if (R.voice == 4) len = std::min(len, 0.25f);
        R.notes.push_back({(float)(e.t0 * 4.0), std::max(0.05f, len), p, (int)std::lround(std::min(1.f, 0.8f * R.gain) * 127.f), e.srcS, e.srcE});
    }
    R.ok = true; return R;
}

}  // namespace strudel
