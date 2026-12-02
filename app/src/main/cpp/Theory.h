#pragma once
// Theory.h - музыкальная теория для TreeDAW: гаммы, аккорды, диатоника, функции, римские цифры,
// вторичные доминанты, заимствованные аккорды, голосоведение, арпеджио, определение тональности и аккордов.
// Только UI-поток (использует std::string / std::vector), в аудио-потоке не вызывается.
// Оригинальная реализация; понятия (интервалы, ступени, функции T/S/D, септаккорды, расширения, модальный обмен)
// - общая теория музыки. Ориентир по темам: M. Hewitt, "Harmony for Computer Musicians" (текст книги не используется).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace mdaw { namespace theory {

// ------------------------------------------------------------------ гаммы
struct ScaleDef { const char* name; int n; int iv[8]; };
static const ScaleDef SCALES[] = {
    {"Major (Ionian)", 7, {0, 2, 4, 5, 7, 9, 11}},
    {"Natural minor (Aeolian)", 7, {0, 2, 3, 5, 7, 8, 10}},
    {"Harmonic minor", 7, {0, 2, 3, 5, 7, 8, 11}},
    {"Melodic minor", 7, {0, 2, 3, 5, 7, 9, 11}},
    {"Dorian", 7, {0, 2, 3, 5, 7, 9, 10}},
    {"Phrygian", 7, {0, 1, 3, 5, 7, 8, 10}},
    {"Lydian", 7, {0, 2, 4, 6, 7, 9, 11}},
    {"Mixolydian", 7, {0, 2, 4, 5, 7, 9, 10}},
    {"Locrian", 7, {0, 1, 3, 5, 6, 8, 10}},
    {"Major pentatonic", 5, {0, 2, 4, 7, 9}},
    {"Minor pentatonic", 5, {0, 3, 5, 7, 10}},
    {"Blues", 6, {0, 3, 5, 6, 7, 10}},
    {"Whole tone", 6, {0, 2, 4, 6, 8, 10}},
};
static const int N_SCALES = (int)(sizeof(SCALES) / sizeof(SCALES[0]));
static inline int mod12(int x) { x %= 12; return x < 0 ? x + 12 : x; }
static inline bool seven(int sc) { return sc >= 0 && sc < N_SCALES && SCALES[sc].n == 7; }
static inline int scaleMask(int sc, int root) {
    if (sc < 0 || sc >= N_SCALES) sc = 0; int m = 0;
    for (int i = 0; i < SCALES[sc].n; i++) m |= 1 << mod12(root + SCALES[sc].iv[i]);
    return m;
}
/** Бемоли или диезы в названиях нот: по "мажорному эквиваленту" тональности. */
static inline bool useFlats(int root, int sc) {
    static const int shift[N_SCALES] = {0, 3, 3, 3, -2, -4, -5, -7, -11, 0, 3, 3, 0};
    int tonicMajor = mod12(root + shift[sc < 0 || sc >= N_SCALES ? 0 : sc]);
    return tonicMajor == 5 || tonicMajor == 10 || tonicMajor == 3 || tonicMajor == 8 || tonicMajor == 1 || tonicMajor == 6;
}
static inline std::string pcName(int pc, bool flats) {
    static const char* S[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static const char* F[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    return flats ? F[mod12(pc)] : S[mod12(pc)];
}
static inline std::string noteName(int midi, bool flats) { char b[8]; std::snprintf(b, sizeof b, "%d", midi / 12 - 1); return pcName(midi, flats) + b; }

// ------------------------------------------------------------------ типы аккордов
struct ChordType { const char* sym; const char* name; int n; int iv[7]; };
static const ChordType CHORDS[] = {
    {"", "major", 3, {0, 4, 7}},            {"m", "minor", 3, {0, 3, 7}},           {"dim", "diminished", 3, {0, 3, 6}},
    {"aug", "augmented", 3, {0, 4, 8}},     {"sus2", "suspended 2nd", 3, {0, 2, 7}}, {"sus4", "suspended 4th", 3, {0, 5, 7}},
    {"5", "power chord", 2, {0, 7}},
    {"6", "major 6th", 4, {0, 4, 7, 9}},    {"m6", "minor 6th", 4, {0, 3, 7, 9}},
    {"7", "dominant 7th", 4, {0, 4, 7, 10}}, {"maj7", "major 7th", 4, {0, 4, 7, 11}}, {"m7", "minor 7th", 4, {0, 3, 7, 10}},
    {"mMaj7", "minor-major 7th", 4, {0, 3, 7, 11}}, {"dim7", "diminished 7th", 4, {0, 3, 6, 9}}, {"m7b5", "half-diminished", 4, {0, 3, 6, 10}},
    {"aug7", "augmented 7th", 4, {0, 4, 8, 10}}, {"7sus4", "dominant 7 sus4", 4, {0, 5, 7, 10}},
    {"add9", "add 9", 4, {0, 4, 7, 14}},    {"madd9", "minor add 9", 4, {0, 3, 7, 14}}, {"6/9", "six-nine", 5, {0, 4, 7, 9, 14}},
    {"9", "dominant 9th", 5, {0, 4, 7, 10, 14}}, {"maj9", "major 9th", 5, {0, 4, 7, 11, 14}}, {"m9", "minor 9th", 5, {0, 3, 7, 10, 14}},
    {"7b9", "7 flat 9", 5, {0, 4, 7, 10, 13}}, {"7#9", "7 sharp 9", 5, {0, 4, 7, 10, 15}},
    {"7#11", "7 sharp 11", 5, {0, 4, 7, 10, 18}}, {"7b13", "7 flat 13", 5, {0, 4, 7, 10, 20}}, {"maj7#11", "major 7 sharp 11", 5, {0, 4, 7, 11, 18}},
    {"maj7#5", "augmented major 7th", 4, {0, 4, 8, 11}},
    {"11", "dominant 11th", 6, {0, 4, 7, 10, 14, 17}}, {"m11", "minor 11th", 6, {0, 3, 7, 10, 14, 17}},
    {"13", "dominant 13th", 6, {0, 4, 7, 10, 14, 21}}, {"maj13", "major 13th", 6, {0, 4, 7, 11, 14, 21}}, {"m13", "minor 13th", 6, {0, 3, 7, 10, 14, 21}},
    // аккорды увеличенной сексты (ступень b6 как корень)
    {"It+6", "Italian sixth", 3, {0, 4, 10}}, {"Fr+6", "French sixth", 4, {0, 4, 6, 10}}, {"Ger+6", "German sixth", 4, {0, 4, 7, 10}},
};
static const int N_CHORDS = (int)(sizeof(CHORDS) / sizeof(CHORDS[0]));
static inline bool isMinorType(const char* s) {
    return s[0] == 'm' && std::string(s) != "maj7" && std::string(s) != "maj9" && std::string(s) != "maj13" && std::string(s) != "maj7#11";
}
static inline bool isMinorish(int ti) { std::string s = CHORDS[ti].sym; return isMinorType(CHORDS[ti].sym) || s == "dim" || s == "dim7"; }

static inline int chordMask(int ti) { int m = 0; for (int i = 0; i < CHORDS[ti].n; i++) m |= 1 << mod12(CHORDS[ti].iv[i]); return m; }

static inline std::string normSuffix(std::string s) {
    auto rep = [&](const char* a, const char* b) { if (s == a) s = b; };
    rep("maj", ""); rep("M", ""); rep("min", "m"); rep("-", "m"); rep("M7", "maj7"); rep("Maj7", "maj7"); rep("\xCE\x94", "maj7"); rep("\xCE\x94" "7", "maj7");
    rep("min7", "m7"); rep("-7", "m7"); rep("\xC2\xB0", "dim"); rep("o", "dim"); rep("\xC2\xB0" "7", "dim7"); rep("o7", "dim7");
    rep("\xC3\xB8", "m7b5"); rep("\xC3\xB8" "7", "m7b5"); rep("m7-5", "m7b5"); rep("+", "aug"); rep("m(maj7)", "mMaj7"); rep("mM7", "mMaj7");
    rep("dom7", "7"); rep("sus", "sus4"); rep("7sus", "7sus4"); rep("mb5", "dim"); rep("maj7b5", "maj7#11"); rep("+7", "aug7"); rep("M9", "maj9"); rep("min9", "m9");
    return s;
}
static inline int findType(const std::string& sym) {
    std::string s = normSuffix(sym);
    for (int i = 0; i < N_CHORDS; i++) if (s == CHORDS[i].sym) return i;
    return -1;
}

// ------------------------------------------------------------------ аккорд
struct Chord {
    int root = 0, type = 0, bass = -1;   // корень (pc), тип, нота баса (pc) или -1
    float beats = 0.f;                   // 0 = по умолчанию
    std::string symbol, roman, func;
    int n() const { return CHORDS[type].n; }
};
static inline std::vector<int> chordPitches(const Chord& c, int rootMidi) {
    std::vector<int> v; for (int i = 0; i < CHORDS[c.type].n; i++) v.push_back(rootMidi + CHORDS[c.type].iv[i]); return v;
}
static inline std::string chordSymbol(int root, int type, int bass, bool flats) {
    std::string s = pcName(root, flats) + CHORDS[type].sym;
    if (bass >= 0 && mod12(bass) != mod12(root)) s += "/" + pcName(bass, flats);
    return s;
}

// ------------------------------------------------------------------ римские цифры и функции
static inline const char* NUM_UP[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};
static inline const char* NUM_LO[7] = {"i", "ii", "iii", "iv", "v", "vi", "vii"};
static inline const char* funcOfDegree(int d) {   // 0..6
    static const char* F[7] = {"T", "S", "T/D", "S", "D", "T/S", "D"};
    return F[d];
}
static inline std::string romanSuffix(int ti) {
    std::string s = CHORDS[ti].sym;
    if (s == "") return ""; if (s == "m") return ""; if (s == "dim") return "\xC2\xB0"; if (s == "aug") return "+";
    if (s == "m7") return "7"; if (s == "dim7") return "\xC2\xB0" "7"; if (s == "m7b5") return "\xC3\xB8" "7"; if (s == "mMaj7") return "maj7";
    if (s == "m6") return "6"; if (s == "m9") return "9"; if (s == "m11") return "11"; if (s == "m13") return "13"; if (s == "madd9") return "add9";
    return s;
}
/** Римская цифра аккорда относительно тональности. */
static inline std::string romanOf(int root, int ti, int keyRoot, int sc) {
    if (!seven(sc)) sc = 0;
    int rel = mod12(root - keyRoot), deg = -1; std::string acc;
    for (int i = 0; i < 7; i++) if (SCALES[sc].iv[i] == rel) { deg = i; break; }
    if (deg < 0) for (int i = 0; i < 7; i++) if (SCALES[sc].iv[i] == mod12(rel + 1)) { deg = i; acc = "b"; break; }
    if (deg < 0) for (int i = 0; i < 7; i++) if (SCALES[sc].iv[i] == mod12(rel - 1)) { deg = i; acc = "#"; break; }
    if (deg < 0) return "?";
    return acc + (isMinorish(ti) ? NUM_LO[deg] : NUM_UP[deg]) + romanSuffix(ti);
}

static inline bool chordInScale(int root, int ti, int keyRoot, int sc) {
    int m = scaleMask(sc, keyRoot);
    for (int i = 0; i < CHORDS[ti].n; i++) if (!(m & (1 << mod12(root + CHORDS[ti].iv[i])))) return false;
    return true;
}
static inline bool isDomType(int ti) { std::string s = CHORDS[ti].sym; return s == "" || s == "7" || s == "9" || s == "13" || s == "7b9" || s == "7#9" || s == "7#11" || s == "7b13" || s == "7sus4"; }
static inline bool isDom7Type(int ti) { std::string s = CHORDS[ti].sym; return s == "7" || s == "9" || s == "13" || s == "7b9" || s == "7#9" || s == "7#11" || s == "7b13"; }

/** Смысл аккорда в тональности: функция, вторичная доминанта, замена тритоном, заимствование. */
static inline std::string chordRole(int root, int ti, int keyRoot, int sc) {
    if (!seven(sc)) return "";
    if (chordInScale(root, ti, keyRoot, sc)) {
        int rel = mod12(root - keyRoot);
        for (int d = 0; d < 7; d++) if (SCALES[sc].iv[d] == rel) {
            std::string f = funcOfDegree(d); return f == "T" ? "tonic" : f == "S" ? "subdominant" : f == "D" ? "dominant" : f == "T/D" ? "tonic/dominant" : "tonic/subdominant";
        }
    }
    for (int d = 0; d < 7; d++) {
        int tr = mod12(keyRoot + SCALES[sc].iv[d]);
        if (isDomType(ti) && root == mod12(tr + 7) && d != 0) return std::string("secondary dominant V/") + NUM_UP[d];
        if (isDom7Type(ti) && root == mod12(tr + 1)) return d == 0 ? "tritone substitute of V7" : std::string("tritone substitute of V7/") + NUM_UP[d];
    }
    if (sc == 0 && chordInScale(root, ti, keyRoot, 1)) return "borrowed from the parallel minor (modal interchange)";
    if (sc == 0 && mod12(root - keyRoot) == 1 && std::string(CHORDS[ti].sym).empty()) return "Neapolitan (bII)";
    std::string s = CHORDS[ti].sym; if (s == "It+6" || s == "Fr+6" || s == "Ger+6") return "augmented sixth (leads to V)";
    return "chromatic";
}

// ------------------------------------------------------------------ разбор прогрессий
struct ParseResult { bool ok = false; std::string err; Chord chord; };

static inline int letterPc(char c) { switch (c) { case 'C': return 0; case 'D': return 2; case 'E': return 4; case 'F': return 5; case 'G': return 7; case 'A': return 9; case 'B': return 11; } return -1; }

static inline ParseResult parseRoman(const std::string& tok0, int keyRoot, int sc, bool flats);

/** Один токен: символ аккорда (Am7, F#m7b5, C/E) или римская цифра (ii7, V7/V, bVII, subV7, It6). Необязательная длительность в долях ":2". */
static inline ParseResult parseToken(const std::string& tok0, int keyRoot, int sc, bool flats) {
    ParseResult r; std::string tok = tok0; float beats = 0.f;
    size_t colon = tok.find(':');
    if (colon != std::string::npos) { beats = (float)std::atof(tok.c_str() + colon + 1); tok = tok.substr(0, colon); if (beats <= 0.f || beats > 64.f) { r.err = "bad duration in '" + tok0 + "'"; return r; } }
    if (tok.empty()) { r.err = "empty chord"; return r; }
    char c0 = tok[0];
    bool augTok = tok == "It6" || tok == "Fr6" || tok == "Ger6" || tok == "It+6" || tok == "Fr+6" || tok == "Ger+6";
    if (letterPc(c0) >= 0 && !augTok) {   // символ аккорда
        int root = letterPc(c0); size_t i = 1;
        while (i < tok.size() && (tok[i] == '#' || tok[i] == 'b')) { root += tok[i] == '#' ? 1 : -1; i++; }
        std::string rest = tok.substr(i), bassS; size_t sl = rest.find('/');
        int bass = -1;
        if (sl != std::string::npos && sl + 1 < rest.size() && letterPc(rest[sl + 1]) >= 0 && rest.find("6/9") == std::string::npos) {
            bassS = rest.substr(sl + 1); rest = rest.substr(0, sl);
            bass = letterPc(bassS[0]); for (size_t k = 1; k < bassS.size(); k++) bass += bassS[k] == '#' ? 1 : bassS[k] == 'b' ? -1 : 0;
        }
        int ti = findType(rest);
        if (ti < 0) { r.err = "unknown chord quality '" + rest + "' in '" + tok0 + "'"; return r; }
        r.chord.root = mod12(root); r.chord.type = ti; r.chord.bass = bass < 0 ? -1 : mod12(bass); r.chord.beats = beats;
        bool fl2 = tok.size() > 1 && tok[1] == 'b' ? true : (tok.size() > 1 && tok[1] == '#') ? false : flats;
        r.chord.symbol = chordSymbol(r.chord.root, ti, r.chord.bass, fl2);
        r.chord.roman = romanOf(r.chord.root, ti, keyRoot, sc); r.chord.func = chordRole(r.chord.root, ti, keyRoot, sc);
        r.ok = true; return r;
    }
    r = parseRoman(tok, keyRoot, sc, flats); r.chord.beats = beats; return r;
}

static inline ParseResult parseRoman(const std::string& tok0, int keyRoot, int sc, bool flats) {
    ParseResult r; std::string tok = tok0;
    if (!seven(sc)) { r.err = "Roman numerals need a 7-note scale"; return r; }
    // замена тритоном: subV7, subV7/ii
    if (tok.size() > 3 && tok.compare(0, 3, "sub") == 0) {
        ParseResult in = parseRoman(tok.substr(3), keyRoot, sc, flats); if (!in.ok) return in;
        in.chord.root = mod12(in.chord.root + 6); in.chord.symbol = chordSymbol(in.chord.root, in.chord.type, -1, true);
        in.chord.roman = "sub" + in.chord.roman; in.chord.func = chordRole(in.chord.root, in.chord.type, keyRoot, sc); return in;
    }
    // аккорды увеличенной сексты
    if (tok == "It6" || tok == "Fr6" || tok == "Ger6" || tok == "It+6" || tok == "Fr+6" || tok == "Ger+6") {
        std::string nm = tok[0] == 'I' ? "It+6" : tok[0] == 'F' ? "Fr+6" : "Ger+6"; int ti = findType(nm);
        r.chord.root = mod12(keyRoot + 8); r.chord.type = ti; r.chord.symbol = pcName(r.chord.root, true) + nm; r.chord.roman = nm; r.chord.func = "augmented sixth (leads to V)"; r.ok = true; return r;
    }
    // вторичная доминанта / вторичная функция: X/Y
    size_t sl = tok.find('/');
    if (sl != std::string::npos && sl > 0 && sl + 1 < tok.size() && tok.find("6/9") == std::string::npos) {
        std::string tgt = tok.substr(sl + 1), head = tok.substr(0, sl);
        size_t i = 0; int acc = 0; while (i < tgt.size() && (tgt[i] == 'b' || tgt[i] == '#')) { acc += tgt[i] == 'b' ? -1 : 1; i++; }
        size_t j = i; while (j < tgt.size() && std::strchr("IiVv", tgt[j])) j++;
        std::string nm = tgt.substr(i, j - i); if (j != tgt.size() || nm.empty()) { r.err = "bad target '" + tgt + "' in '" + tok0 + "'"; return r; }
        int d = -1; for (int k = 0; k < 7; k++) if (nm == NUM_UP[k] || nm == NUM_LO[k]) d = k;
        if (d < 0) { r.err = "bad target numeral '" + nm + "'"; return r; }
        int tRoot = mod12(keyRoot + SCALES[sc].iv[d] + acc); bool minorTarget = std::islower((unsigned char)nm[0]);
        ParseResult in = parseRoman(head, tRoot, minorTarget ? 1 : 0, flats); if (!in.ok) return in;
        in.chord.roman = tok0; in.chord.func = chordRole(in.chord.root, in.chord.type, keyRoot, sc);
        in.chord.symbol = chordSymbol(in.chord.root, in.chord.type, -1, flats); return in;
    }
    size_t i = 0; int acc = 0;
    while (i < tok.size() && (tok[i] == 'b' || tok[i] == '#')) { acc += tok[i] == 'b' ? -1 : 1; i++; }
    size_t j = i; while (j < tok.size() && std::strchr("IiVv", tok[j])) j++;
    std::string nm = tok.substr(i, j - i);
    int d = -1; for (int k = 0; k < 7; k++) if (nm == NUM_UP[k] || nm == NUM_LO[k]) d = k;
    if (d < 0 || (nm.size() > 1 && !(nm == NUM_UP[d] || nm == NUM_LO[d]))) { r.err = "unknown chord '" + tok0 + "'"; return r; }
    bool upper = std::isupper((unsigned char)nm[0]) != 0;
    std::string suf = tok.substr(j), q;
    // качество
    auto starts = [&](const char* p) { size_t n = std::strlen(p); return suf.compare(0, n, p) == 0 ? n : (size_t)0; };
    size_t n;
    if ((n = starts("\xC2\xB0")) || (n = starts("dim")) || (n = starts("o"))) { std::string rest = suf.substr(n); q = rest.empty() ? "dim" : rest == "7" ? "dim7" : "?"; }
    else if ((n = starts("\xC3\xB8")) || (n = starts("m7b5"))) { q = "m7b5"; }
    else if ((n = starts("+")) || (n = starts("aug"))) { std::string rest = suf.substr(n); q = rest.empty() ? "aug" : rest == "7" ? "aug7" : "?"; }
    else if (suf.compare(0, 3, "sus") == 0 || suf.compare(0, 4, "7sus") == 0) q = suf;
    else if (!upper && suf == "maj7") q = "mMaj7";
    else q = (upper ? "" : "m") + suf;
    int ti = findType(q);
    if (ti < 0) { r.err = "unknown chord quality '" + suf + "' in '" + tok0 + "'"; return r; }
    int off = SCALES[sc].iv[d] + acc;
    if (sc == 1 && d == 6 && acc == 0) { std::string s = CHORDS[ti].sym; if (s == "dim" || s == "dim7" || s == "m7b5") off += 1; }   // vii° в миноре - вводный тон
    r.chord.root = mod12(keyRoot + off); r.chord.type = ti;
    r.chord.symbol = chordSymbol(r.chord.root, ti, -1, acc < 0 ? true : acc > 0 ? false : flats); r.chord.roman = tok0;
    r.chord.func = chordRole(r.chord.root, ti, keyRoot, sc);
    r.ok = true; return r;
}

static inline std::vector<std::string> splitTokens(const std::string& s) {
    std::vector<std::string> out; std::string cur;
    for (char ch : s) { if (ch == ' ' || ch == ',' || ch == '|' || ch == ';' || ch == '\n' || ch == '\t') { if (!cur.empty()) { out.push_back(cur); cur.clear(); } } else cur += ch; }
    if (!cur.empty()) out.push_back(cur);
    return out;
}
/** Разбор всей прогрессии; при ошибке возвращает false и сообщение. */
static inline bool parseProgression(const std::string& text, int keyRoot, int sc, std::vector<Chord>& out, std::string& err) {
    bool fl = useFlats(keyRoot, sc); out.clear();
    for (const std::string& t : splitTokens(text)) { ParseResult r = parseToken(t, keyRoot, sc, fl); if (!r.ok) { err = r.err; return false; } out.push_back(r.chord); }
    if (out.empty()) { err = "empty progression"; return false; }
    return true;
}

// ------------------------------------------------------------------ диатонические аккорды
/** ext: 0 трезвучие, 1 септаккорд, 2 нона, 3 ундецима, 4 терцдецима. Аккорд строится терциями гаммы. */
static inline bool diatonicChord(int root, int sc, int degree, int ext, Chord& c) {
    if (!seven(sc) || degree < 0 || degree > 6) return false;
    static const int steps[5] = {2, 3, 4, 5, 6};   // сколько нот в стопке: 3,4,5,6,7
    int notes = steps[std::max(0, std::min(4, ext))] + 1;
    int base = SCALES[sc].iv[degree]; int iv[7];
    int cnt = 0;
    for (int k = 0; k < notes; k++) { if (ext == 4 && k == 5) continue; int d = degree + 2 * k; int o = d / 7, dd = d % 7; iv[cnt++] = SCALES[sc].iv[dd] + 12 * o - base; }
    // найти тип по маске интервалов (с октавой, чтобы отличать add9 от sus2 и т.п.)
    int best = -1;
    for (int t = 0; t < N_CHORDS && best < 0; t++) {
        if (CHORDS[t].n != cnt) continue; bool ok = true;
        for (int i = 0; i < cnt; i++) if (CHORDS[t].iv[i] != iv[i]) { ok = false; break; }
        if (ok) best = t;
    }
    if (best < 0) {   // нет в таблице - ближайший по маске по-модулю 12
        int m = 0; for (int i = 0; i < cnt; i++) m |= 1 << mod12(iv[i]);
        for (int t = 0; t < N_CHORDS && best < 0; t++) if (chordMask(t) == m) best = t;
    }
    if (best < 0) {   // нестандартный набор (напр. 11-й аккорд на минорной ступени без таблицы): урезаем до септаккорда
        for (int t = 0; t < N_CHORDS && best < 0; t++) { if (CHORDS[t].n != 4) continue; bool ok = true; for (int i = 0; i < 4; i++) if (CHORDS[t].iv[i] != iv[i]) { ok = false; break; } if (ok) best = t; }
    }
    if (best < 0) return false;
    c.root = mod12(root + base); c.type = best; c.bass = -1; c.beats = 0.f;
    bool fl = useFlats(root, sc); c.symbol = chordSymbol(c.root, best, -1, fl); c.roman = romanOf(c.root, best, root, sc);
    c.func = chordRole(c.root, best, root, sc); return true;
}

// ------------------------------------------------------------------ интервалы / определение аккорда
static inline std::string intervalName(int semis) {
    static const char* N[13] = {"unison", "minor 2nd", "major 2nd", "minor 3rd", "major 3rd", "perfect 4th", "tritone", "perfect 5th", "minor 6th", "major 6th", "minor 7th", "major 7th", "octave"};
    int a = std::abs(semis); if (a <= 12) return N[a];
    return std::string(N[a % 12 == 0 ? 12 : a % 12]) + " + octave" + (a > 24 ? "s" : "");
}
struct Detected { bool ok = false; int root = 0, type = 0, bass = 0; std::string name; };
static inline Detected detectChord(const std::vector<int>& pitches, bool flats = false) {
    Detected d; if (pitches.empty()) return d;
    int lowest = *std::min_element(pitches.begin(), pitches.end()); int bassPc = mod12(lowest);
    int mask = 0; for (int p : pitches) mask |= 1 << mod12(p);
    int cnt = 0; for (int i = 0; i < 12; i++) if (mask & (1 << i)) cnt++;
    if (cnt == 1) { d.ok = true; d.root = bassPc; d.type = -1; d.bass = bassPc; d.name = pcName(bassPc, flats); return d; }
    std::vector<int> cand; cand.push_back(bassPc);
    std::vector<int> sorted = pitches; std::sort(sorted.begin(), sorted.end());
    for (int p : sorted) { int pc = mod12(p); if (std::find(cand.begin(), cand.end(), pc) == cand.end()) cand.push_back(pc); }
    // сначала типы, пригодные для корня-баса, потом остальные корни; из типов предпочитаем сначала трезвучия и септаккорды
    for (int r : cand) {
        int rel = 0; for (int i = 0; i < 12; i++) if (mask & (1 << i)) rel |= 1 << mod12(i - r);
        for (int t = 0; t < N_CHORDS; t++) {
            std::string s = CHORDS[t].sym; if (s == "It+6" || s == "Fr+6" || s == "Ger+6") continue;
            if (chordMask(t) == rel) { d.ok = true; d.root = r; d.type = t; d.bass = bassPc; d.name = chordSymbol(r, t, bassPc, flats); return d; }
        }
    }
    return d;
}

// ------------------------------------------------------------------ вывод нот
struct NoteOut { float start, len; int pitch, vel; };
struct BuildSpec {
    int root = 0, scale = 0;
    std::string prog = "I vi IV V";
    float beatsPer = 4.f;        // длительность аккорда по умолчанию
    int voicing = 1;             // 0 корневое положение, 1 плавное голосоведение, 2 открытое (drop 2), 3 широкое
    int octave = 4;              // центральная октава верхних голосов
    int bass = 1;                // 0 нет, 1 бас = корень (на 2 октавы ниже), 2 корень + октава
    int arp = 0;                 // 0 аккорды; 1 вверх, 2 вниз, 3 вверх-вниз, 4 Альберти, 5 случайно, 6 терции (сквозь аккорд)
    float arpStep = 0.5f;        // шаг арпеджио, доли
    int rhythm = 0;              // для аккордов: 0 держать, 1 четверти, 2 оффбит, 3 чарльстон, 4 восьмые
    int vel = 96;
    unsigned seed = 1;
};

static inline int countParallels(const std::vector<int>& a, const std::vector<int>& b) {
    if (a.size() != b.size() || a.size() < 2) return 0; int n = 0;
    for (size_t i = 0; i < a.size(); i++) for (size_t j = i + 1; j < a.size(); j++) {
        int da = a[i] - a[j], db = b[i] - b[j];
        int ia = std::abs(da) % 12, ib = std::abs(db) % 12;
        if ((ia == 7 && ib == 7) || (ia == 0 && ib == 0 && da != 0 && db != 0)) {
            int mi = b[i] - a[i], mj = b[j] - a[j];
            if (mi != 0 && mj != 0 && ((mi > 0) == (mj > 0))) n++;
        }
    }
    return n;
}
static inline std::vector<int> sortedCopy(std::vector<int> v) { std::sort(v.begin(), v.end()); return v; }

/** Подбор расположения голосов: корневое положение, плавное голосоведение без параллельных квинт и октав, drop 2, широкое. */
static inline std::vector<int> voiceChord(const Chord& c, const std::vector<int>* prev, int voicing, int centerMidi) {
    int k = CHORDS[c.type].n; std::vector<int> base;
    for (int i = 0; i < k; i++) base.push_back(mod12(c.root + CHORDS[c.type].iv[i]));
    auto meanOf = [](const std::vector<int>& v) { double s = 0; for (int x : v) s += x; return s / (double)v.size(); };
    // корневое положение, сдвинутое к центру
    std::vector<int> rootPos; { int p = centerMidi - 6; while (mod12(p) != base[0]) p++; rootPos.push_back(p);
        for (int i = 1; i < k; i++) { int q = rootPos.back() + 1; while (mod12(q) != base[i]) q++; rootPos.push_back(q); }
        while (meanOf(rootPos) > centerMidi + 6) for (int& x : rootPos) x -= 12; while (meanOf(rootPos) < centerMidi - 2) for (int& x : rootPos) x += 12; }
    std::vector<int> best = rootPos;
    if (voicing != 0 && prev && !prev->empty()) {
        double bestScore = 1e18;
        for (int inv = 0; inv < k; inv++) for (int shift = -1; shift <= 1; shift++) {
            std::vector<int> v; int p = centerMidi - 12 + shift * 12; while (mod12(p) != base[inv]) p++; v.push_back(p);
            for (int i = 1; i < k; i++) { int q = v.back() + 1; while (mod12(q) != base[(inv + i) % k]) q++; v.push_back(q); }
            double s = std::fabs(meanOf(v) - (centerMidi + 3.0)) * 1.2; int spread = v.back() - v.front(); if (spread > 17) s += (spread - 17) * 3.0;
            double move = 0; for (int pp : *prev) { int bd = 99; for (int q : v) bd = std::min(bd, std::abs(q - pp)); move += bd; }
            s += move; if (prev->size() == v.size()) s += 40.0 * countParallels(*prev, v);
            if (s < bestScore) { bestScore = s; best = v; }
        }
    }
    best = sortedCopy(best);
    if (voicing == 2 && best.size() >= 4) { best[best.size() - 2] -= 12; best = sortedCopy(best); }                    // drop 2
    if (voicing == 3 && best.size() >= 3) { for (size_t i = 1; i < best.size(); i += 2) best[i] += 12; best = sortedCopy(best); }   // широкое
    return best;
}

/** Строит ноты прогрессии. Возвращает false и сообщение при ошибке. */
static inline bool buildProgression(const BuildSpec& sp, std::vector<NoteOut>& out, float& lenBeats, std::string& summary, std::string& err) {
    std::vector<Chord> chords; if (!parseProgression(sp.prog, sp.root, sp.scale, chords, err)) return false;
    out.clear(); summary.clear(); float t = 0.f; std::vector<int> prev; bool havePrev = false;
    unsigned rng = sp.seed ? sp.seed : 1u; auto rnd = [&]() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) & 0xFFFF; };
    int center = (sp.octave + 1) * 12;   // середина верхних голосов (октава 4 -> C4=60)
    for (size_t ci = 0; ci < chords.size(); ci++) {
        const Chord& c = chords[ci]; float len = c.beats > 0 ? c.beats : sp.beatsPer;
        if (!summary.empty()) summary += "  "; summary += c.symbol + "(" + c.roman + ")";
        std::vector<int> v = voiceChord(c, havePrev ? &prev : nullptr, sp.voicing, center);
        prev = v; havePrev = true;
        auto add = [&](float st, float ln, int p, int vel) { if (p < 0 || p > 127 || out.size() >= 480) return; out.push_back({st, ln, p, std::max(1, std::min(127, vel))}); };
        // бас
        if (sp.bass > 0) {
            int bpc = c.bass >= 0 ? c.bass : c.root; int bp = 36 + mod12(bpc - 36);   // C2..B2
            add(t, len, bp, sp.vel + 6); if (sp.bass == 2) add(t, len, bp + 12, sp.vel - 20);
        }
        if (sp.arp > 0) {
            std::vector<int> seq = v; int n = (int)seq.size(); std::vector<int> pat;
            switch (sp.arp) {
                case 1: for (int i = 0; i < n; i++) pat.push_back(i); break;
                case 2: for (int i = n - 1; i >= 0; i--) pat.push_back(i); break;
                case 3: for (int i = 0; i < n; i++) pat.push_back(i); for (int i = n - 2; i >= 1; i--) pat.push_back(i); break;
                case 4: if (n >= 3) { pat = {0, n - 1, 1, n - 1}; } else for (int i = 0; i < n; i++) pat.push_back(i); break;
                case 5: for (int i = 0; i < 16; i++) pat.push_back((int)(rnd() % n)); break;
                default: { for (int i = 0; i < n; i++) pat.push_back(i); for (int i = 0; i < n; i++) seq.push_back(seq[i] + 12); n = (int)seq.size(); pat.clear(); for (int i = 0; i < n; i++) pat.push_back(i); } break;
            }
            int step = std::max(1, (int)std::lround(len / std::max(0.125f, sp.arpStep))); int pi = 0;
            for (int s = 0; s < step; s++) { int idx = pat[pi % pat.size()]; pi++; add(t + s * sp.arpStep, sp.arpStep * 0.9f, seq[std::min((int)seq.size() - 1, idx)], sp.vel - (s % 4 ? 12 : 0)); }
        } else {
            auto block = [&](float st, float ln, int vel) { for (int p : v) add(st, ln, p, vel); };
            switch (sp.rhythm) {
                case 1: for (float b = 0; b < len - 1e-4f; b += 1.f) block(t + b, 0.9f, sp.vel - (std::fmod(b, 4.f) == 0.f ? 0 : 10)); break;
                case 2: for (float b = 0.5f; b < len - 1e-4f; b += 1.f) block(t + b, 0.4f, sp.vel); break;
                case 3: for (float b = 0; b + 2.5f < len + 1e-4f; b += 4.f) { block(t + b, 1.5f, sp.vel); block(t + b + 2.5f, 0.5f, sp.vel - 10); } if (len < 3.f) block(t, len, sp.vel); break;
                case 4: for (float b = 0; b < len - 1e-4f; b += 0.5f) block(t + b, 0.45f, sp.vel - (std::fmod(b, 1.f) == 0.f ? 0 : 14)); break;
                default: block(t, len, sp.vel);
            }
        }
        t += len;
    }
    lenBeats = std::max(1.f, std::ceil(t / 4.f) * 4.f);   // длина клипа кратна такту
    return true;
}

