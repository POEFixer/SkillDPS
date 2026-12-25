// Skill DPS: draws the game's own per-skill DPS numbers on the skill-bar icons,
// plus an optional movable list of every evaluated skill (minions included).
//
// Originally created by Omer Faruk ARPA; maintained by POEFixer since
// October 2026. Licensed under the GNU General Public License v3.0.
//
// Texts follow the program language (PluginI18n.h): lang/<code>.json next to the
// DLL, English compiled in through lang_en.generated.h (python
// tools/plugin_i18n/gen.py Plugins/SkillDPS after editing lang/en.json). Skill
// and minion names are the game's own; the debug dump stays English.
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "lang_en.generated.h"   // once per DLL, after PluginSDK.h
#include "../../../POEFixer/imgui/IconsFontAwesome6.h"
#include "../../../POEFixer/plugin_sdk/PluginUi.h"

#include "Settings.h"
#include "game/BarLogic.h"
#include "game/SkillBar.h"
#include "game/SkillScanner.h"
#include "ui/Diagnostics.h"
#include "ui/Overlays.h"
#include "ui/UiText.h"

#include <imgui.h>
#include <imgui_internal.h>   // ImTextInitClassifiers (see BindImGui)

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_set>
#include <vector>

// Plugin info: the host checks it before CreatePlugin; the publish tool reads it.
POEFIXER_PLUGIN_INFO(
    "SkillDPS",
    "Skill DPS",
    "1.1.0",
    "Omer Faruk ARPA, POEFixer",
    "Shows the game's own DPS for each skill on your skill-bar icons, plus an optional movable list of every evaluated skill including minions.")

namespace {

namespace I18n = PluginSDK::I18n;
using Clock = std::chrono::steady_clock;
using SkillDPSConfig::LabelPlace;
using SkillDPSConfig::LoadResult;
using SkillDPSText::SliderFormat;

constexpr auto kSaveDelay = std::chrono::seconds(1);     // after the first of a run of edits
constexpr auto kSaveRetry = std::chrono::seconds(10);    // after a write that failed
// A settings file that was locked at load is read again this often, this many times.
constexpr auto kLoadRetryEvery = std::chrono::seconds(2);
constexpr int  kLoadRetries = 15;

} // namespace

class SkillDPSPlugin : public PluginSDK::Plugin {
public:
    const char* GetName() const override { return "Skill DPS"; }

    bool WantsOverlay() const override {
        return m_loaded && (m_settings.showOnIcons || m_settings.showList);
    }

    void OnEnable(bool /*isGameAttached*/) override {
        if (!HostCompatible()) {
            ctx()->Log.Error("[SkillDPS] this POEFixer version is too old for Skill DPS");
            return;
        }
        BindImGui();
        m_dirty = false;
        m_loadRetriesLeft = kLoadRetries;
        m_loadRetryAt = Clock::now() + kLoadRetryEvery;
        SkillDPSConfig::Settings loaded;
        const LoadResult found = loaded.Load(DirectoryPath());
        AdoptLoaded(found, loaded);
        m_loaded = true;
        ClearModel();
        m_tracker.Reset();
        m_areaCounter = ~uint64_t{0};
        ctx()->Log.Info("[SkillDPS] enabled");
    }

    void OnDisable() override {
        SaveSettings();
        ClearModel();
        m_tracker.Reset();
        m_diag = {};
    }

    // Called by the host every 60 s, on disable and at exit, and from DrawUI after an edit.
    void SaveSettings() override {
        if (!m_loaded || (m_loadBlocked && !m_dirty)) return;
        if (m_loadBlocked) SkillDPSConfig::KeepReplacedCopy(DirectoryPath(), m_found);
        if (m_settings.Save(DirectoryPath(), m_onDisk)) {
            if (m_loadBlocked)
                ctx()->Log.Warn("[SkillDPS] Replaced config/settings.json, which could not be read, after a settings change");
            m_loadBlocked = false;
            m_dirty = false;
            m_notice = nullptr;
            m_saveFailureLogged = false;
            return;
        }
        // Stays pending; the next try is not on the next frame.
        m_dirty = true;
        m_saveDue = Clock::now() + kSaveRetry;
        m_notice = I18n::Key("notice_settings_not_written");
        if (!m_saveFailureLogged) ctx()->Log.Warn("[SkillDPS] config/settings.json could not be written; trying again");
        m_saveFailureLogged = true;
    }

