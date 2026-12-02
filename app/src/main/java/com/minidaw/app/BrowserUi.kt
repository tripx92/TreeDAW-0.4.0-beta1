package com.minidaw.app

import android.content.Context
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.net.Uri
import android.provider.DocumentsContract
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.graphics.Color
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.*

val AUDIO_EXT = setOf("wav", "flac", "m4a", "aac", "opus", "ogg", "mp3")

class Entry(val name: String, val docId: String, val isDir: Boolean, val uri: Uri)

class BrowserState {
    var tree by mutableStateOf<Uri?>(null)
    val stack = mutableStateListOf<Pair<String, String>>()      // (docId, name)
    val entries = mutableStateListOf<Entry>()
    val picked = mutableStateListOf<Entry>()                    // файлы, выбранные через системный проводник (OpenMultipleDocuments)
    var flat by mutableStateOf(true)                            // true: плоский список выбранных файлов, false: обзор папки
    var query by mutableStateOf("")                             // фильтр "Search (Ctrl+F)"
    var previewing by mutableStateOf<String?>(null)
    var job: Job? = null
    var track: AudioTrack? = null
}

fun listDir(ctx: Context, tree: Uri, docId: String): List<Entry> {
    val out = ArrayList<Entry>()
    val children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId)
    runCatching {
        ctx.contentResolver.query(children, arrayOf(DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE), null, null, null)?.use { c ->
            while (c.moveToNext()) {
                val id = c.getString(0); val name = c.getString(1) ?: continue; val dir = c.getString(2) == DocumentsContract.Document.MIME_TYPE_DIR
                if (dir || name.substringAfterLast('.', "").lowercase() in AUDIO_EXT) out.add(Entry(name, id, dir, DocumentsContract.buildDocumentUriUsingTree(tree, id)))
            }
        }
    }
    return out.sortedWith(compareBy({ !it.isDir }, { it.name.lowercase() }))
}

