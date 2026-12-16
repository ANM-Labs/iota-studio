package dev.vorlie.iotastudio

import android.net.Uri
import android.provider.OpenableColumns
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.scale
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import org.json.JSONObject
import kotlin.math.roundToInt

private val PanelBg = Color(0xEB10141E)
private val CardBg = Color(0xFF171C2A)
private val CardFill = Color(0x3338D4FF)
private val CardFillActive = Color(0x4D38D4FF)
private val PanelBorder = Color(0xFF283146)
private val Accent = Color(0xFF38D4FF)
private val TextPrimary = Color(0xFFF1F5F9)
private val TextMuted = Color(0xFF94A3B8)

private val ColorSwatches = listOf(
    0xFFFFFFFF.toInt(),
    0xFF38D4FF.toInt(),
    0xFFFFB84D.toInt(),
    0xFFFF5E7E.toInt(),
    0xFFA855F7.toInt(),
    0xFF34D399.toInt(),
    0xFF60A5FA.toInt(),
    0xFF0B0D12.toInt(),
)

private val AddableLayerGroups = listOf(
    "Visualizers" to listOf("Bars", "ParticleForm", "Particles", "Shape", "Text", "Lyrics", "Image"),
    "Shaders & FX" to listOf("CustomShader", "BlurEffect", "RgbSplitEffect", "MotionBlurEffect", "ShakeEffect", "MirrorEffect"),
    "Audio" to listOf("AudioProvider", "SoundKeys"),
)

private val AddableEffectTypes = listOf(
    "BlurEffect", "RgbSplitEffect", "MotionBlurEffect", "ShakeEffect", "TwitchEffect", "MirrorEffect", "CustomShader"
)

private val MVarModes = listOf(
    "Constant" to "Off",
    "Beat" to "Beat",
    "SoundKeys 1" to "SK1",
    "SoundKeys 2" to "SK2",
    "SoundKeys 3" to "SK3",
    "Spectrum" to "Spec",
)

data class SceneSnapshot(
    val mainCompIndex: Int,
    val compositions: List<CompSnapshot>,
)

data class CompSnapshot(
    val index: Int,
    val name: String,
    val layers: List<LayerSnapshot>,
)

data class LayerSnapshot(
    val elemIndex: Int,
    val effectIndex: Int,
    val name: String,
    val type: String,
    val visible: Boolean,
    val props: List<PropSnapshot>,
)

data class PropSnapshot(
    val key: String,
    val label: String,
    val kind: String,
    val group: String = "General",
    val floatVal: Float = 0f,
    val intVal: Int = 0,
    val boolVal: Boolean = false,
    val colorVal: Int = 0xFFFFFFFF.toInt(),
    val vec2X: Float = 0.5f,
    val vec2Y: Float = 0.5f,
    val stringVal: String = "",
    val choices: List<String> = emptyList(),
    val measureWhat: String = "Constant",
    val measureAmount: Float = 0f,
    val min: Float = 0f,
    val max: Float = 1f,
)

fun parseSceneSnapshot(jsonText: String): SceneSnapshot {
    if (jsonText.isBlank()) return SceneSnapshot(0, emptyList())
    val root = JSONObject(jsonText)
    val mainIdx = root.optInt("mainCompIndex", 0)
    val compsArr = root.optJSONArray("compositions") ?: return SceneSnapshot(mainIdx, emptyList())
    val comps = ArrayList<CompSnapshot>(compsArr.length())
    for (i in 0 until compsArr.length()) {
        val cObj = compsArr.getJSONObject(i)
        val layersArr = cObj.optJSONArray("layers")
        val layers = ArrayList<LayerSnapshot>()
        if (layersArr != null) {
            for (j in 0 until layersArr.length()) {
                val lObj = layersArr.getJSONObject(j)
                val propsArr = lObj.optJSONArray("props")
                val props = ArrayList<PropSnapshot>()
                if (propsArr != null) {
                    for (k in 0 until propsArr.length()) {
                        val pObj = propsArr.getJSONObject(k)
                        val choicesArr = pObj.optJSONArray("choices")
                        val choices = if (choicesArr != null) {
                            (0 until choicesArr.length()).map { idx -> choicesArr.getString(idx) }
                        } else {
                            emptyList()
                        }
                        props.add(
                            PropSnapshot(
                                key = pObj.getString("key"),
                                label = pObj.optString("label", pObj.getString("key")),
                                kind = pObj.getString("kind"),
                                group = pObj.optString("group", "General"),
                                floatVal = pObj.optDouble("floatVal", 0.0).toFloat(),
                                intVal = pObj.optInt("intVal", 0),
                                boolVal = pObj.optBoolean("boolVal", false),
                                colorVal = pObj.optInt("colorVal", 0xFFFFFFFF.toInt()),
                                vec2X = pObj.optDouble("vec2X", 0.5).toFloat(),
                                vec2Y = pObj.optDouble("vec2Y", 0.5).toFloat(),
                                stringVal = pObj.optString("stringVal", ""),
                                choices = choices,
                                measureWhat = pObj.optString("measureWhat", "Constant"),
                                measureAmount = pObj.optDouble("measureAmount", 0.0).toFloat(),
                                min = pObj.optDouble("min", 0.0).toFloat(),
                                max = pObj.optDouble("max", 1.0).toFloat(),
                            )
                        )
                    }
                }
                layers.add(
                    LayerSnapshot(
                        elemIndex = lObj.getInt("elemIndex"),
                        effectIndex = lObj.getInt("effectIndex"),
                        name = lObj.optString("name", "Layer"),
                        type = lObj.optString("type", ""),
                        visible = lObj.optBoolean("visible", true),
                        props = props,
                    )
                )
            }
        }
        comps.add(
            CompSnapshot(
                index = cObj.getInt("index"),
                name = cObj.optString("name", "Comp"),
                layers = layers,
            )
        )
    }
    return SceneSnapshot(mainIdx, comps)
}

private fun layerTypeIcon(type: String): ImageVector {
    return when {
        type.equals("Bars", ignoreCase = true) || type.contains("Spectrum", ignoreCase = true) ->
            StudioIcons.LayerSpectrum
        type.contains("Particle", ignoreCase = true) ->
            StudioIcons.LayerParticles
        type.equals("Image", ignoreCase = true) ->
            StudioIcons.LayerImage
        type.equals("Shape", ignoreCase = true) ->
            StudioIcons.LayerShape
        type.equals("Text", ignoreCase = true) ->
            StudioIcons.LayerText
        type.equals("SoundKeys", ignoreCase = true) || type.equals("AudioProvider", ignoreCase = true) ->
            StudioIcons.LayerAudio
        type.contains("Shader", ignoreCase = true) || type.endsWith("Effect", ignoreCase = true) ->
            StudioIcons.LayerShader
        else ->
            StudioIcons.LayerShape
    }
}

private sealed class InspectorTreeNode(val key: String) {
    data class CompHeader(
        val comp: CompSnapshot,
        val isMain: Boolean,
    ) : InspectorTreeNode("comp_${comp.index}")

    data class LayerItem(
        val comp: CompSnapshot,
        val layer: LayerSnapshot,
        val layerPos: Int,
    ) : InspectorTreeNode("layer_${comp.index}_${layer.elemIndex}_${layer.effectIndex}_$layerPos")
}

private fun buildSceneTree(scene: SceneSnapshot): List<InspectorTreeNode> {
    if (scene.compositions.isEmpty()) return emptyList()
    val mainComp = scene.compositions.firstOrNull { it.index == scene.mainCompIndex }
        ?: scene.compositions.first()
    val orderedComps = buildList {
        add(mainComp)
        scene.compositions
            .filter { it.index != mainComp.index }
            .sortedBy { it.index }
            .forEach { add(it) }
    }
    return buildList {
        orderedComps.forEach { comp ->
            add(InspectorTreeNode.CompHeader(comp = comp, isMain = comp.index == mainComp.index))
            comp.layers.forEachIndexed { pos, layer ->
                add(InspectorTreeNode.LayerItem(comp = comp, layer = layer, layerPos = pos))
            }
        }
    }
}

private fun initialSelection(scene: SceneSnapshot): Pair<Int, Int> {
    val comp = scene.compositions.firstOrNull { it.index == scene.mainCompIndex }
        ?: scene.compositions.firstOrNull()
        ?: return 0 to 0
    val firstVisual = comp.layers.indexOfFirst { it.type != "SoundKeys" && it.type != "AudioProvider" }
    return comp.index to (if (firstVisual >= 0) firstVisual else 0)
}

