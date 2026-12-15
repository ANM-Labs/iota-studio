package dev.vorlie.iotastudio

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.content.pm.ActivityInfo
import android.net.Uri
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.provider.OpenableColumns
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.expandHorizontally
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkHorizontally
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideInVertically
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.slideOutVertically
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.displayCutoutPadding
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.math.roundToInt

private val StudioBg = Color(0xFF0B0D12)
private val StudioSurface = Color(0xD4121620)
private val StudioSurfaceSolid = Color(0xFF151A26)
private val StudioBorder = Color(0xFF283146)
private val StudioAccent = Color(0xFF38D4FF)
private val StudioText = Color(0xFFF1F5F9)
private val StudioMuted = Color(0xFF94A3B8)
private val StudioError = Color(0xFFFF6B6B)

private val IotaDarkColorScheme = darkColorScheme(
    primary = StudioAccent,
    onPrimary = Color(0xFF04131A),
    background = StudioBg,
    onBackground = StudioText,
    surface = StudioSurfaceSolid,
    onSurface = StudioText,
    outline = StudioBorder,
    error = StudioError,
)

private enum class ActiveView {
    Studio,
    Projects,
    AudioLibrary,
    Settings,
    Export,
}

private val BundledTemplates = listOf(
    BundledTemplateItem("particle_form", "Particle Form", "3D GPU particle field + HDR bloom", "particle_form.iota"),
    BundledTemplateItem("black_hole", "Black Hole", "Relativistic raymarch + 360° lensing (heavy)", "black_hole.iota"),
    BundledTemplateItem("beyond_sdr", "Beyond SDR", "HDR bloom & audio-reactive showcase", "beyond_sdr.iota"),
    BundledTemplateItem("blaze_halo", "Blaze Halo", "Radial audio spectrum halo", "blaze_halo.iota"),
)

private data class QualityPreset(val label: String, val maxEdge: Int)

private val QualityPresets = listOf(
    QualityPreset("720p", 1280),
    QualityPreset("480p", 854),
    QualityPreset("1080p", 1920),
    QualityPreset("Native", 0),
)

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge(
            statusBarStyle = SystemBarStyle.dark(android.graphics.Color.TRANSPARENT),
            navigationBarStyle = SystemBarStyle.dark(android.graphics.Color.TRANSPARENT),
        )

        setContent {
            MaterialTheme(colorScheme = IotaDarkColorScheme) {
                IotaPlayerScreen()
            }
        }
    }
}

