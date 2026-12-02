package com.minidaw.app

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.launch

class MainActivity : ComponentActivity() {
    private lateinit var ui: UiState
    private var started = false

    private fun startEngine(mic: Boolean) { if (!started) { started = true; ui.start(mic) } }

    private val perms = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { r -> startEngine(r[Manifest.permission.RECORD_AUDIO] == true) }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        ui = UiState(applicationContext)
        val need = ArrayList<String>().apply {
            add(Manifest.permission.RECORD_AUDIO)
            if (Build.VERSION.SDK_INT >= 33) add(Manifest.permission.READ_MEDIA_AUDIO) else add(Manifest.permission.READ_EXTERNAL_STORAGE)
        }.filter { checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }
        if (need.isEmpty()) startEngine(true) else perms.launch(need.toTypedArray())
        installCrashLog()
        requestFocus()
        setContent { TreeTheme { Root(ui) } }
    }

    /** Kotlin-исключения пишутся в crash.txt; при следующем запуске текст копируется в буфер обмена и показывается в сообщении. (Падения нативного кода: adb logcat -b crash.) */
    private fun installCrashLog() {
        val f = java.io.File(filesDir, "crash.txt")
        if (f.exists()) runCatching {
            val txt = f.readText(); f.delete()
            (getSystemService(CLIPBOARD_SERVICE) as android.content.ClipboardManager).setPrimaryClip(android.content.ClipData.newPlainText("TreeDAW crash", txt))
            ui.message = "Previous crash copied to clipboard: " + txt.lineSequence().take(2).joinToString(" | ")
        }
        val prev = Thread.getDefaultUncaughtExceptionHandler()
        Thread.setDefaultUncaughtExceptionHandler { th, e ->
            runCatching { f.writeText("thread=${th.name} sdk=${Build.VERSION.SDK_INT} ${Build.MODEL}\n" + android.util.Log.getStackTraceString(e)) }
            prev?.uncaughtException(th, e)
        }
    }

    private var focusReq: android.media.AudioFocusRequest? = null
    /** Аудиофокус: звонок, будильник или другое приложение забрали звук - останавливаем транспорт, а не играем поверх. */
    private fun requestFocus() {
        val am = getSystemService(AUDIO_SERVICE) as android.media.AudioManager
        val req = android.media.AudioFocusRequest.Builder(android.media.AudioManager.AUDIOFOCUS_GAIN)
            .setAudioAttributes(android.media.AudioAttributes.Builder().setUsage(android.media.AudioAttributes.USAGE_MEDIA).setContentType(android.media.AudioAttributes.CONTENT_TYPE_MUSIC).build())
            .setOnAudioFocusChangeListener { change ->
                if (change == android.media.AudioManager.AUDIOFOCUS_LOSS || change == android.media.AudioManager.AUDIOFOCUS_LOSS_TRANSIENT) runOnUiThread { if (ui.playing) ui.stop() }
            }.build()
        focusReq = req
        runCatching { am.requestAudioFocus(req) }
    }

    override fun onStart() { super.onStart(); ui.resumeInput() }
    override fun onStop() { ui.suspendInput(); super.onStop() }

    override fun onPause() { runCatching { ui.autosave() }; super.onPause() }

    override fun onDestroy() { runCatching { focusReq?.let { (getSystemService(AUDIO_SERVICE) as android.media.AudioManager).abandonAudioFocusRequest(it) } }; ui.browserStopPreview(); Native.nativeStop(); super.onDestroy() }
}

@Composable
fun TreeTheme(content: @Composable () -> Unit) {
    MaterialTheme(colorScheme = darkColorScheme(primary = Pal.orange, background = Pal.bg, surface = Pal.panel, onSurface = Pal.text, onBackground = Pal.text), content = content)
}

