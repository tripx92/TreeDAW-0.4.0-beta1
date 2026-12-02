package com.minidaw.app

import androidx.compose.foundation.*
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.*
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.abs
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/** Те же правила отображения, что и в движке (warpSrcBeat): клип-доля -> доля исходника. */
fun warpMap(markers: List<Pair<Float, Float>>, start: Float, cb: Float): Float {
    var pa = 0f; var pb = start
    for (m in markers.sortedBy { it.first }) {
        if (cb < m.first) { val d = m.first - pa; return if (d > 1e-6f) pb + (m.second - pb) * (cb - pa) / d else m.second }
        pa = m.first; pb = m.second
    }
    return pb + (cb - pa)
}

@Composable
fun ClipWarpView(ui: UiState) {
    val t = ui.selectedTrack; val s = ui.selScene
    Column(Modifier.fillMaxSize().background(Pal.bg).verticalScroll(rememberScrollState()).padding(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        if (t == null || s < 0 || s >= ui.sceneCount) { Text("Select a clip in SESSION", color = Pal.dim, fontSize = 12.sp); return@Column }
        val clip = t.clips[s]
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
            Text("${t.name}  ›  ${if (clip.empty) "empty" else clip.name}", color = Pal.orange, fontSize = 13.sp, modifier = Modifier.weight(1f))
            if (clip.type == 1) Btn("SPLIT STEMS", false, Modifier.width(92.dp).height(26.dp), Pal.orange) { ui.splitStems(t, s) }
            if (!clip.empty) {
                Btn("Bounce", false, Modifier.width(56.dp).height(26.dp)) { ui.bounceToNewTrack(t, s) }
                Btn("Dup", false, Modifier.width(36.dp).height(26.dp)) { ui.duplicateClip(t, s) }
                Btn("Delete", false, Modifier.width(50.dp).height(26.dp), Pal.red) { ui.deleteClip(t, s) }
            } else Btn("Load audio…", false, Modifier.width(90.dp).height(26.dp)) { ui.requestLoad(t, s) }
        }
        if (clip.type == 1) WaveEditor(ui, t, s, clip)
        else if (clip.type == 2) Text("MIDI / Strudel clip — edit in SYNTH / CODE", color = Pal.dim, fontSize = 11.sp)
        if (!clip.empty) ClipParams(ui, t, s, clip)
        SceneParams(ui, s)
    }
}

