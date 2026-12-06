package com.ets2.mmi.ui.components

import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.ets2.mmi.ui.theme.LocalMmiPalette
import kotlin.math.sin

@Composable
fun WavyProgressBar(
    positionSec: Float,
    durationSec: Float,
    isPlaying: Boolean,
    isRadio: Boolean,
    modifier: Modifier = Modifier
) {
    val palette = LocalMmiPalette.current

    val infiniteTransition = rememberInfiniteTransition(label = "WavePhase")
    val phase by infiniteTransition.animateFloat(
        initialValue = 0f,
        targetValue = 6.28318f,
        animationSpec = infiniteRepeatable(
            animation = tween(durationMillis = 1400, easing = LinearEasing)
        ),
        label = "Phase"
    )

    val safePos = if (positionSec.isFinite() && positionSec >= 0f) positionSec else 0f
    val safeDur = if (durationSec.isFinite() && durationSec >= 0f) durationSec else 0f

    val progress = if (safeDur > 0.1f) {
        (safePos / safeDur).coerceIn(0f, 1f)
    } else {
        1f
    }

    Column(modifier = modifier.fillMaxWidth()) {
        Canvas(
            modifier = Modifier
                .fillMaxWidth()
                .height(28.dp)
        ) {
            val w = size.width
            val centerY = size.height / 2f
            val activeEndX = w * progress

            // 1. Inactive Background Track
            val inactiveStartX = (activeEndX + 10.dp.toPx()).coerceAtMost(w)
            if (w > inactiveStartX + 4f) {
                drawLine(
                    color = palette.surfaceContainerHighest,
                    start = Offset(inactiveStartX, centerY),
                    end = Offset(w, centerY),
                    strokeWidth = 6.dp.toPx(),
                    cap = StrokeCap.Round
                )
                // Inactive Track End Dot
                drawCircle(
                    color = palette.primary,
                    radius = 3.5.dp.toPx(),
                    center = Offset(w - 3.dp.toPx(), centerY)
                )
            }

            // 2. Active Wavy or Straight Line
            val waveEndX = (activeEndX - 6.dp.toPx()).coerceAtLeast(0f)
            val amp = if (isPlaying) 4.5.dp.toPx() else 0f
            val freq = 0.08f

            if (waveEndX > 2f) {
                val path = Path()
                val y0 = centerY + amp * sin(-phase)
                path.moveTo(0f, y0)

                var x = 2f
                while (x <= waveEndX) {
                    val y = centerY + amp * sin(x * freq - phase)
                    path.lineTo(x, y)
                    x += 3f
                }
                val yLast = centerY + amp * sin(waveEndX * freq - phase)
                path.lineTo(waveEndX, yLast)

                drawPath(
                    path = path,
                    color = palette.primary,
                    style = Stroke(width = 6.5.dp.toPx(), cap = StrokeCap.Round)
                )
            }

            // 3. Squircle Thumb at Active Position
            val thumbW = 7.dp.toPx()
            val thumbH = 20.dp.toPx()
            drawRoundRect(
                color = palette.primary,
                topLeft = Offset(activeEndX - thumbW / 2f, centerY - thumbH / 2f),
                size = Size(thumbW, thumbH),
                cornerRadius = CornerRadius(4.dp.toPx(), 4.dp.toPx())
            )
        }

        // Time labels below progress bar
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(top = 2.dp)
        ) {
            if (!isRadio && durationSec > 0.1f) {
                Text(
                    text = formatTime(positionSec),
                    color = palette.textSecondary,
                    fontSize = 13.sp,
                    fontWeight = FontWeight.SemiBold
                )
                Spacer(modifier = Modifier.weight(1f))
                Text(
                    text = formatTime(durationSec),
                    color = palette.textSecondary,
                    fontSize = 13.sp,
                    fontWeight = FontWeight.SemiBold
                )
            } else {
                Text(
                    text = "● LIVE DIGITAL STREAM",
                    color = palette.primary,
                    fontSize = 12.sp,
                    fontWeight = FontWeight.Bold
                )
            }
        }
    }
}

private fun formatTime(seconds: Float): String {
    val safeSec = if (seconds.isFinite() && seconds >= 0f) seconds else 0f
    val totalSec = safeSec.toInt().coerceAtLeast(0)
    val m = totalSec / 60
    val s = totalSec % 60
    return String.format(java.util.Locale.US, "%d:%02d", m, s)
}
