package com.ets2.mmi.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
import androidx.compose.runtime.staticCompositionLocalOf

val LocalMmiPalette = staticCompositionLocalOf<MmiPalette> {
    error("No MmiPalette provided")
}

@Composable
fun ETS2MMITheme(
    seedHue: Float = 210f,
    content: @Composable () -> Unit
) {
    val palette = remember(seedHue) { getMmiPalette(seedHue) }

    val colorScheme = darkColorScheme(
        primary = palette.primary,
        onPrimary = palette.onPrimary,
        primaryContainer = palette.primaryContainer,
        onPrimaryContainer = palette.onPrimaryContainer,
        background = palette.background,
        surface = palette.cardBg,
        onSurface = palette.textPrimary,
        surfaceVariant = palette.surfaceContainerHigh,
        onSurfaceVariant = palette.textSecondary
    )

    CompositionLocalProvider(LocalMmiPalette provides palette) {
        MaterialTheme(
            colorScheme = colorScheme,
            content = content
        )
    }
}