fun UiState.browserAddFiles(uris: List<Uri>) {
    val b = browser
    for (u in uris) {
        runCatching { ctx.contentResolver.takePersistableUriPermission(u, android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION) }
        var name = u.lastPathSegment?.substringAfterLast('/') ?: "file"
        runCatching { ctx.contentResolver.query(u, arrayOf(android.provider.OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c -> if (c.moveToFirst()) c.getString(0)?.let { name = it } } }
        if (b.picked.none { it.uri == u }) b.picked.add(Entry(name, u.toString(), false, u))
    }
    b.flat = true; showBrowser = true
}
fun UiState.browserOpen(uri: Uri) {
    val b = browser; b.tree = uri; b.flat = false
    val root = DocumentsContract.getTreeDocumentId(uri)
    b.stack.clear(); b.stack.add(root to "/"); browserRefresh()
}
fun UiState.browserRefresh() {
    val b = browser; val tree = b.tree ?: return; val cur = b.stack.lastOrNull() ?: return
    scope.launch { val l = withContext(Dispatchers.IO) { listDir(ctx, tree, cur.first) }; b.entries.clear(); b.entries.addAll(l) }
}
fun UiState.browserStopPreview() { val b = browser; b.job?.cancel(); b.job = null; runCatching { b.track?.stop(); b.track?.release() }; b.track = null; b.previewing = null }
fun UiState.browserPreview(e: Entry) {
    val b = browser; if (b.previewing == e.docId) { browserStopPreview(); return }
    browserStopPreview(); b.previewing = e.docId
    b.job = scope.launch(Dispatchers.IO) {
        val d = AudioDecoder.decode(ctx, e.uri, 40)
        if (d == null) { withContext(Dispatchers.Main) { message = "Cannot decode ${e.name}"; b.previewing = null }; return@launch }
        val stereo = if (d.channels == 1) FloatArray(d.frames * 2).also { for (i in 0 until d.frames) { it[i * 2] = d.data[i]; it[i * 2 + 1] = d.data[i] } } else d.data
        val minBuf = AudioTrack.getMinBufferSize(d.rate, AudioFormat.CHANNEL_OUT_STEREO, AudioFormat.ENCODING_PCM_FLOAT)
        val at = AudioTrack.Builder()
            .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
            .setAudioFormat(AudioFormat.Builder().setEncoding(AudioFormat.ENCODING_PCM_FLOAT).setSampleRate(d.rate).setChannelMask(AudioFormat.CHANNEL_OUT_STEREO).build())
            .setBufferSizeInBytes(maxOf(minBuf, 16384)).setTransferMode(AudioTrack.MODE_STREAM).build()
        b.track = at; at.play()
        var p = 0
        while (isActive && p < stereo.size) { val n = minOf(4096, stereo.size - p); at.write(stereo, p, n, AudioTrack.WRITE_BLOCKING); p += n }
        withContext(Dispatchers.Main) { if (b.previewing == e.docId) browserStopPreview() }
    }
}

@Composable
fun BrowserPanel(ui: UiState, modifier: Modifier = Modifier) {
    val b = ui.browser
    Column(modifier.background(Pal.bg).padding(4.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            Box(Modifier.weight(1f).height(24.dp).background(Pal.frame, RoundedCornerShape(12.dp)).padding(horizontal = 8.dp), contentAlignment = Alignment.CenterStart) {
                if (b.query.isEmpty()) Text("Search (Ctrl + F)", color = Color.White.copy(alpha = 0.7f), fontSize = 10.sp, maxLines = 1)
                androidx.compose.foundation.text.BasicTextField(b.query, { b.query = it }, singleLine = true, textStyle = androidx.compose.ui.text.TextStyle(color = Color.White, fontSize = 11.sp), cursorBrush = androidx.compose.ui.graphics.SolidColor(Color.White), modifier = Modifier.fillMaxWidth())
            }
            Btn("Files…", b.flat, Modifier.width(44.dp).height(24.dp), Pal.blue) { ui.dialog = "files" }
            Btn("Folder…", !b.flat, Modifier.width(52.dp).height(24.dp), Pal.blue) {
                if (b.tree == null) { ui.dialog = "tree" } else { b.flat = false }
            }
            Btn("✕", false, Modifier.width(24.dp).height(24.dp)) { ui.browserStopPreview(); ui.showBrowser = false }
        }
        if (b.flat) {
            if (b.picked.isEmpty()) Text("Files… - pick .wav .flac .m4a .aac .opus .ogg .mp3 (works in Downloads and on SD). Folder… - browse a folder.", color = Pal.dim, fontSize = 10.sp)
            else Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("${b.picked.size} files", color = Pal.dim, fontSize = 10.sp, modifier = Modifier.weight(1f))
                Btn("Clear", false, Modifier.width(40.dp).height(22.dp)) { ui.browserStopPreview(); b.picked.clear() }
            }
        } else {
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                Btn("↑", false, Modifier.width(24.dp).height(22.dp)) { if (b.stack.size > 1) { b.stack.removeAt(b.stack.size - 1); ui.browserRefresh() } }
                Text(b.stack.joinToString("/") { it.second }.replace("//", "/"), color = Pal.dim, fontSize = 10.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
        }
        val target = ui.selectedTrack
        Text(if (target != null && !target.isInst && target.type == 0 && ui.selScene >= 0) "Load → ${target.name} / scene ${ui.selScene + 1}" else "Select an audio slot in SESSION to load", color = Pal.dim, fontSize = 9.sp)
        LazyColumn(Modifier.fillMaxWidth().weight(1f, fill = false)) {
            items((if (b.flat) b.picked else b.entries).filter { b.query.isBlank() || it.name.contains(b.query, ignoreCase = true) }) { e ->
                Row(Modifier.fillMaxWidth().height(28.dp).clickable { if (e.isDir) { b.stack.add(e.docId to e.name); ui.browserRefresh() } }, verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    if (e.isDir) Text("📁", fontSize = 12.sp, modifier = Modifier.width(24.dp))
                    else Btn(if (b.previewing == e.docId) "■" else "▶", b.previewing == e.docId, Modifier.width(24.dp).height(22.dp), Pal.green) { ui.browserPreview(e) }
                    Text(e.name, color = Pal.text, fontWeight = if (e.isDir) androidx.compose.ui.text.font.FontWeight.Bold else null, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                    if (!e.isDir && target != null && target.type == 0 && ui.selScene >= 0) Btn("Load", false, Modifier.width(38.dp).height(22.dp)) { ui.loadAudio(target.id, ui.selScene, e.uri) }
                }
            }
        }
    }
}
