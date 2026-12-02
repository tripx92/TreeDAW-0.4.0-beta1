package com.minidaw.app

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

/** Состояние экрана Harmony (живёт, пока открыто приложение). Теория считается в C++ (Theory.h), здесь только интерфейс. */
object Harm {
    var prog by mutableStateOf("i VI III VII")
    var ext by mutableIntStateOf(0)        // 0 трезвучия, 1 септаккорды, 2 ноны, 3 ундецимы, 4 терцдецимы
    var voicing by mutableIntStateOf(1)
    var rhythm by mutableIntStateOf(0)
    var arp by mutableIntStateOf(0)
    var step by mutableIntStateOf(1)
    var bass by mutableIntStateOf(1)
    var beats by mutableIntStateOf(2)
    var summary by mutableStateOf("")
    var report by mutableStateOf("")
    var job: Job? = null
    val extNames = listOf("Triads", "7th chords", "9th chords", "11th chords", "13th chords")
    val voicingNames = listOf("Root position", "Smooth voice leading", "Open (drop 2)", "Wide")
    val rhythmNames = listOf("Hold", "Quarters", "Offbeat stabs", "Charleston", "8ths")
    val arpNames = listOf("Off (chords)", "Up", "Down", "Up-Down", "Alberti", "Random", "Thirds")
    val stepNames = listOf("1/16", "1/8", "1/4"); val stepValues = floatArrayOf(0.25f, 0.5f, 1f)
    val bassNames = listOf("No bass", "Root", "Root + octave")
    val beatNames = listOf("1 beat", "2 beats", "1 bar", "2 bars"); val beatValues = floatArrayOf(1f, 2f, 4f, 8f)
    val presetNames = listOf(
        "Epic minor: i VI III VII", "Dark: i VII VI VII", "Sad: i iv VII III", "Cadence: i iv V i", "Andalusian: i VII VI V",
        "Minor ii-V-i: iiø7 V7 i", "Secondary dominant: i V7/iv iv V7 i", "Tritone sub: iiø7 bII7 i", "Neapolitan: i bII V i",
        "Pop major: I V vi IV", "Classic major: I vi IV V", "Jazz major: ii7 V7 Imaj7", "Borrowed chords: I iv bVII bVI", "Added 9ths: Iadd9 Vsus4 vi7 IVmaj7")
    val presetProgs = listOf("i VI III VII", "i VII VI VII", "i iv VII III", "i iv V i", "i VII VI V", "iiø7 V7 i", "i V7/iv iv V7 i", "iiø7 bII7 i", "i bII V i",
        "I V vi IV", "I vi IV V", "ii7 V7 Imaj7", "I iv bVII bVI", "Iadd9 Vsus4 vi7 IVmaj7")
}

private val NOTES = arrayOf("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")

/** Дорожка для прослушивания: выбранная MIDI-дорожка с синтезатором, иначе первая такая (ударные не подходят для аккордов). */
private fun harmonyTrack(ui: UiState): TrackUi? {
    val sel = ui.selectedTrack
    if (sel != null && sel.isInst && sel.instType != 4) return sel
    return ui.tracks.firstOrNull { it.isInst && !it.isGroup && it.instType != 4 }
}

private fun auditionChord(ui: UiState, pitches: List<Int>) {
    val t = harmonyTrack(ui) ?: run { ui.message = "Add a +MIDI track with a synth to hear chords"; return }
    Harm.job?.cancel()
    Harm.job = ui.scope.launch {
        for (p in pitches) Native.c(Native.OP_NOTE_ON, t.id, p, 100)
        try { delay(750) } finally { for (p in pitches) Native.c(Native.OP_NOTE_OFF, t.id, p, 0) }
    }
}

private fun buildSpec(ui: UiState): String =
    "root=${ui.keyRoot}\nscale=${ui.keyScale}\nprog=${Harm.prog}\nbeats=${Harm.beatValues[Harm.beats]}\nvoicing=${Harm.voicing}\noctave=4\n" +
        "bass=${Harm.bass}\narp=${Harm.arp}\nstep=${Harm.stepValues[Harm.step]}\nrhythm=${Harm.rhythm}\nvel=96\nseed=1"

/** Строит прогрессию; возвращает массив [count, len, ноты...] или null (текст ошибки в Harm.summary). */
private fun buildNotes(ui: UiState): FloatArray? {
    val out = FloatArray(2 + 4 * 480)
    val s = Native.theoryBuild(buildSpec(ui), out)
    Harm.summary = if (s.startsWith("ERR")) s.removePrefix("ERR ").let { "Error: $it" } else s
    return if (s.startsWith("ERR") || out[0] < 1f) null else out
}

