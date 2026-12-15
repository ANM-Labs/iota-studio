package dev.vorlie.iotastudio

import android.content.Context
import android.media.AudioFormat
import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import android.net.Uri
import android.os.Build
import java.nio.ByteOrder

data class DecodedAudioPcm(
    val interleavedStereo: FloatArray,
    val sampleRate: Int,
    val channels: Int,
)

/**
 * Decodes any Android-supported audio container/codec (AAC, M4A, Opus, OGG, MP3, FLAC, WAV,
 * or audio track from MP4/MKV) into normalized interleaved stereo float PCM [-1, 1]
 * using the platform MediaExtractor + MediaCodec APIs.
 */
object AndroidAudioDecoder {
    private const val MAX_DURATION_SEC = 720 // 12 minutes safety cap (~250 MB stereo float max)

    fun decodeUri(context: Context, uri: Uri): DecodedAudioPcm {
        val chunks = ArrayList<FloatArray>(16)
        var totalSamples = 0
        var outRate = 44100
        decodeUriProgressive(
            context = context,
            uri = uri,
            onFirstChunk = { pcm, sr ->
                outRate = sr
                chunks.add(pcm)
                totalSamples += pcm.size
                true
            },
            onNextChunk = { pcm ->
                chunks.add(pcm)
                totalSamples += pcm.size
                true
            }
        )
        require(totalSamples > 0) { "Decoded audio stream was empty" }
        val merged = FloatArray(totalSamples)
        var offset = 0
        for (c in chunks) {
            c.copyInto(merged, destinationOffset = offset)
            offset += c.size
        }
        return DecodedAudioPcm(interleavedStereo = merged, sampleRate = outRate, channels = 2)
    }

