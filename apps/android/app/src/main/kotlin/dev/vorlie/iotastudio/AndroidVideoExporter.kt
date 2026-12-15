package dev.vorlie.iotastudio

import android.content.ContentValues
import android.content.Context
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaCodecList
import android.media.MediaFormat
import android.media.MediaMuxer
import android.net.Uri
import android.opengl.EGL14
import android.opengl.EGLConfig
import android.opengl.EGLContext
import android.opengl.EGLDisplay
import android.opengl.EGLExt
import android.opengl.EGLSurface
import android.opengl.GLSurfaceView
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import android.view.Surface
import java.util.concurrent.TimeUnit
import java.io.BufferedInputStream
import java.io.BufferedOutputStream
import java.io.DataInputStream
import java.io.DataOutputStream
import java.io.EOFException
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.CountDownLatch
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.math.max
import kotlin.math.roundToInt
import kotlin.math.roundToLong

data class ExportConfig(
    val width: Int = 1280,
    val height: Int = 720,
    val fps: Int = 30,
    val bitrateBps: Int = 12_000_000,
    val codecMime: String = MediaFormat.MIMETYPE_VIDEO_AVC,
    val startSec: Double = 0.0,
    val durationSec: Double = 10.0,
    val includeAudio: Boolean = true,
    val fxaa: Boolean = true,
    val outputFileName: String = "iota_export.mp4",
)

data class ExportProgress(
    val frame: Int,
    val totalFrames: Int,
    val stageLabel: String,
    val encodingFps: Float,
    val etaSec: Float,
)

data class ExportResult(
    val success: Boolean,
    val outputUri: Uri? = null,
    val displayPath: String = "",
    val fileSizeBytes: Long = 0L,
    val durationSec: Double = 0.0,
    val elapsedSec: Double = 0.0,
    val errorMessage: String = "",
)

object AndroidVideoExporter {
    private const val EGL_RECORDABLE_ANDROID = 0x3142
    private const val AUDIO_BITRATE = 192_000

    fun isCodecSupported(mime: String): Boolean {
        return try {
            val list = MediaCodecList(MediaCodecList.REGULAR_CODECS)
            list.codecInfos.any { info ->
                info.isEncoder && info.supportedTypes.any { it.equals(mime, ignoreCase = true) }
            }
        } catch (_: Exception) {
            false
        }
    }