@Composable
private fun IotaPlayerScreen() {
    val context = LocalContext.current
    val activity = context as? Activity
    val lifecycleOwner = LocalLifecycleOwner.current
    val scope = rememberCoroutineScope()
    val windowMetrics = rememberStudioWindowMetrics()
    val isLandscape = windowMetrics.isLandscape
    val isCompactWidth = windowMetrics.isCompactWidth

    var settings by remember { mutableStateOf(SettingsStore.load(context)) }
    val currentSettings by androidx.compose.runtime.rememberUpdatedState(settings)
    var activeView by remember { mutableStateOf(ActiveView.Studio) }
    var hudVisible by remember { mutableStateOf(true) }
    var inspectorOpen by remember { mutableStateOf(false) }
    var sceneSnapshot by remember { mutableStateOf(SceneSnapshot(0, emptyList())) }
    var recentProjects by remember { mutableStateOf(RecentProjectsStore.load(context)) }
    var isProjectDirty by remember { mutableStateOf(false) }

    var activePresetLabel by remember { mutableStateOf(BundledTemplates.first().label) }
    var activeAudioLabel by remember { mutableStateOf("65 Hz Synth Pulse (Muted)") }
    var statusMessage by remember { mutableStateOf<String?>(null) }
    var gpuInfo by remember { mutableStateOf("Initializing OpenGL ES 3.0...") }

    var fps by remember { mutableFloatStateOf(0f) }
    var activeParticles by remember { mutableIntStateOf(0) }
    var drawCalls by remember { mutableIntStateOf(0) }
    var renderW by remember { mutableIntStateOf(0) }
    var renderH by remember { mutableIntStateOf(0) }
    var currentTimeSec by remember { mutableFloatStateOf(0f) }
    var durationSec by remember { mutableFloatStateOf(16f) }
    var isPlaying by remember { mutableStateOf(true) }
    var wasPlayingBeforeBg by remember { mutableStateOf(false) }
    var isScrubbing by remember { mutableStateOf(false) }
    var scrubPosition by remember { mutableFloatStateOf(0f) }

    val glViewRef = remember { mutableStateOf<GLSurfaceView?>(null) }
    var audioDecodeJob by remember { mutableStateOf<Job?>(null) }
    var isExporting by remember { mutableStateOf(false) }
    var exportProgress by remember { mutableStateOf<ExportProgress?>(null) }
    var exportResult by remember { mutableStateOf<ExportResult?>(null) }
    var pendingSafExportConfig by remember { mutableStateOf<ExportConfig?>(null) }
    val exportCancelFlag = remember { java.util.concurrent.atomic.AtomicBoolean(false) }

    fun pushNativePerfSettings(s: AppSettings) {
        val qIdx = s.qualityIndex.coerceIn(0, QualityPresets.lastIndex)
        IotaNative.nativeSetRenderQuality(QualityPresets[qIdx].maxEdge)
        IotaNative.nativeSetPerfOptions(
            targetFps = s.resolvedTargetFps(),
            fxaa = s.fxaaEnabled,
            precompScale = s.resolvedPrecompScale(),
            forceSdr = s.fastSdrMode,
            cubemapInterval = 6,
            cubemapMaxFace = 256,
        )
    }

    fun applySettings(updated: AppSettings) {
        settings = updated
        SettingsStore.save(context, updated)
        pushNativePerfSettings(updated)
    }

    LaunchedEffect(settings.keepScreenOn, isExporting) {
        val win = activity?.window ?: return@LaunchedEffect
        if (settings.keepScreenOn || isExporting) {
            win.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        } else {
            win.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        }
    }

    LaunchedEffect(hudVisible, isLandscape, activeView) {
        val win = activity?.window ?: return@LaunchedEffect
        val controller = WindowCompat.getInsetsController(win, win.decorView)
        controller.systemBarsBehavior =
            WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        if (activeView == ActiveView.Studio && (!hudVisible || isLandscape)) {
            controller.hide(WindowInsetsCompat.Type.systemBars())
        } else {
            controller.show(WindowInsetsCompat.Type.systemBars())
        }
    }

    BackHandler(enabled = activeView != ActiveView.Studio || inspectorOpen) {
        if (isExporting) {
            // Stay on export screen while rendering; user can tap Cancel Export.
        } else if (activeView != ActiveView.Studio) {
            activeView = ActiveView.Studio
        } else if (inspectorOpen) {
            inspectorOpen = false
        }
    }

    fun refreshInspector() {
        try {
            sceneSnapshot = parseSceneSnapshot(IotaNative.nativeGetSceneJson())
            isProjectDirty = IotaNative.nativeCanUndoRedo().getOrElse(2) { false }
        } catch (_: Exception) {
        }
    }

    fun loadAssetTemplate(tpl: BundledTemplateItem) {
        try {
            val bytes = context.assets.open(tpl.assetFile).use { it.readBytes() }
            val err = IotaNative.nativeLoadProjectBytes(bytes)
            if (err.isEmpty()) {
                activePresetLabel = tpl.label
                isProjectDirty = false
                statusMessage = null
                refreshInspector()
            } else {
                statusMessage = "Load failed: $err"
            }
        } catch (e: Exception) {
            statusMessage = "Missing asset ${tpl.assetFile}: ${e.message}"
        }
    }

    fun loadProjectFromUri(uri: Uri, fallbackName: String = "Custom .iota") {
        try {
            try {
                context.contentResolver.takePersistableUriPermission(
                    uri,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION
                )
            } catch (_: Exception) {
            }
            val bytes = context.contentResolver.openInputStream(uri)?.use { it.readBytes() }
            if (bytes != null) {
                val err = IotaNative.nativeLoadProjectBytes(bytes)
                if (err.isEmpty()) {
                    val name = queryDisplayName(context, uri) ?: fallbackName
                    activePresetLabel = name
                    isProjectDirty = false
                    statusMessage = null
                    recentProjects = RecentProjectsStore.record(context, name, uri)
                    refreshInspector()
                } else {
                    statusMessage = "Project error: $err"
                }
            }
        } catch (e: Exception) {
            statusMessage = "Failed to read file: ${e.message}"
        }
    }

    fun decodeAndLoadAudio(uri: Uri, displayName: String) {
        audioDecodeJob?.cancel()
        statusMessage = "Loading $displayName..."
        audioDecodeJob = scope.launch {
            val err = withContext(Dispatchers.IO) {
                var trackRevision = -1L
                try {
                    AndroidAudioDecoder.decodeUriProgressive(
                        context = context,
                        uri = uri,
                        onFirstChunk = { pcm, sr ->
                            if (!isActive) return@decodeUriProgressive false
                            trackRevision = IotaNative.nativeLoadAudioPcmBegin(pcm, sr, 2, displayName)
                            if (trackRevision >= 0L) {
                                scope.launch {
                                    activeAudioLabel = displayName
                                    statusMessage = null
                                }
                                true
                            } else {
                                false
                            }
                        },
                        onNextChunk = { pcm ->
                            if (!isActive || trackRevision < 0L) return@decodeUriProgressive false
                            IotaNative.nativeAppendAudioPcmChunk(pcm, trackRevision)
                        }
                    )
                    if (trackRevision >= 0L) "" else "Failed to initialize PCM stream"
                } catch (_: Exception) {
                    if (!isActive) return@withContext ""
                    try {
                        val ext = displayName.substringAfterLast('.', "mp3").take(8)
                        val cached = File(context.cacheDir, "picked_audio.$ext")
                        context.contentResolver.openInputStream(uri)?.use { input ->
                            cached.outputStream().use { output -> input.copyTo(output) }
                        }
                        IotaNative.nativeLoadAudioFile(cached.absolutePath)
                    } catch (fallbackEx: Exception) {
                        fallbackEx.message ?: "Failed to decode audio"
                    }
                }
            }
            if (err.isNotEmpty()) {
                statusMessage = "Audio error: $err"
            } else {
                activeAudioLabel = displayName
                if (statusMessage?.startsWith("Loading ") == true) {
                    statusMessage = null
                }
            }
        }
    }

    val openProjectLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            activeView = ActiveView.Studio
            loadProjectFromUri(uri)
        }
    }

    val saveProjectLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.CreateDocument("application/octet-stream")
    ) { uri: Uri? ->
        if (uri != null) {
            scope.launch {
                val err = withContext(Dispatchers.IO) {
                    val tmp = File(context.cacheDir, "export_project.iota")
                    val nativeErr = IotaNative.nativeSaveProjectToPath(tmp.absolutePath)
                    if (nativeErr.isNotEmpty()) {
                        nativeErr
                    } else {
                        try {
                            context.contentResolver.openOutputStream(uri)?.use { out ->
                                tmp.inputStream().use { inp -> inp.copyTo(out) }
                                ""
                            } ?: "Could not open destination file"
                        } catch (e: Exception) {
                            e.message ?: "Failed to write .iota"
                        } finally {
                            tmp.delete()
                        }
                    }
                }
                if (err.isEmpty()) {
                    val savedName = queryDisplayName(context, uri) ?: activePresetLabel
                    activePresetLabel = savedName
                    isProjectDirty = false
                    recentProjects = RecentProjectsStore.record(context, savedName, uri)
                    statusMessage = null
                    activeView = ActiveView.Studio
                } else {
                    statusMessage = "Save failed: $err"
                }
            }
        }
    }

    fun startVideoExport(config: ExportConfig, safUri: Uri?) {
        val glView = glViewRef.value
        if (glView == null) {
            exportResult = ExportResult(success = false, errorMessage = "GL surface is not ready")
            return
        }
        IotaNative.nativeSetPlaying(false)
        isPlaying = false
        exportCancelFlag.set(false)
        isExporting = true
        exportResult = null
        exportProgress = ExportProgress(0, (config.durationSec * config.fps).roundToInt().coerceAtLeast(1), "Starting export...", 0f, 0f)
        scope.launch {
            val res = withContext(Dispatchers.IO) {
                AndroidVideoExporter.export(
                    context = context,
                    glSurfaceView = glView,
                    config = config,
                    safDestinationUri = safUri,
                    cancelFlag = exportCancelFlag,
                    onProgress = { prog ->
                        scope.launch(Dispatchers.Main.immediate) {
                            exportProgress = prog
                        }
                    },
                )
            }
            isExporting = false
            exportResult = res
        }
    }

    val saveVideoLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.CreateDocument("video/mp4")
    ) { uri: Uri? ->
        val cfg = pendingSafExportConfig
        pendingSafExportConfig = null
        if (uri != null && cfg != null) {
            startVideoExport(cfg, uri)
        }
    }

    val openAudioLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            val displayName = queryDisplayName(context, uri) ?: "Audio Track"
            activeView = ActiveView.Studio
            decodeAndLoadAudio(uri, displayName)
        }
    }

    DisposableEffect(lifecycleOwner, settings.pauseAudioInBackground) {
        val observer = LifecycleEventObserver { _, event ->
            when (event) {
                Lifecycle.Event.ON_RESUME -> {
                    glViewRef.value?.onResume()
                    if (settings.pauseAudioInBackground && wasPlayingBeforeBg) {
                        wasPlayingBeforeBg = false
                        IotaNative.nativeSetPlaying(true)
                    }
                }
                Lifecycle.Event.ON_PAUSE -> {
                    glViewRef.value?.onPause()
                    if (settings.pauseAudioInBackground && isPlaying) {
                        wasPlayingBeforeBg = true
                        IotaNative.nativeSetPlaying(false)
                    }
                }
                else -> Unit
            }
        }
        lifecycleOwner.lifecycle.addObserver(observer)
        onDispose {
            lifecycleOwner.lifecycle.removeObserver(observer)
        }
    }

    Box(modifier = Modifier.fillMaxSize().background(StudioBg)) {
        val bottomDrawerFraction = if (windowMetrics.screenHeightDp < 680) 0.46f else 0.42f
        val bottomDrawerVisible = !windowMetrics.usesSideInspector &&
            settings.mobileInspectorStyle == 1 &&
            inspectorOpen &&
            hudVisible &&
            activeView == ActiveView.Studio

        // Primary Studio Viewport (always mounted so EGL context stays warm)
        Row(
            modifier = Modifier
                .fillMaxSize()
                .background(StudioBg)
        ) {
            Box(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxHeight()
            ) {
                AndroidView(
                    modifier = Modifier
                        .fillMaxSize()
                        .then(
                            if (bottomDrawerVisible) {
                                Modifier
                                    .statusBarsPadding()
                                    .navigationBarsPadding()
                                    .padding(
                                        top = 56.dp,
                                        bottom = (windowMetrics.screenHeightDp * bottomDrawerFraction).dp + 92.dp
                                    )
                            } else {
                                Modifier
                            }
                        )
                        .pointerInput(Unit) {
                            detectTapGestures(onTap = { hudVisible = !hudVisible })
                        }
                        .pointerInput(Unit) {
                            detectDragGestures { change, dragAmount ->
                                change.consume()
                                IotaNative.nativeOrbitCamera(
                                    deltaYawDeg = dragAmount.x * 0.28f,
                                    deltaPitchDeg = dragAmount.y * 0.22f
                                )
                            }
                        },
                    factory = { ctx ->
                        GLSurfaceView(ctx).apply {
                            setEGLContextClientVersion(3)
                            setEGLConfigChooser(8, 8, 8, 8, 0, 0)
                            preserveEGLContextOnPause = true
                            setRenderer(object : GLSurfaceView.Renderer {
                                private var lastUiUpdateMs = 0L
                                private var loadedInitialTemplate = false

                                override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                                    IotaNative.nativeSetCacheDir(
                                        File(ctx.cacheDir, "shader_cache").absolutePath
                                    )
                                    val ok = IotaNative.nativeInit()
                                    if (ok) {
                                        pushNativePerfSettings(currentSettings)
                                        val info = IotaNative.nativeGetGpuInfo()
                                        post { gpuInfo = info }
                                        if (!loadedInitialTemplate) {
                                            loadedInitialTemplate = true
                                            try {
                                                val first = BundledTemplates.first()
                                                val bytes = ctx.assets.open(first.assetFile).use { it.readBytes() }
                                                val err = IotaNative.nativeLoadProjectBytes(bytes)
                                                post {
                                                    if (err.isNotEmpty()) {
                                                        statusMessage = "Initial preset error: $err"
                                                    } else {
                                                        refreshInspector()
                                                    }
                                                }
                                            } catch (e: Exception) {
                                                post { statusMessage = "Asset error: ${e.message}" }
                                            }
                                        }
                                    } else {
                                        post { statusMessage = "OpenGL ES 3.0 initialization failed" }
                                    }
                                }

                                override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                                    IotaNative.nativeResize(width, height)
                                }

                                override fun onDrawFrame(gl: GL10?) {
                                    val stats = IotaNative.nativeRenderFrame()
                                    val now = System.currentTimeMillis()
                                    if (now - lastUiUpdateMs >= 100L && stats.size >= 8) {
                                        lastUiUpdateMs = now
                                        post {
                                            fps = stats[0]
                                            activeParticles = stats[1].roundToInt()
                                            drawCalls = stats[2].roundToInt()
                                            if (!isScrubbing) {
                                                currentTimeSec = stats[3]
                                            }
                                            durationSec = stats[4].coerceAtLeast(0.1f)
                                            isPlaying = stats[5] > 0.5f
                                            renderW = stats[6].roundToInt()
                                            renderH = stats[7].roundToInt()
                                        }
                                    }
                                }
                            })
                            renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
                            glViewRef.value = this
                        }
                    }
                )

                // Translucent Studio HUD Overlay
                androidx.compose.animation.AnimatedVisibility(
                    visible = hudVisible && activeView == ActiveView.Studio,
                    enter = fadeIn(),
                    exit = fadeOut(),
                    modifier = Modifier.fillMaxSize()
                ) {
                    Box(modifier = Modifier.fillMaxSize()) {
                        // Unified single-row studio top bar
                        Column(
                            modifier = Modifier
                                .align(Alignment.TopCenter)
                                .fillMaxWidth()
                                .background(
                                    Brush.verticalGradient(
                                        listOf(Color(0xD9090B10), Color(0x70090B10), Color.Transparent)
                                    )
                                )
                                .then(
                                    if (isLandscape) {
                                        Modifier.displayCutoutPadding().padding(horizontal = 12.dp, vertical = 8.dp)
                                    } else {
                                        Modifier.statusBarsPadding().padding(
                                            horizontal = if (isCompactWidth) 10.dp else 14.dp,
                                            vertical = 10.dp
                                        )
                                    }
                                )
                        ) {
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.SpaceBetween
                            ) {
                                // Project selector pill -> opens Projects page
                                Surface(
                                    onClick = { activeView = ActiveView.Projects },
                                    color = StudioSurface,
                                    shape = RoundedCornerShape(8.dp),
                                    border = BorderStroke(1.dp, StudioBorder),
                                    modifier = Modifier.weight(1f, fill = false)
                                ) {
                                    Row(
                                        verticalAlignment = Alignment.CenterVertically,
                                        modifier = Modifier.padding(horizontal = 9.dp, vertical = 6.dp)
                                    ) {
                                        Box(
                                            modifier = Modifier
                                                .size(7.dp)
                                                .clip(CircleShape)
                                                .background(if (isProjectDirty) Color(0xFFFFB84D) else StudioAccent)
                                        )
                                        Spacer(modifier = Modifier.width(7.dp))
                                        Text(
                                            text = activePresetLabel,
                                            color = StudioText,
                                            fontSize = 11.sp,
                                            fontWeight = FontWeight.SemiBold,
                                            maxLines = 1,
                                            overflow = TextOverflow.Ellipsis,
                                            modifier = Modifier.weight(1f, fill = false)
                                        )
                                        Spacer(modifier = Modifier.width(4.dp))
                                        Icon(
                                            imageVector = StudioIcons.ChevronDown,
                                            contentDescription = null,
                                            tint = StudioMuted,
                                            modifier = Modifier.size(13.dp)
                                        )
                                    }
                                }

                                Spacer(modifier = Modifier.width(5.dp))

                                Row(
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.spacedBy(4.dp)
                                ) {
                                    if (!windowMetrics.isTablet) {
                                        Surface(
                                            onClick = {
                                                activity?.requestedOrientation = if (isLandscape) {
                                                    ActivityInfo.SCREEN_ORIENTATION_PORTRAIT
                                                } else {
                                                    ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                                                }
                                            },
                                            color = StudioSurface,
                                            shape = RoundedCornerShape(8.dp),
                                            border = BorderStroke(1.dp, StudioBorder)
                                        ) {
                                            Icon(
                                                imageVector = StudioIcons.RotateScreen,
                                                contentDescription = "Rotate",
                                                tint = StudioText,
                                                modifier = Modifier
                                                    .padding(horizontal = 6.dp, vertical = 5.dp)
                                                    .size(15.dp)
                                            )
                                        }
                                    }

                                    val qIdx = settings.qualityIndex.coerceIn(0, QualityPresets.lastIndex)
                                    val qPreset = QualityPresets[qIdx]
                                    Surface(
                                        onClick = {
                                            val nextIdx = (qIdx + 1) % QualityPresets.size
                                            applySettings(settings.copy(qualityIndex = nextIdx))
                                        },
                                        color = StudioSurface,
                                        shape = RoundedCornerShape(8.dp),
                                        border = BorderStroke(1.dp, StudioBorder)
                                    ) {
                                        Text(
                                            text = qPreset.label,
                                            color = StudioText,
                                            fontFamily = FontFamily.Monospace,
                                            fontSize = 11.sp,
                                            fontWeight = FontWeight.Medium,
                                            modifier = Modifier.padding(horizontal = 7.dp, vertical = 5.dp)
                                        )
                                    }

                                    Surface(
                                        onClick = {
                                            if (!inspectorOpen) refreshInspector()
                                            inspectorOpen = !inspectorOpen
                                        },
                                        color = if (inspectorOpen) StudioAccent.copy(alpha = 0.2f) else StudioSurface,
                                        shape = RoundedCornerShape(8.dp),
                                        border = BorderStroke(
                                            1.dp,
                                            if (inspectorOpen) StudioAccent else StudioBorder
                                        )
                                    ) {
                                        Text(
                                            text = "Inspect",
                                            color = if (inspectorOpen) StudioAccent else StudioText,
                                            fontSize = 11.sp,
                                            fontWeight = FontWeight.SemiBold,
                                            modifier = Modifier.padding(horizontal = 8.dp, vertical = 5.dp)
                                        )
                                    }

                                    Surface(
                                        onClick = { activeView = ActiveView.Settings },
                                        color = StudioSurface,
                                        shape = RoundedCornerShape(8.dp),
                                        border = BorderStroke(1.dp, StudioBorder)
                                    ) {
                                        Icon(
                                            imageVector = StudioIcons.Settings,
                                            contentDescription = "Settings",
                                            tint = StudioText,
                                            modifier = Modifier
                                                .padding(horizontal = 6.dp, vertical = 5.dp)
                                                .size(15.dp)
                                        )
                                    }

                                    if (settings.showFps) {
                                        Surface(
                                            color = StudioSurface,
                                            shape = RoundedCornerShape(8.dp),
                                            border = BorderStroke(1.dp, StudioBorder)
                                        ) {
                                            Text(
                                                text = if (windowMetrics.isTablet) "${fps.roundToInt()} FPS" else "${fps.roundToInt()}",
                                                color = StudioAccent,
                                                fontFamily = FontFamily.Monospace,
                                                fontSize = 11.sp,
                                                fontWeight = FontWeight.SemiBold,
                                                modifier = Modifier.padding(horizontal = 7.dp, vertical = 5.dp)
                                            )
                                        }
                                    }
                                }
                            }

                            statusMessage?.let { msg ->
                                Spacer(modifier = Modifier.height(6.dp))
                                val isInfo = msg.startsWith("Decoding ") || msg.startsWith("Loading ")
                                Surface(
                                    color = (if (isInfo) StudioAccent else StudioError).copy(alpha = 0.16f),
                                    shape = RoundedCornerShape(8.dp),
                                    border = BorderStroke(
                                        1.dp,
                                        (if (isInfo) StudioAccent else StudioError).copy(alpha = 0.6f)
                                    )
                                ) {
                                    Text(
                                        text = msg,
                                        color = if (isInfo) StudioAccent else StudioError,
                                        fontSize = 11.sp,
                                        modifier = Modifier.padding(horizontal = 10.dp, vertical = 5.dp)
                                    )
                                }
                            }
                        }

                        // Compact phone bottom Inspector drawer (when chosen in Settings)
                        if (!windowMetrics.usesSideInspector && settings.mobileInspectorStyle == 1) {
                            androidx.compose.animation.AnimatedVisibility(
                                visible = inspectorOpen,
                                enter = slideInVertically(initialOffsetY = { it }),
                                exit = slideOutVertically(targetOffsetY = { it }),
                                modifier = Modifier
                                    .align(Alignment.BottomCenter)
                                    .navigationBarsPadding()
                                    .padding(
                                        start = if (isCompactWidth) 8.dp else 12.dp,
                                        end = if (isCompactWidth) 8.dp else 12.dp,
                                        bottom = 88.dp
                                    )
                                    .fillMaxWidth()
                                    .fillMaxHeight(bottomDrawerFraction)
                            ) {
                                InspectorPanel(
                                    scene = sceneSnapshot,
                                    onSceneMutated = {
                                        isProjectDirty = true
                                        refreshInspector()
                                    },
                                    onClose = { inspectorOpen = false }
                                )
                            }
                        }

                        // Bottom playback transport bar
                        Surface(
                            color = StudioSurface,
                            shape = RoundedCornerShape(12.dp),
                            border = BorderStroke(1.dp, StudioBorder),
                            modifier = Modifier
                                .align(Alignment.BottomCenter)
                                .fillMaxWidth()
                                .then(
                                    if (isLandscape) {
                                        Modifier.displayCutoutPadding().padding(horizontal = 12.dp, vertical = 8.dp)
                                    } else {
                                        Modifier.navigationBarsPadding().padding(
                                            horizontal = if (isCompactWidth) 10.dp else 14.dp,
                                            vertical = 10.dp
                                        )
                                    }
                                )
                        ) {
                            Column(
                                modifier = Modifier.padding(
                                    horizontal = 12.dp,
                                    vertical = if (isLandscape) 6.dp else 9.dp
                                )
                            ) {
                                Row(
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.spacedBy(10.dp)
                                ) {
                                    Surface(
                                        onClick = {
                                            val next = !isPlaying
                                            isPlaying = next
                                            IotaNative.nativeSetPlaying(next)
                                        },
                                        color = StudioAccent,
                                        shape = CircleShape,
                                        modifier = Modifier.size(if (isLandscape) 30.dp else 34.dp)
                                    ) {
                                        Box(contentAlignment = Alignment.Center) {
                                            Icon(
                                                imageVector = if (isPlaying) StudioIcons.Pause else StudioIcons.Play,
                                                contentDescription = if (isPlaying) "Pause" else "Play",
                                                tint = Color(0xFF04131A),
                                                modifier = Modifier.size(if (isLandscape) 15.dp else 17.dp)
                                            )
                                        }
                                    }

                                    Slider(
                                        value = (if (isScrubbing) scrubPosition else currentTimeSec)
                                            .coerceIn(0f, durationSec),
                                        onValueChange = {
                                            isScrubbing = true
                                            scrubPosition = it
                                        },
                                        onValueChangeFinished = {
                                            isScrubbing = false
                                            currentTimeSec = scrubPosition
                                            IotaNative.nativeSeek(scrubPosition.toDouble())
                                        },
                                        valueRange = 0f..durationSec,
                                        colors = SliderDefaults.colors(
                                            thumbColor = StudioAccent,
                                            activeTrackColor = StudioAccent,
                                            inactiveTrackColor = StudioBorder
                                        ),
                                        modifier = Modifier
                                            .weight(1f)
                                            .height(if (isLandscape) 24.dp else 30.dp)
                                    )

                                    Text(
                                        text = "${formatTime(if (isScrubbing) scrubPosition else currentTimeSec)} / ${formatTime(durationSec)}",
                                        color = StudioText,
                                        fontFamily = FontFamily.Monospace,
                                        fontSize = 11.sp
                                    )

                                    if (isLandscape) {
                                        Surface(
                                            onClick = { activeView = ActiveView.AudioLibrary },
                                            color = StudioSurfaceSolid,
                                            shape = RoundedCornerShape(6.dp),
                                            border = BorderStroke(1.dp, StudioBorder)
                                        ) {
                                            Icon(
                                                imageVector = StudioIcons.MusicNote,
                                                contentDescription = "Audio Library",
                                                tint = StudioAccent,
                                                modifier = Modifier
                                                    .padding(horizontal = 7.dp, vertical = 5.dp)
                                                    .size(14.dp)
                                            )
                                        }
                                    }
                                }

                                if (!isLandscape) {
                                    Spacer(modifier = Modifier.height(3.dp))
                                    Row(
                                        modifier = Modifier.fillMaxWidth(),
                                        horizontalArrangement = Arrangement.SpaceBetween,
                                        verticalAlignment = Alignment.CenterVertically
                                    ) {
                                        Row(
                                            verticalAlignment = Alignment.CenterVertically,
                                            horizontalArrangement = Arrangement.spacedBy(4.dp),
                                            modifier = Modifier
                                                .weight(1f)
                                                .clickable { activeView = ActiveView.AudioLibrary }
                                        ) {
                                            Icon(
                                                imageVector = StudioIcons.MusicNote,
                                                contentDescription = null,
                                                tint = StudioAccent,
                                                modifier = Modifier.size(12.dp)
                                            )
                                            Text(
                                                text = activeAudioLabel,
                                                color = StudioAccent,
                                                fontSize = 10.sp,
                                                maxLines = 1,
                                                overflow = TextOverflow.Ellipsis,
                                                modifier = Modifier.weight(1f, fill = false)
                                            )
                                            Icon(
                                                imageVector = StudioIcons.ChevronRight,
                                                contentDescription = null,
                                                tint = StudioAccent,
                                                modifier = Modifier.size(11.dp)
                                            )
                                        }
                                        Spacer(modifier = Modifier.width(8.dp))
                                        Text(
                                            text = if (renderW > 0 && renderH > 0) {
                                                "${renderW}×${renderH} • ${drawCalls}d"
                                            } else {
                                                gpuInfo
                                            },
                                            color = StudioMuted,
                                            fontFamily = FontFamily.Monospace,
                                            fontSize = 10.sp,
                                            maxLines = 1,
                                            overflow = TextOverflow.Ellipsis
                                        )
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Side-docked Inspector rail on Landscape Phone & Tablet (zero overlap with canvas!)
            if (windowMetrics.usesSideInspector) {
                AnimatedVisibility(
                    visible = inspectorOpen && hudVisible && activeView == ActiveView.Studio,
                    enter = expandHorizontally(expandFrom = Alignment.End),
                    exit = shrinkHorizontally(shrinkTowards = Alignment.End),
                    modifier = Modifier
                        .fillMaxHeight()
                        .width(windowMetrics.inspectorRailWidth)
                        .background(StudioBg)
                        .displayCutoutPadding()
                        .padding(top = 8.dp, bottom = 8.dp, end = 8.dp, start = 4.dp)
                ) {
                    InspectorPanel(
                        scene = sceneSnapshot,
                        onSceneMutated = {
                            isProjectDirty = true
                            refreshInspector()
                        },
                        onClose = { inspectorOpen = false }
                    )
                }
            }
        }

        // Compact phone full-height translucent Inspector overlay (default)
        AnimatedVisibility(
            visible = !windowMetrics.usesSideInspector && settings.mobileInspectorStyle == 0 && inspectorOpen && activeView == ActiveView.Studio,
            enter = fadeIn() + slideInHorizontally(initialOffsetX = { -it / 4 }),
            exit = fadeOut() + slideOutHorizontally(targetOffsetX = { -it / 4 }),
            modifier = Modifier.fillMaxSize()
        ) {
            MobileInspectorOverlay(
                scene = sceneSnapshot,
                onSceneMutated = {
                    isProjectDirty = true
                    refreshInspector()
                },
                onClose = { inspectorOpen = false }
            )
        }

        // Full-screen Projects page
        androidx.compose.animation.AnimatedVisibility(
            visible = activeView == ActiveView.Projects,
            enter = fadeIn(),
            exit = fadeOut(),
            modifier = Modifier.fillMaxSize()
        ) {
            ProjectsScreen(
                windowMetrics = windowMetrics,
                activePresetLabel = activePresetLabel,
                isDirty = isProjectDirty,
                templates = BundledTemplates,
                recentProjects = recentProjects,
                onSelectTemplate = { tpl ->
                    loadAssetTemplate(tpl)
                    activeView = ActiveView.Studio
                },
                onOpenRecent = { rec ->
                    activeView = ActiveView.Studio
                    loadProjectFromUri(Uri.parse(rec.uriString), rec.name)
                },
                onOpenProjectFile = { openProjectLauncher.launch(arrayOf("*/*")) },
                onSaveProjectAs = {
                    val safeName = activePresetLabel
                        .replace(Regex("[^A-Za-z0-9._-]"), "_")
                        .trim('_')
                        .ifEmpty { "project" }
                    saveProjectLauncher.launch("$safeName.iota")
                },
                onNewBlankProject = {
                    IotaNative.nativeNewBlankProject()
                    activePresetLabel = "Untitled Project"
                    isProjectDirty = false
                    refreshInspector()
                    activeView = ActiveView.Studio
                },
                onOpenExport = {
                    exportResult = null
                    activeView = ActiveView.Export
                },
                onBack = { activeView = ActiveView.Studio }
            )
        }

        // Full-screen Export Video page
        androidx.compose.animation.AnimatedVisibility(
            visible = activeView == ActiveView.Export,
            enter = fadeIn(),
            exit = fadeOut(),
            modifier = Modifier.fillMaxSize()
        ) {
            val audioInfo = remember(activeView, activeAudioLabel) { IotaNative.nativeGetAudioExportInfo() }
            val hasTrack = audioInfo.size >= 3 && audioInfo[0] > 0.5
            val trackDur = if (audioInfo.size >= 3 && audioInfo[2] > 0.1) audioInfo[2] else durationSec.toDouble()
            ExportScreen(
                windowMetrics = windowMetrics,
                activePresetLabel = activePresetLabel,
                trackDurationSec = trackDur,
                hasAudioTrack = hasTrack,
                isExporting = isExporting,
                progress = exportProgress,
                result = exportResult,
                onStartGalleryExport = { cfg -> startVideoExport(cfg, null) },
                onStartSafExport = { cfg ->
                    pendingSafExportConfig = cfg
                    saveVideoLauncher.launch(cfg.outputFileName)
                },
                onCancelExport = { exportCancelFlag.set(true) },
                onShareResult = { res ->
                    val uri = res.outputUri ?: return@ExportScreen
                    val shareIntent = Intent(Intent.ACTION_SEND).apply {
                        type = "video/mp4"
                        putExtra(Intent.EXTRA_STREAM, uri)
                        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                    }
                    context.startActivity(Intent.createChooser(shareIntent, "Share Exported Video"))
                },
                onClearResult = { exportResult = null },
                onBack = { activeView = ActiveView.Projects }
            )
        }

        // Full-screen Audio Library page
        androidx.compose.animation.AnimatedVisibility(
            visible = activeView == ActiveView.AudioLibrary,
            enter = fadeIn(),
            exit = fadeOut(),
            modifier = Modifier.fillMaxSize()
        ) {
            AudioLibraryScreen(
                windowMetrics = windowMetrics,
                activeAudioLabel = activeAudioLabel,
                onSelectTrack = { uri, title ->
                    activeView = ActiveView.Studio
                    decodeAndLoadAudio(uri, title)
                },
                onUseSynthPulse = {
                    IotaNative.nativeLoadSyntheticAudio()
                    activeAudioLabel = "65 Hz Synth Pulse (Muted)"
                    activeView = ActiveView.Studio
                },
                onBrowseFiles = { openAudioLauncher.launch(arrayOf("audio/*")) },
                onBack = { activeView = ActiveView.Studio }
            )
        }

        // Full-screen Settings & Credits page
        androidx.compose.animation.AnimatedVisibility(
            visible = activeView == ActiveView.Settings,
            enter = fadeIn(),
            exit = fadeOut(),
            modifier = Modifier.fillMaxSize()
        ) {
            SettingsScreen(
                windowMetrics = windowMetrics,
                settings = settings,
                gpuInfo = gpuInfo,
                renderResolution = if (renderW > 0 && renderH > 0) "${renderW}×${renderH}" else "Initializing",
                onSettingsChanged = { applySettings(it) },
                onBack = { activeView = ActiveView.Studio }
            )
        }
    }
}

private fun formatTime(seconds: Float): String {
    val total = seconds.coerceAtLeast(0f).toInt()
    val mins = total / 60
    val secs = total % 60
    return "%02d:%02d".format(mins, secs)
}

private fun queryDisplayName(context: Context, uri: Uri): String? {
    return context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
        ?.use { cursor ->
            if (cursor.moveToFirst()) cursor.getString(0) else null
        }
}
