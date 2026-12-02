package com.minidaw.app

import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.*
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.OffsetMapping
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.input.TransformedText
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.roundToInt

private val examples = listOf(
    "s(\"bd*2 [~ sn] bd [sn cp]\")",
    "s(\"bd(3,8) hh*8, ~ cp ~ <cp rm>\").fast(1)",
    "note(\"c2 [~ c3] eb2 <g1 f1>\").s(\"sawtooth\").lpf(sine.range(300, 2400))",
    "n(\"0 3 7 10 12 10 7 3\").add(12).s(\"fm\")",
    "note(\"<c3 e3 g3 b3>*4\").s(\"pluck\").rev()",
    "s(\"hh*16?\").gain(0.6)")

/** Подсветка синтаксиса + подсветка шагов, играющих прямо сейчас. */
private class StrudelHighlight(val active: List<IntArray>) : VisualTransformation {
    override fun filter(text: AnnotatedString): TransformedText {
        val s = text.text
        val str = buildAnnotatedString {
            var i = 0
            while (i < s.length) {
                val c = s[i]
                if (c == '"' || c == '\'') {
                    val e = s.indexOf(c, i + 1).let { if (it < 0) s.length - 1 else it }
                    withStyle(SpanStyle(color = Pal.green)) { append(s.substring(i, e + 1)) }; i = e + 1
                } else if (c == '.' && i + 1 < s.length && s[i + 1].isLetter()) {
                    var j = i + 1; while (j < s.length && (s[j].isLetterOrDigit() || s[j] == '_')) j++
                    withStyle(SpanStyle(color = Pal.yellow)) { append(s.substring(i, j)) }; i = j
                } else if (c.isLetter()) {
                    var j = i; while (j < s.length && (s[j].isLetterOrDigit() || s[j] == '_')) j++
                    withStyle(SpanStyle(color = Pal.orange)) { append(s.substring(i, j)) }; i = j
                } else if (c.isDigit()) { withStyle(SpanStyle(color = Color(0xFFB6A7FF))) { append(c) }; i++ }
                else { append(c); i++ }
            }
        }
        val b = AnnotatedString.Builder(str)
        for (a in active) if (a[0] in 0 until s.length && a[1] <= s.length && a[1] > a[0]) b.addStyle(SpanStyle(background = Pal.orange.copy(alpha = 0.55f), color = Color.Black), a[0], a[1])
        return TransformedText(b.toAnnotatedString(), OffsetMapping.Identity)
    }
}

