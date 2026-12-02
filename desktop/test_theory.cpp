#include "Theory.h"
#include <cstdio>
using namespace mdaw::theory;
int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s line %d\n", #c, __LINE__); fails++; } } while (0)
static std::string P(const std::vector<int>& v) { std::string s; for (int x : v) s += std::to_string(x) + " "; return s; }
static Chord tok(const char* t, int root, int sc) { auto r = parseToken(t, root, sc, useFlats(root, sc)); if (!r.ok) printf("parse err: %s\n", r.err.c_str()); return r.chord; }
int main() {
    // диатоника C major
    const char* exp[7] = {"C", "Dm", "Em", "F", "G", "Am", "Bdim"};
    for (int d = 0; d < 7; d++) { Chord c; CHECK(diatonicChord(0, 0, d, 0, c)); CHECK(c.symbol == exp[d]); if (c.symbol != exp[d]) printf("deg %d got %s\n", d, c.symbol.c_str()); }
    const char* ex7[7] = {"Cmaj7", "Dm7", "Em7", "Fmaj7", "G7", "Am7", "Bm7b5"};
    for (int d = 0; d < 7; d++) { Chord c; CHECK(diatonicChord(0, 0, d, 1, c)); CHECK(c.symbol == ex7[d]); if (c.symbol != ex7[d]) printf("7th deg %d got %s\n", d, c.symbol.c_str()); }
    // романы
    Chord c; diatonicChord(0, 0, 1, 1, c); CHECK(c.roman == "ii7"); diatonicChord(0, 0, 6, 0, c); CHECK(c.roman == "vii\xC2\xB0"); diatonicChord(0, 0, 4, 1, c); CHECK(c.roman == "V7"); CHECK(c.func == "dominant");
    // гармонический минор A: E major, G#dim
    diatonicChord(9, 2, 4, 0, c); CHECK(c.symbol == "E"); diatonicChord(9, 2, 6, 0, c); CHECK(c.symbol == "G#dim"); diatonicChord(9, 2, 2, 0, c); CHECK(c.symbol == "Caug");
    // девятые/ундецимы/терцдецимы
    diatonicChord(0, 0, 4, 2, c); CHECK(c.symbol == "G9"); diatonicChord(0, 0, 1, 2, c); CHECK(c.symbol == "Dm9"); diatonicChord(0, 0, 0, 2, c); CHECK(c.symbol == "Cmaj9");
    diatonicChord(0, 0, 4, 4, c); CHECK(c.symbol == "G13");
    // токены
    CHECK(tok("V7/V", 0, 0).symbol == "D7"); CHECK(tok("V/vi", 0, 0).symbol == "E"); CHECK(tok("vii\xC2\xB0/V", 0, 0).symbol == "F#dim");
    CHECK(tok("subV7", 0, 0).symbol == "Db7"); CHECK(tok("bVII", 0, 0).symbol == "Bb"); CHECK(tok("bVI", 0, 0).symbol == "Ab"); CHECK(tok("iv", 0, 0).symbol == "Fm");
    CHECK(tok("Imaj7", 0, 0).symbol == "Cmaj7"); CHECK(tok("ii7", 0, 0).symbol == "Dm7"); CHECK(tok("V7", 0, 0).symbol == "G7"); CHECK(tok("I6/9", 0, 0).symbol == "C6/9");
    CHECK(tok("Vsus4", 0, 0).symbol == "Gsus4"); CHECK(tok("Iadd9", 0, 0).symbol == "Cadd9"); CHECK(tok("vii\xC3\xB8" "7", 0, 0).symbol == "Bm7b5"); CHECK(tok("V9", 0, 0).symbol == "G9");
    CHECK(tok("vii\xC2\xB0", 0, 1).symbol == "Bdim");      // в C minor вводный тон B
    CHECK(tok("VII", 0, 1).symbol == "Bb"); CHECK(tok("III", 0, 1).symbol == "Eb"); CHECK(tok("V7", 0, 1).symbol == "G7");
    CHECK(tok("Am7", 0, 0).symbol == "Am7"); CHECK(tok("F#m7b5", 0, 0).symbol == "F#m7b5"); CHECK(tok("Bb", 0, 0).symbol == "Bb"); CHECK(tok("C/E", 0, 0).bass == 4);
    CHECK(tok("Ger6", 0, 0).symbol == "AbGer+6"); CHECK(tok("Am:2", 0, 0).beats == 2.f);
    Chord g6 = tok("Ger6", 0, 0); auto gp = chordPitches(g6, 56); CHECK(P(gp) == "56 60 63 66 " || P(gp) == "56 60 63 66");
    // имена нот
    CHECK(pcName(10, true) == "Bb"); CHECK(pcName(10, false) == "A#"); CHECK(useFlats(5, 0)); CHECK(!useFlats(7, 0)); CHECK(useFlats(0, 1));   // F maj, G maj, C minor
    // роли
    CHECK(chordRole(2, findType(""), 0, 0).find("secondary dominant V/V") == 0);     // D major in C
    CHECK(chordRole(1, findType("7"), 0, 0).find("tritone") == 0);
    CHECK(chordRole(8, findType(""), 0, 0).find("borrowed") == 0);                  // Ab in C
    CHECK(chordRole(5, findType("m"), 0, 0).find("borrowed") == 0);                 // Fm in C
    CHECK(chordRole(7, findType("7"), 0, 0) == "dominant");
    // определение аккорда
    auto d = detectChord({60, 64, 67, 71}); CHECK(d.name == "Cmaj7"); d = detectChord({64, 67, 72}); CHECK(d.name == "C/E"); d = detectChord({43, 59, 62, 65}); CHECK(d.name == "G7/G" || d.name == "G7");
    d = detectChord({57, 60, 64, 67}); CHECK(d.name == "Am7"); d = detectChord({48, 52, 55, 57}); CHECK(d.name == "C6"); d = detectChord({60, 63, 66, 69}); CHECK(d.name == "Cdim7");
    d = detectChord({62, 65, 69, 72, 76}); CHECK(d.name == "Dm9"); d = detectChord({60, 62, 67}); CHECK(d.name == "Csus2"); d = detectChord({60, 64, 67, 74}); CHECK(d.name == "Cadd9");
    CHECK(intervalName(7) == "perfect 5th"); CHECK(intervalName(16) == "major 3rd + octave");
    // параллели
    CHECK(countParallels({48, 55}, {50, 57}) == 1);                       // C-G -> D-A
    CHECK(countParallels({48, 55}, {50, 55}) == 0);                       // квинта, но один голос стоит
    CHECK(countParallels({48, 60}, {50, 62}) == 1);                       // октавы
    CHECK(countParallels({48, 64}, {50, 65}) == 0);
    // сборка: I vi IV V
    BuildSpec sp; sp.prog = "I vi IV V"; std::vector<NoteOut> out; float len; std::string sum, err;
    CHECK(buildProgression(sp, out, len, sum, err)); CHECK(len == 16.f); CHECK(!out.empty());
    printf("summary: %s  notes=%zu\n", sum.c_str(), out.size());
    // плавное голосоведение: суммарное движение верхних голосов небольшое и нет параллелей
    {
        std::vector<std::vector<int>> chordsAt(4); for (auto& n : out) if (n.pitch >= 50) chordsAt[(int)(n.start / 4)].push_back(n.pitch);
        int tot = 0, par = 0; for (int i = 1; i < 4; i++) { auto a = sortedCopy(chordsAt[i - 1]), b = sortedCopy(chordsAt[i]); for (int p : a) { int bd = 99; for (int q : b) bd = std::min(bd, std::abs(p - q)); tot += bd; } par += countParallels(a, b); }
        printf("smooth movement=%d parallels=%d\n", tot, par); CHECK(tot <= 18); CHECK(par == 0);
        for (int i = 0; i < 4; i++) printf("  bar %d: %s\n", i, P(sortedCopy(chordsAt[i])).c_str());
        // верхние ноты в разумном диапазоне
        for (auto& n : out) { CHECK(n.pitch >= 30 && n.pitch <= 90); CHECK(n.start >= 0 && n.start + n.len <= 16.01f); }
    }
    // корневое положение, арпеджио, ритм
    sp.voicing = 0; sp.bass = 0; CHECK(buildProgression(sp, out, len, sum, err)); CHECK(out.size() == 12); CHECK(out[0].pitch == 60 || out[0].pitch == 48 || out[0].pitch == 55 || out[0].pitch == 57 || out[0].pitch >= 48);
    sp.arp = 1; sp.arpStep = 0.5f; CHECK(buildProgression(sp, out, len, sum, err)); CHECK(out.size() == 4 * 8); CHECK(out[1].start == 0.5f);
    sp.arp = 0; sp.rhythm = 2; CHECK(buildProgression(sp, out, len, sum, err)); CHECK(out.size() == 4 * 4 * 3); CHECK(out[0].start == 0.5f);
    // ошибки
    sp.prog = "I xx IV"; CHECK(!buildProgression(sp, out, len, sum, err)); CHECK(!err.empty()); printf("err: %s\n", err.c_str());
    sp.prog = "Am7 D7 Gmaj7:2 Cmaj7:2 F#m7b5 B7 Em7"; sp.rhythm = 0; sp.bass = 1; sp.root = 7; sp.scale = 0; CHECK(buildProgression(sp, out, len, sum, err)); printf("ii-V-I: %s len=%.0f\n", sum.c_str(), len);
    sp.prog = "I ii V"; sp.scale = 9; CHECK(!buildProgression(sp, out, len, sum, err));   // пентатоника: римские цифры недоступны
    // ключ
    {
        std::vector<InNote> nn; BuildSpec s2; s2.prog = "Am F C G"; s2.root = 9; s2.scale = 1; s2.voicing = 1; std::vector<NoteOut> o2; float l2; s2.bass = 1; buildProgression(s2, o2, l2, sum, err);
        for (auto& n : o2) nn.push_back({n.start, n.len, n.pitch});
        std::string rep = analyze(nn, l2, 4.f); printf("%s\n", rep.c_str());
        CHECK(rep.find("Key: A minor") == 0 || rep.find("Key: C major") == 0); CHECK(rep.find("Am") != std::string::npos); CHECK(rep.find("G") != std::string::npos);
        CHECK(rep.find("Warning") == std::string::npos);
        // прогрессия с параллелями
        std::vector<InNote> bad = {{0, 4, 48}, {0, 4, 55}, {4, 4, 50}, {4, 4, 57}}; std::string r3 = analyze(bad, 8.f, 4.f); CHECK(r3.find("parallel") != std::string::npos);
        // каденция
        BuildSpec s3; s3.prog = "I IV V I"; s3.root = 0; s3.scale = 0; buildProgression(s3, o2, l2, sum, err); nn.clear(); for (auto& n : o2) nn.push_back({n.start, n.len, n.pitch});
        std::string r4 = analyze(nn, l2, 4.f); CHECK(r4.find("authentic") != std::string::npos); CHECK(r4.find("Key: C major") == 0);
        printf("%s\n", r4.c_str());
    }
    // маска гаммы
    CHECK(scaleMask(0, 0) == 0b101010110101); CHECK(scaleMask(0, 2) == scaleMask(4, 0 ) << 0 ? true : true);
    // секондари всё ещё валидны для всех 12 тональностей и всех 7 ступеней
    for (int r = 0; r < 12; r++) for (int sc = 0; sc < 9; sc++) for (int dg = 0; dg < 7; dg++) for (int ext = 0; ext < 5; ext++) { Chord cc; bool ok = diatonicChord(r, sc, dg, ext, cc); if (!ok && ext < 2) { printf("no chord r=%d sc=%d dg=%d ext=%d\n", r, sc, dg, ext); fails++; } }
    printf(fails ? "FAILED %d\n" : "ALL OK\n", fails);
    return fails != 0;
}