@Composable
fun Root(ui: UiState) {
    val ctx = androidx.compose.ui.platform.LocalContext.current
    // ---- системные диалоги выбора файлов
    val pickAudio = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { u: Uri? ->
        val p = ui.pendingLoad; if (u != null && p != null) { runCatching { ctx.contentResolver.takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION) }; ui.loadAudio(p.first, p.second, u) }
        ui.pendingLoad = null
    }
    val pickFiles = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { l: List<Uri> -> if (l.isNotEmpty()) ui.browserAddFiles(l) }
    val pickTree = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { u: Uri? ->
        if (u != null) { runCatching { ctx.contentResolver.takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION) }; ui.browserOpen(u); ui.showBrowser = true }
    }
    val openSession = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { u: Uri? ->
        if (u != null) ui.scope.launch { val txt = runCatching { ctx.contentResolver.openInputStream(u)?.bufferedReader()?.use { it.readText() } }.getOrNull(); if (txt != null) ui.loadSessionJson(txt) else ui.message = "Cannot read file" }
    }
    val saveSession = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/json")) { u: Uri? ->
        if (u != null) runCatching { ctx.contentResolver.openOutputStream(u)?.bufferedWriter()?.use { it.write(ui.sessionToJson()) } }.onFailure { ui.message = "Save failed" }
    }
    LaunchedEffect(ui.dialog) {
        when (ui.dialog) {
            "pick" -> { ui.dialog = null; pickAudio.launch(arrayOf("audio/*", "application/ogg")) }
            "files" -> { ui.dialog = null; pickFiles.launch(arrayOf("audio/*", "application/ogg")) }
            "tree" -> { ui.dialog = null; pickTree.launch(null) }
            "sessionOpen" -> { ui.dialog = null; openSession.launch(arrayOf("application/json", "text/plain", "application/octet-stream")) }
            "sessionSave" -> { ui.dialog = null; saveSession.launch("treedaw_session.json") }
        }
    }
    // Опрос движка ~30 Гц (а не на каждом кадре 60-120 Гц): меньше перекомпоновок и нагрузки на CPU. Анализаторы - ~15 Гц и только при открытой панели TEL.
    LaunchedEffect(Unit) { var n = 0; while (true) { kotlinx.coroutines.delay(33); ui.poll(); ui.arrPollEvents(); if (ui.hudOpen && (n++ and 1) == 0) ui.hud.update() } }
    LaunchedEffect(ui.hudOpen) { Native.analyzerEnable(ui.hudOpen) }
    LaunchedEffect(ui.showDetail) { if (ui.showDetail) { ui.tab = if (ui.detailTab == 1) 3 else 2; ui.showDetail = false } }
    LaunchedEffect(ui.editor) { ui.editor?.let { ui.selTrack = it.first; ui.selScene = it.second; ui.tab = 4; ui.editor = null } }

    Column(Modifier.fillMaxSize().background(Pal.bg)) {
        TopBar(ui)
        Row(Modifier.weight(1f).fillMaxWidth()) {
            val narrow = androidx.compose.ui.platform.LocalConfiguration.current.screenWidthDp < 640   // портретная ориентация
            if (ui.showBrowser && !narrow) BrowserPanel(ui, Modifier.width(190.dp).fillMaxHeight())      // слева, как в Live
            Column(Modifier.weight(1f).fillMaxHeight()) {
              if (narrow && ui.showBrowser) BrowserPanel(ui, Modifier.weight(1f).fillMaxWidth()) else {
                Box(Modifier.weight(1f).fillMaxWidth()) {
                    when (ui.tab) {
                        0 -> SessionView(ui, Modifier.fillMaxSize())
                        1 -> ArrangeView(ui)
                        2 -> ClipWarpView(ui)
                        3 -> MixerView(ui)
                        else -> SynthCodeView(ui)
                    }
                    if (ui.busy) Column(Modifier.align(Alignment.Center).background(Pal.panel).border(1.dp, Pal.orange).padding(16.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                        Text("Working…", color = Pal.orange, fontSize = 12.sp)
                        LinearProgressIndicator(progress = { ui.progress.coerceIn(0f, 1f) }, color = Pal.orange, modifier = Modifier.width(180.dp))
                        Btn("Cancel", false, Modifier.width(70.dp).height(24.dp)) { Native.cancelRender() }
                    }
                }
                if (LiveUi.devOpen && !narrow) DetailStrip(ui)
              }
            }
            ViewRail(ui)                                                                      // навигация: правая рейка
        }
        HudPanel(ui)
    }
    Dialogs(ui)
    HelpOverlay(ui)
}
