package com.minidaw.app

import androidx.compose.foundation.*
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectVerticalDragGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

const val WAVE_BINS = 40
val COL_W = 82.dp
val ROW_H = 27.dp

// ------------------------------------------------------------------ Control bar (компактная, как в Live)
@Composable
fun TopBar(ui: UiState) {
    Row(
        Modifier.fillMaxWidth().height(34.dp).background(Pal.frame).horizontalScroll(rememberScrollState()).padding(horizontal = 4.dp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        var menu by remember { mutableStateOf(false) }
        Box {
            Btn("\u2630", menu, Modifier.width(28.dp).height(26.dp)) { menu = true }
            DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                val item: @Composable (String, () -> Unit) -> Unit = { label, f -> DropdownMenuItem(text = { Text(label, fontSize = 12.sp) }, onClick = { menu = false; f() }) }
                item("Open session…") { ui.dialog = "sessionOpen" }
                item("Save session…") { ui.dialog = "sessionSave" }
                item("Export audio…") { ui.dialog = "export" }
                item("Harmony…") { ui.dialog = "harmony" }
                item("Choose browser folder…") { ui.dialog = "tree" }
                ui.historyList().take(5).forEach { (label, f) -> item("Restore $label") { ui.restoreVersion(f) } }
                item(if (Pal.live) "Theme: Sci-Fi HUD" else "Theme: Live (grey)") { Pal.live = !Pal.live }
            }
        }
        Btn("?", Help.on, Modifier.width(26.dp).height(26.dp), Pal.green) { Help.on = !Help.on; Help.card = if (Help.on) "Режим подсказок: нажмите на любую кнопку или ручку - покажу, что она делает. Повторное нажатие на ? выключает режим." else null }
        Btn("Tap", false, Modifier.width(38.dp).height(26.dp)) { ui.tap() }
        Box(
            Modifier.width(66.dp).height(26.dp).background(Pal.field, RoundedCornerShape(2.dp))
                .pointerInput(Unit) { detectVerticalDragGestures { _, dy -> ui.setBpm(ui.bpm - dy * 0.05f) } }
                .pointerInput(Unit) { detectTapGestures(onTap = { ui.dialog = "bpm" }) },
            contentAlignment = Alignment.Center
        ) { Text(String.format("%.2f", ui.bpm), color = Pal.text, fontSize = 14.sp) }
        Box(Modifier.width(34.dp).height(26.dp).background(Pal.field, RoundedCornerShape(2.dp)), contentAlignment = Alignment.Center) { Text("4 / 4", color = Pal.text, fontSize = 10.sp) }
        Btn("\u2669", ui.metro, Modifier.width(26.dp).height(26.dp), Pal.orange) { ui.toggleMetro() }
        Chooser(Names.quant, ui.project[1].toInt(), { ui.setQuant(it) }, Modifier.width(64.dp))
        Spacer(Modifier.width(6.dp))
        Btn(if (ui.playing) "\u275A\u275A" else "\u25B6", ui.playing, Modifier.width(34.dp).height(26.dp), Pal.green) { ui.togglePlay() }
        Btn("\u25A0", false, Modifier.width(30.dp).height(26.dp)) { ui.stop() }
        Btn("\u25CF", ui.arr.recording, Modifier.width(30.dp).height(26.dp), Pal.red) { ui.arrSetRecord(!ui.arr.recording) }
        Box(Modifier.width(64.dp).height(26.dp).background(Pal.field, RoundedCornerShape(2.dp)), contentAlignment = Alignment.Center) { Text(ui.posText, color = Pal.text, fontSize = 13.sp) }
        Btn("ALT", ui.altMode, Modifier.width(32.dp).height(26.dp), Pal.yellow) { ui.altMode = !ui.altMode }
        Btn("Capture", false, Modifier.width(52.dp).height(26.dp)) { ui.captureScene() }
        Spacer(Modifier.width(12.dp))
        Text("CPU ${(ui.cpu * 100).toInt()}%", color = if (ui.cpu > 0.7f) Pal.red else Color.White.copy(alpha = 0.85f), fontSize = 10.sp)
        if (ui.xruns > 0) Text("xrun ${ui.xruns}", color = Pal.red, fontSize = 10.sp)
        if (!ui.audioOk) Text("audio engine not started", color = Pal.red, fontSize = 10.sp)
    }
}

