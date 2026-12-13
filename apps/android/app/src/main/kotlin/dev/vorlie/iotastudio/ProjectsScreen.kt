package dev.vorlie.iotastudio

import android.content.Context
import android.net.Uri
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
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import org.json.JSONArray
import org.json.JSONObject

private val ProjBg = Color(0xFF0B0D12)
private val ProjCard = Color(0xFF141824)
private val ProjBorder = Color(0xFF283146)
private val ProjAccent = Color(0xFF38D4FF)
private val ProjText = Color(0xFFF1F5F9)
private val ProjMuted = Color(0xFF94A3B8)

data class BundledTemplateItem(
    val id: String,
    val label: String,
    val subtitle: String,
    val assetFile: String,
)

data class RecentProjectEntry(
    val name: String,
    val uriString: String,
)

object RecentProjectsStore {
    private const val PREFS = "iota_recent_projects"
    private const val KEY = "items_json"
    private const val MAX_ITEMS = 6

    fun load(context: Context): List<RecentProjectEntry> {
        val raw = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString(KEY, "[]") ?: "[]"
        return try {
            val arr = JSONArray(raw)
            (0 until arr.length()).mapNotNull { i ->
                val obj = arr.optJSONObject(i) ?: return@mapNotNull null
                val name = obj.optString("name")
                val uri = obj.optString("uri")
                if (name.isNotBlank() && uri.isNotBlank()) RecentProjectEntry(name, uri) else null
            }
        } catch (_: Exception) {
            emptyList()
        }
    }

    fun record(context: Context, name: String, uri: Uri): List<RecentProjectEntry> {
        val uriStr = uri.toString()
        val updated = listOf(RecentProjectEntry(name, uriStr)) +
            load(context).filterNot { it.uriString == uriStr }
        val trimmed = updated.take(MAX_ITEMS)
        val arr = JSONArray()
        trimmed.forEach { entry ->
            arr.put(JSONObject().put("name", entry.name).put("uri", entry.uriString))
        }
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
            .putString(KEY, arr.toString())
            .apply()
        return trimmed
    }
}

