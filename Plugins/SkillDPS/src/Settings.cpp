#include "Settings.h"

#include "../../../POEFixer/core/FileIO.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace SkillDPSConfig {

namespace {

template <typename T>
void ReadBool(const nlohmann::json& j, const char* key, T& dst) {
    const auto it = j.find(key);
    if (it != j.end() && it->is_boolean()) dst = it->get<bool>();
}

void ReadFloat(const nlohmann::json& j, const char* key, float& dst, float lo, float hi) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_number()) return;
    const float v = it->get<float>();
    if (std::isfinite(v)) dst = std::clamp(v, lo, hi);
}

void ReadColor(const nlohmann::json& j, const char* key, ImVec4& dst) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 4) return;
    float c[4];
    for (size_t i = 0; i < 4; ++i) {
        if (!(*it)[i].is_number()) return;
        const float v = (*it)[i].get<float>();
        if (!std::isfinite(v)) return;
        c[i] = std::clamp(v, 0.f, 1.f);
    }
    dst = ImVec4(c[0], c[1], c[2], c[3]);
}

} // namespace

bool Settings::FromJson(const std::string& text) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return false;
    ReadBool(j, "show_on_icons", showOnIcons);
    ReadBool(j, "show_list", showList);
    ReadBool(j, "show_minions", showMinions);
    ReadFloat(j, "label_scale", labelScale, 0.7f, 1.8f);
    ReadFloat(j, "label_opacity", labelOpacity, 0.f, 1.f);
    if (const auto it = j.find("label_place"); it != j.end() && it->is_number_integer())
        labelPlace = it->get<int>() == 1 ? LabelPlace::Bottom : LabelPlace::Top;
    ReadColor(j, "dps_color", dpsColor);
    ReadColor(j, "avg_color", avgColor);
    ReadFloat(j, "overlay_x", overlayX, 0.f, 7680.f);
    ReadFloat(j, "overlay_y", overlayY, 0.f, 4320.f);
    ReadFloat(j, "list_scale", listScale, 0.7f, 1.8f);
    ReadFloat(j, "list_opacity", listOpacity, 0.f, 1.f);
    if (const auto it = j.find("scan_interval_ms"); it != j.end() && it->is_number_integer())
        scanIntervalMs = std::clamp(it->get<int>(), kScanIntervalMinMs, kScanIntervalMaxMs);
    // The original plugin's master switch: "enabled": false (show nothing) turns
    // both displays off. ToJson does not write the key, so it is gone after a save.
    if (const auto it = j.find("enabled"); it != j.end() && it->is_boolean() && !it->get<bool>()) {
        showOnIcons = false;
        showList = false;
    }
    return true;
}

std::string Settings::ToJson() const {
    nlohmann::json j;
    j["version"] = 2;
    j["show_on_icons"] = showOnIcons;
    j["show_list"] = showList;
    j["show_minions"] = showMinions;
    j["label_scale"] = labelScale;
    j["label_opacity"] = labelOpacity;
    j["label_place"] = static_cast<int>(labelPlace);
    j["dps_color"] = {dpsColor.x, dpsColor.y, dpsColor.z, dpsColor.w};
    j["avg_color"] = {avgColor.x, avgColor.y, avgColor.z, avgColor.w};
    j["overlay_x"] = overlayX;
    j["overlay_y"] = overlayY;
    j["list_scale"] = listScale;
    j["list_opacity"] = listOpacity;
    j["scan_interval_ms"] = scanIntervalMs;
    return j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
}

// True when something is at `path`, also when it cannot be opened right now.
static bool PathPresent(const std::filesystem::path& path) {
    if (::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    const DWORD error = ::GetLastError();
    return error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND;
}

LoadResult Settings::Load(const std::filesystem::path& pluginDir) {
    try {
        const auto path = FilePath(pluginDir);
        if (!PathPresent(path)) return LoadResult::Missing;
        std::ifstream in(path, std::ios::binary);
        if (!in.is_open()) return LoadResult::Unreadable;
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (in.bad()) return LoadResult::Unreadable;
        return FromJson(text) ? LoadResult::Loaded : LoadResult::Corrupt;
    } catch (...) {
        return LoadResult::Unreadable;
    }
}

bool Settings::Save(const std::filesystem::path& pluginDir, std::string& onDisk) const {
    try {
        if (pluginDir.empty()) return false;
        const auto path = FilePath(pluginDir);
        std::string text = ToJson();
        if (text == onDisk && PathPresent(path)) return true;
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (!FileIO::AtomicWrite(path, text)) return false;
        onDisk = std::move(text);
        return true;
    } catch (...) {
        return false;
    }
}

void KeepReplacedCopy(const std::filesystem::path& pluginDir, LoadResult found) {
    const auto path = Settings::FilePath(pluginDir);
    auto copy = path;
    copy += found == LoadResult::Corrupt ? L".corrupt" : L".unreadable";
    ::CopyFileW(path.c_str(), copy.c_str(), FALSE);
}

} // namespace SkillDPSConfig
