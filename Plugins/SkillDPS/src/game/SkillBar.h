// Finds the skill bar's icon boxes on screen and which skill each one shows.
//
// Finding the bar walks the game's UI tree (thousands of nodes), so its result is
// cached: later refreshes only re-read the container's few children and the visible
// flags above it. A full walk runs again only on an area change, when the game
// replaced the container (JudgeBar) or when it no longer looks like a bar, with a
// growing pause between failed attempts. It is spread over frames (Advance).
//
// Which skill an icon shows is read from the slot's own UI element: a pointer at a
// fixed offset, trusted only when it equals the address of a skill the host reports,
// so a stale offset shows nothing rather than wrong numbers. The host also reports a
// bar slot per skill (ActiveSkill::SkillSlotIndex, shown in Diagnostics), but that
// index was never checked against the icon order on screen, so it is not used here.
#pragma once

#include "../../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "BarLogic.h"

#include <chrono>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace SkillDPSGame {

struct BarSlot {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    uintptr_t addr = 0;
};

class SkillBarTracker {
public:
    using Clock = std::chrono::steady_clock;

    // Where a slot element keeps the address of the skill it shows (read from the game's code, the
    // same on the 0.5 and the 1.0 client). When a patch moves it, ResolveSlotSkills finds it again:
    // the offset within kSlotScanBytes at which the most slots hold a player's skill address.
    static constexpr uintptr_t kDefaultSlotOffset = 0x2D8;
    static constexpr size_t    kSlotScanBytes = 0x800;
    static constexpr double    kWalkBudgetMs = 1.5;           // UI-tree walk time per frame

    void Reset();   // forgets the bar and a running search; keeps the slot offset

    // Refreshes the visible slot rectangles (cheap when the container is cached).
    // Without a container it starts the bar search and runs its first share.
    void Update(const PluginSDK::Context* ctx, Clock::time_point now);

    // True while a bar search is spread over frames: call Advance once per frame
    // until it returns to false (the slots are then ready for the next Update).
    bool Searching() const { return m_walk.active; }
    void Advance(const PluginSDK::Context* ctx, Clock::time_point now);
    const std::vector<BarSlot>& Slots() const { return m_slots; }

    // Skill address shown by each slot (0 = none / unknown), resolved against
    // the player's current skill addresses; re-discovers the offset if needed.
    std::vector<uintptr_t> ResolveSlotSkills(const PluginSDK::Context* ctx,
                                             const std::unordered_set<uint64_t>& playerSkills,
                                             Clock::time_point now);

    uintptr_t Container() const { return m_container; }
    uintptr_t SlotOffset() const { return m_offset; }
    bool      OffsetRediscovered() const { return m_offset != kDefaultSlotOffset; }
    int       FullScans() const { return m_fullScans; }
    double    LastFullScanMs() const { return m_lastScanMs; }
    bool      BarHidden() const { return m_hidden; }

    // Diagnostics: one full walk, returning the short-text label candidates.
    static std::vector<LabelRect> CollectLabelCandidates(const PluginSDK::Context* ctx);

private:
    struct Walk {
        std::vector<LabelRect> labels;
        std::unordered_map<uintptr_t, uintptr_t> parentOf;
    };
    // A depth-first walk of the UI tree that can stop and resume between frames.
    struct WalkState {
        struct Node { uintptr_t addr; int depth; };
        bool active = false;
        std::vector<Node> stack;
        uintptr_t root = 0;
        Walk walk;
        int visited = 0;
        float minY = 0.f, scale = 1.f;
        double spentMs = 0.0;
    };
    static void BeginWalk(const PluginSDK::Context* ctx, WalkState& st, float minY, float scale);
    // Processes nodes until the walk ends (true) or budgetMs is used up (false;
    // budgetMs <= 0 means no limit).
    static bool StepWalk(const PluginSDK::Context* ctx, WalkState& st, double budgetMs);
    static Walk WalkUi(const PluginSDK::Context* ctx, float minY, float scale);
    static uintptr_t ContainerFromWalk(const PluginSDK::Context* ctx, const Walk& walk, float scale);
    static std::vector<BarSlot> ReadSlots(const PluginSDK::Context* ctx, uintptr_t container, float scale);
    void FinishSearch(const PluginSDK::Context* ctx, Clock::time_point now);
    BarState LookAtContainer(const PluginSDK::Context* ctx, Clock::time_point now);

    WalkState m_walk;
    uintptr_t m_container = 0;
    uintptr_t m_root = 0;               // the UI root the container was found under
    std::vector<uintptr_t> m_chain;     // the container and its ancestors up to that root
    Clock::time_point m_nextLinkCheck{};
    int m_brokenChecks = 0;             // link checks in a row that found the chain broken
    std::vector<BarSlot> m_slots;
    bool m_hidden = false;
    Clock::time_point m_nextFullScan{};
    std::chrono::milliseconds m_backoff{0};
    int m_fullScans = 0;
    double m_lastScanMs = 0.0;

    uintptr_t m_offset = kDefaultSlotOffset;
    int m_missStreak = 0;
    Clock::time_point m_nextDiscovery{};
};

} // namespace SkillDPSGame
