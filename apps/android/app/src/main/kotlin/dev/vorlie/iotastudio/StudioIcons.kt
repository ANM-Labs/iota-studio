package dev.vorlie.iotastudio

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.PathBuilder
import androidx.compose.ui.graphics.vector.path
import androidx.compose.ui.unit.dp
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin

/**
 * Custom Lucide/Tabler-inspired thin-stroke vector icons for Iota Studio.
 * All icons use a 24x24 viewport with SolidColor(Color.White) so Compose Icon(tint = ...)
 * tints them cleanly across all Android OEMs.
 */
object StudioIcons {
    private val WhiteBrush = SolidColor(Color.White)

    private inline fun strokeIcon(
        name: String,
        block: ImageVector.Builder.() -> Unit,
    ): ImageVector = ImageVector.Builder(
        name = name,
        defaultWidth = 24.dp,
        defaultHeight = 24.dp,
        viewportWidth = 24f,
        viewportHeight = 24f,
    ).apply {
        block()
    }.build()

    private fun ImageVector.Builder.strokePath(
        strokeWidth: Float = 1.9f,
        builder: PathBuilder.() -> Unit,
    ) {
        path(
            fill = null,
            stroke = WhiteBrush,
            strokeLineWidth = strokeWidth,
            strokeLineCap = StrokeCap.Round,
            strokeLineJoin = StrokeJoin.Round,
            pathBuilder = builder,
        )
    }

    private fun ImageVector.Builder.fillPath(
        builder: PathBuilder.() -> Unit,
    ) {
        path(
            fill = WhiteBrush,
            stroke = null,
            pathBuilder = builder,
        )
    }

    private fun PathBuilder.circle(cx: Float, cy: Float, r: Float) {
        moveTo(cx + r, cy)
        arcTo(r, r, 0f, isMoreThanHalf = true, isPositiveArc = true, cx - r, cy)
        arcTo(r, r, 0f, isMoreThanHalf = true, isPositiveArc = true, cx + r, cy)
        close()
    }

    val ArrowLeft: ImageVector by lazy {
        strokeIcon("ArrowLeft") {
            strokePath {
                moveTo(19f, 12f)
                lineTo(5f, 12f)
                moveTo(12f, 19f)
                lineTo(5f, 12f)
                lineTo(12f, 5f)
            }
        }
    }

    val Close: ImageVector by lazy {
        strokeIcon("Close") {
            strokePath {
                moveTo(18f, 6f)
                lineTo(6f, 18f)
                moveTo(6f, 6f)
                lineTo(18f, 18f)
            }
        }
    }

    val ChevronDown: ImageVector by lazy {
        strokeIcon("ChevronDown") {
            strokePath(strokeWidth = 2.0f) {
                moveTo(6f, 9f)
                lineTo(12f, 15f)
                lineTo(18f, 9f)
            }
        }
    }

    val ChevronRight: ImageVector by lazy {
        strokeIcon("ChevronRight") {
            strokePath(strokeWidth = 2.0f) {
                moveTo(9f, 6f)
                lineTo(15f, 12f)
                lineTo(9f, 18f)
            }
        }
    }

    val Plus: ImageVector by lazy {
        strokeIcon("Plus") {
            strokePath(strokeWidth = 2.0f) {
                moveTo(12f, 5f)
                lineTo(12f, 19f)
                moveTo(5f, 12f)
                lineTo(19f, 12f)
            }
        }
    }

    val Minus: ImageVector by lazy {
        strokeIcon("Minus") {
            strokePath(strokeWidth = 2.0f) {
                moveTo(5f, 12f)
                lineTo(19f, 12f)
            }
        }
    }

    val MoreVert: ImageVector by lazy {
        strokeIcon("MoreVert") {
            fillPath {
                circle(12f, 5.5f, 1.45f)
                circle(12f, 12f, 1.45f)
                circle(12f, 18.5f, 1.45f)
            }
        }
    }

