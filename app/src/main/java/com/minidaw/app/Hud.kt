package com.minidaw.app

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.*

/** Состояние телеметрии: считается из кольцевого буфера мастера в движке (опрос ~30 Гц). */
class HudState {
    val N = 8192
    private val l = FloatArray(N); private val r = FloatArray(N)
    private val re = FloatArray(N); private val im = FloatArray(N)
    private val win = FloatArray(N) { (0.5 - 0.5 * cos(2.0 * PI * it / N)).toFloat() }
    val spec = FloatArray(N / 2)                 // дБ
    var peakText by mutableStateOf("-- Hz")
    var peakDb by mutableFloatStateOf(-120f)
    val stats = FloatArray(4)                    // momentary, short-term, integrated, true peak
    var vu by mutableFloatStateOf(0f)
    val scopeL = FloatArray(512); val scopeR = FloatArray(512)
    val vecL = FloatArray(512); val vecR = FloatArray(512)
    val SG_COLS = 96; val SG_ROWS = 48
    val sg = Array(SG_COLS) { FloatArray(SG_ROWS) }; private var sgPos = 0
    var mode by mutableIntStateOf(0)
    val HN = 160; val hist = FloatArray(HN); private var histPos = 0
    fun histAt(i: Int): Float = hist[(histPos + i) % HN]
    private var frame = 0

    private val noteNames = arrayOf("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")

    fun update() {
        Native.analyzerScope(l, r, N); Native.analyzerStats(stats)
        for (i in 0 until 512) { val k = N - 512 + i; scopeL[i] = l[k]; scopeR[i] = r[k]; vecL[i] = l[k]; vecR[i] = r[k] }
        var pk = 0f; for (i in N - 512 until N) pk = max(pk, max(abs(l[i]), abs(r[i])))
        hist[histPos] = pk; histPos = (histPos + 1) % HN
        if (frame++ % 2 == 0) fftStep()  // FFT ~7 Гц
        var s = 0f; for (i in N - 2048 until N) s += (l[i] * l[i] + r[i] * r[i]) * 0.5f
        val rms = sqrt(s / 2048f); vu = max(rms * 1.6f, vu * 0.9f)
    }

    private fun fftStep() {
        for (i in 0 until N) { re[i] = 0.5f * (l[i] + r[i]) * win[i]; im[i] = 0f }
        fft(re, im)
        var best = 1; var bv = -1f
        for (k in 0 until N / 2) {
            val m = sqrt(re[k] * re[k] + im[k] * im[k]) / (N / 4f)
            spec[k] = 20f * log10(max(m, 1e-7f))
            if (k >= 2 && m > bv) { bv = m; best = k }
        }
        // параболическая интерполяция пика
        val a = spec[best - 1]; val b = spec[best]; val c = spec[min(best + 1, N / 2 - 1)]
        val den = a - 2 * b + c; val off = if (abs(den) > 1e-6f) 0.5f * (a - c) / den else 0f
        val f = (best + off) * 48000f / N
        peakDb = b
        if (b < -80f || f < 20f) { peakText = "-- Hz"; } else {
            val midi = 69.0 + 12.0 * ln(f / 440.0) / ln(2.0); val nr = midi.roundToInt()
            val cents = ((midi - nr) * 100.0).roundToInt()
            peakText = String.format("%.2fdB | %.2fHz | %s%d %+d Cents", b, f, noteNames[((nr % 12) + 12) % 12], nr / 12 - 1, cents)
        }
        // спектрограмма: логарифмические полосы 30 Гц..16 кГц
        val col = sg[sgPos]; sgPos = (sgPos + 1) % SG_COLS
        for (row in 0 until SG_ROWS) {
            val f0 = 30.0 * (16000.0 / 30.0).pow(row / SG_ROWS.toDouble()); val f1 = 30.0 * (16000.0 / 30.0).pow((row + 1) / SG_ROWS.toDouble())
            val k0 = (f0 * N / 48000.0).toInt().coerceIn(1, N / 2 - 2); val k1 = max(k0 + 1, (f1 * N / 48000.0).toInt()).coerceAtMost(N / 2 - 1)
            var mx = -120f; for (k in k0..k1) mx = max(mx, spec[k]); col[row] = ((mx + 90f) / 90f).coerceIn(0f, 1f)
        }
    }
    fun sgColumn(i: Int): FloatArray = sg[(sgPos + i) % SG_COLS]