    void DrawUI() override {
        ++m_uiTick;   // one DrawUI per host loop iteration
        if (!m_loaded) return;
        BindImGui();
        const auto now = Clock::now();
        if (m_dirty && now >= m_saveDue) SaveSettings();
        RetryBlockedLoad(now);

        // Settings drawn in this loop iteration or the previous one (the menu is
        // built before the overlay). Counted by the plugin, not by ImGui frames:
        // with a separate menu window the two run in different ImGui contexts.
        const bool settingsOpen = m_uiTick - m_settingsTick <= 2;
        if (!settingsOpen) m_diagOpen = false;

        // Nothing while loading or out of game; nothing while the game is in
        // the background unless the POEFixer menu is up (to preview changes).
        if (!ctx()->Game.IsInGame()) {
            if (m_hasModel) ClearModel();
            return;
        }
        if (!ctx()->Game.IsForeground() && !ctx()->Game.IsMenuVisible()) return;

        // Nothing shows the numbers: read nothing, and keep nothing old for the moment
        // a display is turned on again (that refreshes at once).
        const SkillDPSGame::ShownParts shown = Shown();
        if (!shown.NeedsBar() && m_tracker.Searching()) m_tracker.Reset();
        if (!shown.Any()) {
            if (m_hasModel) ClearModel();
            return;
        }

        // A skill-bar search runs a little every frame instead of all at once;
        // when it ends, refresh at once so the labels appear without waiting.
        // (Not across an area change: Refresh resets the search first.)
        if (m_tracker.Searching() && ctx()->Game.GetAreaChangeCounter() == m_areaCounter) {
            m_tracker.Advance(ctx(), now);
            if (!m_tracker.Searching()) m_nextRefresh = {};
        }
        if (now >= m_nextRefresh) {
            m_nextRefresh = now + std::chrono::milliseconds(m_settings.scanIntervalMs);
            Refresh(now);
        }
        if (m_settings.showOnIcons) SkillDPSUi::DrawIconLabels(m_icons, m_settings, m_uiScale);
        if (m_settings.showList) {
            SkillDPSUi::DrawListPanel(ctx()->Overlay, m_list, m_settings, settingsOpen);
            if (!m_settings.showList) MarkDirty();   // closed from its gear menu
        }
        if (settingsOpen && m_diagOpen && m_diag.highlightSlots) SkillDPSUi::DrawSlotOutlines(m_tracker.Slots());
    }

    void DrawSettings() override {
        BindImGui();
        if (!HostCompatible()) {
            PluginUi::Hint(I18n::Tr("host_too_old"));
            return;
        }
        m_settingsTick = m_uiTick;
        ImGui::PushID("SkillDPS");
        ImGui::Spacing();
        if (m_notice) {
            ImGui::PushStyleColor(ImGuiCol_Text, PluginUi::Colors().Warning);
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextUnformatted(I18n::Tr(m_notice));
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
            ImGui::Spacing();
        }
        DrawSectionShow();
        ImGui::Spacing();
        DrawSectionIcons();
        ImGui::Spacing();
        DrawSectionList();
        ImGui::Spacing();
        DrawSectionDiagnostics();
        ImGui::Spacing();
        PluginUi::Hint("Originally created by Omer Faruk ARPA. Maintained by POEFixer. GPL-3.0.");
        ImGui::Spacing();
        ImGui::PopID();
    }

private:
    SkillDPSConfig::Settings m_settings;
    bool m_loaded = false;
    bool m_dirty = false;
    Clock::time_point m_saveDue{};       // when a pending edit is written
    std::string m_onDisk;                // the text settings.json holds; empty: not known
    bool m_saveFailureLogged = false;
    const char* m_notice = nullptr;      // about the settings file: a key of lang/en.json, or none
    LoadResult m_found = LoadResult::Missing;
    // The settings file exists but could not be read or is damaged: nothing is written over it
    // until the player changes a setting; an unreadable one is read again a few times meanwhile.
    bool m_loadBlocked = false;
    int m_loadRetriesLeft = 0;
    Clock::time_point m_loadRetryAt{};

    // Refresh results (render thread only).
    SkillDPSGame::SkillBarTracker m_tracker;
    std::vector<SkillDPSGame::SkillRow> m_rowsAll;
    std::vector<uintptr_t> m_slotSkills;
    std::vector<SkillDPSUi::IconLabel> m_icons;
    std::vector<SkillDPSUi::ListRow> m_list;
    bool m_hasModel = false;
    bool m_rowsHaveRaw = false;
    bool m_barNeedsTotems = false;   // a totem skill on the bar has no number of its own
    float m_uiScale = 1.f;
    uint64_t m_areaCounter = ~uint64_t{0};
    Clock::time_point m_nextRefresh{};