// ------------------------------------------------------------------ Session
@Composable
fun SessionView(ui: UiState, modifier: Modifier = Modifier) {
    val vs = rememberScrollState(); val hs = rememberScrollState()
    Row(modifier.background(Pal.bg)) {
        Row(Modifier.weight(1f).fillMaxHeight().horizontalScroll(hs)) {
            val vis = ui.visible()
            vis.forEachIndexed { i, t -> key(t.id) { TrackColumn(ui, t, i + 1, vs) } }
            AddTrackColumn(ui)
            ReturnColumn(ui, 0, vs); ReturnColumn(ui, 1, vs)
        }
        MasterColumn(ui, vs)
    }
}

@Composable
fun AddTrackColumn(ui: UiState) {
    Column(Modifier.width(46.dp).fillMaxHeight().padding(2.dp), verticalArrangement = Arrangement.spacedBy(3.dp)) {
        Btn("+Audio", false, Modifier.fillMaxWidth().height(24.dp)) { ui.addTrack(0) }
        Btn("+MIDI", false, Modifier.fillMaxWidth().height(24.dp)) { ui.addTrack(1) }
        Btn("+Group", false, Modifier.fillMaxWidth().height(24.dp)) { ui.addTrack(2) }
        Text("${ui.tracks.size}/128", fontSize = 9.sp, color = Pal.dim)
    }
}

@Composable
fun TrackHeader(ui: UiState, t: TrackUi) {
    var menu by remember { mutableStateOf(false) }
    val sel = ui.selTrack == t.id
    val depth = if (t.parent >= 0) 1 else 0
    Box(
        Modifier.fillMaxWidth().height(28.dp).padding(bottom = 1.dp).background(t.colorC)
            .then(if (sel) Modifier.border(1.dp, Color.White) else Modifier)
            .pointerInput(t.id) { detectTapGestures(onTap = { ui.selTrack = t.id }, onLongPress = { ui.selTrack = t.id; menu = true }) }
            .padding(horizontal = 3.dp), contentAlignment = Alignment.CenterStart
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            if (t.isGroup) Text(if (t.folded) "▸" else "▾", color = Color.Black, fontSize = 13.sp, modifier = Modifier.clickable { t.folded = !t.folded }.padding(end = 3.dp))
            Text((if (depth > 0) "↳" else "") + t.name, color = Color.Black, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
            val item: @Composable (String, () -> Unit) -> Unit = { label, f -> DropdownMenuItem(text = { Text(label, fontSize = 12.sp) }, onClick = { menu = false; f() }) }
            item("Rename") { ui.dialog = "rename" }
            item("Next colour") { t.color = t.color + 1 }
            item("Show details") { ui.showDetail = true; ui.detailTab = 1 }
            if (!t.isGroup) item("Group into new group") { ui.groupNew(t) }
            ui.tracks.filter { it.isGroup && it.id != t.id && it.id != t.parent }.forEach { g -> item("Move to ${g.name}") { ui.groupInto(t, g) } }
            if (t.parent >= 0) item("Ungroup") { ui.groupInto(t, null) }
            if (ui.selScene >= 0) item("Bounce scene ${ui.selScene + 1} → new track") { ui.bounceToNewTrack(t, ui.selScene) }
            item("Delete track") { ui.deleteTrack(t) }
        }
    }
}

@Composable
fun TrackColumn(ui: UiState, t: TrackUi, number: Int, vs: ScrollState) {
    Column(Modifier.width(COL_W).fillMaxHeight().padding(end = 1.dp)) {
        TrackHeader(ui, t)
        Box(Modifier.weight(1f).fillMaxWidth().verticalScroll(vs)) {
            Column { for (s in 0 until ui.sceneCount) ClipSlot(ui, t, s); Spacer(Modifier.height(ROW_H)) }
        }
        Btn("■", false, Modifier.fillMaxWidth().height(22.dp).padding(top = 1.dp), offColor = Pal.panel2) { ui.stopTrack(t) }
        if (LiveUi.ioOpen) IoRow(ui, t)
        if (ui.showMixer) Mixer(ui, t, number)
    }
}

