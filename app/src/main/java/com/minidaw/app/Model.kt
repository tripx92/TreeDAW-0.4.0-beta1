package com.minidaw.app

import android.content.ContentValues
import android.content.Context
import android.net.Uri
import android.os.Build
import android.provider.MediaStore
import androidx.compose.runtime.*
import androidx.compose.ui.graphics.Color
import kotlinx.coroutines.*
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min

/** Тёмная HUD-палитра (Sci-Fi): остаётся у панели анализаторов независимо от темы. */
object HPal {
    val bg = Color(0xFF090B10); val panel = Color(0xFF0E131B); val panel2 = Color(0xFF172130); val line = Color(0xFF1F4A5C)
    val text = Color(0xFFCDEBF2); val dim = Color(0xFF6C8794)
    val orange = Color(0xFF00F0FF); val green = Color(0xFF00FF88); val yellow = Color(0xFFFF9900); val blue = Color(0xFF3FA2FF); val red = Color(0xFFFF2A55)
}

/**
 * Палитра интерфейса с двумя темами. live = серая тема в стиле Ableton Live 11 (панели #8F8F8F/#AAAAAA, чёрный текст, яркие заголовки дорожек);
 * иначе Sci-Fi HUD. Имена полей прежние (orange = основной акцент), поэтому весь UI переключается без правок.
 */
object Pal {
    var live by mutableStateOf(true)
    private fun p(l: Long, d: Long) = Color(if (live) l else d)
    val frame get() = p(0xFF707070, 0xFF0E131B)       // верхняя панель / рамка окна
    val bg get() = p(0xFF8F8F8F, 0xFF090B10)          // пустые зоны (Drop Files Here)
    val panel get() = p(0xFFAAAAAA, 0xFF0E131B)       // слоты, микшер
    val panel2 get() = p(0xFFAAAAAA, 0xFF172130)
    val btn get() = p(0xFFD2D2D2, 0xFF172130)         // кнопки и выпадающие списки
    val field get() = p(0xFFDCDCDC, 0xFF090B10)       // поля значений (BPM, позиция)
    val line get() = p(0xFF6A6A6A, 0xFF1F4A5C)
    val text get() = p(0xFF000000, 0xFFCDEBF2)
    val dim get() = p(0xFF3E3E3E, 0xFF6C8794)
    val orange get() = p(0xFFFFAD00, 0xFF00F0FF)      // активная кнопка: янтарь Live / циан HUD
    val green get() = p(0xFF1CD651, 0xFF00FF88)
    val yellow get() = p(0xFFFFB200, 0xFFFF9900)      // активатор дорожки
    val blue get() = p(0xFF4FA3FF, 0xFF3FA2FF)        // solo
    val red get() = p(0xFFFF3B3B, 0xFFFF2A55)
    val retA get() = p(0xFF12D4A0, 0xFF18C9B0)
    val retB get() = p(0xFF87FF67, 0xFF5CF2E0)
    val master get() = p(0xFF1AFF30, 0xFF00F0FF)
    val trackColors = longArrayOf(0xFF18E9FF, 0xFF00BFAF, 0xFF8DC5FF, 0xFF5CFFE8, 0xFFD25CFF, 0xFFFF5C9A, 0xFFFF9A4D, 0xFFE6D84A, 0xFF7BE05A, 0xFF4DE0E0)
    fun trackColor(i: Int) = Color(trackColors[i % trackColors.size])
}