    val Play: ImageVector by lazy {
        strokeIcon("Play") {
            fillPath {
                moveTo(7.5f, 5.0f)
                lineTo(19.2f, 12.0f)
                lineTo(7.5f, 19.0f)
                close()
            }
        }
    }

    val Pause: ImageVector by lazy {
        strokeIcon("Pause") {
            strokePath(strokeWidth = 2.6f) {
                moveTo(8.5f, 5.5f)
                lineTo(8.5f, 18.5f)
                moveTo(15.5f, 5.5f)
                lineTo(15.5f, 18.5f)
            }
        }
    }

    val Undo: ImageVector by lazy {
        strokeIcon("Undo") {
            strokePath {
                moveTo(8f, 5f)
                lineTo(4f, 9f)
                lineTo(8f, 13f)
                moveTo(4f, 9f)
                lineTo(14.5f, 9f)
                arcTo(4.5f, 4.5f, 0f, isMoreThanHalf = true, isPositiveArc = true, 14.5f, 18f)
                lineTo(10f, 18f)
            }
        }
    }

    val Redo: ImageVector by lazy {
        strokeIcon("Redo") {
            strokePath {
                moveTo(16f, 5f)
                lineTo(20f, 9f)
                lineTo(16f, 13f)
                moveTo(20f, 9f)
                lineTo(9.5f, 9f)
                arcTo(4.5f, 4.5f, 0f, isMoreThanHalf = true, isPositiveArc = false, 9.5f, 18f)
                lineTo(14f, 18f)
            }
        }
    }

    val RotateScreen: ImageVector by lazy {
        strokeIcon("RotateScreen") {
            strokePath {
                moveTo(20.5f, 12f)
                arcTo(8.5f, 8.5f, 0f, isMoreThanHalf = true, isPositiveArc = true, 18.0f, 6.0f)
                moveTo(20.5f, 4.5f)
                lineTo(20.5f, 9.2f)
                lineTo(15.8f, 9.2f)
            }
        }
    }

    val MusicNote: ImageVector by lazy {
        strokeIcon("MusicNote") {
            strokePath {
                moveTo(9f, 17.5f)
                lineTo(9f, 5.5f)
                lineTo(20f, 3.8f)
                lineTo(20f, 15.5f)
                circle(6.5f, 17.5f, 2.5f)
                circle(17.5f, 15.5f, 2.5f)
            }
        }
    }

    val Settings: ImageVector by lazy {
        strokeIcon("Settings") {
            strokePath(strokeWidth = 1.8f) {
                circle(12f, 12f, 3.0f)
                circle(12f, 12f, 6.6f)
                for (i in 0 until 8) {
                    val rad = (i * 45.0) * PI / 180.0
                    val cs = cos(rad).toFloat()
                    val sn = sin(rad).toFloat()
                    moveTo(12f + cs * 6.8f, 12f + sn * 6.8f)
                    lineTo(12f + cs * 9.5f, 12f + sn * 9.5f)
                }
            }
        }
    }

    val FilmExport: ImageVector by lazy {
        strokeIcon("FilmExport") {
            strokePath {
                moveTo(20f, 15f)
                lineTo(20f, 18.5f)
                arcTo(1.5f, 1.5f, 0f, isMoreThanHalf = false, isPositiveArc = true, 18.5f, 20f)
                lineTo(5.5f, 20f)
                arcTo(1.5f, 1.5f, 0f, isMoreThanHalf = false, isPositiveArc = true, 4f, 18.5f)
                lineTo(4f, 15f)
                moveTo(12f, 15f)
                lineTo(12f, 4f)
                moveTo(7.5f, 8.5f)
                lineTo(12f, 4f)
                lineTo(16.5f, 8.5f)
            }
        }
    }

    val Share: ImageVector by lazy {
        strokeIcon("Share") {
            strokePath {
                circle(18f, 5f, 2.5f)
                circle(6f, 12f, 2.5f)
                circle(18f, 19f, 2.5f)
                moveTo(8.2f, 13.3f)
                lineTo(15.8f, 17.7f)
                moveTo(15.8f, 6.3f)
                lineTo(8.2f, 10.7f)
            }
        }
    }
}
