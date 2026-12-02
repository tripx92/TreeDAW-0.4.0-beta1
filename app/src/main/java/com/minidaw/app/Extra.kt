package com.minidaw.app

import androidx.compose.runtime.*
import kotlinx.coroutines.*
import org.json.JSONArray
import org.json.JSONObject
import kotlin.math.abs
import kotlin.math.ln
import kotlin.math.max
import kotlin.math.min

// ===================================================================== Arrangement (состояние UI)
class Place(val track: Int, val scene: Int, start: Float, len: Float) {
    var start by mutableFloatStateOf(start)
    var len by mutableFloatStateOf(len)
}
class AutoPt(val beat: Float, val v: Float)
class Lane(val track: Int, val param: Int) { val pts = mutableStateListOf<AutoPt>() }   // param: 0 vol, 1 pan, 2 sendA, 3 sendB, 4 cutoff

class ArrState {
    val places = mutableStateListOf<Place>()
    val lanes = mutableStateListOf<Lane>()
    var zoom by mutableFloatStateOf(22f)            // dp на долю
    var on by mutableStateOf(false)                  // воспроизведение с таймлайна
    var recording by mutableStateOf(false)           // Global Record
    var selStart by mutableFloatStateOf(0f); var selEnd by mutableFloatStateOf(16f)   // диапазон экспорта (доли)
    var laneParam by mutableIntStateOf(0)
    var snap by mutableFloatStateOf(1f)              // шаг привязки (доли)
    val open = HashMap<Int, Pair<Int, Float>>()      // трек -> (сцена, начало) для записи
    fun lane(track: Int, param: Int): Lane = lanes.firstOrNull { it.track == track && it.param == param } ?: Lane(track, param).also { lanes.add(it) }
    fun end(): Float = max(32f, (places.maxOfOrNull { it.start + it.len } ?: 0f) + 16f)
}

fun UiState.arrPush() {
    val p = FloatArray(arr.places.size * 4)
    arr.places.forEachIndexed { i, q -> p[i * 4] = q.track.toFloat(); p[i * 4 + 1] = q.scene.toFloat(); p[i * 4 + 2] = q.start; p[i * 4 + 3] = q.len }
    val l = ArrayList<Float>()
    for (ln in arr.lanes) { if (ln.pts.isEmpty()) continue; l.add(ln.track.toFloat()); l.add(ln.param.toFloat()); l.add(ln.pts.size.toFloat()); for (pt in ln.pts.sortedBy { it.beat }.take(64)) { l.add(pt.beat); l.add(pt.v) } }
    Native.arrPut(p, arr.places.size, l.toFloatArray(), l.size)
}
fun UiState.arrSetOn(v: Boolean) { arr.on = v; if (v) { arr.recording = false; Native.c(Native.OP_ARR_REC, 0); arrPush() }; Native.c(Native.OP_ARR_ON, if (v) 1 else 0) }
fun UiState.arrSetRecord(v: Boolean) {
    if (v) { arr.on = false; Native.c(Native.OP_ARR_ON, 0); arr.recording = true; Native.c(Native.OP_ARR_REC, 1); if (!playing) Native.c(Native.OP_PLAY) }
    else { arr.recording = false; Native.c(Native.OP_ARR_REC, 0); arrCloseAll(snap[0]); arrPush() }
}
private fun UiState.arrCloseAll(beat: Float) {
    for ((t, o) in arr.open.toList()) if (beat - o.second > 0.05f) arr.places.add(Place(t, o.first, o.second, beat - o.second))
    arr.open.clear()
}
/** Вызывается из цикла опроса: забирает события Global Record из движка (метки времени ставит аудио-поток). */
fun UiState.arrPollEvents() {
    if (!arr.recording) return
    val ev = FloatArray(96); val n = Native.arrPoll(ev)
    for (i in 0 until n) {
        val t = ev[i * 3].toInt(); val sl = ev[i * 3 + 1].toInt(); val b = ev[i * 3 + 2]
        arr.open.remove(t)?.let { if (b - it.second > 0.05f) arr.places.add(Place(t, it.first, it.second, b - it.second)) }
        if (sl >= 0) arr.open[t] = sl to b
    }
}
fun UiState.arrRecordAuto(trackId: Int, param: Int, v: Float) {
    if (!arr.recording || !playing || param > 3) return
    val ln = arr.lane(trackId, param); val b = snap[0]
    val last = ln.pts.lastOrNull(); if (last != null && abs(last.beat - b) < 0.12f) ln.pts[ln.pts.size - 1] = AutoPt(b, v) else if (ln.pts.size < 64) ln.pts.add(AutoPt(b, v))
}
fun UiState.arrAddClip(t: TrackUi, scene: Int, at: Float) {
    val len = t.clips[scene].lenBeats; if (len <= 0f) return
    arr.places.add(Place(t.id, scene, at, len)); arrPush()
}
fun UiState.arrSeek(beat: Float) { Native.c(Native.OP_SEEK, 0, 0, 0, max(0f, beat)); if (arr.on) arrPush() }