    /**
     * Runs the full offline export pipeline:
     * 1. Pre-encodes audio to AAC packets in a temp file (CPU/DSP thread).
     * 2. Renders & encodes video frames directly through a zero-copy EGL Surface on the GL thread,
     *    muxing video + AAC audio into a temp MP4.
     * 3. Publishes the finished MP4 to MediaStore (Gallery) or a SAF Uri.
     */
    fun export(
        context: Context,
        glSurfaceView: GLSurfaceView,
        config: ExportConfig,
        safDestinationUri: Uri?,
        cancelFlag: AtomicBoolean,
        onProgress: (ExportProgress) -> Unit,
    ): ExportResult {
        val startWallNs = System.nanoTime()
        val evenW = (config.width.coerceAtLeast(16) + 1) and 1.inv()
        val evenH = (config.height.coerceAtLeast(16) + 1) and 1.inv()
        val fps = config.fps.coerceIn(1, 120)
        val durationSec = config.durationSec.coerceAtLeast(0.1)
        val totalFrames = (durationSec * fps).roundToInt().coerceAtLeast(1)

        val tempAudioFile = File(context.cacheDir, "iota_export_audio_${System.currentTimeMillis()}.bin")
        val tempMp4File = File(context.cacheDir, "iota_export_mux_${System.currentTimeMillis()}.mp4")

        try {
            // Step A: Pre-encode AAC audio (deadlock-free single-pass before video muxing)
            var audioOutputFormat: MediaFormat? = null
            if (config.includeAudio && !cancelFlag.get()) {
                val audioInfo = IotaNative.nativeGetAudioExportInfo()
                val hasTrack = audioInfo.size >= 3 && audioInfo[0] > 0.5
                val sampleRate = if (audioInfo.size >= 3) audioInfo[1].roundToInt().coerceAtLeast(8000) else 44100
                if (hasTrack) {
                    onProgress(ExportProgress(0, totalFrames, "Encoding audio (AAC)...", 0f, 0f))
                    audioOutputFormat = preEncodeAudioAac(
                        sampleRate = sampleRate,
                        startSec = config.startSec,
                        durationSec = durationSec,
                        outPacketFile = tempAudioFile,
                        cancelFlag = cancelFlag,
                    )
                }
            }

            if (cancelFlag.get()) {
                return ExportResult(success = false, errorMessage = "Export cancelled")
            }

            // Step B: Render & encode video on the GLSurfaceView GL thread via zero-copy EGL Surface
            var glError: String? = null
            val latch = CountDownLatch(1)
            glSurfaceView.queueEvent {
                try {
                    encodeVideoAndMuxOnGlThread(
                        width = evenW,
                        height = evenH,
                        fps = fps,
                        bitrateBps = config.bitrateBps,
                        codecMime = config.codecMime,
                        startSec = config.startSec,
                        totalFrames = totalFrames,
                        fxaa = config.fxaa,
                        audioOutputFormat = audioOutputFormat,
                        tempAudioFile = tempAudioFile,
                        tempMp4File = tempMp4File,
                        cancelFlag = cancelFlag,
                        onProgress = onProgress,
                    )
                } catch (t: Throwable) {
                    glError = t.message ?: t.javaClass.simpleName
                } finally {
                    latch.countDown()
                }
            }
            while (!latch.await(250, TimeUnit.MILLISECONDS)) {
                if (cancelFlag.get()) {
                    // Give GL thread a brief grace period to abort cleanly before returning.
                    latch.await(1500, TimeUnit.MILLISECONDS)
                    break
                }
            }

            if (cancelFlag.get()) {
                return ExportResult(success = false, errorMessage = "Export cancelled")
            }
            glError?.let {
                return ExportResult(success = false, errorMessage = it)
            }
            if (!tempMp4File.exists() || tempMp4File.length() == 0L) {
                return ExportResult(success = false, errorMessage = "Export produced an empty MP4 file")
            }

            onProgress(ExportProgress(totalFrames, totalFrames, "Saving MP4...", 0f, 0f))
            val fileSize = tempMp4File.length()
            val (publishedUri, displayPath) = if (safDestinationUri != null) {
                writeTempToSaf(context, tempMp4File, safDestinationUri)
                safDestinationUri to config.outputFileName
            } else {
                publishToMediaStore(context, tempMp4File, config.outputFileName)
            }

            val elapsedSec = (System.nanoTime() - startWallNs) / 1_000_000_000.0
            return ExportResult(
                success = true,
                outputUri = publishedUri,
                displayPath = displayPath,
                fileSizeBytes = fileSize,
                durationSec = totalFrames.toDouble() / fps.toDouble(),
                elapsedSec = elapsedSec,
            )
        } catch (t: Throwable) {
            return ExportResult(
                success = false,
                errorMessage = t.message ?: t.javaClass.simpleName,
            )
        } finally {
            runCatching { tempAudioFile.delete() }
            runCatching { tempMp4File.delete() }
        }
    }

    private fun preEncodeAudioAac(
        sampleRate: Int,
        startSec: Double,
        durationSec: Double,
        outPacketFile: File,
        cancelFlag: AtomicBoolean,
    ): MediaFormat? {
        val totalFrames = (durationSec * sampleRate.toDouble()).roundToLong().coerceAtLeast(1L)
        val startFrame = (startSec * sampleRate.toDouble()).roundToLong().coerceAtLeast(0L)
        val format = MediaFormat.createAudioFormat(MediaFormat.MIMETYPE_AUDIO_AAC, sampleRate, 2).apply {
            setInteger(MediaFormat.KEY_BIT_RATE, AUDIO_BITRATE)
            setInteger(MediaFormat.KEY_AAC_PROFILE, MediaCodecInfo.CodecProfileLevel.AACObjectLC)
            setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, 16384)
        }