@Composable
private fun WaveEditor(ui: UiState, t: TrackUi, s: Int, clip: ClipUi) {
    val bins = 3000
    val wave = remember(t.id, s, clip.info[3], clip.src, clip.name) { FloatArray(bins * 2).also { Native.waveform(t.id, s, bins, it) } }
    val dens = LocalDensity.current
    var zoom by remember { mutableFloatStateOf(1f) }
    val len = max(0.25f, clip.lenBeats); val start = clip.info[4]; val srcBpm = max(20f, clip.info[2]); val frames = max(1, clip.frames)
    val srcFpb = 60f * 48000f / srcBpm
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        Text("WAVEFORM", color = Pal.dim, fontSize = 10.sp)
        Btn("−", false, Modifier.width(26.dp).height(22.dp)) { zoom = max(1f, zoom / 1.5f) }
        Btn("+", false, Modifier.width(26.dp).height(22.dp)) { zoom = min(16f, zoom * 1.5f) }
        Text("double-tap: add warp marker • drag: move • long-press: delete", color = Pal.dim, fontSize = 9.sp)
    }
    BoxWithConstraints(Modifier.fillMaxWidth().height(150.dp).background(Pal.panel)) {
        val viewW = maxWidth
        Box(Modifier.fillMaxSize().horizontalScroll(rememberScrollState())) {
            val w = viewW * zoom
            var drag by remember { mutableIntStateOf(-1) }
            Canvas(Modifier.width(w).fillMaxHeight()
                .pointerInput(t.id, s, zoom) {
                    detectTapGestures(onDoubleTap = { o ->
                        var cb = o.x / size.width * len; cb = (cb * 4f).roundToInt() / 4f
                        if (clip.markers.size < 16 && cb > 0.01f && cb < len - 0.01f) { clip.markers.add(cb to warpMap(clip.markers, start, cb)); ui.pushMarkers(t, s) }
                    }, onLongPress = { o ->
                        val cb = o.x / size.width * len; val i = clip.markers.indices.minByOrNull { abs(clip.markers[it].first - cb) }
                        if (i != null && abs(clip.markers[i].first - cb) < len * 0.03f) { clip.markers.removeAt(i); ui.pushMarkers(t, s) }
                    })
                }
                .pointerInput(t.id, s, zoom) {
                    detectDragGestures(onDragStart = { o -> val cb = o.x / size.width * len
                        drag = clip.markers.indices.minByOrNull { abs(clip.markers[it].first - cb) }?.takeIf { abs(clip.markers[it].first - cb) < len * 0.03f } ?: -1 },
                        onDragEnd = { drag = -1; ui.pushMarkers(t, s) }) { ch, _ ->
                        ch.consume()
                        if (drag in clip.markers.indices) {
                            val prev = clip.markers.getOrNull(drag - 1)?.first ?: 0f; val next = clip.markers.getOrNull(drag + 1)?.first ?: len
                            val cb = ((ch.position.x / size.width * len) * 4f).roundToInt() / 4f
                            clip.markers[drag] = cb.coerceIn(prev + 0.25f, next - 0.25f) to clip.markers[drag].second
                        }
                    }
                }) {
                ui.tick
                val W = size.width; val H = size.height; val mid = H / 2
                val ms = clip.markers.toList()
                // сетка долей / тактов
                val ib = max(1, (len).toInt())
                for (b in 0..ib) { val x = b / len * W; drawLine(if (b % 4 == 0) Pal.orange.copy(alpha = 0.55f) else Pal.line.copy(alpha = 0.5f), Offset(x, 0f), Offset(x, H), 1f) }
                // форма волны, пересчитанная через Warp-маркеры
                var x = 0
                while (x < W.toInt()) {
                    val s0 = warpMap(ms, start, x / W * len) * srcFpb / frames; val s1 = warpMap(ms, start, (x + 1) / W * len) * srcFpb / frames
                    val b0 = (min(s0, s1) * bins).toInt().coerceIn(0, bins - 1); val b1 = (max(s0, s1) * bins).toInt().coerceIn(b0, bins - 1)
                    var mn = 1f; var mx = -1f; for (b in b0..min(b1, b0 + 8)) { mn = min(mn, wave[b * 2]); mx = max(mx, wave[b * 2 + 1]) }
                    if (mx >= mn) drawLine(Pal.orange, Offset(x.toFloat(), mid - mx * mid * 0.95f), Offset(x.toFloat(), mid - mn * mid * 0.95f - 1f), 1f)
                    x++
                }
                for (m in ms) { val xx = m.first / len * W; drawLine(Pal.yellow, Offset(xx, 0f), Offset(xx, H), 2f); drawCircle(Pal.yellow, 6f, Offset(xx, 8f)) }
                val pr = if (t.playing == s) ui.snap[Native.SNAP_HDR + t.id * Native.SNAP_TRK + 4] else -1f
                if (pr >= 0f) drawLine(Pal.red, Offset(pr * W, 0f), Offset(pr * W, H), 2f)
            }
        }
    }
    Text("${clip.markers.size} warp marker(s) • applied in Beats / Tones / Texture / Complex / Re-Pitch modes", color = Pal.dim, fontSize = 9.sp)
}

