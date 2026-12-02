package com.minidaw.app

import androidx.compose.foundation.*
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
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
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.max
import kotlin.math.roundToInt

private val ROW = 46.dp
private val LANE_H = 54.dp
private val RULER = 22.dp
private val HEAD_W = 96.dp
private val laneNames = listOf("Volume", "Pan", "Send A", "Send B", "Cutoff")

@Composable
fun ArrangeView(ui: UiState) {
    val a = ui.arr; val hs = rememberScrollState(); val dens = LocalDensity.current
    val vis = ui.visible().filter { !it.isGroup }
    Column(Modifier.fillMaxSize().background(Pal.bg)) {
        // ---- панель инструментов
        Row(Modifier.fillMaxWidth().height(34.dp).background(Pal.panel).horizontalScroll(rememberScrollState()).padding(horizontal = 4.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            Btn("● REC", a.recording, Modifier.width(56.dp).height(26.dp), Pal.red) { ui.arrSetRecord(!a.recording) }
            Btn("ARR ▶", a.on, Modifier.width(54.dp).height(26.dp), Pal.green) { ui.arrSetOn(!a.on) }
            Btn("|◀", false, Modifier.width(30.dp).height(26.dp)) { ui.arrSeek(0f) }
            Btn("−", false, Modifier.width(26.dp).height(26.dp)) { a.zoom = (a.zoom / 1.3f).coerceAtLeast(4f) }
            Btn("+", false, Modifier.width(26.dp).height(26.dp)) { a.zoom = (a.zoom * 1.3f).coerceAtMost(120f) }
            Chooser(listOf("Snap off", "1/4", "1/2", "1 beat", "1 bar"), when (a.snap) { 0f -> 0; 0.25f -> 1; 0.5f -> 2; 1f -> 3; else -> 4 }, { a.snap = floatArrayOf(0f, 0.25f, 0.5f, 1f, 4f)[it] }, Modifier.width(74.dp))
            Chooser(laneNames, a.laneParam, { a.laneParam = it }, Modifier.width(74.dp))
            Btn("Insert clip", false, Modifier.width(66.dp).height(26.dp)) {
                val t = ui.selectedTrack; if (t != null && ui.selScene >= 0 && !t.clips[ui.selScene].empty) ui.arrAddClip(t, ui.selScene, ui.snapBeat()) else ui.message = "Select a clip in SESSION first"
            }
            Btn("Export range", false, Modifier.width(80.dp).height(26.dp), Pal.orange) { ui.dialog = "exportArr" }
            Btn("Stems", false, Modifier.width(48.dp).height(26.dp)) { ui.dialog = "stemsArr" }
            Text("range ${"%.1f".format(a.selStart)}–${"%.1f".format(a.selEnd)}", color = Pal.dim, fontSize = 10.sp)
        }
        Row(Modifier.weight(1f)) {
            // ---- имена дорожек
            Column(Modifier.width(HEAD_W).fillMaxHeight()) {
                Spacer(Modifier.height(RULER))
                Column(Modifier.verticalScroll(ui.arrVs)) {
                    for (t in vis) {
                        Box(Modifier.fillMaxWidth().height(ROW).padding(bottom = 1.dp).background(t.colorC.copy(alpha = 0.85f)).clickable { ui.selTrack = t.id }.padding(3.dp)) {
                            Text(t.name, color = Color.Black, fontSize = 11.sp, maxLines = 2, overflow = TextOverflow.Ellipsis)
                        }
                        if (ui.selTrack == t.id) Box(Modifier.fillMaxWidth().height(LANE_H).background(Pal.panel2).padding(3.dp)) { Text("▸ ${laneNames[a.laneParam]}", color = Pal.green, fontSize = 10.sp) }
                    }
                }
            }
            // ---- таймлайн
            Box(Modifier.weight(1f).fillMaxHeight().horizontalScroll(hs)) {
                val totalW = (a.end() * a.zoom).dp
                Column(Modifier.width(totalW)) {
                    Ruler(ui, totalW)
                    Column(Modifier.verticalScroll(ui.arrVs)) {
                        for (t in vis) {
                            TrackRow(ui, t, dens)
                            if (ui.selTrack == t.id) LaneEditor(ui, t, dens)
                        }
                    }
                }
                // плейхед
                Canvas(Modifier.width(totalW).fillMaxHeight()) {
                    ui.tick; val x = ui.snap[0] * a.zoom * dens.density
                    drawLine(Pal.red, Offset(x, 0f), Offset(x, size.height), 2f)
                }
            }
        }
    }
}

fun UiState.snapBeat(): Float = snap[0].let { b -> if (arr.snap > 0f) (b / arr.snap).roundToInt() * arr.snap else b }

@Composable
private fun Ruler(ui: UiState, totalW: androidx.compose.ui.unit.Dp) {
    val a = ui.arr; val dens = LocalDensity.current
    Canvas(Modifier.width(totalW).height(RULER).background(Pal.panel)
        .pointerInput(a.zoom) { detectTapGestures(onTap = { o -> ui.arrSeek(o.x / dens.density / a.zoom) }) }
        .pointerInput(a.zoom) {
            detectDragGestures(onDragStart = { o -> val b = o.x / dens.density / a.zoom; a.selStart = b; a.selEnd = b }) { ch, _ ->
                ch.consume(); val b = ch.position.x / dens.density / a.zoom
                if (b >= a.selStart) a.selEnd = b else { a.selEnd = a.selStart; a.selStart = b }
            }
        }) {
        val ppb = a.zoom * dens.density; val beats = (size.width / ppb).toInt() + 1
        drawRect(Pal.orange.copy(alpha = 0.18f), Offset(a.selStart * ppb, 0f), Size((a.selEnd - a.selStart) * ppb, size.height))
        for (b in 0..beats) { val x = b * ppb; val bar = b % 4 == 0
            drawLine(if (bar) Pal.orange else Pal.line, Offset(x, if (bar) 4f else size.height * 0.6f), Offset(x, size.height), 1f) }
    }
    // номера тактов поверх линейки
    Box(Modifier.width(totalW).height(0.dp)) {
        val bars = (a.end() / 4).toInt() + 1
        for (i in 0 until bars) Text("${i + 1}", color = Pal.dim, fontSize = 9.sp, modifier = Modifier.offset(x = (i * 4 * a.zoom + 2).dp, y = (-RULER + 1.dp)))
    }
}

@Composable
private fun TrackRow(ui: UiState, t: TrackUi, dens: androidx.compose.ui.unit.Density) {
    val a = ui.arr
    Box(Modifier.fillMaxWidth().height(ROW).padding(bottom = 1.dp).background(Pal.panel)
        .pointerInput(t.id, a.zoom) {   // двойной тап по пустому месту — вставить выбранный клип этой дорожки
            detectTapGestures(onTap = { ui.selTrack = t.id }, onDoubleTap = { o ->
                val sc = if (ui.selTrack == t.id && ui.selScene >= 0 && !t.clips[ui.selScene].empty) ui.selScene else t.clips.indexOfFirst { !it.empty }
                if (sc >= 0) { var b = o.x / dens.density / a.zoom; if (a.snap > 0f) b = (b / a.snap).roundToInt() * a.snap; ui.arrAddClipAt(t, sc, b) }
            })
        }) {
        Canvas(Modifier.fillMaxSize()) {   // сетка
            val ppb = a.zoom * dens.density; val beats = (size.width / ppb).toInt() + 1
            for (b in 0..beats step 4) drawLine(Pal.line.copy(alpha = 0.35f), Offset(b * ppb, 0f), Offset(b * ppb, size.height), 1f)
        }
        for (p in a.places.filter { it.track == t.id }) PlaceBlock(ui, t, p, dens)
    }
}

fun UiState.arrAddClipAt(t: TrackUi, scene: Int, at: Float) {
    val len = t.clips[scene].lenBeats; if (len <= 0f) return
    arr.places.add(Place(t.id, scene, max(0f, at), len)); arrPush()
}

@Composable
private fun PlaceBlock(ui: UiState, t: TrackUi, p: Place, dens: androidx.compose.ui.unit.Density) {
    val a = ui.arr; var menu by remember { mutableStateOf(false) }
    val clip = t.clips.getOrNull(p.scene)
    Box(Modifier.offset { IntOffset((p.start * a.zoom * dens.density).roundToInt(), 2) }.width((p.len * a.zoom).dp).height(ROW - 5.dp)
        .clip(RoundedCornerShape(3.dp)).background(t.colorC.copy(alpha = 0.8f)).border(1.dp, Color.White.copy(alpha = 0.5f), RoundedCornerShape(3.dp))
        .pointerInput(p, a.zoom) {
            detectDragGestures(onDragEnd = { ui.arrPush() }) { ch, d ->
                ch.consume(); var s = p.start + d.x / dens.density / a.zoom; if (a.snap > 0f) s = (s / a.snap).roundToInt() * a.snap; p.start = max(0f, s)
            }
        }
        .pointerInput(p) { detectTapGestures(onLongPress = { menu = true }, onTap = { ui.selTrack = t.id; ui.selScene = p.scene }) }) {
        Text((clip?.name?.ifEmpty { "Clip" } ?: "Clip") + if (clip != null && clip.code.isNotEmpty()) " ⌁" else "", color = Color.Black, fontSize = 10.sp, maxLines = 1, modifier = Modifier.padding(3.dp))
        androidx.compose.material3.DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
            androidx.compose.material3.DropdownMenuItem(text = { Text("Duplicate (after)", fontSize = 12.sp) }, onClick = { menu = false; a.places.add(Place(p.track, p.scene, p.start + p.len, p.len)); ui.arrPush() })
            androidx.compose.material3.DropdownMenuItem(text = { Text("Delete", fontSize = 12.sp) }, onClick = { menu = false; a.places.remove(p); ui.arrPush() })
        }
        // правый край: изменение длины
        Box(Modifier.align(Alignment.CenterEnd).width(10.dp).fillMaxHeight().background(Color.Black.copy(alpha = 0.25f)).pointerInput(p, a.zoom) {
            detectDragGestures(onDragEnd = { ui.arrPush() }) { ch, d -> ch.consume(); var l = p.len + d.x / dens.density / a.zoom; if (a.snap > 0f) l = (l / a.snap).roundToInt() * a.snap; p.len = max(a.snap.coerceAtLeast(0.25f), l) }
        })
    }
}

