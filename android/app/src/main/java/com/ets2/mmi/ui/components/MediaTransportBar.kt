package com.ets2.mmi.ui.components

import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.ripple.rememberRipple
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.scale
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.ets2.mmi.ui.theme.LocalMmiPalette

@Composable
fun MediaTransportBar(
    isPlaying: Boolean,
    isRadio: Boolean,
    onPrev: () -> Unit,
    onPlayPause: () -> Unit,
    onNext: () -> Unit,
    modifier: Modifier = Modifier
) {
    val palette = LocalMmiPalette.current

    val fabScale by animateFloatAsState(
        targetValue = if (isPlaying) 1.0f else 0.95f,
        label = "FabScale"
    )

    Row(
        modifier = modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.Center,
        verticalAlignment = Alignment.CenterVertically
    ) {
        // Previous Button (Track or Radio Station)
        val prevLabel = if (isRadio) "◀ Station" else "|◀"
        val btnWidth = if (isRadio) 100.dp else 66.dp

        Box(
            modifier = Modifier
                .width(btnWidth)
                .height(48.dp)
                .background(
                    color = palette.surfaceContainerHighest,
                    shape = RoundedCornerShape(24.dp)
                )
                .clickable(
                    interactionSource = remember { MutableInteractionSource() },
                    indication = rememberRipple(bounded = true),
                    onClick = onPrev
                ),
            contentAlignment = Alignment.Center
        ) {
            Text(
                text = prevLabel,
                color = palette.textPrimary,
                fontSize = if (isRadio) 14.sp else 18.sp,
                fontWeight = FontWeight.Bold
            )
        }

        Box(modifier = Modifier.width(if (isRadio) 18.dp else 28.dp))

        // Play/Pause Squircle FAB
        Box(
            modifier = Modifier
                .scale(fabScale)
                .width(82.dp)
                .height(56.dp)
                .background(
                    color = palette.primary,
                    shape = RoundedCornerShape(if (isPlaying) 20.dp else 28.dp)
                )
                .clickable(
                    interactionSource = remember { MutableInteractionSource() },
                    indication = rememberRipple(bounded = true),
                    onClick = onPlayPause
                ),
            contentAlignment = Alignment.Center
        ) {
            if (isPlaying) {
                // Slender, filigree pause icon with rounded caps
                Canvas(modifier = Modifier.size(width = 16.dp, height = 20.dp)) {
                    val barWidth = 3.5.dp.toPx()
                    val barSpacing = 5.5.dp.toPx()
                    val cornerRadius = CornerRadius(1.75.dp.toPx(), 1.75.dp.toPx())
                    val totalW = barWidth * 2 + barSpacing
                    val startX = (size.width - totalW) * 0.5f

                    // Left bar
                    drawRoundRect(
                        color = palette.onPrimary,
                        topLeft = Offset(x = startX, y = 0f),
                        size = Size(barWidth, size.height),
                        cornerRadius = cornerRadius
                    )
                    // Right bar
                    drawRoundRect(
                        color = palette.onPrimary,
                        topLeft = Offset(x = startX + barWidth + barSpacing, y = 0f),
                        size = Size(barWidth, size.height),
                        cornerRadius = cornerRadius
                    )
                }
            } else {
                Text(
                    text = "▶",
                    color = palette.onPrimary,
                    fontSize = 22.sp,
                    fontWeight = FontWeight.Black
                )
            }
        }

        Box(modifier = Modifier.width(if (isRadio) 18.dp else 28.dp))

        // Next Button (Track or Radio Station)
        val nextLabel = if (isRadio) "Station ▶" else "▶|"

        Box(
            modifier = Modifier
                .width(btnWidth)
                .height(48.dp)
                .background(
                    color = palette.surfaceContainerHighest,
                    shape = RoundedCornerShape(24.dp)
                )
                .clickable(
                    interactionSource = remember { MutableInteractionSource() },
                    indication = rememberRipple(bounded = true),
                    onClick = onNext
                ),
            contentAlignment = Alignment.Center
        ) {
            Text(
                text = nextLabel,
                color = palette.textPrimary,
                fontSize = if (isRadio) 14.sp else 18.sp,
                fontWeight = FontWeight.Bold
            )
        }
    }
}