// ===================================================================== Strudel
class StrudelResult(val error: String, val lenBeats: Float, val notes: FloatArray, val count: Int, val spans: IntArray, val hdr: FloatArray)

fun strudelCompile(code: String): StrudelResult {
    val out = FloatArray(16 + 2048 + 1024)
    val err = Native.strudelCompile(code, out)
    val cnt = out[11].toInt().coerceIn(0, 512)
    val spans = IntArray(cnt * 2) { out[16 + 2048 + it].toInt() }
    return StrudelResult(err, out[1], out.copyOfRange(16, 16 + cnt * 4), cnt, spans, out.copyOfRange(0, 16))
}
private fun cutNorm(hz: Float) = (ln(hz.coerceIn(20f, 20000f) / 20f) / ln(1000f)).coerceIn(0f, 1f)

/** Компилирует Strudel-код и кладёт результат в слот как MIDI-клип. Возвращает текст ошибки или "". */
fun UiState.runStrudel(t: TrackUi, s: Int, code: String): String {
    if (!t.isInst) return "Strudel works on MIDI tracks (use +MIDI)"
    val r = strudelCompile(code); if (r.error.isNotEmpty()) return r.error
    val voice = r.hdr[2].toInt()
    if (voice >= 0 && t.instType != voice) setInstType(t, voice)
    else if (voice < 0 && t.instType < 0) setInstType(t, 0)
    Native.setClipNotes(t.id, s, r.notes, r.count, r.lenBeats)
    val c = t.clips[s]
    // Strudel-паттерн привязан к глобальной фазе такта: новый код-клип стартует в режиме Synced, чтобы перезапуск не сбивал сетку других дорожек
    if (c.code.isEmpty()) setClip(t, s, Native.C_LEGATO, 2f)
    c.code = code; if (c.name.isEmpty() || c.name.startsWith("MIDI") || c.name.startsWith("Strudel")) c.name = "Strudel ${s + 1}"
    scope.launch { delay(80); val a = FloatArray(24); if (Native.getClipInfo(t.id, s, a)) c.info = a }
    val lpf = r.hdr[4]; val hpf = r.hdr[5]
    if (r.hdr[6] > 0.5f) {   // lpf(sine.range(a,b)) -> LFO (слот 0) на срез канального фильтра
        val lo = r.hdr[7].coerceAtLeast(20f); val hi = r.hdr[8].coerceAtLeast(lo + 1f)
        setTrack(t, Native.T_STRIP, 1f); setTrack(t, Native.T_CUT, cutNorm(Math.sqrt((lo * hi).toDouble()).toFloat()))
        val beats = (r.hdr[9] * 4f).coerceIn(0.125f, 16f); val tbl = floatArrayOf(16f, 8f, 4f, 2f, 1f, 0.5f, 0.25f, 0.125f)
        var bi = 0; for (i in tbl.indices) if (abs(tbl[i] - beats) < abs(tbl[bi] - beats)) bi = i
        setMod(t, 0, 0, 1f); setMod(t, 0, 1, bi / 7f); setMod(t, 0, 2, r.hdr[10]); setMod(t, 0, 3, 1f)
        setRoute(t, 0, 0, 5, 0, 0, ((cutNorm(hi) - cutNorm(lo)) / 2f).coerceIn(0f, 1f))
    } else if (lpf > 0f) { clearRoute(t, 0); setTrack(t, Native.T_STRIP, 1f); setTrack(t, Native.T_CUT, cutNorm(lpf)) }
    else if (hpf > 0f) { clearRoute(t, 0); setTrack(t, Native.T_STRIP, 2f); setTrack(t, Native.T_CUT, cutNorm(hpf)) }
    return ""
}