        val encoder = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_AUDIO_AAC)
        var encodedFormat: MediaFormat? = null
        val bufferInfo = MediaCodec.BufferInfo()
        var fedFrames = 0L
        var inputDone = false
        var outputDone = false

        DataOutputStream(BufferedOutputStream(FileOutputStream(outPacketFile))).use { dos ->
            try {
                encoder.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
                encoder.start()

                val chunkFrames = 1024
                while (!outputDone && !cancelFlag.get()) {
                    if (!inputDone) {
                        val inIdx = encoder.dequeueInputBuffer(10_000L)
                        if (inIdx >= 0) {
                            val inBuf = encoder.getInputBuffer(inIdx)!!
                            inBuf.clear()
                            val remaining = totalFrames - fedFrames
                            if (remaining <= 0L) {
                                val ptsUs = (fedFrames * 1_000_000L) / sampleRate.toLong()
                                encoder.queueInputBuffer(inIdx, 0, 0, ptsUs, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                                inputDone = true
                            } else {
                                val maxBufFrames = inBuf.remaining() / 4
                                val framesToFeed = minOf(chunkFrames.toLong(), remaining, maxBufFrames.toLong()).toInt()
                                val shorts = IotaNative.nativeExtractAudioPcm16(startFrame + fedFrames, framesToFeed)
                                inBuf.order(ByteOrder.LITTLE_ENDIAN)
                                inBuf.asShortBuffer().put(shorts)
                                val byteCount = shorts.size * 2
                                val ptsUs = (fedFrames * 1_000_000L) / sampleRate.toLong()
                                encoder.queueInputBuffer(inIdx, 0, byteCount, ptsUs, 0)
                                fedFrames += framesToFeed.toLong()
                            }
                        }
                    }

                    val outIdx = encoder.dequeueOutputBuffer(bufferInfo, 10_000L)
                    when {
                        outIdx == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                            encodedFormat = encoder.outputFormat
                        }
                        outIdx >= 0 -> {
                            val outBuf = encoder.getOutputBuffer(outIdx)
                            val isConfig = (bufferInfo.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG) != 0
                            if (outBuf != null && bufferInfo.size > 0 && !isConfig) {
                                outBuf.position(bufferInfo.offset)
                                outBuf.limit(bufferInfo.offset + bufferInfo.size)
                                val bytes = ByteArray(bufferInfo.size)
                                outBuf.get(bytes)
                                dos.writeInt(bytes.size)
                                dos.writeLong(bufferInfo.presentationTimeUs)
                                dos.writeInt(bufferInfo.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM.inv())
                                dos.write(bytes)
                            }
                            encoder.releaseOutputBuffer(outIdx, false)
                            if ((bufferInfo.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) {
                                outputDone = true
                            }
                        }
                    }
                }
            } finally {
                runCatching { encoder.stop() }
                runCatching { encoder.release() }
            }
        }
        return encodedFormat
    }

    private fun encodeVideoAndMuxOnGlThread(
        width: Int,
        height: Int,
        fps: Int,
        bitrateBps: Int,
        codecMime: String,
        startSec: Double,
        totalFrames: Int,
        fxaa: Boolean,
        audioOutputFormat: MediaFormat?,
        tempAudioFile: File,
        tempMp4File: File,
        cancelFlag: AtomicBoolean,
        onProgress: (ExportProgress) -> Unit,
    ) {
        val eglDisplay: EGLDisplay = EGL14.eglGetCurrentDisplay()
        val eglContext: EGLContext = EGL14.eglGetCurrentContext()
        val prevDraw: EGLSurface = EGL14.eglGetCurrentSurface(EGL14.EGL_DRAW)
        val prevRead: EGLSurface = EGL14.eglGetCurrentSurface(EGL14.EGL_READ)
        require(eglDisplay != EGL14.EGL_NO_DISPLAY && eglContext != EGL14.EGL_NO_CONTEXT) {
            "GL context is not active on render thread"
        }

        val eglConfig = resolveEncoderEglConfig(eglDisplay, eglContext)
        val videoFormat = MediaFormat.createVideoFormat(codecMime, width, height).apply {
            setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            setInteger(MediaFormat.KEY_BIT_RATE, bitrateBps)
            setInteger(MediaFormat.KEY_FRAME_RATE, fps)
            setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2)
        }

        val videoEncoder = MediaCodec.createEncoderByType(codecMime)
        var inputSurface: Surface? = null
        var encoderEglSurface: EGLSurface = EGL14.EGL_NO_SURFACE
        var muxer: MediaMuxer? = null
        var muxerStarted = false
        var videoTrackIndex = -1
        var audioTrackIndex = -1
        val bufferInfo = MediaCodec.BufferInfo()

        fun drainVideoEncoder(endOfStream: Boolean) {
            if (endOfStream) {
                videoEncoder.signalEndOfInputStream()
            }
            val timeoutUs = if (endOfStream) 10_000L else 0L
            var eosTryAgainCount = 0
            while (true) {
                if (cancelFlag.get()) break
                val outIdx = videoEncoder.dequeueOutputBuffer(bufferInfo, timeoutUs)
                when {
                    outIdx == MediaCodec.INFO_TRY_AGAIN_LATER -> {
                        if (!endOfStream) break
                        if (++eosTryAgainCount >= 300) break
                    }
                    outIdx == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                        check(!muxerStarted) { "Video output format changed after muxer started" }
                        val m = muxer!!
                        videoTrackIndex = m.addTrack(videoEncoder.outputFormat)
                        if (audioOutputFormat != null) {
                            audioTrackIndex = m.addTrack(audioOutputFormat)
                        }
                        m.start()
                        muxerStarted = true
                    }
                    outIdx >= 0 -> {
                        val outBuf = videoEncoder.getOutputBuffer(outIdx)
                        val isConfig = (bufferInfo.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG) != 0
                        if (!isConfig && bufferInfo.size > 0 && outBuf != null && muxerStarted) {
                            outBuf.position(bufferInfo.offset)
                            outBuf.limit(bufferInfo.offset + bufferInfo.size)
                            muxer!!.writeSampleData(videoTrackIndex, outBuf, bufferInfo)
                        }
                        videoEncoder.releaseOutputBuffer(outIdx, false)
                        if ((bufferInfo.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) {
                            break
                        }
                    }
                }
            }
        }

        try {
            videoEncoder.configure(videoFormat, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
            inputSurface = videoEncoder.createInputSurface()
            videoEncoder.start()

            val surfAttribs = intArrayOf(EGL14.EGL_NONE)
            encoderEglSurface = EGL14.eglCreateWindowSurface(eglDisplay, eglConfig, inputSurface, surfAttribs, 0)
            require(encoderEglSurface != EGL14.EGL_NO_SURFACE) {
                "eglCreateWindowSurface failed (0x${Integer.toHexString(EGL14.eglGetError())})"
            }

            muxer = MediaMuxer(tempMp4File.absolutePath, MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4)

            val dtSec = 1.0f / fps.toFloat()
            val encodeStartNs = System.nanoTime()
            var lastReportNs = 0L

            for (frameIdx in 0 until totalFrames) {
                if (cancelFlag.get()) {
                    break
                }
                check(EGL14.eglMakeCurrent(eglDisplay, encoderEglSurface, encoderEglSurface, eglContext)) {
                    "eglMakeCurrent(encoderSurface) failed"
                }

                val tSec = startSec + frameIdx.toDouble() / fps.toDouble()
                val rendered = IotaNative.nativeRenderExportFrame(
                    timeSec = tSec,
                    dtSec = dtSec,
                    width = width,
                    height = height,
                    fxaa = fxaa,
                    resetSim = (frameIdx == 0),
                )
                check(rendered) { "nativeRenderExportFrame failed at frame $frameIdx" }

                val ptsNs = frameIdx.toLong() * 1_000_000_000L / fps.toLong()
                EGLExt.eglPresentationTimeANDROID(eglDisplay, encoderEglSurface, ptsNs)
                EGL14.eglSwapBuffers(eglDisplay, encoderEglSurface)

                drainVideoEncoder(endOfStream = false)

                val nowNs = System.nanoTime()
                if (frameIdx == 0 || frameIdx == totalFrames - 1 || (nowNs - lastReportNs) >= 100_000_000L) {
                    lastReportNs = nowNs
                    val elapsedSec = max(0.001, (nowNs - encodeStartNs) / 1_000_000_000.0)
                    val encFps = ((frameIdx + 1) / elapsedSec).toFloat()
                    val etaSec = if (encFps > 0.01f) ((totalFrames - frameIdx - 1) / encFps) else 0f
                    onProgress(
                        ExportProgress(
                            frame = frameIdx + 1,
                            totalFrames = totalFrames,
                            stageLabel = "Rendering & encoding video...",
                            encodingFps = encFps,
                            etaSec = etaSec,
                        )
                    )
                }
            }

            if (!cancelFlag.get()) {
                drainVideoEncoder(endOfStream = true)

                if (audioTrackIndex >= 0 && muxerStarted && tempAudioFile.exists() && tempAudioFile.length() > 0L) {
                    onProgress(ExportProgress(totalFrames, totalFrames, "Muxing audio...", 0f, 0f))
                    writePreEncodedAudioToMuxer(muxer, audioTrackIndex, tempAudioFile)
                }
            }
        } finally {
            runCatching { EGL14.eglMakeCurrent(eglDisplay, prevDraw, prevRead, eglContext) }
            if (encoderEglSurface != EGL14.EGL_NO_SURFACE) {
                runCatching { EGL14.eglDestroySurface(eglDisplay, encoderEglSurface) }
            }
            runCatching { videoEncoder.stop() }
            runCatching { videoEncoder.release() }
            runCatching { inputSurface?.release() }
            if (muxerStarted) {
                runCatching { muxer?.stop() }
            }
            runCatching { muxer?.release() }
        }
    }

    private fun resolveEncoderEglConfig(display: EGLDisplay, context: EGLContext): EGLConfig {
        val configIdArr = IntArray(1)
        if (EGL14.eglQueryContext(display, context, EGL14.EGL_CONFIG_ID, configIdArr, 0)) {
            val idAttribs = intArrayOf(
                EGL14.EGL_CONFIG_ID, configIdArr[0],
                EGL14.EGL_NONE,
            )
            val configs = arrayOfNulls<EGLConfig>(1)
            val numConfigs = IntArray(1)
            if (EGL14.eglChooseConfig(display, idAttribs, 0, configs, 0, 1, numConfigs, 0) &&
                numConfigs[0] > 0 && configs[0] != null
            ) {
                return configs[0]!!
            }
        }

        val fallbackAttribs = intArrayOf(
            EGL14.EGL_RED_SIZE, 8,
            EGL14.EGL_GREEN_SIZE, 8,
            EGL14.EGL_BLUE_SIZE, 8,
            EGL14.EGL_ALPHA_SIZE, 8,
            EGL14.EGL_RENDERABLE_TYPE, 0x0040, // EGL_OPENGL_ES3_BIT_KHR
            EGL_RECORDABLE_ANDROID, 1,
            EGL14.EGL_NONE,
        )
        val configs = arrayOfNulls<EGLConfig>(1)
        val numConfigs = IntArray(1)
        check(
            EGL14.eglChooseConfig(display, fallbackAttribs, 0, configs, 0, 1, numConfigs, 0) &&
                numConfigs[0] > 0 && configs[0] != null
        ) {
            "Failed to find compatible EGLConfig for MediaCodec Surface"
        }
        return configs[0]!!
    }

    private fun writePreEncodedAudioToMuxer(
        muxer: MediaMuxer,
        audioTrackIndex: Int,
        packetFile: File,
    ) {
        val info = MediaCodec.BufferInfo()
        var scratch = ByteBuffer.allocateDirect(16384)
        DataInputStream(BufferedInputStream(FileInputStream(packetFile))).use { dis ->
            while (true) {
                val size = try {
                    dis.readInt()
                } catch (_: EOFException) {
                    break
                }
                val ptsUs = dis.readLong()
                val flags = dis.readInt()
                val bytes = ByteArray(size)
                dis.readFully(bytes)
                if (scratch.capacity() < size) {
                    scratch = ByteBuffer.allocateDirect(size)
                }
                scratch.clear()
                scratch.put(bytes)
                scratch.flip()
                info.set(0, size, ptsUs, flags)
                muxer.writeSampleData(audioTrackIndex, scratch, info)
            }
        }
    }

    private fun writeTempToSaf(context: Context, srcFile: File, destUri: Uri) {
        context.contentResolver.openOutputStream(destUri)?.use { out ->
            FileInputStream(srcFile).use { input ->
                input.copyTo(out, bufferSize = 64 * 1024)
            }
        } ?: error("Failed to open destination file for writing")
    }

    private fun publishToMediaStore(context: Context, srcFile: File, fileName: String): Pair<Uri, String> {
        val resolver = context.contentResolver
        val relPath = "${Environment.DIRECTORY_MOVIES}/Iota Studio"
        val values = ContentValues().apply {
            put(MediaStore.Video.Media.DISPLAY_NAME, fileName)
            put(MediaStore.Video.Media.MIME_TYPE, "video/mp4")
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                put(MediaStore.Video.Media.RELATIVE_PATH, relPath)
                put(MediaStore.Video.Media.IS_PENDING, 1)
            }
        }
        val uri = resolver.insert(MediaStore.Video.Media.EXTERNAL_CONTENT_URI, values)
            ?: error("Failed to create MediaStore video entry")

        try {
            resolver.openOutputStream(uri)?.use { out ->
                FileInputStream(srcFile).use { input ->
                    input.copyTo(out, bufferSize = 64 * 1024)
                }
            } ?: error("Failed to open MediaStore output stream")

            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                val doneValues = ContentValues().apply {
                    put(MediaStore.Video.Media.IS_PENDING, 0)
                }
                resolver.update(uri, doneValues, null, null)
            }
            return uri to "$relPath/$fileName"
        } catch (t: Throwable) {
            runCatching { resolver.delete(uri, null, null) }
            throw t
        }
    }
}
