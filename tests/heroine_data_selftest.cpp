// Offline checks for the female samurai's data (docs/FEMALE-SAMURAI.md section 7): her looks
// (src/game/HeroineLooks.h), her own view (HeroineView.h) and her voice rule (HeroineVoice.h),
// against the counts tools/heroine_rig_report.py reads from the player's own heroine.xpps.
//
//   build\bin\heroine_data_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "game/HeroineLooks.h"
#include "game/HeroineView.h"
#include "game/HeroineVoice.h"

using namespace tsv;
using namespace tsv::heroine;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

bool Near(float a, float b, float eps = 0.006f) { return std::fabs(a - b) <= eps; }

int KindCount(Kind k) {
    int n = 0;
    for (const Group& g : kGroups) n += g.kind == k ? 1 : 0;
    return n;
}

bool Contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

bool InHeroMeshes(const char* name) {
    for (const char* m : creator::kHeroMeshes) {
        if (std::strcmp(m, name) == 0) return true;
    }
    return false;
}

bool IsUnnamed(uint64_t h) {
    for (const Unnamed& u : kUnnamed) {
        if (u.hash == h) return true;
    }
    return false;
}

const creator::GroupWant* Find(const std::vector<creator::GroupWant>& plan, const char* word) {
    const uint64_t h = heroine::detail::WordHash(word);
    for (const creator::GroupWant& g : plan) {
        if (g.hash == h) return &g;
    }
    return nullptr;
}
bool Shown(const std::vector<creator::GroupWant>& plan, const char* word) {
    const creator::GroupWant* g = Find(plan, word);
    return g && g->want == creator::Want::Show;
}
bool Hidden(const std::vector<creator::GroupWant>& plan, const char* word) {
    const creator::GroupWant* g = Find(plan, word);
    return g && g->want == creator::Want::Hide;
}
int ShownCount(const std::vector<creator::GroupWant>& plan) {
    int n = 0;
    for (const creator::GroupWant& g : plan) n += g.want == creator::Want::Show ? 1 : 0;
    return n;
}

creator::Look With(Row r, const char* key) {
    creator::Look l;
    l.body = kHeroineKey;
    l.pick[static_cast<int>(r)] = HerOptionIndex(r, key);
    return l;
}

// The face-scan actors' surnames in the brow groups' names: never in player text or save keys.
// ("lin", "chen", "alpha" alone would match ordinary words: "blindfold".)
constexpr const char* kActorWords[] = {"chenlynn", "chungcharlet", "kawamura", "chihiro", "linchristine", "christine",
                                       "misawa", "yoko", "takahashi", "lynn", "charlet"};

}  // namespace

