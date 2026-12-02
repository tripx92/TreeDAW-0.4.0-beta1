package com.minidaw.app

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectVerticalDragGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.cos
import kotlin.math.sin

/** Флаги компоновки в стиле Live (панели сворачиваются, чтобы на экране 21:9 оставалось место под сетку клипов). */
object LiveUi {
    var ioOpen by mutableStateOf(false)      // секция I/O под сеткой (Monitor, Audio To)
    var devOpen by mutableStateOf(false)     // нижняя панель Info / Device
}

val IO_H = 62.dp

// ------------------------------------------------------------------ Ручка (Knob): тянуть вверх/вниз, долгое нажатие - значение по умолчанию
@Composable
fun Knob(value: Float, onChange: (Float) -> Unit, modifier: Modifier = Modifier, color: Color = Pal.text, bipolar: Boolean = false, default: Float? = null, label: String = "", help: String = "", fmt: (Float) -> String = { "%.0f%%".format(it * 100f) }) {
    val cur by rememberUpdatedState(onChange)
    val v0 by rememberUpdatedState(value)
    Canvas(
        modifier.pointerInput(Unit) { detectTapGestures(onTap = { if (Help.on) Help.show("$label: $help") }, onLongPress = { if (!Help.on) default?.let { d -> cur(d); if (label.isNotEmpty()) Help.show("$label: ${fmt(d)}") } }, onDoubleTap = { if (!Help.on) default?.let { d -> cur(d); if (label.isNotEmpty()) Help.show("$label: ${fmt(d)} (сброс)") } }) }
            .pointerInput(Unit) { detectVerticalDragGestures { _, dy -> if (!Help.on) { val nv = (v0 - dy / 160f).coerceIn(0f, 1f); cur(nv); if (label.isNotEmpty()) Help.show("$label: ${fmt(nv)}") } } }
    ) {
        val r = size.minDimension * 0.5f - 3f; val c = Offset(size.width / 2, size.height / 2)
        val v = value.coerceIn(0f, 1f)
        val a0 = 135f; val sweep = 270f
        drawArc(Pal.line, a0, sweep, false, Offset(c.x - r, c.y - r), Size(r * 2, r * 2), style = Stroke(2f))
        if (bipolar) { val mid = a0 + sweep / 2; val cur = a0 + sweep * v; drawArc(color, minOf(mid, cur), kotlin.math.abs(cur - mid), false, Offset(c.x - r, c.y - r), Size(r * 2, r * 2), style = Stroke(2.5f)) }
        else drawArc(color, a0, sweep * v, false, Offset(c.x - r, c.y - r), Size(r * 2, r * 2), style = Stroke(2.5f))
        val ang = Math.toRadians((a0 + sweep * v).toDouble())
        drawLine(Color.White, Offset(c.x + (r * 0.3f * cos(ang)).toFloat(), c.y + (r * 0.3f * sin(ang)).toFloat()), Offset(c.x + (r * 0.9f * cos(ang)).toFloat(), c.y + (r * 0.9f * sin(ang)).toFloat()), 2f)
    }
}

/** Шкала дБ рядом с фейдером (0, 12, 24, 36, 48, 60 - как на референсе). */
@Composable
fun DbScale(modifier: Modifier = Modifier) {
    val paint = remember { android.graphics.Paint().apply { color = 0xFF6C8794.toInt(); textSize = 20f; isAntiAlias = true; textAlign = android.graphics.Paint.Align.RIGHT } }
    Canvas(modifier) {
        val h = size.height
        for (db in intArrayOf(0, 12, 24, 36, 48, 60)) {
            val y = h * (1f - (60f - db + 0f) / 66f).coerceIn(0f, 1f)
            drawLine(Pal.dim, Offset(size.width - 3f, y), Offset(size.width, y), 1f)
            drawContext.canvas.nativeCanvas.drawText(if (db == 0) "0" else "$db", size.width - 6f, (y + 7f).coerceIn(14f, h), paint)
        }
    }
}

// ------------------------------------------------------------------ Правая рейка навигации (вместо ряда вкладок)
@Composable
fun ViewRail(ui: UiState) {
    val views = listOf("SES", "ARR", "CLP", "MIX", "COD")
    Column(Modifier.width(32.dp).fillMaxHeight().background(Pal.panel).verticalScroll(rememberScrollState()).padding(horizontal = 2.dp, vertical = 2.dp), verticalArrangement = Arrangement.spacedBy(3.dp)) {
        views.forEachIndexed { i, n -> Btn(n, ui.tab == i, Modifier.fillMaxWidth().height(26.dp), Pal.orange) { ui.tab = i } }
        Box(Modifier.fillMaxWidth().height(1.dp).background(Pal.line))
        Btn("BRW", ui.showBrowser, Modifier.fillMaxWidth().height(24.dp), Pal.blue) { ui.showBrowser = !ui.showBrowser }
        Btn("DEV", LiveUi.devOpen, Modifier.fillMaxWidth().height(24.dp), Pal.blue) { LiveUi.devOpen = !LiveUi.devOpen }
        Btn("I/O", LiveUi.ioOpen, Modifier.fillMaxWidth().height(24.dp), Pal.blue) { LiveUi.ioOpen = !LiveUi.ioOpen }
        Btn("SND", ui.showSends, Modifier.fillMaxWidth().height(24.dp), Pal.blue) { ui.showSends = !ui.showSends }
        Btn("XF", ui.showXf, Modifier.fillMaxWidth().height(24.dp), Pal.blue) { ui.showXf = !ui.showXf }
        Btn("VOL", ui.showMixer, Modifier.fillMaxWidth().height(24.dp), Pal.blue) { ui.showMixer = !ui.showMixer }
        Btn("TEL", ui.hudOpen, Modifier.fillMaxWidth().height(24.dp), Pal.green) { ui.hudOpen = !ui.hudOpen }
    }
}