@Composable
fun ProjectsScreen(
    windowMetrics: StudioWindowMetrics,
    activePresetLabel: String,
    isDirty: Boolean,
    templates: List<BundledTemplateItem>,
    recentProjects: List<RecentProjectEntry>,
    onSelectTemplate: (BundledTemplateItem) -> Unit,
    onOpenRecent: (RecentProjectEntry) -> Unit,
    onOpenProjectFile: () -> Unit,
    onSaveProjectAs: () -> Unit,
    onNewBlankProject: () -> Unit,
    onOpenExport: () -> Unit,
    onBack: () -> Unit,
) {
    val useTwoColumns = windowMetrics.isTablet || windowMetrics.isLandscape

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(ProjBg)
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
                    onClick = onBack,
                    color = ProjCard,
                    shape = RoundedCornerShape(8.dp),
                    border = BorderStroke(1.dp, ProjBorder)
                ) {
                    Icon(
                        imageVector = StudioIcons.ArrowLeft,
                        contentDescription = "Back",
                        tint = ProjText,
                        modifier = Modifier
                            .padding(horizontal = 9.dp, vertical = 6.dp)
                            .size(16.dp)
                    )
                }
                Spacer(modifier = Modifier.width(10.dp))
                Column {
                    Text(
                        text = "PROJECTS",
                        color = ProjText,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.Bold,
                        letterSpacing = 1.3.sp
                    )
                    Text(
                        text = "Templates, local .iota files & export project",
                        color = ProjMuted,
                        fontSize = 11.sp
                    )
                }
            }

            Spacer(modifier = Modifier.height(12.dp))

            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                // Active project card
                Surface(
                    color = ProjCard,
                    shape = RoundedCornerShape(12.dp),
                    border = BorderStroke(1.dp, ProjBorder),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(
                        modifier = Modifier.padding(14.dp),
                        verticalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            Box(
                                modifier = Modifier
                                    .size(8.dp)
                                    .clip(CircleShape)
                                    .background(if (isDirty) Color(0xFFFFB84D) else ProjAccent)
                            )
                            Text(
                                text = activePresetLabel + if (isDirty) " (unsaved edits)" else "",
                                color = ProjText,
                                fontSize = 14.sp,
                                fontWeight = FontWeight.SemiBold,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis
                            )
                        }

                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            OutlinedButton(
                                onClick = onSaveProjectAs,
                                shape = RoundedCornerShape(9.dp),
                                border = BorderStroke(1.dp, ProjAccent),
                                colors = ButtonDefaults.outlinedButtonColors(
                                    containerColor = ProjAccent.copy(alpha = 0.14f),
                                    contentColor = ProjAccent
                                ),
                                contentPadding = PaddingValues(horizontal = 10.dp, vertical = 8.dp),
                                modifier = Modifier.weight(1f)
                            ) {
                                Text("Save As .iota", fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
                            }

                            OutlinedButton(
                                onClick = onOpenProjectFile,
                                shape = RoundedCornerShape(9.dp),
                                border = BorderStroke(1.dp, ProjBorder),
                                colors = ButtonDefaults.outlinedButtonColors(
                                    containerColor = ProjBg,
                                    contentColor = ProjText
                                ),
                                contentPadding = PaddingValues(horizontal = 10.dp, vertical = 8.dp),
                                modifier = Modifier.weight(1f)
                            ) {
                                Text("Open .iota", fontSize = 12.sp, fontWeight = FontWeight.Medium)
                            }

                            OutlinedButton(
                                onClick = onNewBlankProject,
                                shape = RoundedCornerShape(9.dp),
                                border = BorderStroke(1.dp, ProjBorder),
                                colors = ButtonDefaults.outlinedButtonColors(
                                    containerColor = ProjBg,
                                    contentColor = ProjMuted
                                ),
                                contentPadding = PaddingValues(horizontal = 10.dp, vertical = 8.dp)
                            ) {
                                Text("New", fontSize = 12.sp, fontWeight = FontWeight.Medium)
                            }
                        }

                        OutlinedButton(
                            onClick = onOpenExport,
                            shape = RoundedCornerShape(9.dp),
                            border = BorderStroke(1.dp, ProjAccent.copy(alpha = 0.65f)),
                            colors = ButtonDefaults.outlinedButtonColors(
                                containerColor = ProjAccent.copy(alpha = 0.10f),
                                contentColor = ProjAccent
                            ),
                            contentPadding = PaddingValues(horizontal = 12.dp, vertical = 9.dp),
                            modifier = Modifier.fillMaxWidth()
                        ) {
                            Icon(
                                imageVector = StudioIcons.FilmExport,
                                contentDescription = null,
                                tint = ProjAccent,
                                modifier = Modifier.size(15.dp)
                            )
                            Spacer(modifier = Modifier.width(6.dp))
                            Text("Export Video (MP4)", fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
                        }
                    }
                }

                // Recent projects (if any)
                if (recentProjects.isNotEmpty()) {
                    Text(
                        text = "RECENT FILES",
                        color = ProjMuted,
                        fontSize = 10.sp,
                        fontWeight = FontWeight.Bold,
                        letterSpacing = 1.2.sp
                    )
                    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        recentProjects.forEach { rec ->
                            Surface(
                                onClick = { onOpenRecent(rec) },
                                color = ProjCard,
                                shape = RoundedCornerShape(10.dp),
                                border = BorderStroke(1.dp, ProjBorder),
                                modifier = Modifier.fillMaxWidth()
                            ) {
                                Row(
                                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 10.dp),
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.SpaceBetween
                                ) {
                                    Text(
                                        text = rec.name,
                                        color = ProjText,
                                        fontSize = 13.sp,
                                        fontWeight = FontWeight.Medium,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis,
                                        modifier = Modifier.weight(1f)
                                    )
                                    Row(
                                        verticalAlignment = Alignment.CenterVertically,
                                        horizontalArrangement = Arrangement.spacedBy(3.dp)
                                    ) {
                                        Text(
                                            text = "Open",
                                            color = ProjAccent,
                                            fontSize = 11.sp
                                        )
                                        Icon(
                                            imageVector = StudioIcons.ChevronRight,
                                            contentDescription = null,
                                            tint = ProjAccent,
                                            modifier = Modifier.size(13.dp)
                                        )
                                    }
                                }
                            }
                        }
                    }
                    HorizontalDivider(color = ProjBorder, thickness = 1.dp)
                }

                // Bundled Templates
                Text(
                    text = "BUNDLED TEMPLATES",
                    color = ProjMuted,
                    fontSize = 10.sp,
                    fontWeight = FontWeight.Bold,
                    letterSpacing = 1.2.sp
                )

                val rows = if (useTwoColumns) templates.chunked(2) else templates.map { listOf(it) }
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    rows.forEach { pair ->
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            pair.forEach { tpl ->
                                val selected = activePresetLabel == tpl.label
                                Surface(
                                    onClick = { onSelectTemplate(tpl) },
                                    color = if (selected) ProjAccent.copy(alpha = 0.14f) else ProjCard,
                                    shape = RoundedCornerShape(10.dp),
                                    border = BorderStroke(1.dp, if (selected) ProjAccent else ProjBorder),
                                    modifier = Modifier.weight(1f)
                                ) {
                                    Row(
                                        modifier = Modifier.padding(horizontal = 12.dp, vertical = 11.dp),
                                        verticalAlignment = Alignment.CenterVertically,
                                        horizontalArrangement = Arrangement.SpaceBetween
                                    ) {
                                        Column(modifier = Modifier.weight(1f)) {
                                            Text(
                                                text = tpl.label,
                                                color = if (selected) ProjAccent else ProjText,
                                                fontSize = 13.sp,
                                                fontWeight = FontWeight.SemiBold
                                            )
                                            Text(
                                                text = tpl.subtitle,
                                                color = ProjMuted,
                                                fontSize = 11.sp,
                                                maxLines = 1,
                                                overflow = TextOverflow.Ellipsis
                                            )
                                        }
                                        if (selected) {
                                            Spacer(modifier = Modifier.width(6.dp))
                                            Text(
                                                text = "ACTIVE",
                                                color = ProjAccent,
                                                fontFamily = FontFamily.Monospace,
                                                fontSize = 10.sp,
                                                fontWeight = FontWeight.Bold
                                            )
                                        }
                                    }
                                }
                            }
                            if (useTwoColumns && pair.size == 1) {
                                Spacer(modifier = Modifier.weight(1f))
                            }
                        }
                    }
                }

                Spacer(modifier = Modifier.height(12.dp))
            }
        }
    }
}
