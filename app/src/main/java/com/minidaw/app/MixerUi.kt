package com.minidaw.app

import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/** Вкладка MIXER: полноразмерные каналы (с группами), Send A/B, кроссфейдер A|B, возвраты и мастер. */
@Composable
fun MixerView(ui: UiState) {
    Row(Modifier.fillMaxSize().background(Pal.bg)) {
        Row(Modifier.weight(1f).fillMaxHeight().horizontalScroll(rememberScrollState())) {
            val vis = ui.visible()
            vis.forEachIndexed { i, t -> key(t.id) { Strip(ui, t, i + 1) } }
            ReturnStrip(ui, 0); ReturnStrip(ui, 1)
        }
        MasterStrip(ui)
    }
}

@Composable
private fun StripFrame(title: String, color: Color, content: @Composable ColumnScope.() -> Unit) {
    Column(Modifier.width(86.dp).fillMaxHeight().padding(end = 1.dp).background(Pal.panel)) {
        Box(Modifier.fillMaxWidth().height(24.dp).background(color), contentAlignment = Alignment.Center) { Text(title, fontSize = 10.sp, color = Color.Black, maxLines = 1) }
        Column(Modifier.weight(1f).fillMaxWidth().padding(3.dp), verticalArrangement = Arrangement.spacedBy(3.dp), content = content)
    }
}

@Composable
private fun Strip(ui: UiState, t: TrackUi, number: Int) {
    val c = t.cfg
    StripFrame((if (t.parent >= 0) "↳ " else "") + t.name, t.colorC) {
        if (!t.isGroup) Chooser(listOf("No filter", "Low-pass", "High-pass"), c[12].toInt(), { ui.setTrack(t, Native.T_STRIP, it.toFloat()) }, Modifier.fillMaxWidth())
        if (!t.isGroup && c[12] > 0.5f) { ParamRow("Freq", c[13], "", { ui.setTrack(t, Native.T_CUT, it) }, Pal.orange); ParamRow("Res", c[14], "", { ui.setTrack(t, Native.T_RES, it) }, Pal.orange) }
        if (!t.isGroup) ParamRow("Drive", c[15], "", { ui.setTrack(t, Native.T_DRIVE, it) }, Pal.yellow)
        Row(Modifier.fillMaxWidth().height(14.dp), verticalAlignment = Alignment.CenterVertically) { Text("A", fontSize = 9.sp, color = Pal.dim, modifier = Modifier.width(10.dp)); HSlider(c[5], { ui.setTrack(t, Native.T_SENDA, it) }, Modifier.weight(1f).height(10.dp), Pal.blue, default = 0f) }
        Row(Modifier.fillMaxWidth().height(14.dp), verticalAlignment = Alignment.CenterVertically) { Text("B", fontSize = 9.sp, color = Pal.dim, modifier = Modifier.width(10.dp)); HSlider(c[6], { ui.setTrack(t, Native.T_SENDB, it) }, Modifier.weight(1f).height(10.dp), Pal.blue, default = 0f) }
        HSlider((c[4] + 1f) / 2f, { ui.setTrack(t, Native.T_PAN, it * 2f - 1f) }, Modifier.fillMaxWidth().height(12.dp), Pal.orange, true, 0.5f)
        Row(Modifier.fillMaxWidth().height(22.dp), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
            Btn("$number", c[7] > 0.5f, Modifier.weight(1f).fillMaxHeight(), Pal.yellow) { ui.setTrack(t, Native.T_ACTIVE, if (c[7] > 0.5f) 0f else 1f) }
            Btn("S", c[8] > 0.5f, Modifier.weight(1f).fillMaxHeight(), Pal.blue) { ui.setTrack(t, Native.T_SOLO, if (c[8] > 0.5f) 0f else 1f) }
            if (!t.isGroup) Btn("●", t.armed, Modifier.weight(1f).fillMaxHeight(), Pal.red) { ui.setTrack(t, Native.T_ARM, if (t.armed) 0f else 1f) }
        }
        Row(Modifier.fillMaxWidth().height(18.dp), horizontalArrangement = Arrangement.spacedBy(1.dp)) {
            val x = c[9].toInt()
            Btn("A", x == 0, Modifier.weight(1f).fillMaxHeight(), Pal.orange) { ui.setTrack(t, Native.T_XF, 0f) }
            Btn("–", x == 1, Modifier.weight(1f).fillMaxHeight(), Pal.dim) { ui.setTrack(t, Native.T_XF, 1f) }
            Btn("B", x == 2, Modifier.weight(1f).fillMaxHeight(), Pal.orange) { ui.setTrack(t, Native.T_XF, 2f) }
        }
        VFader(c[3], { ui.setTrack(t, Native.T_VOL, it) }, ui, t.id * 2, Modifier.weight(1f).fillMaxWidth())
        Text(faderDb(c[3]) + " dB", fontSize = 10.sp, color = Pal.text, modifier = Modifier.align(Alignment.CenterHorizontally))
    }
}

@Composable
private fun ReturnStrip(ui: UiState, r: Int) {
    val pc = ui.project
    StripFrame(if (r == 0) "A · Reverb" else "B · Delay", Pal.panel2) {
        if (r == 0) { ParamRow("Size", pc[4], "", { ui.setRet(0, 1, it) }, Pal.blue); ParamRow("Damp", pc[5], "", { ui.setRet(0, 2, it) }, Pal.blue) }
        else {
            Chooser(listOf("1/16", "1/8", "1/8D", "1/4", "1/4D", "1/2", "1 Bar"), (pc[7] * 6.99f).toInt(), { ui.setRet(1, 1, (it + 0.5f) / 7f) }, Modifier.fillMaxWidth())
            ParamRow("Fdbk", pc[8], "", { ui.setRet(1, 2, it) }, Pal.blue); ParamRow("Tone", pc[9], "", { ui.setRet(1, 3, it) }, Pal.blue)
        }
        VFader(pc[2 + r], { ui.setRet(r, 0, it) }, ui, Native.MAX_TRACKS * 2 + 2 + r * 2, Modifier.weight(1f).fillMaxWidth())
        Text(faderDb(pc[2 + r]) + " dB", fontSize = 10.sp, color = Pal.text, modifier = Modifier.align(Alignment.CenterHorizontally))
    }
}

@Composable
private fun MasterStrip(ui: UiState) {
    val pc = ui.project
    StripFrame("MASTER", Pal.orange) {
        Text("CROSSFADER A·B", fontSize = 9.sp, color = Pal.dim)
        HSlider(pc[11], { ui.setMaster(1, it) }, Modifier.fillMaxWidth().height(18.dp), Pal.orange, true, 0.5f)
        Text("CLICK / CUE", fontSize = 9.sp, color = Pal.dim)
        HSlider(pc[12], { ui.setMaster(4, it) }, Modifier.fillMaxWidth().height(14.dp), Pal.blue)
        Btn("LIMITER", pc[14] > 0.5f, Modifier.fillMaxWidth().height(22.dp), Pal.green) { ui.setMaster(3, if (pc[14] > 0.5f) 0f else 1f) }
        VFader(pc[10], { ui.setMaster(0, it) }, ui, Native.MAX_TRACKS * 2, Modifier.weight(1f).fillMaxWidth())
        Text(faderDb(pc[10]) + " dB", fontSize = 10.sp, color = Pal.text, modifier = Modifier.align(Alignment.CenterHorizontally))
        Btn("Stop All", false, Modifier.fillMaxWidth().height(22.dp)) { ui.stopAll() }
    }
}