object Names {
    val quant = listOf("None", "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars", "8 Bars")
    val launchMode = listOf("Trigger", "Gate", "Toggle", "Repeat")
    val legato = listOf("From start", "Continue", "Synced")
    val clipEnv = listOf("Env: Off", "Env: Fade In", "Env: Fade Out", "Env: Duck", "Env: Tremolo", "Env: Gate")
    val actions = listOf("None", "Stop", "Again", "Previous", "Next", "First", "Last", "Any", "Other")
    val release = listOf("None", "Stop", "Return", "Next", "Previous")
    val warp = listOf("Off", "Re-Pitch", "Beats", "Tones", "Texture", "Complex")
    val inst = listOf("Analog Poly", "Hybrid", "Wave Morph", "FM Four", "Drum Kit", "Sampler", "Pluck")
    val fx = listOf("Filter", "Compressor", "EQ", "Saturator", "Bitcrush", "Chorus", "Phaser", "Flanger", "Delay", "Reverb", "Tremolo/Pan", "Gate", "Pump", "Utility", "Stutter", "Ring Mod", "Limiter")
    val modType = listOf("Off", "LFO", "Steps", "Env Follow", "Macro", "Velocity", "Clip Pos")
    val lfoShape = listOf("Sine", "Tri", "Saw", "Square", "S&H", "Smooth")
    val modTarget = listOf("Off", "Volume", "Pan", "Send A", "Send B", "Strip Cut", "FX Param", "Inst Param")
    val div = listOf("16", "8", "4", "2", "1", "1/2", "1/4", "1/8")
    val drumPads = listOf("Kick", "Kick 808", "Snare", "Snare 2", "Clap", "Rim", "Hat C", "Hat O", "Shaker", "Crash", "Tom L", "Tom M", "Tom H", "Cowbell", "Conga", "Zap")
    val instParams = listOf(
        listOf("Osc1 Shape", "Osc2 Shape", "Osc2 Mix", "Osc2 Detune", "Sub", "Unison", "Spread", "Cutoff", "Reso", "Env>Cut", "Attack", "Decay", "Sustain", "Release", "Shape Amt", "Volume"),
        listOf("Osc1 Shape", "Osc2 Shape", "Osc2 Mix", "Osc2 Detune", "Sub", "Unison", "Spread", "Cutoff", "Reso", "Env>Cut", "Attack", "Decay", "Sustain", "Release", "Shape Amt", "Volume"),
        listOf("Table A", "Table B", "Morph A>B", "B Detune", "Sub", "Unison", "Spread", "Cutoff", "Reso", "Env>Cut", "Attack", "Decay", "Sustain", "Release", "Twist", "Volume"),
        listOf("Algorithm", "Ratio 1", "Ratio 2", "Ratio 3", "Ratio 4", "Mod 2", "Mod 3", "Mod 4", "Feedback", "Attack", "Decay", "Sustain", "Release", "Mod Env", "Detune", "Volume"),
        listOf("Kick Tune", "Kick Decay", "Snare Tone", "Snare Decay", "Hat Decay", "Tom Tune", "Perc Tune", "Drive", "Volume"),
        listOf("Start", "Loop", "Tune", "Cutoff", "Reso", "Env>Cut", "Attack", "Decay", "Sustain", "Release", "Volume"),
        listOf("Bright", "Decay", "Pick Color", "Stereo", "Volume"))
    val fxParams = listOf(
        listOf("Cutoff", "Reso", "Mode", "LFO Amt", "LFO Rate", "Drive", "Mix"), listOf("Thresh", "Ratio", "Attack", "Release", "Makeup", "Mix"),
        listOf("Low", "Mid", "Mid Freq", "Mid Q", "High", "Low Cut"), listOf("Drive", "Type", "Tone", "Output", "Mix"),
        listOf("Bits", "Downsample", "Mix"), listOf("Rate", "Depth", "Delay", "Mix"), listOf("Rate", "Depth", "Feedback", "Center", "Mix"),
        listOf("Rate", "Depth", "Feedback", "Mix"), listOf("Time", "Feedback", "Tone", "PingPong", "Mix"), listOf("Size", "Damp", "Width", "Mix"),
        listOf("Rate", "Depth", "Mode", "Shape"), listOf("Thresh", "Release", "Floor"), listOf("Rate", "Depth", "Curve", "Offset"),
        listOf("Gain", "Width", "Pan", "Mono"), listOf("Grid", "Chance", "Interval", "Mix"), listOf("Freq", "Mix"), listOf("Gain", "Ceiling", "Release"))
}