// ===================================================================== Split Stems
fun UiState.splitStems(src: TrackUi, scene: Int) {
    val clip = src.clips[scene]; if (clip.type != 1) { message = "Select an audio clip first"; return }
    val names = listOf("Drums", "Bass", "Vocals", "Other"); val dst = ArrayList<TrackUi>()
    for (n in names) { val t = addTrack(0, src.parent) ?: return; t.name = "${src.name} $n"; t.color = src.color + dst.size + 1; dst.add(t) }
    val info = clip.info.copyOf(); busy = true
    scope.launch {
        delay(250)
        val ok = withContext(Dispatchers.Default) { Native.splitStems(src.id, scene, IntArray(4) { dst[it].id }) }
        if (!ok) message = "Split failed" else {
            delay(250)
            for (t in dst) {   // тот же Warp / темп / длина, что у исходника
                for (p in intArrayOf(Native.C_WARP, Native.C_BPM, Native.C_LEN, Native.C_LOOP)) { val i = CLIP_IDX[p] ?: continue; setClip(t, scene, p, info[i]) }
                t.clips[scene].name = t.name
            }
        }
        busy = false
    }
}

// ===================================================================== JSON-сессия
private val voiceNames = Names.inst
fun UiState.sessionToJson(): String {
    val root = JSONObject(); root.put("format", "treedaw-1"); root.put("bpm", bpm.toDouble()); root.put("quant", project[1].toInt()); root.put("scenes", sceneCount); root.put("keyRoot", keyRoot); root.put("keyScale", keyScale); root.put("scaleLock", scaleLock)
    val tr = JSONArray()
    for (t in tracks) {
        val o = JSONObject(); val c = t.cfg
        o.put("id", t.id); o.put("name", t.name); o.put("kind", when (t.type) { 2 -> "group"; 1 -> "midi"; else -> "audio" }); o.put("parent", t.parent)
        o.put("voice", if (t.isInst) voiceNames.getOrElse(t.instType) { "Analog Poly" } else "")
        o.put("gain", c[3].toDouble()); o.put("pan", c[4].toDouble()); o.put("mute", c[7] < 0.5f); o.put("solo", c[8] > 0.5f)
        o.put("send", c[5].toDouble()); o.put("sendB", c[6].toDouble()); o.put("xf", c[9].toInt()); o.put("color", t.color)
        val clips = JSONArray()
        for (s in 0 until sceneCount) {
            val k = t.clips[s]; if (k.empty) continue; val i = k.info
            val co = JSONObject(); co.put("scene", s); co.put("name", k.name); co.put("len", i[1].toDouble())
            co.put("type", if (k.code.isNotEmpty()) "strudel" else if (k.type == 2) "midi" else "audio")
            co.put("gain", i[6].toDouble()); co.put("transpose", i[7].toDouble()); co.put("warp", i[8].toInt()); co.put("launch", i[9].toInt())
            co.put("action", i[12].toInt()); co.put("actionB", i[13].toInt()); co.put("chance", i[14].toInt()); co.put("repeats", i[15].toInt())
            co.put("legato", i[10].toInt()); co.put("launchQ", i[11].toInt()); co.put("release", i[16].toInt()); co.put("loop", i[17].toInt()); co.put("reverse", i[18].toInt())
            co.put("detune", i[19].toDouble()); co.put("start", i[4].toDouble()); co.put("env", i[20].toInt()); co.put("envDepth", i[21].toDouble())
            if (k.code.isNotEmpty()) co.put("code", k.code)
            if (k.type == 1) { co.put("src", k.src); co.put("srcBpm", i[2].toDouble()) }
            if (k.type == 2 && k.code.isEmpty()) {
                val buf = FloatArray(512 * 4); val n = Native.getNotes(t.id, s, buf); val na = JSONArray()
                for (j in 0 until n) na.put(JSONArray().put(buf[j * 4].toDouble()).put(buf[j * 4 + 1].toDouble()).put(buf[j * 4 + 2].toInt()).put(buf[j * 4 + 3].toInt()))
                co.put("notes", na)
            }
            clips.put(co)
        }
        o.put("clips", clips); tr.put(o)
    }
    root.put("tracks", tr)
    val ar = JSONArray(); for (p in arr.places) ar.put(JSONArray().put(p.track).put(p.scene).put(p.start.toDouble()).put(p.len.toDouble()))
    root.put("arrangement", ar)
    return root.toString(1)
}

