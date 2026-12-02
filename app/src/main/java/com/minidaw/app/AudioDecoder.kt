package com.minidaw.app

import android.content.Context
import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import android.net.Uri
import android.provider.OpenableColumns
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Декодированный PCM (float, interleaved). */
class Decoded(val data: FloatArray, val frames: Int, val channels: Int, val rate: Int, val name: String)

/** Фоновый декодер WAV / MP3 / OGG / FLAC через MediaExtractor + MediaCodec -> PCM float. */
object AudioDecoder {
    fun displayName(ctx: Context, uri: Uri): String {
        runCatching {
            ctx.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
                if (it.moveToFirst()) return it.getString(0).substringBeforeLast('.')
            }
        }
        return uri.lastPathSegment?.substringAfterLast('/')?.substringBeforeLast('.') ?: "Clip"
    }

    /** Блокирующий вызов: запускать только вне главного потока. */
    fun decode(ctx: Context, uri: Uri, maxSeconds: Int = 180): Decoded? {
        val ex = MediaExtractor()
        var codec: MediaCodec? = null
        try {
            ctx.contentResolver.openFileDescriptor(uri, "r")?.use { ex.setDataSource(it.fileDescriptor) } ?: return null
            var track = -1; var fmt: MediaFormat? = null
            for (i in 0 until ex.trackCount) {
                val f = ex.getTrackFormat(i)
                if ((f.getString(MediaFormat.KEY_MIME) ?: "").startsWith("audio/")) { track = i; fmt = f; break }
            }
            if (track < 0 || fmt == null) return null
            ex.selectTrack(track)
            val mime = fmt.getString(MediaFormat.KEY_MIME)!!
            var rate = fmt.getInteger(MediaFormat.KEY_SAMPLE_RATE)
            var ch = fmt.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
            codec = MediaCodec.createDecoderByType(mime)
            codec.configure(fmt, null, null, 0)
            codec.start()
            var buf = FloatArray(rate * ch * 4)
            var n = 0
            val info = MediaCodec.BufferInfo()
            var inputDone = false; var outputDone = false
            val limit = maxSeconds.toLong() * rate * ch
            while (!outputDone && n < limit) {
                if (!inputDone) {
                    val ii = codec.dequeueInputBuffer(5000)
                    if (ii >= 0) {
                        val ib = codec.getInputBuffer(ii)!!
                        val sz = ex.readSampleData(ib, 0)
                        if (sz < 0) { codec.queueInputBuffer(ii, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM); inputDone = true }
                        else { codec.queueInputBuffer(ii, 0, sz, ex.sampleTime, 0); ex.advance() }
                    }
                }
                val oi = codec.dequeueOutputBuffer(info, 5000)
                when {
                    oi >= 0 -> {
                        val ob = codec.getOutputBuffer(oi)!!
                        ob.position(info.offset); ob.limit(info.offset + info.size)
                        val enc = runCatching { codec.outputFormat.getInteger(MediaFormat.KEY_PCM_ENCODING) }.getOrDefault(2)
                        val bo = ob.order(ByteOrder.nativeOrder())
                        if (enc == 4) { // float
                            val fb = bo.asFloatBuffer(); val cnt = fb.remaining()
                            if (n + cnt > buf.size) buf = buf.copyOf(maxOf(buf.size * 2, n + cnt))
                            fb.get(buf, n, cnt); n += cnt
                        } else {        // PCM 16
                            val sb = bo.asShortBuffer(); val cnt = sb.remaining()
                            if (n + cnt > buf.size) buf = buf.copyOf(maxOf(buf.size * 2, n + cnt))
                            for (k in 0 until cnt) buf[n + k] = sb.get() / 32768f
                            n += cnt
                        }
                        codec.releaseOutputBuffer(oi, false)
                        if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) outputDone = true
                    }
                    oi == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                        val nf = codec.outputFormat
                        rate = nf.getInteger(MediaFormat.KEY_SAMPLE_RATE); ch = nf.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
                    }
                }
            }
            if (ch < 1 || n < ch * 16) return null
            // многоканальные -> стерео (первые два канала)
            if (ch > 2) {
                val fr = n / ch; val o = FloatArray(fr * 2)
                for (i in 0 until fr) { o[i * 2] = buf[i * ch]; o[i * 2 + 1] = buf[i * ch + 1] }
                return Decoded(o, fr, 2, rate, displayName(ctx, uri))
            }
            val fr = n / ch
            return Decoded(if (buf.size == fr * ch) buf else buf.copyOf(fr * ch), fr, ch, rate, displayName(ctx, uri))
        } catch (e: Exception) {
            return null
        } finally {
            runCatching { codec?.stop() }; runCatching { codec?.release() }; runCatching { ex.release() }
        }
    }
}