@Composable
fun MobileInspectorOverlay(
    scene: SceneSnapshot,
    onSceneMutated: () -> Unit,
    onClose: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val context = LocalContext.current
    var treeExpanded by remember { mutableStateOf(true) }
    var selection by remember { mutableStateOf(initialSelection(scene)) }
    var addLayerTargetComp by remember { mutableStateOf<CompSnapshot?>(null) }
    var addEffectTarget by remember { mutableStateOf<Pair<Int, Int>?>(null) }
    var pendingAssetProp by remember { mutableStateOf<Triple<Int, Int, Pair<Int, String>>?>(null) }
    var isScrubbingProp by remember { mutableStateOf(false) }

    BackHandler(enabled = !treeExpanded) {
        treeExpanded = true
    }

    val undoFlags = remember(scene) {
        try {
            IotaNative.nativeCanUndoRedo()
        } catch (_: Exception) {
            booleanArrayOf(false, false, false)
        }
    }
    val canUndo = undoFlags.getOrElse(0) { false }
    val canRedo = undoFlags.getOrElse(1) { false }

    val treeNodes = remember(scene) { buildSceneTree(scene) }
    val comp = scene.compositions.firstOrNull { it.index == selection.first }
        ?: scene.compositions.firstOrNull()
    val layers = comp?.layers.orEmpty()
    val safeLayerPos = selection.second.coerceIn(0, (layers.size - 1).coerceAtLeast(0))
    val activeLayer = layers.getOrNull(safeLayerPos)

    val assetPickerLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        val target = pendingAssetProp
        pendingAssetProp = null
        if (uri != null && target != null) {
            val (cIdx, eIdx, fxKey) = target
            val (fxIdx, key) = fxKey
            try {
                val filename = context.contentResolver.query(
                    uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null
                )?.use { cur -> if (cur.moveToFirst()) cur.getString(0) else null } ?: "asset_${System.currentTimeMillis()}"
                val bytes = context.contentResolver.openInputStream(uri)?.use { it.readBytes() }
                if (bytes != null && bytes.isNotEmpty()) {
                    val localUri = IotaNative.nativeImportLocalAsset(filename, bytes)
                    if (localUri.isNotEmpty()) {
                        IotaNative.nativeSetPropertyString(cIdx, eIdx, fxIdx, key, localUri)
                        onSceneMutated()
                    }
                }
            } catch (_: Exception) {
            }
        }
    }

    addLayerTargetComp?.let { targetComp ->
        AddLayerDialog(
            title = "Add Layer to ${targetComp.name}",
            groups = AddableLayerGroups,
            onPick = { typeName ->
                addLayerTargetComp = null
                val err = IotaNative.nativeAddLayer(targetComp.index, typeName)
                if (err.isEmpty()) {
                    selection = targetComp.index to targetComp.layers.size
                    treeExpanded = false
                    onSceneMutated()
                }
            },
            onDismiss = { addLayerTargetComp = null }
        )
    }

    addEffectTarget?.let { (targetCompIdx, targetElem) ->
        AddLayerDialog(
            title = "Add Inline Effect",
            groups = listOf("Effects" to AddableEffectTypes),
            onPick = { fxType ->
                addEffectTarget = null
                val err = IotaNative.nativeAddInlineEffect(targetCompIdx, targetElem, fxType)
                if (err.isEmpty()) {
                    onSceneMutated()
                }
            },
            onDismiss = { addEffectTarget = null }
        )
    }

    val propsBgAlpha by animateFloatAsState(
        targetValue = if (isScrubbingProp) 0.14f else 0.78f,
        label = "mobileInspectorPropsAlpha"
    )
    val railBgAlpha by animateFloatAsState(
        targetValue = if (isScrubbingProp) 0.22f else 0.86f,
        label = "mobileInspectorRailAlpha"
    )

    Box(modifier = modifier.fillMaxSize()) {
        if (treeExpanded) {
            Row(modifier = Modifier.fillMaxSize()) {
                Column(
                    modifier = Modifier
                        .fillMaxWidth(0.76f)
                        .fillMaxHeight()
                        .background(Color(0xFF090C13).copy(alpha = 0.85f))
                        .statusBarsPadding()
                        .navigationBarsPadding()
                        .padding(horizontal = 10.dp, vertical = 8.dp)
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween
                    ) {
                        Text(
                            text = "SCENE",
                            color = TextPrimary,
                            fontSize = 11.sp,
                            fontWeight = FontWeight.Bold,
                            letterSpacing = 1.3.sp
                        )

                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(5.dp)
                        ) {
                            Surface(
                                onClick = {
                                    if (canUndo && IotaNative.nativeUndo()) onSceneMutated()
                                },
                                color = CardBg,
                                shape = RoundedCornerShape(6.dp),
                                border = BorderStroke(1.dp, if (canUndo) Accent.copy(alpha = 0.6f) else PanelBorder)
                            ) {
                                Icon(
                                    imageVector = StudioIcons.Undo,
                                    contentDescription = "Undo",
                                    tint = if (canUndo) Accent else TextMuted.copy(alpha = 0.4f),
                                    modifier = Modifier.padding(horizontal = 7.dp, vertical = 4.dp).size(15.dp)
                                )
                            }

                            Surface(
                                onClick = {
                                    if (canRedo && IotaNative.nativeRedo()) onSceneMutated()
                                },
                                color = CardBg,
                                shape = RoundedCornerShape(6.dp),
                                border = BorderStroke(1.dp, if (canRedo) Accent.copy(alpha = 0.6f) else PanelBorder)
                            ) {
                                Icon(
                                    imageVector = StudioIcons.Redo,
                                    contentDescription = "Redo",
                                    tint = if (canRedo) Accent else TextMuted.copy(alpha = 0.4f),
                                    modifier = Modifier.padding(horizontal = 7.dp, vertical = 4.dp).size(15.dp)
                                )
                            }

                            Surface(
                                onClick = {
                                    val newIdx = IotaNative.nativeAddComposition()
                                    selection = newIdx to 0
                                    onSceneMutated()
                                },
                                color = Accent.copy(alpha = 0.14f),
                                shape = RoundedCornerShape(6.dp),
                                border = BorderStroke(1.dp, Accent.copy(alpha = 0.6f))
                            ) {
                                Row(
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.spacedBy(3.dp),
                                    modifier = Modifier.padding(horizontal = 7.dp, vertical = 4.dp)
                                ) {
                                    Icon(
                                        imageVector = StudioIcons.Plus,
                                        contentDescription = "Add Composition",
                                        tint = Accent,
                                        modifier = Modifier.size(11.dp)
                                    )
                                    Text(
                                        text = "Comp",
                                        color = Accent,
                                        fontSize = 10.sp,
                                        fontWeight = FontWeight.SemiBold
                                    )
                                }
                            }

                            Surface(
                                onClick = onClose,
                                color = CardBg,
                                shape = RoundedCornerShape(6.dp),
                                border = BorderStroke(1.dp, PanelBorder)
                            ) {
                                Icon(
                                    imageVector = StudioIcons.Close,
                                    contentDescription = "Close",
                                    tint = TextMuted,
                                    modifier = Modifier.padding(horizontal = 7.dp, vertical = 4.dp).size(15.dp)
                                )
                            }
                        }
                    }

                    Spacer(modifier = Modifier.height(8.dp))
                    HorizontalDivider(color = PanelBorder, thickness = 1.dp)
                    Spacer(modifier = Modifier.height(6.dp))

                    SceneTreeList(
                        treeNodes = treeNodes,
                        selectedCompIdx = comp?.index ?: -1,
                        selectedLayerPos = safeLayerPos,
                        onSelectLayer = { cIdx, lPos ->
                            selection = cIdx to lPos
                            treeExpanded = false
                        },
                        onAddLayerToComp = { targetComp -> addLayerTargetComp = targetComp },
                        onAddEffect = { cIdx, elemIdx -> addEffectTarget = cIdx to elemIdx },
                        onSceneMutated = onSceneMutated,
                        modifier = Modifier.weight(1f)
                    )
                }

                Box(
                    modifier = Modifier
                        .fillMaxHeight()
                        .width(1.dp)
                        .background(PanelBorder)
                )

                Box(
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                        .background(Color(0xFF04060A).copy(alpha = 0.35f))
                        .clickable(
                            interactionSource = remember { MutableInteractionSource() },
                            indication = null,
                            onClick = onClose
                        )
                )
            }
        } else {
            Row(modifier = Modifier.fillMaxSize()) {
                // Collapsed left icon rail
                Column(
                    modifier = Modifier
                        .width(46.dp)
                        .fillMaxHeight()
                        .background(Color(0xFF07090F).copy(alpha = railBgAlpha))
                        .statusBarsPadding()
                        .navigationBarsPadding()
                ) {
                    LazyColumn(
                        modifier = Modifier.fillMaxSize(),
                        horizontalAlignment = Alignment.CenterHorizontally
                    ) {
                        items(items = treeNodes, key = { it.key }) { node ->
                            when (node) {
                                is InspectorTreeNode.CompHeader -> {
                                    val isCurrentComp = comp != null && node.comp.index == comp.index
                                    Box(
                                        modifier = Modifier
                                            .fillMaxWidth()
                                            .height(40.dp)
                                            .clickable { treeExpanded = true },
                                        contentAlignment = Alignment.Center
                                    ) {
                                        Icon(
                                            imageVector = StudioIcons.Composition,
                                            contentDescription = node.comp.name,
                                            tint = if (isCurrentComp) Accent else TextMuted,
                                            modifier = Modifier.size(17.dp)
                                        )
                                    }
                                }
                                is InspectorTreeNode.LayerItem -> {
                                    val isSelected = comp != null &&
                                        node.comp.index == comp.index &&
                                        node.layerPos == safeLayerPos
                                    val iconTint = when {
                                        isSelected -> Color(0xFF04131A)
                                        node.layer.visible -> TextPrimary
                                        else -> TextMuted.copy(alpha = 0.35f)
                                    }
                                    Box(
                                        modifier = Modifier
                                            .fillMaxWidth()
                                            .height(40.dp)
                                            .background(if (isSelected) Accent else Color.Transparent)
                                            .clickable {
                                                selection = node.comp.index to node.layerPos
                                            },
                                        contentAlignment = Alignment.Center
                                    ) {
                                        Icon(
                                            imageVector = layerTypeIcon(node.layer.type),
                                            contentDescription = node.layer.name,
                                            tint = iconTint,
                                            modifier = Modifier.size(16.dp)
                                        )
                                    }
                                }
                            }
                        }
                    }
                }

                Box(
                    modifier = Modifier
                        .fillMaxHeight()
                        .width(1.dp)
                        .background(PanelBorder)
                )

                // Right properties pane
                Column(
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                        .background(Color(0xFF090C13).copy(alpha = propsBgAlpha))
                        .statusBarsPadding()
                        .navigationBarsPadding()
                        .padding(horizontal = 10.dp, vertical = 8.dp)
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        Surface(
                            onClick = { treeExpanded = true },
                            color = CardBg,
                            shape = RoundedCornerShape(6.dp),
                            border = BorderStroke(1.dp, PanelBorder)
                        ) {
                            Icon(
                                imageVector = StudioIcons.ChevronLeft,
                                contentDescription = "Back to Scene Tree",
                                tint = TextPrimary,
                                modifier = Modifier.padding(horizontal = 6.dp, vertical = 5.dp).size(15.dp)
                            )
                        }

                        Column(modifier = Modifier.weight(1f)) {
                            Text(
                                text = activeLayer?.name ?: "Properties",
                                color = TextPrimary,
                                fontSize = 12.sp,
                                fontWeight = FontWeight.SemiBold,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis
                            )
                            if (comp != null && activeLayer != null) {
                                Text(
                                    text = "${comp.name} • ${activeLayer.type}",
                                    color = TextMuted,
                                    fontSize = 10.sp,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis
                                )
                            }
                        }

                        Surface(
                            onClick = {
                                if (canUndo && IotaNative.nativeUndo()) onSceneMutated()
                            },
                            color = CardBg,
                            shape = RoundedCornerShape(6.dp),
                            border = BorderStroke(1.dp, if (canUndo) Accent.copy(alpha = 0.6f) else PanelBorder)
                        ) {
                            Icon(
                                imageVector = StudioIcons.Undo,
                                contentDescription = "Undo",
                                tint = if (canUndo) Accent else TextMuted.copy(alpha = 0.4f),
                                modifier = Modifier.padding(horizontal = 6.dp, vertical = 4.dp).size(15.dp)
                            )
                        }

                        Surface(
                            onClick = {
                                if (canRedo && IotaNative.nativeRedo()) onSceneMutated()
                            },
                            color = CardBg,
                            shape = RoundedCornerShape(6.dp),
                            border = BorderStroke(1.dp, if (canRedo) Accent.copy(alpha = 0.6f) else PanelBorder)
                        ) {
                            Icon(
                                imageVector = StudioIcons.Redo,
                                contentDescription = "Redo",
                                tint = if (canRedo) Accent else TextMuted.copy(alpha = 0.4f),
                                modifier = Modifier.padding(horizontal = 6.dp, vertical = 4.dp).size(15.dp)
                            )
                        }

                        Surface(
                            onClick = onClose,
                            color = CardBg,
                            shape = RoundedCornerShape(6.dp),
                            border = BorderStroke(1.dp, PanelBorder)
                        ) {
                            Icon(
                                imageVector = StudioIcons.Close,
                                contentDescription = "Close",
                                tint = TextMuted,
                                modifier = Modifier.padding(horizontal = 6.dp, vertical = 4.dp).size(15.dp)
                            )
                        }
                    }

                    Spacer(modifier = Modifier.height(6.dp))
                    HorizontalDivider(color = PanelBorder, thickness = 1.dp)
                    Spacer(modifier = Modifier.height(6.dp))

                    LayerPropertiesContent(
                        comp = comp,
                        activeLayer = activeLayer,
                        onImportAsset = { cIdx, elemIdx, fxIdx, propKey ->
                            pendingAssetProp = Triple(cIdx, elemIdx, fxIdx to propKey)
                            assetPickerLauncher.launch(arrayOf("*/*"))
                        },
                        onSceneMutated = onSceneMutated,
                        onDragActiveChanged = { isScrubbingProp = it },
                        modifier = Modifier.weight(1f)
                    )
                }
            }
        }
    }
}