    int64_t m_uiTick = 0;          // DrawUI calls so far
    int64_t m_settingsTick = -10;  // m_uiTick when the settings tab was last drawn
    bool m_diagOpen = false;
    SkillDPSUi::DiagnosticsState m_diag;

    void BindImGui() const {
        if (ctx()->ImGuiContext) ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        // This DLL has its own copy of ImGui's word-wrap character table, which only
        // a font atlas build in this module would fill: unfilled, every wrapped text
        // (hints, tooltips) breaks inside words. Cheap after the first call.
        ImTextInitClassifiers();
    }

    void MarkDirty() {
        if (!m_dirty) m_saveDue = Clock::now() + kSaveDelay;
        m_dirty = true;
        if (m_loadBlocked) m_loadRetriesLeft = 0;   // the player's edit wins over a later read
    }

    void AdoptLoaded(LoadResult found, const SkillDPSConfig::Settings& loaded) {
        m_settings = loaded;
        m_found = found;
        m_onDisk = found == LoadResult::Loaded ? m_settings.ToJson() : std::string();
        m_saveFailureLogged = false;
        m_loadBlocked = found == LoadResult::Unreadable || found == LoadResult::Corrupt;
        m_notice = nullptr;
        if (found == LoadResult::Unreadable) {
            m_notice = I18n::Key("notice_settings_unreadable");
            ctx()->Log.Warn("[SkillDPS] config/settings.json exists but could not be read; it is not overwritten and "
                            "is read again shortly");
        } else if (found == LoadResult::Corrupt) {
            m_loadRetriesLeft = 0;
            m_notice = I18n::Key("notice_settings_damaged");
            ctx()->Log.Warn("[SkillDPS] config/settings.json is damaged; the defaults are in use and it is replaced "
                            "only if a setting is changed");
        }
    }

    void RetryBlockedLoad(Clock::time_point now) {
        if (!m_loadBlocked || m_loadRetriesLeft <= 0 || m_dirty || now < m_loadRetryAt) return;
        m_loadRetryAt = now + kLoadRetryEvery;
        --m_loadRetriesLeft;
        SkillDPSConfig::Settings loaded;
        const LoadResult found = loaded.Load(DirectoryPath());
        if (found == LoadResult::Unreadable) {
            if (m_loadRetriesLeft == 0)
                ctx()->Log.Warn("[SkillDPS] config/settings.json is still unreadable; it is replaced only if a setting "
                                "is changed");
            return;
        }
        AdoptLoaded(found, loaded);
        m_nextRefresh = {};
        if (found == LoadResult::Loaded) ctx()->Log.Info("[SkillDPS] config/settings.json read on a later attempt");
    }

    void ClearModel() {
        m_rowsAll.clear();
        m_slotSkills.clear();
        m_icons.clear();
        m_list.clear();
        m_hasModel = false;
        m_nextRefresh = {};
    }

    SkillDPSGame::ShownParts Shown() const { return {m_settings.showOnIcons, m_settings.showList, m_diagOpen}; }

    // Every scan interval, and at once when m_nextRefresh is cleared.
    void Refresh(Clock::time_point now) {
        const uint64_t area = ctx()->Game.GetAreaChangeCounter();
        if (area != m_areaCounter) {
            m_areaCounter = area;
            m_tracker.Reset();   // the bar is found again in the new area
        }
        m_uiScale = SkillDPSGame::UiScaleFor(ctx()->Game.GetScreenSize().Height);
        const SkillDPSGame::ShownParts shown = Shown();
        m_rowsAll = SkillDPSGame::CollectSkillRows(
            ctx(), SkillDPSGame::MinionsToRead(m_settings.showMinions, shown, m_barNeedsTotems), m_diagOpen);
        m_rowsHaveRaw = m_diagOpen;
        m_hasModel = true;

        m_icons.clear();
        m_slotSkills.clear();
        if (shown.NeedsBar()) {
            m_tracker.Update(ctx(), now);
            std::unordered_set<uint64_t> player;
            for (const auto& r : m_rowsAll)
                if (r.isPlayer && r.detailsAddr) player.insert(r.detailsAddr);
            m_slotSkills = m_tracker.ResolveSlotSkills(ctx(), player, now);
            if (m_settings.showOnIcons) BuildIconLabels();
        }
        if (m_settings.showList) BuildList();
    }