// ------------------------------------------------------------------ анализ: тональность, аккорды, каденции, параллели
struct KeyGuess { int root, minor; double score; };
static inline std::vector<KeyGuess> guessKey(const double pcw[12]) {
    static const double MAJ[12] = {6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
    static const double MIN[12] = {6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17};
    std::vector<KeyGuess> out; double mean = 0; for (int i = 0; i < 12; i++) mean += pcw[i]; mean /= 12.0;
    for (int m = 0; m < 2; m++) for (int r = 0; r < 12; r++) {
        const double* P = m ? MIN : MAJ; double pm = 0; for (int i = 0; i < 12; i++) pm += P[i]; pm /= 12.0;
        double num = 0, da = 0, db = 0;
        for (int i = 0; i < 12; i++) { double a = pcw[mod12(r + i)] - mean, b = P[i] - pm; num += a * b; da += a * a; db += b * b; }
        out.push_back({r, m, (da > 1e-12 && db > 1e-12) ? num / std::sqrt(da * db) : 0.0});
    }
    std::sort(out.begin(), out.end(), [](const KeyGuess& a, const KeyGuess& b) { return a.score > b.score; });
    return out;
}

struct InNote { float start, len; int pitch; };
/** Анализ MIDI-клипа: тональность, аккорд в каждом окне step долей, римские цифры, роли, каденция, параллельные квинты/октавы. */
static inline std::string analyze(const std::vector<InNote>& notes, float lenBeats, float step) {
    if (notes.empty()) return "No notes to analyse.";
    if (step < 1.f) step = 1.f; if (lenBeats < step) lenBeats = step;
    double pcw[12] = {0}; for (auto& n : notes) pcw[mod12(n.pitch)] += n.len;
    auto keys = guessKey(pcw); int kr = keys[0].root, km = keys[0].minor; int sc = km ? 1 : 0; bool fl = useFlats(kr, sc);
    std::string out; char buf[160];
    std::snprintf(buf, sizeof buf, "Key: %s %s (confidence %.0f%%)", pcName(kr, fl).c_str(), km ? "minor" : "major", std::max(0.0, keys[0].score) * 100.0); out += buf;
    std::snprintf(buf, sizeof buf, "\nAlternative: %s %s", pcName(keys[1].root, useFlats(keys[1].root, keys[1].minor ? 1 : 0)).c_str(), keys[1].minor ? "minor" : "major"); out += buf;
    int windows = (int)std::ceil(lenBeats / step - 1e-4f);
    std::vector<Detected> dets; std::vector<std::vector<int>> starts;
    for (int w = 0; w < windows; w++) {
        float a = w * step, b = a + step; double wt[12] = {0}; int low = 999; double mx = 0; std::vector<int> started;
        for (auto& n : notes) { float ov = std::min(b, n.start + n.len) - std::max(a, n.start); if (ov <= 1e-4f) continue; wt[mod12(n.pitch)] += ov; low = std::min(low, n.pitch); if (n.start >= a - 1e-4f && n.start < b) started.push_back(n.pitch); }
        for (int i = 0; i < 12; i++) mx = std::max(mx, wt[i]);
        std::vector<int> ps; for (int i = 0; i < 12; i++) if (wt[i] >= mx * 0.3 && wt[i] > 0) { int p = i; while (p < low) p += 12; ps.push_back(p); }
        if (low != 999) { int lowPc = mod12(low); for (auto& p : ps) if (mod12(p) == lowPc) p = low; }
        Detected d = ps.empty() ? Detected() : detectChord(ps, fl); dets.push_back(d); starts.push_back(sortedCopy(started));
        std::snprintf(buf, sizeof buf, "\n%.4g-%.4g: ", a, b); out += buf;
        if (!d.ok) { out += "-"; continue; }
        out += d.name;
        if (d.type >= 0) { out += "  = " + romanOf(d.root, d.type, kr, sc); std::string role = chordRole(d.root, d.type, kr, sc); if (!role.empty()) out += "  (" + role + ")"; }
    }
    // каденция по последним двум аккордам
    int n = (int)dets.size(); int b2 = n - 1; while (b2 >= 0 && !(dets[b2].ok && dets[b2].type >= 0)) b2--;
    int b1 = b2 - 1; while (b1 >= 0 && !(dets[b1].ok && dets[b1].type >= 0)) b1--;
    if (b1 >= 0 && b2 >= 0) {
        int r1 = mod12(dets[b1].root - kr), r2 = mod12(dets[b2].root - kr);
        if (r1 == 7 && r2 == 0) out += "\nCadence: authentic (V -> I)";
        else if (r1 == 5 && r2 == 0) out += "\nCadence: plagal (IV -> I)";
        else if (r1 == 7 && (r2 == 8 || r2 == 9)) out += "\nCadence: deceptive (V -> vi)";
        else if (r2 == 7) out += "\nEnds on the dominant: half cadence";
    }
    // голосоведение между окнами (по нотам, начавшимся в окне)
    for (int w = 1; w < n; w++) {
        if (starts[w].size() == starts[w - 1].size() && starts[w].size() >= 2) {
            int p = countParallels(starts[w - 1], starts[w]);
            if (p > 0) { std::snprintf(buf, sizeof buf, "\nWarning: parallel fifths/octaves between windows %d and %d (x%d)", w, w + 1, p); out += buf; }
        }
    }
    return out;
}

}}  // namespace mdaw::theory