private fun playBuilt(ui: UiState, built: FloatArray) {
    val t = harmonyTrack(ui) ?: run { ui.message = "Add a +MIDI track with a synth to hear the progression"; return }
    val count = built[0].toInt(); val msPerBeat = 60000.0 / ui.bpm.coerceAtLeast(20f)
    val ev = ArrayList<FloatArray>()   // время (доли), 1 = нота вкл / 0 = выкл, высота, громкость
    for (i in 0 until count) {
        val st = built[2 + i * 4]; val ln = built[3 + i * 4]; val p = built[4 + i * 4]; val v = built[5 + i * 4]
        ev.add(floatArrayOf(st, 1f, p, v)); ev.add(floatArrayOf(st + ln, 0f, p, 0f))
    }
    ev.sortWith(compareBy<FloatArray>({ it[0] }, { it[1] }))   // при равном времени сначала выключение
    Harm.job?.cancel()
    Harm.job = ui.scope.launch {
        val t0 = System.nanoTime()
        try {
            for (e in ev) {
                val wait = (t0 + (e[0] * msPerBeat * 1e6).toLong() - System.nanoTime()) / 1_000_000
                if (wait > 0) delay(wait)
                if (e[1] > 0.5f) Native.c(Native.OP_NOTE_ON, t.id, e[2].toInt(), e[3].toInt()) else Native.c(Native.OP_NOTE_OFF, t.id, e[2].toInt(), 0)
            }
            delay(300)
        } finally { Native.c(Native.OP_ALL_OFF, t.id, 0, 0) }
    }
}

private fun writeToClip(ui: UiState, built: FloatArray) {
    val t = ui.selectedTrack; val s = ui.selScene
    if (t == null || !t.isInst || s < 0) { ui.message = "Select a MIDI track and a slot (scene) first"; return }
    val count = built[0].toInt(); val data = FloatArray(count * 4)
    for (i in 0 until count * 4) data[i] = built[2 + i]
    Native.setClipNotes(t.id, s, data, count, built[1])
    t.clips[s].name = "Chords ${s + 1}"
    ui.scope.launch { delay(100); ui.refreshClips() }
    ui.message = "Chords written to ${t.name}, scene ${s + 1} (${count} notes, ${(built[1] / 4f).toInt()} bars)"
}

private fun analyzeSelected(ui: UiState) {
    val t = ui.selectedTrack; val s = ui.selScene
    if (t == null || !t.isInst || s < 0 || t.clips[s].type != 2) { Harm.report = "Select a MIDI clip to analyse."; return }
    val buf = FloatArray(512 * 4); val n = Native.getNotes(t.id, s, buf)
    Harm.report = if (n <= 0) "The clip has no notes." else Native.theoryAnalyze(buf, n, t.clips[s].lenBeats, 4f)
}

