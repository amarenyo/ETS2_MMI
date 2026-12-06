package com.ets2.mmi.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import com.ets2.mmi.model.MmiLayoutMode
import com.ets2.mmi.ui.theme.LocalMmiPalette

@Composable
fun SettingsDialog(
    currentHost: String,
    currentLayout: MmiLayoutMode,
    isDemoActive: Boolean,
    isDiscordLeft: Boolean,
    onDismiss: () -> Unit,
    onSaveHost: (String) -> Unit,
    onSelectLayout: (MmiLayoutMode) -> Unit,
    onToggleDemo: () -> Unit,
    onSetDiscordLeft: (Boolean) -> Unit
) {
    val palette = LocalMmiPalette.current
    var hostInput by remember { mutableStateOf(currentHost) }

    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = RoundedCornerShape(28.dp),
            color = palette.cardBg,
            shadowElevation = 24.dp,
            modifier = Modifier
                .width(440.dp)
                .padding(16.dp)
        ) {
            Column(
                modifier = Modifier
                    .padding(24.dp)
                    .fillMaxWidth()
            ) {
                Text(
                    text = "Settings",
                    color = palette.textPrimary,
                    fontSize = 22.sp,
                    fontWeight = FontWeight.Black
                )

                Spacer(modifier = Modifier.height(16.dp))

                // Server Address
                Text(
                    text = "Windows Server IP & Port:",
                    color = palette.textSecondary,
                    fontSize = 13.sp,
                    fontWeight = FontWeight.SemiBold
                )
                Spacer(modifier = Modifier.height(6.dp))
                OutlinedTextField(
                    value = hostInput,
                    onValueChange = { hostInput = it },
                    singleLine = true,
                    colors = OutlinedTextFieldDefaults.colors(
                        focusedTextColor = palette.textPrimary,
                        unfocusedTextColor = palette.textPrimary,
                        focusedBorderColor = palette.primary,
                        unfocusedBorderColor = palette.surfaceContainerHighest,
                        focusedContainerColor = palette.surfaceContainer,
                        unfocusedContainerColor = palette.surfaceContainer
                    ),
                    modifier = Modifier.fillMaxWidth()
                )

                Spacer(modifier = Modifier.height(16.dp))

                // Layout Mode
                Text(
                    text = "Display Layout:",
                    color = palette.textSecondary,
                    fontSize = 13.sp,
                    fontWeight = FontWeight.SemiBold
                )
                Spacer(modifier = Modifier.height(6.dp))
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    MmiLayoutMode.entries.forEach { mode ->
                        val isSelected = (mode == currentLayout)
                        Box(
                            modifier = Modifier
                                .weight(1f)
                                .background(
                                    color = if (isSelected) palette.primary else palette.surfaceContainerHigh,
                                    shape = RoundedCornerShape(12.dp)
                                )
                                .clickable { onSelectLayout(mode) }
                                .padding(vertical = 10.dp),
                            contentAlignment = Alignment.Center
                        ) {
                            Text(
                                text = when (mode) {
                                    MmiLayoutMode.SPLIT_SCREEN -> "Split"
                                    MmiLayoutMode.FULL_NAV -> "Full Nav"
                                    MmiLayoutMode.FULL_MMI -> "Full MMI"
                                },
                                color = if (isSelected) palette.onPrimary else palette.textPrimary,
                                fontSize = 13.sp,
                                fontWeight = FontWeight.Bold
                            )
                        }
                    }
                }

                Spacer(modifier = Modifier.height(16.dp))

                // Discord Voice Overlay Position (Split & Fullscreen)
                Text(
                    text = "Discord Position (Split & Fullscreen):",
                    color = palette.textSecondary,
                    fontSize = 13.sp,
                    fontWeight = FontWeight.SemiBold
                )
                Spacer(modifier = Modifier.height(6.dp))
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    // Option 1: Default
                    Box(
                        modifier = Modifier
                            .weight(1f)
                            .background(
                                color = if (!isDiscordLeft) palette.primary else palette.surfaceContainerHigh,
                                shape = RoundedCornerShape(12.dp)
                            )
                            .clickable { onSetDiscordLeft(false) }
                            .padding(vertical = 10.dp),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = "Default",
                            color = if (!isDiscordLeft) palette.onPrimary else palette.textPrimary,
                            fontSize = 12.sp,
                            fontWeight = FontWeight.Bold
                        )
                    }

                    // Option 2: Left Side (Split)
                    Box(
                        modifier = Modifier
                            .weight(1f)
                            .background(
                                color = if (isDiscordLeft) palette.primary else palette.surfaceContainerHigh,
                                shape = RoundedCornerShape(12.dp)
                            )
                            .clickable { onSetDiscordLeft(true) }
                            .padding(vertical = 10.dp),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = "Left Side (Split)",
                            color = if (isDiscordLeft) palette.onPrimary else palette.textPrimary,
                            fontSize = 12.sp,
                            fontWeight = FontWeight.Bold
                        )
                    }
                }
                Spacer(modifier = Modifier.height(4.dp))
                Text(
                    text = if (isDiscordLeft) "Left: Discord top-left, Speed & Nav bottom-left. Right: 100% Media Player."
                           else "Default: Discord inside the right header area.",
                    color = palette.textSecondary.copy(alpha = 0.75f),
                    fontSize = 10.sp,
                    lineHeight = 13.sp
                )

                Spacer(modifier = Modifier.height(20.dp))

                // Bottom Action Buttons
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    // Demo Mode Button
                    Button(
                        onClick = onToggleDemo,
                        colors = ButtonDefaults.buttonColors(
                            containerColor = if (isDemoActive) palette.primary else palette.surfaceContainerHighest,
                            contentColor = if (isDemoActive) palette.onPrimary else palette.textPrimary
                        ),
                        shape = RoundedCornerShape(12.dp)
                    ) {
                        Text(
                            text = if (isDemoActive) "Demo: ON" else "Demo Mode",
                            fontWeight = FontWeight.Bold,
                            fontSize = 12.sp
                        )
                    }

                    // Save & Close Button
                    Button(
                        onClick = {
                            onSaveHost(hostInput)
                            onDismiss()
                        },
                        colors = ButtonDefaults.buttonColors(
                            containerColor = palette.primary,
                            contentColor = palette.onPrimary
                        ),
                        shape = RoundedCornerShape(12.dp)
                    ) {
                        Text(
                            text = "Save",
                            fontWeight = FontWeight.ExtraBold,
                            fontSize = 13.sp
                        )
                    }
                }
            }
        }
    }
}
