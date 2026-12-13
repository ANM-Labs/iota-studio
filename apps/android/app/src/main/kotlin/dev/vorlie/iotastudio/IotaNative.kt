package dev.vorlie.iotastudio

object IotaNative {
    init {
        System.loadLibrary("iota_android")
    }

    external fun nativeInit(): Boolean
    external fun nativeResize(width: Int, height: Int)
    external fun nativeSetRenderQuality(maxEdge: Int)
    external fun nativeSetPerfOptions(
        targetFps: Int,
        fxaa: Boolean,
        precompScale: Float,
        forceSdr: Boolean,
        cubemapInterval: Int,
        cubemapMaxFace: Int,
    )

    /**
     * Renders one frame and returns 8 floats:
     * [0] smoothedFps
     * [1] activeParticles
     * [2] drawCalls
     * [3] currentTimeSec
     * [4] durationSec
     * [5] isPlaying (1f / 0f)
     * [6] renderWidth
     * [7] renderHeight
     */
    external fun nativeRenderFrame(): FloatArray

    /** Returns empty string on success, or an error description. */
    external fun nativeLoadProjectBytes(bytes: ByteArray): String
    external fun nativeSaveProjectToPath(path: String): String
    external fun nativeNewBlankProject()
    external fun nativeLoadSyntheticAudio()

    /** Returns empty string on success, or an error description. */
    external fun nativeLoadAudioFile(path: String): String

    /** Loads interleaved float PCM decoded by Android MediaCodec. Returns empty string on success. */
    external fun nativeLoadAudioPcm(
        pcm: FloatArray,
        sampleRate: Int,
        channels: Int,
        title: String,
    ): String

    /** Starts progressive PCM track playback; returns trackRevision (>= 0) or -1 on error. */
    external fun nativeLoadAudioPcmBegin(
        pcm: FloatArray,
        sampleRate: Int,
        channels: Int,
        title: String,
    ): Long

    /** Appends decoded stereo PCM chunk while progressive decoding runs. */
    external fun nativeAppendAudioPcmChunk(pcm: FloatArray, expectedRevision: Long): Boolean

    external fun nativeSetPlaying(playing: Boolean)
    external fun nativeSeek(timeSec: Double)

    /** Returns JSON snapshot of compositions, layers, inline effects, and editable properties. */
    external fun nativeGetSceneJson(): String

    external fun nativeSetLayerVisible(compIdx: Int, elemIdx: Int, effectIdx: Int, visible: Boolean)
    external fun nativeSetPropertyFloat(compIdx: Int, elemIdx: Int, effectIdx: Int, key: String, value: Float)
    external fun nativeSetPropertyInt(compIdx: Int, elemIdx: Int, effectIdx: Int, key: String, value: Int)
    external fun nativeSetPropertyBool(compIdx: Int, elemIdx: Int, effectIdx: Int, key: String, value: Boolean)
    external fun nativeSetPropertyColor(compIdx: Int, elemIdx: Int, effectIdx: Int, key: String, argb: Int)
    external fun nativeSetPropertyVec2(compIdx: Int, elemIdx: Int, effectIdx: Int, key: String, x: Float, y: Float)
    external fun nativeSetPropertyString(compIdx: Int, elemIdx: Int, effectIdx: Int, key: String, value: String)
    external fun nativeSetPropertyMVar(
        compIdx: Int,
        elemIdx: Int,
        effectIdx: Int,
        key: String,
        baseVal: Float,
        measureWhat: String,
        amount: Float,
    )

    external fun nativePushUndoSnapshot(label: String)
    external fun nativeUndo(): Boolean
    external fun nativeRedo(): Boolean
    /** Returns [canUndo, canRedo, isDirty]. */
    external fun nativeCanUndoRedo(): BooleanArray

    external fun nativeAddLayer(compIdx: Int, typeName: String): String
    external fun nativeDeleteLayer(compIdx: Int, elemIdx: Int, effectIdx: Int)
    external fun nativeDuplicateLayer(compIdx: Int, elemIdx: Int, effectIdx: Int)
    external fun nativeMoveLayer(compIdx: Int, elemIdx: Int, delta: Int)
    external fun nativeAddInlineEffect(compIdx: Int, elemIdx: Int, effectTypeName: String): String
    external fun nativeImportLocalAsset(filename: String, bytes: ByteArray): String
    external fun nativeAddComposition(): Int

    external fun nativeOrbitCamera(deltaYawDeg: Float, deltaPitchDeg: Float)
    external fun nativeGetGpuInfo(): String
    external fun nativeSetCacheDir(path: String)
    external fun nativeGetErrorLog(): String

    external fun nativeRenderExportFrame(
        timeSec: Double,
        dtSec: Float,
        width: Int,
        height: Int,
        fxaa: Boolean,
        resetSim: Boolean,
    ): Boolean

    /** Returns [hasTrack (0/1), sampleRate, durationSec]. */
    external fun nativeGetAudioExportInfo(): DoubleArray
    external fun nativeExtractAudioPcm16(startFrame: Long, numFrames: Int): ShortArray

    external fun nativeShutdown()
}
