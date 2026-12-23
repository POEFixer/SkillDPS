// Reads the game's own evaluated per-skill numbers (DPS, average hit) for the
// player and, optionally, friendly minions and totems.
#pragma once

#include "../../../../POEFixer/plugin_sdk/PluginSDK.h"

#include <cstdint>
#include <string>
#include <vector>

namespace SkillDPSGame {

// Runtime stat keys (Stats.dat row + 1) the host documents for EnumerateSkillStats.
// They move with every game patch: re-derive each from Stats.dat by its Id
// (tools/plugin_stat_ids/check.py holds them to the table). PoE2 1.0.1 (23.12.2026 unpack);
// the last three were 1964, 1965, 2062 on 1.0.
inline constexpr int kStatAps      = 690;   // hundred_times_attacks_per_second
inline constexpr int kStatDps      = 691;   // hundred_times_damage_per_second
inline constexpr int kStatBaseCast = 693;   // base_spell_cast_time_ms
inline constexpr int kStatCps      = 694;   // hundred_times_casts_per_second
inline constexpr int kStatAvgHit   = 1965;  // hundred_times_average_damage_per_hit
inline constexpr int kStatAvgUse   = 1966;  // hundred_times_average_damage_per_skill_use
inline constexpr int kStatShowAvg  = 2063;  // skill_show_average_damage_instead_of_dps

struct SkillStats {
    bool  hasDps = false;
    bool  hasAvg = false;
    float dps = 0.f;
    float aps = 0.f;
    float cps = 0.f;
    float avgHit = 0.f;
    float avgUse = 0.f;
    int   baseCastMs = 0;
    bool  showAvg = false;

    // The number the game shows: DPS, or the average hit for skills the game
    // presents as "average damage" (and for skills with no DPS at all).
    bool  UsesAverage() const { return (showAvg || !hasDps) && hasAvg; }
    float Average() const { return avgHit > 0.f ? avgHit : avgUse; }
    bool  HasValue() const { return hasDps || UsesAverage(); }
    float Value() const { return UsesAverage() ? Average() : (hasDps ? dps : 0.f); }
};

struct SkillRow {
    bool        isPlayer = false;
    std::string owner;          // kOwnerPlayer or the minion's metadata name (kOwnerMinion without one)
    std::string name;
    uintptr_t   detailsAddr = 0;
    int         setCount = 0;
    int         slotIndex = -1;
    bool        onBar = false;
    std::string rawSet0;        // filled only when asked (diagnostics)
    SkillStats  s;
};

// The stored owner of the player's skills, and of a minion whose metadata name has no ASCII
// letters. Both stay English (a totem is found by its metadata name); OwnerWordKey words them
// in the program language where they are drawn.
inline constexpr const char kOwnerPlayer[] = "Player";
inline constexpr const char kOwnerMinion[] = "Minion";

// The key of the word shown for an owner: the player and an unnamed minion are worded in the
// program language; a minion's metadata name is shown as it is (nullptr).
inline const char* OwnerWordKey(bool isPlayer, const std::string& owner) {
    if (isPlayer) return PluginSDK::I18n::Key("owner_player");
    if (owner == kOwnerMinion) return PluginSDK::I18n::Key("owner_minion");
    return nullptr;
}

template <typename StatVec>
SkillStats ParseSet0(const StatVec& stats, int* outSetCount, std::string* outRaw) {
    SkillStats r;
    int maxSet = -1;
    for (const auto& e : stats) {
        if (e.SetIndex > maxSet) maxSet = e.SetIndex;
        if (e.SetIndex != 0) continue;
        if (outRaw) {
            *outRaw += std::to_string(e.StatId);
            *outRaw += ':';
            *outRaw += std::to_string(e.Value);
            *outRaw += ' ';
        }
        switch (e.StatId) {
            case kStatDps:      r.dps = e.Value / 100.f; r.hasDps = true; break;
            case kStatAps:      r.aps = e.Value / 100.f; break;
            case kStatCps:      r.cps = e.Value / 100.f; break;
            case kStatAvgHit:   r.avgHit = e.Value / 100.f; r.hasAvg = true; break;
            case kStatAvgUse:   r.avgUse = e.Value / 100.f; r.hasAvg = true; break;
            case kStatBaseCast: r.baseCastMs = e.Value; break;
            case kStatShowAvg:  r.showAvg = e.Value != 0; break;
            default: break;
        }
    }
    if (outSetCount) *outSetCount = maxSet + 1;
    return r;
}

// Every active skill of the player (and of friendly minions when asked).
// Minions come from a monster-only snapshot, so loot and other entities are
// never materialised. withRaw fills SkillRow::rawSet0 (diagnostics only).
std::vector<SkillRow> CollectSkillRows(const PluginSDK::Context* ctx, bool includeMinions, bool withRaw);

// One row per (owner, name), keeping the highest value.
std::vector<SkillRow> DedupeBest(const std::vector<SkillRow>& rows);

// "Player" suffix of the host's internal skill names removed, for display.
std::string DisplayName(const std::string& internalName);

} // namespace SkillDPSGame