@Composable
fun ClipSlot(ui: UiState, t: TrackUi, s: Int) {
    val clip = t.clips[s]; val col = t.colorC
    val playing = t.playing == s; val queued = t.queued == s; val stopQ = t.queued == -2 && t.playing == s
    val rec = t.recSlot == s && t.recFlags % 10 >= 1
    val selected = ui.selTrack == t.id && ui.selScene == s
    val hasChild = t.isGroup && ui.children(t.id).any { !it.clips[s].empty }
    var menu by remember { mutableStateOf(false) }
    Row(Modifier.fillMaxWidth().height(ROW_H).padding(bottom = 1.dp)) {
        Canvas(
            Modifier.width(22.dp).fillMaxHeight().background(if (clip.empty && !hasChild) Pal.panel2 else col.copy(alpha = 0.5f))
                .pointerInput(t.id, s) { detectTapGestures(onPress = { ui.press(t, s); tryAwaitRelease(); ui.release(t, s) }) }
        ) {
            ui.tick
            val blink = (ui.tick / 6) % 2 == 0
            val cx = size.width / 2; val cy = size.height / 2; val r = size.height * 0.28f
            if (rec) drawCircle(if (blink || t.recFlags % 10 == 2) Pal.red else Pal.red.copy(alpha = 0.3f), r, Offset(cx, cy))
            else if (clip.empty && !hasChild) {
                if (t.armed && !t.isGroup) drawCircle(Pal.red.copy(alpha = 0.55f), r, Offset(cx, cy), style = Stroke(2f))
                else if (!t.isGroup) drawRect(Pal.dim, Offset(cx - r * 0.7f, cy - r * 0.7f), Size(r * 1.4f, r * 1.4f))
            } else {
                val p = Path().apply { moveTo(cx - r * 0.7f, cy - r); lineTo(cx + r, cy); lineTo(cx - r * 0.7f, cy + r); close() }
                if (stopQ) drawRect(Pal.green, Offset(cx - r * 0.7f, cy - r * 0.7f), Size(r * 1.4f, r * 1.4f))
                else if (playing) drawPath(p, Pal.green)
                else if (queued) { if (blink) drawPath(p, Pal.green) else drawPath(p, Pal.green, style = Stroke(2f)) }
                else drawPath(p, Color.Black.copy(alpha = 0.75f))
            }
        }
        Box(
            Modifier.weight(1f).fillMaxHeight().padding(start = 1.dp)
                .background(if (clip.empty) Pal.panel else col.copy(alpha = if (playing) 1f else 0.72f))
                .then(if (selected) Modifier.border(1.dp, Color.White) else Modifier)
                .pointerInput(t.id, s) {
                    detectTapGestures(onTap = { ui.selTrack = t.id; ui.selScene = s; if (!clip.empty) ui.showDetail = true },
                        onLongPress = { ui.selTrack = t.id; ui.selScene = s; if (!t.isGroup) menu = true })
                }.padding(horizontal = 3.dp),
            contentAlignment = Alignment.CenterStart
        ) {
            if (!clip.empty) {
                Column {
                    Text(clip.name, color = Color.Black, fontSize = 10.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    Text(if (clip.type == 2) "${(clip.lenBeats / 4f).toInt()} bars  ♪${clip.notes}" else String.format("%.0f bpm  %.1f bars", clip.srcBpm, clip.lenBeats / 4f), color = Color.Black.copy(alpha = 0.7f), fontSize = 8.sp, maxLines = 1)
                }
                // мини-волна внутри клипа (идея из присланных проектов): пройденная часть темнее
                val peaks = if (clip.type == 1) remember(clip.info[3], clip.name) { FloatArray(WAVE_BINS * 2).also { Native.waveform(t.id, s, WAVE_BINS, it) } } else null
                Canvas(Modifier.fillMaxSize()) {
                    ui.tick
                    val pr = if (t.playing == s) ui.snap[Native.SNAP_HDR + t.id * Native.SNAP_TRK + 4] else -1f
                    if (peaks != null) {
                        val bw = size.width / WAVE_BINS
                        for (i in 0 until WAVE_BINS) {
                            val a = maxOf(-peaks[i * 2], peaks[i * 2 + 1]).coerceIn(0.04f, 1f) * size.height * 0.45f
                            val played = pr >= 0f && i.toFloat() / WAVE_BINS <= pr
                            drawRect(Color.Black.copy(alpha = if (played) 0.5f else 0.2f), Offset(i * bw, size.height / 2 - a), Size(bw * 0.7f, a * 2f))
                        }
                    }
                    if (pr >= 0f) drawRect(Color.Black.copy(alpha = 0.55f), Offset(0f, size.height - 3f), Size(size.width * pr, 3f))
                }
            }
            DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                val item: @Composable (String, () -> Unit) -> Unit = { label, f -> DropdownMenuItem(text = { Text(label, fontSize = 12.sp) }, onClick = { menu = false; f() }) }
                if (t.type == 0) item("Load audio…") { ui.requestLoad(t, s) }
                if (t.isInst) { item(if (clip.empty) "New MIDI clip" else "Edit notes") { if (clip.empty) ui.newMidiClip(t, s); ui.editor = t.id to s } }
                if (!clip.empty) {
                    item("Details") { ui.showDetail = true; ui.detailTab = 0 }
                    item("Duplicate") { ui.duplicateClip(t, s) }
                    item("Bounce → new audio track") { ui.bounceToNewTrack(t, s) }
                    if (t.type == 0) item("Bounce in place (FX bypassed after)") { ui.bounceInPlace(t, s) }
                    item("Delete clip") { ui.deleteClip(t, s) }
                }
            }
        }
    }
}