fun UiState.loadSessionJson(text: String) {
    val root = try { JSONObject(text) } catch (e: Exception) { message = "Bad session file"; return }
    Native.c(Native.OP_STOP, 1)
    for (t in tracks.toList()) Native.c(Native.OP_TRK_DELETE, t.id)
    tracks.clear(); arr.places.clear(); arr.lanes.clear(); selTrack = -1
    scope.launch {
        delay(120)
        setBpm(root.optDouble("bpm", 120.0).toFloat()); setQuant(root.optInt("quant", 5)); sceneCount = max(5, root.optInt("scenes", 8)).coerceAtMost(Native.MAX_SCENES)
        keyRoot = root.optInt("keyRoot", 5).coerceIn(0, 11); keyScale = root.optInt("keyScale", 1).coerceIn(0, 12); scaleLock = root.optBoolean("scaleLock", true)
        val ta = root.optJSONArray("tracks") ?: JSONArray()
        val list = (0 until ta.length()).map { ta.getJSONObject(it) }.sortedBy { if (it.optString("kind") == "group") 0 else 1 }
        val idMap = HashMap<Int, Int>()
        for (o in list) {
            val kind = o.optString("kind", "audio"); val type = when (kind) { "group" -> 2; "midi" -> 1; else -> 0 }
            val par = idMap[o.optInt("parent", -1)] ?: -1
            val t = addTrack(type, par) ?: break; idMap[o.optInt("id", t.id)] = t.id
            t.name = o.optString("name", t.name); t.color = o.optInt("color", t.color)
            if (type == 1) { val v = o.opt("voice"); val vi = if (v is Number) v.toInt() else voiceNames.indexOf(v?.toString() ?: ""); setInstType(t, if (vi >= 0) vi else 0) }
            setTrack(t, Native.T_VOL, o.optDouble("gain", 0.85).toFloat()); setTrack(t, Native.T_PAN, o.optDouble("pan", 0.0).toFloat())
            setTrack(t, Native.T_ACTIVE, if (o.optBoolean("mute", false)) 0f else 1f); setTrack(t, Native.T_SOLO, if (o.optBoolean("solo", false)) 1f else 0f)
            setTrack(t, Native.T_SENDA, o.optDouble("send", 0.0).toFloat()); setTrack(t, Native.T_SENDB, o.optDouble("sendB", 0.0).toFloat()); setTrack(t, Native.T_XF, o.optInt("xf", 1).toFloat())
            delay(60)
            val ca = o.optJSONArray("clips") ?: JSONArray()
            for (j in 0 until ca.length()) {
                val co = ca.getJSONObject(j); val s = co.optInt("scene", -1); if (s < 0 || s >= Native.MAX_SCENES) continue
                when (co.optString("type")) {
                    "strudel" -> runStrudel(t, s, co.optString("code"))
                    "midi" -> {
                        val na = co.optJSONArray("notes") ?: JSONArray(); val d = FloatArray(na.length() * 4)
                        for (k in 0 until na.length()) { val n = na.getJSONArray(k); for (q in 0..3) d[k * 4 + q] = n.getDouble(q).toFloat() }
                        Native.setClipNotes(t.id, s, d, na.length(), co.optDouble("len", 4.0).toFloat()); t.clips[s].name = co.optString("name", "MIDI")
                    }
                    "audio" -> { val u = co.optString("src"); if (u.isNotEmpty()) loadAudio(t.id, s, android.net.Uri.parse(u)) }
                }
                delay(40)
                for ((p, key) in listOf(Native.C_GAIN to "gain", Native.C_TRANSPOSE to "transpose", Native.C_WARP to "warp", Native.C_LMODE to "launch", Native.C_ACTA to "action", Native.C_ACTB to "actionB", Native.C_CHANCE to "chance", Native.C_REPEATS to "repeats",
                    Native.C_LEGATO to "legato", Native.C_LQ to "launchQ", Native.C_RELEASE to "release", Native.C_LOOP to "loop", Native.C_REVERSE to "reverse",
                    Native.C_DETUNE to "detune", Native.C_START to "start", Native.C_ENV to "env", Native.C_ENVD to "envDepth"))
                    if (co.has(key)) setClip(t, s, p, co.optDouble(key).toFloat())
                t.clips[s].name = co.optString("name", t.clips[s].name)
            }
        }
        val ar = root.optJSONArray("arrangement")
        if (ar != null) for (i in 0 until ar.length()) { val p = ar.getJSONArray(i); val tid = idMap[p.getInt(0)] ?: continue; arr.places.add(Place(tid, p.getInt(1), p.getDouble(2).toFloat(), p.getDouble(3).toFloat())) }
        delay(200); syncAll(false); arrPush()
    }
}