    void BuildIconLabels() {
        const auto& slots = m_tracker.Slots();
        bool needsTotems = false;
        for (size_t i = 0; i < slots.size() && i < m_slotSkills.size(); ++i) {
            const uintptr_t details = m_slotSkills[i];
            if (!details) continue;
            const SkillDPSGame::SkillRow* best = nullptr;
            for (const auto& r : m_rowsAll) {
                if (!r.isPlayer || r.detailsAddr != details) continue;
                if (!best || r.s.Value() > best->s.Value()) best = &r;
            }
            if (!best) continue;
            float value = 0.f;
            bool average = false;
            if (best->s.HasValue()) {
                value = best->s.Value();
                average = best->s.UsesAverage();
            } else if (SkillDPSGame::IsTotemName(best->name)) {
                // A totem skill has no number of its own: the strongest friendly totem's.
                needsTotems = true;
                for (const auto& r : m_rowsAll)
                    if (!r.isPlayer && SkillDPSGame::IsTotemName(r.owner)) value = std::max(value, r.s.Value());
            }
            if (value <= 0.f) continue;
            SkillDPSUi::IconLabel label;
            label.slot = slots[i];
            label.average = average;
            char num[20];
            SkillDPSGame::FormatCompact(value, num, sizeof(num));
            std::snprintf(label.text, sizeof(label.text), average ? "~%s" : "%s", num);
            m_icons.push_back(label);
        }
        // The totems are read from the next refresh on: at once, not an interval later.
        // Without slots (the bar is hidden) the last answer stays.
        if (slots.empty() || needsTotems == m_barNeedsTotems) return;
        m_barNeedsTotems = needsTotems;
        if (needsTotems && m_settings.showMinions) m_nextRefresh = {};
    }

    void BuildList() {
        m_list.clear();
        for (const auto& r : SkillDPSGame::DedupeBest(m_rowsAll)) {
            if (!r.s.HasValue()) continue;
            SkillDPSUi::ListRow row;
            row.name = SkillDPSGame::DisplayName(r.name);
            if (!r.isPlayer) row.owner = r.owner;
            row.average = r.s.UsesAverage();
            char num[20];
            SkillDPSGame::FormatCompact(r.s.Value(), num, sizeof(num));
            row.number = num;   // its unit is worded where the list is drawn
            m_list.push_back(std::move(row));
        }
        // The player's own skills first, minions after.
        std::stable_sort(m_list.begin(), m_list.end(), [](const SkillDPSUi::ListRow& a, const SkillDPSUi::ListRow& b) {
            return a.owner.empty() && !b.owner.empty();
        });
    }

    // A setting that changes what is read takes effect at once, not at the next tick.
    void MarkDirtyAndRefresh() {
        MarkDirty();
        m_nextRefresh = {};
    }

    void DrawSectionShow() {
        PluginUi::BeginCard("###show");
        PluginUi::Heading(ICON_FA_GAUGE_HIGH, I18n::Tr("show_title"), I18n::Tr("show_help"));
        if (PluginUi::Check(I18n::Tr("show_icons"), "icons", &m_settings.showOnIcons, I18n::Tr("show_icons_tip")))
            MarkDirtyAndRefresh();
        if (PluginUi::Check(I18n::Tr("show_list"), "list", &m_settings.showList, I18n::Tr("show_list_tip")))
            MarkDirtyAndRefresh();
        if (PluginUi::Check(I18n::Tr("show_minions"), "minions", &m_settings.showMinions,
                            I18n::Tr("show_minions_tip")))
            MarkDirtyAndRefresh();

        ImGui::Spacing();
        const char* intervalLabel = I18n::Tr("show_interval");
        const PluginUi::LabelColumn col({intervalLabel});
        if (PluginUi::SliderIntRow(col, intervalLabel, "###interval", &m_settings.scanIntervalMs,
                                   SkillDPSConfig::kScanIntervalMinMs, SkillDPSConfig::kScanIntervalMaxMs,
                                   SliderFormat(I18n::Key("show_interval_ms"), "ms", "%d").c_str(),
                                   I18n::Tr("show_interval_tip")))
            MarkDirty();
        PluginUi::EndCard();
    }

    // A percentage slider row over a factor stored as a float (1.0 = 100 %).
    static bool PercentRow(const PluginUi::LabelColumn& col, const char* label, const char* id, float* factor,
                           int minPct, int maxPct, const char* tip) {
        int pct = static_cast<int>(std::lround(*factor * 100.f));
        const std::string format = SliderFormat(I18n::Key("percent"), "percent", "%d");
        if (!PluginUi::SliderIntRow(col, label, id, &pct, minPct, maxPct, format.c_str(), tip)) return false;
        *factor = static_cast<float>(pct) / 100.f;
        return true;
    }