    private fun fft(x: FloatArray, y: FloatArray) {
        val n = x.size; var j = 0
        for (i in 1 until n) { var bit = n shr 1; while (j and bit != 0) { j = j xor bit; bit = bit shr 1 }; j = j xor bit
            if (i < j) { val t = x[i]; x[i] = x[j]; x[j] = t; val u = y[i]; y[i] = y[j]; y[j] = u } }
        var len = 2
        while (len <= n) {
            val ang = (-2.0 * PI / len); val wr = cos(ang).toFloat(); val wi = sin(ang).toFloat()
            var i = 0
            while (i < n) {
                var cr = 1f; var ci = 0f
                for (k in 0 until len / 2) {
                    val a = i + k; val b = i + k + len / 2
                    val tr = x[b] * cr - y[b] * ci; val ti = x[b] * ci + y[b] * cr
                    x[b] = x[a] - tr; y[b] = y[a] - ti; x[a] += tr; y[a] += ti
                    val nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr
                }
                i += len
            }
            len = len shl 1
        }
    }
}

/** Полоса телеметрии внизу (как на референсе): спектрограмма | огибающая | метры + LUFS | векторскоп | VU | осциллограф | FFT. */
@Composable
fun HudPanel(ui: UiState) {
    if (!ui.hudOpen) return
    val h = ui.hud
    Row(Modifier.fillMaxWidth().height(66.dp).background(Color.Black), horizontalArrangement = Arrangement.spacedBy(1.dp)) {
        Canvas(Modifier.weight(1.2f).fillMaxHeight()) { ui.tick; drawSpectrogram(h) }
        Canvas(Modifier.weight(1.5f).fillMaxHeight()) { ui.tick; drawHistory(h) }
        Box(Modifier.weight(1.0f).fillMaxHeight().clickable { Native.analyzerReset() }) {
            Canvas(Modifier.fillMaxSize()) { ui.tick; drawLevels(ui) }
            ui.tick
            Text(fmtL(h.stats[0]) + "LUFS", color = if (h.stats[3] > -1f) HPal.red else Color.White, fontSize = 11.sp, modifier = Modifier.align(Alignment.Center).background(Color(0xFF2A2A2A)).padding(horizontal = 3.dp))
        }
        Canvas(Modifier.weight(0.7f).fillMaxHeight()) { ui.tick; drawVector(h) }
        Canvas(Modifier.weight(1.0f).fillMaxHeight()) { ui.tick; drawVu(h) }
        Canvas(Modifier.weight(1.2f).fillMaxHeight()) { ui.tick; drawScope(h) }
        Box(Modifier.weight(2.4f).fillMaxHeight()) {
            Canvas(Modifier.fillMaxSize()) { ui.tick; drawSpectrum(h) }
            ui.tick
            Text(h.peakText, color = Color.White, fontSize = 11.sp, maxLines = 1, modifier = Modifier.align(Alignment.TopEnd).padding(end = 4.dp))
        }
    }
}

/** Огибающая пиков мастера по времени (цвет по уровню). */
private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawHistory(h: HudState) {
    val w = size.width; val ht = size.height; val bw = w / h.HN
    for (i in 0 until h.HN) {
        val v = h.histAt(i).coerceIn(0f, 1f); val bh = v * ht * 0.48f
        val col = if (v > 0.9f) HPal.red else if (v > 0.6f) HPal.yellow else Color(0xFFD4FF2A)
        drawRect(col, Offset(i * bw, ht / 2 - bh), Size(bw + 0.5f, bh * 2f))
    }
}

/** Пиковые метры мастера L/R со шкалой. */
private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawLevels(ui: UiState) {
    val w = size.width; val ht = size.height; val bw = w * 0.16f
    for (ch in 0..1) {
        val p = meterPos(ui.meters[Native.MAX_TRACKS * 2 + ch]); val x = w * 0.06f + ch * (bw + 2f)
        drawRect(Color(0xFF1A1A1A), Offset(x, 0f), Size(bw, ht))
        drawRect(if (p > 0.92f) HPal.red else if (p > 0.75f) HPal.yellow else HPal.green, Offset(x, ht * (1f - p)), Size(bw, ht * p))
    }
    for (db in intArrayOf(0, -12, -24, -36, -48)) { val y = ht * (1f - meterPos(Math.pow(10.0, db / 20.0).toFloat())); drawLine(HPal.dim, Offset(w * 0.06f + 2 * (bw + 2f), y), Offset(w * 0.06f + 2 * (bw + 2f) + 5f, y), 1f) }
}

private fun fmtL(v: Float) = if (v <= -100f) "-inf" else String.format("%.1f", v)

