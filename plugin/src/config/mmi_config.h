#pragma once
#include <string>
#include <cstdint>

enum class mmi_layout_mode_t : uint8_t
{
    SPLIT_SCREEN = 0,   // Split Screen: Navigation on left, Custom MMI on right
    FULL_MMI = 1,       // Fullscreen Custom MMI (Media / Radio / Infotainment)
    FULL_NAV = 2        // Fullscreen Navigation
};

enum class media_priority_t : uint8_t
{
    RADIO_FIRST = 0,    // Radio has priority (auto-switches when in-game radio plays)
    MEDIA_FIRST = 1,    // Windows Media Player / Spotify has priority
    MANUAL = 2          // Manually select source in Ctrl+F8 menu
};

struct mmi_config_t
{
    mmi_layout_mode_t layout_mode = mmi_layout_mode_t::SPLIT_SCREEN;
    media_priority_t priority_mode = media_priority_t::RADIO_FIRST;

    float split_ratio = 0.50f;          // 0.50 = 50% Navigation, 50% MMI (can be adjusted 0.30 - 0.70)
    bool preserve_nav_aspect = true;    // Keep proper aspect ratio for navigation display
    bool auto_fallback_when_idle = true;// Auto-switch to full navigation when neither radio nor music is playing
    
    // Custom Accent Color
    bool use_custom_color = false;
    float custom_color_rgb[3] = { 0.15f, 0.65f, 1.00f };

    bool show_progress_bar = true;      // Show playback progress bar
    bool show_album_art = true;         // Show album art or radio station logo
    bool fetch_online_logos = true;     // Download radio station logos via Radio-Browser API
    bool show_clock = true;             // Show digital clock in MMI header
    bool show_truck_telemetry = true;   // Show truck speed / gear / speed limit in MMI header

    // Display Engine & Colors
    bool oled_mode = true;              // OLED true deep black mode (zero emission black & high contrast)
    bool true_color_mode = true;        // sRGB True Color Engine (Color Accuracy for Album Covers & Logos)
    bool auto_screen_fit = true;       // Auto-Aspect Screen Fit (detects truck dashboard aspect ratio & UV bounds)

    // Target texture resolution inside truck
    uint32_t target_width = 1920;
    uint32_t target_height = 1080;
    uint8_t target_framerate = 30;

    // In-game radio detection
    bool radio_detection_enabled = true;
    std::string radio_active_station;
    bool radio_manual_override = false; // Test toggle in menu

    // Custom screen paths
    std::string original_texture = "/vehicle/truck/share/gps.tobj";
    std::string override_texture = "/home/ETS_MMI/gps.tobj";

    void load();
    void save();
};

extern mmi_config_t g_mmi_config;