@Composable
fun InspectorPanel(
    scene: SceneSnapshot,
    onSceneMutated: () -> Unit,
    onClose: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val context = LocalContext.current
    var activeTab by remember { mutableIntStateOf(1) } // 0 = Scene, 1 = Properties
    var addLayerTargetComp by remember { mutableStateOf<CompSnapshot?>(null) }
    var addEffectTarget by remember { mutableStateOf<Pair<Int, Int>?>(null) }
    var pendingAssetProp by remember { mutableStateOf<Triple<Int, Int, Pair<Int, String>>?>(null) }
    var selection by remember { mutableStateOf(initialSelection(scene)) }

    val undoFlags = remember(scene) {
        try {
            IotaNative.nativeCanUndoRedo()
        } catch (_: Exception) {
            booleanArrayOf(false, false, false)
        }
    }
    val canUndo = undoFlags.getOrElse(0) { false }
    val canRedo = undoFlags.getOrElse(1) { false }

    val treeNodes = remember(scene) { buildSceneTree(scene) }
    val comp = scene.compositions.firstOrNull { it.index == selection.first }
        ?: scene.compositions.firstOrNull()
    val layers = comp?.layers.orEmpty()
    val safeLayerPos = selection.second.coerceIn(0, (layers.size - 1).coerceAtLeast(0))
    val activeLayer = layers.getOrNull(safeLayerPos)

    val assetPickerLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        val target = pendingAssetProp
        pendingAssetProp = null
        if (uri != null && target != null) {
            val (cIdx, eIdx, fxKey) = target
            val (fxIdx, key) = fxKey
            try {
                val filename = context.contentResolver.query(
                    uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null
                )?.use { cur -> if (cur.moveToFirst()) cur.getString(0) else null } ?: "asset_${System.currentTimeMillis()}"
                val bytes = context.contentResolver.openInputStream(uri)?.use { it.readBytes() }
                if (bytes != null && bytes.isNotEmpty()) {
                    val localUri = IotaNative.nativeImportLocalAsset(filename, bytes)
                    if (localUri.isNotEmpty()) {
                        IotaNative.nativeSetPropertyString(cIdx, eIdx, fxIdx, key, localUri)
                        onSceneMutated()
                    }
                }
            } catch (_: Exception) {
            }
        }
    }

    addLayerTargetComp?.let { targetComp ->
        AddLayerDialog(
            title = "Add Layer to ${targetComp.name}",
            groups = AddableLayerGroups,
            onPick = { typeName ->
                addLayerTargetComp = null
                val err = IotaNative.nativeAddLayer(targetComp.index, typeName)
                if (err.isEmpty()) {
                    selection = targetComp.index to targetComp.layers.size
                    activeTab = 1
                    onSceneMutated()
                }
            },
            onDismiss = { addLayerTargetComp = null }
        )
    }

    addEffectTarget?.let { (targetCompIdx, targetElem) ->
        AddLayerDialog(
            title = "Add Inline Effect",
            groups = listOf("Effects" to AddableEffectTypes),
            onPick = { fxType ->
                addEffectTarget = null
                val err = IotaNative.nativeAddInlineEffect(targetCompIdx, targetElem, fxType)
                if (err.isEmpty()) {
                    onSceneMutated()
                }
            },
            onDismiss = { addEffectTarget = null }
        )
    }

    Surface(
        color = PanelBg,
        shape = RoundedCornerShape(14.dp),
        border = BorderStroke(1.dp, PanelBorder),
        modifier = modifier
    ) {
        Column(modifier = Modifier.fillMaxSize().padding(10.dp)) {
            // Header: INSPECTOR + Undo / Redo + Close
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text(
                    text = "INSPECTOR",
                    color = TextPrimary,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold,
                    letterSpacing = 1.3.sp
                )

                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(5.dp)
                ) {
                    Surface(
                        onClick = {
                            if (canUndo && IotaNative.nativeUndo()) {
                                onSceneMutated()
                            }
                        },
                        color = CardBg,
                        shape = RoundedCornerShape(6.dp),
                        border = BorderStroke(1.dp, if (canUndo) Accent.copy(alpha = 0.6f) else PanelBorder)
                    ) {
                        Icon(
                            imageVector = StudioIcons.Undo,
                            contentDescription = "Undo",
                            tint = if (canUndo) Accent else TextMuted.copy(alpha = 0.4f),
                            modifier = Modifier
                                .padding(horizontal = 7.dp, vertical = 4.dp)
                                .size(15.dp)
                        )
                    }

                    Surface(
                        onClick = {
                            if (canRedo && IotaNative.nativeRedo()) {
                                onSceneMutated()
                            }
                        },
                        color = CardBg,
                        shape = RoundedCornerShape(6.dp),
                        border = BorderStroke(1.dp, if (canRedo) Accent.copy(alpha = 0.6f) else PanelBorder)
                    ) {
                        Icon(
                            imageVector = StudioIcons.Redo,
                            contentDescription = "Redo",
                            tint = if (canRedo) Accent else TextMuted.copy(alpha = 0.4f),
                            modifier = Modifier
                                .padding(horizontal = 7.dp, vertical = 4.dp)
                                .size(15.dp)
                        )
                    }

                    Surface(
                        onClick = onClose,
                        color = CardBg,
                        shape = RoundedCornerShape(6.dp),
                        border = BorderStroke(1.dp, PanelBorder)
                    ) {
                        Icon(
                            imageVector = StudioIcons.Close,
                            contentDescription = "Close",
                            tint = TextMuted,
                            modifier = Modifier
                                .padding(horizontal = 7.dp, vertical = 4.dp)
                                .size(15.dp)
                        )
                    }
                }
            }

            Spacer(modifier = Modifier.height(6.dp))

            // Two clean top tabs: Scene | Properties
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                listOf("Scene", "Properties").forEachIndexed { idx, title ->
                    val active = activeTab == idx
                    Surface(
                        onClick = { activeTab = idx },
                        color = if (active) Accent.copy(alpha = 0.16f) else CardBg,
                        shape = RoundedCornerShape(7.dp),
                        border = BorderStroke(1.dp, if (active) Accent else PanelBorder),
                        modifier = Modifier.weight(1f)
                    ) {
                        Text(
                            text = title,
                            color = if (active) Accent else TextMuted,
                            fontSize = 11.sp,
                            fontWeight = if (active) FontWeight.SemiBold else FontWeight.Medium,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                            textAlign = androidx.compose.ui.text.style.TextAlign.Center,
                            modifier = Modifier.padding(vertical = 6.dp, horizontal = 6.dp)
                        )
                    }
                }
            }

            Spacer(modifier = Modifier.height(6.dp))
            HorizontalDivider(color = PanelBorder, thickness = 1.dp)
            Spacer(modifier = Modifier.height(6.dp))

            if (activeTab == 0) {
                Column(modifier = Modifier.fillMaxSize()) {
                    Surface(
                        onClick = {
                            val newIdx = IotaNative.nativeAddComposition()
                            selection = newIdx to 0
                            onSceneMutated()
                        },
                        color = Accent.copy(alpha = 0.14f),
                        shape = RoundedCornerShape(8.dp),
                        border = BorderStroke(1.dp, Accent.copy(alpha = 0.7f)),
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .padding(vertical = 7.dp),
                            horizontalArrangement = Arrangement.Center,
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Icon(
                                imageVector = StudioIcons.Plus,
                                contentDescription = null,
                                tint = Accent,
                                modifier = Modifier.size(14.dp)
                            )
                            Spacer(modifier = Modifier.width(5.dp))
                            Text(
                                text = "Add Composition",
                                color = Accent,
                                fontSize = 11.sp,
                                fontWeight = FontWeight.SemiBold
                            )
                        }
                    }
                    Spacer(modifier = Modifier.height(6.dp))

                    SceneTreeList(
                        treeNodes = treeNodes,
                        selectedCompIdx = comp?.index ?: -1,
                        selectedLayerPos = safeLayerPos,
                        onSelectLayer = { cIdx, lPos ->
                            selection = cIdx to lPos
                            activeTab = 1
                        },
                        onAddLayerToComp = { targetComp -> addLayerTargetComp = targetComp },
                        onAddEffect = { cIdx, elemIdx -> addEffectTarget = cIdx to elemIdx },
                        onSceneMutated = onSceneMutated,
                        modifier = Modifier.weight(1f)
                    )
                }
            } else {
                LayerPropertiesContent(
                    comp = comp,
                    activeLayer = activeLayer,
                    onImportAsset = { cIdx, elemIdx, fxIdx, propKey ->
                        pendingAssetProp = Triple(cIdx, elemIdx, fxIdx to propKey)
                        assetPickerLauncher.launch(arrayOf("*/*"))
                    },
                    onSceneMutated = onSceneMutated,
                    modifier = Modifier.fillMaxSize()
                )
            }
        }
    }
}