private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawSpectrum(h: HudState) {
    val w = size.width; val ht = size.height
    for (db in intArrayOf(-80, -60, -40, -20)) { val y = ht * (1f - (db + 100f) / 100f); drawLine(HPal.line.copy(alpha = 0.4f), Offset(0f, y), Offset(w, y), 1f) }
    val p = Path(); var first = true; val fmin = 20.0; val fmax = 20000.0
    var x = 0
    while (x < w.toInt()) {
        val f = fmin * (fmax / fmin).pow(x / w.toDouble()); val k = (f * h.N / 48000.0).toInt().coerceIn(1, h.N / 2 - 1)
        val f2 = fmin * (fmax / fmin).pow((x + 2) / w.toDouble()); val k2 = max(k, (f2 * h.N / 48000.0).toInt()).coerceAtMost(h.N / 2 - 1)
        var mx = -120f; for (i in k..k2) mx = max(mx, h.spec[i])
        val y = ht * (1f - ((mx + 100f) / 100f).coerceIn(0f, 1f))
        if (first) { p.moveTo(x.toFloat(), y); first = false } else p.lineTo(x.toFloat(), y)
        x += 2
    }
    drawPath(p, HPal.orange, style = Stroke(1.5f))
    for (f in doubleArrayOf(100.0, 1000.0, 10000.0)) { val xx = (ln(f / fmin) / ln(fmax / fmin) * w).toFloat(); drawLine(HPal.line, Offset(xx, 0f), Offset(xx, ht), 1f) }
}

private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawScope(h: HudState) {
    val w = size.width; val ht = size.height
    drawLine(HPal.line, Offset(0f, ht / 2), Offset(w, ht / 2), 1f)
    val pl = Path(); val pr = Path()
    for (i in 0 until 512) { val x = w * i / 511f; val yl = ht / 2 - h.scopeL[i] * ht * 0.45f; val yr = ht / 2 - h.scopeR[i] * ht * 0.45f
        if (i == 0) { pl.moveTo(x, yl); pr.moveTo(x, yr) } else { pl.lineTo(x, yl); pr.lineTo(x, yr) } }
    drawPath(pl, HPal.orange, style = Stroke(1.5f)); drawPath(pr, HPal.green.copy(alpha = 0.7f), style = Stroke(1f))
}

private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawSpectrogram(h: HudState) {
    val cw = size.width / h.SG_COLS; val rh = size.height / h.SG_ROWS
    for (c in 0 until h.SG_COLS) { val col = h.sgColumn(c)
        for (r in 0 until h.SG_ROWS) { val v = col[r]; if (v < 0.08f) continue
            val color = if (v < 0.5f) Color(0f, v * 1.6f, v * 2f, 1f) else Color((v - 0.5f) * 2f, 0.8f + (v - 0.5f) * 0.4f, 1f - (v - 0.5f), 1f)
            drawRect(color, Offset(c * cw, size.height - (r + 1) * rh), Size(cw + 0.5f, rh + 0.5f)) } }
}

/** Гониометр: поворот L/R на 45° (M по вертикали, S по горизонтали). */
private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawVector(h: HudState) {
    val cx = size.width / 2; val cy = size.height / 2; val rad = min(cx, cy) * 0.92f
    drawCircle(HPal.line, rad, Offset(cx, cy), style = Stroke(1f)); drawLine(HPal.line, Offset(cx, cy - rad), Offset(cx, cy + rad), 1f); drawLine(HPal.line, Offset(cx - rad, cy), Offset(cx + rad, cy), 1f)
    for (i in 0 until 512) {
        val m = (h.vecL[i] + h.vecR[i]) * 0.7071f; val s = (h.vecL[i] - h.vecR[i]) * 0.7071f
        drawCircle(HPal.orange.copy(alpha = 0.55f), 1.6f, Offset(cx + s * rad * 1.4f, cy - m * rad * 1.4f))
    }
}

/** Стрелочный VU-метр (0 VU ≈ -18 dBFS RMS). */
private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawVu(h: HudState) {
    val cx = size.width / 2; val cy = size.height * 0.92f; val rad = min(cx * 0.95f, size.height * 0.85f)
    for (i in 0..10) { val a = Math.toRadians(225.0 - i * 9.0 * 1.0 * 1.5 * 1.0 / 1.0 * (10.0 / 10.0)); val t = if (i >= 7) HPal.red else HPal.dim
        drawLine(t, Offset(cx + (rad * 0.85f * cos(a)).toFloat(), cy - (rad * 0.85f * sin(a)).toFloat()), Offset(cx + (rad * cos(a)).toFloat(), cy - (rad * sin(a)).toFloat()), 1.5f) }
    val db = 20f * log10(max(h.vu, 1e-5f)); val pos = ((db + 38f) / 38f).coerceIn(0f, 1.1f)    // -38..0 dBFS
    val ang = Math.toRadians(225.0 - pos * 135.0)
    drawLine(HPal.yellow, Offset(cx, cy), Offset(cx + (rad * 0.95f * cos(ang)).toFloat(), cy - (rad * 0.95f * sin(ang)).toFloat()), 2.5f)
    drawCircle(HPal.panel2, 4f, Offset(cx, cy))
}
