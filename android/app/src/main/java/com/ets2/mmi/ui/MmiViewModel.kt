package com.ets2.mmi.ui

import android.app.Application
import android.content.Context
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.ets2.mmi.model.ActiveMediaSource
import com.ets2.mmi.model.MmiLayoutMode
import com.ets2.mmi.model.TelemetryPacket
import com.ets2.mmi.network.ConnectionStatus
import com.ets2.mmi.network.MmiWebSocketClient
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow

class MmiViewModel(application: Application) : AndroidViewModel(application) {
    private val prefs = application.getSharedPreferences("ets2_mmi_prefs", Context.MODE_PRIVATE)
    private val wsClient = MmiWebSocketClient(viewModelScope)

    val telemetry: StateFlow<TelemetryPacket> = wsClient.telemetry
    val connectionStatus: StateFlow<ConnectionStatus> = wsClient.connectionStatus

    private val _host = MutableStateFlow(prefs.getString("server_host", "192.168.1.100:8080") ?: "192.168.1.100:8080")
    val host: StateFlow<String> = _host.asStateFlow()

    private val _userLayout = MutableStateFlow<MmiLayoutMode?>(null)
    val userLayout: StateFlow<MmiLayoutMode?> = _userLayout.asStateFlow()

    private val _isDemoActive = MutableStateFlow(false)
    val isDemoActive: StateFlow<Boolean> = _isDemoActive.asStateFlow()

    private val _isDiscordLeft = MutableStateFlow(prefs.getBoolean("discord_pos_left", false))
    val isDiscordLeft: StateFlow<Boolean> = _isDiscordLeft.asStateFlow()

    init {
        connect(_host.value)
    }

    fun setHost(newHost: String) {
        val clean = newHost.trim()
        _host.value = clean
        prefs.edit().putString("server_host", clean).apply()
        connect(clean)
    }

    fun connect(hostAddress: String) {
        wsClient.connect(hostAddress)
    }

    fun disconnect() {
        wsClient.disconnect()
    }

    fun sendPlayPause() {
        if (telemetry.value.activeSource == ActiveMediaSource.INGAME_RADIO) {
            wsClient.sendCommand("radio_toggle")
        } else {
            wsClient.sendCommand("play_pause")
        }
    }

    fun sendNext() {
        if (telemetry.value.activeSource == ActiveMediaSource.INGAME_RADIO) {
            wsClient.sendRadioNext()
        } else {
            wsClient.sendCommand("next")
        }
    }

    fun sendPrev() {
        if (telemetry.value.activeSource == ActiveMediaSource.INGAME_RADIO) {
            wsClient.sendRadioPrev()
        } else {
            wsClient.sendCommand("prev")
        }
    }

    fun sendRadioNext() {
        wsClient.sendRadioNext()
    }

    fun sendRadioPrev() {
        wsClient.sendRadioPrev()
    }

    fun toggleDemo() {
        _isDemoActive.value = !_isDemoActive.value
        wsClient.sendCommand("toggle_demo")
    }

    fun toggleSource() {
        wsClient.sendCommand("toggle_source")
    }

    fun toggleDiscordMute() {
        wsClient.sendCommand("discord_mute")
    }

    fun toggleDiscordDeafen() {
        wsClient.sendCommand("discord_deafen")
    }

    fun setDiscordLeft(left: Boolean) {
        _isDiscordLeft.value = left
        prefs.edit().putBoolean("discord_pos_left", left).apply()
        if (left) {
            wsClient.sendCommand("set_discord_pos_left")
        } else {
            wsClient.sendCommand("set_discord_pos_top")
        }
    }

    fun setLayout(layout: MmiLayoutMode) {
        _userLayout.value = layout
    }
}
