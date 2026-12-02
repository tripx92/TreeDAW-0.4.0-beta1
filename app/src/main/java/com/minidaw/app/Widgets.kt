package com.minidaw.app

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.*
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
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.log10
import kotlin.math.max

@Composable
fun Btn(text: String, on: Boolean, modifier: Modifier = Modifier, onColor: Color = Pal.orange, offColor: Color = Pal.btn, onClick: () -> Unit) {
    Box(modifier.clip(RoundedCornerShape(2.dp)).background(if (on) onColor else offColor).clickable { if (Help.on && text != "?") Help.show(Help.describe(text)) else onClick() }, contentAlignment = Alignment.Center) {
        Text(text, fontSize = 10.sp, color = if (on) Color.Black else Pal.text, maxLines = 1, overflow = TextOverflow.Clip)
    }
}

@Composable
fun Chooser(options: List<String>, selected: Int, onSelect: (Int) -> Unit, modifier: Modifier = Modifier, color: Color = Pal.btn) {
    var open by remember { mutableStateOf(false) }
    Box(modifier) {
        Box(Modifier.fillMaxWidth().height(22.dp).clip(RoundedCornerShape(2.dp)).background(color).clickable { open = true }.padding(horizontal = 5.dp), contentAlignment = Alignment.CenterStart) {
            Text(options.getOrElse(selected) { "-" }, fontSize = 10.sp, color = Pal.text, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            options.forEachIndexed { i, s -> DropdownMenuItem(text = { Text(s, fontSize = 12.sp) }, onClick = { open = false; onSelect(i) }) }
        }
    }
}

@Composable
fun HSlider(value: Float, onChange: (Float) -> Unit, modifier: Modifier = Modifier, color: Color = Pal.orange, bipolar: Boolean = false, default: Float? = null) {
    val cur by rememberUpdatedState(onChange)
    Canvas(
        modifier.pointerInput(Unit) { detectTapGestures(onLongPress = { default?.let { d -> cur(d) } }, onTap = { cur((it.x / size.width).coerceIn(0f, 1f)) }) }
            .pointerInput(Unit) { detectDragGestures(onDragStart = { cur((it.x / size.width).coerceIn(0f, 1f)) }) { ch, _ -> ch.consume(); cur((ch.position.x / size.width).coerceIn(0f, 1f)) } }
    ) {
        val v = value.coerceIn(0f, 1f)
        drawRect(Pal.panel2, size = size)
        if (bipolar) { val c = size.width / 2; val x = v * size.width; drawRect(color, Offset(minOf(c, x), 0f), Size(kotlin.math.abs(x - c), size.height)) }
        else drawRect(color, size = Size(size.width * v, size.height))
        drawRect(Color.White.copy(alpha = 0.85f), Offset((size.width * v - 1f).coerceAtLeast(0f), 0f), Size(2f, size.height))
    }
}

@Composable
fun ParamRow(name: String, value: Float, text: String, onChange: (Float) -> Unit, color: Color = Pal.orange, default: Float? = null, bipolar: Boolean = false) {
    Row(Modifier.fillMaxWidth().height(20.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(name, fontSize = 10.sp, color = Pal.dim, modifier = Modifier.width(74.dp), maxLines = 1, overflow = TextOverflow.Ellipsis)
        HSlider(value, onChange, Modifier.weight(1f).height(12.dp), color, bipolar, default)
        Text(text, fontSize = 10.sp, color = Pal.text, modifier = Modifier.width(46.dp).padding(start = 4.dp), maxLines = 1)
    }
}

fun meterPos(lin: Float): Float = ((20f * log10(max(lin, 1e-5f)) + 60f) / 66f).coerceIn(0f, 1f)

@Composable
fun VFader(value: Float, onChange: (Float) -> Unit, ui: UiState, meterIdx: Int, modifier: Modifier = Modifier, color: Color = Pal.text) {
    val cur by rememberUpdatedState(onChange)
    Canvas(
        modifier.pointerInput(Unit) { detectTapGestures(onLongPress = { cur(0.85f) }, onTap = { cur((1f - it.y / size.height).coerceIn(0f, 1f)) }) }
            .pointerInput(Unit) { detectDragGestures(onDragStart = { cur((1f - it.y / size.height).coerceIn(0f, 1f)) }) { ch, _ -> ch.consume(); cur((1f - ch.position.y / size.height).coerceIn(0f, 1f)) } }
    ) {
        ui.tick  // перерисовка при каждом опросе (без рекомпозиции)
        val w = size.width; val h = size.height; val mw = w * 0.22f
        drawRect(Pal.panel2, size = size)
        for (ch in 0..1) {
            val p = meterPos(ui.meters[meterIdx + ch]); val x = w * 0.08f + ch * (mw + 2f)
            drawRect(Color(0xFF111111), Offset(x, 0f), Size(mw, h))
            val top = h * (1f - p)
            drawRect(if (p > 0.92f) Pal.red else if (p > 0.75f) Pal.yellow else Pal.green, Offset(x, top), Size(mw, h - top))
        }
        val fx = w * 0.08f + 2 * (mw + 2f) + 3f
        drawRect(Color(0xFF111111), Offset(fx + (w - fx) / 2 - 1f, 2f), Size(2f, h - 4f))
        val y = h * (1f - value.coerceIn(0f, 1f))
        drawRect(color, Offset(fx, (y - 5f).coerceIn(0f, h - 10f)), Size(w - fx - 2f, 10f))
        drawRect(Color.Black, Offset(fx, (y - 0.5f).coerceIn(0f, h)), Size(w - fx - 2f, 1f))
        val zero = h * (1f - 0.85f); drawRect(Pal.dim, Offset(w - 4f, zero), Size(4f, 1f))
    }
}

fun faderDb(v: Float): String {
    val db = if (v <= 0.002f) -90f else if (v >= 0.85f) (v - 0.85f) / 0.15f * 6f else 60f * (v / 0.85f - 1f)
    return if (db <= -60f) "-inf" else String.format("%.1f", db)
}
