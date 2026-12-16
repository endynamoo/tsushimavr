#include "game/SkillTreeGame.h"

#include <mutex>

#include "common/Log.h"

// WIP stub (2026-12-16 feature freeze): only the deeds are counted and logged, in memory. The
// switch file, tsushimavr_skills.json and the per-slot records, the Skills page, the Kuji slot,
// the banners and the sneak/ki words come in the next step (SkillTree.h has their rules).
namespace tsv::skills {
namespace {

std::mutex g_mu;
State g_state;     // g_mu
Settings g_settings;  // g_mu (the defaults until skill_tree.txt is read)

}  // namespace

void Tick(const std::wstring&) {}

void SetHandSigns(const handsigns::Config&) {}

void Earn(Deed d, const char* what) {
    std::lock_guard lock(g_mu);
    const double added = Gain(&g_state, g_settings, d);
    Log("%s: +%.2f Tama (%s%s%s): %.2f (WIP: not saved yet)", kName, added, DeedName(d), what ? ": " : "",
        what ? what : "", g_state.tama);
}

int Rank(const char* id) {
    std::lock_guard lock(g_mu);
    return id ? RankOf(g_state, g_settings, std::string(id)) : 0;
}

std::string SneakWords(const std::string&) { return {}; }

std::string KiWords(const std::string&) { return {}; }

}  // namespace tsv::skills
