#include "menu.h"
#include <Windows.h>
#include <ImGui/imgui.h>
#include "../config/mmi_config.h"
#include "../media/radio_detector.h"
#include "../media/windows_media.h"
#include "../dinput8/dinput8.h"
#include "../dx11/present.h"
#include "../version.h"

static bool g_menuVisible = false;

bool Gui::IsMenuVisible()
{
    return g_menuVisible;
}

static void set_menu_visible(bool visible)
{
    g_menuVisible = visible;
    dinput8::set_mouse(visible);

    if (ImGui::GetCurrentContext()) {
        ImGuiIO* io = &ImGui::GetIO();
        if (io) io->MouseDrawCursor = g_menuVisible;
    }
}

void Gui::render()
{
    static bool wasPressed = false;
    bool ctrlDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool f8Down = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
    bool isPressed = ctrlDown && f8Down;

    if (isPressed && !wasPressed) {
        set_menu_visible(!g_menuVisible);
    }
    wasPressed = isPressed;

    if (!g_menuVisible) return;

    ImGui::SetNextWindowSize(ImVec2(680, 560), ImGuiCond_FirstUseEver);
    std::string title = "ETS2 MMI Infotainment v" + std::string(g_mmi_version);
    if (ImGui::Begin(title.c_str(), &g_menuVisible, ImGuiWindowFlags_NoCollapse))
    {
        if (ImGui::BeginTabBar("MMITabs"))
        {
            if (ImGui::BeginTabItem("Display & Layout"))
            {
                ImGui::TextColored(ImVec4(0.0f, 0.8f, 1.0f, 1.0f), "Screen Mode:");
                
                int layoutIdx = static_cast<int>(g_mmi_config.layout_mode);
                if (ImGui::RadioButton("Split Screen (Navigation + MMI)", layoutIdx == 0))
                    g_mmi_config.layout_mode = mmi_layout_mode_t::SPLIT_SCREEN;
                if (ImGui::RadioButton("Fullscreen MMI (100% Screen)", layoutIdx == 1))
                    g_mmi_config.layout_mode = mmi_layout_mode_t::FULL_MMI;
                if (ImGui::RadioButton("Fullscreen Navigation (100% Screen)", layoutIdx == 2))
                    g_mmi_config.layout_mode = mmi_layout_mode_t::FULL_NAV;

                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.0f, 0.8f, 1.0f, 1.0f), "Display Engine & Colors:");
                ImGui::Checkbox("OLED Deep Black Mode (Pure Inky Blacks & High Contrast)", &g_mmi_config.oled_mode);
                ImGui::Checkbox("sRGB True Color Engine (Hardware Color Accuracy)", &g_mmi_config.true_color_mode);
                ImGui::Checkbox("Auto-Aspect Screen Fit (Dynamic Truck Dash Proportions)", &g_mmi_config.auto_screen_fit);

                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.0f, 0.8f, 1.0f, 1.0f), "Accent Color:");
                ImGui::Checkbox("Use Custom Accent Color", &g_mmi_config.use_custom_color);
                if (g_mmi_config.use_custom_color)
                {
                    ImGui::ColorEdit3("Accent Color", g_mmi_config.custom_color_rgb);
                }

                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.0f, 0.8f, 1.0f, 1.0f), "Split-Screen Options:");
                ImGui::SliderFloat("Navigation / MMI Split Ratio", &g_mmi_config.split_ratio, 0.30f, 0.70f, "%.2f");
                ImGui::Checkbox("Preserve Navigation Aspect Ratio", &g_mmi_config.preserve_nav_aspect);
                ImGui::Checkbox("Auto-Switch to Fullscreen Navigation When Idle", &g_mmi_config.auto_fallback_when_idle);

                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.0f, 0.8f, 1.0f, 1.0f), "Target Resolution:");
                ImGui::Text("Active Texture: %u x %u @ %u FPS",
                            g_mmi_config.target_width, g_mmi_config.target_height, g_mmi_config.target_framerate);

                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Media & In-Game Radio"))
            {
                ImGui::TextColored(ImVec4(0.0f, 0.8f, 1.0f, 1.0f), "Source Priority:");
                bool radioFirst = (g_mmi_config.priority_mode == media_priority_t::RADIO_FIRST);
                if (ImGui::Checkbox("Radio has Priority over Windows Media", &radioFirst))
                {
                    g_mmi_config.priority_mode = radioFirst ? media_priority_t::RADIO_FIRST : media_priority_t::MEDIA_FIRST;
                }

                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.0f, 0.8f, 1.0f, 1.0f), "In-Game Radio Status:");
                bool isPlaying = RadioDetector::Instance().IsRadioPlaying();
                RadioStationInfo curStation = RadioDetector::Instance().GetCurrentStation();

                ImGui::Text("Status: %s", isPlaying ? "PLAYING" : "STOPPED / IDLE");
                ImGui::Text("Current Station: %s", curStation.stationName.c_str());
                ImGui::Text("Genre / Bitrate: %s (%d kbps)", curStation.genre.c_str(), curStation.bitrate);

                // Simulation / Test Toggle
                ImGui::Checkbox("Simulate In-Game Radio Playing", &g_mmi_config.radio_manual_override);
                if (ImGui::Button("Preset: TruckersFM"))
                {
                    RadioDetector::Instance().SetManualRadio(true, "TruckersFM");
                }
                ImGui::SameLine();
                if (ImGui::Button("Preset: Simulator Radio"))
                {
                    RadioDetector::Instance().SetManualRadio(true, "Simulator Radio");
                }
                ImGui::SameLine();
                if (ImGui::Button("Preset: BigRig FM"))
                {
                    RadioDetector::Instance().SetManualRadio(true, "BigRig FM");
                }

                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.0f, 0.8f, 1.0f, 1.0f), "Windows Media Player / Spotify:");
                MediaTrackInfo track = WindowsMediaReader::Instance().GetCurrentTrack();
                ImGui::Text("Track: %s", track.title.c_str());
                ImGui::Text("Artist: %s", track.artist.c_str());
                ImGui::Text("State: %s (%.0f / %.0f sec)", track.isPlaying ? "Playing" : "Paused", track.positionSec, track.durationSec);

                if (ImGui::Button("Prev Track")) WindowsMediaReader::Instance().PreviousTrack();
                ImGui::SameLine();
                if (ImGui::Button(track.isPlaying ? "Pause" : "Play")) WindowsMediaReader::Instance().TogglePlayPause();
                ImGui::SameLine();
                if (ImGui::Button("Next Track")) WindowsMediaReader::Instance().NextTrack();

                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Settings"))
            {
                ImGui::Checkbox("Show Progress Bar", &g_mmi_config.show_progress_bar);
                ImGui::Checkbox("Show Album Artwork / Radio Logo", &g_mmi_config.show_album_art);
                ImGui::Checkbox("Fetch Station Logos Online", &g_mmi_config.fetch_online_logos);
                ImGui::Checkbox("Show Digital Clock", &g_mmi_config.show_clock);
                ImGui::Checkbox("Show Truck Telemetry in Header", &g_mmi_config.show_truck_telemetry);

                ImGui::Separator();
                if (ImGui::Button("Save Configuration Now", ImVec2(200, 35)))
                {
                    g_mmi_config.save();
                }

                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

void Gui::init()
{
    dx11::present::on_frame(Gui::render);
}