// ------------------------------------------------------------------ История версий: автосохранение сессии (идея "version history" из списка возможностей Nota; код собственный)
private const val HISTORY_KEEP = 10
private fun historyDir(ui: UiState) = java.io.File(ui.ctx.filesDir, "history").apply { mkdirs() }

/** Сохраняет снимок сессии (только параметры, без аудио) и оставляет последние [HISTORY_KEEP]. Вызывается при уходе приложения в фон. */
fun UiState.autosave() {
    runCatching {
        val d = historyDir(this)
        val name = "session_" + java.text.SimpleDateFormat("yyyyMMdd_HHmmss", java.util.Locale.US).format(java.util.Date()) + ".json"
        java.io.File(d, name).writeText(sessionToJson())
        d.listFiles { f -> f.name.startsWith("session_") }?.sortedByDescending { it.name }?.drop(HISTORY_KEEP)?.forEach { it.delete() }
    }
}

/** Последние версии, новые первыми: пара (подпись "dd.MM HH:mm", файл). */
fun UiState.historyList(): List<Pair<String, java.io.File>> = runCatching {
    historyDir(this).listFiles { f -> f.name.startsWith("session_") }?.sortedByDescending { it.name }?.take(HISTORY_KEEP)?.map { f ->
        val n = f.name.removePrefix("session_").removeSuffix(".json")   // yyyyMMdd_HHmmss
        (n.substring(6, 8) + "." + n.substring(4, 6) + " " + n.substring(9, 11) + ":" + n.substring(11, 13)) to f
    } ?: emptyList()
}.getOrDefault(emptyList())

fun UiState.restoreVersion(f: java.io.File) { runCatching { loadSessionJson(f.readText()) }.onFailure { message = "Cannot restore: ${it.message}" } }
