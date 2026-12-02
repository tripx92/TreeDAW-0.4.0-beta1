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
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

private const val LOW = 24      // C1
private const val HIGH = 96     // C7
private val ROW_PX = 13.dp
private val BEAT_W = 44.dp
private val black = setOf(1, 3, 6, 8, 10)
private val NOTE_NAMES = arrayOf("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")

/** Пиано-ролл: тап — добавить ноту, перетаскивание — переместить, долгое нажатие — удалить; Velocity — полоса снизу. */
@Composable
fun PianoRoll(ui: UiState, t: TrackUi, s: Int, readOnly: Boolean, modifier: Modifier = Modifier) {
    val clip = t.clips[s]; val len = max(0.25f, clip.lenBeats)
    val notes = remember(t.id, s, clip.info[1], clip.code) { mutableStateListOf<FloatArray>().also { l ->
        val buf = FloatArray(512 * 4); val n = Native.getNotes(t.id, s, buf); for (i in 0 until n) l.add(floatArrayOf(buf[i * 4], buf[i * 4 + 1], buf[i * 4 + 2], buf[i * 4 + 3])) } }
    val dens = LocalDensity.current; val rowPx = with(dens) { ROW_PX.toPx() }; val beatPx = with(dens) { BEAT_W.toPx() }
    var drag by remember { mutableIntStateOf(-1) }; var dOff by remember { mutableStateOf(Offset.Zero) }
    var lastLen by remember { mutableFloatStateOf(0.5f) }
    val mask = remember(ui.keyScale, ui.keyRoot) { Native.theoryScaleMask(ui.keyScale, ui.keyRoot) }
    fun inKey(p: Int): Boolean = ((mask shr (((p % 12) + 12) % 12)) and 1) == 1
    fun snapPitch(p: Int): Int {
        val q = p.coerceIn(LOW, HIGH - 1); if (!ui.scaleLock) return q
        var d = 0; while (d < 7) { if (inKey(q + d) && q + d < HIGH) return q + d; if (inKey(q - d) && q - d >= LOW) return q - d; d++ }
        return q
    }
    fun commit() { if (!readOnly) { val f = FloatArray(notes.size * 4); notes.forEachIndexed { i, n -> for (k in 0..3) f[i * 4 + k] = n[k] }; Native.setClipNotes(t.id, s, f, notes.size, len) } }
    fun hit(x: Float, y: Float): Int {
        val b = x / beatPx; val p = HIGH - 1 - floor(y / rowPx).toInt()
        return notes.indices.firstOrNull { val n = notes[it]; n[2].toInt() == p && b >= n[0] && b <= n[0] + n[1] } ?: -1
    }
    val vs = rememberScrollState(((HIGH - 72) * with(dens) { ROW_PX.toPx() }).toInt())
    Column(modifier.background(Pal.bg)) {
    Row(Modifier.fillMaxWidth().height(24.dp).padding(horizontal = 2.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(3.dp)) {
        Text("Key", fontSize = 10.sp, color = Pal.dim)
        Chooser(NOTE_NAMES.toList(), ui.keyRoot, { ui.keyRoot = it }, Modifier.width(52.dp))
        Chooser(ui.scaleNames, ui.keyScale, { ui.keyScale = it }, Modifier.width(150.dp))
        Btn("LOCK", ui.scaleLock, Modifier.width(44.dp).height(22.dp), Pal.green) { ui.scaleLock = !ui.scaleLock }
        Btn("FIT", false, Modifier.width(34.dp).height(22.dp)) {
            if (!readOnly) { for (i in notes.indices) { val nn = notes[i]; notes[i] = floatArrayOf(nn[0], nn[1], snapPitch(nn[2].toInt()).toFloat(), nn[3]) }; commit() }
        }
    }
    Row(Modifier.weight(1f).fillMaxWidth()) {
        Column(Modifier.width(26.dp).verticalScroll(vs)) {   // клавиши
            for (p in HIGH - 1 downTo LOW) Box(Modifier.fillMaxWidth().height(ROW_PX).background(if (p % 12 == ui.keyRoot) Pal.orange else if (p % 12 in black) Color(0xFF05070B) else if (inKey(p)) Color(0xFFCDEBF2) else Color(0xFF6E7B80)).border(0.5.dp, Pal.line), contentAlignment = Alignment.CenterEnd) {
                if (p % 12 == 0 || p % 12 == ui.keyRoot) Text(NOTE_NAMES[p % 12] + "${p / 12 - 1}", fontSize = 7.sp, color = Color.Black)
            }
        }
        Box(Modifier.weight(1f).horizontalScroll(rememberScrollState()).verticalScroll(vs)) {
            Canvas(Modifier.width(BEAT_W * len).height(ROW_PX * (HIGH - LOW))
                .pointerInput(t.id, s, readOnly) {
                    if (!readOnly) detectTapGestures(onTap = { o ->
                        if (hit(o.x, o.y) < 0 && notes.size < 512) {
                            val st = (floor(o.x / beatPx * 4f) / 4f).coerceIn(0f, len - 0.25f); val p = snapPitch(HIGH - 1 - floor(o.y / rowPx).toInt())
                            notes.add(floatArrayOf(st, min(lastLen, len - st), p.toFloat(), 100f)); commit()
                        }
                    }, onLongPress = { o -> val i = hit(o.x, o.y); if (i >= 0) { notes.removeAt(i); commit() } })
                }
                .pointerInput(t.id, s, readOnly) {
                    if (!readOnly) detectDragGestures(onDragStart = { o -> drag = hit(o.x, o.y); dOff = o },
                        onDragEnd = { if (drag >= 0) commit(); drag = -1 }) { ch, _ ->
                        ch.consume()
                        if (drag in notes.indices) {
                            val n = notes[drag]; val nb = (floor(ch.position.x / beatPx * 4f) / 4f).coerceIn(0f, len - n[1]); val np = snapPitch(HIGH - 1 - floor(ch.position.y / rowPx).toInt())
                            notes[drag] = floatArrayOf(nb, n[1], np.toFloat(), n[3])
                        }
                    }
                }) {
                for (p in LOW until HIGH) { val y = (HIGH - 1 - p) * rowPx
                    if (!inKey(p)) drawRect(Color(0xFF0C1119), Offset(0f, y), Size(size.width, rowPx)) else if (p % 12 == ui.keyRoot) drawRect(Pal.orange.copy(alpha = 0.14f), Offset(0f, y), Size(size.width, rowPx))
                    if (p % 12 == 0) drawLine(Pal.line, Offset(0f, y + rowPx), Offset(size.width, y + rowPx), 1f) }
                var b = 0f; while (b <= len) { drawLine(if (b % 4f == 0f) Pal.line else Pal.line.copy(alpha = 0.35f), Offset(b * beatPx, 0f), Offset(b * beatPx, size.height), 1f); b += 1f }
                for (n in notes) { val a = (0.45f + n[3] / 127f * 0.55f).coerceIn(0f, 1f)
                    drawRect((if (readOnly) Pal.green else Pal.orange).copy(alpha = a), Offset(n[0] * beatPx, (HIGH - 1 - n[2]) * rowPx + 1f), Size(max(3f, n[1] * beatPx - 1f), rowPx - 2f)) }
                if (t.playing == s) { val pr = ui.snap[Native.SNAP_HDR + t.id * Native.SNAP_TRK + 4]; ui.tick; drawLine(Pal.red, Offset(pr * size.width, 0f), Offset(pr * size.width, size.height), 2f) }
            }
        }
    }
    }
}
