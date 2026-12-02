package com.minidaw.app

/** JNI-мост к C++ движку. Коды команд совпадают с enum Op в Engine.h. */
object Native {
    init { System.loadLibrary("minidaw") }

    const val SNAP_HDR = 16
    const val SNAP_TRK = 8
    const val MAX_TRACKS = 128
    const val MAX_SCENES = 128
    const val SNAP_SIZE = SNAP_HDR + MAX_TRACKS * SNAP_TRK

    // операции
    const val OP_PLAY = 1; const val OP_STOP = 2; const val OP_BPM = 3; const val OP_GLOBALQ = 4; const val OP_METRO = 5
    const val OP_LAUNCH = 10; const val OP_RELEASE = 11; const val OP_STOP_TRACK = 12; const val OP_STOP_ALL = 13; const val OP_LAUNCH_SCENE = 14
    const val OP_TRK_SET = 20; const val OP_RET_SET = 21; const val OP_MASTER_SET = 22; const val OP_SCENE_BPM = 23
    const val OP_TRK_CREATE = 25; const val OP_TRK_DELETE = 26
    const val OP_CLIP_SET = 30; const val OP_CLIP_CLEAR = 31
    const val OP_INST_SET = 40; const val OP_NOTE_ON = 43; const val OP_NOTE_OFF = 44; const val OP_ALL_OFF = 45; const val OP_MIDI_REC = 47
    const val OP_FX_SET = 51; const val OP_FX_BYPASS = 52
    const val OP_ARR_PUT = 80; const val OP_ARR_ON = 81; const val OP_ARR_REC = 82; const val OP_SEEK = 83; const val OP_WARP_MK = 84
    const val OP_MOD_SET = 60; const val OP_ROUTE_SET = 61; const val OP_ROUTE_CLEAR = 62

    // параметры трека (OP_TRK_SET)
    const val T_VOL = 0; const val T_PAN = 1; const val T_SENDA = 2; const val T_SENDB = 3; const val T_ACTIVE = 4; const val T_SOLO = 5
    const val T_XF = 6; const val T_ARM = 7; const val T_MON = 8; const val T_STRIP = 9; const val T_CUT = 10; const val T_RES = 11
    const val T_DRIVE = 12; const val T_PARENT = 13; const val T_TYPE = 14

    // параметры клипа (OP_CLIP_SET)
    const val C_GAIN = 0; const val C_TRANSPOSE = 1; const val C_LOOP = 2; const val C_WARP = 4; const val C_LEN = 5; const val C_LMODE = 6
    const val C_LEGATO = 7; const val C_LQ = 8; const val C_ACTA = 9; const val C_ACTB = 10; const val C_CHANCE = 11; const val C_REPEATS = 12
    const val C_RELEASE = 13; const val C_START = 14; const val C_REVERSE = 15; const val C_BPM = 16; const val C_DETUNE = 17; const val C_ENV = 18; const val C_ENVD = 19

    external fun nativeStart(input: Boolean): Boolean
    external fun nativeSetInput(on: Boolean): Boolean
    external fun nativeXRuns(): Int
    external fun nativeScrubs(): Int
    external fun nativeCheckInput()
    /** Единый реестр параметров: scope 0 track, 1 returnA, 2 returnB, 3 master. */
    external fun paramSet(scope: Int, obj: Int, idx: Int, v: Float): Boolean
    external fun paramFormat(scope: Int, idx: Int, v: Float): String
    external fun analyzerEnable(on: Boolean)
    // музыкальная теория (Theory.h)
    external fun theoryScales(): String
    external fun theoryScaleMask(scale: Int, root: Int): Int
    external fun theoryDiatonic(root: Int, scale: Int, ext: Int): String
    external fun theoryBuild(spec: String, out: FloatArray): String
    external fun theoryAnalyze(data: FloatArray, count: Int, lenBeats: Float, step: Float): String
    external fun theoryDetect(pitches: IntArray, flats: Boolean): String
    external fun nativeStop()
    external fun cmd(op: Int, a: Int, b: Int, c: Int, f1: Float, f2: Float)
    external fun snapshot(out: FloatArray)
    external fun setClipAudio(t: Int, s: Int, data: FloatArray, frames: Int, ch: Int, rate: Int, bars: Float): Boolean
    external fun setClipNotes(t: Int, s: Int, data: FloatArray, count: Int, lenBeats: Float): Boolean
    external fun getNotes(t: Int, s: Int, out: FloatArray): Int
    external fun getClipInfo(t: Int, s: Int, out: FloatArray): Boolean
    external fun trackCfg(t: Int, out: FloatArray): Boolean
    external fun projectCfg(out: FloatArray)
    external fun duplicateClip(t: Int, s: Int, t2: Int, s2: Int): Boolean
    external fun captureScene(dst: Int)
    external fun setInstrument(t: Int, type: Int)
    external fun setEffect(t: Int, slot: Int, type: Int)
    external fun setInstrumentSample(t: Int, data: FloatArray, frames: Int, ch: Int, rate: Int, root: Int): Boolean
    external fun armBuffer(t: Int)
    external fun buildDemo()
    external fun cancelRender()
    external fun exportToFd(fd: Int, source: Int, srcTrack: Int, startScene: Int, beats: Double, tail: Double, pre: Boolean, ign: Boolean, bits: Int, dither: Boolean, norm: Boolean): Int
    external fun bounce(source: Int, srcTrack: Int, startScene: Int, beats: Double, tail: Double, pre: Boolean, dstTrack: Int, dstSlot: Int): Int

    external fun strudelCompile(code: String, out: FloatArray): String
    external fun arrPut(places: FloatArray, nPlaces: Int, lanes: FloatArray, laneFloats: Int): Boolean
    external fun arrPoll(out: FloatArray): Int
    external fun analyzerStats(out: FloatArray)
    external fun analyzerScope(l: FloatArray, r: FloatArray, n: Int)
    external fun analyzerReset()
    external fun setArrExportStart(beat: Double)
    external fun splitStems(t: Int, s: Int, dst: IntArray): Boolean
    external fun waveform(t: Int, s: Int, bins: Int, out: FloatArray): Int

    fun c(op: Int, a: Int = 0, b: Int = 0, c: Int = 0, f1: Float = 0f, f2: Float = 0f) = cmd(op, a, b, c, f1, f2)
    fun trk(t: Int, param: Int, v: Float) = cmd(OP_TRK_SET, t, param, 0, v, 0f)
    fun clip(t: Int, s: Int, param: Int, v: Float) = cmd(OP_CLIP_SET, t, s, param, v, 0f)
}