@Composable
fun SynthCodeView(ui: UiState) {
    val t = ui.selectedTrack; val s = ui.selScene
    Column(Modifier.fillMaxSize().background(Pal.bg).verticalScroll(rememberScrollState()).padding(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        if (t == null || s < 0) { Text("Select a track in SESSION", color = Pal.dim, fontSize = 12.sp); return@Column }
        if (!t.isInst) { Text("${t.name} is not a MIDI track. Add one with +MIDI in SESSION.", color = Pal.dim, fontSize = 12.sp); return@Column }
        val clip = t.clips[s]
        var tv by remember(t.id, s) { mutableStateOf(TextFieldValue(clip.code.ifEmpty { examples[0] })) }
        var err by remember(t.id, s) { mutableStateOf("") }
        val compiled = remember(tv.text) { strudelCompile(tv.text) }
        fun eval() { err = ui.runStrudel(t, s, tv.text); if (err.isEmpty()) { if (!ui.playing) Native.c(Native.OP_PLAY); ui.press(t, s) } }
        // ---- терминал
        Text("STRUDEL  ›  ${t.name}  ›  slot ${s + 1}", color = Pal.orange, fontSize = 11.sp)
        val active by remember(t.id, s) { derivedStateOf {
            ui.tick
            if (t.playing != s || compiled.error.isNotEmpty() || clip.code != tv.text) emptyList<IntArray>() else {
                val pos = ui.snap[Native.SNAP_HDR + t.id * Native.SNAP_TRK + 4] * compiled.lenBeats
                val out = ArrayList<IntArray>()
                for (i in 0 until compiled.count) { val st = compiled.notes[i * 4]; val ln = maxOf(compiled.notes[i * 4 + 1], 0.25f); if (pos >= st && pos < st + ln) out.add(intArrayOf(compiled.spans[i * 2], compiled.spans[i * 2 + 1])) }
                out
            } } }
        Box(Modifier.fillMaxWidth().heightIn(min = 90.dp).background(Brush.verticalGradient(listOf(Color(0xFF06131A), Color(0xFF0A0F16)))).border(1.dp, Pal.line).padding(8.dp)) {
            BasicTextField(tv, { tv = it }, Modifier.fillMaxWidth().onPreviewKeyEvent { e ->
                if (e.type == KeyEventType.KeyDown && e.key == Key.Enter && (e.isCtrlPressed || e.isMetaPressed)) { eval(); true } else false },
                textStyle = TextStyle(color = HPal.text, fontFamily = FontFamily.Monospace, fontSize = 14.sp), cursorBrush = Brush.verticalGradient(listOf(HPal.orange, HPal.orange)),
                visualTransformation = StrudelHighlight(active))
        }
        if (err.isNotEmpty()) Text("⚠ $err", color = Pal.red, fontSize = 11.sp)
        else if (compiled.error.isNotEmpty() && tv.text.isNotBlank()) Text("… ${compiled.error}", color = Pal.dim, fontSize = 10.sp)
        else Text("${compiled.count} events • ${compiled.lenBeats / 4} cycle(s) • Ctrl+Enter = Eval", color = Pal.dim, fontSize = 10.sp)
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
            Btn("EVAL ▶", false, Modifier.width(70.dp).height(28.dp), Pal.orange, Pal.orange) { eval() }
            Btn("Stop", false, Modifier.width(48.dp).height(28.dp)) { ui.stopTrack(t) }
            Btn("Freeze → MIDI", clip.code.isNotEmpty(), Modifier.width(96.dp).height(28.dp)) { clip.code = ""; clip.name = "MIDI ${s + 1}" }
            Chooser(examples, 0, { tv = TextFieldValue(examples[it]) }, Modifier.width(150.dp))
        }
        // ---- пиано-ролл
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("PIANO ROLL", color = Pal.dim, fontSize = 10.sp, modifier = Modifier.weight(1f))
            if (clip.empty) Btn("New MIDI clip", false, Modifier.width(90.dp).height(24.dp)) { ui.newMidiClip(t, s) }
            else Text(if (clip.code.isNotEmpty()) "read-only (Strudel)" else "tap = add • drag = move • long-press = delete", color = Pal.dim, fontSize = 9.sp)
        }
        if (!clip.empty && clip.type == 2) PianoRoll(ui, t, s, clip.code.isNotEmpty(), Modifier.fillMaxWidth().height(190.dp))
        InstrumentPanel(ui, t)
        ModPanel(ui, t)
    }
}

@Composable
private fun InstrumentPanel(ui: UiState, t: TrackUi) {
    val c = t.cfg
    Text("INSTRUMENT", color = Pal.orange, fontSize = 10.sp)
    Chooser(Names.inst, t.instType, { ui.setInstType(t, it) }, Modifier.width(180.dp))
    val names = Names.instParams.getOrNull(t.instType) ?: return
    Column(verticalArrangement = Arrangement.spacedBy(1.dp)) {
        for ((i, n) in names.withIndex()) { val v = c[25 + i]; ParamRow(n, v, String.format("%.2f", v), { ui.setInst(t, i, it) }, Pal.orange) }
    }
    Text("EFFECTS", color = Pal.orange, fontSize = 10.sp)
    for (slot in 0 until 4) {
        val type = c[17 + slot].toInt()
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
            Btn("●", c[21 + slot] > 0.5f && type >= 0, Modifier.width(24.dp).height(22.dp), Pal.green) { ui.bypassFx(t, slot, c[21 + slot] < 0.5f) }
            Chooser(listOf("— empty —") + Names.fx, type + 1, { ui.setFxType(t, slot, it - 1) }, Modifier.width(150.dp))
        }
        if (type >= 0) { val pn = Names.fxParams.getOrNull(type) ?: emptyList()
            for ((i, n) in pn.withIndex()) { val v = c[41 + slot * 8 + i]; ParamRow(n, v, String.format("%.2f", v), { ui.setFx(t, slot, i, it) }, Pal.yellow) } }
    }
}

