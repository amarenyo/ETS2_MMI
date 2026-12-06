package com.ets2.mmi.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import coil.compose.AsyncImage
import com.ets2.mmi.ui.theme.LocalMmiPalette

@Composable
fun MediaArtwork(
    imageUrl: String?,
    isRadio: Boolean,
    modifier: Modifier = Modifier,
    size: Dp = 180.dp
) {
    val palette = LocalMmiPalette.current
    val cornerRadius = 32.dp

    Box(
        modifier = modifier
            .size(size)
            .shadow(
                elevation = 20.dp,
                shape = RoundedCornerShape(cornerRadius),
                ambientColor = palette.primary,
                spotColor = palette.primary
            )
            .background(
                color = palette.surfaceContainerHigh,
                shape = RoundedCornerShape(cornerRadius)
            ),
        contentAlignment = Alignment.Center
    ) {
        if (!imageUrl.isNullOrEmpty()) {
            AsyncImage(
                model = imageUrl,
                contentDescription = "Cover Art",
                modifier = Modifier
                    .size(size)
                    .background(palette.surfaceContainerHigh, RoundedCornerShape(cornerRadius)),
                contentScale = ContentScale.Crop
            )
        } else {
            Text(
                text = if (isRadio) "((o))" else "♫",
                color = palette.primary,
                fontSize = (size.value * 0.32f).sp,
                fontWeight = FontWeight.Black
            )
        }
    }
}
