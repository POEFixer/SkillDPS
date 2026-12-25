// Skill DPS settings. File: <plugin folder>/config/settings.json, the original
// plugin's file and keys, so its users keep their settings.
#pragma once

#include <imgui.h>

#include <filesystem>
#include <string>

namespace SkillDPSConfig {

inline constexpr int kScanIntervalMinMs = 50;
inline constexpr int kScanIntervalMaxMs = 1000;

enum class LabelPlace : int { Top = 0, Bottom = 1 };

// What Load found. Unreadable (the file exists but another program holds it or access
// is denied) and Corrupt (it does not parse) leave the defaults, which must not be
// written over the file until the player changes a setting.
enum class LoadResult { Missing, Loaded, Unreadable, Corrupt };

struct Settings {
    // What to show
    bool  showOnIcons = true;
    bool  showList = false;
    bool  showMinions = true;
    // Icon labels
    float labelScale = 1.0f;       // x the overlay font size
    float labelOpacity = 0.70f;    // background pill alpha
    LabelPlace labelPlace = LabelPlace::Top;
    ImVec4 dpsColor = ImVec4(1.00f, 0.86f, 0.47f, 1.0f);
    ImVec4 avgColor = ImVec4(0.62f, 0.85f, 1.00f, 1.0f);
    // DPS list panel. overlayX/Y are never changed here, only loaded and saved: the place
    // a file from before POEFixer 366 holds. They seed the host's window store once and
    // place the panel on an older host.
    float overlayX = 20.f;
    float overlayY = 300.f;
    float listScale = 1.0f;
    float listOpacity = 0.75f;
    // Refresh
    int   scanIntervalMs = 250;

    LoadResult Load(const std::filesystem::path& pluginDir);
    // Writes the file, unless `onDisk` (the text it was last read or written as; empty:
    // not known) says that it holds these settings already. False: not written.
    bool Save(const std::filesystem::path& pluginDir, std::string& onDisk) const;
    std::string ToJson() const;
    // False (and nothing changed) when `text` is not a JSON object.
    bool FromJson(const std::string& text);
    static std::filesystem::path FilePath(const std::filesystem::path& pluginDir) {
        return pluginDir / "config" / "settings.json";
    }
};

// Best effort: copies a settings.json that Load could not use to settings.json.unreadable /
// .corrupt before the first save replaces it.
void KeepReplacedCopy(const std::filesystem::path& pluginDir, LoadResult found);

} // namespace SkillDPSConfig