/** Bitwig-подобные модуляторы: слоты «+ Mod» (LFO / Steps / Env / Macro / Velocity / Clip Pos) и маршруты на параметры. */
@Composable
private fun ModPanel(ui: UiState, t: TrackUi) {
    val c = t.cfg
    Text("MODULATORS", color = Pal.green, fontSize = 10.sp)
    for (slot in 0 until 4) {
        val b = 80 + slot * 13; val type = c[b].toInt()
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
            Text("M${slot + 1}", color = Pal.green, fontSize = 10.sp, modifier = Modifier.width(20.dp))
            Chooser(if (type == 0) listOf("+ Mod") + Names.modType.drop(1) else Names.modType, type, { ui.setMod(t, slot, 0, it.toFloat()) }, Modifier.width(110.dp), if (type == 0) Pal.panel else Pal.panel2)
            if (type == 1) {
                Chooser(Names.lfoShape, c[b + 2].toInt(), { ui.setMod(t, slot, 2, it.toFloat()) }, Modifier.width(70.dp))
                Btn("Sync", c[b + 3] > 0.5f, Modifier.width(40.dp).height(22.dp), Pal.green) { ui.setMod(t, slot, 3, if (c[b + 3] > 0.5f) 0f else 1f) }
            }
        }
        if (type == 1 || type == 3) ParamRow("Rate", c[b + 1], String.format("%.2f", c[b + 1]), { ui.setMod(t, slot, 1, it) }, Pal.green)
        if (type == 4) ParamRow("Macro", c[b + 4], String.format("%.2f", c[b + 4]), { ui.setMod(t, slot, 4, it) }, Pal.green)
        if (type == 2) Row(Modifier.fillMaxWidth().height(40.dp)) { for (k in 0 until 8) Box(Modifier.weight(1f).fillMaxHeight().padding(1.dp).background(Pal.panel2)) {
            Box(Modifier.align(Alignment.BottomCenter).fillMaxWidth().fillMaxHeight(c[b + 5 + k].coerceIn(0.03f, 1f)).background(Pal.yellow).clickable { ui.setMod(t, slot, 10 + k, ((c[b + 5 + k] + 0.25f) % 1.25f).coerceAtMost(1f)) }) } }
    }
    Text("ROUTES", color = Pal.green, fontSize = 10.sp)
    for (r in 0 until 8) {
        val q = 132 + r * 5; val tgt = c[q + 1].toInt()
        if (tgt == 0 && r > 0 && c[132 + (r - 1) * 5 + 1].toInt() == 0) continue
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
            Chooser(listOf("M1", "M2", "M3", "M4"), c[q].toInt(), { ui.setRoute(t, r, it, tgt, c[q + 2].toInt(), c[q + 3].toInt(), c[q + 4]) }, Modifier.width(48.dp))
            Chooser(Names.modTarget, tgt, { ui.setRoute(t, r, c[q].toInt(), it, c[q + 2].toInt(), c[q + 3].toInt(), if (c[q + 4] == 0f) 0.3f else c[q + 4]) }, Modifier.width(96.dp))
            if (tgt == 6 || tgt == 7) { val n = if (tgt == 6) 8 else 16; Chooser(List(n) { "p${it + 1}" }, c[q + 3].toInt(), { ui.setRoute(t, r, c[q].toInt(), tgt, if (tgt == 6) 0 else c[q + 2].toInt(), it, c[q + 4]) }, Modifier.width(56.dp)) }
            if (tgt != 0) { HSlider((c[q + 4] + 1f) / 2f, { ui.setRoute(t, r, c[q].toInt(), tgt, c[q + 2].toInt(), c[q + 3].toInt(), it * 2f - 1f) }, Modifier.weight(1f).height(14.dp), Pal.green, true, 0.5f)
                Btn("✕", false, Modifier.width(22.dp).height(22.dp)) { ui.clearRoute(t, r) } }
        }
    }
}
