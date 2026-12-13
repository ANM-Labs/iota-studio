package dev.vorlie.iotastudio

import android.media.MediaFormat
import android.os.Build
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.displayCutoutPadding
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableDoubleStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

private val ExpBg = Color(0xFF0B0D12)
private val ExpCard = Color(0xFF141824)
private val ExpBorder = Color(0xFF283146)
private val ExpAccent = Color(0xFF38D4FF)
private val ExpText = Color(0xFFF1F5F9)
private val ExpMuted = Color(0xFF94A3B8)
private val ExpOk = Color(0xFF34D399)
private val ExpErr = Color(0xFFFF6B6B)

private data class ExportResPreset(val label: String, val width: Int, val height: Int)

private val ExportResPresets = listOf(
    ExportResPreset("720p", 1280, 720),
    ExportResPreset("1080p", 1920, 1080),
    ExportResPreset("Vertical", 1080, 1920),
    ExportResPreset("Square", 1080, 1080),
)

@Composable
fun ExportScreen(
    windowMetrics: StudioWindowMetrics,
    activePresetLabel: String,
    trackDurationSec: Double,
    hasAudioTrack: Boolean,
    isExporting: Boolean,
    progress: ExportProgress?,
    result: ExportResult?,
    onStartGalleryExport: (ExportConfig) -> Unit,
    onStartSafExport: (ExportConfig) -> Unit,
    onCancelExport: () -> Unit,
    onShareResult: (ExportResult) -> Unit,
    onClearResult: () -> Unit,
    onBack: () -> Unit,
) {
    val safeTrackDur = max(1.0, trackDurationSec)
    val hevcSupported = remember { AndroidVideoExporter.isCodecSupported(MediaFormat.MIMETYPE_VIDEO_HEVC) }

    var resIndex by remember { mutableIntStateOf(0) }
    var fps by remember { mutableIntStateOf(30) }
    var useHevc by remember { mutableStateOf(false) }
    var bitrateMbps by remember { mutableIntStateOf(16) }
    var rangeMode by remember { mutableIntStateOf(1) } // 0 = Full, 1 = First 10s, 2 = Custom
    var customStartSec by remember { mutableDoubleStateOf(0.0) }
    var customDurSec by remember { mutableDoubleStateOf(min(10.0, safeTrackDur)) }
    var includeAudio by remember { mutableStateOf(hasAudioTrack) }
    var fxaaEnabled by remember { mutableStateOf(true) }

    val selectedRes = ExportResPresets[resIndex]
    val resolvedStart = when (rangeMode) {
        2 -> customStartSec.coerceIn(0.0, max(0.0, safeTrackDur - 1.0))
        else -> 0.0
    }
    val resolvedDuration = when (rangeMode) {
        0 -> safeTrackDur
        1 -> min(10.0, safeTrackDur)
        else -> customDurSec.coerceIn(1.0, max(1.0, safeTrackDur - resolvedStart))
    }

    fun buildConfig(): ExportConfig {
        val cleanName = activePresetLabel.lowercase()
            .replace(Regex("[^a-z0-9]+"), "_")
            .trim('_')
            .ifBlank { "iota_export" }
        val stamp = (System.currentTimeMillis() / 1000L) % 100000L
        return ExportConfig(
            width = selectedRes.width,
            height = selectedRes.height,
            fps = fps,
            bitrateBps = bitrateMbps * 1_000_000,
            codecMime = if (useHevc && hevcSupported) MediaFormat.MIMETYPE_VIDEO_HEVC else MediaFormat.MIMETYPE_VIDEO_AVC,
            startSec = resolvedStart,
            durationSec = resolvedDuration,
            includeAudio = includeAudio && hasAudioTrack,
            fxaa = fxaaEnabled,
            outputFileName = "${cleanName}_${selectedRes.width}x${selectedRes.height}_${fps}fps_${stamp}.mp4",
        )
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(ExpBg)
            .statusBarsPadding()
            .navigationBarsPadding()
            .displayCutoutPadding(),
        contentAlignment = Alignment.TopCenter
    ) {
        Column(
            modifier = Modifier
                .then(
                    if (windowMetrics.isTablet) Modifier.widthIn(max = windowMetrics.pageMaxWidth)
                    else Modifier.fillMaxWidth()
                )
                .fillMaxSize()
                .padding(horizontal = 14.dp, vertical = 10.dp)
        ) {
            // Header
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Surface(
                    onClick = { if (!isExporting) onBack() },
                    color = ExpCard,
                    shape = RoundedCornerShape(8.dp),
                    border = BorderStroke(1.dp, ExpBorder)
                ) {
                    Icon(
                        imageVector = StudioIcons.ArrowLeft,
                        contentDescription = "Back",
                        tint = if (isExporting) ExpMuted else ExpText,
                        modifier = Modifier
                            .padding(horizontal = 9.dp, vertical = 6.dp)
                            .size(16.dp)
                    )
                }
                Spacer(modifier = Modifier.width(10.dp))
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = "EXPORT VIDEO",
                        color = ExpText,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.Bold,
                        letterSpacing = 1.3.sp
                    )
                    Text(
                        text = "$activePresetLabel • Hardware MediaCodec MP4",
                        color = ExpMuted,
                        fontSize = 11.sp,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }
            }

            Spacer(modifier = Modifier.height(12.dp))

            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                // Active export progress card
                if (isExporting && progress != null) {
                    val frac = (progress.frame.toFloat() / max(1, progress.totalFrames).toFloat()).coerceIn(0f, 1f)
                    Surface(
                        color = ExpCard,
                        shape = RoundedCornerShape(12.dp),
                        border = BorderStroke(1.dp, ExpAccent),
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Column(
                            modifier = Modifier.padding(14.dp),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.SpaceBetween,
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Text(
                                    text = progress.stageLabel,
                                    color = ExpAccent,
                                    fontSize = 13.sp,
                                    fontWeight = FontWeight.SemiBold
                                )
                                Text(
                                    text = "${(frac * 100f).roundToInt()}%",
                                    color = ExpText,
                                    fontFamily = FontFamily.Monospace,
                                    fontSize = 12.sp,
                                    fontWeight = FontWeight.Bold
                                )
                            }
                            LinearProgressIndicator(
                                progress = { frac },
                                color = ExpAccent,
                                trackColor = ExpBorder,
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .height(6.dp)
                            )
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.SpaceBetween
                            ) {
                                Text(
                                    text = "Frame ${progress.frame} / ${progress.totalFrames}",
                                    color = ExpMuted,
                                    fontFamily = FontFamily.Monospace,
                                    fontSize = 11.sp
                                )
                                val statsStr = if (progress.encodingFps > 0.1f) {
                                    "${String.format("%.1f", progress.encodingFps)} fps • ETA ${progress.etaSec.roundToInt()}s"
                                } else {
                                    "Preparing..."
                                }
                                Text(
                                    text = statsStr,
                                    color = ExpMuted,
                                    fontFamily = FontFamily.Monospace,
                                    fontSize = 11.sp
                                )
                            }
                            OutlinedButton(
                                onClick = onCancelExport,
                                shape = RoundedCornerShape(9.dp),
                                border = BorderStroke(1.dp, ExpErr.copy(alpha = 0.7f)),
                                colors = ButtonDefaults.outlinedButtonColors(
                                    containerColor = ExpErr.copy(alpha = 0.12f),
                                    contentColor = ExpErr
                                ),
                                modifier = Modifier.fillMaxWidth()
                            ) {
                                Text("Cancel Export", fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
                            }
                        }
                    }
                }

                // Result card
                if (!isExporting && result != null) {
                    val borderCol = if (result.success) ExpOk else ExpErr
                    Surface(
                        color = ExpCard,
                        shape = RoundedCornerShape(12.dp),
                        border = BorderStroke(1.dp, borderCol),
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Column(
                            modifier = Modifier.padding(14.dp),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            Text(
                                text = if (result.success) "Export Complete" else "Export Failed",
                                color = borderCol,
                                fontSize = 14.sp,
                                fontWeight = FontWeight.Bold
                            )
                            if (result.success) {
                                val mb = result.fileSizeBytes / (1024.0 * 1024.0)
                                Text(
                                    text = "Saved to ${result.displayPath}",
                                    color = ExpText,
                                    fontSize = 12.sp
                                )
                                Text(
                                    text = String.format(
                                        "%.2f MB • %.1fs video • rendered in %.1fs",
                                        mb,
                                        result.durationSec,
                                        result.elapsedSec
                                    ),
                                    color = ExpMuted,
                                    fontFamily = FontFamily.Monospace,
                                    fontSize = 11.sp
                                )
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                                ) {
                                    if (result.outputUri != null) {
                                        OutlinedButton(
                                            onClick = { onShareResult(result) },
                                            shape = RoundedCornerShape(9.dp),
                                            border = BorderStroke(1.dp, ExpAccent),
                                            colors = ButtonDefaults.outlinedButtonColors(
                                                containerColor = ExpAccent.copy(alpha = 0.14f),
                                                contentColor = ExpAccent
                                            ),
                                            modifier = Modifier.weight(1f)
                                        ) {
                                            Icon(
                                                imageVector = StudioIcons.Share,
                                                contentDescription = null,
                                                tint = ExpAccent,
                                                modifier = Modifier.size(14.dp)
                                            )
                                            Spacer(modifier = Modifier.width(6.dp))
                                            Text("Share MP4", fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
                                        }
                                    }
                                    OutlinedButton(
                                        onClick = onClearResult,
                                        shape = RoundedCornerShape(9.dp),
                                        border = BorderStroke(1.dp, ExpBorder),
                                        colors = ButtonDefaults.outlinedButtonColors(contentColor = ExpText),
                                        modifier = Modifier.weight(1f)
                                    ) {
                                        Text("Done", fontSize = 12.sp)
                                    }
                                }
                            } else {
                                Text(
                                    text = result.errorMessage.ifBlank { "Unknown export error" },
                                    color = ExpText,
                                    fontSize = 12.sp
                                )
                                OutlinedButton(
                                    onClick = onClearResult,
                                    shape = RoundedCornerShape(9.dp),
                                    border = BorderStroke(1.dp, ExpBorder),
                                    colors = ButtonDefaults.outlinedButtonColors(contentColor = ExpText)
                                ) {
                                    Text("Dismiss", fontSize = 12.sp)
                                }
                            }
                        }
                    }
                }

                // Resolution
                ExportSectionCard(title = "RESOLUTION") {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        ExportResPresets.forEachIndexed { idx, preset ->
                            ExportChip(
                                label = preset.label,
                                selected = resIndex == idx,
                                enabled = !isExporting,
                                onClick = { resIndex = idx },
                                modifier = Modifier.weight(1f)
                            )
                        }
                    }
                    Text(
                        text = "${selectedRes.width} × ${selectedRes.height}",
                        color = ExpMuted,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 11.sp
                    )
                }

                // Frame rate & Codec
                ExportSectionCard(title = "FORMAT & CODEC") {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        ExportChip("30 FPS", fps == 30, !isExporting, { fps = 30 }, Modifier.weight(1f))
                        ExportChip("60 FPS", fps == 60, !isExporting, { fps = 60 }, Modifier.weight(1f))
                        ExportChip("H.264", !useHevc, !isExporting, { useHevc = false }, Modifier.weight(1f))
                        if (hevcSupported) {
                            ExportChip("H.265", useHevc, !isExporting, { useHevc = true }, Modifier.weight(1f))
                        }
                    }
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        listOf(8, 16, 24).forEach { mbps ->
                            ExportChip(
                                label = "$mbps Mbps",
                                selected = bitrateMbps == mbps,
                                enabled = !isExporting,
                                onClick = { bitrateMbps = mbps },
                                modifier = Modifier.weight(1f)
                            )
                        }
                    }
                }

                // Time Range
                ExportSectionCard(title = "TIME RANGE") {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        ExportChip("Full (${safeTrackDur.roundToInt()}s)", rangeMode == 0, !isExporting, { rangeMode = 0 }, Modifier.weight(1f))
                        ExportChip("First 10s", rangeMode == 1, !isExporting, { rangeMode = 1 }, Modifier.weight(1f))
                        ExportChip("Custom", rangeMode == 2, !isExporting, { rangeMode = 2 }, Modifier.weight(1f))
                    }
                    if (rangeMode == 2) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            ExportStepper(
                                label = "Start",
                                valueText = "${resolvedStart.roundToInt()}s",
                                enabled = !isExporting,
                                onDec = { customStartSec = max(0.0, customStartSec - 1.0) },
                                onInc = { customStartSec = min(max(0.0, safeTrackDur - 1.0), customStartSec + 1.0) },
                                modifier = Modifier.weight(1f)
                            )
                            ExportStepper(
                                label = "Length",
                                valueText = "${resolvedDuration.roundToInt()}s",
                                enabled = !isExporting,
                                onDec = { customDurSec = max(1.0, customDurSec - 1.0) },
                                onInc = { customDurSec = min(max(1.0, safeTrackDur - resolvedStart), customDurSec + 1.0) },
                                modifier = Modifier.weight(1f)
                            )
                        }
                    }
                }

                // Audio & Quality toggles
                ExportSectionCard(title = "OPTIONS") {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Column {
                            Text("Include Audio (AAC 192k)", color = ExpText, fontSize = 13.sp, fontWeight = FontWeight.Medium)
                            Text(
                                text = if (hasAudioTrack) "Mux active track audio into MP4" else "No audio track loaded (video-only)",
                                color = ExpMuted,
                                fontSize = 11.sp
                            )
                        }
                        Switch(
                            checked = includeAudio && hasAudioTrack,
                            enabled = hasAudioTrack && !isExporting,
                            onCheckedChange = { includeAudio = it },
                            colors = SwitchDefaults.colors(
                                checkedThumbColor = Color(0xFF04131A),
                                checkedTrackColor = ExpAccent
                            )
                        )
                    }
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Column {
                            Text("FXAA Anti-Aliasing", color = ExpText, fontSize = 13.sp, fontWeight = FontWeight.Medium)
                            Text("Smooth edges during offline export", color = ExpMuted, fontSize = 11.sp)
                        }
                        Switch(
                            checked = fxaaEnabled,
                            enabled = !isExporting,
                            onCheckedChange = { fxaaEnabled = it },
                            colors = SwitchDefaults.colors(
                                checkedThumbColor = Color(0xFF04131A),
                                checkedTrackColor = ExpAccent
                            )
                        )
                    }
                }

                // Action buttons
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                        OutlinedButton(
                            onClick = { onStartGalleryExport(buildConfig()) },
                            enabled = !isExporting,
                            shape = RoundedCornerShape(10.dp),
                            border = BorderStroke(1.dp, ExpAccent),
                            colors = ButtonDefaults.outlinedButtonColors(
                                containerColor = ExpAccent.copy(alpha = 0.16f),
                                contentColor = ExpAccent
                            ),
                            contentPadding = PaddingValues(vertical = 12.dp),
                            modifier = Modifier.weight(1.3f)
                        ) {
                            Text("Export to Gallery", fontSize = 13.sp, fontWeight = FontWeight.Bold)
                        }
                    }
                    OutlinedButton(
                        onClick = { onStartSafExport(buildConfig()) },
                        enabled = !isExporting,
                        shape = RoundedCornerShape(10.dp),
                        border = BorderStroke(1.dp, ExpBorder),
                        colors = ButtonDefaults.outlinedButtonColors(contentColor = ExpText),
                        contentPadding = PaddingValues(vertical = 12.dp),
                        modifier = Modifier.weight(1f)
                    ) {
                        Text("Save As…", fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                    }
                }

                Spacer(modifier = Modifier.height(12.dp))
            }
        }
    }
}