/** Редактор огибающей: тап — добавить точку, перетаскивание — двигать, долгое нажатие — удалить. */
@Composable
private fun LaneEditor(ui: UiState, t: TrackUi, dens: androidx.compose.ui.unit.Density) {
    val a = ui.arr; val ln = a.lane(t.id, a.laneParam); val param = a.laneParam
    val lo = if (param == 1) -1f else 0f
    fun toY(v: Float, h: Float) = h * (1f - (v - lo) / (1f - lo))
    var drag by remember { mutableIntStateOf(-1) }
    Canvas(Modifier.fillMaxWidth().height(LANE_H).background(Color(0xFF0B2020))
        .pointerInput(t.id, param, a.zoom) {
            detectTapGestures(onTap = { o ->
                if (ln.pts.size >= 64) return@detectTapGestures
                val b = o.x / dens.density / a.zoom; val v = lo + (1f - o.y / size.height) * (1f - lo)
                ln.pts.add(AutoPt(b, v.coerceIn(lo, 1f))); ui.arrPush()
            }, onLongPress = { o ->
                val i = nearest(ln, o.x / dens.density / a.zoom); if (i >= 0) { ln.pts.removeAt(i); ui.arrPush() }
            })
        }
        .pointerInput(t.id, param, a.zoom) {
            detectDragGestures(onDragStart = { o -> drag = nearest(ln, o.x / dens.density / a.zoom) }, onDragEnd = { drag = -1; ui.arrPush() }) { ch, _ ->
                ch.consume(); if (drag in ln.pts.indices) {
                    val b = max(0f, ch.position.x / dens.density / a.zoom); val v = (lo + (1f - ch.position.y / size.height) * (1f - lo)).coerceIn(lo, 1f)
                    ln.pts[drag] = AutoPt(b, v)
                }
            }
        }) {
        val ppb = a.zoom * dens.density
        val pts = ln.pts.sortedBy { it.beat }
        if (pts.isNotEmpty()) {
            val path = Path(); path.moveTo(0f, toY(pts[0].v, size.height))
            for (p in pts) path.lineTo(p.beat * ppb, toY(p.v, size.height))
            path.lineTo(size.width, toY(pts.last().v, size.height))
            drawPath(path, Pal.green, style = Stroke(2f))
            for (p in pts) drawCircle(Pal.yellow, 5f, Offset(p.beat * ppb, toY(p.v, size.height)))
        }
    }
}
private fun nearest(ln: Lane, beat: Float): Int { var bi = -1; var bd = 1e9f; ln.pts.forEachIndexed { i, p -> val d = kotlin.math.abs(p.beat - beat); if (d < bd) { bd = d; bi = i } }; return if (bd < 1.5f) bi else -1 }