// ------------------------------------------------------------------ Mixer
fun mixerHeight(ui: UiState) = 110.dp + (if (ui.showSends) 34.dp else 0.dp) + (if (ui.showXf) 18.dp else 0.dp)

@Composable
private fun SendKnob(label: String, v: Float, onChange: (Float) -> Unit) {
    val full = if (label == "A") "Send A (Reverb)" else "Send B (Delay)"
    val what = if (label == "A") "уровень посыла дорожки на Return A - стерео-реверб. 0% - сухо, 100% - максимум." else "уровень посыла дорожки на Return B - пинг-понг дилей. 0% - нет, 100% - максимум."
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        Knob(v, onChange, Modifier.size(24.dp), Pal.blue, false, 0f, full, what)
        Text(label, fontSize = 8.sp, color = Pal.dim)
    }
}

@Composable
fun Mixer(ui: UiState, t: TrackUi, number: Int) {
    Column(Modifier.fillMaxWidth().height(mixerHeight(ui)).background(Pal.panel).padding(2.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
        if (ui.showSends) Row(Modifier.fillMaxWidth().height(34.dp), horizontalArrangement = Arrangement.SpaceEvenly) {
            SendKnob("A", t.cfg[5]) { ui.setTrack(t, Native.T_SENDA, it) }
            SendKnob("B", t.cfg[6]) { ui.setTrack(t, Native.T_SENDB, it) }
        }
        Row(Modifier.fillMaxWidth().height(24.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(3.dp)) {
            Knob((t.cfg[4] + 1f) / 2f, { ui.setTrack(t, Native.T_PAN, it * 2f - 1f) }, Modifier.size(24.dp), Pal.orange, true, 0.5f, "Pan", "положение в панораме. Диапазон L100% - R100%, двойной тап - центр.") { "%s%.0f%%".format(if (it < 0.5f) "L" else "R", kotlin.math.abs(it * 2f - 1f) * 100f) }
            Box(Modifier.weight(1f).height(20.dp).background(Pal.bg, RoundedCornerShape(2.dp)), contentAlignment = Alignment.Center) {
                Text(faderDb(t.cfg[3]).let { if (it == "-inf") "-Inf" else it }, fontSize = 10.sp, color = Pal.text, maxLines = 1)
            }
        }
        if (ui.showXf) Row(Modifier.fillMaxWidth().height(16.dp), horizontalArrangement = Arrangement.spacedBy(1.dp)) {
            val x = t.cfg[9].toInt()
            Btn("A", x == 0, Modifier.weight(1f).fillMaxHeight(), Pal.orange) { ui.setTrack(t, Native.T_XF, 0f) }
            Btn("\u2013", x == 1, Modifier.weight(1f).fillMaxHeight(), Pal.dim) { ui.setTrack(t, Native.T_XF, 1f) }
            Btn("B", x == 2, Modifier.weight(1f).fillMaxHeight(), Pal.orange) { ui.setTrack(t, Native.T_XF, 2f) }
        }
        Row(Modifier.weight(1f).fillMaxWidth()) {
            VFader(t.cfg[3], { ui.setTrack(t, Native.T_VOL, it) }, ui, t.id * 2, Modifier.weight(1f).fillMaxHeight())
            DbScale(Modifier.width(20.dp).fillMaxHeight())
        }
        Row(Modifier.fillMaxWidth().height(20.dp), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
            Btn("$number", t.cfg[7] > 0.5f, Modifier.weight(1f).fillMaxHeight(), Pal.yellow) { ui.setTrack(t, Native.T_ACTIVE, if (t.cfg[7] > 0.5f) 0f else 1f) }
            Btn("S", t.cfg[8] > 0.5f, Modifier.weight(1f).fillMaxHeight(), Pal.blue) { ui.setTrack(t, Native.T_SOLO, if (t.cfg[8] > 0.5f) 0f else 1f) }
            if (!t.isGroup) Btn("\u25CF", t.armed, Modifier.weight(1f).fillMaxHeight(), Pal.red) { ui.setTrack(t, Native.T_ARM, if (t.armed) 0f else 1f) }
        }
    }
}

@Composable
fun ReturnColumn(ui: UiState, r: Int, vs: ScrollState) {
    val pc = ui.project
    Column(Modifier.width(COL_W).fillMaxHeight().padding(end = 1.dp)) {
        Box(Modifier.fillMaxWidth().height(28.dp).padding(bottom = 1.dp).background(if (r == 0) Pal.retA else Pal.retB), contentAlignment = Alignment.CenterStart) { Text(if (r == 0) " A Reverb" else " B Delay", fontSize = 11.sp, color = Color.Black) }
        Box(Modifier.weight(1f).fillMaxWidth().verticalScroll(vs).background(Pal.panel)) { Spacer(Modifier.height(ROW_H * (ui.sceneCount + 1))) }
        Spacer(Modifier.height(23.dp))
        if (LiveUi.ioOpen) Box(Modifier.fillMaxWidth().height(IO_H).background(Pal.panel), contentAlignment = Alignment.CenterStart) { Text(" Audio To\n Master", fontSize = 8.sp, color = Pal.dim) }
        if (ui.showMixer) {
            val h = mixerHeight(ui)
            Column(Modifier.fillMaxWidth().height(h).background(Pal.panel).padding(2.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                if (r == 0) {
                    ParamRow("Size", pc[4], "", { ui.setRet(0, 1, it) }, Pal.blue); ParamRow("Damp", pc[5], "", { ui.setRet(0, 2, it) }, Pal.blue)
                } else {
                    Chooser(listOf("1/16", "1/8", "1/8D", "1/4", "1/4D", "1/2", "1 Bar"), (pc[7] * 6.99f).toInt(), { ui.setRet(1, 1, (it + 0.5f) / 7f) }, Modifier.fillMaxWidth())
                    ParamRow("Fdbk", pc[8], "", { ui.setRet(1, 2, it) }, Pal.blue); ParamRow("Tone", pc[9], "", { ui.setRet(1, 3, it) }, Pal.blue)
                }
                VFader(pc[2 + r], { ui.setRet(r, 0, it) }, ui, Native.MAX_TRACKS * 2 + 2 + r * 2, Modifier.weight(1f).fillMaxWidth())
                Text(faderDb(pc[2 + r]), fontSize = 9.sp, color = Pal.text, modifier = Modifier.align(Alignment.CenterHorizontally))
            }
        }
    }
}

@Composable
fun MasterColumn(ui: UiState, vs: ScrollState) {
    val pc = ui.project
    Column(Modifier.width(COL_W).fillMaxHeight().padding(start = 1.dp).background(Pal.bg)) {
        Box(Modifier.fillMaxWidth().height(28.dp).padding(bottom = 1.dp).background(Pal.master), contentAlignment = Alignment.CenterStart) { Text(" Master", fontSize = 11.sp, color = Color.Black) }
        Box(Modifier.weight(1f).fillMaxWidth().verticalScroll(vs)) {
            Column {
                for (s in 0 until ui.sceneCount) {
                    Row(Modifier.fillMaxWidth().height(ROW_H).padding(bottom = 1.dp)) {
                        Box(Modifier.width(26.dp).fillMaxHeight().background(Pal.panel2).pointerInput(s) { detectTapGestures(onTap = { ui.launchScene(s) }) }, contentAlignment = Alignment.Center) {
                            Canvas(Modifier.size(12.dp)) { drawPath(Path().apply { moveTo(0f, 0f); lineTo(size.width, size.height / 2); lineTo(0f, size.height); close() }, Pal.text) }
                        }
                        Box(Modifier.weight(1f).fillMaxHeight().padding(start = 1.dp).background(if (ui.selScene == s) Pal.panel2 else Pal.panel).clickable { ui.selScene = s; ui.showDetail = true; ui.detailTab = 3 }, contentAlignment = Alignment.CenterStart) {
                            Text("${s + 1}" + (if (pc[20 + s] > 20f) "  ♩${pc[20 + s].toInt()}" else ""), fontSize = 10.sp, color = Pal.text, modifier = Modifier.padding(start = 4.dp), maxLines = 1)
                        }
                    }
                }
                Btn("+ scene", false, Modifier.fillMaxWidth().height(ROW_H)) { ui.addScene() }
            }
        }
        Btn("Stop All", false, Modifier.fillMaxWidth().height(22.dp).padding(top = 1.dp)) { ui.stopAll() }
        if (LiveUi.ioOpen) Box(Modifier.fillMaxWidth().height(IO_H).background(Pal.panel), contentAlignment = Alignment.CenterStart) { Text(" Cue Out 1/2\n Master Out 1/2", fontSize = 8.sp, color = Pal.dim) }
        if (ui.showMixer) {
            val h = mixerHeight(ui)
            Column(Modifier.fillMaxWidth().height(h).background(Pal.panel).padding(2.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Row(Modifier.fillMaxWidth().height(13.dp), verticalAlignment = Alignment.CenterVertically) { Text("Cue", fontSize = 8.sp, color = Pal.dim, modifier = Modifier.width(16.dp)); HSlider(pc[12], { ui.setMaster(4, it) }, Modifier.weight(1f).height(10.dp), Pal.blue) }
                Row(Modifier.fillMaxWidth().height(13.dp), verticalAlignment = Alignment.CenterVertically) { Text("A·B", fontSize = 8.sp, color = Pal.dim, modifier = Modifier.width(16.dp)); HSlider(pc[11], { ui.setMaster(1, it) }, Modifier.weight(1f).height(10.dp), Pal.orange, true, 0.5f) }
                Btn("Limiter", pc[14] > 0.5f, Modifier.fillMaxWidth().height(18.dp), Pal.green) { ui.setMaster(3, if (pc[14] > 0.5f) 0f else 1f) }
                VFader(pc[10], { ui.setMaster(0, it) }, ui, Native.MAX_TRACKS * 2, Modifier.weight(1f).fillMaxWidth())
                Text(faderDb(pc[10]), fontSize = 9.sp, color = Pal.text, modifier = Modifier.align(Alignment.CenterHorizontally))
            }
        }
    }
}
