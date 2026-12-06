package com.ets2.mmi

import android.os.Bundle
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.viewModels
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.core.splashscreen.SplashScreen.Companion.installSplashScreen
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import com.ets2.mmi.ui.MmiViewModel
import com.ets2.mmi.ui.screens.MmiDashboardScreen
import com.ets2.mmi.ui.theme.ETS2MMITheme

class MainActivity : ComponentActivity() {

    private val viewModel: MmiViewModel by viewModels()

    override fun onCreate(savedInstanceState: Bundle?) {
        // Initialize Android 12+ SplashScreen with backward-compatibility
        installSplashScreen()

        super.onCreate(savedInstanceState)

        // Keep screen on while driving in truck
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        // Immersive Fullscreen (hide status & navigation bars)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        hideSystemBars()

        setContent {
            val telemetry by viewModel.telemetry.collectAsState()
            val connectionStatus by viewModel.connectionStatus.collectAsState()
            val currentHost by viewModel.host.collectAsState()
            val userLayout by viewModel.userLayout.collectAsState()
            val isDemoActive by viewModel.isDemoActive.collectAsState()
            val isDiscordLeft by viewModel.isDiscordLeft.collectAsState()

            val activeLayout = userLayout ?: telemetry.layoutMode
            val dynamicSeedHue = if (telemetry.seedHue > 0f) telemetry.seedHue else (if (telemetry.activeSource.id == 1) 198f else 210f)

            ETS2MMITheme(
                seedHue = dynamicSeedHue
            ) {
                MmiDashboardScreen(
                    telemetry = telemetry,
                    connectionStatus = connectionStatus,
                    currentHost = currentHost,
                    activeLayout = activeLayout,
                    isDemoActive = isDemoActive,
                    onSaveHost = { viewModel.setHost(it) },
                    onSelectLayout = { viewModel.setLayout(it) },
                    onToggleDemo = { viewModel.toggleDemo() },
                    onPlayPause = { viewModel.sendPlayPause() },
                    onNext = { viewModel.sendNext() },
                    onPrev = { viewModel.sendPrev() },
                    onRadioNext = { viewModel.sendRadioNext() },
                    onRadioPrev = { viewModel.sendRadioPrev() },
                    onToggleDiscordMute = { viewModel.toggleDiscordMute() },
                    onToggleDiscordDeafen = { viewModel.toggleDiscordDeafen() },
                    isDiscordLeft = isDiscordLeft,
                    onSetDiscordLeft = { viewModel.setDiscordLeft(it) }
                )
            }
        }
    }

    private fun hideSystemBars() {
        val windowInsetsController = WindowCompat.getInsetsController(window, window.decorView)
        windowInsetsController.systemBarsBehavior =
            WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        windowInsetsController.hide(WindowInsetsCompat.Type.systemBars())
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) {
            hideSystemBars()
        }
    }
}
