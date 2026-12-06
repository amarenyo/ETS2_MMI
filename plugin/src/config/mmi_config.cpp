#include "mmi_config.h"
#include <Windows.h>
#include <ShlObj.h>
#include <fstream>
#include <sstream>

mmi_config_t g_mmi_config;

static std::string get_config_path()
{
    char docPath[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_MYDOCUMENTS, NULL, 0, docPath)))
    {
        std::string dir = std::string(docPath) + "\\Euro Truck Simulator 2\\ETS_MMI";
        CreateDirectoryA(dir.c_str(), NULL);
        return dir + "\\mmi_settings.ini";
    }
    return "mmi_settings.ini";
}

void mmi_config_t::load()
{
    std::string path = get_config_path();
    std::ifstream file(path);
    if (!file.is_open()) return;

    std::string line;
    while (std::getline(file, line))
    {
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;

        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);

        // Trim spaces
        while (!key.empty() && isspace(key.back())) key.pop_back();
        while (!key.empty() && isspace(key.front())) key.erase(key.begin());
        while (!val.empty() && isspace(val.back())) val.pop_back();
        while (!val.empty() && isspace(val.front())) val.erase(val.begin());

        if (key == "layout_mode") layout_mode = static_cast<mmi_layout_mode_t>(std::stoi(val));
        else if (key == "priority_mode") priority_mode = static_cast<media_priority_t>(std::stoi(val));
        else if (key == "use_custom_color") use_custom_color = (val == "1" || val == "true");
        else if (key == "custom_color_r") custom_color_rgb[0] = std::stof(val);
        else if (key == "custom_color_g") custom_color_rgb[1] = std::stof(val);
        else if (key == "custom_color_b") custom_color_rgb[2] = std::stof(val);
        else if (key == "split_ratio") split_ratio = std::stof(val);
        else if (key == "preserve_nav_aspect" || key == "preserve_route_aspect") preserve_nav_aspect = (val == "1" || val == "true");
        else if (key == "auto_fallback_when_idle") auto_fallback_when_idle = (val == "1" || val == "true");
        else if (key == "show_progress_bar") show_progress_bar = (val == "1" || val == "true");
        else if (key == "show_album_art") show_album_art = (val == "1" || val == "true");
        else if (key == "fetch_online_logos") fetch_online_logos = (val == "1" || val == "true");
        else if (key == "target_width") target_width = std::stoul(val);
        else if (key == "target_height") target_height = std::stoul(val);
        else if (key == "target_framerate") target_framerate = static_cast<uint8_t>(std::stoi(val));
        else if (key == "oled_mode") oled_mode = (val == "1" || val == "true");
        else if (key == "true_color" || key == "true_color_mode") true_color_mode = (val == "1" || val == "true");
        else if (key == "auto_screen_fit" || key == "screen_fit") auto_screen_fit = (val == "1" || val == "true");
    }
}

void mmi_config_t::save()
{
    std::string path = get_config_path();
    std::ofstream file(path);
    if (!file.is_open()) return;

    file << "[ETS2_MMI]\n";
    file << "layout_mode=" << static_cast<int>(layout_mode) << "\n";
    file << "priority_mode=" << static_cast<int>(priority_mode) << "\n";
    file << "use_custom_color=" << (use_custom_color ? "1" : "0") << "\n";
    file << "custom_color_r=" << custom_color_rgb[0] << "\n";
    file << "custom_color_g=" << custom_color_rgb[1] << "\n";
    file << "custom_color_b=" << custom_color_rgb[2] << "\n";
    file << "split_ratio=" << split_ratio << "\n";
    file << "preserve_nav_aspect=" << (preserve_nav_aspect ? "1" : "0") << "\n";
    file << "auto_fallback_when_idle=" << (auto_fallback_when_idle ? "1" : "0") << "\n";
    file << "show_progress_bar=" << (show_progress_bar ? "1" : "0") << "\n";
    file << "show_album_art=" << (show_album_art ? "1" : "0") << "\n";
    file << "fetch_online_logos=" << (fetch_online_logos ? "1" : "0") << "\n";
    file << "target_width=" << target_width << "\n";
    file << "target_height=" << target_height << "\n";
    file << "target_framerate=" << static_cast<int>(target_framerate) << "\n";
    file << "oled_mode=" << (oled_mode ? "1" : "0") << "\n";
    file << "true_color=" << (true_color_mode ? "1" : "0") << "\n";
    file << "auto_screen_fit=" << (auto_screen_fit ? "1" : "0") << "\n";
}
