package com.ets2.mmi.model

import com.google.gson.annotations.SerializedName

enum class MmiLayoutMode(val id: Int) {
    SPLIT_SCREEN(0),
    FULL_MMI(1),
    FULL_NAV(2);

    companion object {
        fun fromId(id: Int): MmiLayoutMode = entries.firstOrNull { it.id == id } ?: SPLIT_SCREEN
    }
}

enum class ActiveMediaSource(val id: Int) {
    NONE(0),
    INGAME_RADIO(1),
    WINDOWS_MEDIA(2);

    companion object {
        fun fromId(id: Int): ActiveMediaSource = entries.firstOrNull { it.id == id } ?: INGAME_RADIO
    }
}

data class TelemetryPacket(
    @SerializedName("type") val type: String = "telemetry",
    @SerializedName("isDemo") val isDemo: Boolean = false,
    @SerializedName("gameConnected") val gameConnected: Boolean = false,
    @SerializedName("engineOn") val engineOn: Boolean = true,
    @SerializedName("electricOn") val electricOn: Boolean = true,
    @SerializedName("speedKmh") val speedKmh: Float = 0f,
    @SerializedName("speedLimitKmh") val speedLimitKmh: Float = 0f,
    @SerializedName("gear") val gear: Int = 0,
    @SerializedName("fuelPct") val fuelPct: Float = 100f,
    @SerializedName("engineRpm") val engineRpm: Float = 0f,
    @SerializedName("navDistanceMeters") val navDistanceMeters: Float = 0f,
    @SerializedName("navTimeSeconds") val navTimeSeconds: Float = 0f,
    @SerializedName("activeSource") val activeSourceId: Int = 1,
    @SerializedName("isPlaying") val isPlaying: Boolean = false,
    @SerializedName("positionSec") val positionSec: Float = 0f,
    @SerializedName("durationSec") val durationSec: Float = 0f,
    @SerializedName("title") val rawTitle: String? = null,
    @SerializedName("artist") val rawArtist: String? = null,
    @SerializedName("album") val rawAlbum: String? = null,
    @SerializedName("genre") val rawGenre: String? = null,
    @SerializedName("stationName") val rawStationName: String? = null,
    @SerializedName("bitrate") val bitrate: Int = 0,
    @SerializedName("layoutMode") val layoutModeId: Int = 0,
    @SerializedName("splitRatio") val splitRatio: Float = 0.5f,
    @SerializedName("seedHue") val seedHue: Float = 0f,
    @SerializedName("artId") val artId: Long = 0L,
    @SerializedName("artworkUrl") val artworkUrl: String? = null,
    @SerializedName("discord") val discord: DiscordVoiceData? = null,
    @SerializedName("discordPosition") val discordPosition: Int = 0
) {
    val title: String
        get() = rawTitle?.takeIf { it.isNotBlank() } ?: "Euro Truck Simulator 2"

    val artist: String
        get() = rawArtist?.takeIf { it.isNotBlank() } ?: "MMI Infotainment Mirror"

    val album: String
        get() = rawAlbum ?: ""

    val genre: String
        get() = rawGenre ?: "Pop"

    val stationName: String
        get() = rawStationName ?: ""

    val safeSplitRatio: Float
        get() = if (splitRatio.isFinite() && splitRatio in 0.1f..0.9f) splitRatio else 0.5f

    val safeSpeedKmh: Float
        get() = if (speedKmh.isFinite() && speedKmh >= 0f) speedKmh else 0f

    val safeSpeedLimitKmh: Float
        get() = if (speedLimitKmh.isFinite() && speedLimitKmh >= 0f) speedLimitKmh else 0f

    val safeNavDistanceMeters: Float
        get() = if (navDistanceMeters.isFinite() && navDistanceMeters >= 0f) navDistanceMeters else 0f

    val safeNavTimeSeconds: Float
        get() = if (navTimeSeconds.isFinite() && navTimeSeconds >= 0f) navTimeSeconds else 0f

    val safeFuelPct: Float
        get() = if (fuelPct.isFinite() && fuelPct >= 0f) fuelPct.coerceIn(0f, 100f) else 100f

    val activeSource: ActiveMediaSource
        get() = ActiveMediaSource.fromId(activeSourceId)

    val layoutMode: MmiLayoutMode
        get() = MmiLayoutMode.fromId(layoutModeId)
}

data class DiscordVoiceData(
    @SerializedName("connected") val connected: Boolean = false,
    @SerializedName("muted") val muted: Boolean = false,
    @SerializedName("deafened") val deafened: Boolean = false,
    @SerializedName("speaking") val speaking: Boolean = false,
    @SerializedName("position") val position: Int = 0,
    @SerializedName("channelName") val rawChannelName: String? = null,
    @SerializedName("activeSpeaker") val rawActiveSpeaker: String? = null,
    @SerializedName("localUser") val rawLocalUser: String? = null,
    @SerializedName("userId") val userId: String? = null,
    @SerializedName("avatarHash") val avatarHash: String? = null,
    @SerializedName("avatarUrl") val rawAvatarUrl: String? = null
) {
    val channelName: String
        get() = rawChannelName?.takeIf { it.isNotBlank() } ?: "Convoy Voice"

    val activeSpeaker: String
        get() = rawActiveSpeaker ?: ""

    val localUser: String
        get() = rawLocalUser ?: "You"

    val avatarUrl: String?
        get() = rawAvatarUrl?.takeIf { it.isNotBlank() }
}
