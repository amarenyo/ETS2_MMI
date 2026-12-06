package com.ets2.mmi.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.ets2.mmi.model.ActiveMediaSource
import com.ets2.mmi.model.MmiLayoutMode
import com.ets2.mmi.model.TelemetryPacket
import com.ets2.mmi.network.ConnectionStatus
import com.ets2.mmi.ui.components.MediaArtwork
import com.ets2.mmi.ui.components.MediaTransportBar
import com.ets2.mmi.ui.components.DiscordVoiceCard
import com.ets2.mmi.ui.components.PillBadge
import com.ets2.mmi.ui.components.RouteInfoPill
import com.ets2.mmi.ui.components.SpeedLimitSign
import com.ets2.mmi.ui.components.SpeedometerCard
import com.ets2.mmi.ui.components.WavyProgressBar
import com.ets2.mmi.ui.theme.LocalMmiPalette
import kotlinx.coroutines.delay
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

@Composable
fun MmiDashboardScreen(
    telemetry: TelemetryPacket,
    connectionStatus: ConnectionStatus,
    currentHost: String,
    activeLayout: MmiLayoutMode,
    isDemoActive: Boolean,
    onSaveHost: (String) -> Unit,
    onSelectLayout: (MmiLayoutMode) -> Unit,
    onToggleDemo: () -> Unit,
    onPlayPause: () -> Unit,
    onNext: () -> Unit,
    onPrev: () -> Unit,
    onRadioNext: () -> Unit,
    onRadioPrev: () -> Unit,
    onToggleDiscordMute: () -> Unit = {},
    onToggleDiscordDeafen: () -> Unit = {},
    isDiscordLeft: Boolean = false,
    onSetDiscordLeft: (Boolean) -> Unit = {},
    modifier: Modifier = Modifier
) {
    val palette = LocalMmiPalette.current
    var showSettings by remember { mutableStateOf(false) }

    var clockTime by remember { mutableStateOf("") }
    LaunchedEffect(Unit) {
        val sdf = SimpleDateFormat("HH:mm", Locale.getDefault())
        while (true) {
            clockTime = sdf.format(Date())
            delay(1000)
        }
    }

    val isRadio = (telemetry.activeSource == ActiveMediaSource.INGAME_RADIO)

    val fullArtworkUrl = remember(telemetry.artworkUrl, telemetry.artId, currentHost) {
        if (telemetry.artId > 0L || !telemetry.artworkUrl.isNullOrEmpty()) {
            val cleanHost = currentHost
                .replace("ws://", "")
                .replace("wss://", "")
                .replace("http://", "")
                .replace("https://", "")
                .replace("/ws", "")
                .trimEnd('/')
            val path = telemetry.artworkUrl?.takeIf { it.isNotEmpty() } ?: "/api/artwork?id=${telemetry.artId}"
            "http://$cleanHost$path"
        } else null
    }

    Box(
        modifier = modifier
            .fillMaxSize()
            .background(palette.background)
    ) {
        // Main Screen Area
        Box(
            modifier = Modifier
                .fillMaxSize()
                .padding(start = 16.dp, end = 16.dp, top = 14.dp, bottom = 38.dp)
        ) {
            when (activeLayout) {
                // =============================================================
                // FULLSCREEN MMI (100% Screen Music / Radio Player)
                // Split-Screen Layout:
                // Left Side: Large Cover Art (Radio or Windows Media)
                // Right Side: Source Pill, Clock, Title/Artist, Controls
                // =============================================================
                MmiLayoutMode.FULL_MMI -> {
                    Box(
                        modifier = Modifier
                            .fillMaxSize()
                            .shadow(elevation = 16.dp, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                            .background(color = palette.cardBg, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                            .border(width = 1.5.dp, color = palette.cardBorder, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                            .clip(RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                            .padding(20.dp)
                    ) {
                        Row(
                            modifier = Modifier.fillMaxSize(),
                            horizontalArrangement = Arrangement.spacedBy(24.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            // Left Side: Hero Cover Art (or Shared with Discord Voice if left position is enabled)
                            if (isDiscordLeft && telemetry.discord?.connected == true) {
                                Column(
                                    modifier = Modifier
                                        .weight(0.46f)
                                        .fillMaxHeight(),
                                    verticalArrangement = Arrangement.SpaceBetween,
                                    horizontalAlignment = Alignment.CenterHorizontally
                                ) {
                                    DiscordVoiceCard(
                                        discord = telemetry.discord,
                                        onToggleMute = onToggleDiscordMute,
                                        onToggleDeafen = onToggleDiscordDeafen,
                                        modifier = Modifier.fillMaxWidth()
                                    )

                                    Spacer(modifier = Modifier.height(10.dp))

                                    Box(
                                        modifier = Modifier
                                            .weight(1f)
                                            .fillMaxWidth(),
                                        contentAlignment = Alignment.Center
                                    ) {
                                        MediaArtwork(
                                            imageUrl = fullArtworkUrl,
                                            isRadio = isRadio,
                                            size = 180.dp
                                        )
                                    }
                                }
                            } else {
                                Box(
                                    modifier = Modifier
                                        .weight(0.46f)
                                        .fillMaxHeight(),
                                    contentAlignment = Alignment.Center
                                ) {
                                    MediaArtwork(
                                        imageUrl = fullArtworkUrl,
                                        isRadio = isRadio,
                                        size = 260.dp
                                    )
                                }
                            }

                            // Right Side: Controls and Typography
                            Column(
                                modifier = Modifier
                                    .weight(0.54f)
                                    .fillMaxHeight(),
                                verticalArrangement = Arrangement.SpaceBetween,
                                horizontalAlignment = Alignment.CenterHorizontally
                            ) {
                                // Top Header Row
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    val sourceLabel = if (isRadio) "♫  Game Radio" else "♫  MEDIA"
                                    PillBadge(text = sourceLabel, fontSizeSp = 15)

                                    PillBadge(
                                        text = clockTime.ifEmpty { "12:00" },
                                        backgroundColor = palette.surfaceContainerHigh,
                                        textColor = palette.textPrimary,
                                        fontSizeSp = 15
                                    )
                                }

                                if (telemetry.discord?.connected == true && !isDiscordLeft) {
                                    Spacer(modifier = Modifier.height(6.dp))
                                    DiscordVoiceCard(
                                        discord = telemetry.discord,
                                        onToggleMute = onToggleDiscordMute,
                                        onToggleDeafen = onToggleDiscordDeafen,
                                        modifier = Modifier.fillMaxWidth()
                                    )
                                }

                                Spacer(modifier = Modifier.height(8.dp))

                                // Typography
                                Column(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalAlignment = Alignment.Start
                                ) {
                                    Text(
                                        text = telemetry.title.ifEmpty { if (isRadio) "TruckersFM" else "Euro Truck Simulator 2" },
                                        color = palette.textPrimary,
                                        fontSize = 24.sp,
                                        fontWeight = FontWeight.ExtraBold,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                    Spacer(modifier = Modifier.height(4.dp))
                                    Text(
                                        text = telemetry.artist.ifEmpty { if (isRadio) "Live Radio Stream" else "MMI Infotainment Mirror" },
                                        color = palette.textSecondary,
                                        fontSize = 16.sp,
                                        fontWeight = FontWeight.SemiBold,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }

                                Spacer(modifier = Modifier.height(10.dp))

                                // Audio controls
                                if (!isRadio) {
                                    WavyProgressBar(
                                        positionSec = telemetry.positionSec,
                                        durationSec = telemetry.durationSec,
                                        isPlaying = telemetry.isPlaying,
                                        isRadio = false
                                    )
                                } else {
                                    // Unified Radio Bar
                                    Row(
                                        modifier = Modifier
                                            .fillMaxWidth()
                                            .background(color = palette.surfaceContainerHigh, shape = RoundedCornerShape(percent = 50))
                                            .padding(horizontal = 14.dp, vertical = 8.dp),
                                        horizontalArrangement = Arrangement.SpaceBetween,
                                        verticalAlignment = Alignment.CenterVertically
                                    ) {
                                        Box(
                                            modifier = Modifier
                                                .background(palette.surfaceContainerHighest, RoundedCornerShape(percent = 50))
                                                .clickable { onRadioPrev() }
                                                .padding(horizontal = 14.dp, vertical = 6.dp)
                                        ) {
                                            Text(text = "◀ Station", color = palette.textPrimary, fontSize = 12.sp, fontWeight = FontWeight.Bold)
                                        }

                                        Text(
                                            text = "● LIVE • ${telemetry.genre.ifEmpty { "Radio" }} • ${if (telemetry.bitrate > 0) "${telemetry.bitrate}k" else "HQ"}",
                                            color = palette.primary,
                                            fontSize = 12.sp,
                                            fontWeight = FontWeight.Black,
                                            textAlign = TextAlign.Center
                                        )

                                        Box(
                                            modifier = Modifier
                                                .background(palette.surfaceContainerHighest, RoundedCornerShape(percent = 50))
                                                .clickable { onRadioNext() }
                                                .padding(horizontal = 14.dp, vertical = 6.dp)
                                        ) {
                                            Text(text = "Station ▶", color = palette.textPrimary, fontSize = 12.sp, fontWeight = FontWeight.Bold)
                                        }
                                    }
                                }

                                Spacer(modifier = Modifier.height(10.dp))

                                // Media Transport Buttons
                                MediaTransportBar(
                                    isPlaying = telemetry.isPlaying,
                                    isRadio = isRadio,
                                    onPrev = if (isRadio) onRadioPrev else onPrev,
                                    onPlayPause = onPlayPause,
                                    onNext = if (isRadio) onRadioNext else onNext
                                )
                            }
                        }
                    }
                }

                // =============================================================
                // FULLSCREEN NAVIGATION (100% Screen Navigation)
                // Split-Screen Layout:
                // Left Side: Large Speed Limit Sign (European Circle)
                // Right Side: Navigation Header, Clock, Speedometer, Telemetry Pill
                // =============================================================
                MmiLayoutMode.FULL_NAV -> {
                    Box(
                        modifier = Modifier
                            .fillMaxSize()
                            .shadow(elevation = 16.dp, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                            .background(color = palette.cardBg, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                            .border(width = 1.5.dp, color = palette.cardBorder, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                            .clip(RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                            .padding(20.dp)
                    ) {
                        Row(
                            modifier = Modifier.fillMaxSize(),
                            horizontalArrangement = Arrangement.spacedBy(24.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            // Left Side: Speed Limit Sign (or Shared with Discord Voice if left position is enabled)
                            if (isDiscordLeft && telemetry.discord?.connected == true) {
                                Column(
                                    modifier = Modifier
                                        .weight(0.46f)
                                        .fillMaxHeight(),
                                    verticalArrangement = Arrangement.SpaceBetween,
                                    horizontalAlignment = Alignment.CenterHorizontally
                                ) {
                                    DiscordVoiceCard(
                                        discord = telemetry.discord,
                                        onToggleMute = onToggleDiscordMute,
                                        onToggleDeafen = onToggleDiscordDeafen,
                                        modifier = Modifier.fillMaxWidth()
                                    )

                                    Spacer(modifier = Modifier.height(10.dp))

                                    Box(
                                        modifier = Modifier
                                            .weight(1f)
                                            .fillMaxWidth(),
                                        contentAlignment = Alignment.Center
                                    ) {
                                        SpeedLimitSign(
                                            speedLimitKmh = telemetry.safeSpeedLimitKmh
                                        )
                                    }
                                }
                            } else {
                                Box(
                                    modifier = Modifier
                                        .weight(0.46f)
                                        .fillMaxHeight(),
                                    contentAlignment = Alignment.Center
                                ) {
                                    SpeedLimitSign(
                                        speedLimitKmh = telemetry.safeSpeedLimitKmh
                                    )
                                }
                            }

                            // Right Side: Navigation & Telemetry
                            Column(
                                modifier = Modifier
                                    .weight(0.54f)
                                    .fillMaxHeight(),
                                verticalArrangement = Arrangement.SpaceBetween,
                                horizontalAlignment = Alignment.CenterHorizontally
                            ) {
                                // Top Header Row
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    PillBadge(text = "Navigation", fontSizeSp = 15)

                                    PillBadge(
                                        text = clockTime.ifEmpty { "12:00" },
                                        backgroundColor = palette.surfaceContainerHigh,
                                        textColor = palette.textPrimary,
                                        fontSizeSp = 15
                                    )
                                }

                                if (telemetry.discord?.connected == true && !isDiscordLeft) {
                                    Spacer(modifier = Modifier.height(6.dp))
                                    DiscordVoiceCard(
                                        discord = telemetry.discord,
                                        onToggleMute = onToggleDiscordMute,
                                        onToggleDeafen = onToggleDiscordDeafen,
                                        modifier = Modifier.fillMaxWidth()
                                    )
                                }

                                Spacer(modifier = Modifier.height(10.dp))

                                // Speedometer Hero Card
                                SpeedometerCard(speedKmh = telemetry.safeSpeedKmh)

                                Spacer(modifier = Modifier.height(10.dp))

                                // Telemetry Pill
                                RouteInfoPill(
                                    distanceMeters = telemetry.safeNavDistanceMeters,
                                    timeSeconds = telemetry.safeNavTimeSeconds,
                                    fuelPct = telemetry.safeFuelPct,
                                    gear = telemetry.gear,
                                    isGameConnected = telemetry.gameConnected
                                )
                            }
                        }
                    }
                }

                // =============================================================
                // SPLIT SCREEN MODE (Navigation on Left, MMI on Right)
                // =============================================================
                MmiLayoutMode.SPLIT_SCREEN -> {
                    Row(
                        modifier = Modifier.fillMaxSize(),
                        horizontalArrangement = Arrangement.spacedBy(14.dp)
                    ) {
                        // LEFT PANEL: NAVIGATION
                        Box(
                            modifier = Modifier
                                .weight(telemetry.safeSplitRatio.coerceIn(0.1f, 1f))
                                .fillMaxHeight()
                                .shadow(elevation = 16.dp, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                                .background(color = palette.cardBg, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                                .border(width = 1.5.dp, color = palette.cardBorder, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                                .clip(RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                                .padding(20.dp)
                        ) {
                            Column(
                                modifier = Modifier.fillMaxSize(),
                                horizontalAlignment = Alignment.CenterHorizontally
                            ) {
                                if (isDiscordLeft && telemetry.discord?.connected == true) {
                                    // Discord Voice info top-left
                                    DiscordVoiceCard(
                                        discord = telemetry.discord,
                                        onToggleMute = onToggleDiscordMute,
                                        onToggleDeafen = onToggleDiscordDeafen,
                                        modifier = Modifier.fillMaxWidth()
                                    )
                                    Spacer(modifier = Modifier.height(10.dp))
                                } else {
                                    Row(modifier = Modifier.fillMaxWidth()) {
                                        PillBadge(text = "Navigation", fontSizeSp = 15)
                                    }
                                    Spacer(modifier = Modifier.height(14.dp))
                                }

                                SpeedometerCard(speedKmh = telemetry.safeSpeedKmh)

                                Box(
                                    modifier = Modifier
                                        .weight(1f)
                                        .fillMaxWidth()
                                        .padding(vertical = 4.dp),
                                    contentAlignment = Alignment.Center
                                ) {
                                    SpeedLimitSign(speedLimitKmh = telemetry.safeSpeedLimitKmh)
                                }

                                RouteInfoPill(
                                    distanceMeters = telemetry.safeNavDistanceMeters,
                                    timeSeconds = telemetry.safeNavTimeSeconds,
                                    fuelPct = telemetry.safeFuelPct,
                                    gear = telemetry.gear,
                                    isGameConnected = telemetry.gameConnected
                                )
                            }
                        }

                        // RIGHT PANEL: MMI MEDIA & RADIO HUB
                        Box(
                            modifier = Modifier
                                .weight((1f - telemetry.safeSplitRatio).coerceIn(0.1f, 1f))
                                .fillMaxHeight()
                                .shadow(elevation = 16.dp, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                                .background(color = palette.cardBg, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                                .border(width = 1.5.dp, color = palette.cardBorder, shape = RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                                .clip(RoundedCornerShape(palette.cardCornerRadiusDp.dp))
                                .padding(20.dp)
                        ) {
                            Column(
                                modifier = Modifier.fillMaxSize(),
                                horizontalAlignment = Alignment.CenterHorizontally
                            ) {
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    val sourceLabel = if (isRadio) "♫  Game Radio" else "♫  MEDIA"
                                    PillBadge(text = sourceLabel, fontSizeSp = 15)

                                    PillBadge(
                                        text = clockTime.ifEmpty { "12:00" },
                                        backgroundColor = palette.surfaceContainerHigh,
                                        textColor = palette.textPrimary,
                                        fontSizeSp = 15
                                    )
                                }

                                if (telemetry.discord?.connected == true && !isDiscordLeft) {
                                    Spacer(modifier = Modifier.height(6.dp))
                                    DiscordVoiceCard(
                                        discord = telemetry.discord,
                                        onToggleMute = onToggleDiscordMute,
                                        onToggleDeafen = onToggleDiscordDeafen,
                                        modifier = Modifier.fillMaxWidth()
                                    )
                                }

                                Spacer(modifier = Modifier.height(10.dp))

                                Box(
                                    modifier = Modifier
                                        .weight(1f)
                                        .fillMaxWidth(),
                                    contentAlignment = Alignment.Center
                                ) {
                                    MediaArtwork(
                                        imageUrl = fullArtworkUrl,
                                        isRadio = isRadio,
                                        size = 150.dp
                                    )
                                }

                                Column(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalAlignment = Alignment.Start
                                ) {
                                    Text(
                                        text = telemetry.title.ifEmpty { if (isRadio) "TruckersFM" else "Euro Truck Simulator 2" },
                                        color = palette.textPrimary,
                                        fontSize = 22.sp,
                                        fontWeight = FontWeight.ExtraBold,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                    Spacer(modifier = Modifier.height(2.dp))
                                    Text(
                                        text = telemetry.artist.ifEmpty { if (isRadio) "Live Radio Stream" else "MMI Infotainment Mirror" },
                                        color = palette.textSecondary,
                                        fontSize = 15.sp,
                                        fontWeight = FontWeight.SemiBold,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }

                                Spacer(modifier = Modifier.height(10.dp))

                                if (!isRadio) {
                                    WavyProgressBar(
                                        positionSec = telemetry.positionSec,
                                        durationSec = telemetry.durationSec,
                                        isPlaying = telemetry.isPlaying,
                                        isRadio = false
                                    )
                                } else {
                                    Row(
                                        modifier = Modifier
                                            .fillMaxWidth()
                                            .background(color = palette.surfaceContainerHigh, shape = RoundedCornerShape(percent = 50))
                                            .padding(horizontal = 14.dp, vertical = 8.dp),
                                        horizontalArrangement = Arrangement.SpaceBetween,
                                        verticalAlignment = Alignment.CenterVertically
                                    ) {
                                        Box(
                                            modifier = Modifier
                                                .background(palette.surfaceContainerHighest, RoundedCornerShape(percent = 50))
                                                .clickable { onRadioPrev() }
                                                .padding(horizontal = 12.dp, vertical = 6.dp)
                                        ) {
                                            Text(text = "◀ Station", color = palette.textPrimary, fontSize = 12.sp, fontWeight = FontWeight.Bold)
                                        }

                                        Text(
                                            text = "● LIVE • ${telemetry.genre.ifEmpty { "Radio" }} • ${if (telemetry.bitrate > 0) "${telemetry.bitrate}k" else "HQ"}",
                                            color = palette.primary,
                                            fontSize = 12.sp,
                                            fontWeight = FontWeight.Black,
                                            textAlign = TextAlign.Center
                                        )

                                        Box(
                                            modifier = Modifier
                                                .background(palette.surfaceContainerHighest, RoundedCornerShape(percent = 50))
                                                .clickable { onRadioNext() }
                                                .padding(horizontal = 12.dp, vertical = 6.dp)
                                        ) {
                                            Text(text = "Station ▶", color = palette.textPrimary, fontSize = 12.sp, fontWeight = FontWeight.Bold)
                                        }
                                    }
                                }

                                Spacer(modifier = Modifier.height(12.dp))

                                MediaTransportBar(
                                    isPlaying = telemetry.isPlaying,
                                    isRadio = isRadio,
                                    onPrev = if (isRadio) onRadioPrev else onPrev,
                                    onPlayPause = onPlayPause,
                                    onNext = if (isRadio) onRadioNext else onNext
                                )
                            }
                        }
                    }
                }
            }
        }

        // =====================================================================
        // BOTTOM FOOTER: SOLELY THE SETTINGS GEAR ICON
        // Minimal footer bar containing only the settings gear icon.
        // =====================================================================
        Box(
            modifier = Modifier
                .align(Alignment.BottomCenter)
                .fillMaxWidth()
                .height(38.dp)
                .background(Color(0xE60A0D10)),
            contentAlignment = Alignment.Center
        ) {
            Icon(
                imageVector = Icons.Default.Settings,
                contentDescription = "Settings",
                tint = palette.textSecondary,
                modifier = Modifier
                    .size(20.dp)
                    .clickable { showSettings = true }
            )
        }

        // Settings Dialog Modal
        if (showSettings) {
            SettingsDialog(
                currentHost = currentHost,
                currentLayout = activeLayout,
                isDemoActive = isDemoActive || telemetry.isDemo,
                isDiscordLeft = isDiscordLeft,
                onDismiss = { showSettings = false },
                onSaveHost = onSaveHost,
                onSelectLayout = onSelectLayout,
                onToggleDemo = onToggleDemo,
                onSetDiscordLeft = onSetDiscordLeft
            )
        }
    }
}
