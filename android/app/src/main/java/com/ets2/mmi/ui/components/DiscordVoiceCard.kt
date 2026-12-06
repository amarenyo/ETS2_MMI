package com.ets2.mmi.ui.components

import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Headphones
import androidx.compose.material.icons.filled.Mic
import androidx.compose.material.icons.filled.MicOff
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import coil.compose.AsyncImage
import com.ets2.mmi.model.DiscordVoiceData
import com.ets2.mmi.ui.theme.LocalMmiPalette

@Composable
fun DiscordVoiceCard(
    discord: DiscordVoiceData?,
    onToggleMute: () -> Unit,
    onToggleDeafen: () -> Unit,
    modifier: Modifier = Modifier
) {
    if (discord == null || !discord.connected) return

    val palette = LocalMmiPalette.current
    val isSpeaking = discord.speaking
    val isMuted = discord.muted
    val isDeafened = discord.deafened

    // Animated pulsating green glow for speaking
    val infiniteTransition = rememberInfiniteTransition(label = "speakingPulse")
    val pulseScale by infiniteTransition.animateFloat(
        initialValue = 0.85f,
        targetValue = 1.15f,
        animationSpec = infiniteRepeatable(
            animation = tween(durationMillis = 650),
            repeatMode = RepeatMode.Reverse
        ),
        label = "pulseScale"
    )

    val discordBlurple = Color(0xFF5865F2)
    val speakGreen = Color(0xFF23A55A)
    val alertRed = Color(0xFFED4245)

    val cardBorderColor by animateColorAsState(
        targetValue = when {
            isSpeaking -> speakGreen
            isMuted -> alertRed.copy(alpha = 0.8f)
            else -> discordBlurple.copy(alpha = 0.6f)
        },
        label = "cardBorderColor"
    )

    Row(
        modifier = modifier
            .shadow(elevation = 12.dp, shape = RoundedCornerShape(24.dp))
            .background(color = palette.surfaceContainerHigh.copy(alpha = 0.95f), shape = RoundedCornerShape(24.dp))
            .border(width = 1.5.dp, color = cardBorderColor, shape = RoundedCornerShape(24.dp))
            .clip(RoundedCornerShape(24.dp))
            .padding(horizontal = 14.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween
    ) {
        // Left Side: Avatar with speaking ring + User & Channel Info
        Row(
            verticalAlignment = Alignment.CenterVertically,
            modifier = Modifier.weight(1f)
        ) {
            // Avatar Container
            Box(
                modifier = Modifier
                    .size(42.dp)
                    .then(
                        if (isSpeaking) {
                            Modifier.border(
                                width = (2.5f * pulseScale).dp,
                                color = speakGreen,
                                shape = CircleShape
                            )
                        } else {
                            Modifier.border(
                                width = 1.5.dp,
                                color = if (isMuted) alertRed else discordBlurple.copy(alpha = 0.5f),
                                shape = CircleShape
                            )
                        }
                    )
                    .clip(CircleShape),
                contentAlignment = Alignment.Center
            ) {
                if (!discord.avatarUrl.isNullOrEmpty()) {
                    AsyncImage(
                        model = discord.avatarUrl,
                        contentDescription = "Discord Avatar",
                        modifier = Modifier
                            .size(38.dp)
                            .clip(CircleShape),
                        contentScale = ContentScale.Crop
                    )
                } else {
                    Box(
                        modifier = Modifier
                            .size(38.dp)
                            .background(discordBlurple, CircleShape),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = discord.localUser.take(1).uppercase(),
                            color = Color.White,
                            fontWeight = FontWeight.Bold,
                            fontSize = 16.sp
                        )
                    }
                }
            }

            Spacer(modifier = Modifier.width(10.dp))

            // Channel & Speaker Typography
            Column(modifier = Modifier.weight(1f)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    // Small Discord badge
                    Box(
                        modifier = Modifier
                            .background(discordBlurple.copy(alpha = 0.25f), RoundedCornerShape(6.dp))
                            .padding(horizontal = 6.dp, vertical = 2.dp)
                    ) {
                        Text(
                            text = "DISCORD",
                            color = discordBlurple,
                            fontSize = 9.sp,
                            fontWeight = FontWeight.Black
                        )
                    }

                    Spacer(modifier = Modifier.width(6.dp))

                    Text(
                        text = discord.channelName,
                        color = palette.textSecondary,
                        fontSize = 12.sp,
                        fontWeight = FontWeight.SemiBold,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }

                val statusText = when {
                    isSpeaking -> "● ${if (discord.activeSpeaker.isNotBlank()) discord.activeSpeaker else discord.localUser} speaking..."
                    isMuted -> "🔇 Muted"
                    isDeafened -> "🎧 Deafened"
                    else -> discord.localUser
                }

                val statusColor = when {
                    isSpeaking -> speakGreen
                    isMuted -> alertRed
                    else -> palette.textPrimary
                }

                Text(
                    text = statusText,
                    color = statusColor,
                    fontSize = 14.sp,
                    fontWeight = FontWeight.Bold,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis
                )
            }
        }

        Spacer(modifier = Modifier.width(10.dp))

        // Right Side: Quick Action Buttons (Mute & Deafen)
        Row(
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            // Mute Button
            Box(
                modifier = Modifier
                    .size(36.dp)
                    .background(
                        color = if (isMuted) alertRed.copy(alpha = 0.25f) else palette.surfaceContainerHighest,
                        shape = CircleShape
                    )
                    .border(
                        width = 1.dp,
                        color = if (isMuted) alertRed else Color.Transparent,
                        shape = CircleShape
                    )
                    .clip(CircleShape)
                    .clickable { onToggleMute() },
                contentAlignment = Alignment.Center
            ) {
                Icon(
                    imageVector = if (isMuted) Icons.Filled.MicOff else Icons.Filled.Mic,
                    contentDescription = if (isMuted) "Unmute" else "Mute",
                    tint = if (isMuted) alertRed else palette.textPrimary,
                    modifier = Modifier.size(18.dp)
                )
            }

            // Deafen Button
            Box(
                modifier = Modifier
                    .size(36.dp)
                    .background(
                        color = if (isDeafened) alertRed.copy(alpha = 0.25f) else palette.surfaceContainerHighest,
                        shape = CircleShape
                    )
                    .border(
                        width = 1.dp,
                        color = if (isDeafened) alertRed else Color.Transparent,
                        shape = CircleShape
                    )
                    .clip(CircleShape)
                    .clickable { onToggleDeafen() },
                contentAlignment = Alignment.Center
            ) {
                Icon(
                    imageVector = Icons.Filled.Headphones,
                    contentDescription = if (isDeafened) "Undeafen" else "Deafen",
                    tint = if (isDeafened) alertRed else palette.textPrimary,
                    modifier = Modifier.size(18.dp)
                )
            }
        }
    }
}
