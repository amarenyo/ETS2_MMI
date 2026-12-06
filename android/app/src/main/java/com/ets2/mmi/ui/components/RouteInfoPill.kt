package com.ets2.mmi.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.ets2.mmi.ui.theme.LocalMmiPalette
import java.util.Locale
import kotlin.math.roundToInt

@Composable
fun RouteInfoPill(
    distanceMeters: Float,
    timeSeconds: Float,
    fuelPct: Float,
    gear: Int = 0,
    isGameConnected: Boolean = true,
    modifier: Modifier = Modifier
) {
    val palette = LocalMmiPalette.current

    val safeDist = if (distanceMeters.isFinite() && distanceMeters >= 0f) distanceMeters else 0f
    val safeTime = if (timeSeconds.isFinite() && timeSeconds >= 0f) timeSeconds else 0f
    val safeFuel = if (fuelPct.isFinite() && fuelPct >= 0f) fuelPct else 100f

    val text = if (!isGameConnected) {
        "Ready  •  Waiting for ETS2"
    } else if (safeDist > 100f) {
        val distKm = safeDist / 1000f
        val etaMin = (safeTime / 60f).roundToInt().coerceAtLeast(0)
        val h = etaMin / 60
        val m = etaMin % 60
        String.format(Locale.US, "%.1f km  •  %dh %02dm", distKm, h, m)
    } else {
        val fuelInt = safeFuel.roundToInt().coerceIn(0, 100)
        "Fuel $fuelInt%"
    }

    Box(
        modifier = modifier
            .fillMaxWidth()
            .background(
                color = palette.surfaceContainerHigh,
                shape = RoundedCornerShape(percent = 50)
            )
            .padding(horizontal = 20.dp, vertical = 11.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = text,
            color = palette.textPrimary,
            fontSize = 16.sp,
            fontWeight = FontWeight.Bold,
            maxLines = 1
        )
    }
}
