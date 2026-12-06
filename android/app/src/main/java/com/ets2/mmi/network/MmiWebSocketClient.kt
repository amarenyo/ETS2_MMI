package com.ets2.mmi.network

import android.util.Log
import com.ets2.mmi.model.TelemetryPacket
import com.google.gson.Gson
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import okhttp3.WebSocket
import okhttp3.WebSocketListener
import java.util.concurrent.TimeUnit

enum class ConnectionStatus {
    DISCONNECTED,
    CONNECTING,
    CONNECTED,
    RECONNECTING
}

class MmiWebSocketClient(
    private val scope: CoroutineScope
) {
    private val gson = com.google.gson.GsonBuilder().setLenient().create()
    private val client = OkHttpClient.Builder()
        .readTimeout(0, TimeUnit.MILLISECONDS)
        .build()

    private var webSocket: WebSocket? = null
    private var reconnectJob: Job? = null
    private var currentHost: String = "192.168.1.100:8080"
    private var isExplicitlyDisconnected = false

    private val _telemetry = MutableStateFlow(TelemetryPacket())
    val telemetry: StateFlow<TelemetryPacket> = _telemetry.asStateFlow()

    private val _connectionStatus = MutableStateFlow(ConnectionStatus.DISCONNECTED)
    val connectionStatus: StateFlow<ConnectionStatus> = _connectionStatus.asStateFlow()

    fun connect(hostWithPort: String) {
        currentHost = hostWithPort.trim()
        isExplicitlyDisconnected = false
        reconnectJob?.cancel()

        scope.launch(Dispatchers.IO) {
            doConnect()
        }
    }

    fun disconnect() {
        isExplicitlyDisconnected = true
        reconnectJob?.cancel()
        webSocket?.close(1000, "User disconnected")
        webSocket = null
        _connectionStatus.value = ConnectionStatus.DISCONNECTED
    }

    fun sendCommand(action: String) {
        scope.launch(Dispatchers.IO) {
            val json = gson.toJson(mapOf("action" to action))
            webSocket?.send(json)
        }
    }

    fun sendRadioNext() {
        sendCommand("radio_next")
    }

    fun sendRadioPrev() {
        sendCommand("radio_prev")
    }

    private fun doConnect() {
        if (isExplicitlyDisconnected) return
        _connectionStatus.value = ConnectionStatus.CONNECTING

        webSocket?.cancel()
        webSocket = null

        val wsUrl = if (currentHost.startsWith("ws://") || currentHost.startsWith("wss://")) {
            if (currentHost.endsWith("/ws")) currentHost else "$currentHost/ws"
        } else {
            "ws://$currentHost/ws"
        }

        val request = try {
            Request.Builder().url(wsUrl).build()
        } catch (e: Exception) {
            Log.e("MmiWS", "Invalid URL: $wsUrl", e)
            _connectionStatus.value = ConnectionStatus.DISCONNECTED
            scheduleReconnect()
            return
        }

        webSocket = client.newWebSocket(request, object : WebSocketListener() {
            override fun onOpen(webSocket: WebSocket, response: Response) {
                Log.d("MmiWS", "WebSocket Connected to $wsUrl")
                _connectionStatus.value = ConnectionStatus.CONNECTED
            }

            override fun onMessage(webSocket: WebSocket, text: String) {
                try {
                    val pkt = gson.fromJson(text, TelemetryPacket::class.java)
                    if (pkt != null) {
                        _telemetry.value = pkt
                    }
                } catch (t: Throwable) {
                    Log.e("MmiWS", "Error parsing telemetry JSON: $text", t)
                }
            }

            override fun onClosing(webSocket: WebSocket, code: Int, reason: String) {
                webSocket.close(1000, null)
            }

            override fun onClosed(webSocket: WebSocket, code: Int, reason: String) {
                Log.d("MmiWS", "WebSocket Closed: $reason")
                if (!isExplicitlyDisconnected) {
                    scheduleReconnect()
                }
            }

            override fun onFailure(webSocket: WebSocket, t: Throwable, response: Response?) {
                Log.e("MmiWS", "WebSocket Failure: ${t.message}")
                if (!isExplicitlyDisconnected) {
                    scheduleReconnect()
                }
            }
        })
    }

    private fun scheduleReconnect() {
        if (isExplicitlyDisconnected) return
        _connectionStatus.value = ConnectionStatus.RECONNECTING
        reconnectJob?.cancel()
        reconnectJob = scope.launch(Dispatchers.IO) {
            delay(2000)
            if (!isExplicitlyDisconnected) {
                doConnect()
            }
        }
    }
}