/** Зеркало клипа (данные читаются из движка). Имя хранится только в UI. */
class ClipUi {
    var info by mutableStateOf(FloatArray(24))
    var name by mutableStateOf("")
    var code by mutableStateOf("")        // исходный текст Strudel-паттерна (если клип создан в CODE)
    var src by mutableStateOf("")         // uri исходного аудиофайла (для сохранения сессии)
    val markers = mutableStateListOf<Pair<Float, Float>>()   // Warp-маркеры: (доля клипа, доля исходника)
    val type get() = info[0].toInt()
    val lenBeats get() = info[1]; val srcBpm get() = info[2]; val frames get() = info[3].toInt(); val notes get() = info[5].toInt()
    val empty get() = type == 0
}
/** индексы параметров клипа в массиве getClipInfo */
val CLIP_IDX = mapOf(Native.C_GAIN to 6, Native.C_TRANSPOSE to 7, Native.C_LOOP to 17, Native.C_WARP to 8, Native.C_LEN to 1, Native.C_LMODE to 9,
    Native.C_LEGATO to 10, Native.C_LQ to 11, Native.C_ACTA to 12, Native.C_ACTB to 13, Native.C_CHANCE to 14, Native.C_REPEATS to 15,
    Native.C_RELEASE to 16, Native.C_START to 4, Native.C_REVERSE to 18, Native.C_BPM to 2, Native.C_DETUNE to 19, Native.C_ENV to 20, Native.C_ENVD to 21)

class TrackUi(val id: Int) {
    var name by mutableStateOf("Track")
    var color by mutableIntStateOf(0)
    var folded by mutableStateOf(false)
    var cfg by mutableStateOf(FloatArray(176))
    val clips = Array(Native.MAX_SCENES) { ClipUi() }
    var playing by mutableIntStateOf(-1)
    var queued by mutableIntStateOf(-1)
    var recFlags by mutableIntStateOf(0)
    var recSlot by mutableIntStateOf(-1)
    val type get() = cfg[1].toInt()
    val parent get() = cfg[2].toInt()
    val isGroup get() = type == 2
    val isInst get() = type == 1
    val armed get() = cfg[10] > 0.5f
    val instType get() = cfg[16].toInt()
    val colorC get() = Pal.trackColor(color)
}