@Composable
private fun ExportSectionCard(
    title: String,
    content: @Composable () -> Unit,
) {
    Surface(
        color = ExpCard,
        shape = RoundedCornerShape(12.dp),
        border = BorderStroke(1.dp, ExpBorder),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(
            modifier = Modifier.padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Text(
                text = title,
                color = ExpMuted,
                fontSize = 11.sp,
                fontWeight = FontWeight.Bold,
                letterSpacing = 1.0.sp
            )
            content()
        }
    }
}

@Composable
private fun ExportChip(
    label: String,
    selected: Boolean,
    enabled: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Surface(
        onClick = { if (enabled) onClick() },
        color = if (selected) ExpAccent.copy(alpha = 0.16f) else ExpBg,
        shape = RoundedCornerShape(8.dp),
        border = BorderStroke(1.dp, if (selected) ExpAccent else ExpBorder),
        modifier = modifier
    ) {
        Box(
            contentAlignment = Alignment.Center,
            modifier = Modifier.padding(horizontal = 6.dp, vertical = 9.dp)
        ) {
            Text(
                text = label,
                color = if (selected) ExpAccent else ExpText,
                fontSize = 11.sp,
                fontWeight = if (selected) FontWeight.Bold else FontWeight.Medium,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
        }
    }
}

@Composable
private fun ExportStepper(
    label: String,
    valueText: String,
    enabled: Boolean,
    onDec: () -> Unit,
    onInc: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Surface(
        color = ExpBg,
        shape = RoundedCornerShape(8.dp),
        border = BorderStroke(1.dp, ExpBorder),
        modifier = modifier
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 8.dp, vertical = 6.dp),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Surface(
                onClick = { if (enabled) onDec() },
                color = ExpCard,
                shape = RoundedCornerShape(6.dp),
                border = BorderStroke(1.dp, ExpBorder)
            ) {
                Icon(
                    imageVector = StudioIcons.Minus,
                    contentDescription = "Decrease",
                    tint = ExpText,
                    modifier = Modifier
                        .padding(horizontal = 7.dp, vertical = 5.dp)
                        .size(13.dp)
                )
            }
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Text(label, color = ExpMuted, fontSize = 10.sp)
                Text(valueText, color = ExpText, fontFamily = FontFamily.Monospace, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
            }
            Surface(
                onClick = { if (enabled) onInc() },
                color = ExpCard,
                shape = RoundedCornerShape(6.dp),
                border = BorderStroke(1.dp, ExpBorder)
            ) {
                Icon(
                    imageVector = StudioIcons.Plus,
                    contentDescription = "Increase",
                    tint = ExpText,
                    modifier = Modifier
                        .padding(horizontal = 7.dp, vertical = 5.dp)
                        .size(13.dp)
                )
            }
        }
    }
}
