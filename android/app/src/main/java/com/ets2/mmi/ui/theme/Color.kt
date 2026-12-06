package com.ets2.mmi.ui.theme

import androidx.compose.ui.graphics.Color
import kotlin.math.abs

fun hslToColor(h: Float, s: Float, l: Float, alpha: Float = 1f): Color {
    val hNorm = ((h % 360f) + 360f) % 360f
    val sClamped = s.coerceIn(0f, 1f)
    val lClamped = l.coerceIn(0f, 1f)

    val c = (1f - abs(2f * lClamped - 1f)) * sClamped
    val x = c * (1f - abs(((hNorm / 60f) % 2f) - 1f))
    val m = lClamped - c * 0.5f

    val (r1, g1, b1) = when {
        hNorm < 60f -> Triple(c, x, 0f)
        hNorm < 120f -> Triple(x, c, 0f)
        hNorm < 180f -> Triple(0f, c, x)
        hNorm < 240f -> Triple(0f, x, c)
        hNorm < 300f -> Triple(x, 0f, c)
        else -> Triple(c, 0f, x)
    }

    return Color(
        red = (r1 + m).coerceIn(0f, 1f),
        green = (g1 + m).coerceIn(0f, 1f),
        blue = (b1 + m).coerceIn(0f, 1f),
        alpha = alpha
    )
}

data class MmiPalette(
    val background: Color,
    val cardBg: Color,
    val cardBorder: Color,
    val primary: Color,
    val onPrimary: Color,
    val primaryContainer: Color,
    val onPrimaryContainer: Color,
    val surfaceContainer: Color,
    val surfaceContainerHigh: Color,
    val surfaceContainerHighest: Color,
    val textPrimary: Color,
    val textSecondary: Color,
    val cardCornerRadiusDp: Float,
    val btnCornerRadiusDp: Float
)

fun getMmiPalette(seedHue: Float = 210f): MmiPalette {
    return MmiPalette(
        background = hslToColor(seedHue, 0.28f, 0.04f),
        cardBg = hslToColor(seedHue, 0.24f, 0.10f),
        cardBorder = hslToColor(seedHue, 0.22f, 0.32f, 0.65f),
        primary = hslToColor(seedHue, 0.88f, 0.74f),
        onPrimary = hslToColor(seedHue, 0.70f, 0.12f),
        primaryContainer = hslToColor(seedHue, 0.60f, 0.26f),
        onPrimaryContainer = hslToColor(seedHue, 0.92f, 0.90f),
        surfaceContainer = hslToColor(seedHue, 0.26f, 0.14f),
        surfaceContainerHigh = hslToColor(seedHue, 0.28f, 0.19f),
        surfaceContainerHighest = hslToColor(seedHue, 0.30f, 0.25f),
        textPrimary = Color(0xFFF1F3F5),
        textSecondary = hslToColor(seedHue, 0.18f, 0.72f),
        cardCornerRadiusDp = 36f,
        btnCornerRadiusDp = 28f
    )
}
