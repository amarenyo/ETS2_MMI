package com.ets2.mmi.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.ets2.mmi.ui.theme.LocalMmiPalette

@Composable
fun PillBadge(
    text: String,
    modifier: Modifier = Modifier,
    backgroundColor: Color? = null,
    textColor: Color? = null,
    fontSizeSp: Int = 16
) {
    val palette = LocalMmiPalette.current
    val bg = backgroundColor ?: palette.primaryContainer
    val fg = textColor ?: palette.onPrimaryContainer

    Box(
        modifier = modifier
            .background(
                color = bg,
                shape = RoundedCornerShape(percent = 50)
            )
            .padding(horizontal = 22.dp, vertical = 9.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = text,
            color = fg,
            fontSize = fontSizeSp.sp,
            fontWeight = FontWeight.Bold,
            maxLines = 1
        )
    }
}