int main() {
    // --- Her model's groups against the package (tools/heroine_rig_report.py) -----------------
    Check("groups: 95 named", kGroupCount == 95);
    Check("groups: 93 unnamed", kUnnamedCount == 93);
    int rows = 0;
    for (const Group& g : kGroups) rows += g.rows;
    Check("groups: 97 named rows (two shoulder pieces listed twice)", rows == 97);
    Check("groups: 190 rows in her index, as the report reads", rows + kUnnamedCount == kIndexRows && kIndexRows == 190);
    Check("groups: his index 958", kHeroIndexRows == 958);
    {
        std::set<std::string> names;
        std::set<uint64_t> hashes;
        bool hashOk = true, order = true;
        for (int i = 0; i < kGroupCount; ++i) {
            names.insert(kGroups[i].name);
            hashes.insert(kGroups[i].hash);
            hashOk = hashOk && GroupHash(kGroups[i].name) == kGroups[i].hash;
            // The index's order: by "<name>_grp".
            if (i > 0) order = order && std::string(kGroups[i - 1].name) + "_grp" < std::string(kGroups[i].name) + "_grp";
        }
        Check("groups: names unique", static_cast<int>(names.size()) == kGroupCount);
        Check("groups: hashes unique", static_cast<int>(hashes.size()) == kGroupCount);
        Check("groups: every hash is GameHash(<name>_grp) (the package's own)", hashOk);
        Check("groups: in the index's order (by <name>_grp)", order);
        std::set<uint64_t> unnamed;
        bool apart = true;
        int withParts = 0, withObjects = 0, empty = 0;
        for (const Unnamed& u : kUnnamed) {
            unnamed.insert(u.hash);
            apart = apart && !GroupOf(u.hash);
            withParts += u.parts ? 1 : 0;
            withObjects += u.objects ? 1 : 0;
            empty += !u.parts && !u.objects ? 1 : 0;
        }
        Check("unnamed: hashes unique", static_cast<int>(unnamed.size()) == kUnnamedCount);
        Check("unnamed: none is a named group", apart);
        Check("unnamed: one with parts (the Hunter piece, 12)", withParts == 1 && IsUnnamed(kHunterPieceHash));
        Check("unnamed: 5 with an object only, 87 empty", withObjects == 5 && empty == 87);
    }
    Check("groups: known hashes (report: hero_mask_half_broken, jpf_eyebrow_takahashialpha)",
          GroupHash("hero_mask_half_broken") == 0x81B70CD9D9BB9917ULL &&
              GroupHash("JPF_EYEBROW_TAKAHASHIALPHA") == 0x901EF9DE1C893BEBULL);
    Check("groups: the Samurai costume's 85 parts, the Guardian's 132",
          GroupNamed("masako_costume")->parts == 85 && GroupNamed("samurai_guardian_costume")->parts == 132);

    // Kinds: 1 face, 6 brows, 10 hairs (+ the band, the hair under a hat), 27 masks.
    Check("kinds: 1 face", KindCount(Kind::Face) == 1 && GroupNamed("jpf_01_head")->kind == Kind::Face);
    Check("kinds: 6 brows", KindCount(Kind::Brow) == 6);
    Check("kinds: 12 hair groups (10 hairs, the band, the hat's hair)", KindCount(Kind::Hair) == 12);
    Check("kinds: 27 masks", KindCount(Kind::Mask) == 27);
    Check("kinds: 19 head pieces", KindCount(Kind::Head) == 19);
    Check("kinds: 12 outfit, 10 arms, 4 props, 4 crossover",
          KindCount(Kind::Outfit) == 12 && KindCount(Kind::Arms) == 10 && KindCount(Kind::Prop) == 4 &&
              KindCount(Kind::Crossover) == 4);
    {
        bool aloy = true;
        for (const Group& g : kGroups) aloy = aloy && (Contains(g.name, "aloy") == (g.kind == Kind::Crossover));
        Check("kinds: the crossover pieces are exactly the 'aloy' ones", aloy);
    }

    // Shared with his model: 24, all masks, all on his mesh list; nothing else of hers is his.
    Check("shared: 24", kSharedCount == 24);
    {
        bool masks = true, his = true;
        for (const char* s : kShared) {
            const Group* g = GroupNamed(s);
            masks = masks && g && g->kind == Kind::Mask;
            his = his && InHeroMeshes(s);
        }
        Check("shared: each a mask of hers", masks);
        Check("shared: each on the creator's hero mesh list", his);
        int hisOthers = 0;
        for (const Group& g : kGroups) {
            bool shared = false;
            for (const char* s : kShared) shared = shared || std::strcmp(s, g.name) == 0;
            if (!shared && InHeroMeshes(g.name)) ++hisOthers;
        }
        Check("shared: no other group of hers is on his list", hisOthers == 0);
    }

    // --- Her rows' options ---------------------------------------------------------------------
    const Row rows6[] = {Row::Hair, Row::Beard, Row::Look, Row::Mask, Row::Helmet, Row::Sounds};
    for (const Row r : rows6) {
        const Options o = HerOptions(r);
        std::set<std::string> keys;
        bool labels = true, words = true, actors = true, crossover = true;
        for (int i = 0; i < o.count; ++i) {
            keys.insert(o.list[i].key);
            const std::string label = o.list[i].label, key = o.list[i].key;
            labels = labels && !label.empty() && label.size() <= 21;
            std::string lower = label;
            for (char& c : lower) c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
            for (const char* a : kActorWords) actors = actors && !Contains(lower, a) && !Contains(key, a);
            for (const std::string& w : heroine::detail::Words(o.list[i].meshes)) {
                const uint64_t h = heroine::detail::WordHash(w);
                const Group* g = GroupOf(h);
                words = words && h && (g || IsUnnamed(h));
                crossover = crossover && !(g && g->kind == Kind::Crossover) && !Contains(w, "aloy");
            }
        }
        char what[96];
        std::snprintf(what, sizeof(what), "row %s: keys unique", HerRowKey(r));
        Check(what, static_cast<int>(keys.size()) == o.count);
        std::snprintf(what, sizeof(what), "row %s: option 0 is the game's own", HerRowKey(r));
        Check(what, o.count > 0 && o.list[0].meshes[0] == '\0' &&
                        (std::strcmp(o.list[0].key, "game") == 0 || std::strcmp(o.list[0].key, "own") == 0));
        std::snprintf(what, sizeof(what), "row %s: labels 1..21 letters", HerRowKey(r));
        Check(what, labels);
        std::snprintf(what, sizeof(what), "row %s: every word a group of hers", HerRowKey(r));
        Check(what, words);
        std::snprintf(what, sizeof(what), "row %s: no actor's name in labels or keys", HerRowKey(r));
        Check(what, actors);
        std::snprintf(what, sizeof(what), "row %s: no crossover piece offered", HerRowKey(r));
        Check(what, crossover);
    }
    Check("rows: the Beard row is her Brows", std::strcmp(HerRowTitle(Row::Beard), "Brows") == 0 &&
                                               std::strcmp(HerRowKey(Row::Beard), "brows") == 0 &&
                                               std::strcmp(HerRowTitle(Row::Hair), "Hair") == 0);
    Check("rows: his lists for his body", OptionsFor(Body::Hero, Row::Hair).list == creator::kHairs &&
                                              OptionsFor(Body::Heroine, Row::Hair).list == kHairs);
    Check("rows: Sounds the creator's own", HerOptions(Row::Sounds).list == creator::kSounds);
    {
        // Every hair offered once, as Hair 1..10; every brow once, as Brows 1..6.
        const Options h = HerOptions(Row::Hair), b = HerOptions(Row::Beard);
        Check("hair: 10 + the game's", h.count == 11);
        Check("brows: 6 + the game's", b.count == 7);
        std::set<std::string> hairs, brows;
        bool numbered = true;
        for (int i = 1; i < h.count; ++i) {
            const std::vector<std::string> w = heroine::detail::Words(h.list[i].meshes);
            numbered = numbered && std::string(h.list[i].label) == "Hair " + std::to_string(i);
            if (!w.empty() && GroupNamed(w[0]) && GroupNamed(w[0])->kind == Kind::Hair) hairs.insert(w[0]);
        }
        for (int i = 1; i < b.count; ++i) {
            const std::vector<std::string> w = heroine::detail::Words(b.list[i].meshes);
            numbered = numbered && std::string(b.list[i].label) == "Brows " + std::to_string(i);
            if (w.size() == 1 && GroupNamed(w[0]) && GroupNamed(w[0])->kind == Kind::Brow) brows.insert(w[0]);
        }
        Check("hair: 10 different hairs", hairs.size() == 10);
        Check("brows: the 6 brow sets", brows.size() == 6);
        Check("hair, brows: numbered labels", numbered);
    }
    {
        // Masks: 25 to pick; the creator's keys keep his meshes but Clan 3 and Elite (hers).
        const Options m = HerOptions(Row::Mask);
        Check("mask: 25 + the game's + none", m.count == 27);
        bool kinds = true, sameAsHis = true;
        for (int i = 2; i < m.count; ++i) {
            for (const std::string& w : heroine::detail::Words(m.list[i].meshes)) kinds = kinds && GroupNamed(w) && GroupNamed(w)->kind == Kind::Mask;
            const int his = creator::OptionIndex(Row::Mask, m.list[i].key);
            if (his > 0 && std::strcmp(m.list[i].key, "sakai_3") != 0 && std::strcmp(m.list[i].key, "elite") != 0) {
                sameAsHis = sameAsHis && std::strcmp(creator::kMasks[his].meshes, m.list[i].meshes) == 0;
            }
        }
        Check("mask: every option a mask of hers", kinds);
        Check("mask: a key of his shows the same mask on her", sameAsHis);
        Check("mask: Clan 3 and Elite are hers",
              std::strcmp(m.list[HerOptionIndex(Row::Mask, "sakai_3")].meshes, "heroine_sakai_armor_rank3_mask") == 0 &&
                  std::strcmp(m.list[HerOptionIndex(Row::Mask, "elite")].meshes, "heroine_samurai_elite_mask") == 0);
        Check("mask: his Kitsune is not hers (the game's own)", HerOptionIndex(Row::Mask, "kitsune") == 0);
        Check("mask: Oni 3", std::strcmp(m.list[HerOptionIndex(Row::Mask, "oni_3")].label, "Oni 3") == 0);
    }
    {
        const Options h = HerOptions(Row::Helmet), l = HerOptions(Row::Look);
        bool kinds = true;
        for (int i = 2; i < h.count; ++i) {
            for (const std::string& w : heroine::detail::Words(h.list[i].meshes)) {
                const Group* g = GroupNamed(w);
                kinds = kinds && g && (g->kind == Kind::Head || w == "heroine_archer_hat_hair");
            }
        }
        Check("helmet: 12 + the game's + hidden; every word a head piece", h.count == 14 && kinds);
        bool lookKinds = true;
        for (int i = 1; i < l.count; ++i) {
            for (const std::string& w : heroine::detail::Words(l.list[i].meshes)) {
                const Group* g = GroupOf(heroine::detail::WordHash(w));
                lookKinds = lookKinds && ((g && (g->kind == Kind::Outfit || g->kind == Kind::Arms)) ||
                                          heroine::detail::WordHash(w) == kHunterPieceHash);
            }
        }
        Check("look: 9 + the game's; outfit and arm pieces only", l.count == 10 && lookKinds);
        Check("look: no 'Current armour' on her (the game's own)", std::strcmp(l.list[0].label, "game's") == 0);
    }

    // --- The plan of her groups ------------------------------------------------------------------
    creator::Config cfg;
    {
        creator::Look game;
        game.body = kHeroineKey;
        Check("plan: the game's own look touches nothing", HerPlan(game, cfg).empty());
        creator::Config off;
        off.on = false;
        Check("plan: creator off touches nothing", HerPlan(With(Row::Hair, "hair_3"), off).empty());
    }
    {
        const auto p = HerPlan(With(Row::Hair, "hair_3"), cfg);
        Check("plan: Hair 3 shows its hair", Shown(p, "jpf_01_hair_03"));
        Check("plan: Hair 3 hides the 11 others", static_cast<int>(p.size()) == 12 && ShownCount(p) == 1 &&
                                                       Hidden(p, "jpf_hunter_hair") && Hidden(p, "heroine_archer_hat_hair"));
        const auto band = HerPlan(With(Row::Hair, "hair_10"), cfg);
        Check("plan: Hair 10 with its band", Shown(band, "samurai_guardian_kaede_hair") &&
                                                 Shown(band, "samurai_guardian_kaede_hairband") && ShownCount(band) == 2);
    }
    {
        const auto p = HerPlan(With(Row::Beard, "brows_4"), cfg);
        Check("plan: Brows 4 shows one set, hides five", Shown(p, "jpf_eyebrow_linchristine") && ShownCount(p) == 1 &&
                                                             static_cast<int>(p.size()) == 6);
        Check("plan: the face is never touched", !Find(p, "jpf_01_head"));
    }
    {
        const auto p = HerPlan(With(Row::Look, "hunter_moss"), cfg);
        Check("plan: Hunter moss shows the costume, the unnamed piece, the moss and her hunter arms",
              Shown(p, "reiko_costume_upper_body") && Shown(p, "reiko_costume_lower_body") &&
                  Shown(p, "#EDE61A457479B209") && Shown(p, "reiko_hunter_overgrowth") && Shown(p, "reiko_body_hands") &&
                  ShownCount(p) == 7);
        Check("plan: a look hides the other costumes, arms and the crossover",
              Hidden(p, "masako_costume") && Hidden(p, "masako_body_hands_gloved") &&
                  Hidden(p, "reiko_hunter_aloy_costume_lower_body") && Hidden(p, "samurai_guardian_costume"));
        Check("plan: a look never touches her props", !Find(p, "reiko_quiver") && !Find(p, "masako_weapons"));
        const auto s = HerPlan(With(Row::Look, "samurai_ink"), cfg);
        Check("plan: Samurai Ink over the Samurai costume", Shown(s, "masako_costume") && Shown(s, "heroine_legends_ink") &&
                                                               Shown(s, "masako_r_shoulder_armor") &&
                                                               Hidden(s, "#EDE61A457479B209") && ShownCount(s) == 6);
    }
    {
        const auto hidden = HerPlan(With(Row::Helmet, "hidden"), cfg);
        Check("plan: helmet hidden hides every head piece, shows none",
              ShownCount(hidden) == 0 && Hidden(hidden, "heroine_sakai_rank1_helmet") && Hidden(hidden, "jpf_hunter_blindfold") &&
                  Hidden(hidden, "jpf_hunter_aloy_blindfold") && Hidden(hidden, "heroine_archer_hat_hair"));
        const auto hat = HerPlan(With(Row::Helmet, "hat_3"), cfg);
        Check("plan: Hunter hat 3 with its straps and the hair under it",
              Shown(hat, "heroine_archer_hat_rank3") && Shown(hat, "heroine_archer_hat_rank2_3") &&
                  Shown(hat, "heroine_archer_hat_hair") && ShownCount(hat) == 5 && Hidden(hat, "heroine_archer_hat_rank2_straps"));
        const auto mask = HerPlan(With(Row::Mask, "none"), cfg);
        Check("plan: mask none hides the 27 masks", static_cast<int>(mask.size()) == 27 && ShownCount(mask) == 0);
        const auto oni = HerPlan(With(Row::Mask, "oni_2"), cfg);
        Check("plan: Oni 2 shown over the hidden masks", Shown(oni, "oni_mask_02") && ShownCount(oni) == 1);
    }
    {
        // Every option of every row, alone: never a crossover piece, the face or a prop shown.
        bool clean = true;
        for (const Row r : rows6) {
            const Options o = HerOptions(r);
            for (int i = 0; i < o.count; ++i) {
                creator::Look l;
                l.pick[static_cast<int>(r)] = i;
                for (const creator::GroupWant& g : HerPlan(l, cfg)) {
                    const Group* grp = GroupOf(g.hash);
                    if (g.want == creator::Want::Show && grp &&
                        (grp->kind == Kind::Crossover || grp->kind == Kind::Face || grp->kind == Kind::Prop)) {
                        clean = false;
                    }
                }
            }
        }
        Check("plan: no option shows a crossover piece, the face or a prop", clean);
    }
    {
        // creator.txt `set` on her keys, and a group by its hash.
        creator::Config c;
        c.sets = HerSets("# her sets\nset look hunter reiko_raid #EDE61A457479B209 # a comment\n"
                         "set brows brows_2 JPF_EYEBROW_MISAWAYOKO\r\nset beard brows_3 jpf_eyebrow_chenlynn\n"
                         "set look own reiko_raid\nset look kitsune reiko_raid\nset sounds hunter x\nset helmet hidden x\n");
        Check("sets: her keys read (look, brows by both row words), the rest refused",
              c.sets.size() == 3 && c.sets[0].meshes == "reiko_raid #ede61a457479b209" && c.sets[1].row == Row::Beard &&
                  c.sets[1].meshes == "jpf_eyebrow_misawayoko" && c.sets[2].key == "brows_3");
        const auto p = HerPlan(With(Row::Look, "hunter"), c);
        const auto b = HerPlan(With(Row::Beard, "brows_2"), c);
        Check("plan: set brows brows_2 <group> on her", Shown(b, "jpf_eyebrow_misawayoko") && ShownCount(b) == 1);
        Check("plan: set look hunter <groups> on her", Shown(p, "reiko_raid") && Shown(p, "#EDE61A457479B209") &&
                                                           ShownCount(p) == 2 && Hidden(p, "reiko_costume_upper_body"));
        Check("plan: a malformed hash word is no group", heroine::detail::WordHash("#12") == 0 && heroine::detail::WordHash("#ZZZZZZZZZZZZZZZZ") == 0);
        Check("plan: a hash word in either case", heroine::detail::WordHash("#ede61a457479b209") == kHunterPieceHash);
    }

    // --- Her own view ------------------------------------------------------------------------------
    Check("body: heroine", BodyOf("heroine") == Body::Heroine && BodyOf("hero") == Body::Hero &&
                               BodyOf("") == Body::Hero && std::strcmp(BodyKey(Body::Heroine), "heroine") == 0);
    Check("rig: joint counts as Appearance.h", kHeroJoints == static_cast<int>(appearance::kJinJoints) &&
                                                   kHeroineJoints == static_cast<int>(appearance::kHeroineJoints));
    {
        // The head joint by role (Appearance.h kRoles "head": 18 on him, 16 on her).
        int jin = -1, her = -1, skullJin = -1, skullHer = -1;
        for (const appearance::Role& r : appearance::kRoles) {
            if (std::strcmp(r.what, "head") == 0) jin = r.jin, her = r.heroine;
            if (std::strcmp(r.what, "skull (c_head)") == 0) skullJin = r.jin, skullHer = r.heroine;
        }
        Check("head: the camera's joint as the role map", jin == kHeroHead.head && her == kHeroineHead.head);
        Check("head: the skull as the role map", skullJin == kHeroHead.skull && skullHer == kHeroineHead.skull);
    }
    Check("head: joint by rig", HeadJointOf(655) == 18 && HeadJointOf(658) == 16 && HeadJointOf(634) == -1);
    Check("head: her eyes 529/530, his 492/493", kHeroineHead.eyeL == 529 && kHeroineHead.eyeR == 530 &&
                                                     kHeroHead.eyeL == 492 && kHeroHead.eyeR == 493);
    Check("head: her block 15..530, his 17..493 (EyeAnchor.h)", kHeroineHead.blockFirst == 15 &&
                                                                     kHeroineHead.blockLast == 530 &&
                                                                     kHeroHead.blockFirst == 17 && kHeroHead.blockLast == 493);
    Check("eyes: from the head joint, his (4.00, 3.70), hers (2.96, 1.56)",
          Near(EyeFromHeadForward(kHeroHead), 4.00f) && Near(EyeFromHeadUp(kHeroHead), 3.70f) &&
              Near(EyeFromHeadForward(kHeroineHead), 2.96f) && Near(EyeFromHeadUp(kHeroineHead), 1.56f));
    Check("eyes: her offset -1.04 forward, -2.14 up against his", Near(kEyeDeltaForwardCm, -1.04f) && Near(kEyeDeltaUpCm, -2.14f));
    Check("eyes: in the world 1.08 back, 1.51 lower (the research's 'about 1 cm back, 1.5 lower')",
          Near(kEyeWorldDeltaForwardCm, -1.08f) && Near(kEyeWorldDeltaUpCm, -1.51f));
    Check("head: her head joint 0.63 higher", Near(kHeadJointDeltaUpCm, 0.63f) && Near(kHeadJointDeltaForwardCm, -0.04f));
    {
        const EyeOffset his = EyeOffsetFor(Body::Hero, EyeOffset{1.5f, 8.0f});
        const EyeOffset hers = EyeOffsetFor(Body::Heroine, EyeOffset{1.5f, 8.0f});
        Check("eyes: his offset unchanged", his.forwardCm == 1.5f && his.upCm == 8.0f);
        Check("eyes: hers moved by the delta", Near(hers.forwardCm, 0.46f) && Near(hers.upCm, 5.86f));
        Check("eyes: the auto calibration's eye height 167.5 on her", Near(EyeUpCmFor(Body::Heroine, 169.0f), 167.49f) &&
                                                                         EyeUpCmFor(Body::Hero, 169.0f) == 169.0f);
    }
    {
        // The head-hide list: 67 pieces, each a group of hers; exactly her face, brows, hair,
        // masks and head pieces and the crossover blindfolds; the parts by kind.
        Check("hide: 67 pieces", kHeadPieceCount == 67);
        std::set<std::string> listed;
        bool groups = true, parts = true;
        int face = 0, hair = 0, mask = 0, helmet = 0;
        for (const HeadPiece& p : kHeadPieces) {
            listed.insert(p.group);
            const Group* g = GroupNamed(p.group);
            groups = groups && g;
            if (!g) continue;
            switch (p.part) {
                case HidePart::Face: ++face; parts = parts && (g->kind == Kind::Face || g->kind == Kind::Brow); break;
                case HidePart::Hair: ++hair; parts = parts && g->kind == Kind::Hair; break;
                case HidePart::Mask: ++mask; parts = parts && g->kind == Kind::Mask; break;
                case HidePart::Helmet:
                    ++helmet;
                    parts = parts && (g->kind == Kind::Head || (g->kind == Kind::Crossover && Contains(p.group, "blindfold")));
                    break;
            }
        }
        Check("hide: pieces unique", static_cast<int>(listed.size()) == kHeadPieceCount);
        Check("hide: each a group of hers", groups);
        Check("hide: parts by kind", parts);
        Check("hide: 7 face, 12 hair, 27 masks, 21 helmets", face == 7 && hair == 12 && mask == 27 && helmet == 21);
        int headKinds = 0;
        bool covered = true;
        for (const Group& g : kGroups) {
            const bool head = g.kind == Kind::Face || g.kind == Kind::Brow || g.kind == Kind::Hair || g.kind == Kind::Mask ||
                              g.kind == Kind::Head;
            if (head) ++headKinds;
            if (head) covered = covered && listed.count(g.name);
            if (!head && g.kind != Kind::Crossover) covered = covered && !listed.count(g.name);
        }
        Check("hide: every head group of hers listed, nothing of her body", covered && headKinds == 65);
        Check("hide: by hash", HeadPieceOf(GroupHash("jpf_01_head")) && HeadPieceOf(GroupHash("jpf_01_head"))->part == HidePart::Face &&
                                   !HeadPieceOf(GroupHash("reiko_costume_upper_body")));
        // Why the list: the creator's name rule (HeadHideOf, made for his names) misses her face,
        // her brows, the hairband and the blindfolds; it agrees on every mask and every hair.
        int missed = 0;
        bool agrees = true;
        for (const HeadPiece& p : kHeadPieces) {
            const creator::HideAs as = creator::HeadHideOf(p.group);
            if (as == creator::HideAs::None) {
                ++missed;
                continue;
            }
            const bool same = (p.part == HidePart::Face && as == creator::HideAs::Face) ||
                              (p.part == HidePart::Hair && as == creator::HideAs::Hair) ||
                              (p.part == HidePart::Mask && as == creator::HideAs::Mask) ||
                              (p.part == HidePart::Helmet && as == creator::HideAs::Helmet);
            agrees = agrees && same;
        }
        std::printf("hide: his name rule misses %d of her %d head pieces\n", missed, kHeadPieceCount);
        // The head row's HeadHideOf names her face and brows since 2026-12-18 (this list was written
        // before that merge: 11 then); it still misses the hairband and the 3 blindfolds.
        Check("hide: his name rule misses her hairband and blindfolds (4)", missed == 4);
        Check("hide: where his rule names one, it agrees", agrees);
    }

    // --- Her voice -------------------------------------------------------------------------------
    Check("voice: the Hunter's is yuna", std::strcmp(herovoice::kClassSpeakers[kSoundsHunter], "yuna") == 0 &&
                                             std::strcmp(creator::kSounds[kSoundsHunter].key, "hunter") == 0);
    Check("voice: defaults", DefaultSounds(Body::Heroine) == kSoundsHunter && DefaultSounds(Body::Hero) == kSoundsNone);
    Check("voice: becoming her with none gives the Hunter's",
          SoundsAfterBodyChange(Body::Hero, Body::Heroine, kSoundsNone) == kSoundsHunter);
    Check("voice: a class chosen stays", SoundsAfterBodyChange(Body::Hero, Body::Heroine, 3) == 3 &&
                                             SoundsAfterBodyChange(Body::Heroine, Body::Hero, kSoundsHunter) == kSoundsHunter);
    Check("voice: none chosen on her stays none", SoundsAfterBodyChange(Body::Heroine, Body::Heroine, kSoundsNone) == kSoundsNone);
    {
        // The owner, 2026-12-18: choosing the Woman gives the Hunter's voice whatever was chosen; the
        // player may change it after; the Man again gives back the pick from before her.
        SoundsMemory m;
        Check("voice: choosing her gives the Hunter's over a class (Assassin)",
              SoundsAfterChoice(true, 4, &m) == kSoundsHunter && m.before == 4 && m.given == kSoundsHunter);
        Check("voice: the Man again gives back the class from before her",
              SoundsAfterChoice(false, kSoundsHunter, &m) == 4 && m.before == -1 && m.given == -1);
        SoundsMemory n;
        SoundsAfterChoice(true, kSoundsNone, &n);
        Check("voice: a pick changed after her stays with the Man (Ronin)", SoundsAfterChoice(false, 3, &n) == 3);
        SoundsMemory o;
        Check("voice: choosing her over none gives the Hunter's too", SoundsAfterChoice(true, kSoundsNone, &o) == kSoundsHunter);
        Check("voice: the Man again gives back none", SoundsAfterChoice(false, kSoundsHunter, &o) == kSoundsNone);
        SoundsMemory p;
        Check("voice: the Man with nothing remembered (another run) keeps the pick",
              SoundsAfterChoice(false, kSoundsHunter, &p) == kSoundsHunter && SoundsAfterChoice(false, 1, &p) == 1);
        SoundsMemory q;
        SoundsAfterChoice(true, 1, &q);
        SoundsAfterChoice(false, kSoundsHunter, &q);
        Check("voice: once per choice: her, him, her again remembers the new pick",
              SoundsAfterChoice(true, 1, &q) == kSoundsHunter && q.before == 1);
    }
    {
        bool all = true;
        for (int i = 0; i < herovoice::kClassCount; ++i) all = all && Offered(Body::Heroine, i) && Offered(Body::Hero, i);
        Check("voice: every class offered on both bodies", all && !Offered(Body::Heroine, 5) && !Offered(Body::Heroine, -1));
        Check("voice: the female class voice is the Hunter's only", FemaleVoice(2) && !FemaleVoice(1) && !FemaleVoice(3) &&
                                                                       !FemaleVoice(4) && !FemaleVoice(0));
    }
    Check("probe: the word", ProbeAsked("masako_probe") && ProbeAsked("sounds on\n  MASAKO_PROBE  # log her lines\r\n") &&
                                 !ProbeAsked("# masako_probe\n") && !ProbeAsked("masako_probe_x") && !ProbeAsked(""));
    Check("probe: 17 effort lines, 9 answered by the Hunter's voice", kEffortLineCount == 17 && kYunaAnswered == 9);
    Check("probe: masako's hash", kMasakoHash == herovoice::NameHash("masako"));
    Check("probe: lines by hash", EffortLineOf(herovoice::NameHash("b_exert_death")) == 6 &&
                                      EffortLineOf(herovoice::NameHash("b_exert_combat_kill")) == 11 &&
                                      EffortLineOf(herovoice::NameHash("b_combat_taunt")) == -1);
    {
        MasakoProbe probe;
        const std::string first = probe.Note(0, true);
        std::printf("%s\n", first.c_str());
        Check("probe: a line logged once", !first.empty() && Contains(first, "b_exert_combat_damage~masako: FOUND") &&
                                               probe.Note(0, false).empty() && !probe.Wants(0) && probe.Wants(1));
        Check("probe: no % in a log line (logged with %s)", first.find('%') == std::string::npos);
        Check("probe: not done after one", !probe.Done() && Contains(probe.Summary(), "not every line asked yet"));
        for (int i = 1; i < kEffortLineCount; ++i) probe.Note(i, i < 5);
        std::printf("%s\n", probe.Summary().c_str());
        Check("probe: 5 of 17, not offered", probe.Done() && probe.Found() == 5 && Contains(probe.Summary(), "not offered"));
        MasakoProbe rich;
        for (int i = 0; i < kEffortLineCount; ++i) rich.Note(i, i < 10);
        Check("probe: 10 of 17, offered", Contains(rich.Summary(), "Masako can be offered"));
        Check("probe: out of range", probe.Note(-1, true).empty() && probe.Note(kEffortLineCount, true).empty());
    }
    // The probe's answer is hers only when the found file's speaker is masako (the resolver's
    // one-speaker fallback answers a line only the hero has with his file).
    Check("probe: her file", MasakoFile("b_exert_combat_damage~masako+01") && MasakoFile("b_exert_death~masako"));
    Check("probe: not hers", !MasakoFile("b_exert_combat_kill~hero+02") && !MasakoFile("b_exert_x~masakox+01") &&
                                 !MasakoFile("masako") && !MasakoFile("") && !MasakoFile("b_exert_x~yuna+01"));

    // --- The wiring (docs/FEMALE-SAMURAI.md 7.4): her sets tagged, the body change ----------------
    {
        const std::vector<creator::MeshSet> sets = HerSets("set look hunter reiko_raid\n");
        Check("wire: her sets are tagged hers (his MeshesOf skips them)", sets.size() == 1 && sets[0].her);
        creator::Config c;
        c.sets = sets;
        Check("wire: his look 'hunter' keeps its own meshes",
              creator::MeshesOf(Row::Look, creator::OptionIndex(Row::Look, "hunter"), c) ==
                  creator::kLooks[creator::OptionIndex(Row::Look, "hunter")].meshes);
        Check("wire: her look 'hunter' takes the set", HerMeshesOf(Row::Look, HerOptionIndex(Row::Look, "hunter"), c) ==
                                                           "reiko_raid");
        creator::Config his;
        creator::MeshSet s;
        s.row = Row::Look;
        s.key = "hunter";
        s.meshes = "hero_archer_armor_rank1";
        his.sets.push_back(s);
        Check("wire: his set is not hers", HerMeshesOf(Row::Look, HerOptionIndex(Row::Look, "hunter"), his) ==
                                                kLooks[HerOptionIndex(Row::Look, "hunter")].meshes);
    }
    {
        creator::Look l;  // his body
        l.pick[static_cast<int>(Row::Hair)] = creator::OptionIndex(Row::Hair, "ronin");
        l.pick[static_cast<int>(Row::Mask)] = creator::OptionIndex(Row::Mask, "oni_3");
        l.pick[static_cast<int>(Row::Helmet)] = creator::OptionIndex(Row::Helmet, "hidden");
        l.pick[static_cast<int>(Row::Look)] = creator::OptionIndex(Row::Look, "samurai_ink");
        l.pick[static_cast<int>(Row::Band)] = creator::OptionIndex(Row::Band, "band_2");
        creator::Look same = l;
        Check("change: to the same body, nothing", !ChangeBody(&same, Body::Hero) && same == l);
        creator::Look her = l;
        Check("change: to hers", ChangeBody(&her, Body::Heroine) && her.body == "heroine");
        Check("change: a mask keeps its key", her.at(Row::Mask) == HerOptionIndex(Row::Mask, "oni_3") &&
                                                  her.at(Row::Mask) > 0);
        Check("change: helmet hidden stays hidden", her.at(Row::Helmet) == HerOptionIndex(Row::Helmet, "hidden") &&
                                                        her.at(Row::Helmet) == 1);
        Check("change: a key she shares stays (Samurai Ink)", her.at(Row::Look) == HerOptionIndex(Row::Look, "samurai_ink"));
        Check("change: a key she has not is the game's (his Ronin hair, his band)",
              her.at(Row::Hair) == 0 && her.at(Row::Band) == 0);
        Check("change: none becomes the Hunter's voice on her", her.at(Row::Sounds) == kSoundsHunter);
        creator::Look back = her;
        Check("change: back to his", ChangeBody(&back, Body::Hero) && back.body == "hero" &&
                                         back.at(Row::Mask) == creator::OptionIndex(Row::Mask, "oni_3") &&
                                         back.at(Row::Helmet) == 1 && back.at(Row::Hair) == 0);
        Check("change: the voice stays the Hunter's going back (a choice now)", back.at(Row::Sounds) == kSoundsHunter);
        creator::Look classy = l;
        classy.pick[static_cast<int>(Row::Sounds)] = 3;
        ChangeBody(&classy, Body::Heroine);
        Check("change: a class chosen stays", classy.at(Row::Sounds) == 3);
        // The head row's retired her rows carried to her own rows by their group.
        creator::Look old;
        old.pick[static_cast<int>(Row::HerHair)] = creator::OptionIndex(Row::HerHair, "tomoe");
        old.pick[static_cast<int>(Row::Brow)] = creator::OptionIndex(Row::Brow, "brow_4");
        ChangeBody(&old, Body::Heroine);
        Check("change: the retired her_hair tomoe is her Hair 7", old.at(Row::Hair) == HerOptionIndex(Row::Hair, "hair_7") &&
                                                                     old.at(Row::HerHair) == 0);
        Check("change: the retired brow 4 is her Brows 4", old.at(Row::Beard) == HerOptionIndex(Row::Beard, "brows_4") &&
                                                               old.at(Row::Brow) == 0);
    }
    Check("calibration: the eye's drop over the shoulders 1.51 less on her",
          Near(EyeUpCmFor(Body::Heroine, 169.0f) - 169.0f, -1.51f) && EyeUpCmFor(Body::Hero, 169.0f) - 169.0f == 0.0f);

    std::printf("heroine_data_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