@Composable
private fun ClipParams(ui: UiState, t: TrackUi, s: Int, clip: ClipUi) {
    val i = clip.info
    fun g(p: Int) = i[CLIP_IDX[p] ?: 0]
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
            if (clip.type == 1) {
                Text("WARP", color = Pal.orange, fontSize = 10.sp)
                Chooser(Names.warp.mapIndexed { k, n -> if (k == 2) "Beats (WSOLA)" else if (k == 3) "Tones (WSOLA)" else n }, g(Native.C_WARP).toInt(), { ui.setClip(t, s, Native.C_WARP, it.toFloat()) })
                ParamRow("Source BPM", ((g(Native.C_BPM) - 40f) / 200f).coerceIn(0f, 1f), String.format("%.1f", g(Native.C_BPM)), { ui.setClip(t, s, Native.C_BPM, 40f + it * 200f) }, Pal.orange)
                ParamRow("Start", (g(Native.C_START) / 16f).coerceIn(0f, 1f), String.format("%.2f", g(Native.C_START)), { ui.setClip(t, s, Native.C_START, (it * 16f * 4).roundToInt() / 4f) })
                Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                    Btn("Reverse", g(Native.C_REVERSE) > 0.5f, Modifier.weight(1f).height(22.dp)) { ui.setClip(t, s, Native.C_REVERSE, if (g(Native.C_REVERSE) > 0.5f) 0f else 1f) }
                    for (b in intArrayOf(1, 2, 4, 8, 16)) Btn("$b", abs(g(Native.C_LEN) - b * 4f) < 0.01f, Modifier.width(26.dp).height(22.dp)) { ui.setClip(t, s, Native.C_LEN, b * 4f) }
                }
            } else {
                Text("LENGTH", color = Pal.orange, fontSize = 10.sp)
                Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) { for (b in intArrayOf(1, 2, 4, 8, 16)) Btn("$b bar", abs(g(Native.C_LEN) - b * 4f) < 0.01f, Modifier.width(44.dp).height(22.dp)) { ui.setClip(t, s, Native.C_LEN, b * 4f) } }
            }
            ParamRow("Transpose", (g(Native.C_TRANSPOSE) + 12f) / 24f, String.format("%+.0f st", g(Native.C_TRANSPOSE)), { ui.setClip(t, s, Native.C_TRANSPOSE, (it * 24f - 12f).roundToInt().toFloat()) }, Pal.orange, 0.5f, true)
            if (clip.type == 1) ParamRow("Detune", (g(Native.C_DETUNE) + 50f) / 100f, String.format("%+.0f ct", g(Native.C_DETUNE)), { ui.setClip(t, s, Native.C_DETUNE, (it * 100f - 50f).roundToInt().toFloat()) }, Pal.orange, 0.5f, true)
            if (clip.type == 1) {
                Chooser(Names.clipEnv, g(Native.C_ENV).toInt(), { ui.setClip(t, s, Native.C_ENV, it.toFloat()) })
                if (g(Native.C_ENV) > 0.5f) ParamRow("Env depth", g(Native.C_ENVD), "${(g(Native.C_ENVD) * 100).toInt()}%", { ui.setClip(t, s, Native.C_ENVD, it) }, Pal.orange)
            }
            ParamRow("Gain", ((g(Native.C_GAIN) + 24f) / 36f).coerceIn(0f, 1f), String.format("%+.1f dB", g(Native.C_GAIN)), { ui.setClip(t, s, Native.C_GAIN, it * 36f - 24f) }, Pal.orange, 24f / 36f)
        }
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
            Text("LAUNCH  •  NEXT ACTIONS", color = Pal.green, fontSize = 10.sp)
            Chooser(Names.launchMode, g(Native.C_LMODE).toInt(), { ui.setClip(t, s, Native.C_LMODE, it.toFloat()) })
            Chooser(Names.legato, g(Native.C_LEGATO).toInt(), { ui.setClip(t, s, Native.C_LEGATO, it.toFloat()) })
            Chooser(listOf("Global quant") + Names.quant, if (g(Native.C_LQ) >= 255f) 0 else g(Native.C_LQ).toInt() + 1, { ui.setClip(t, s, Native.C_LQ, if (it == 0) 255f else (it - 1).toFloat()) })
            Chooser(Names.release.map { "Release: $it" }, g(Native.C_RELEASE).toInt(), { ui.setClip(t, s, Native.C_RELEASE, it.toFloat()) })
            Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                Chooser(Names.actions.map { "A: $it" }, g(Native.C_ACTA).toInt(), { ui.setClip(t, s, Native.C_ACTA, it.toFloat()) }, Modifier.weight(1f), Pal.panel2)
                Chooser(Names.actions.map { "B: $it" }, g(Native.C_ACTB).toInt(), { ui.setClip(t, s, Native.C_ACTB, it.toFloat()) }, Modifier.weight(1f), Pal.panel2)
            }
            ParamRow("Chance A", g(Native.C_CHANCE) / 100f, "${g(Native.C_CHANCE).toInt()}%", { ui.setClip(t, s, Native.C_CHANCE, (it * 100f).roundToInt().toFloat()) }, Pal.green)
            ParamRow("Repeats", (g(Native.C_REPEATS) - 1f) / 15f, "${g(Native.C_REPEATS).toInt()}x", { ui.setClip(t, s, Native.C_REPEATS, 1f + (it * 15f).roundToInt()) }, Pal.green)
        }
    }
}

@Composable
private fun SceneParams(ui: UiState, s: Int) {
    if (s >= 32) return
    val v = ui.project[20 + s]
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        Text("SCENE ${s + 1} tempo", color = Pal.dim, fontSize = 10.sp, modifier = Modifier.width(100.dp))
        Btn("Off", v <= 20f, Modifier.width(36.dp).height(22.dp)) { ui.setSceneBpm(s, 0f) }
        HSlider(((if (v > 20f) v else ui.bpm) - 60f) / 140f, { ui.setSceneBpm(s, 60f + it * 140f) }, Modifier.weight(1f).height(14.dp), Pal.yellow)
        Text(if (v > 20f) String.format("%.1f", v) else "—", color = Pal.text, fontSize = 10.sp, modifier = Modifier.width(44.dp))
    }
}