    // ImGui draws colour swatches undimmed inside BeginDisabled (on purpose, and
    // PluginUi::Swatch does too): a disabled row shows a faded, read-only copy so
    // the whole block reads as off.
    static bool FadingSwatch(const char* id, ImVec4& color, bool enabled) {
        if (enabled) return PluginUi::Swatch(id, color);
        const ImVec4 bg = ImGui::GetStyle().Colors[ImGuiCol_FrameBg];
        constexpr float kFade = 0.6f;
        ImVec4 faded(color.x + (bg.x - color.x) * kFade, color.y + (bg.y - color.y) * kFade,
                     color.z + (bg.z - color.z) * kFade, color.w);
        PluginUi::Swatch(id, faded);
        return false;
    }

    void DrawSectionIcons() {
        PluginUi::BeginCard("###iconsCard");
        PluginUi::Heading(ICON_FA_FIRE, I18n::Tr("icons_title"), I18n::Tr("icons_help"));
        ImGui::BeginDisabled(!m_settings.showOnIcons);
        const char* sizeLabel = I18n::Tr("size");
        const char* backgroundLabel = I18n::Tr("background");
        const char* positionLabel = I18n::Tr("icons_position");
        const char* dpsColourLabel = I18n::Tr("icons_dps_colour");
        const char* averageColourLabel = I18n::Tr("icons_average_colour");
        const PluginUi::LabelColumn col({sizeLabel, backgroundLabel, positionLabel, dpsColourLabel, averageColourLabel});
        if (PercentRow(col, sizeLabel, "###labelSize", &m_settings.labelScale, 70, 180, I18n::Tr("icons_size_tip")))
            MarkDirty();
        if (PercentRow(col, backgroundLabel, "###labelBg", &m_settings.labelOpacity, 0, 100,
                       I18n::Tr("icons_background_tip")))
            MarkDirty();
        col.Row(positionLabel);
        int place = static_cast<int>(m_settings.labelPlace);
        if (PluginUi::Combo("###labelPlace", place, {I18n::Tr("icons_position_top"), I18n::Tr("icons_position_bottom")})) {
            m_settings.labelPlace = place == 1 ? LabelPlace::Bottom : LabelPlace::Top;
            MarkDirty();
        }
        PluginUi::Tip(I18n::Tr("icons_position_tip"));
        col.RowNoWidth(dpsColourLabel);
        if (FadingSwatch("###dpsColor", m_settings.dpsColor, m_settings.showOnIcons)) MarkDirty();
        PluginUi::Tip(I18n::Tr("icons_dps_colour_tip"));
        col.RowNoWidth(averageColourLabel);
        if (FadingSwatch("###avgColor", m_settings.avgColor, m_settings.showOnIcons)) MarkDirty();
        PluginUi::Tip(I18n::Tr("icons_average_colour_tip"));
        ImGui::EndDisabled();
        PluginUi::EndCard();
    }

    void DrawSectionList() {
        PluginUi::BeginCard("###listCard");
        PluginUi::Heading(ICON_FA_LIST, I18n::Tr("show_list"), I18n::Tr("list_help"));
        ImGui::BeginDisabled(!m_settings.showList);
        const char* sizeLabel = I18n::Tr("size");
        const char* backgroundLabel = I18n::Tr("background");
        const PluginUi::LabelColumn col({sizeLabel, backgroundLabel});
        if (PercentRow(col, sizeLabel, "###listSize", &m_settings.listScale, 70, 180, I18n::Tr("list_size_tip")))
            MarkDirty();
        if (PercentRow(col, backgroundLabel, "###listBg", &m_settings.listOpacity, 0, 100,
                       I18n::Tr("list_background_tip")))
            MarkDirty();
        ImGui::EndDisabled();
        PluginUi::EndCard();
    }

    void DrawSectionDiagnostics() {
        m_diagOpen = PluginUi::BeginDiagnostics(I18n::Tr("diag_tip"));
        if (m_diagOpen) {
            if (!m_rowsHaveRaw) m_nextRefresh = {};   // fetch the raw stats now, not at the next tick
            SkillDPSUi::DiagnosticsInput in;
            in.rows = &m_rowsAll;
            in.slots = &m_tracker.Slots();
            in.slotSkills = &m_slotSkills;
            in.tracker = &m_tracker;
            in.inGame = ctx()->Game.IsInGame();
            SkillDPSUi::DrawDiagnosticsBody(ctx(), in, m_diag, DirectoryPath());
            PluginUi::EndDiagnostics();
        }
    }
};

extern "C" PLUGIN_API PluginSDK::Plugin* CreatePlugin() { return new SkillDPSPlugin(); }

extern "C" PLUGIN_API void DestroyPlugin(PluginSDK::Plugin* p) { delete p; }