class UiState(val ctx: Context) {
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main)
    val snap = FloatArray(Native.SNAP_SIZE)
    val meters = FloatArray(Native.MAX_TRACKS * 2 + 8)
    var tick by mutableIntStateOf(0)
    @set:JvmName("setBpmState") var bpm by mutableFloatStateOf(175f); var playing by mutableStateOf(false); var metro by mutableStateOf(false)

    var posText by mutableStateOf("1.1.1"); var cpu by mutableFloatStateOf(0f); var progress by mutableFloatStateOf(0f)
    var audioOk by mutableStateOf(true)
    val tracks = mutableStateListOf<TrackUi>()
    var sceneCount by mutableIntStateOf(8)
    var project by mutableStateOf(FloatArray(64))
    var selTrack by mutableIntStateOf(-1); var selScene by mutableIntStateOf(-1)
    var altMode by mutableStateOf(false)
    var showSends by mutableStateOf(true); var showMixer by mutableStateOf(true); var showXf by mutableStateOf(true); var showDetail by mutableStateOf(false)
    var detailTab by mutableIntStateOf(0)
    var editor by mutableStateOf<Pair<Int, Int>?>(null)
    var tab by mutableIntStateOf(0)
    val arr = ArrState()
    val hud = HudState()
    val browser = BrowserState()
    var showBrowser by mutableStateOf(false)
    val arrVs = androidx.compose.foundation.ScrollState(0)
    var hudOpen by mutableStateOf(false)
    var dialog by mutableStateOf<String?>(null)
    // тональность проекта: по умолчанию F minor; пианоролл подсвечивает гамму и (при Scale Lock) притягивает ноты к ней
    var keyRoot by mutableIntStateOf(5); var keyScale by mutableIntStateOf(1); var scaleLock by mutableStateOf(true)
    val scaleNames: List<String> by lazy { Native.theoryScales().split("\n") }
    var message by mutableStateOf<String?>(null)
    var busy by mutableStateOf(false)
    var pendingLoad: Pair<Int, Int>? = null
    private var lastRev = -1; private var lastStop = 0L; private val taps = ArrayList<Long>()
    val mainDispatch = Dispatchers.Main

    val selectedTrack get() = tracks.firstOrNull { it.id == selTrack }
    fun track(id: Int) = tracks.firstOrNull { it.id == id }
    fun children(id: Int) = tracks.filter { it.parent == id }
    fun visible(): List<TrackUi> {
        val out = ArrayList<TrackUi>()
        fun add(t: TrackUi) { out.add(t); if (t.isGroup && !t.folded) children(t.id).forEach { add(it) } }
        tracks.filter { it.parent < 0 || track(it.parent) == null }.forEach { add(it) }
        return out
    }

    var xruns by mutableIntStateOf(0)       // недогрузки аудиобуфера (глитчи); растёт - увеличьте нагрузку на CPU запас
    var scrubs by mutableIntStateOf(0)      // сколько раз защита выхода сбросила NaN/Inf
    private var healthTick = 0
    private var micOk = false
    private var micOn = false
    /** Микрофон/интерфейс открывается только когда нужен: есть аудио-дорожка с Arm или Monitor = In. */
    /** Приложение свернуто: Android всё равно отдаёт тишину фоновому микрофону, поэтому закрываем вход и открываем при возврате. */
    fun suspendInput() { micOn = false; Native.nativeSetInput(false) }
    fun resumeInput() = syncInput()

    fun syncInput() {
        val need = micOk && tracks.any { it.type == 0 && (it.armed || it.cfg[11].toInt() == 0) }
        if (need != micOn) { micOn = need; Native.nativeSetInput(need) }
    }

    fun start(micGranted: Boolean) {
        micOk = micGranted
        audioOk = Native.nativeStart(micGranted)
        Native.buildDemo()
        scope.launch { delay(450); syncAll(true) }
    }

    // ---------------- синхронизация с движком
    fun refreshTrack(t: TrackUi) { val a = FloatArray(176); if (Native.trackCfg(t.id, a)) t.cfg = a }
    fun refreshClips() { for (t in tracks) for (s in 0 until sceneCount) { val a = FloatArray(24); if (Native.getClipInfo(t.id, s, a)) { if (t.clips[s].info[0] != a[0] || !t.clips[s].info.contentEquals(a)) t.clips[s].info = a } } }
    fun syncAll(first: Boolean = false) {
        val pc = FloatArray(64); Native.projectCfg(pc); project = pc; bpm = pc[0]; metro = pc[18] > 0.5f
        if (first) sceneCount = max(5, pc[17].toInt())
        val demoNames = listOf("Drums", "Bass", "Lead", "Pad", "Arp", "Riser")
        for (id in 0 until Native.MAX_TRACKS) {
            val a = FloatArray(176)
            if (!Native.trackCfg(id, a) || a[0] < 0.5f) { tracks.removeAll { it.id == id }; continue }
            var t = track(id)
            if (t == null) {
                t = TrackUi(id); t.color = id; t.name = if (first && id < demoNames.size) demoNames[id] else defaultName(a[1].toInt(), id); tracks.add(t)
            }
            t.cfg = a
        }
        refreshClips()
        for (t in tracks) for (s in 0 until sceneCount) if (t.clips[s].name.isEmpty() && !t.clips[s].empty) t.clips[s].name = if (t.isInst) "MIDI ${s + 1}" else "Clip ${s + 1}"
        if (first && selTrack < 0) { selTrack = 0; selScene = 0 }
    }
    private fun defaultName(type: Int, id: Int) = when (type) { 2 -> "Group ${id + 1}"; 1 -> "${id + 1} MIDI"; else -> "${id + 1} Audio" }

    fun poll() {
        Native.snapshot(snap)
        val b = snap[0]
        val bar = floor(b / 4f).toInt() + 1; val bt = floor(b).toInt() % 4 + 1; val sx = floor((b - floor(b)) * 4f).toInt() + 1
        val txt = "$bar.$bt.$sx"; if (txt != posText) posText = txt
        if (playing != (snap[2] > 0.5f)) playing = snap[2] > 0.5f
        cpu = snap[12]; progress = snap[11]
        if (++healthTick >= 30) {          // ~1 раз в секунду
            healthTick = 0
            val x = Native.nativeXRuns(); if (x != xruns) xruns = x
            val sc = Native.nativeScrubs(); if (sc != scrubs) { scrubs = sc; if (sc > 0) message = "Audio safety: invalid samples were cleaned ($sc)" }
            Native.nativeCheckInput()      // потерянный вход (отключили гарнитуру) переоткрывается
        }
        val rev = snap[10].toInt()
        if (rev != lastRev) { lastRev = rev; if (tracks.isNotEmpty()) { refreshClips(); fixNames(); armBuffers() } }
        for (t in tracks) {
            val p = Native.SNAP_HDR + t.id * Native.SNAP_TRK
            val pl = snap[p + 2].toInt(); if (t.playing != pl) t.playing = pl
            val q = snap[p + 3].toInt(); if (t.queued != q) t.queued = q
            val rf = snap[p + 5].toInt(); if (t.recFlags != rf) t.recFlags = rf
            val rs = snap[p + 6].toInt(); if (t.recSlot != rs) t.recSlot = rs
            meters[t.id * 2] = max(snap[p], meters[t.id * 2] * 0.86f); meters[t.id * 2 + 1] = max(snap[p + 1], meters[t.id * 2 + 1] * 0.86f)
        }
        val m = Native.MAX_TRACKS * 2
        for (i in 0 until 6) meters[m + i] = max(snap[4 + i], meters[m + i] * 0.86f)
        tick++
    }
    private fun fixNames() { for (t in tracks) for (s in 0 until sceneCount) if (t.clips[s].name.isEmpty() && !t.clips[s].empty) t.clips[s].name = if (t.isInst) "MIDI ${s + 1}" else "Clip ${s + 1}" }
    private fun armBuffers() { for (t in tracks) if (t.armed && t.type == 0 && (t.recFlags / 10) % 2 == 0) Native.armBuffer(t.id) }

    // ---------------- транспорт
    fun togglePlay() { if (playing) Native.c(Native.OP_STOP, 0) else Native.c(Native.OP_PLAY) }
    fun stop() { val now = System.currentTimeMillis(); Native.c(Native.OP_STOP, if (now - lastStop < 450) 1 else 0); lastStop = now }
    fun setBpm(v: Float) { bpm = v.coerceIn(60f, 200f); Native.c(Native.OP_BPM, f1 = bpm) }
    fun tap() {
        val now = System.currentTimeMillis()
        if (taps.isNotEmpty() && now - taps.last() > 2500) taps.clear()
        taps.add(now); while (taps.size > 5) taps.removeAt(0)
        if (taps.size >= 2) { val iv = (taps.last() - taps.first()).toFloat() / (taps.size - 1); setBpm(60000f / iv) }
    }
    fun setQuant(q: Int) { Native.c(Native.OP_GLOBALQ, q); project = project.copyOf().also { it[1] = q.toFloat() } }
    fun toggleMetro() { metro = !metro; Native.c(Native.OP_METRO, if (metro) 1 else 0) }

    // ---------------- запуск клипов
    private fun flags(rec: Boolean = false) = (if (altMode) 1 else 0) or (if (rec) 2 else 0)
    fun press(t: TrackUi, s: Int) {
        selTrack = t.id; selScene = s
        if (t.isGroup) { launchGroupSlot(t, s, true); return }
        Native.c(Native.OP_LAUNCH, t.id, s, flags(t.isInst && t.armed))
    }
    fun release(t: TrackUi, s: Int) { if (t.isGroup) launchGroupSlot(t, s, false) else Native.c(Native.OP_RELEASE, t.id, s) }
    private fun launchGroupSlot(g: TrackUi, s: Int, down: Boolean) {
        for (c in children(g.id)) { if (c.isGroup) launchGroupSlot(c, s, down) else if (down) Native.c(Native.OP_LAUNCH, c.id, s, flags()) else Native.c(Native.OP_RELEASE, c.id, s) }
    }
    fun launchScene(s: Int) { selScene = s; Native.c(Native.OP_LAUNCH_SCENE, s, 0) }
    fun stopAll() = Native.c(Native.OP_STOP_ALL)
    fun stopTrack(t: TrackUi) { if (t.isGroup) children(t.id).forEach { stopTrack(it) } else Native.c(Native.OP_STOP_TRACK, t.id) }

    // ---------------- параметры
    fun setTrack(t: TrackUi, p: Int, v: Float) {
        Native.trk(t.id, p, v); if (p <= 3) arrRecordAuto(t.id, p, v)
        val idx = intArrayOf(3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 2, 1)[p]
        t.cfg = t.cfg.copyOf().also { it[idx] = v }
        if (p == Native.T_ARM && v > 0.5f && t.type == 0) Native.armBuffer(t.id)
        if (p == Native.T_ARM || p == Native.T_MON) syncInput()
    }
    fun setClip(t: TrackUi, s: Int, p: Int, v: Float) {
        Native.clip(t.id, s, p, v)
        val i = CLIP_IDX[p] ?: return
        t.clips[s].info = t.clips[s].info.copyOf().also { it[i] = v }
    }
    fun setInst(t: TrackUi, i: Int, v: Float) { Native.c(Native.OP_INST_SET, t.id, i, 0, v); t.cfg = t.cfg.copyOf().also { it[25 + i] = v } }
    fun setInstType(t: TrackUi, type: Int) { Native.setInstrument(t.id, type); scope.launch { delay(60); refreshTrack(t) } }
    fun setFxType(t: TrackUi, slot: Int, type: Int) { Native.setEffect(t.id, slot, type); scope.launch { delay(60); refreshTrack(t) } }
    fun setFx(t: TrackUi, slot: Int, i: Int, v: Float) { Native.c(Native.OP_FX_SET, t.id, slot, i, v); t.cfg = t.cfg.copyOf().also { it[41 + slot * 8 + i] = v } }
    fun bypassFx(t: TrackUi, slot: Int, on: Boolean) { Native.c(Native.OP_FX_BYPASS, t.id, slot, if (on) 0 else 1); t.cfg = t.cfg.copyOf().also { it[21 + slot] = if (on) 1f else 0f } }
    fun setMod(t: TrackUi, slot: Int, param: Int, v: Float) {
        Native.c(Native.OP_MOD_SET, t.id, slot, param, v)
        val i = when (param) { 0 -> 0; 1 -> 1; 2 -> 2; 3 -> 3; 4 -> 4; else -> 5 + (param - 10) }
        t.cfg = t.cfg.copyOf().also { it[80 + slot * 13 + i] = v }
    }
    fun setRoute(t: TrackUi, r: Int, src: Int, tgt: Int, slot: Int, param: Int, amount: Float) {
        Native.c(Native.OP_ROUTE_SET, t.id, r, src or (tgt shl 2) or (slot shl 5) or (param shl 7), amount)
        t.cfg = t.cfg.copyOf().also { val q = 132 + r * 5; it[q] = src.toFloat(); it[q + 1] = tgt.toFloat(); it[q + 2] = slot.toFloat(); it[q + 3] = param.toFloat(); it[q + 4] = amount }
    }
    fun clearRoute(t: TrackUi, r: Int) { Native.c(Native.OP_ROUTE_CLEAR, t.id, r); t.cfg = t.cfg.copyOf().also { val q = 132 + r * 5; for (k in 0..4) it[q + k] = 0f } }
    fun setRet(r: Int, p: Int, v: Float) { Native.c(Native.OP_RET_SET, r, p, 0, v); project = project.copyOf().also { it[if (p == 0) 2 + r else 4 + r * 3 + (p - 1)] = v } }
    fun setMaster(p: Int, v: Float) {
        Native.c(Native.OP_MASTER_SET, 0, p, 0, v)
        val i = when (p) { 0 -> 10; 1 -> 11; 2 -> 13; 3 -> 14; 4 -> 12; 5 -> 15; else -> 16 }
        project = project.copyOf().also { it[i] = v }
    }
    fun setSceneBpm(s: Int, v: Float) { Native.c(Native.OP_SCENE_BPM, s, 0, 0, v); if (s < 32) project = project.copyOf().also { it[20 + s] = v } }

    // ---------------- треки и группы
    fun addTrack(type: Int, parent: Int = -1): TrackUi? {
        val used = tracks.map { it.id }.toSet(); val id = (0 until Native.MAX_TRACKS).firstOrNull { it !in used } ?: run { message = "Maximum 128 tracks"; return null }
        Native.c(Native.OP_TRK_CREATE, id, type, parent)
        if (type == 1) Native.setInstrument(id, 0)
        val t = TrackUi(id); t.color = tracks.size + 1
        t.name = when (type) { 2 -> "Group ${id + 1}"; 1 -> "${id + 1} MIDI"; else -> "${id + 1} Audio" }
        val a = FloatArray(176); a[0] = 1f; a[1] = type.toFloat(); a[2] = parent.toFloat(); a[3] = 0.85f; a[7] = 1f; a[9] = 1f; a[11] = 1f; a[16] = if (type == 1) 0f else -1f
        for (i in 17..20) a[i] = -1f; for (i in 21..24) a[i] = 1f; a[13] = 0.6f; a[14] = 0.2f
        t.cfg = a; tracks.add(t)
        scope.launch { delay(120); refreshTrack(t) }
        return t
    }
    fun deleteTrack(t: TrackUi) {
        for (c in children(t.id)) { Native.trk(c.id, Native.T_PARENT, -1f); c.cfg = c.cfg.copyOf().also { it[2] = -1f } }
        Native.c(Native.OP_TRK_DELETE, t.id); tracks.remove(t); if (selTrack == t.id) selTrack = -1
    }
    fun groupInto(t: TrackUi, g: TrackUi?) {
        val gid = g?.id ?: -1
        if (g != null && (g.id == t.id)) return
        Native.trk(t.id, Native.T_PARENT, gid.toFloat()); t.cfg = t.cfg.copyOf().also { it[2] = gid.toFloat() }
    }
    fun groupNew(t: TrackUi) { val g = addTrack(2, -1) ?: return; g.color = t.color; scope.launch { delay(150); groupInto(t, g) } }

    // ---------------- клипы
    fun requestLoad(t: TrackUi, s: Int) { pendingLoad = t.id to s; dialog = "pick" }
    fun loadAudio(tid: Int, s: Int, uri: Uri) {
        busy = true
        scope.launch {
            val d = withContext(Dispatchers.IO) { AudioDecoder.decode(ctx, uri) }
            if (d == null) message = "Cannot decode file"
            else {
                val ok = withContext(Dispatchers.Default) { Native.setClipAudio(tid, s, d.data, d.frames, d.channels, d.rate, 0f) }
                track(tid)?.clips?.get(s)?.let { it.name = d.name; it.src = uri.toString() }
                if (!ok) message = "Empty file"
            }
            busy = false
        }
    }
    fun loadInstSample(tid: Int, uri: Uri, root: Int = 60) {
        busy = true
        scope.launch {
            val d = withContext(Dispatchers.IO) { AudioDecoder.decode(ctx, uri, 30) }
            if (d != null) withContext(Dispatchers.Default) { Native.setInstrumentSample(tid, d.data, d.frames, d.channels, d.rate, root) } else message = "Cannot decode file"
            busy = false
        }
    }
    fun newMidiClip(t: TrackUi, s: Int, bars: Int = 4) { Native.setClipNotes(t.id, s, FloatArray(0), 0, bars * 4f); t.clips[s].name = "MIDI ${s + 1}" }
    fun pushMarkers(t: TrackUi, s: Int) {
        val m = t.clips[s].markers.sortedBy { it.first }.take(16)
        for ((i, p) in m.withIndex()) Native.c(Native.OP_WARP_MK, t.id, s, i, p.first, p.second)
        Native.c(Native.OP_WARP_MK, t.id, s, 255, m.size.toFloat())
    }
    fun deleteClip(t: TrackUi, s: Int) { Native.c(Native.OP_CLIP_CLEAR, t.id, s); t.clips[s].info = FloatArray(24); t.clips[s].name = ""; t.clips[s].code = ""; t.clips[s].src = "" }
    fun duplicateClip(t: TrackUi, s: Int) {
        val ns = if (s + 1 >= sceneCount) { sceneCount++; s + 1 } else s + 1
        Native.duplicateClip(t.id, s, t.id, ns); t.clips[ns].name = t.clips[s].name
    }
    fun captureScene() { Native.captureScene(sceneCount); sceneCount = min(Native.MAX_SCENES, sceneCount + 1) }
    fun addScene() { if (sceneCount < Native.MAX_SCENES) sceneCount++ }

    // ---------------- экспорт и bounce
    private fun safe(n: String) = n.replace(Regex("[^A-Za-z0-9._ -]"), "_")
    suspend fun exportFile(name: String, bits: Int, source: Int, srcTrack: Int, startScene: Int, beats: Double, tail: Double, pre: Boolean, ign: Boolean, dither: Boolean, norm: Boolean): Int = withContext(Dispatchers.IO) {
        val r = ctx.contentResolver
        val cv = ContentValues().apply {
            put(MediaStore.Audio.Media.DISPLAY_NAME, safe(name) + ".wav"); put(MediaStore.Audio.Media.MIME_TYPE, "audio/wav")
            if (Build.VERSION.SDK_INT >= 29) { put(MediaStore.Audio.Media.RELATIVE_PATH, "Music/MiniDAW"); put(MediaStore.Audio.Media.IS_PENDING, 1) }
        }
        val uri = r.insert(MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, cv) ?: return@withContext -1
        val pfd = r.openFileDescriptor(uri, "rw") ?: return@withContext -1
        val fd = pfd.detachFd()
        val res = Native.exportToFd(fd, source, srcTrack, startScene, beats, tail, pre, ign, bits, dither, norm)
        if (Build.VERSION.SDK_INT >= 29) { val u = ContentValues().apply { put(MediaStore.Audio.Media.IS_PENDING, 0) }; r.update(uri, u, null, null) }
        if (res < 0) r.delete(uri, null, null)
        res
    }
    suspend fun bounce(source: Int, srcTrack: Int, startScene: Int, beats: Double, tail: Double, pre: Boolean, dstTrack: Int, dstSlot: Int): Int =
        withContext(Dispatchers.Default) { Native.bounce(source, srcTrack, startScene, beats, tail, pre, dstTrack, dstSlot) }
    /** Bounce клипа (или всей группы) в новый аудио-трек, сцена та же. */
    fun bounceToNewTrack(src: TrackUi, scene: Int) {
        val clipLen = if (src.isGroup) children(src.id).maxOfOrNull { c -> c.clips[scene].lenBeats } ?: 0f else src.clips[scene].lenBeats
        if (clipLen <= 0f) { message = "Nothing to bounce on this scene"; return }
        val dst = addTrack(0, -1) ?: return
        dst.name = src.name + " (bounce)"; dst.color = src.color
        busy = true
        scope.launch {
            delay(200)
            val r = bounce(1, src.id, scene, clipLen.toDouble(), 0.0, true, dst.id, scene)
            if (r < 0) message = "Bounce failed" else dst.clips[scene].name = src.name + " bounce"
            busy = false
        }
    }
    fun bounceInPlace(t: TrackUi, scene: Int) {
        val len = t.clips[scene].lenBeats; if (len <= 0f) return
        busy = true
        scope.launch {
            val r = bounce(1, t.id, scene, len.toDouble(), 0.0, true, t.id, scene)
            if (r < 0) message = "Bounce failed"
            else { for (sl in 0 until 4) if (t.cfg[17 + sl] >= 0f) bypassFx(t, sl, false); setTrack(t, Native.T_STRIP, 0f); setTrack(t, Native.T_DRIVE, 0f) }
            busy = false
        }
    }
}
