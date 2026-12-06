package com.ets2.mmi.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.ets2.mmi.ui.theme.LocalMmiPalette
import kotlin.math.roundToInt

@Composable
fun SpeedometerCard(
    speedKmh: Float,
    modifier: Modifier = Modifier
) {
    val palette = LocalMmiPalette.current
    val safeSpeed = if (speedKmh.isFinite() && speedKmh >= 0f) speedKmh else 0f
    val speedInt = safeSpeed.roundToInt()

    Box(
        modifier = modifier
            .fillMaxWidth()
            .height(76.dp)
            .background(
                color = palette.surfaceContainerHigh,
                shape = RoundedCornerShape(22.dp)
            ),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = "$speedInt km/h",
            color = palette.textPrimary,
            fontSize = 40.sp,
            fontWeight = FontWeight.Black,
            letterSpacing = 1.sp
        )
    }
}
