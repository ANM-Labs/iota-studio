package dev.vorlie.iotastudio

import android.content.res.Configuration
import androidx.compose.runtime.Composable
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp

enum class StudioLayoutClass {
    CompactPhone,
    LandscapePhone,
    Tablet,
}

data class StudioWindowMetrics(
    val layoutClass: StudioLayoutClass,
    val isLandscape: Boolean,
    val isCompactWidth: Boolean,
    val screenWidthDp: Int,
    val screenHeightDp: Int,
    val inspectorRailWidth: Dp,
    val pageMaxWidth: Dp,
) {
    val isTablet: Boolean get() = layoutClass == StudioLayoutClass.Tablet
    val usesSideInspector: Boolean get() = isLandscape || isTablet
}

@Composable
fun rememberStudioWindowMetrics(): StudioWindowMetrics {
    val cfg = LocalConfiguration.current
    val isLandscape = cfg.orientation == Configuration.ORIENTATION_LANDSCAPE
    val isTablet = cfg.smallestScreenWidthDp >= 600
    val layoutClass = when {
        isTablet -> StudioLayoutClass.Tablet
        isLandscape -> StudioLayoutClass.LandscapePhone
        else -> StudioLayoutClass.CompactPhone
    }
    val inspectorRailWidth = when (layoutClass) {
        StudioLayoutClass.Tablet -> if (isLandscape) 360.dp else 320.dp
        StudioLayoutClass.LandscapePhone -> (cfg.screenWidthDp * 0.38f).dp.coerceIn(240.dp, 320.dp)
        StudioLayoutClass.CompactPhone -> Dp.Unspecified
    }
    val pageMaxWidth = if (isTablet) 720.dp else Dp.Unspecified
    return StudioWindowMetrics(
        layoutClass = layoutClass,
        isLandscape = isLandscape,
        isCompactWidth = cfg.screenWidthDp < 420,
        screenWidthDp = cfg.screenWidthDp,
        screenHeightDp = cfg.screenHeightDp,
        inspectorRailWidth = inspectorRailWidth,
        pageMaxWidth = pageMaxWidth,
    )
}
