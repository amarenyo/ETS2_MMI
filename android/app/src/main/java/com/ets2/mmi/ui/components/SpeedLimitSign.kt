package com.ets2.mmi.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.roundToInt

@Composable
fun SpeedLimitSign(
    speedLimitKmh: Float,
    modifier: Modifier = Modifier
) {
    val safeLimit = if (speedLimitKmh.isFinite() && speedLimitKmh >= 0f) speedLimitKmh else 0f
    val limitInt = safeLimit.roundToInt()

    BoxWithConstraints(
        modifier = modifier
            .fillMaxHeight()
            .aspectRatio(1f, matchHeightConstraintsFirst = true),
        contentAlignment = Alignment.Center
    ) {
        val availableSize = minOf(maxWidth, maxHeight)
        val diameter = (availableSize * 0.94f).coerceIn(40.dp, 300.dp)

        if (limitInt > 0) {
            Box(
                modifier = Modifier
                    .size(diameter)
                    .aspectRatio(1f)
                    .shadow(elevation = 10.dp, shape = CircleShape, spotColor = Color(0x66EB2B2B))
                    .background(color = Color(0xFFEB2B2B), shape = CircleShape),
                contentAlignment = Alignment.Center
            ) {
                Box(
                    modifier = Modifier
                        .size(diameter * 0.74f)
                        .aspectRatio(1f)
                        .background(color = Color(0xFFFAFAFA), shape = CircleShape),
                    contentAlignment = Alignment.Center
                ) {
                    Text(
                        text = "$limitInt",
                        color = Color(0xFF141416),
                        fontSize = (diameter.value * 0.38f).sp,
                        fontWeight = FontWeight.Black
                    )
                }
            }
        } else {
            // Unrestricted / No Speed Limit Sign
            Box(
                modifier = Modifier
                    .size(diameter)
                    .aspectRatio(1f)
                    .background(color = Color(0x66596373), shape = CircleShape),
                contentAlignment = Alignment.Center
            ) {
                Box(
                    modifier = Modifier
                        .size(diameter * 0.74f)
                        .aspectRatio(1f)
                        .background(color = Color(0xD9ECEEF2), shape = CircleShape),
                    contentAlignment = Alignment.Center
                ) {
                    Text(
                        text = "--",
                        color = Color(0xFF555B66),
                        fontSize = (diameter.value * 0.34f).sp,
                        fontWeight = FontWeight.Black
                    )
                }
            }
        }
    }
}