@Composable
private fun SceneTreeList(
    treeNodes: List<InspectorTreeNode>,
    selectedCompIdx: Int,
    selectedLayerPos: Int,
    onSelectLayer: (compIdx: Int, layerPos: Int) -> Unit,
    onAddLayerToComp: (CompSnapshot) -> Unit,
    onAddEffect: (compIdx: Int, elemIdx: Int) -> Unit,
    onSceneMutated: () -> Unit,
    modifier: Modifier = Modifier,
) {
    if (treeNodes.isEmpty()) {
        Box(modifier = modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            Text("No compositions in scene", color = TextMuted, fontSize = 12.sp)
        }
        return
    }

    LazyColumn(
        modifier = modifier.fillMaxSize(),
        verticalArrangement = Arrangement.spacedBy(5.dp)
    ) {
        items(items = treeNodes, key = { it.key }) { node ->
            when (node) {
                is InspectorTreeNode.CompHeader -> {
                    val isCurrentComp = node.comp.index == selectedCompIdx
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(8.dp))
                            .background(if (isCurrentComp) Accent.copy(alpha = 0.10f) else Color(0xFF131824))
                            .border(
                                1.dp,
                                if (isCurrentComp) Accent.copy(alpha = 0.55f) else PanelBorder,
                                RoundedCornerShape(8.dp)
                            )
                            .padding(horizontal = 9.dp, vertical = 6.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween
                    ) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(7.dp),
                            modifier = Modifier.weight(1f)
                        ) {
                            Icon(
                                imageVector = StudioIcons.Composition,
                                contentDescription = null,
                                tint = if (isCurrentComp) Accent else TextPrimary,
                                modifier = Modifier.size(16.dp)
                            )
                            Text(
                                text = node.comp.name,
                                color = if (isCurrentComp) Accent else TextPrimary,
                                fontSize = 12.sp,
                                fontWeight = FontWeight.SemiBold,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                                modifier = Modifier.weight(1f, fill = false)
                            )
                            Text(
                                text = "${node.comp.layers.size}",
                                color = TextMuted,
                                fontFamily = FontFamily.Monospace,
                                fontSize = 10.sp
                            )
                        }

                        Surface(
                            onClick = { onAddLayerToComp(node.comp) },
                            color = Accent.copy(alpha = 0.14f),
                            shape = RoundedCornerShape(6.dp),
                            border = BorderStroke(1.dp, Accent.copy(alpha = 0.6f))
                        ) {
                            Row(
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(3.dp),
                                modifier = Modifier.padding(horizontal = 7.dp, vertical = 3.dp)
                            ) {
                                Icon(
                                    imageVector = StudioIcons.Plus,
                                    contentDescription = "Add Layer to ${node.comp.name}",
                                    tint = Accent,
                                    modifier = Modifier.size(11.dp)
                                )
                                Text(
                                    text = "Layer",
                                    color = Accent,
                                    fontSize = 10.sp,
                                    fontWeight = FontWeight.SemiBold
                                )
                            }
                        }
                    }
                }

                is InspectorTreeNode.LayerItem -> {
                    val selected = node.comp.index == selectedCompIdx && node.layerPos == selectedLayerPos
                    var menuOpen by remember { mutableStateOf(false) }
                    Surface(
                        onClick = { onSelectLayer(node.comp.index, node.layerPos) },
                        color = if (selected) Accent.copy(alpha = 0.14f) else CardBg,
                        shape = RoundedCornerShape(8.dp),
                        border = BorderStroke(1.dp, if (selected) Accent else PanelBorder),
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(start = 10.dp)
                    ) {
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(44.dp)
                                .padding(horizontal = 9.dp),
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.SpaceBetween
                        ) {
                            Row(
                                verticalAlignment = Alignment.CenterVertically,
                                modifier = Modifier.weight(1f)
                            ) {
                                Icon(
                                    imageVector = layerTypeIcon(node.layer.type),
                                    contentDescription = null,
                                    tint = if (node.layer.visible) Accent else TextMuted.copy(alpha = 0.4f),
                                    modifier = Modifier.size(15.dp)
                                )
                                Spacer(modifier = Modifier.width(8.dp))
                                Column(modifier = Modifier.weight(1f)) {
                                    Text(
                                        text = node.layer.name,
                                        color = if (node.layer.visible) TextPrimary else TextMuted,
                                        fontSize = 12.sp,
                                        fontWeight = FontWeight.Medium,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                    Text(
                                        text = node.layer.type,
                                        color = TextMuted,
                                        fontSize = 10.sp,
                                        maxLines = 1
                                    )
                                }
                            }

                            Row(
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(6.dp)
                            ) {
                                Box(
                                    modifier = Modifier
                                        .size(11.dp)
                                        .clip(CircleShape)
                                        .background(if (node.layer.visible) Accent else TextMuted.copy(alpha = 0.3f))
                                        .clickable {
                                            IotaNative.nativeSetLayerVisible(
                                                node.comp.index,
                                                node.layer.elemIndex,
                                                node.layer.effectIndex,
                                                !node.layer.visible
                                            )
                                            IotaNative.nativePushUndoSnapshot("Toggle visibility")
                                            onSceneMutated()
                                        }
                                )

                                Box {
                                    Surface(
                                        onClick = { menuOpen = true },
                                        color = PanelBg,
                                        shape = RoundedCornerShape(6.dp),
                                        border = BorderStroke(1.dp, PanelBorder)
                                    ) {
                                        Icon(
                                            imageVector = StudioIcons.MoreVert,
                                            contentDescription = "Layer Actions",
                                            tint = TextMuted,
                                            modifier = Modifier
                                                .padding(horizontal = 5.dp, vertical = 4.dp)
                                                .size(14.dp)
                                        )
                                    }
                                    DropdownMenu(
                                        expanded = menuOpen,
                                        onDismissRequest = { menuOpen = false },
                                        containerColor = CardBg
                                    ) {
                                        if (node.layer.elemIndex >= 0 && node.layer.effectIndex < 0) {
                                            DropdownMenuItem(
                                                text = { Text("Move Up", color = TextPrimary, fontSize = 12.sp) },
                                                onClick = {
                                                    menuOpen = false
                                                    IotaNative.nativeMoveLayer(node.comp.index, node.layer.elemIndex, -1)
                                                    onSceneMutated()
                                                }
                                            )
                                            DropdownMenuItem(
                                                text = { Text("Move Down", color = TextPrimary, fontSize = 12.sp) },
                                                onClick = {
                                                    menuOpen = false
                                                    IotaNative.nativeMoveLayer(node.comp.index, node.layer.elemIndex, 1)
                                                    onSceneMutated()
                                                }
                                            )
                                            DropdownMenuItem(
                                                text = { Text("Add Effect", color = Accent, fontSize = 12.sp) },
                                                onClick = {
                                                    menuOpen = false
                                                    onAddEffect(node.comp.index, node.layer.elemIndex)
                                                }
                                            )
                                        }
                                        if (node.layer.elemIndex >= 0) {
                                            DropdownMenuItem(
                                                text = { Text("Duplicate", color = TextPrimary, fontSize = 12.sp) },
                                                onClick = {
                                                    menuOpen = false
                                                    IotaNative.nativeDuplicateLayer(node.comp.index, node.layer.elemIndex, node.layer.effectIndex)
                                                    onSceneMutated()
                                                }
                                            )
                                        }
                                        DropdownMenuItem(
                                            text = { Text("Delete", color = Color(0xFFFF6B6B), fontSize = 12.sp) },
                                            onClick = {
                                                menuOpen = false
                                                IotaNative.nativeDeleteLayer(node.comp.index, node.layer.elemIndex, node.layer.effectIndex)
                                                onSceneMutated()
                                            }
                                        )
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun LayerPropertiesContent(
    comp: CompSnapshot?,
    activeLayer: LayerSnapshot?,
    onImportAsset: (compIdx: Int, elemIdx: Int, effectIdx: Int, propKey: String) -> Unit,
    onSceneMutated: () -> Unit,
    modifier: Modifier = Modifier,
    onDragActiveChanged: (Boolean) -> Unit = {},
) {
    if (comp == null || activeLayer == null) {
        Box(modifier = modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            Text("No editable layers", color = TextMuted, fontSize = 12.sp)
        }
        return
    }

    val groupedProps = remember(activeLayer.props) {
        activeLayer.props.groupBy { it.group }
    }
    val expandedGroups = remember(comp.index, activeLayer.elemIndex, activeLayer.effectIndex) {
        mutableStateMapOf<String, Boolean>().apply {
            val firstGroup = groupedProps.keys.firstOrNull()
            groupedProps.keys.forEach { g ->
                put(g, g == firstGroup || g.contains("Shader", ignoreCase = true) || groupedProps.size <= 2)
            }
        }
    }

    LazyColumn(
        modifier = modifier.fillMaxSize(),
        verticalArrangement = Arrangement.spacedBy(5.dp)
    ) {
        item(key = "layer_vis_${comp.index}_${activeLayer.elemIndex}_${activeLayer.effectIndex}") {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(38.dp)
                    .clip(RoundedCornerShape(8.dp))
                    .background(CardBg)
                    .border(1.dp, PanelBorder, RoundedCornerShape(8.dp))
                    .padding(horizontal = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(6.dp),
                    modifier = Modifier.weight(1f)
                ) {
                    Text(
                        text = activeLayer.name,
                        color = TextPrimary,
                        fontSize = 11.sp,
                        fontWeight = FontWeight.SemiBold,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                    Text(
                        text = activeLayer.type,
                        color = TextMuted,
                        fontSize = 10.sp,
                        maxLines = 1
                    )
                }
                Switch(
                    checked = activeLayer.visible,
                    onCheckedChange = { checked ->
                        IotaNative.nativeSetLayerVisible(
                            comp.index,
                            activeLayer.elemIndex,
                            activeLayer.effectIndex,
                            checked
                        )
                        IotaNative.nativePushUndoSnapshot("Toggle visibility")
                        onSceneMutated()
                    },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor = Color(0xFF04131A),
                        checkedTrackColor = Accent,
                        uncheckedTrackColor = PanelBorder
                    ),
                    modifier = Modifier.scale(0.76f)
                )
            }
        }

        groupedProps.forEach { (groupName, propsInGroup) ->
            val isExpanded = expandedGroups[groupName] ?: true
            item(key = "grp_${comp.index}_${activeLayer.elemIndex}_${activeLayer.effectIndex}_$groupName") {
                Surface(
                    onClick = { expandedGroups[groupName] = !isExpanded },
                    color = Color(0xFF121622),
                    shape = RoundedCornerShape(6.dp),
                    border = BorderStroke(1.dp, PanelBorder),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Row(
                        modifier = Modifier.padding(horizontal = 9.dp, vertical = 5.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween
                    ) {
                        Text(
                            text = "${groupName.uppercase()} (${propsInGroup.size})",
                            color = TextMuted,
                            fontSize = 10.sp,
                            fontWeight = FontWeight.Bold,
                            letterSpacing = 0.8.sp
                        )
                        Icon(
                            imageVector = if (isExpanded) StudioIcons.ChevronDown else StudioIcons.ChevronRight,
                            contentDescription = null,
                            tint = Accent,
                            modifier = Modifier.size(14.dp)
                        )
                    }
                }
            }

            if (isExpanded) {
                itemsIndexed(
                    items = propsInGroup,
                    key = { _, p -> "${comp.index}_${activeLayer.elemIndex}_${activeLayer.effectIndex}_${p.key}" }
                ) { _, prop ->
                    PropertyRow(
                        compIdx = comp.index,
                        elemIdx = activeLayer.elemIndex,
                        effectIdx = activeLayer.effectIndex,
                        prop = prop,
                        onImportAsset = {
                            onImportAsset(comp.index, activeLayer.elemIndex, activeLayer.effectIndex, prop.key)
                        },
                        onCommitted = {
                            IotaNative.nativePushUndoSnapshot("Edit ${prop.label}")
                            onSceneMutated()
                        },
                        onDragActiveChanged = onDragActiveChanged
                    )
                }
            }
        }
    }
}

@Composable
private fun AddLayerDialog(
    title: String,
    groups: List<Pair<String, List<String>>>,
    onPick: (String) -> Unit,
    onDismiss: () -> Unit,
) {
    Dialog(onDismissRequest = onDismiss) {
        Surface(
            color = Color(0xF5121622),
            shape = RoundedCornerShape(14.dp),
            border = BorderStroke(1.dp, PanelBorder),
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
                    Column(modifier = Modifier.weight(1f)) {
                        Text(title, color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.Bold)
                        Text(
                            text = "Pick an element type to insert as a layer",
                            color = TextMuted,
                            fontSize = 10.sp
                        )
                    }
                    Surface(
                        onClick = onDismiss,
                        color = CardBg,
                        shape = RoundedCornerShape(6.dp),
                        border = BorderStroke(1.dp, PanelBorder)
                    ) {
                        Icon(
                            imageVector = StudioIcons.Close,
                            contentDescription = "Close",
                            tint = TextMuted,
                            modifier = Modifier
                                .padding(horizontal = 7.dp, vertical = 4.dp)
                                .size(15.dp)
                        )
                    }
                }

                groups.forEach { (grp, types) ->
                    Text(grp.uppercase(), color = TextMuted, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                    types.chunked(2).forEach { pair ->
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(6.dp)
                        ) {
                            pair.forEach { typeName ->
                                Surface(
                                    onClick = { onPick(typeName) },
                                    color = CardBg,
                                    shape = RoundedCornerShape(8.dp),
                                    border = BorderStroke(1.dp, PanelBorder),
                                    modifier = Modifier.weight(1f)
                                ) {
                                    Text(
                                        text = typeName,
                                        color = TextPrimary,
                                        fontSize = 11.sp,
                                        fontWeight = FontWeight.Medium,
                                        textAlign = androidx.compose.ui.text.style.TextAlign.Center,
                                        modifier = Modifier.padding(vertical = 8.dp, horizontal = 6.dp)
                                    )
                                }
                            }
                            if (pair.size == 1) Spacer(modifier = Modifier.weight(1f))
                        }
                    }
                }
            }
        }
    }
}

/**
 * Fat-finger-proof dense numeric scrub bar:
 * - Relative horizontal drag adjusts value smoothly (no tap-to-jump while scrolling)
 * - Double-tap resets to the value when this layer was opened
 * - Flanking − / + step buttons allow precise nudges
 */
@Composable
private fun ScrubNumberBar(
    label: String,
    value: Float,
    initialValue: Float,
    min: Float,
    max: Float,
    step: Float,
    valueText: String,
    onValueChanged: (Float) -> Unit,
    onValueCommitted: () -> Unit,
    modifier: Modifier = Modifier,
    onDragActiveChanged: (Boolean) -> Unit = {},
) {
    val lo = min
    val hi = if (max > min) max else min + 1f
    val span = (hi - lo).coerceAtLeast(1e-5f)
    var barWidthPx by remember { mutableIntStateOf(1) }
    var isDragging by remember { mutableStateOf(false) }
    val latestValue = remember { mutableFloatStateOf(value) }
    latestValue.floatValue = value
    val currentLo by rememberUpdatedState(lo)
    val currentHi by rememberUpdatedState(hi)
    val currentSpan by rememberUpdatedState(span)
    val currentInitial by rememberUpdatedState(initialValue)
    val currentOnValueChanged by rememberUpdatedState(onValueChanged)
    val currentOnValueCommitted by rememberUpdatedState(onValueCommitted)
    val currentOnDragActiveChanged by rememberUpdatedState(onDragActiveChanged)

    val fraction = ((value - lo) / span).coerceIn(0f, 1f)

    Row(
        modifier = modifier
            .fillMaxWidth()
            .height(36.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        Surface(
            onClick = {
                val next = (latestValue.floatValue - step).coerceIn(lo, hi)
                latestValue.floatValue = next
                currentOnValueChanged(next)
                currentOnValueCommitted()
            },
            color = CardBg,
            shape = RoundedCornerShape(7.dp),
            border = BorderStroke(1.dp, PanelBorder),
            modifier = Modifier.size(width = 28.dp, height = 36.dp)
        ) {
            Box(contentAlignment = Alignment.Center) {
                Icon(
                    imageVector = StudioIcons.Minus,
                    contentDescription = "Decrease",
                    tint = TextMuted,
                    modifier = Modifier.size(13.dp)
                )
            }
        }

        Box(
            modifier = Modifier
                .weight(1f)
                .fillMaxHeight()
                .clip(RoundedCornerShape(7.dp))
                .background(CardBg)
                .border(
                    width = 1.dp,
                    color = if (isDragging) Accent else PanelBorder,
                    shape = RoundedCornerShape(7.dp)
                )
                .onSizeChanged { barWidthPx = it.width.coerceAtLeast(1) }
                .pointerInput(Unit) {
                    detectTapGestures(
                        onTap = { pos ->
                            val frac = (pos.x / barWidthPx.toFloat()).coerceIn(0f, 1f)
                            val jumped = (currentLo + frac * currentSpan).coerceIn(currentLo, currentHi)
                            latestValue.floatValue = jumped
                            currentOnValueChanged(jumped)
                            currentOnValueCommitted()
                        },
                        onDoubleTap = {
                            val reset = currentInitial.coerceIn(currentLo, currentHi)
                            latestValue.floatValue = reset
                            currentOnValueChanged(reset)
                            currentOnValueCommitted()
                        }
                    )
                }
                .pointerInput(Unit) {
                    detectHorizontalDragGestures(
                        onDragStart = {
                            isDragging = true
                            currentOnDragActiveChanged(true)
                        },
                        onDragEnd = {
                            isDragging = false
                            currentOnDragActiveChanged(false)
                            currentOnValueCommitted()
                        },
                        onDragCancel = {
                            isDragging = false
                            currentOnDragActiveChanged(false)
                            currentOnValueCommitted()
                        },
                        onHorizontalDrag = { change, dragAmount ->
                            change.consume()
                            val deltaNorm = dragAmount / barWidthPx.toFloat()
                            val next = (latestValue.floatValue + deltaNorm * currentSpan).coerceIn(currentLo, currentHi)
                            latestValue.floatValue = next
                            currentOnValueChanged(next)
                        }
                    )
                }
        ) {
            Box(
                modifier = Modifier
                    .fillMaxHeight()
                    .fillMaxWidth(fraction)
                    .background(if (isDragging) CardFillActive else CardFill)
            )
            Box(
                modifier = Modifier
                    .align(Alignment.BottomStart)
                    .height(2.dp)
                    .fillMaxWidth(fraction)
                    .background(Accent.copy(alpha = if (isDragging) 1f else 0.7f))
            )

            Row(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(horizontal = 9.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text(
                    text = label,
                    color = TextPrimary,
                    fontSize = 11.sp,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                Spacer(modifier = Modifier.width(6.dp))
                Text(
                    text = valueText,
                    color = if (isDragging) TextPrimary else Accent,
                    fontFamily = FontFamily.Monospace,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Medium
                )
            }
        }

        Surface(
            onClick = {
                val next = (latestValue.floatValue + step).coerceIn(lo, hi)
                latestValue.floatValue = next
                currentOnValueChanged(next)
                currentOnValueCommitted()
            },
            color = CardBg,
            shape = RoundedCornerShape(7.dp),
            border = BorderStroke(1.dp, PanelBorder),
            modifier = Modifier.size(width = 28.dp, height = 36.dp)
        ) {
            Box(contentAlignment = Alignment.Center) {
                Icon(
                    imageVector = StudioIcons.Plus,
                    contentDescription = "Increase",
                    tint = TextMuted,
                    modifier = Modifier.size(13.dp)
                )
            }
        }
    }
}

@Composable
private fun PropertyRow(
    compIdx: Int,
    elemIdx: Int,
    effectIdx: Int,
    prop: PropSnapshot,
    onImportAsset: () -> Unit,
    onCommitted: () -> Unit,
    onDragActiveChanged: (Boolean) -> Unit = {},
) {
    when (prop.kind) {
        "float" -> {
            val initialVal = remember(compIdx, elemIdx, effectIdx, prop.key) { prop.floatVal }
            var localVal by remember(prop.key, prop.floatVal) { mutableFloatStateOf(prop.floatVal) }
            val span = (prop.max - prop.min).coerceAtLeast(0.01f)
            val step = (span / 50f).coerceAtLeast(0.01f)
            ScrubNumberBar(
                label = prop.label,
                value = localVal,
                initialValue = initialVal,
                min = prop.min,
                max = prop.max,
                step = step,
                valueText = "%.2f".format(localVal),
                onValueChanged = { v ->
                    localVal = v
                    IotaNative.nativeSetPropertyFloat(compIdx, elemIdx, effectIdx, prop.key, v)
                },
                onValueCommitted = onCommitted,
                onDragActiveChanged = onDragActiveChanged
            )
        }

        "mvarf" -> {
            val initialVal = remember(compIdx, elemIdx, effectIdx, prop.key) { prop.floatVal }
            var localBase by remember(prop.key, prop.floatVal) { mutableFloatStateOf(prop.floatVal) }
            var localMode by remember(prop.key, prop.measureWhat) { mutableStateOf(prop.measureWhat) }
            var localAmt by remember(prop.key, prop.measureAmount) { mutableFloatStateOf(prop.measureAmount) }
            val span = (prop.max - prop.min).coerceAtLeast(0.01f)
            val step = (span / 50f).coerceAtLeast(0.01f)

            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(7.dp))
                    .background(Color(0xFF131723))
                    .border(1.dp, PanelBorder, RoundedCornerShape(7.dp))
                    .padding(6.dp),
                verticalArrangement = Arrangement.spacedBy(5.dp)
            ) {
                ScrubNumberBar(
                    label = prop.label,
                    value = localBase,
                    initialValue = initialVal,
                    min = prop.min,
                    max = prop.max,
                    step = step,
                    valueText = "%.2f".format(localBase),
                    onValueChanged = { v ->
                        localBase = v
                        IotaNative.nativeSetPropertyMVar(compIdx, elemIdx, effectIdx, prop.key, v, localMode, localAmt)
                    },
                    onValueCommitted = onCommitted,
                    onDragActiveChanged = onDragActiveChanged
                )

                // Compact Audio Binding chips
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(4.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text("Audio:", color = TextMuted, fontSize = 10.sp)
                    MVarModes.forEach { (modeKey, shortLabel) ->
                        val active = localMode == modeKey
                        Surface(
                            onClick = {
                                localMode = modeKey
                                if (modeKey != "Constant" && localAmt == 0f) {
                                    localAmt = (span * 0.35f).coerceAtLeast(0.25f)
                                }
                                IotaNative.nativeSetPropertyMVar(compIdx, elemIdx, effectIdx, prop.key, localBase, localMode, localAmt)
                                onCommitted()
                            },
                            color = if (active) Accent.copy(alpha = 0.2f) else CardBg,
                            shape = RoundedCornerShape(5.dp),
                            border = BorderStroke(1.dp, if (active) Accent else PanelBorder)
                        ) {
                            Text(
                                text = shortLabel,
                                color = if (active) Accent else TextMuted,
                                fontSize = 10.sp,
                                modifier = Modifier.padding(horizontal = 7.dp, vertical = 3.dp)
                            )
                        }
                    }
                }

                if (localMode != "Constant" && localMode != "Nothing") {
                    ScrubNumberBar(
                        label = "Audio Amount",
                        value = localAmt,
                        initialValue = 0f,
                        min = -span,
                        max = span,
                        step = step,
                        valueText = "%+.2f".format(localAmt),
                        onValueChanged = { v ->
                            localAmt = v
                            IotaNative.nativeSetPropertyMVar(compIdx, elemIdx, effectIdx, prop.key, localBase, localMode, v)
                        },
                        onValueCommitted = onCommitted,
                        onDragActiveChanged = onDragActiveChanged
                    )
                }
            }
        }

        "vec2" -> {
            val initX = remember(compIdx, elemIdx, effectIdx, prop.key) { prop.vec2X }
            val initY = remember(compIdx, elemIdx, effectIdx, prop.key) { prop.vec2Y }
            var lx by remember(prop.key, prop.vec2X) { mutableFloatStateOf(prop.vec2X) }
            var ly by remember(prop.key, prop.vec2Y) { mutableFloatStateOf(prop.vec2Y) }
            val span = (prop.max - prop.min).coerceAtLeast(0.01f)
            val step = (span / 50f).coerceAtLeast(0.01f)
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(7.dp))
                    .background(Color(0xFF131723))
                    .border(1.dp, PanelBorder, RoundedCornerShape(7.dp))
                    .padding(6.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                Text(prop.label, color = TextPrimary, fontSize = 10.sp, fontWeight = FontWeight.Medium)
                ScrubNumberBar(
                    label = "X",
                    value = lx,
                    initialValue = initX,
                    min = prop.min,
                    max = prop.max,
                    step = step,
                    valueText = "%.3f".format(lx),
                    onValueChanged = { v ->
                        lx = v
                        IotaNative.nativeSetPropertyVec2(compIdx, elemIdx, effectIdx, prop.key, v, ly)
                    },
                    onValueCommitted = onCommitted,
                    onDragActiveChanged = onDragActiveChanged
                )
                ScrubNumberBar(
                    label = "Y",
                    value = ly,
                    initialValue = initY,
                    min = prop.min,
                    max = prop.max,
                    step = step,
                    valueText = "%.3f".format(ly),
                    onValueChanged = { v ->
                        ly = v
                        IotaNative.nativeSetPropertyVec2(compIdx, elemIdx, effectIdx, prop.key, lx, v)
                    },
                    onValueCommitted = onCommitted,
                    onDragActiveChanged = onDragActiveChanged
                )
            }
        }

        "int" -> {
            val initialVal = remember(compIdx, elemIdx, effectIdx, prop.key) { prop.intVal.toFloat() }
            var localVal by remember(prop.key, prop.intVal) { mutableFloatStateOf(prop.intVal.toFloat()) }
            val hi = if (prop.max > prop.min) prop.max else prop.min + 10f
            ScrubNumberBar(
                label = prop.label,
                value = localVal,
                initialValue = initialVal,
                min = prop.min,
                max = hi,
                step = 1f,
                valueText = "${localVal.roundToInt()}",
                onValueChanged = { v ->
                    localVal = v
                    IotaNative.nativeSetPropertyInt(compIdx, elemIdx, effectIdx, prop.key, v.roundToInt())
                },
                onValueCommitted = onCommitted,
                onDragActiveChanged = onDragActiveChanged
            )
        }

        "bool" -> {
            var checked by remember(prop.key, prop.boolVal) { mutableStateOf(prop.boolVal) }
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(36.dp)
                    .clip(RoundedCornerShape(7.dp))
                    .background(CardBg)
                    .border(1.dp, PanelBorder, RoundedCornerShape(7.dp))
                    .padding(horizontal = 9.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text(
                    text = prop.label,
                    color = TextPrimary,
                    fontSize = 11.sp,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                Switch(
                    checked = checked,
                    onCheckedChange = { v ->
                        checked = v
                        IotaNative.nativeSetPropertyBool(compIdx, elemIdx, effectIdx, prop.key, v)
                        onCommitted()
                    },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor = Color(0xFF04131A),
                        checkedTrackColor = Accent,
                        uncheckedTrackColor = PanelBorder
                    ),
                    modifier = Modifier.scale(0.76f)
                )
            }
        }

        "select" -> {
            var cur by remember(prop.key, prop.stringVal) { mutableStateOf(prop.stringVal) }
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(7.dp))
                    .background(CardBg)
                    .border(1.dp, PanelBorder, RoundedCornerShape(7.dp))
                    .padding(horizontal = 9.dp, vertical = 6.dp),
                verticalArrangement = Arrangement.spacedBy(5.dp)
            ) {
                Text(prop.label, color = TextPrimary, fontSize = 11.sp)
                Row(
                    modifier = Modifier.horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(5.dp)
                ) {
                    prop.choices.forEach { choice ->
                        val active = cur == choice
                        Surface(
                            onClick = {
                                cur = choice
                                IotaNative.nativeSetPropertyString(compIdx, elemIdx, effectIdx, prop.key, choice)
                                onCommitted()
                            },
                            color = if (active) Accent.copy(alpha = 0.2f) else PanelBg,
                            shape = RoundedCornerShape(6.dp),
                            border = BorderStroke(1.dp, if (active) Accent else PanelBorder)
                        ) {
                            Text(
                                text = choice,
                                color = if (active) Accent else TextMuted,
                                fontSize = 10.sp,
                                fontWeight = if (active) FontWeight.SemiBold else FontWeight.Normal,
                                modifier = Modifier.padding(horizontal = 8.dp, vertical = 4.dp)
                            )
                        }
                    }
                }
            }
        }

        "text" -> {
            var txt by remember(prop.key, prop.stringVal) { mutableStateOf(prop.stringVal) }
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(7.dp))
                    .background(CardBg)
                    .border(1.dp, PanelBorder, RoundedCornerShape(7.dp))
                    .padding(horizontal = 9.dp, vertical = 6.dp),
                verticalArrangement = Arrangement.spacedBy(5.dp)
            ) {
                Text(prop.label, color = TextPrimary, fontSize = 11.sp)
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    Box(
                        modifier = Modifier
                            .weight(1f)
                            .clip(RoundedCornerShape(6.dp))
                            .background(PanelBg)
                            .border(1.dp, PanelBorder, RoundedCornerShape(6.dp))
                            .padding(horizontal = 8.dp, vertical = 6.dp)
                    ) {
                        BasicTextField(
                            value = txt,
                            onValueChange = { txt = it },
                            singleLine = true,
                            textStyle = TextStyle(color = TextPrimary, fontSize = 11.sp),
                            cursorBrush = SolidColor(Accent),
                            modifier = Modifier.fillMaxWidth()
                        )
                    }
                    Surface(
                        onClick = {
                            IotaNative.nativeSetPropertyString(compIdx, elemIdx, effectIdx, prop.key, txt)
                            onCommitted()
                        },
                        color = Accent.copy(alpha = 0.16f),
                        shape = RoundedCornerShape(6.dp),
                        border = BorderStroke(1.dp, Accent)
                    ) {
                        Text(
                            text = "Apply",
                            color = Accent,
                            fontSize = 10.sp,
                            fontWeight = FontWeight.SemiBold,
                            modifier = Modifier.padding(horizontal = 8.dp, vertical = 6.dp)
                        )
                    }
                }
            }
        }

        "asset" -> {
            var cur by remember(prop.key, prop.stringVal) { mutableStateOf(prop.stringVal) }
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(7.dp))
                    .background(CardBg)
                    .border(1.dp, PanelBorder, RoundedCornerShape(7.dp))
                    .padding(horizontal = 9.dp, vertical = 6.dp),
                verticalArrangement = Arrangement.spacedBy(5.dp)
            ) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(prop.label, color = TextPrimary, fontSize = 11.sp)
                        Text(
                            text = cur.ifBlank { "(none)" },
                            color = Accent,
                            fontFamily = FontFamily.Monospace,
                            fontSize = 10.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                    Surface(
                        onClick = onImportAsset,
                        color = Accent.copy(alpha = 0.16f),
                        shape = RoundedCornerShape(6.dp),
                        border = BorderStroke(1.dp, Accent)
                    ) {
                        Text(
                            text = "Import",
                            color = Accent,
                            fontSize = 10.sp,
                            fontWeight = FontWeight.SemiBold,
                            modifier = Modifier.padding(horizontal = 8.dp, vertical = 4.dp)
                        )
                    }
                }
                if (prop.choices.isNotEmpty()) {
                    Row(
                        modifier = Modifier.horizontalScroll(rememberScrollState()),
                        horizontalArrangement = Arrangement.spacedBy(5.dp)
                    ) {
                        prop.choices.forEach { choice ->
                            val active = cur == choice
                            Surface(
                                onClick = {
                                    cur = choice
                                    IotaNative.nativeSetPropertyString(compIdx, elemIdx, effectIdx, prop.key, choice)
                                    onCommitted()
                                },
                                color = if (active) Accent.copy(alpha = 0.2f) else PanelBg,
                                shape = RoundedCornerShape(6.dp),
                                border = BorderStroke(1.dp, if (active) Accent else PanelBorder)
                            ) {
                                Text(
                                    text = choice.removePrefix("internalres:").removePrefix("local:"),
                                    color = if (active) Accent else TextMuted,
                                    fontSize = 10.sp,
                                    modifier = Modifier.padding(horizontal = 7.dp, vertical = 3.dp)
                                )
                            }
                        }
                    }
                }
            }
        }

        "color" -> {
            var currentArgb by remember(prop.key, prop.colorVal) { mutableIntStateOf(prop.colorVal) }
            var showRgbaSliders by remember { mutableStateOf(false) }

            fun setRgbaChannel(r: Int, g: Int, b: Int, a: Int) {
                val packed = ((a and 0xFF) shl 24) or ((r and 0xFF) shl 16) or ((g and 0xFF) shl 8) or (b and 0xFF)
                currentArgb = packed
                IotaNative.nativeSetPropertyColor(compIdx, elemIdx, effectIdx, prop.key, packed)
            }

            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(7.dp))
                    .background(CardBg)
                    .border(1.dp, PanelBorder, RoundedCornerShape(7.dp))
                    .padding(horizontal = 9.dp, vertical = 6.dp)
            ) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(prop.label, color = TextPrimary, fontSize = 11.sp)
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(6.dp),
                        modifier = Modifier.clickable { showRgbaSliders = !showRgbaSliders }
                    ) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(2.dp)
                        ) {
                            Text(
                                text = "RGBA",
                                color = TextMuted,
                                fontSize = 10.sp
                            )
                            Icon(
                                imageVector = if (showRgbaSliders) StudioIcons.ChevronDown else StudioIcons.ChevronRight,
                                contentDescription = null,
                                tint = TextMuted,
                                modifier = Modifier.size(12.dp)
                            )
                        }
                        Box(
                            modifier = Modifier
                                .size(18.dp)
                                .clip(CircleShape)
                                .background(Color(currentArgb))
                                .border(1.dp, PanelBorder, CircleShape)
                        )
                    }
                }
                Spacer(modifier = Modifier.height(5.dp))
                Row(
                    modifier = Modifier.horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    ColorSwatches.forEach { swatch ->
                        val active = (swatch and 0x00FFFFFF) == (currentArgb and 0x00FFFFFF)
                        Box(
                            modifier = Modifier
                                .size(24.dp)
                                .clip(CircleShape)
                                .background(Color(swatch))
                                .border(
                                    width = if (active) 2.dp else 1.dp,
                                    color = if (active) Accent else PanelBorder,
                                    shape = CircleShape
                                )
                                .clickable {
                                    currentArgb = swatch
                                    IotaNative.nativeSetPropertyColor(compIdx, elemIdx, effectIdx, prop.key, swatch)
                                    onCommitted()
                                }
                        )
                    }
                }

                if (showRgbaSliders) {
                    Spacer(modifier = Modifier.height(6.dp))
                    val r = (currentArgb ushr 16) and 0xFF
                    val g = (currentArgb ushr 8) and 0xFF
                    val b = currentArgb and 0xFF
                    val a = (currentArgb ushr 24) and 0xFF
                    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        ScrubNumberBar("R", r.toFloat(), r.toFloat(), 0f, 255f, 4f, "$r",
                            onValueChanged = { v -> setRgbaChannel(v.roundToInt(), g, b, a) },
                            onValueCommitted = onCommitted,
                            onDragActiveChanged = onDragActiveChanged
                        )
                        ScrubNumberBar("G", g.toFloat(), g.toFloat(), 0f, 255f, 4f, "$g",
                            onValueChanged = { v -> setRgbaChannel(r, v.roundToInt(), b, a) },
                            onValueCommitted = onCommitted,
                            onDragActiveChanged = onDragActiveChanged
                        )
                        ScrubNumberBar("B", b.toFloat(), b.toFloat(), 0f, 255f, 4f, "$b",
                            onValueChanged = { v -> setRgbaChannel(r, g, v.roundToInt(), a) },
                            onValueCommitted = onCommitted,
                            onDragActiveChanged = onDragActiveChanged
                        )
                        ScrubNumberBar("A", a.toFloat(), a.toFloat(), 0f, 255f, 4f, "$a",
                            onValueChanged = { v -> setRgbaChannel(r, g, b, v.roundToInt()) },
                            onValueCommitted = onCommitted,
                            onDragActiveChanged = onDragActiveChanged
                        )
                    }
                }
            }
        }
    }
}
