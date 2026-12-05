#include "Settings.hpp"

#include <nlohmann/json.hpp>
#include <SDL3/SDL.h>
#include <algorithm>
#include <fstream>

#include <helper/SettingsHelper.h>
#include <helper/ErrorHelper.h>

Settings::Settings()
{
    overlay_scale_ = 0.20f;
    handedness_ = 1;
    position_ = 0;
    ss_scaling_enabled_ = false;
	display_mode_ = 2;
    post_processing_enabled_ = false;
	color_temp_ = 8500.0f;
	color_brightness_ = 100.0f;
    color_mask_ = { 0.0f, 0.0f, 0.0f };
    stats_update_interval_ = 1.0f;
}

static auto SettingsPath() -> std::string
{
    char* directory = SDL_GetPrefPath("Nyabsi", "OpenVR Metrics");
    if (!directory)
        throw std::runtime_error(std::format("The settings directory is not available ({})", SDL_GetError()));

    std::string path = std::string(directory) + "settings.json";
    SDL_free(directory);
    return path;
}

auto Settings::Load() -> void
{
    try {
        std::ifstream file(SettingsPath());
        if (!file.good())
            return;

        nlohmann::json j;
        file >> j;
        overlay_scale_ = static_cast<float>(j.value("overlay_scale", 0.20f));
        handedness_ = static_cast<int>(j.value("controller_handedness", 1));
        position_ = static_cast<int>(j.value("controller_position", 0));
        ss_scaling_enabled_ = static_cast<bool>(j.value("ss_scaling_enabled", false));
        display_mode_ = static_cast<uint8_t>(j.value("display_mode", 2));
        post_processing_enabled_ = static_cast<bool>(j.value("post_processing_enabled", false));
        color_temp_ = static_cast<float>(j.value("color_temperature", 8500.0f));
        color_brightness_ = static_cast<float>(j.value("color_brightness", 100.0f));
        color_mask_ = SettingsHelper::DecodeColorMask(j.value("color_mask", std::string("0,0,0")));
        stats_update_interval_ = std::clamp(static_cast<float>(j.value("stats_update_interval", 1.0f)), 0.5f, 10.0f);
    }
    catch (const std::exception& ex) {
        ErrorHelper::Show(std::format("Failed to read the settings, the defaults are used instead.\nReason: {}", ex.what()));
        *this = Settings();
    }
}

auto Settings::Save() -> void
{
    try {
        nlohmann::json j;
        j["overlay_scale"] = overlay_scale_;
        j["controller_handedness"] = handedness_;
        j["controller_position"] = position_;
        j["ss_scaling_enabled"] = ss_scaling_enabled_;
        j["display_mode"] = display_mode_;
        j["post_processing_enabled"] = post_processing_enabled_;
        j["color_temperature"] = color_temp_;
        j["color_brightness"] = color_brightness_;
        j["color_mask"] = SettingsHelper::EncodeColorMask(color_mask_);
        j["stats_update_interval"] = stats_update_interval_;

        const std::string path = SettingsPath();
        std::ofstream file(path);
        file << j.dump(4);
        file.close();

        if (file.fail())
            throw std::runtime_error(std::format("\"{}\" could not be written", path));
    }
    catch (const std::exception& ex) {
        static bool reported = false;
        if (!reported) {
            reported = true;
            ErrorHelper::Show(std::format("Failed to save the settings, changes will be lost when the application closes.\nReason: {}", ex.what()));
        }
    }
}