@Composable
fun HarmonyDialog(ui: UiState) {
    Dialog(onDismissRequest = { Harm.job?.cancel(); ui.dialog = null }, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Column(Modifier.fillMaxWidth(0.96f).fillMaxHeight(0.94f).background(Pal.panel).border(1.dp, Pal.orange).padding(8.dp)) {
            Row(Modifier.fillMaxWidth().height(28.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Text("Harmony", color = Pal.orange, fontSize = 14.sp, modifier = Modifier.weight(1f))
                Text("Key", fontSize = 10.sp, color = Pal.dim)
                Chooser(NOTES.toList(), ui.keyRoot, { ui.keyRoot = it }, Modifier.width(56.dp))
                Chooser(ui.scaleNames, ui.keyScale, { ui.keyScale = it }, Modifier.width(160.dp))
                Btn("Close", false, Modifier.width(54.dp).height(24.dp)) { Harm.job?.cancel(); ui.dialog = null }
            }
            Column(Modifier.weight(1f).verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                // ---- палитра аккордов тональности
                val minorOrMajor = Native.theoryDiatonic(ui.keyRoot, ui.keyScale, Harm.ext)
                val lines = if (minorOrMajor.isEmpty()) emptyList() else minorOrMajor.split("\n")
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text("Chords of the key", fontSize = 11.sp, color = Pal.text)
                    Chooser(Harm.extNames, Harm.ext, { Harm.ext = it }, Modifier.width(110.dp))
                    Text("tap = hear and add to the progression", fontSize = 9.sp, color = Pal.dim)
                }
                if (lines.isEmpty()) Text("This scale has no seven-note chord set. Pick a major/minor scale or a mode.", fontSize = 10.sp, color = Pal.dim)
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                    for (ln in lines) {
                        val p = ln.split("|"); if (p.size < 4) continue
                        val notesList = p[3].split(",").mapNotNull { it.toIntOrNull() }
                        val fn = p[2]
                        val col = if (fn.startsWith("T")) Pal.green else if (fn.startsWith("S")) Pal.blue else Pal.orange
                        Column(Modifier.weight(1f).height(48.dp).background(col).clickable {
                            if (Help.on) Help.show("${p[0]}: ${p[1]} (${fn}). Tonic = home, Subdominant = departure, Dominant = tension that wants to resolve.")
                            else { auditionChord(ui, notesList); Harm.prog = (Harm.prog.trim() + " " + p[1]).trim() }
                        }, horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.Center) {
                            Text(p[0], fontSize = 11.sp, color = androidx.compose.ui.graphics.Color.Black, maxLines = 1)
                            Text(p[1], fontSize = 9.sp, color = androidx.compose.ui.graphics.Color.Black, maxLines = 1)
                            Text(fn, fontSize = 8.sp, color = androidx.compose.ui.graphics.Color.Black, maxLines = 1)
                        }
                    }
                }
                // ---- прогрессия
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text("Preset", fontSize = 10.sp, color = Pal.dim)
                    Chooser(Harm.presetNames, -1, { Harm.prog = Harm.presetProgs[it] }, Modifier.weight(1f))
                    Btn("Clear", false, Modifier.width(48.dp).height(22.dp)) { Harm.prog = "" }
                }
                OutlinedTextField(Harm.prog, { Harm.prog = it }, Modifier.fillMaxWidth(), singleLine = false, maxLines = 3,
                    label = { Text("Progression: Roman numerals (ii7 V7 Imaj7, V7/V, bVII, subV7) or chords (Am7 D7 Gmaj7:2)", fontSize = 10.sp) },
                    textStyle = androidx.compose.ui.text.TextStyle(fontSize = 13.sp, fontFamily = FontFamily.Monospace))
                // ---- параметры сборки
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    Column(Modifier.weight(1f)) { Text("Voicing", fontSize = 9.sp, color = Pal.dim); Chooser(Harm.voicingNames, Harm.voicing, { Harm.voicing = it }) }
                    Column(Modifier.weight(1f)) { Text("Rhythm", fontSize = 9.sp, color = Pal.dim); Chooser(Harm.rhythmNames, Harm.rhythm, { Harm.rhythm = it }) }
                    Column(Modifier.weight(1f)) { Text("Arpeggio", fontSize = 9.sp, color = Pal.dim); Chooser(Harm.arpNames, Harm.arp, { Harm.arp = it }) }
                }
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    Column(Modifier.weight(1f)) { Text("Arp step", fontSize = 9.sp, color = Pal.dim); Chooser(Harm.stepNames, Harm.step, { Harm.step = it }) }
                    Column(Modifier.weight(1f)) { Text("Bass", fontSize = 9.sp, color = Pal.dim); Chooser(Harm.bassNames, Harm.bass, { Harm.bass = it }) }
                    Column(Modifier.weight(1f)) { Text("Chord length", fontSize = 9.sp, color = Pal.dim); Chooser(Harm.beatNames, Harm.beats, { Harm.beats = it }) }
                }
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    Btn("Play", false, Modifier.weight(1f).height(28.dp), Pal.green) { val b = buildNotes(ui); if (b != null) playBuilt(ui, b) }
                    Btn("Stop", false, Modifier.width(56.dp).height(28.dp)) { Harm.job?.cancel(); harmonyTrack(ui)?.let { Native.c(Native.OP_ALL_OFF, it.id, 0, 0) } }
                    Btn("→ Clip", false, Modifier.weight(1f).height(28.dp), Pal.orange) { val b = buildNotes(ui); if (b != null) writeToClip(ui, b) }
                    Btn("Analyse clip", false, Modifier.weight(1f).height(28.dp), Pal.blue) { analyzeSelected(ui) }
                }
                if (Harm.summary.isNotEmpty()) Text(Harm.summary, fontSize = 11.sp, color = if (Harm.summary.startsWith("Error")) Pal.red else Pal.text, fontFamily = FontFamily.Monospace)
                if (Harm.report.isNotEmpty()) Text(Harm.report, fontSize = 11.sp, color = Pal.text, fontFamily = FontFamily.Monospace)
                Text("Chords go to the selected MIDI track and scene (the track needs a synth, not the drum kit). Theory topics follow standard tonal harmony: key functions T/S/D, voice leading, 7th and extended chords, secondary dominants, modal interchange.", fontSize = 9.sp, color = Pal.dim)
            }
        }
    }
}