// ------------------------------------------------------------------ Секция I/O под сеткой: Monitor In / Auto / Off и Audio To
@Composable
fun IoRow(ui: UiState, t: TrackUi) {
    Column(Modifier.fillMaxWidth().height(IO_H).background(Pal.panel).padding(2.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Text(if (t.isGroup) "Group" else if (t.isInst) "MIDI From: All Ins" else "Audio From: Ext. In", fontSize = 8.sp, color = Pal.dim, maxLines = 1)
        if (!t.isGroup) {
            val mon = t.cfg[11].toInt()
            Row(Modifier.fillMaxWidth().height(16.dp), horizontalArrangement = Arrangement.spacedBy(1.dp)) {
                Btn("In", mon == 0, Modifier.weight(1f).fillMaxHeight(), Pal.yellow) { ui.setTrack(t, Native.T_MON, 0f) }
                Btn("Auto", mon == 1, Modifier.weight(1.3f).fillMaxHeight(), Pal.yellow) { ui.setTrack(t, Native.T_MON, 1f) }
                Btn("Off", mon == 2, Modifier.weight(1f).fillMaxHeight(), Pal.yellow) { ui.setTrack(t, Native.T_MON, 2f) }
            }
        }
        Text("Audio To", fontSize = 8.sp, color = Pal.dim, maxLines = 1)
        val parent = ui.tracks.firstOrNull { it.id == t.parent }
        Box(Modifier.fillMaxWidth().height(14.dp).background(Pal.bg, RoundedCornerShape(2.dp)).padding(horizontal = 3.dp), contentAlignment = Alignment.CenterStart) {
            Text(parent?.name ?: "Master", fontSize = 9.sp, color = Pal.text, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
    }
}

// ------------------------------------------------------------------ Нижняя панель: Info View слева, цепочка устройств выбранной дорожки справа
@Composable
fun DetailStrip(ui: UiState) {
    val t = ui.selectedTrack
    Row(Modifier.fillMaxWidth().height(86.dp).background(Pal.panel).border(0.5.dp, Pal.line)) {
        Column(Modifier.width(190.dp).fillMaxHeight().padding(6.dp).background(Pal.panel2.copy(alpha = 0.5f))) {
            Text("Info", color = Pal.orange, fontSize = 10.sp)
            val c = if (t != null && ui.selScene in 0 until Native.MAX_SCENES) t.clips[ui.selScene] else null
            val txt = when {
                t == null -> "Select a track or clip. Long-press a slot for the clip menu; double-tap in the waveform adds a warp marker."
                c != null && !c.empty -> "${t.name} · scene ${ui.selScene + 1}\n${c.name}\n" + (if (c.type == 2) "MIDI ${(c.lenBeats / 4f)} bars, ${c.notes} notes" else String.format("%.1f bpm, %.1f bars", c.srcBpm, c.lenBeats / 4f))
                else -> "${t.name} · scene ${ui.selScene + 1}: empty slot"
            }
            Text(txt, color = Pal.text, fontSize = 9.sp, maxLines = 5, overflow = TextOverflow.Ellipsis)
        }
        Box(Modifier.weight(1f).fillMaxHeight().padding(4.dp), contentAlignment = Alignment.Center) {
            val inst = if (t != null && t.isInst && t.cfg[16] >= 0f) Names.inst.getOrElse(t.cfg[16].toInt()) { "?" } else null
            val fx = if (t == null) emptyList() else (0 until 4).filter { t.cfg[17 + it] >= 0f }
            if (t == null || (inst == null && fx.isEmpty())) {
                Text("Drop Instrument or Sample Here", color = Pal.dim, fontSize = 11.sp, textAlign = TextAlign.Center)
            } else {
                Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                    if (inst != null) DeviceChip(inst, true, Pal.orange) { ui.tab = 4 }
                    fx.forEach { i ->
                        val on = t.cfg[21 + i] > 0.5f
                        DeviceChip(Names.fx.getOrElse(t.cfg[17 + i].toInt()) { "?" }, on, Pal.green) { ui.tab = 3 }
                    }
                }
            }
        }
    }
}

@Composable
private fun DeviceChip(name: String, on: Boolean, color: Color, onClick: () -> Unit) {
    Box(Modifier.width(96.dp).fillMaxHeight().clip(RoundedCornerShape(3.dp)).background(Pal.panel2).border(1.dp, if (on) color else Pal.line, RoundedCornerShape(3.dp)).clickable(onClick = onClick), contentAlignment = Alignment.Center) {
        Text(name, color = if (on) color else Pal.dim, fontSize = 11.sp, maxLines = 2, textAlign = TextAlign.Center)
    }
}