    /**
     * Streams decoded stereo float PCM in chunks so playback can start after ~3 seconds of audio
     * while the remainder of the track finishes decoding in the background.
     */
    fun decodeUriProgressive(
        context: Context,
        uri: Uri,
        onFirstChunk: (pcm: FloatArray, sampleRate: Int) -> Boolean,
        onNextChunk: (pcm: FloatArray) -> Boolean,
    ) {
        val extractor = MediaExtractor()
        var codec: MediaCodec? = null
        try {
            extractor.setDataSource(context, uri, null)

            var audioTrackIndex = -1
            var inputFormat: MediaFormat? = null
            for (i in 0 until extractor.trackCount) {
                val fmt = extractor.getTrackFormat(i)
                val mime = fmt.getString(MediaFormat.KEY_MIME) ?: continue
                if (mime.startsWith("audio/")) {
                    audioTrackIndex = i
                    inputFormat = fmt
                    break
                }
            }
            require(audioTrackIndex >= 0 && inputFormat != null) {
                "No audio track found in selected file"
            }

            extractor.selectTrack(audioTrackIndex)
            val mime = inputFormat.getString(MediaFormat.KEY_MIME)!!
            var sampleRate = inputFormat.getInteger(MediaFormat.KEY_SAMPLE_RATE)
            var channels = inputFormat.getInteger(MediaFormat.KEY_CHANNEL_COUNT).coerceAtLeast(1)
            var pcmEncoding = AudioFormat.ENCODING_PCM_16BIT

            val maxFrames = sampleRate.toLong() * MAX_DURATION_SEC
            val firstChunkTargetSamples = sampleRate * 2 * 3   // ~3s stereo for instant start
            val nextChunkTargetSamples = sampleRate * 2 * 15   // ~15s stereo per background batch

            val pending = ArrayList<FloatArray>(64)
            var pendingSamples = 0
            var totalStereoFrames = 0L
            var sentFirst = false
            var aborted = false

            fun flushChunk(finalFlush: Boolean) {
                if (pendingSamples <= 0 || aborted) return
                val merged = FloatArray(pendingSamples)
                var offset = 0
                for (c in pending) {
                    c.copyInto(merged, destinationOffset = offset)
                    offset += c.size
                }
                pending.clear()
                pendingSamples = 0
                val keepGoing = if (!sentFirst) {
                    sentFirst = true
                    onFirstChunk(merged, sampleRate)
                } else {
                    onNextChunk(merged)
                }
                if (!keepGoing) {
                    aborted = true
                }
                if (finalFlush) {
                    pending.clear()
                }
            }

            codec = MediaCodec.createDecoderByType(mime)
            codec.configure(inputFormat, null, null, 0)
            codec.start()

            val bufferInfo = MediaCodec.BufferInfo()
            var inputDone = false
            var outputDone = false

            while (!outputDone && !aborted) {
                if (!inputDone) {
                    val inIdx = codec.dequeueInputBuffer(2_000L)
                    if (inIdx >= 0) {
                        val inBuf = codec.getInputBuffer(inIdx)!!
                        val sampleSize = extractor.readSampleData(inBuf, 0)
                        if (sampleSize < 0) {
                            codec.queueInputBuffer(inIdx, 0, 0, 0L, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                            inputDone = true
                        } else {
                            val pts = extractor.sampleTime.coerceAtLeast(0L)
                            codec.queueInputBuffer(inIdx, 0, sampleSize, pts, 0)
                            extractor.advance()
                        }
                    }
                }

                val outIdx = codec.dequeueOutputBuffer(bufferInfo, 2_000L)
                when {
                    outIdx == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                        val outFmt = codec.outputFormat
                        if (outFmt.containsKey(MediaFormat.KEY_SAMPLE_RATE)) {
                            sampleRate = outFmt.getInteger(MediaFormat.KEY_SAMPLE_RATE)
                        }
                        if (outFmt.containsKey(MediaFormat.KEY_CHANNEL_COUNT)) {
                            channels = outFmt.getInteger(MediaFormat.KEY_CHANNEL_COUNT).coerceAtLeast(1)
                        }
                        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N &&
                            outFmt.containsKey(MediaFormat.KEY_PCM_ENCODING)
                        ) {
                            pcmEncoding = outFmt.getInteger(MediaFormat.KEY_PCM_ENCODING)
                        }
                    }
                    outIdx >= 0 -> {
                        val outBuf = codec.getOutputBuffer(outIdx)
                        if (outBuf != null && bufferInfo.size > 0) {
                            outBuf.position(bufferInfo.offset)
                            outBuf.limit(bufferInfo.offset + bufferInfo.size)
                            val slice = outBuf.slice().order(ByteOrder.LITTLE_ENDIAN)
                            var frameCount = 0
                            var stereo: FloatArray? = null
                            when (pcmEncoding) {
                                AudioFormat.ENCODING_PCM_FLOAT -> {
                                    val floatBuf = slice.asFloatBuffer()
                                    frameCount = floatBuf.remaining() / channels
                                    if (frameCount > 0) {
                                        val arr = FloatArray(frameCount * 2)
                                        if (channels == 1) {
                                            for (f in 0 until frameCount) {
                                                val s = floatBuf.get(f).coerceIn(-1.0f, 1.0f)
                                                arr[f * 2] = s
                                                arr[f * 2 + 1] = s
                                            }
                                        } else {
                                            for (f in 0 until frameCount) {
                                                val base = f * channels
                                                arr[f * 2] = floatBuf.get(base).coerceIn(-1.0f, 1.0f)
                                                arr[f * 2 + 1] = floatBuf.get(base + 1).coerceIn(-1.0f, 1.0f)
                                            }
                                        }
                                        stereo = arr
                                    }
                                }
                                AudioFormat.ENCODING_PCM_8BIT -> {
                                    frameCount = slice.remaining() / channels
                                    if (frameCount > 0) {
                                        val arr = FloatArray(frameCount * 2)
                                        val invScale = 1.0f / 128.0f
                                        if (channels == 1) {
                                            for (f in 0 until frameCount) {
                                                val s = ((slice.get(f).toInt() and 0xFF) - 128) * invScale
                                                arr[f * 2] = s
                                                arr[f * 2 + 1] = s
                                            }
                                        } else {
                                            for (f in 0 until frameCount) {
                                                val base = f * channels
                                                arr[f * 2] = ((slice.get(base).toInt() and 0xFF) - 128) * invScale
                                                arr[f * 2 + 1] = ((slice.get(base + 1).toInt() and 0xFF) - 128) * invScale
                                            }
                                        }
                                        stereo = arr
                                    }
                                }
                                else -> {
                                    val shortBuf = slice.asShortBuffer()
                                    frameCount = shortBuf.remaining() / channels
                                    if (frameCount > 0) {
                                        val arr = FloatArray(frameCount * 2)
                                        val invScale = 1.0f / 32768.0f
                                        if (channels == 1) {
                                            for (f in 0 until frameCount) {
                                                val s = shortBuf.get(f) * invScale
                                                arr[f * 2] = s
                                                arr[f * 2 + 1] = s
                                            }
                                        } else {
                                            for (f in 0 until frameCount) {
                                                val base = f * channels
                                                arr[f * 2] = shortBuf.get(base) * invScale
                                                arr[f * 2 + 1] = shortBuf.get(base + 1) * invScale
                                            }
                                        }
                                        stereo = arr
                                    }
                                }
                            }
                            if (stereo != null && frameCount > 0) {
                                pending.add(stereo)
                                pendingSamples += stereo.size
                                totalStereoFrames += frameCount.toLong()
                            }
                        }
                        codec.releaseOutputBuffer(outIdx, false)
                        val target = if (!sentFirst) firstChunkTargetSamples else nextChunkTargetSamples
                        if (pendingSamples >= target) {
                            flushChunk(finalFlush = false)
                        }
                        if ((bufferInfo.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0 ||
                            totalStereoFrames >= maxFrames
                        ) {
                            outputDone = true
                        }
                    }
                }
            }

            flushChunk(finalFlush = true)
            require(sentFirst || aborted) { "Decoded audio stream was empty" }
        } finally {
            try {
                codec?.stop()
                codec?.release()
            } catch (_: Exception) {
            }
            try {
                extractor.release()
            } catch (_: Exception) {
            }
        }
    }
}
